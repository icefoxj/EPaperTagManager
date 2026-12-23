#include "ui.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <vector>

#include "mechfont.h"

#ifndef ET01_VERSION
#define ET01_VERSION "0.0.0"
#endif

namespace et {

namespace {

// Text styles: cap height, stroke, spacing (pixels), as SP-01's. Cap 7 with
// a 1 px stroke is the smallest that stays legible (8, 6 and B stay open).
const TextStyle kBandT = {9.0f, 1.9f, 1.5f};
const TextStyle kBig   = {14.0f, 2.5f, 2.0f};
const TextStyle kMid   = {10.0f, 1.9f, 1.5f};
const TextStyle kVal   = {9.0f, 1.5f, 1.3f};
const TextStyle kSmall = {8.0f, 1.3f, 1.2f};
const TextStyle kLab   = {7.0f, 1.15f, 1.1f};
const TextStyle kTiny  = {7.0f, 1.0f, 1.0f};
// Dark text on a chip: heavier, or the 1 px strokes blur into the chip's grey
const TextStyle kChip  = {7.0f, 1.5f, 1.2f};

constexpr int W = kScreenW;
constexpr int H = kScreenH;

// The tag frame: the drawing's top row and the status row under it
constexpr int kViewTop = 26;
constexpr int kViewRows = 128;
constexpr int kStatusBase = 166;

Vec V(float x, float y){ return {x, y}; }

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...){
    char b[256];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof(b), f, a);
    va_end(a);
    return b;
}

std::string upper(std::string s){
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

float tw(const std::string& s, const TextStyle& st){
    return textWidth(s.c_str(), st);
}

// Upper case, glyphs the font lacks as spaces, cut to fit maxW (".." when cut)
std::string fitText(const std::string& src, const TextStyle& st, float maxW){
    std::string out;
    for (char ch : src){
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 0x80){
            if ((u & 0xC0) == 0xC0) out += '?';   // one mark per non-ASCII character
            continue;
        }
        const char c = static_cast<char>(toupper(u));
        out += hasGlyph(c) ? c : ' ';
    }
    if (tw(out, st) <= maxW) return out;
    while (!out.empty() && tw(out + "..", st) > maxW) out.pop_back();
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "..";
}

void text(Canvas& cv, const std::string& s, float x, float y, const TextStyle& st, Color c, Align a = Align::Left){
    if (s.empty()) return;
    cv.begin(c);
    drawText(cv, s.c_str(), x, y, st, a);
    cv.end();
}

// fitText + text
void ftext(Canvas& cv, const std::string& s, float x, float y, const TextStyle& st, Color c, float maxW,
           Align a = Align::Left){
    text(cv, fitText(s, st, maxW), x, y, st, c, a);
}

void fill(Canvas& cv, int x0, int y0, int x1, int y1, Color c){
    Color* px = cv.pixels();
    x0 = std::max(0, x0);
    y0 = std::max(0, y0);
    x1 = std::min(W, x1);
    y1 = std::min(H, y1);
    for (int y = y0; y < y1; y++){
        for (int x = x0; x < x1; x++) px[y * W + x] = c;
    }
}

void setPx(Canvas& cv, int x, int y, Color c){
    if (x >= 0 && y >= 0 && x < W && y < H) cv.pixels()[y * W + x] = c;
}

// Panel with its top-left and bottom-right corners cut at 45 degrees, an
// accent tick on the top edge and a block in the bottom-right chamfer
void panel(Canvas& cv, float x0, float y0, float x1, float y1, float cut, Color accent, Color outline = pal::dim,
           Color body = pal::face){
    const Vec p[6] = {V(x0 + cut, y0), V(x1, y0), V(x1, y1 - cut), V(x1 - cut, y1), V(x0, y1), V(x0, y0 + cut)};
    cv.begin(body);
    cv.poly(p, 6);
    cv.end();
    const float h = 0.5f;
    const Vec o[7] = {V(x0 + cut, y0 + h), V(x1 - h, y0 + h), V(x1 - h, y1 - cut), V(x1 - cut, y1 - h),
                      V(x0 + h, y1 - h), V(x0 + h, y0 + cut), V(x0 + cut, y0 + h)};
    cv.begin(outline);
    cv.stroke(o, 7, 1.0f);
    cv.end();
    cv.begin(accent);
    cv.rect(x0 + cut + 2.0f, y0, 12.0f, 2.0f);
    const Vec b[3] = {V(x1, y1 - cut + 2.5f), V(x1, y1), V(x1 - cut + 2.5f, y1)};
    cv.poly(b, 3);
    cv.end();
}

void bracket(Canvas& cv, float x, float y, float dx, float dy, float len, float w){
    const Vec p[3] = {V(x + dx * len, y), V(x, y), V(x, y + dy * len)};
    cv.stroke(p, 3, w);
}

// Three slanted speed dashes, 12 px long
void dashes(Canvas& cv, float x, float y){
    for (int i = 0; i < 3; i++){
        const float ox = x + 4.0f * i;
        const Vec p[4] = {V(ox, y + 1.0f), V(ox + 2.0f, y - 1.0f), V(ox + 3.5f, y - 1.0f), V(ox + 1.5f, y + 1.0f)};
        cv.poly(p, 4);
    }
}

void rule(Canvas& cv, float x0, float x1, float y, Color accent){
    cv.begin(pal::dim);
    cv.line(V(x0 + 15.0f, y), V(x1, y), 1.0f);
    cv.end();
    cv.begin(accent);
    dashes(cv, x0, y);
    cv.end();
}

// A bar of n slanted segments, frac of them lit
void segBar(Canvas& cv, float x0, float x1, float y, float h, int n, float frac, Color c){
    const float gap = 1.5f, slant = 0.5f * h;
    const float pitch = (x1 - x0 - slant + gap) / n;
    int lit = frac <= 0.0f ? 0 : static_cast<int>(frac * n + 0.5f);
    if (lit > n) lit = n;
    if (frac > 0.0f && lit == 0) lit = 1;
    for (int i = 0; i < n; i++){
        const float sx = x0 + i * pitch;
        cv.begin(i < lit ? c : pal::dim);
        const Vec p[4] = {V(sx + slant, y), V(sx + slant + pitch - gap, y), V(sx + pitch - gap, y + h), V(sx, y + h)};
        cv.poly(p, 4);
        cv.end();
    }
}

void batteryIcon(Canvas& cv, float x, float base, int level, bool charging){
    const float w = 18.0f, h = 9.0f, y0 = base - h;
    cv.begin(pal::mid);
    const Vec o[6] = {V(x + 3.0f, y0 + 0.5f), V(x + w - 0.5f, y0 + 0.5f), V(x + w - 0.5f, base - 0.5f),
                      V(x + 0.5f, base - 0.5f), V(x + 0.5f, y0 + 3.0f), V(x + 3.0f, y0 + 0.5f)};
    cv.stroke(o, 6, 1.0f);
    cv.rect(x + w, y0 + 2.5f, 2.0f, h - 5.0f);
    cv.end();
    segBar(cv, x + 2.5f, x + w - 2.5f, y0 + 2.5f, h - 5.0f, 4, level / 100.0f, level <= 15 ? pal::warn : pal::yellow);
    if (charging){
        const float bx = x - 5.0f;
        cv.begin(pal::yellow);
        const Vec b1[3] = {V(bx + 1.5f, y0), V(bx - 2.0f, y0 + 5.0f), V(bx + 0.5f, y0 + 5.0f)};
        const Vec b2[3] = {V(bx - 0.5f, y0 + 4.0f), V(bx + 2.0f, y0 + 4.0f), V(bx - 1.5f, base)};
        cv.poly(b1, 3);
        cv.poly(b2, 3);
        cv.end();
    }
}

// Hazard stripes at 45 degrees inside a box: polygons, clipped to it
void hazard(Canvas& cv, float x0, float y0, float x1, float y1, Color c){
    const float h = y1 - y0;
    const Vec lo = V(x0, y0), hi = V(x1, y1);
    cv.begin(c);
    for (float x = x0 - h; x < x1 + h; x += 7.0f){
        const Vec p[2] = {V(x, y1 + 2.0f), V(x + h + 4.0f, y0 - 2.0f)};
        cv.stroke(p, 2, 3.0f, &lo, &hi);
    }
    cv.end();
}

// A small chip: filled box with dark text; returns its width
float chipWidth(const std::string& s){
    return tw(s, kChip) + 9.0f;
}

float chip(Canvas& cv, const std::string& s, float xRight, float base, Color c, Color ink = pal::bezel){
    const float w = chipWidth(s);
    const float x0 = xRight - w, y0 = base - 10.0f;
    const Vec p[5] = {V(x0 + 2.0f, y0), V(xRight, y0), V(xRight, base - 2.0f), V(xRight - 2.0f, base), V(x0, base)};
    cv.begin(c);
    cv.poly(p, 5);
    cv.end();
    text(cv, s, x0 + 4.5f, base - 1.5f, kChip, ink);
    return w;
}

// The same, placed by its left edge
float chipL(Canvas& cv, const std::string& s, float x0, float base, Color c, Color ink = pal::bezel){
    const float w = chipWidth(s);
    chip(cv, s, x0 + w, base, c, ink);
    return w;
}

// A selected-row bar with a cut bottom-right corner
void rowBar(Canvas& cv, float x0, float y, float x1, float h, Color c){
    const Vec bar[5] = {V(x0, y), V(x1, y), V(x1, y + h - 3.0f), V(x1 - 3.0f, y + h), V(x0, y + h)};
    cv.begin(c);
    cv.poly(bar, 5);
    cv.end();
}

// A title knocked out of a small yellow band at a panel's top edge
void panelTitle(Canvas& cv, const std::string& title, float x0, float y0){
    const float w = tw(title, kLab);
    cv.begin(pal::yellow);
    const Vec b[4] = {V(x0 + 6.0f, y0), V(x0 + 16.0f + w, y0), V(x0 + 26.0f + w, y0 + 10.0f), V(x0 + 6.0f, y0 + 10.0f)};
    cv.poly(b, 4);
    cv.end();
    text(cv, title, x0 + 11.0f, y0 + 8.0f, kLab, pal::bezel);
}

void scrollThumb(Canvas& cv, float x, float y0, float y1, int n, int visible, int top){
    if (n <= visible) return;
    cv.begin(pal::dim);
    cv.rect(x, y0, 2.0f, y1 - y0);
    cv.end();
    const float th = (y1 - y0) * visible / n;
    const float ty = y0 + (y1 - y0 - th) * top / (n - visible);
    cv.begin(pal::yellow);
    cv.rect(x, ty, 2.0f, th);
    cv.end();
}

// ---------------------------------------------------------------- user text

// Text the user typed (exact case, braces, punctuation) in the tags' own
// Sans face (Barlow Semi Condensed), through lib/eptag's renderer. The
// renderer is 1 bit (it draws for e-paper), and at 10 px thin strokes such
// as the stem of an i drop out, so the text is rasterised at 4x and reduced:
// each screen pixel gets its coverage, as the vector shapes of the HUD do.
// The coverage masks are cached by string (a frame draws the same strings).
constexpr int kPlainOver = 4;

struct PlainMask {
    int w = 0, h = 0, asc = 0;
    std::vector<uint8_t> a;   // coverage 0..255, w x h
};

eptag::Canvas& measureCanvas(){
    static eptag::Canvas c(1, 1);
    return c;
}

int plainWidth(const std::string& s, int size, bool bold = false){
    const double w = measureCanvas().textWidth(s, eptag::FontFace::Sans, bold, size * kPlainOver);
    return static_cast<int>(ceil(w / kPlainOver));
}

const PlainMask& plainMask(const std::string& s, int size, bool bold){
    static std::vector<std::pair<std::string, PlainMask>> cache;
    const std::string key = s + '\x01' + static_cast<char>(size) + static_cast<char>(bold ? 1 : 0);
    for (const auto& kv : cache){
        if (kv.first == key) return kv.second;
    }
    if (cache.size() >= 96) cache.erase(cache.begin(), cache.begin() + 32);
    const int S = kPlainOver;
    PlainMask m;
    m.asc = size + 1;
    m.w = plainWidth(s, size, bold) + 3;
    m.h = m.asc + static_cast<int>(ceil(size * 0.3)) + 1;
    eptag::Canvas t(m.w * S, m.h * S, eptag::Ink::White, false, false);
    t.text(1.0 * S, m.asc * S, s, eptag::FontFace::Sans, bold, size * S, eptag::Paint::Black);
    const eptag::Bitmap& b = t.bitmap();
    m.a.assign(static_cast<size_t>(m.w) * m.h, 0);
    for (int j = 0; j < m.h; j++){
        for (int i = 0; i < m.w; i++){
            int n = 0;
            for (int y = 0; y < S; y++){
                for (int x = 0; x < S; x++) n += b.get(i * S + x, j * S + y) != eptag::Ink::White;
            }
            m.a[static_cast<size_t>(j) * m.w + i] = static_cast<uint8_t>(n * 255 / (S * S));
        }
    }
    cache.push_back(std::make_pair(key, m));
    return cache.back().second;
}

// Cut to maxW (UTF-8 aware) with ".." when it does not fit
std::string plainFit(const std::string& s, int size, int maxW, bool bold = false){
    if (maxW <= 0 || plainWidth(s, size, bold) <= maxW) return s;
    std::string t = s;
    while (!t.empty()){
        size_t i = t.size() - 1;
        while (i > 0 && (static_cast<unsigned char>(t[i]) & 0xC0) == 0x80) i--;
        t.erase(i);
        if (plainWidth(t + "..", size, bold) <= maxW) break;
    }
    return t + "..";
}

void plain(Canvas& cv, const std::string& s0, int x, int baseline, int size, Color c, int maxW = 0, bool bold = false,
           int clipX0 = 0, int clipX1 = W){
    std::string s = s0;
    for (char& ch : s){
        if (ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
    }
    s = plainFit(s, size, maxW, bold);
    if (s.empty()) return;
    const PlainMask& m = plainMask(s, size, bold);
    Color* px = cv.pixels();
    clipX0 = std::max(0, clipX0);
    clipX1 = std::min(W, clipX1);
    for (int j = 0; j < m.h; j++){
        const int py = baseline - m.asc + j;
        if (py < 0 || py >= H) continue;
        for (int i = 0; i < m.w; i++){
            const int a = m.a[static_cast<size_t>(j) * m.w + i];
            const int qx = x - 1 + i;
            if (a == 0 || qx < clipX0 || qx >= clipX1) continue;
            Color& d = px[py * W + qx];
            d = blend(d, c, a);
        }
    }
}

// Wrapped plain text in a box; returns the lines drawn
int plainWrapped(Canvas& cv, const std::string& s, int x, int y, int w, int lines, int size, Color c){
    std::vector<std::string> out;
    std::string cur;
    std::string word;
    auto flush = [&](){
        if (word.empty()) return;
        const std::string tryLine = cur.empty() ? word : cur + " " + word;
        if (plainWidth(tryLine, size) <= w || cur.empty()) cur = tryLine;
        else {
            out.push_back(cur);
            cur = word;
        }
        word.clear();
    };
    for (char ch : s){
        if (ch == ' '){
            flush();
        } else if (ch == '\n'){
            flush();
            out.push_back(cur);
            cur.clear();
        } else {
            word += ch;
        }
    }
    flush();
    if (!cur.empty()) out.push_back(cur);
    const int pitch = size + 2;
    int n = 0;
    for (size_t i = 0; i < out.size() && n < lines; i++, n++){
        const bool last = n == lines - 1 && i + 1 < out.size();
        plain(cv, last ? out[i] + " .." : out[i], x, y + size + n * pitch, size, c, w);
    }
    return n;
}

// ---------------------------------------------------------------- tag pixels

Color inkColor(eptag::Ink ink){
    return ink == eptag::Ink::Black ? pal::ink : ink == eptag::Ink::Red ? pal::red
           : ink == eptag::Ink::Yellow ? pal::tagYellow : pal::paper;
}

// The drawing's view on screen: 1:1 when it fits, else a whole-number reduction
struct ViewBox {
    int x0 = 0, y0 = 0, w = 0, h = 0, scale = 1;
    int sx(int x) const { return x0 + x / scale; }
    int sy(int y) const { return y0 + y / scale; }
};

ViewBox viewBox(int dw, int dh){
    ViewBox v;
    v.scale = 1;
    while (dw / v.scale > W - 20 || dh / v.scale > kViewRows) v.scale++;
    v.w = (dw + v.scale - 1) / v.scale;
    v.h = (dh + v.scale - 1) / v.scale;
    v.x0 = (W - v.w) / 2;
    v.y0 = kViewTop + (kViewRows - v.h) / 2;
    return v;
}

// A grey tag body around the drawing, with yellow 45-degree corner marks
void tagFrame(Canvas& cv, const ViewBox& v){
    fill(cv, v.x0 - 2, v.y0 - 2, v.x0 + v.w + 2, v.y0 + v.h + 2, pal::grey);
    const float x0 = v.x0 - 2.0f, y0 = v.y0 - 2.0f, x1 = v.x0 + v.w + 2.0f, y1 = v.y0 + v.h + 2.0f;
    cv.begin(pal::yellow);
    const Vec tl[3] = {V(x0 - 3.0f, y0 + 6.0f), V(x0 - 3.0f, y0), V(x0 + 3.0f, y0)};
    const Vec br[3] = {V(x1 + 3.0f, y1 - 6.0f), V(x1 + 3.0f, y1), V(x1 - 3.0f, y1)};
    cv.poly(tl, 3);
    cv.poly(br, 3);
    cv.end();
}

void drawBitmap(Canvas& cv, const eptag::Bitmap& b, const ViewBox& v){
    Color* px = cv.pixels();
    for (int y = 0; y < v.h; y++){
        const int sy = v.y0 + y;
        if (sy < 0 || sy >= H) continue;
        for (int x = 0; x < v.w; x++){
            const int sx = v.x0 + x;
            if (sx < 0 || sx >= W) continue;
            px[sy * W + sx] = inkColor(b.get(x * v.scale, y * v.scale));
        }
    }
}

// A reduced picture of a drawing (rows: the visible ones), each screen pixel
// the average colour of its footprint, so text keeps its shape
void thumb(Canvas& cv, const eptag::Bitmap& b, int rows, int x, int y, int maxW, int maxH, int* outW = nullptr,
           int* outH = nullptr){
    if (b.empty()) return;
    const int bw = b.width(), bh = std::min(rows, b.height());
    const double s = std::min(1.0, std::min(static_cast<double>(maxW) / bw, static_cast<double>(maxH) / bh));
    const int dw = std::max(1, static_cast<int>(bw * s + 0.5)), dh = std::max(1, static_cast<int>(bh * s + 0.5));
    for (int j = 0; j < dh; j++){
        const int y0 = j * bh / dh, y1 = std::max(y0 + 1, (j + 1) * bh / dh);
        for (int i = 0; i < dw; i++){
            const int x0 = i * bw / dw, x1 = std::max(x0 + 1, (i + 1) * bw / dw);
            int r = 0, g = 0, bl = 0, n = 0;
            for (int yy = y0; yy < y1; yy++){
                for (int xx = x0; xx < x1; xx++){
                    const eptag::Ink ink = b.get(xx, yy);
                    if (ink == eptag::Ink::Black){ r += 22; g += 24; bl += 27; }
                    else if (ink == eptag::Ink::Red){ r += 200; g += 16; bl += 46; }
                    else if (ink == eptag::Ink::Yellow){ r += 227; g += 181; bl += 5; }
                    else { r += 244; g += 241; bl += 232; }
                    n++;
                }
            }
            setPx(cv, x + i, y + j, rgb(r / n, g / n, bl / n));
        }
    }
    if (outW) *outW = dw;
    if (outH) *outH = dh;
}

// ---------------------------------------------------------------- header

const char* screenTitle(const App& a){
    switch (a.screen){
        case Screen::Tags: return "TAGS";
        case Screen::Design: return "DESIGN";
        case Screen::Files:
            return a.filesPurpose == FilesPurpose::Import ? "IMPORT" : a.filesPurpose == FilesPurpose::New ? "NEW" : "OPEN";
        case Screen::Paint: return "PAINT";
        case Screen::Send: return "SEND";
        case Screen::Setup: return "TAG SETUP";
        case Screen::Help: return "KEYS";
        default: return "";
    }
}

void header(Canvas& cv, const App& a){
    const float y0 = 2.0f, y1 = 19.0f, h = y1 - y0, x1 = 76.0f;
    cv.begin(pal::yellow);
    const Vec p[4] = {V(0.0f, y0), V(x1, y0), V(x1 + h, y1), V(0.0f, y1)};
    cv.poly(p, 4);
    cv.end();
    const float base = y0 + 0.5f * (h - kBandT.cap) + kBandT.cap;
    cv.begin(pal::bezel);
    drawText(cv, "ET-01", 7.0f, base, kBandT);
    // Hazard stripes knocked out of the band's slanted end (polygons)
    const float textEnd = 7.0f + tw("ET-01", kBandT);
    for (int i = 0; i < 8; i++){
        const float in0 = 5.0f + 6.5f * i, in1 = in0 + 3.2f;
        const float xt0 = x1 - in0, xt1 = x1 - in1;
        if (xt1 < textEnd + 5.0f) break;
        const Vec s[4] = {V(xt1, y0), V(xt0, y0), V(xt0 + h, y1), V(xt1 + h, y1)};
        cv.poly(s, 4);
    }
    cv.end();
    const std::string title = screenTitle(a);
    text(cv, title, x1 + h + 7.0f, base, kBandT, pal::yellow);

    // From the right: clock, battery, then chips
    float x = W - 4.0f;
    if (a.sys.clock[0]){
        text(cv, a.sys.clock, x, base, kMid, pal::text, Align::Right);
        x -= tw(a.sys.clock, kMid) + 7.0f;
    }
    if (a.sys.battery >= 0){
        const std::string b = fmt("%d%%", a.sys.battery);
        text(cv, b, x, base - 1.0f, kLab, a.sys.battery <= 15 ? pal::warn : pal::grey, Align::Right);
        x -= tw(b, kLab) + 4.0f + 20.0f;
        batteryIcon(cv, x, base - 1.0f, a.sys.battery, a.sys.charging);
        x -= (a.sys.charging ? 7.0f : 0.0f) + 7.0f;
    }
    if (a.simulate) x -= chip(cv, "SIMULATED", x, base, pal::grey) + 4.0f;
    if (a.scanning) x -= chip(cv, fmt("SCAN %u S", a.scanElapsed / 1000), x, base, pal::yellow) + 4.0f;
    rule(cv, 4.0f, W - 4.0f, 23.5f, pal::yellow);
}

// A row of key hints at the bottom: "KEY" in yellow, then its meaning
void hints(Canvas& cv, const std::vector<std::pair<std::string, std::string>>& items, float y = 166.0f,
           float x = 4.0f){
    for (const auto& kv : items){
        const float wk = tw(kv.first, kTiny), wv = tw(kv.second, kTiny);
        if (x + wk + 4.0f + wv > W - 2.0f) break;
        text(cv, kv.first, x, y, kTiny, pal::yellow);
        text(cv, kv.second, x + wk + 4.0f, y, kTiny, pal::mid);
        x += wk + wv + 12.0f;
    }
}

// ---------------------------------------------------------------- splash

void miniTag(Canvas& cv, float x0, float y0, float x1, float y1){
    const float k = 4.0f;
    const Vec body[6] = {V(x0 + k, y0), V(x1, y0), V(x1, y1 - k), V(x1 - k, y1), V(x0, y1), V(x0, y0 + k)};
    cv.begin(pal::grey);
    cv.poly(body, 6);
    cv.end();
    const float sx0 = x0 + 5.0f, sy0 = y0 + 5.0f, sx1 = x1 - 5.0f, sy1 = y1 - 5.0f;
    cv.begin(pal::paper);
    cv.rect(sx0, sy0, sx1 - sx0, sy1 - sy0);
    cv.end();
    cv.begin(pal::ink);
    cv.rect(sx0, sy0, sx1 - sx0, (sy1 - sy0) * 0.3f);
    for (int i = 0; i < 3; i++){
        cv.rect(sx0 + 3.0f, sy0 + (sy1 - sy0) * (0.44f + i * 0.17f), (sx1 - sx0) * (0.45f - i * 0.08f), 2.5f);
    }
    cv.end();
    cv.begin(pal::red);
    cv.rect(sx0 + (sx1 - sx0) * 0.58f, sy0 + (sy1 - sy0) * 0.44f, (sx1 - sx0) * 0.42f - 3.0f, (sy1 - sy0) * 0.56f - 3.0f);
    cv.end();
}

void splash(Canvas& cv, const App& a){
    const float y0 = 30.0f, y1 = 74.0f;
    cv.begin(pal::yellow);
    const Vec b[4] = {V(0.0f, y0), V(210.0f, y0), V(254.0f, y1), V(0.0f, y1)};
    cv.poly(b, 4);
    cv.end();
    const TextStyle huge = {30.0f, 5.0f, 3.5f};
    text(cv, "ET-01", 16.0f, y0 + 37.0f, huge, pal::bezel);
    cv.begin(pal::bezel);
    for (int i = 0; i < 5; i++){
        const float x = 205.0f - 9.0f * i;
        if (x < 16.0f + tw("ET-01", huge) + 8.0f) break;
        const Vec s[4] = {V(x - 4.5f, y0), V(x, y0), V(x + 44.0f, y1), V(x + 39.5f, y1)};
        cv.poly(s, 4);
    }
    cv.end();
    miniTag(cv, 260.0f, 33.0f, 310.0f, 71.0f);
    text(cv, "E-PAPER TAGS", 16.0f, 102.0f, kBig, pal::text);
    text(cv, "GICISKY / PICKSMART TAGS  /  M5STACK CARDPUTERZERO", 16.0f, 120.0f, kTiny, pal::grey);
    rule(cv, 16.0f, 304.0f, 132.5f, pal::yellow);
    text(cv, "V" + std::string(ET01_VERSION), 304.0f, 150.0f, kLab, pal::mid, Align::Right);
    text(cv, a.simulate ? "SIMULATED TAG: NO BLUETOOTH" : "DESIGN  PAINT  PICTURES  TEMPLATES  BLE SEND", 16.0f, 150.0f,
         kTiny, a.simulate ? pal::yellow : pal::mid);
    cv.begin(pal::yellow);
    bracket(cv, 4.0f, 4.0f, 1, 1, 10.0f, 2.0f);
    bracket(cv, W - 4.0f, 4.0f, -1, 1, 10.0f, 2.0f);
    bracket(cv, 4.0f, H - 4.0f, 1, -1, 10.0f, 2.0f);
    bracket(cv, W - 4.0f, H - 4.0f, -1, -1, 10.0f, 2.0f);
    cv.end();
}

// ---------------------------------------------------------------- tags

void signalBars(Canvas& cv, float x, float base, int rssi, Color c){
    const int bars = rssi >= -60 ? 4 : rssi >= -70 ? 3 : rssi >= -80 ? 2 : rssi >= -90 ? 1 : 0;
    for (int i = 0; i < 4; i++){
        cv.begin(i < bars ? c : pal::dim);
        cv.rect(x + i * 3.0f, base - 2.0f - i * 2.0f, 2.0f, 2.0f + i * 2.0f);
        cv.end();
    }
}

void tagsScreen(Canvas& cv, App& a){
    const float colName = 10.0f, colSize = 106.0f, colRssi = 156.0f, colBat = 206.0f, colSent = 316.0f;
    const float hy = 33.0f;
    text(cv, "TAG", colName, hy, kTiny, pal::mid);
    text(cv, "SIZE", colSize, hy, kTiny, pal::mid);
    text(cv, "RSSI", colRssi, hy, kTiny, pal::mid);
    text(cv, "BAT", colBat, hy, kTiny, pal::mid);
    text(cv, "LAST SENT", colSent, hy, kTiny, pal::mid, Align::Right);
    const int n = static_cast<int>(a.tagRows.size());
    const int visible = 6;
    const int top = std::max(0, std::min(a.tagSel - visible + 1, n - visible));
    const float rh = 14.0f, ry = 36.0f;
    for (int i = 0; i < visible && top + i < n; i++){
        const int idx = top + i;
        const TagRow& r = a.tagRows[idx];
        const float y = ry + i * rh;
        const bool s = idx == a.tagSel;
        if (s) rowBar(cv, 4.0f, y, 316.0f, rh - 2.0f, pal::yellow);
        const Color tc = s ? pal::bezel : pal::text, sc = s ? pal::bezel : pal::grey;
        const float base = y + 9.5f;
        ftext(cv, r.name, colName, base, kSmall, tc, colSize - colName - 6.0f);
        text(cv, r.registered ? r.sizeText : "TYPE ?", colSize, base, kLab,
             r.registered ? sc : (s ? pal::bezel : pal::warn));
        if (r.seen){
            text(cv, fmt("%d", r.rssi), colRssi, base, kLab, sc);
            signalBars(cv, colRssi + 24.0f, base, r.rssi, s ? pal::bezel : pal::yellow);
        } else {
            text(cv, "--", colRssi, base, kLab, s ? pal::bezel : pal::dim);
        }
        text(cv, r.battery.empty() ? "--" : r.battery, colBat, base, kLab,
             !r.battery.empty() ? sc : (s ? pal::bezel : pal::dim));
        if (!r.lastSent.empty()){
            const std::string t = r.lastSentSimulated ? "SIM " + r.lastSent : r.lastSent;
            text(cv, t, colSent - 4.0f, base, kLab, sc, Align::Right);
        } else {
            text(cv, "--", colSent - 4.0f, base, kLab, s ? pal::bezel : pal::dim, Align::Right);
        }
    }
    if (n == 0) text(cv, "NO TAGS: R SCANS", 160.0f, 70.0f, kMid, pal::grey, Align::Center);
    scrollThumb(cv, 317.0f, ry, ry + visible * rh - 2.0f, n, visible, top);

    // The selected tag in detail
    panel(cv, 4.0f, 122.0f, 316.0f, 155.0f, 5.0f, pal::yellow);
    if (!a.scanError.empty()){
        text(cv, "SCAN FAILED", 12.0f, 133.0f, kLab, pal::fault);
        plainWrapped(cv, a.scanError, 76, 123, 234, 2, 11, pal::text);
    } else if (n > 0){
        const TagRow& r = a.tagRows[a.tagSel];
        ftext(cv, r.description.empty() ? r.name : r.description, 12.0f, 134.0f, kSmall, pal::text, 296.0f);
        std::string line;
        if (r.registered && r.profileOk){
            const eptag::Profile& p = r.profile;
            if (p.format == eptag::PayloadFormat::Xtek){
                line = fmt("TYPE %s  ROT %d  %s  XTEK BLOCKS", r.type.c_str(), p.rotationCcw, p.colorLetters());
            } else {
                const int parts = (p.payloadBytes() + 239) / 240;
                line = fmt("TYPE %s  ROT %d%s  %s  %s  %d PARTS", r.type.c_str(), p.rotationCcw,
                           p.mirrorX ? " MIRROR" : "", p.colorLetters(),
                           p.format == eptag::PayloadFormat::Planes ? "PLANES" : "LINES", parts);
            }
            if (p.visibleHeight > 0 && p.visibleHeight < p.height) line += fmt("  %d/%d ROWS", p.visibleHeight, p.height);
        } else if (r.registered){
            line = "TYPE " + (r.type.empty() ? std::string("?") : r.type) + ": NO PROFILE, T FIXES IT";
        } else {
            line = "SEEN BY THE SCAN, NOT IN TAGS.CONF: T SETS ITS TYPE";
        }
        ftext(cv, line, 12.0f, 148.0f, kTiny, r.registered && r.profileOk ? pal::grey : pal::warn, 296.0f);
    }
    hints(cv, {{"ENTER", "DESIGN"}, {"R", "SCAN"}, {"S", "SEND"}, {"T", "SETUP"}, {"O", "OPEN"}, {"H", "KEYS"}});
}

// ---------------------------------------------------------------- design

// Marching ants around a box (screen coordinates, outside the box)
void ants(Canvas& cv, int x0, int y0, int x1, int y1, bool phase){
    auto at = [&](int x, int y, int k){
        const bool on = ((k / 3) + (phase ? 1 : 0)) % 2 == 0;
        setPx(cv, x, y, on ? pal::yellow : pal::bezel);
    };
    int k = 0;
    for (int x = x0; x <= x1; x++) at(x, y0, k++);
    for (int y = y0 + 1; y <= y1; y++) at(x1, y, k++);
    for (int x = x1 - 1; x >= x0; x--) at(x, y1, k++);
    for (int y = y1 - 1; y > y0; y--) at(x0, y, k++);
}

void handle(Canvas& cv, int x, int y){
    fill(cv, x - 2, y - 2, x + 3, y + 3, pal::bezel);
    fill(cv, x - 1, y - 1, x + 2, y + 2, pal::yellow);
}

void designStatus(Canvas& cv, App& a){
    const eptag::Element* e = a.selected();
    const float base = static_cast<float>(kStatusBase);
    const int pbase = kStatusBase + 1;
    if (!e){
        // The design's name (as typed), then the main keys or the size warning
        std::string name = a.design.name.empty() ? (a.designPath.empty() ? "Untitled" : stem(a.designPath)) : a.design.name;
        name = plainFit(name, 10, 120);
        if (a.modified) name += "*";
        plain(cv, name, 4, pbase, 10, pal::text);
        const float x = 4.0f + plainWidth(name, 10) + 10.0f;
        if (!a.sizeMatchesTag()){
            int w, h;
            a.tagSize(w, h);
            const std::string t = fmt("%dX%d, TAG %dX%d: K FITS", a.design.width, a.design.height, w, h);
            text(cv, t, 316.0f, base, kTiny, pal::warn, Align::Right);
        } else {
            hints(cv, {{"TAB", "SELECT"}, {"A", "ADD"}, {"P", "PAINT"}, {"S", "SEND"}, {"H", "KEYS"}}, base, x);
        }
        return;
    }
    // index, type, what it holds (as typed), box, mode
    const int n = static_cast<int>(a.design.elements.size());
    const std::string idx = fmt("%d/%d", a.sel + 1, n);
    text(cv, idx, 4.0f, base, kLab, pal::yellow);
    float x = 8.0f + tw(idx, kLab);
    const std::string type = upper(eptag::elementTypeName(e->type));
    text(cv, type, x, base, kLab, pal::text);
    x += tw(type, kLab) + 6.0f;
    int bx, by, bw, bh;
    App::elementBox(*e, bx, by, bw, bh);
    const std::string geo = e->type == eptag::ElementType::Line ? fmt("%d,%d > %d,%d", e->x1, e->y1, e->x2, e->y2)
                                                                : fmt("%d,%d %dX%d", bx, by, bw, bh);
    const std::string mode = fmt("%s %dPX", a.editMode == EditMode::Move ? "MOVE" : "SIZE", a.step);
    const float wMode = chip(cv, mode, 316.0f, base + 1.0f, a.editMode == EditMode::Move ? pal::yellow : pal::grey);
    float xr = 316.0f - wMode - 6.0f;
    text(cv, geo, xr, base, kLab, pal::grey, Align::Right);
    xr -= tw(geo, kLab) + 8.0f;
    if (e->locked){
        xr -= chip(cv, "LOCKED", xr, base + 1.0f, pal::warn) + 6.0f;
    }
    const std::string content = e->type == eptag::ElementType::Text ? e->text
                                : e->type == eptag::ElementType::Bar ? e->value
                                                                     : e->id;
    if (!content.empty()) plain(cv, content, static_cast<int>(x), pbase, 10, pal::grey, static_cast<int>(xr - x));
}

void propsOverlay(Canvas& cv, App& a, const ViewBox& v){
    const eptag::Element* e = a.selected();
    // On the side away from the element, so it stays in view
    bool right = true;
    if (e){
        int bx, by, bw, bh;
        App::elementBox(*e, bx, by, bw, bh);
        right = v.sx(bx + bw / 2) < W / 2;
    }
    const float pw = 158.0f;
    const float x0 = right ? W - pw - 2.0f : 2.0f, x1 = x0 + pw, y0 = 26.0f, y1 = 155.0f;
    panel(cv, x0, y0, x1, y1, 6.0f, pal::yellow, pal::grey);
    const std::string title = e ? fmt("%s %d/%d", upper(eptag::elementTypeName(e->type)).c_str(), a.sel + 1,
                                      static_cast<int>(a.design.elements.size()))
                                : std::string("DESIGN");
    panelTitle(cv, title, x0, y0);
    const std::vector<Field> fields = fieldsFor(e);
    const int n = static_cast<int>(fields.size());
    const int visible = 9;
    if (a.propSel < a.propTop) a.propTop = a.propSel;
    if (a.propSel >= a.propTop + visible) a.propTop = a.propSel - visible + 1;
    const float rh = 11.5f, ry = y0 + 13.0f;
    for (int i = 0; i < visible && a.propTop + i < n; i++){
        const int idx = a.propTop + i;
        const Field f = fields[idx];
        const float y = ry + i * rh;
        const bool s = idx == a.propSel;
        if (s) rowBar(cv, x0 + 3.0f, y, x1 - 7.0f, rh - 1.0f, pal::yellow);
        const float base = y + 8.0f;
        text(cv, fieldLabel(f), x0 + 7.0f, base, kTiny, s ? pal::bezel : pal::mid);
        const std::string val = a.fieldValue(f);
        const float vx = x0 + 64.0f, vw = x1 - 10.0f - vx;
        if (fieldKind(f) == FieldKind::Text){
            if (val.empty()) text(cv, "-", vx, base, kLab, s ? pal::bezel : pal::dim);
            else plain(cv, val, static_cast<int>(vx), static_cast<int>(base) + 1, 11, s ? pal::bezel : pal::text,
                       static_cast<int>(vw));
        } else {
            ftext(cv, val, vx, base, kLab, s ? pal::bezel : pal::text, vw);
        }
    }
    scrollThumb(cv, x1 - 5.0f, ry, ry + visible * rh - 2.0f, n, visible, a.propTop);
    const bool choice = n > 0 && fieldKind(fields[std::max(0, std::min(a.propSel, n - 1))]) == FieldKind::Choice;
    text(cv, choice ? "Z C CHANGE  ENTER NEXT" : "Z C CHANGE  ENTER EDIT", x0 + 8.0f, y1 - 4.0f, kTiny, pal::mid);
}

void listOverlay(Canvas& cv, App& a){
    const float x0 = 14.0f, x1 = 306.0f, y0 = 27.0f, y1 = 155.0f;
    panel(cv, x0, y0, x1, y1, 6.0f, pal::yellow, pal::grey);
    panelTitle(cv, "ELEMENTS  Z C ORDER  D COPY  BKSP DELETE", x0, y0);
    const int n = static_cast<int>(a.design.elements.size()) + 1;
    const int visible = 8;
    if (a.listSel < a.listTop) a.listTop = a.listSel;
    if (a.listSel >= a.listTop + visible) a.listTop = a.listSel - visible + 1;
    const float rh = 13.5f, ry = y0 + 14.0f;
    for (int i = 0; i < visible && a.listTop + i < n; i++){
        const int idx = a.listTop + i;
        const float y = ry + i * rh;
        const bool s = idx == a.listSel;
        if (s) rowBar(cv, x0 + 4.0f, y, x1 - 10.0f, rh - 2.0f, pal::yellow);
        const float base = y + 9.0f;
        // left: the type in the HUD font, then what it holds as typed; right: its box
        std::string head, content, right;
        if (idx == 0){
            head = "DESIGN";
            content = a.design.name.empty() ? std::string("Untitled") : a.design.name;
            right = fmt("%dX%d %s", a.design.width, a.design.height, eptag::paintName(a.design.background));
        } else {
            const eptag::Element& e = a.design.elements[idx - 1];
            head = fmt("%d ", idx) + upper(eptag::elementTypeName(e.type));
            content = e.type == eptag::ElementType::Text ? e.text : e.type == eptag::ElementType::Bar ? e.value : e.id;
            int bx, by, bw, bh;
            App::elementBox(e, bx, by, bw, bh);
            right = fmt("%d,%d %dX%d", bx, by, bw, bh);
            if (!e.showIf.empty()) right = "IF " + upper(e.showIf) + "  " + right;
            if (e.locked) right = "LOCKED  " + right;
        }
        right = upper(right);
        const Color ink = s ? pal::bezel : pal::text;
        const float wr = tw(right, kTiny);
        text(cv, right, x1 - 14.0f, base, kTiny, s ? pal::bezel : pal::mid, Align::Right);
        text(cv, head, x0 + 9.0f, base, kLab, ink);
        const int cx = static_cast<int>(x0 + 9.0f + std::max(tw(head, kLab), 52.0f) + 6.0f);
        plain(cv, content, cx, static_cast<int>(base) + 1, 11, s ? pal::bezel : pal::grey,
              static_cast<int>(x1 - 22.0f - wr) - cx);
    }
    scrollThumb(cv, x1 - 5.0f, ry, ry + visible * rh - 2.0f, n, visible, a.listTop);
}

void addOverlay(Canvas& cv, App& a){
    const float x0 = 96.0f, x1 = 224.0f, y0 = 36.0f, y1 = 140.0f;
    panel(cv, x0, y0, x1, y1, 6.0f, pal::yellow, pal::grey);
    panelTitle(cv, "ADD", x0, y0);
    static const char* const kRows[6][2] = {{"T", "TEXT"}, {"R", "RECTANGLE"}, {"E", "ELLIPSE"},
                                           {"L", "LINE"}, {"B", "BAR"},       {"I", "PICTURE"}};
    for (int i = 0; i < 6; i++){
        const float y = y0 + 15.0f + i * 13.5f;
        const bool s = i == a.addSel;
        if (s) rowBar(cv, x0 + 4.0f, y, x1 - 8.0f, 11.5f, pal::yellow);
        text(cv, kRows[i][0], x0 + 12.0f, y + 9.0f, kVal, s ? pal::bezel : pal::yellow);
        text(cv, kRows[i][1], x0 + 30.0f, y + 9.0f, kVal, s ? pal::bezel : pal::text);
    }
}

void valuesOverlay(Canvas& cv, App& a){
    const float x0 = 14.0f, x1 = 306.0f, y0 = 27.0f, y1 = 155.0f;
    panel(cv, x0, y0, x1, y1, 6.0f, pal::yellow, pal::grey);
    panelTitle(cv, "VALUES  ENTER EDITS  BKSP CLEARS", x0, y0);
    const std::vector<std::string> keys = a.valueKeys();
    const int n = static_cast<int>(keys.size());
    if (n == 0){
        text(cv, "NO PLACEHOLDERS IN THIS DESIGN", 160.0f, 80.0f, kSmall, pal::text, Align::Center);
        plain(cv, "Write {key} in a text or a bar's value", 60, 102, 11, pal::grey);
        return;
    }
    const int visible = 8;
    if (a.valueSel < a.valueTop) a.valueTop = a.valueSel;
    if (a.valueSel >= a.valueTop + visible) a.valueTop = a.valueSel - visible + 1;
    const float rh = 13.5f, ry = y0 + 14.0f;
    for (int i = 0; i < visible && a.valueTop + i < n; i++){
        const int idx = a.valueTop + i;
        const float y = ry + i * rh;
        const bool s = idx == a.valueSel;
        if (s) rowBar(cv, x0 + 4.0f, y, x1 - 10.0f, rh - 2.0f, pal::yellow);
        plain(cv, "{" + keys[idx] + "}", static_cast<int>(x0) + 9, static_cast<int>(y) + 10, 11, s ? pal::bezel : pal::yellow,
              110);
        const std::string v = a.sampleValue(keys[idx]);
        if (v.empty()) text(cv, "EMPTY", x0 + 130.0f, y + 9.0f, kTiny, s ? pal::bezel : pal::dim);
        else plain(cv, v, static_cast<int>(x0) + 130, static_cast<int>(y) + 10, 11, s ? pal::bezel : pal::text, 150);
    }
    scrollThumb(cv, x1 - 5.0f, ry, ry + visible * rh - 2.0f, n, visible, a.valueTop);
}

void designScreen(Canvas& cv, App& a, bool blink){
    const eptag::Bitmap& b = a.view();
    const ViewBox v = viewBox(b.width(), b.height());
    tagFrame(cv, v);
    drawBitmap(cv, b, v);
    if (v.scale > 1) chip(cv, fmt("1:%d", v.scale), v.x0 + v.w, v.y0 + v.h + 10.0f, pal::grey);
    const eptag::Element* e = a.selected();
    if (e && a.overlay != Overlay::List){
        int bx, by, bw, bh;
        App::elementBox(*e, bx, by, bw, bh);
        const int x0 = std::max(v.x0 - 2, v.sx(bx) - 1), y0 = std::max(v.y0 - 2, v.sy(by) - 1);
        const int x1 = std::min(v.x0 + v.w + 1, v.sx(bx + bw - 1) + 1), y1 = std::min(v.y0 + v.h + 1, v.sy(by + bh - 1) + 1);
        if (x1 >= x0 && y1 >= y0){
            ants(cv, x0, y0, x1, y1, blink);
            if (a.editMode == EditMode::Size){
                if (e->type == eptag::ElementType::Line) handle(cv, v.sx(e->x2), v.sy(e->y2));
                else handle(cv, x1, y1);
            }
        }
    }
    designStatus(cv, a);
    switch (a.overlay){
        case Overlay::Props: propsOverlay(cv, a, v); break;
        case Overlay::List: listOverlay(cv, a); break;
        case Overlay::Add: addOverlay(cv, a); break;
        case Overlay::Values: valuesOverlay(cv, a); break;
        default: break;
    }
}

// ---------------------------------------------------------------- paint

const char* inkName(int ink){
    return ink == 0 ? "ERASER" : ink == 1 ? "WHITE" : ink == 3 ? "RED" : ink == 4 ? "YELLOW" : "BLACK";
}

Color inkSwatch(int ink){
    return ink == 1 ? pal::paper : ink == 3 ? pal::red : ink == 4 ? pal::tagYellow : ink == 2 ? pal::ink : pal::dim;
}

void paintScreen(Canvas& cv, App& a, bool blink){
    const eptag::Bitmap& b = a.view();
    const ViewBox v = viewBox(b.width(), b.height());
    tagFrame(cv, v);
    drawBitmap(cv, b, v);
    const int cx = v.sx(a.cursorX), cy = v.sy(a.cursorY);
    // Ticks on the grey frame at the cursor's column and row
    for (int k = 1; k <= 2; k++){
        setPx(cv, cx, v.y0 - k, pal::yellow);
        setPx(cv, cx, v.y0 + v.h - 1 + k, pal::yellow);
        setPx(cv, v.x0 - k, cy, pal::yellow);
        setPx(cv, v.x0 + v.w - 1 + k, cy, pal::yellow);
    }
    // The brush's footprint, outlined around it
    const int s = std::max(1, a.brush / v.scale), o = (s - 1) / 2;
    const Color ring = blink ? pal::yellow : pal::bezel;
    const Color ring2 = blink ? pal::bezel : pal::yellow;
    for (int i = -1; i <= s; i++){
        setPx(cv, cx - o + i, cy - o - 1, (i & 1) ? ring : ring2);
        setPx(cv, cx - o + i, cy - o + s, (i & 1) ? ring : ring2);
    }
    for (int j = 0; j < s; j++){
        setPx(cv, cx - o - 1, cy - o + j, (j & 1) ? ring2 : ring);
        setPx(cv, cx - o + s, cy - o + j, (j & 1) ? ring2 : ring);
    }
    if (a.lineAnchor){
        const int ax = v.sx(a.anchorX), ay = v.sy(a.anchorY);
        for (int d = -3; d <= 3; d++){
            setPx(cv, ax + d, ay + d, pal::yellow);
            setPx(cv, ax + d, ay - d, pal::yellow);
        }
    }
    // A 4x loupe in the corner away from the cursor
    const int L = 11, k = 4, lw = L * k;
    const int lx = cx < W / 2 ? v.x0 + v.w - lw - 3 : v.x0 + 3;
    const int ly = cy < v.y0 + v.h / 2 ? v.y0 + v.h - lw - 3 : v.y0 + 3;
    fill(cv, lx - 3, ly - 3, lx + lw + 3, ly + lw + 3, pal::yellow);
    fill(cv, lx - 2, ly - 2, lx + lw + 2, ly + lw + 2, pal::bezel);
    for (int j = 0; j < L; j++){
        for (int i = 0; i < L; i++){
            const int px = a.cursorX - L / 2 + i, py = a.cursorY - L / 2 + j;
            const bool inside = px >= 0 && py >= 0 && px < b.width() && py < b.height();
            fill(cv, lx + i * k, ly + j * k, lx + i * k + k, ly + j * k + k, inside ? inkColor(b.get(px, py)) : pal::face);
        }
    }
    const int c0 = lx + (L / 2) * k, r0 = ly + (L / 2) * k;
    for (int t = -1; t <= k; t++){
        setPx(cv, c0 + t, r0 - 1, pal::yellow);
        setPx(cv, c0 + t, r0 + k, pal::yellow);
        setPx(cv, c0 - 1, r0 + t, pal::yellow);
        setPx(cv, c0 + k, r0 + t, pal::yellow);
    }
    // Status: position, ink, brush, pen
    const float base = static_cast<float>(kStatusBase);
    const std::string pos = fmt("X %d  Y %d", a.cursorX, a.cursorY);
    text(cv, pos, 4.0f, base, kLab, pal::text);
    float x = 74.0f;
    fill(cv, static_cast<int>(x), static_cast<int>(base) - 7, static_cast<int>(x) + 8, static_cast<int>(base) + 1, pal::grey);
    fill(cv, static_cast<int>(x) + 1, static_cast<int>(base) - 6, static_cast<int>(x) + 7, static_cast<int>(base), inkSwatch(a.ink));
    text(cv, inkName(a.ink), x + 12.0f, base, kLab, pal::text);
    x += 12.0f + tw(inkName(a.ink), kLab) + 10.0f;
    const std::string br = fmt("BRUSH %d", a.brush);
    text(cv, br, x, base, kLab, pal::grey);
    x += tw(br, kLab) + 10.0f;
    const std::string st = fmt("STEP %d", a.step);
    text(cv, st, x, base, kLab, pal::grey);
    chip(cv, a.penDown ? "PEN DOWN" : "PEN UP", 316.0f, base + 1.0f, a.penDown ? pal::yellow : pal::grey);
}

// ---------------------------------------------------------------- files

void filesScreen(Canvas& cv, App& a){
    static const char* const kTabs[3] = {"DESIGNS", "IMAGES", "TEMPLATES"};
    float x = 4.0f;
    for (int t = 0; t < 3; t++){
        const bool on = static_cast<int>(a.filesTab) == t;
        const std::string label = fmt("%s %d", kTabs[t], static_cast<int>(a.files[t].size()));
        const float w = tw(label, kLab) + 14.0f;
        const Vec p[5] = {V(x + 4.0f, 27.0f), V(x + w, 27.0f), V(x + w, 35.0f), V(x + w - 4.0f, 39.0f), V(x, 39.0f)};
        cv.begin(on ? pal::yellow : pal::panel);
        cv.poly(p, 5);
        cv.end();
        text(cv, label, x + 7.0f, 36.5f, kLab, on ? pal::bezel : pal::grey);
        x += w + 4.0f;
    }
    const int t = static_cast<int>(a.filesTab);
    const std::vector<FileItem>& list = a.files[t];
    const int n = static_cast<int>(list.size());
    const float lx0 = 4.0f, lx1 = 180.0f, ry = 43.0f, rh = 12.5f;
    const int visible = 9;
    int& top = a.filesTop[t];
    const int sel = a.filesSel[t];
    if (sel < top) top = sel;
    if (sel >= top + visible) top = sel - visible + 1;
    for (int i = 0; i < visible && top + i < n; i++){
        const int idx = top + i;
        const float y = ry + i * rh;
        const bool s = idx == sel;
        if (s) rowBar(cv, lx0, y, lx1 - 4.0f, rh - 1.5f, pal::yellow);
        plain(cv, list[idx].name, static_cast<int>(lx0) + 5, static_cast<int>(y) + 9, 11, s ? pal::bezel : pal::text,
              static_cast<int>(lx1 - lx0) - 14);
    }
    scrollThumb(cv, lx1 - 2.0f, ry, ry + visible * rh - 2.0f, n, visible, top);
    if (n == 0){
        const char* msg = a.filesTab == FilesTab::Images ? "NO PICTURES YET" : "NO DESIGNS YET";
        text(cv, msg, lx0 + 6.0f, 62.0f, kSmall, pal::grey);
        plain(cv, a.filesTab == FilesTab::Images ? "Copy PNG, JPEG, BMP or GIF files to" : "W in DESIGN saves to", 10, 82,
              11, pal::mid);
        plain(cv, a.filesTab == FilesTab::Images ? "~/et01/images" : "~/et01/designs", 10, 96, 11, pal::yellow);
    }

    // The selected file as the tag would show it
    const float px0 = 186.0f, px1 = 316.0f;
    panel(cv, px0, 42.0f, px1, 155.0f, 5.0f, pal::yellow);
    if (n > 0){
        const eptag::Bitmap& b = a.filesPreview();
        int tw0 = 0, th0 = 0;
        if (!b.empty()){
            thumb(cv, b, b.height(), static_cast<int>(px0) + 5, 49, static_cast<int>(px1 - px0) - 10, 64, &tw0, &th0);
        } else {
            text(cv, "NO PREVIEW", (px0 + px1) / 2, 80.0f, kLab, pal::warn, Align::Center);
            th0 = 40;
        }
        const FileItem& it = list[sel];
        float y = 49.0f + th0 + 12.0f;
        ftext(cv, it.info, px0 + 6.0f, y, kTiny, pal::grey, px1 - px0 - 12.0f);
        y += 11.0f;
        if (!it.path.empty()){
            plain(cv, baseName(it.path), static_cast<int>(px0) + 6, static_cast<int>(y) + 1, 11, pal::text,
                  static_cast<int>(px1 - px0) - 12);
            y += 12.0f;
        }
        const char* what = a.filesTab == FilesTab::Designs ? "ENTER OPENS"
                           : a.filesTab == FilesTab::Templates ? "ENTER: A NEW DESIGN"
                           : a.filesPurpose == FilesPurpose::Import ? "ENTER ADDS IT" : "ENTER: A NEW DESIGN";
        text(cv, what, px0 + 6.0f, 151.0f, kTiny, pal::yellow);
    }
    hints(cv, {{"Z C", "TABS"}, {"ENTER", "USE"}, {"BKSP", "DELETE"}, {"R", "REFRESH"}, {"ESC", "BACK"}});
}

// ---------------------------------------------------------------- send

void sendScreen(Canvas& cv, App& a, bool blink){
    const SendView& s = a.send;
    const int rows = s.profile.visibleHeight > 0 ? s.profile.visibleHeight : s.profile.height;
    int tw0 = 0, th0 = 0;
    fill(cv, 4, 28, 156, 28 + 2, pal::bezel);
    thumb(cv, s.drawing, rows, 6, 31, 148, 74, &tw0, &th0);
    // grey tag body around the preview
    const int fx0 = 4, fy0 = 29, fx1 = 6 + tw0 + 2, fy1 = 31 + th0 + 2;
    for (int x = fx0; x < fx1; x++){
        setPx(cv, x, fy0, pal::grey);
        setPx(cv, x, fy0 + 1, pal::grey);
        setPx(cv, x, fy1 - 2, pal::grey);
        setPx(cv, x, fy1 - 1, pal::grey);
    }
    for (int y = fy0; y < fy1; y++){
        setPx(cv, fx0, y, pal::grey);
        setPx(cv, fx0 + 1, y, pal::grey);
        setPx(cv, fx1 - 2, y, pal::grey);
        setPx(cv, fx1 - 1, y, pal::grey);
    }
    // The target and what goes
    const float rx = 164.0f;
    text(cv, "TAG", rx, 36.0f, kTiny, pal::mid);
    ftext(cv, s.tag, rx + 24.0f, 36.0f, kSmall, pal::yellow, W - rx - 28.0f);
    text(cv, "SENDS", rx, 50.0f, kTiny, pal::mid);
    ftext(cv, s.what, rx + 34.0f, 50.0f, kLab, pal::text, W - rx - 38.0f);
    const int parts = (static_cast<int>(s.payloadBytes) + 239) / 240;
    text(cv, fmt("%dX%d  %u B  %d PARTS", s.profile.width, rows, static_cast<unsigned>(s.payloadBytes), parts), rx, 63.0f,
         kTiny, pal::grey);
    if (s.simulated) chipL(cv, "SIMULATED TAG", rx, 78.0f, pal::grey);

    // The steps
    static const char* const kSteps[5] = {"SCAN", "CONNECT", "UPLOAD", "CLOSE", "DONE"};
    int cur = -1;
    switch (s.phase){
        case eptag::SendPhase::Preparing:
        case eptag::SendPhase::Scanning: cur = 0; break;
        case eptag::SendPhase::Connecting: cur = 1; break;
        case eptag::SendPhase::Uploading: cur = 2; break;
        case eptag::SendPhase::Closing: cur = 3; break;
        case eptag::SendPhase::Done: cur = 4; break;
        default: cur = -1; break;
    }
    if (s.state == SendState::Ready) cur = -2;
    float x = 4.0f;
    const float sy0 = 112.0f, sy1 = 124.0f;
    for (int i = 0; i < 5; i++){
        const float w = tw(kSteps[i], kTiny) + 16.0f;
        const bool done = s.state == SendState::Done || (cur >= 0 && i < cur);
        const bool now = cur == i && s.state == SendState::Running;
        Color body = pal::panel, ink = pal::mid;
        if (done){ body = pal::grey; ink = pal::bezel; }
        if (now){ body = blink ? pal::yellow : rgb(200, 160, 0); ink = pal::bezel; }
        if (s.state == SendState::Done && i == 4){ body = pal::yellow; ink = pal::bezel; }
        const Vec p[6] = {V(x, sy0), V(x + w - 5.0f, sy0), V(x + w + 1.0f, (sy0 + sy1) / 2), V(x + w - 5.0f, sy1),
                          V(x, sy1), V(x + 6.0f, (sy0 + sy1) / 2)};
        cv.begin(body);
        cv.poly(p, 6);
        cv.end();
        text(cv, kSteps[i], x + 9.0f, sy1 - 3.0f, kTiny, ink);
        x += w + 2.0f;
    }
    // Parts
    const float py = 129.0f;
    const int count = s.partCount > 0 ? s.partCount : parts;
    const float frac = count > 0 ? static_cast<float>(s.state == SendState::Done ? count : s.part) / count : 0.0f;
    segBar(cv, 4.0f, 236.0f, py, 6.0f, std::max(1, std::min(count, 40)), frac,
           s.state == SendState::Failed ? pal::fault : pal::yellow);
    text(cv, fmt("%d/%d", s.state == SendState::Done ? count : s.part, count), 316.0f, py + 6.5f, kLab, pal::text,
         Align::Right);

    // Message, result or error
    switch (s.state){
        case SendState::Ready:
            text(cv, "READY", 4.0f, 152.0f, kSmall, pal::yellow);
            plain(cv, s.simulated ? "Nothing goes on air: the tag is simulated." : "The tag must be near and awake.", 56, 153,
                  11, pal::grey, 258);
            hints(cv, {{"ENTER", "SEND"}, {"ESC", "BACK"}, {"H", "KEYS"}});
            break;
        case SendState::Running:
            plain(cv, s.message, 4, 152, 11, pal::text, 312);
            text(cv, fmt("SENDING  %.0f S", s.elapsedMs / 1000.0), 4.0f, 166.0f, kTiny, pal::mid);
            if (s.resends > 0) text(cv, fmt("%d PART%s RESENT", s.resends, s.resends == 1 ? "" : "S"), 316.0f, 166.0f, kTiny,
                                    pal::warn, Align::Right);
            break;
        case SendState::Done:
            text(cv, "SENT", 4.0f, 152.0f, kSmall, pal::yellow);
            plain(cv, s.simulated ? "The simulated tag received the image."
                                  : s.profile.protocol() == eptag::Protocol::Xte ? "The tag refreshes now."
                                  : (s.linkClosed ? "The tag refreshes now (15-30 s)." : "Sent; the link may still be up."),
                  44, 153, 11, pal::text, 270);
            hints(cv, {{"ENTER", "BACK"}, {"S", "SEND AGAIN"}});
            if (s.elapsedMs >= 100)
                text(cv, s.resends > 0 ? fmt("%.1f S, %d RESENT", s.elapsedMs / 1000.0, s.resends)
                                       : fmt("%.1f S", s.elapsedMs / 1000.0),
                     316.0f, 166.0f, kTiny, pal::mid, Align::Right);
            break;
        case SendState::Failed: {
            fill(cv, 0, 106, W, H, pal::bezel);
            cv.begin(pal::fault);
            cv.rect(4.0f, 108.0f, 3.0f, 60.0f);
            cv.end();
            text(cv, "FAILED", 12.0f, 116.0f, kSmall, pal::fault);
            text(cv, "ENTER BACK  S TRY AGAIN", 316.0f, 116.0f, kTiny, pal::yellow, Align::Right);
            plainWrapped(cv, s.error, 12, 116, 302, 4, 11, pal::text);
            break;
        }
    }
}

// ---------------------------------------------------------------- setup

void setupScreen(Canvas& cv, App& a){
    const eptag::TagEntry& t = a.setupTag;
    ftext(cv, t.name, 4.0f, 37.0f, kMid, pal::yellow, 200.0f);
    if (a.setupModified) chip(cv, "UNSAVED", 316.0f, 37.0f, pal::yellow);
    const int n = static_cast<int>(SetupRow::Count);
    for (int i = 0; i < n; i++){
        const SetupRow r = static_cast<SetupRow>(i);
        const float y = 52.0f + i * 12.5f;
        const bool sel = i == a.setupSel;
        if (sel){
            cv.begin(pal::yellow);
            const Vec m[3] = {V(4.0f, y - 7.0f), V(9.0f, y - 3.5f), V(4.0f, y)};
            cv.poly(m, 3);
            cv.end();
        }
        text(cv, setupLabel(r), 14.0f, y, kSmall, sel ? pal::text : pal::grey);
        const Color vc = sel ? pal::yellow : pal::text;
        switch (r){
            case SetupRow::Description:
                if (t.description.empty()) text(cv, "-", 314.0f, y, kSmall, pal::dim, Align::Right);
                else{
                    const std::string d = plainFit(t.description, 11, 180);
                    plain(cv, d, 314 - plainWidth(d, 11), static_cast<int>(y) + 1, 11, vc);
                }
                break;
            case SetupRow::Type: text(cv, t.type.empty() ? "?" : upper(t.type), 314.0f, y, kSmall, t.type.empty() ? pal::warn : vc, Align::Right); break;
            case SetupRow::Mirror:
                text(cv, t.mirror == eptag::Tri::Auto ? "AUTO" : t.mirror == eptag::Tri::On ? "ON" : "OFF", 314.0f, y, kSmall, vc,
                     Align::Right);
                break;
            case SetupRow::Shift: text(cv, fmt("%d", t.shift), 314.0f, y, kSmall, vc, Align::Right); break;
            case SetupRow::Invert: text(cv, t.invert ? "ON" : "OFF", 314.0f, y, kSmall, vc, Align::Right); break;
            case SetupRow::Resolution:
                text(cv, t.resolution.empty() ? "FROM THE TYPE" : upper(t.resolution), 314.0f, y, kSmall, vc, Align::Right);
                break;
            case SetupRow::AddressType:
                text(cv, t.addressType == "random" ? "RANDOM" : "PUBLIC", 314.0f, y, kSmall, vc, Align::Right);
                break;
            default: break;
        }
    }
    cv.begin(pal::dim);
    cv.line(V(4.0f, 141.5f), V(316.0f, 141.5f), 1.0f);
    cv.end();
    eptag::Profile p;
    std::string origin, err;
    if (t.profile(p, &origin, &err)){
        const int v = p.visibleHeight > 0 ? p.visibleHeight : p.height;
        std::string line = fmt("%dX%d ROT %d%s%s %s %s", p.width, v, p.rotationCcw, p.mirrorX ? " MIRROR X" : "",
                               p.mirrorY ? " MIRROR Y" : "", p.colorLetters(),
                               p.format == eptag::PayloadFormat::Planes ? "PLANES"
                               : p.format == eptag::PayloadFormat::Lines ? "LINES" : "XTEK");
        uint64_t addr = 0;
        bool rnd = true;
        if (t.resolveAddress(addr, rnd)) line += "  " + eptag::formatAddress(addr);
        ftext(cv, line, 4.0f, 152.0f, kTiny, pal::grey, 312.0f);
    } else {
        ftext(cv, err, 4.0f, 152.0f, kTiny, pal::warn, 312.0f);
    }
    hints(cv, {{"Z C", "CHANGE"}, {"ENTER", "EDIT"}, {"T", "TEST PATTERN"}, {"ESC", "SAVE"}});
}

// ---------------------------------------------------------------- help

struct KeyLine {
    const char* k;
    const char* v;
};

void helpScreen(Canvas& cv, const App& a){
    static const KeyLine kTags[] = {{"F X", "SELECT A TAG"},     {"ENTER", "DESIGN"},        {"R", "SCAN 10 S"},
                                    {"S", "SEND THE DESIGN"},    {"P", "SEND TEST PATTERN"}, {"T", "TAG SETUP"},
                                    {"O", "OPEN A FILE"},        {"N", "NEW DESIGN"},        {"BKSP", "REMOVE THE TAG"},
                                    {"ESC", "BACK TO THE MENU"}};
    static const KeyLine kDesign[] = {{"ARROWS", "MOVE / RESIZE"}, {"M", "MOVE OR RESIZE"},  {"G", "STEP 1 / 8 PX"},
                                      {"TAB [ ]", "SELECT"},       {"ENTER", "PROPERTIES"}, {"L", "ELEMENT LIST"},
                                      {"A", "ADD ELEMENT"},        {"V", "PLACEHOLDERS"},  {"D", "DUPLICATE"},
                                      {"BKSP", "DELETE"},          {"U Y", "UNDO / REDO"},  {"P", "PAINT"},
                                      {"I", "IMPORT PICTURE"},     {"O N", "OPEN / NEW"},   {"W", "SAVE AS"},
                                      {"K", "FIT TO THE TAG"},     {"S", "SEND"},           {"ESC", "BACK TO TAGS"}};
    static const KeyLine kFiles[] = {{"Z C", "TABS"},           {"F X", "SELECT"},       {"ENTER", "OPEN / ADD / NEW"},
                                     {"BKSP", "DELETE FILE"},   {"R", "REFRESH"},        {"ESC", "BACK"}};
    static const KeyLine kPaint[] = {{"ARROWS", "MOVE THE CURSOR"}, {"SPACE", "PEN DOWN / UP"}, {"ENTER", "ONE DOT"},
                                     {"1 2", "BLACK / WHITE"},      {"3 4", "RED / YELLOW"},    {"0 E", "ERASER"},
                                     {"B", "BRUSH 1-8"},
                                     {"L", "LINE: L, MOVE, L"},     {"K", "FILL"},              {"G", "STEP 1 / 8 PX"},
                                     {"U Y", "UNDO / REDO"},        {"BKSP", "CLEAR PAINT"},    {"ESC", "BACK TO DESIGN"}};
    static const KeyLine kSend[] = {{"ENTER", "SEND / BACK"}, {"S", "SEND AGAIN"}, {"ESC", "BACK"}};
    static const KeyLine kSetup[] = {{"F X", "SELECT A ROW"}, {"Z C", "CHANGE"},       {"ENTER", "EDIT / TOGGLE"},
                                     {"T", "TEST PATTERN"},   {"ESC", "SAVE AND BACK"}};
    const KeyLine* lines = kTags;
    int n = 10;
    const char* title = "TAGS";
    switch (a.helpFrom){
        case Screen::Design: lines = kDesign; n = 18; title = "DESIGN"; break;
        case Screen::Files: lines = kFiles; n = 6; title = "FILES"; break;
        case Screen::Paint: lines = kPaint; n = 13; title = "PAINT"; break;
        case Screen::Send: lines = kSend; n = 3; title = "SEND"; break;
        case Screen::Setup: lines = kSetup; n = 5; title = "TAG SETUP"; break;
        default: break;
    }
    panel(cv, 4.0f, 27.0f, W - 4.0f, 143.0f, 6.0f, pal::yellow, pal::grey);
    panelTitle(cv, std::string("KEYS: ") + title, 4.0f, 27.0f);
    const int perCol = 9;
    for (int i = 0; i < n; i++){
        const int col = i / perCol, row = i % perCol;
        const float x = col == 0 ? 14.0f : 166.0f;
        const float y = 49.0f + row * 10.5f;
        text(cv, lines[i].k, x, y, kLab, pal::yellow);
        text(cv, lines[i].v, x + 46.0f, y, kLab, pal::text);
    }
    text(cv, "NAVIGATION: F X Z C ARE ARROWS, LETTERS ARE COMMANDS", 6.0f, 154.0f, kTiny, pal::grey);
    text(cv, "TEXT ENTRY: KEYS TYPE, ENTER OK, ESC CANCEL, TAB CAPS", 6.0f, 165.0f, kTiny, pal::grey);
}

// ---------------------------------------------------------------- text entry, toast, confirm

void entryPanel(Canvas& cv, const App& a, bool blink){
    const TextEntry& e = a.entry;
    const float x0 = 2.0f, x1 = W - 2.0f, y0 = 118.0f, y1 = 168.0f;
    panel(cv, x0, y0, x1, y1, 6.0f, pal::yellow, pal::yellow, pal::bezel);
    panelTitle(cv, e.label, x0, y0);
    chip(cv, e.caps ? "TEXT ENTRY  CAPS" : "TEXT ENTRY", x1 - 6.0f, y0 + 10.0f, pal::yellow);
    // The text, with line breaks shown as a mark, scrolled to keep the caret in view
    const int size = 14, base = static_cast<int>(y0) + 31, fx0 = static_cast<int>(x0) + 8, fx1 = static_cast<int>(x1) - 8;
    std::string shown, before;
    for (size_t i = 0; i < e.text.size(); i++){
        const char c = e.text[i];
        const std::string piece = c == '\n' ? std::string("\xC2\xB6") : std::string(1, c);   // U+00B6
        shown += piece;
        if (i < e.caret) before += piece;
    }
    const int caretX = plainWidth(before, size);
    const int room = fx1 - fx0 - 4;
    const int scroll = caretX > room ? caretX - room : 0;
    fill(cv, fx0 - 2, base - size - 2, fx1 + 2, base + 5, pal::face);
    plain(cv, shown, fx0 - scroll, base, size, pal::text, 0, false, fx0, fx1);
    // The caret stays visible: yellow and grey in turn
    const int cx = fx0 - scroll + caretX;
    fill(cv, cx, base - size + 1, cx + 2, base + 3, blink ? pal::yellow : pal::mid);
    std::vector<std::pair<std::string, std::string>> h = {{"ENTER", "OK"}, {"ESC", "CANCEL"}, {"TAB", "CAPITALS"}};
    if (e.multiline) h.push_back(std::make_pair(std::string("SHIFT+ENTER"), std::string("NEW LINE")));
    if (e.numeric) h.push_back(std::make_pair(std::string("0-9 -"), std::string("NUMBER")));
    float x = 10.0f;
    for (const auto& kv : h){
        const float wk = tw(kv.first, kTiny), wv = tw(kv.second, kTiny);
        if (x + wk + wv + 4.0f > x1 - 8.0f) break;
        text(cv, kv.first, x, y1 - 6.0f, kTiny, pal::yellow);
        text(cv, kv.second, x + wk + 4.0f, y1 - 6.0f, kTiny, pal::mid);
        x += wk + wv + 12.0f;
    }
}

void toastBox(Canvas& cv, const App& a){
    if (a.toast.text.empty()) return;
    const std::string t = fitText(a.toast.text, kSmall, 290.0f);
    const float w = tw(t, kSmall) + 16.0f;
    const float x0 = 0.5f * (W - w), x1 = x0 + w;
    const Color c = a.toast.warn ? pal::warn : pal::yellow;
    panel(cv, x0, 53.0f, x1, 67.0f, 4.0f, c, c);
    text(cv, t, 0.5f * W, 63.5f, kSmall, a.toast.warn ? pal::warn : pal::text, Align::Center);
}

void confirmBox(Canvas& cv, const App& a){
    if (!a.confirm.active) return;
    panel(cv, 20.0f, 52.0f, 300.0f, 112.0f, 6.0f, pal::warn, pal::warn);
    hazard(cv, 21.0f, 53.0f, 299.0f, 58.0f, pal::yellow);
    ftext(cv, a.confirm.text, 160.0f, 78.0f, kSmall, pal::text, 270.0f, Align::Center);
    text(cv, a.confirm.yes, 100.0f, 100.0f, kLab, pal::yellow, Align::Center);
    text(cv, "ESC KEEPS", 220.0f, 100.0f, kLab, pal::grey, Align::Center);
}

}  // namespace

void drawApp(Canvas& cv, App& a, bool blink){
    cv.clear(pal::bezel);
    if (a.screen == Screen::Splash){
        splash(cv, a);
        toastBox(cv, a);
        return;
    }
    header(cv, a);
    switch (a.screen){
        case Screen::Tags: tagsScreen(cv, a); break;
        case Screen::Design: designScreen(cv, a, blink); break;
        case Screen::Files: filesScreen(cv, a); break;
        case Screen::Paint: paintScreen(cv, a, blink); break;
        case Screen::Send: sendScreen(cv, a, blink); break;
        case Screen::Setup: setupScreen(cv, a); break;
        case Screen::Help: helpScreen(cv, a); break;
        default: break;
    }
    if (a.entry.active) entryPanel(cv, a, blink);
    confirmBox(cv, a);
    toastBox(cv, a);
}

void drawIcon(Canvas& cv, Color background){
    cv.clear(background);
    const float c = 16.0f;
    // The graphite tile with 45-degree cuts
    const Vec plate[6] = {V(4.0f + c, 4.0f), V(96.0f, 4.0f), V(96.0f, 96.0f - c), V(96.0f - c, 96.0f), V(4.0f, 96.0f),
                          V(4.0f, 4.0f + c)};
    cv.begin(pal::face);
    cv.poly(plate, 6);
    cv.end();
    cv.begin(pal::dim);
    const Vec o[7] = {V(4.0f + c, 5.0f), V(95.0f, 5.0f), V(95.0f, 96.0f - c), V(96.0f - c, 95.0f), V(5.0f, 95.0f),
                      V(5.0f, 4.0f + c), V(4.0f + c, 5.0f)};
    cv.stroke(o, 7, 2.0f);
    cv.end();
    // The yellow band with ET-01 knocked out
    cv.begin(pal::yellow);
    const Vec band[4] = {V(4.0f + c * 0.75f, 13.0f), V(78.0f, 13.0f), V(90.0f, 29.0f), V(4.0f + c * 0.75f - 0.0f, 29.0f)};
    cv.poly(band, 4);
    cv.end();
    const TextStyle t = {11.0f, 2.4f, 1.6f};
    text(cv, "ET-01", 18.0f, 26.5f, t, pal::bezel);
    // The tag: a grey body (printed parts are grey) with the paper screen
    const float x0 = 12.0f, y0 = 38.0f, x1 = 88.0f, y1 = 84.0f, k = 5.0f;
    const Vec body[6] = {V(x0 + k, y0), V(x1, y0), V(x1, y1 - k), V(x1 - k, y1), V(x0, y1), V(x0, y0 + k)};
    cv.begin(pal::grey);
    cv.poly(body, 6);
    cv.end();
    const float sx0 = x0 + 5.0f, sy0 = y0 + 5.0f, sx1 = x1 - 5.0f, sy1 = y1 - 5.0f;
    cv.begin(pal::paper);
    cv.rect(sx0, sy0, sx1 - sx0, sy1 - sy0);
    cv.end();
    cv.begin(pal::ink);
    cv.rect(sx0, sy0, sx1 - sx0, (sy1 - sy0) * 0.30f);
    for (int i = 0; i < 3; i++){
        cv.rect(sx0 + 3.0f, sy0 + (sy1 - sy0) * (0.44f + i * 0.17f), (sx1 - sx0) * (0.45f - i * 0.08f), 3.0f);
    }
    cv.end();
    cv.begin(pal::red);
    cv.rect(sx0 + (sx1 - sx0) * 0.57f, sy0 + (sy1 - sy0) * 0.43f, (sx1 - sx0) * 0.43f - 3.0f, (sy1 - sy0) * 0.57f - 3.0f);
    cv.end();
    // A yellow livery stroke under the tag, with a 45-degree end
    cv.begin(pal::yellow);
    const Vec liv[4] = {V(12.0f, 88.0f), V(62.0f, 88.0f), V(58.0f, 92.0f), V(12.0f, 92.0f)};
    cv.poly(liv, 4);
    cv.end();
}

}  // namespace et
