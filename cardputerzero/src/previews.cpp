// et01 --previews DIR [--icon PATH]: the screens as PNG files (2x, for the
// docs) and the launcher icon. The data are real: the built-in registry
// (the two tags confirmed on 2026-12-02), the built-in templates and the
// simulated tag, so the RSSI, the battery voltage and the send are
// simulated, and the screens say so (the SIMULATED chip).

#include <ftw.h>
#include <stdio.h>
#include <stdlib.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app.h"
#include "ble_linux.h"
#include "modes.h"
#include "radio.h"
#include "ui.h"

namespace et {

namespace {

int removeEntry(const char* path, const struct stat*, int, struct FTW*){
    return remove(path);
}

uint8_t c5(int v){ return static_cast<uint8_t>(v * 255 / 31); }
uint8_t c6(int v){ return static_cast<uint8_t>(v * 255 / 63); }

// RGB565 pixels as an RGBA image, each pixel scale x scale
eptag::RgbaImage toImage(const std::vector<Color>& px, int w, int h, int scale){
    eptag::RgbaImage img(w * scale, h * scale);
    std::vector<uint8_t>& d = img.data();
    for (int y = 0; y < h * scale; y++){
        for (int x = 0; x < w * scale; x++){
            const Color c = px[static_cast<size_t>(y / scale) * w + x / scale];
            uint8_t* p = &d[(static_cast<size_t>(y) * w * scale + x) * 4];
            p[0] = c5((c >> 11) & 31);
            p[1] = c6((c >> 5) & 63);
            p[2] = c5(c & 31);
            p[3] = 255;
        }
    }
    return img;
}

struct Shot {
    std::vector<Color> px = std::vector<Color>(static_cast<size_t>(kScreenW) * kScreenH);
    std::vector<uint8_t> mask = std::vector<uint8_t>(static_cast<size_t>(kScreenW) * kScreenH, 0);
    Canvas cv{px.data(), mask.data(), kScreenW, kScreenH};
    std::string dir;
    int written = 0, failed = 0;

    void take(App& a, const char* name, bool blink = true){
        drawApp(cv, a, blink);
        const std::string path = dir + "/et01-" + name + ".png";
        if (eptag::writePng(path, toImage(px, kScreenW, kScreenH, 2))){
            written++;
            printf("  %s\n", path.c_str());
        } else {
            failed++;
            fprintf(stderr, "et01: cannot write %s\n", path.c_str());
        }
    }
};

// Quiet frame: no toast, no clock, no battery (they would change from run to run)
void quiet(App& a){
    a.toast.text.clear();
    a.setSystem(SysInfo());
}

int indexOfTemplate(const std::string& name){
    for (size_t i = 0; i < templates().size(); i++){
        if (templates()[i].name == name) return static_cast<int>(i);
    }
    return 0;
}

int indexOfElement(const App& a, const std::string& id){
    for (size_t i = 0; i < a.design.elements.size(); i++){
        if (a.design.elements[i].id == id) return static_cast<int>(i);
    }
    return -1;
}

// The icon at 4x on black and on white: alpha from the difference, then
// reduced to 100 x 100 by averaging
bool writeIcon(const std::string& path){
    const int S = 4, N = 100 * S;
    std::vector<Color> onBlack(static_cast<size_t>(N) * N), onWhite(static_cast<size_t>(N) * N);
    std::vector<uint8_t> mask(static_cast<size_t>(N) * N, 0);
    for (int pass = 0; pass < 2; pass++){
        Canvas cv(pass ? onWhite.data() : onBlack.data(), mask.data(), N, N);
        cv.setXform(Xform::rotate(0.0f, 0.0f, 0.0f, static_cast<float>(S)));
        drawIcon(cv, pass ? rgb(255, 255, 255) : rgb(0, 0, 0));
    }
    eptag::RgbaImage img(100, 100);
    std::vector<uint8_t>& d = img.data();
    for (int y = 0; y < 100; y++){
        for (int x = 0; x < 100; x++){
            double sb[3] = {0, 0, 0}, sw[3] = {0, 0, 0};
            for (int j = 0; j < S; j++){
                for (int i = 0; i < S; i++){
                    const size_t k = static_cast<size_t>(y * S + j) * N + (x * S + i);
                    const Color b = onBlack[k], w = onWhite[k];
                    sb[0] += c5((b >> 11) & 31);
                    sb[1] += c6((b >> 5) & 63);
                    sb[2] += c5(b & 31);
                    sw[0] += c5((w >> 11) & 31);
                    sw[1] += c6((w >> 5) & 63);
                    sw[2] += c5(w & 31);
                }
            }
            const double n = S * S;
            double diff = 0;
            for (int c = 0; c < 3; c++) diff += (sw[c] - sb[c]) / n;
            double alpha = 1.0 - diff / (3.0 * 255.0);
            alpha = std::max(0.0, std::min(1.0, alpha));
            uint8_t* p = &d[(static_cast<size_t>(y) * 100 + x) * 4];
            for (int c = 0; c < 3; c++){
                const double v = alpha > 0.004 ? (sb[c] / n) / alpha : 0.0;
                p[c] = static_cast<uint8_t>(std::max(0.0, std::min(255.0, v + 0.5)));
            }
            p[3] = static_cast<uint8_t>(alpha * 255.0 + 0.5);
        }
    }
    return eptag::writePng(path, img);
}

}  // namespace

int runPreviews(const std::string& dir, const std::string& iconPath){
    if (!mkdirs(dir)){
        fprintf(stderr, "et01: cannot create %s\n", dir.c_str());
        return 1;
    }
    char tmpl[] = "/tmp/et01-previews-XXXXXX";
    const char* root = mkdtemp(tmpl);
    if (!root){
        fprintf(stderr, "et01: no temporary folder\n");
        return 1;
    }
    int rc = 0;
    if (!iconPath.empty()){
        if (writeIcon(iconPath)) printf("  %s\n", iconPath.c_str());
        else {
            fprintf(stderr, "et01: cannot write %s\n", iconPath.c_str());
            rc = 1;
        }
    }
    {
        Radio radio(true, false);
        radio.simStepMs = 0;
        radio.simScanMs = 0;
        App::Options o;
        o.simulate = true;
        o.splashMs = 0;
        o.paths = Paths::under(root);
        App a(o, radio);
        a.tick(0);
        Shot shot;
        shot.dir = dir;

        // FILES data: one saved design and one picture (the icon)
        mkdirs(o.paths.images);
        if (!iconPath.empty()){
            std::vector<uint8_t> png;
            if (eptag::readFile(iconPath, png)) eptag::writeFile(joinPath(o.paths.images, "et01-icon.png"), png);
        }

        a.screen = Screen::Splash;
        quiet(a);
        shot.take(a, "splash");

        // TAGS after a (simulated) scan
        a.screen = Screen::Tags;
        a.startScan();
        a.tick(10);
        a.tagSel = 0;
        quiet(a);
        shot.take(a, "tags");

        // DESIGN: the status template for tag A, the percentage selected
        a.newDesign(indexOfTemplate("status"));
        a.screen = Screen::Design;
        a.saveDesignAs("print-status");
        const int percent = indexOfElement(a, "percent");
        a.sel = percent;
        quiet(a);
        shot.take(a, "design");

        // PROPERTIES of the state chip's text, and its text entry
        const int state = indexOfElement(a, "state");
        a.sel = state;
        a.overlay = Overlay::Props;
        a.propSel = 0;
        quiet(a);
        shot.take(a, "props");
        a.key(KeyEvent::of(Key::Enter));
        a.key(KeyEvent::chr(' '));
        for (char c : std::string("{eta}")) a.key(KeyEvent::chr(c));
        quiet(a);
        shot.take(a, "entry");
        a.key(KeyEvent::of(Key::Esc));
        a.overlay = Overlay::None;

        // FILES: the templates, status selected
        a.openFiles(FilesPurpose::New, FilesTab::Templates);
        a.filesSel[2] = indexOfTemplate("status") + 1;
        quiet(a);
        shot.take(a, "files");
        a.key(KeyEvent::of(Key::Esc));

        // PAINT: a red underline under the time, a black tick being drawn
        a.screen = Screen::Design;
        a.key(KeyEvent::chr('p'));
        a.ink = 3;
        a.brush = 2;
        a.paintAt(168, 75, 236, 75);
        a.ink = 2;
        a.brush = 3;
        a.paintAt(124, 58, 132, 68);
        a.paintAt(132, 68, 150, 44);
        a.cursorX = 150;
        a.cursorY = 44;
        a.penDown = true;
        quiet(a);
        shot.take(a, "paint");
        a.key(KeyEvent::of(Key::Esc));

        // SEND to the simulated tag
        a.screen = Screen::Tags;
        a.openSend(false);
        a.key(KeyEvent::of(Key::Enter));
        a.tick(20);
        a.send.elapsedMs = 0;   // a few ms on a PC: left out, so the picture is the same at every run
        quiet(a);
        shot.take(a, "send");
        a.key(KeyEvent::of(Key::Esc));

        // TAG SETUP of tag A
        a.screen = Screen::Tags;
        a.tagSel = 0;
        a.openSetup();
        a.setupSel = static_cast<int>(SetupRow::Type);
        quiet(a);
        shot.take(a, "setup");
        a.key(KeyEvent::of(Key::Esc));

        // HELP of the design screen
        a.helpFrom = Screen::Design;
        a.screen = Screen::Help;
        quiet(a);
        shot.take(a, "help");
        // More states, for checking the layout (not for the docs): written to
        // $ET01_PREVIEW_EXTRA when it names a folder
        const char* extra = getenv("ET01_PREVIEW_EXTRA");
        if (extra && *extra && mkdirs(extra)){
            shot.dir = extra;
            a.screen = Screen::Design;
            a.overlay = Overlay::None;
            a.sel = -1;
            quiet(a);
            shot.take(a, "x-design-nosel");
            a.overlay = Overlay::List;
            a.listSel = 3;
            shot.take(a, "x-list");
            a.overlay = Overlay::Add;
            a.addSel = 1;
            shot.take(a, "x-add");
            a.overlay = Overlay::Values;
            a.valueSel = 2;
            shot.take(a, "x-values");
            a.overlay = Overlay::None;
            a.sel = 4;
            a.editMode = EditMode::Size;
            shot.take(a, "x-design-size");
            a.editMode = EditMode::Move;
            a.helpFrom = Screen::Paint;
            a.screen = Screen::Help;
            shot.take(a, "x-help-paint");
            a.helpFrom = Screen::Tags;
            shot.take(a, "x-help-tags");
            a.screen = Screen::Tags;
            a.key(KeyEvent::of(Key::Backspace));
            shot.take(a, "x-confirm");
            a.key(KeyEvent::of(Key::Esc));
            a.showToast("SCAN: 2 TAGS SEEN (SIMULATED)");
            shot.take(a, "x-toast");
            a.showToast("TAGS.CONF NOT SAVED: PERMISSION DENIED", true);
            shot.take(a, "x-toast-warn");
            quiet(a);
            a.screen = Screen::Send;
            a.send.state = SendState::Running;
            a.send.phase = eptag::SendPhase::Uploading;
            a.send.part = 17;
            a.send.partCount = 40;
            a.send.resends = 1;
            a.send.message = "part 17/40 (state 0x00), 2 resent";
            a.send.elapsedMs = 6400;
            shot.take(a, "x-send-running");
            a.send.state = SendState::Failed;
            a.send.phase = eptag::SendPhase::Failed;
            a.send.error = "Bluetooth: Operation not permitted. " + eptag::permissionHint();
            shot.take(a, "x-send-failed");
            a.send.state = SendState::Ready;
            a.send.part = 0;
            a.send.resends = 0;
            shot.take(a, "x-send-ready");
            a.openFiles(FilesPurpose::Import, FilesTab::Images);
            shot.take(a, "x-files-images");
            a.files[0].clear();
            a.filesTab = FilesTab::Designs;
            shot.take(a, "x-files-empty");
            a.key(KeyEvent::of(Key::Esc));
            a.screen = Screen::Tags;
            a.tagSel = 1;
            a.openDesignScreen();
            a.sel = -1;
            quiet(a);
            shot.take(a, "x-design-mismatch");
            a.overlay = Overlay::Props;
            a.propSel = 0;
            shot.take(a, "x-props-design");
            a.overlay = Overlay::None;
            a.beginEntry(EntryFor::Field, static_cast<int>(Field::Text), "TEXT",
                         "A long text that is wider than the panel, {printer} at {percent}% and more", false, true);
            a.entry.caps = true;
            shot.take(a, "x-entry-long");
            a.entry.active = false;
            a.screen = Screen::Setup;
            a.openSetup();
            a.setupModified = true;
            a.setupSel = 3;
            shot.take(a, "x-setup-tagb");
        }
        if (shot.failed) rc = 1;
        printf("et01 previews: %d written\n", shot.written);
    }
    nftw(root, removeEntry, 16, FTW_DEPTH | FTW_PHYS);
    return rc;
}

}  // namespace et
