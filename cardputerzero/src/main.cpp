// ET-01 E-Paper Tags (et01) for the M5Stack CardputerZero: the app in the
// launcher, and the eptag command line in the same binary.
//
//   et01                 the app (framebuffer + keyboard + Bluetooth)
//   et01 --simulate      the app with a simulated tag (no radio)
//   et01 --selftest      the app's logic tests (no screen)
//   et01 --previews DIR [--icon PATH]   the screens as PNG (a PC is enough)
//   et01 --info          what it finds: screen, keyboards, battery, files
//   et01 --keytest       prints the keys as the app reads them (ESC x3 ends)
//   eptag ... / et01 list|send|render|tags|help|version ...   the command line

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app.h"
#include "cli.h"
#include "modes.h"
#include "platform.h"
#include "radio.h"
#include "ui.h"

#ifndef ET01_VERSION
#define ET01_VERSION "0.0.0"
#endif

namespace {

volatile sig_atomic_t g_quit = 0;

void onSignal(int){
    g_quit = 1;
}

uint32_t millis(){
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint32_t>(ts.tv_sec * 1000ull + ts.tv_nsec / 1000000ull);
}

void sleepMs(int ms){
    timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    nanosleep(&ts, nullptr);
}

std::string baseNameOf(const char* p){
    const char* s = strrchr(p, '/');
    return s ? s + 1 : p;
}

bool isCommandWord(const std::string& a){
    static const char* const kWords[] = {"list", "send", "render", "tags", "help", "version"};
    for (const char* w : kWords){
        if (a == w) return true;
    }
    return false;
}

void usage(){
    printf("ET-01 E-Paper Tags %s for the M5Stack CardputerZero.\n"
           "  (no option)          the app: design, paint and send to Gicisky / PICKSMART tags\n"
           "  --simulate           the app with a simulated tag (nothing on air)\n"
           "  --fb <device>        framebuffer (default: the first 320x170 one)\n"
           "  --rotate <deg>       0, 90 or 270 (default: from the panel's shape)\n"
           "  --info               screen, keyboards, battery and the files it uses\n"
           "  --keytest            prints each key as the app reads it (ESC three times ends)\n"
           "  --selftest           the app's logic tests\n"
           "  --previews <dir> [--icon <png>]   the screens as PNG files\n"
           "  --version\n"
           "The command line: et01 <list|send|render|tags|help> ..., or run it as eptag.\n"
           "Keys: F X Z C or the arrows move, letters are commands, H shows the keys of each\n"
           "screen, ESC goes back (from TAGS: to the launcher).\n",
           ET01_VERSION);
}

int info(const std::string& fbPath, int rotate){
    et::Framebuffer f;
    const bool ok = f.open(fbPath, rotate);
    printf("et01 %s (eptag %s)\n", ET01_VERSION, EPTAG_VERSION);
    printf("framebuffer: %s\n", ok ? f.describe().c_str() : "none");
    et::Keyboard k;
    k.open();
    printf("keyboards: %d\n", k.devices());
    for (const std::string& n : k.names()) printf("  %s\n", n.c_str());
    const et::SysInfo s = et::readSystem();
    printf("battery: %d%%%s  clock: %s\n", s.battery, s.charging ? " charging" : "", s.clock[0] ? s.clock : "(not set)");
    const et::Paths p = et::Paths::fromEnvironment();
    printf("designs: %s\nimages: %s\nregistry: %s\nstate: %s\nautosave: %s\n", p.designs.c_str(), p.images.c_str(),
           p.registry.c_str(), p.state.c_str(), p.autosave.c_str());
    printf("templates built in: %d\n", static_cast<int>(et::templates().size()));
    return ok ? 0 : 1;
}

// Prints the raw key codes and what the app makes of them
int keytest(){
    et::Keyboard k;
    if (!k.open()){
        fprintf(stderr, "et01: no keyboard found\n");
        return 1;
    }
    for (const std::string& n : k.names()) printf("%s\n", n.c_str());
    printf("press keys; ESC three times ends\n");
    fflush(stdout);
    static const char* const kNames[] = {"none", "up", "down", "left", "right", "enter", "esc", "tab", "backtab",
                                         "backspace", "char"};
    int escs = 0;
    const uint32_t t0 = millis();
    while (!g_quit && escs < 3 && millis() - t0 < 120000){
        const et::KeyEvent e = k.poll();
        if (e.key == et::Key::None){
            sleepMs(5);
            continue;
        }
        printf("%-9s", kNames[static_cast<int>(e.key)]);
        if (e.key == et::Key::Char) printf(" '%c' (0x%02X)", e.ch, static_cast<unsigned char>(e.ch));
        if (e.arrow != et::Key::None) printf(" navigation: %s", kNames[static_cast<int>(e.arrow)]);
        if (e.shift) printf(" shift");
        printf("\n");
        fflush(stdout);
        escs = e.key == et::Key::Esc ? escs + 1 : 0;
    }
    return 0;
}

int runApp(bool simulate, const std::string& fbPath, int rotate){
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);
    signal(SIGHUP, onSignal);
    signal(SIGPIPE, SIG_IGN);

    et::Framebuffer fb;
    if (!fb.open(fbPath, rotate)){
        fprintf(stderr, "et01: no framebuffer (%s): run it on the CardputerZero, or try et01 --previews\n",
                fbPath.empty() ? "/dev/fb*" : fbPath.c_str());
        return 1;
    }
    fprintf(stderr, "et01 %s: %s%s\n", ET01_VERSION, fb.describe().c_str(), simulate ? " (simulated tag)" : "");
    et::Keyboard keys;
    if (!keys.open()) fprintf(stderr, "et01: no keyboard found\n");

    et::Radio radio(simulate, true);
    et::App::Options o;
    o.simulate = simulate;
    o.paths = et::Paths::fromEnvironment();
    et::App app(o, radio);

    const int W = et::kScreenW, H = et::kScreenH;
    std::vector<et::Color> px(static_cast<size_t>(W) * H);
    std::vector<uint8_t> mask(static_cast<size_t>(W) * H, 0);
    et::Canvas cv(px.data(), mask.data(), W, H);

    const uint32_t t0 = millis();
    uint32_t sysAt = 0, drawnAt = 0, savedAt = 0;
    bool first = true, dirty = true;
    int lastBlink = -1;
    while (!g_quit && !app.wantsQuit()){
        const uint32_t now = millis() - t0;
        // All the keys waiting, then time
        for (int i = 0; i < 32; i++){
            const et::KeyEvent k = keys.poll();
            if (k.key == et::Key::None) break;
            app.key(k);
        }
        app.tick(now);
        if (first || now - sysAt >= 5000){
            sysAt = now;
            app.setSystem(et::readSystem());
        }
        // The design is kept every minute, so a power cut loses little
        if (now - savedAt >= 60000){
            savedAt = now;
            app.saveSession();
        }
        // Draw on news (at most every 30 ms), at each blink phase (the caret,
        // the selection) and at least once a second (the clock)
        const int blink = static_cast<int>((now / 500) & 1);
        dirty = app.takeChanged() || dirty;
        if (first || (dirty && now - drawnAt >= 30) || blink != lastBlink || now - drawnAt >= 1000){
            et::drawApp(cv, app, blink != 0);
            fb.push(px.data(), W, H);
            drawnAt = now;
            lastBlink = blink;
            first = false;
            dirty = false;
        }
        sleepMs(8);
    }
    app.saveSession();
    // Leave a dark screen: the launcher redraws its own
    std::fill(px.begin(), px.end(), 0);
    fb.push(px.data(), W, H);
    fprintf(stderr, "et01: back to the menu\n");
    return 0;
}

}  // namespace

int main(int argc, char** argv){
    // The command line: called as eptag, or with a command word
    if (baseNameOf(argv[0]) == "eptag") return eptag::cliMain(argc, argv);
    for (int i = 1; i < argc; i++){
        const std::string a = argv[i];
        if (a == "--previews" || a == "--icon" || a == "--fb" || a == "--rotate"){
            i++;
            continue;
        }
        if (!a.empty() && a[0] != '-'){
            if (isCommandWord(a)) return eptag::cliMain(argc, argv);
            break;
        }
    }

    bool simulate = false;
    std::string fbPath, previews, icon;
    int rotate = -1;
    bool doInfo = false, doKeytest = false;
    for (int i = 1; i < argc; i++){
        const std::string a = argv[i];
        if (a == "--simulate"){
            simulate = true;
        } else if (a == "--fb" && i + 1 < argc){
            fbPath = argv[++i];
        } else if (a == "--rotate" && i + 1 < argc){
            rotate = atoi(argv[++i]);
        } else if (a == "--previews" && i + 1 < argc){
            previews = argv[++i];
        } else if (a == "--icon" && i + 1 < argc){
            icon = argv[++i];
        } else if (a == "--version"){
            printf("et01 %s (eptag %s)\n", ET01_VERSION, EPTAG_VERSION);
            return 0;
        } else if (a == "--info"){
            doInfo = true;
        } else if (a == "--keytest"){
            doKeytest = true;
        } else if (a == "--selftest"){
            return et::runSelftest();
        } else {
            usage();
            return a == "--help" || a == "-h" ? 0 : 2;
        }
    }
    if (!previews.empty()) return et::runPreviews(previews, icon);
    if (doInfo) return info(fbPath, rotate);
    if (doKeytest){
        signal(SIGINT, onSignal);
        signal(SIGTERM, onSignal);
        return keytest();
    }
    return runApp(simulate, fbPath, rotate);
}
