#pragma once

// The CardputerZero's hardware through Linux: the framebuffer (ST7789V3,
// 320 x 170), the keyboard (evdev), the battery and the clock. The launcher
// (APPLaunch) stops drawing while an app runs: the app owns the framebuffer
// until it exits. The framebuffer code is SP-01's (HM-01's before it, which
// ran on the device); the keyboard adds what text entry needs: the whole US
// layout with shift and Caps Lock, and Fn + ; . , / as arrows.

#include <stdint.h>

#include <string>
#include <vector>

#include "app.h"

namespace et {

// ---------------------------------------------------------------- framebuffer

class Framebuffer {
public:
    ~Framebuffer(){ close(); }
    // path: a device, or "" to take the first /dev/fbN that is 320 x 170
    // (or 170 x 320), else /dev/fb0. rotate: 0, 90 or 270; -1 = from its shape.
    bool open(const std::string& path, int rotate);
    void close();
    // Copies a w x h native RGB565 frame to the screen, converting the format
    void push(const uint16_t* px, int w, int h);
    std::string describe() const;

private:
    int      fd_ = -1;
    uint8_t* mem_ = nullptr;
    size_t   len_ = 0;
    int      xres_ = 0, yres_ = 0, bpp_ = 0, stride_ = 0;
    int      rshift_ = 11, gshift_ = 5, bshift_ = 0;
    bool     bgr_ = false;
    int      rotate_ = 0;
    std::string path_;
};

// ---------------------------------------------------------------- keyboard

// Every input device with ESC and letter keys. Not grabbed: the launcher
// keeps reading ESC.
class Keyboard {
public:
    ~Keyboard(){ close(); }
    bool open();
    void close();
    // The next key press (Key::None when there is none). Letters, digits and
    // symbols arrive as Key::Char with shift and Caps Lock applied (f, x, z
    // and c carry the arrow they stand for in navigation mode). Held keys
    // repeat (KeyEvent::repeat), except ESC, Enter and Tab; the app decides
    // which repeats it takes.
    KeyEvent poll();
    int  devices() const { return static_cast<int>(fds_.size()); }
    // Names of the devices opened (--info)
    std::vector<std::string> names() const { return names_; }

    // The translation itself, for the tests: code (linux/input.h), value
    // (1 press, 2 repeat, 0 release). Returns Key::None for keys it ignores.
    KeyEvent translate(int code, int value);

private:
    std::vector<int> fds_;
    std::vector<std::string> names_;
    bool shift_ = false, fn_ = false, caps_ = false, ctrl_ = false;
};

// ---------------------------------------------------------------- system

SysInfo readSystem();   // battery and clock

}  // namespace et
