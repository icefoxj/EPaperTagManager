#include "platform.h"

#include <dirent.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

namespace et {

// ---------------------------------------------------------------- framebuffer

bool Framebuffer::open(const std::string& path, int rotate){
    close();
    std::vector<std::string> candidates;
    if (!path.empty()){
        candidates.push_back(path);
    } else {
        for (int i = 0; i < 4; i++){
            char p[16];
            snprintf(p, sizeof(p), "/dev/fb%d", i);
            candidates.push_back(p);
        }
    }
    std::string chosen;
    fb_var_screeninfo var{};
    for (const std::string& c : candidates){
        const int fd = ::open(c.c_str(), O_RDWR);
        if (fd < 0) continue;
        fb_var_screeninfo v{};
        if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0){
            const bool panel = (v.xres == 320 && v.yres == 170) || (v.xres == 170 && v.yres == 320);
            if (panel || !path.empty() || chosen.empty()){
                if (!chosen.empty()) ::close(fd_);
                chosen = c;
                fd_ = fd;
                var = v;
                if (panel || !path.empty()) break;
                continue;
            }
        }
        ::close(fd);
    }
    if (fd_ < 0) return false;
    fb_fix_screeninfo fix{};
    if (ioctl(fd_, FBIOGET_FSCREENINFO, &fix) != 0){
        close();
        return false;
    }
    path_ = chosen;
    xres_ = static_cast<int>(var.xres);
    yres_ = static_cast<int>(var.yres);
    bpp_ = static_cast<int>(var.bits_per_pixel);
    stride_ = static_cast<int>(fix.line_length);
    rshift_ = static_cast<int>(var.red.offset);
    gshift_ = static_cast<int>(var.green.offset);
    bshift_ = static_cast<int>(var.blue.offset);
    bgr_ = bpp_ == 16 && var.red.offset == 0;
    rotate_ = rotate >= 0 ? rotate : (xres_ < yres_ ? 90 : 0);
    len_ = fix.smem_len ? fix.smem_len : static_cast<size_t>(stride_) * yres_;
    void* m = mmap(nullptr, len_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (m == MAP_FAILED){
        close();
        return false;
    }
    mem_ = static_cast<uint8_t*>(m);
    return true;
}

void Framebuffer::close(){
    if (mem_){
        munmap(mem_, len_);
        mem_ = nullptr;
    }
    if (fd_ >= 0){
        ::close(fd_);
        fd_ = -1;
    }
}

std::string Framebuffer::describe() const {
    char s[160];
    snprintf(s, sizeof(s), "%s %dx%d %d bpp stride %d, red/green/blue at bit %d/%d/%d%s, rotate %d", path_.c_str(),
             xres_, yres_, bpp_, stride_, rshift_, gshift_, bshift_, bgr_ ? " (bgr)" : "", rotate_);
    return s;
}

void Framebuffer::push(const uint16_t* px, int w, int h){
    if (!mem_) return;
    // The common case: the panel as it is, 16 bpp RGB565 -> one row copy each
    if (rotate_ == 0 && bpp_ == 16 && !bgr_ && rshift_ == 11 && w <= xres_){
        for (int y = 0; y < h && y < yres_; y++) memcpy(mem_ + static_cast<size_t>(y) * stride_, px + y * w, w * 2);
        return;
    }
    for (int y = 0; y < h; y++){
        for (int x = 0; x < w; x++){
            int dx = x, dy = y;
            if (rotate_ == 90){
                dx = xres_ - 1 - y;
                dy = x;
            } else if (rotate_ == 270){
                dx = y;
                dy = yres_ - 1 - x;
            }
            if (dx < 0 || dy < 0 || dx >= xres_ || dy >= yres_) continue;
            const uint16_t c = px[y * w + x];
            uint8_t* p = mem_ + static_cast<size_t>(dy) * stride_;
            if (bpp_ == 16){
                uint16_t v = c;
                if (bgr_) v = static_cast<uint16_t>(((c & 0x1F) << 11) | (c & 0x07E0) | (c >> 11));
                reinterpret_cast<uint16_t*>(p)[dx] = v;
            } else if (bpp_ == 32 || bpp_ == 24){
                const uint32_t r = ((c >> 11) & 31) * 255 / 31;
                const uint32_t g = ((c >> 5) & 63) * 255 / 63;
                const uint32_t b = (c & 31) * 255 / 31;
                if (bpp_ == 32){
                    reinterpret_cast<uint32_t*>(p)[dx] = (r << rshift_) | (g << gshift_) | (b << bshift_);
                } else {
                    uint8_t* q = p + dx * 3;
                    q[rshift_ / 8] = static_cast<uint8_t>(r);
                    q[gshift_ / 8] = static_cast<uint8_t>(g);
                    q[bshift_ / 8] = static_cast<uint8_t>(b);
                }
            }
        }
    }
}

// ---------------------------------------------------------------- keyboard

namespace {

bool testBit(const unsigned long* bits, int bit){
    return (bits[bit / (8 * sizeof(long))] >> (bit % (8 * sizeof(long)))) & 1;
}

// The US layout: the character without and with shift
struct KeyChar {
    int  code;
    char plain;
    char shifted;
};

const KeyChar kKeys[] = {
    {KEY_A, 'a', 'A'}, {KEY_B, 'b', 'B'}, {KEY_C, 'c', 'C'}, {KEY_D, 'd', 'D'}, {KEY_E, 'e', 'E'},
    {KEY_F, 'f', 'F'}, {KEY_G, 'g', 'G'}, {KEY_H, 'h', 'H'}, {KEY_I, 'i', 'I'}, {KEY_J, 'j', 'J'},
    {KEY_K, 'k', 'K'}, {KEY_L, 'l', 'L'}, {KEY_M, 'm', 'M'}, {KEY_N, 'n', 'N'}, {KEY_O, 'o', 'O'},
    {KEY_P, 'p', 'P'}, {KEY_Q, 'q', 'Q'}, {KEY_R, 'r', 'R'}, {KEY_S, 's', 'S'}, {KEY_T, 't', 'T'},
    {KEY_U, 'u', 'U'}, {KEY_V, 'v', 'V'}, {KEY_W, 'w', 'W'}, {KEY_X, 'x', 'X'}, {KEY_Y, 'y', 'Y'},
    {KEY_Z, 'z', 'Z'},
    {KEY_1, '1', '!'}, {KEY_2, '2', '@'}, {KEY_3, '3', '#'}, {KEY_4, '4', '$'}, {KEY_5, '5', '%'},
    {KEY_6, '6', '^'}, {KEY_7, '7', '&'}, {KEY_8, '8', '*'}, {KEY_9, '9', '('}, {KEY_0, '0', ')'},
    {KEY_MINUS, '-', '_'}, {KEY_EQUAL, '=', '+'}, {KEY_LEFTBRACE, '[', '{'}, {KEY_RIGHTBRACE, ']', '}'},
    {KEY_BACKSLASH, '\\', '|'}, {KEY_SEMICOLON, ';', ':'}, {KEY_APOSTROPHE, '\'', '"'}, {KEY_GRAVE, '`', '~'},
    {KEY_COMMA, ',', '<'}, {KEY_DOT, '.', '>'}, {KEY_SLASH, '/', '?'}, {KEY_SPACE, ' ', ' '},
    {KEY_KP0, '0', '0'}, {KEY_KP1, '1', '1'}, {KEY_KP2, '2', '2'}, {KEY_KP3, '3', '3'}, {KEY_KP4, '4', '4'},
    {KEY_KP5, '5', '5'}, {KEY_KP6, '6', '6'}, {KEY_KP7, '7', '7'}, {KEY_KP8, '8', '8'}, {KEY_KP9, '9', '9'},
    {KEY_KPMINUS, '-', '-'}, {KEY_KPPLUS, '+', '+'}, {KEY_KPDOT, '.', '.'}, {KEY_KPASTERISK, '*', '*'},
    {KEY_KPSLASH, '/', '/'},
};

const KeyChar* keyChar(int code){
    for (const KeyChar& k : kKeys){
        if (k.code == code) return &k;
    }
    return nullptr;
}

}  // namespace

bool Keyboard::open(){
    close();
    for (int i = 0; i < 32; i++){
        char p[32];
        snprintf(p, sizeof(p), "/dev/input/event%d", i);
        const int fd = ::open(p, O_RDONLY | O_NONBLOCK);
        if (fd < 0) continue;
        unsigned long keys[(KEY_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
        if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys) >= 0 && testBit(keys, KEY_ESC) && testBit(keys, KEY_A)){
            fds_.push_back(fd);
            char name[128] = {0};
            if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) < 0) name[0] = 0;
            names_.push_back(std::string(p) + " \"" + name + "\"");
            // The Caps Lock state the kernel already has (its LED)
            unsigned long leds[(LED_MAX + 8 * sizeof(long)) / (8 * sizeof(long))] = {0};
            if (ioctl(fd, EVIOCGLED(sizeof(leds)), leds) >= 0 && testBit(leds, LED_CAPSL)) caps_ = true;
        } else {
            ::close(fd);
        }
    }
    return !fds_.empty();
}

void Keyboard::close(){
    for (int fd : fds_) ::close(fd);
    fds_.clear();
    names_.clear();
}

KeyEvent Keyboard::translate(int code, int value){
    KeyEvent none;
    switch (code){
        case KEY_LEFTSHIFT:
        case KEY_RIGHTSHIFT: shift_ = value != 0; return none;
        case KEY_FN: fn_ = value != 0; return none;
        case KEY_LEFTCTRL:
        case KEY_RIGHTCTRL: ctrl_ = value != 0; return none;
        case KEY_CAPSLOCK:
            if (value == 1) caps_ = !caps_;
            return none;
        default: break;
    }
    if (value == 0) return none;   // releases
    const bool repeat = value == 2;

    // Arrows: the arrow keys, and Fn + ; . , / as on the Cardputer
    Key arrow = Key::None;
    switch (code){
        case KEY_UP: arrow = Key::Up; break;
        case KEY_DOWN: arrow = Key::Down; break;
        case KEY_LEFT: arrow = Key::Left; break;
        case KEY_RIGHT: arrow = Key::Right; break;
        default: break;
    }
    if (fn_){
        switch (code){
            case KEY_SEMICOLON: arrow = Key::Up; break;
            case KEY_DOT: arrow = Key::Down; break;
            case KEY_COMMA: arrow = Key::Left; break;
            case KEY_SLASH: arrow = Key::Right; break;
            case KEY_GRAVE: return repeat ? none : KeyEvent::of(Key::Esc);
            case KEY_BACKSPACE: {
                KeyEvent b = KeyEvent::of(Key::Backspace);
                b.repeat = repeat;
                return b;
            }
            default: break;
        }
    }
    KeyEvent k;
    if (arrow != Key::None){
        k = KeyEvent::of(arrow, shift_);
        k.repeat = repeat;
        return k;
    }

    switch (code){
        case KEY_BACKSPACE:
        case KEY_DELETE:
            k = KeyEvent::of(Key::Backspace);
            k.repeat = repeat;
            return k;
        case KEY_ESC: return repeat ? none : KeyEvent::of(Key::Esc);
        case KEY_ENTER:
        case KEY_KPENTER: return repeat ? none : KeyEvent::of(Key::Enter, shift_);
        case KEY_TAB: return repeat ? none : KeyEvent::of(shift_ ? Key::BackTab : Key::Tab, shift_);
        case KEY_HELP:
        case KEY_F1: return repeat ? none : KeyEvent::chr('?');
        default: break;
    }
    const KeyChar* kc = keyChar(code);
    if (!kc || ctrl_) return none;
    char c = shift_ ? kc->shifted : kc->plain;
    if (caps_ && kc->plain >= 'a' && kc->plain <= 'z') c = shift_ ? kc->plain : kc->shifted;
    // Held keys repeat; the app takes repeats in text entry, and in
    // navigation only those of the arrows (F X Z C among them)
    k = KeyEvent::chr(c, shift_);
    k.repeat = repeat;
    return k;
}

KeyEvent Keyboard::poll(){
    for (int fd : fds_){
        input_event e;
        while (read(fd, &e, sizeof(e)) == static_cast<ssize_t>(sizeof(e))){
            if (e.type != EV_KEY) continue;
            const KeyEvent k = translate(e.code, e.value);
            if (k.key != Key::None) return k;
        }
    }
    return KeyEvent();
}

// ---------------------------------------------------------------- system

namespace {
std::string readSmallFile(const std::string& path){
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return "";
    char buf[256];
    const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    std::string s(buf);
    while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
    return s;
}
}  // namespace

SysInfo readSystem(){
    SysInfo s;
    if (DIR* d = opendir("/sys/class/power_supply")){
        while (dirent* e = readdir(d)){
            if (e->d_name[0] == '.') continue;
            const std::string base = std::string("/sys/class/power_supply/") + e->d_name;
            if (readSmallFile(base + "/type") != "Battery") continue;
            const std::string cap = readSmallFile(base + "/capacity");
            if (cap.empty()) continue;
            const int p = atoi(cap.c_str());
            s.battery = p < 0 ? 0 : (p > 100 ? 100 : p);
            const std::string st = readSmallFile(base + "/status");
            s.charging = st == "Charging" || st == "Full";
            break;
        }
        closedir(d);
    }
    const time_t t = time(nullptr);
    struct tm tm;
    if (t > 1700000000 && localtime_r(&t, &tm)) snprintf(s.clock, sizeof(s.clock), "%02d:%02d", tm.tm_hour, tm.tm_min);
    return s;
}

}  // namespace et
