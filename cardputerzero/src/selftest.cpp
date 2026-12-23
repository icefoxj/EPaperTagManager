// et01 --selftest: the app's logic without a screen or a radio, on a PC or
// under qemu-aarch64 (cardputerzero/build.sh runs it). Everything happens in
// a temporary folder with the simulated tag, synchronously.

#include <ftw.h>
#include <linux/input.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <algorithm>
#include <string>
#include <vector>

#include "app.h"
#include "modes.h"
#include "platform.h"
#include "radio.h"
#include "ui.h"

namespace et {

namespace {

int g_checks = 0, g_failed = 0;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        g_checks++;                                                                  \
        if (!(cond)){                                                                \
            g_failed++;                                                              \
            fprintf(stderr, "  FAILED %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                            \
    } while (0)

int removeEntry(const char* path, const struct stat*, int, struct FTW*){
    return remove(path);
}

void removeTree(const std::string& dir){
    nftw(dir.c_str(), removeEntry, 16, FTW_DEPTH | FTW_PHYS);
}

void type(App& a, const std::string& s){
    for (char c : s) a.key(KeyEvent::chr(c, c >= 'A' && c <= 'Z'));
}

void press(App& a, Key k, int times = 1, bool shift = false){
    for (int i = 0; i < times; i++) a.key(KeyEvent::of(k, shift));
}

void clearEntry(App& a){
    a.key(KeyEvent::of(Key::Down));   // caret to the end
    for (size_t i = 0, n = a.entry.text.size(); i < n; i++) a.key(KeyEvent::of(Key::Backspace));
}

// Draws the current state, so every screen the tests reach is also drawn
struct Screen565 {
    std::vector<Color> px = std::vector<Color>(static_cast<size_t>(kScreenW) * kScreenH);
    std::vector<uint8_t> mask = std::vector<uint8_t>(static_cast<size_t>(kScreenW) * kScreenH, 0);
    Canvas cv{px.data(), mask.data(), kScreenW, kScreenH};
    int frames = 0;
    void draw(App& a){
        drawApp(cv, a, (frames++ & 1) != 0);
    }
};

int indexOfTemplate(const std::string& name){
    for (size_t i = 0; i < templates().size(); i++){
        if (templates()[i].name == name) return static_cast<int>(i);
    }
    return -1;
}

eptag::RgbaImage syntheticPicture(int w, int h){
    eptag::RgbaImage img(w, h);
    std::vector<uint8_t>& d = img.data();
    for (int y = 0; y < h; y++){
        for (int x = 0; x < w; x++){
            uint8_t* p = &d[(static_cast<size_t>(y) * w + x) * 4];
            p[0] = static_cast<uint8_t>((x * 7 + y * 3) & 255);
            p[1] = static_cast<uint8_t>((x * y) & 255);
            p[2] = static_cast<uint8_t>((x + 2 * y) & 255);
            p[3] = static_cast<uint8_t>((x * 5 + y * 11) % 256);
        }
    }
    return img;
}

// ---------------------------------------------------------------- tests

void testKeyboard(){
    printf("keyboard translation\n");
    Keyboard k;
    KeyEvent e = k.translate(KEY_A, 1);
    CHECK(e.key == Key::Char && e.ch == 'a' && e.arrow == Key::None);
    k.translate(KEY_LEFTSHIFT, 1);
    e = k.translate(KEY_A, 1);
    CHECK(e.key == Key::Char && e.ch == 'A' && e.shift);
    CHECK(k.translate(KEY_LEFTBRACE, 1).ch == '{');
    CHECK(k.translate(KEY_RIGHTBRACE, 1).ch == '}');
    CHECK(k.translate(KEY_APOSTROPHE, 1).ch == '"');
    CHECK(k.translate(KEY_SEMICOLON, 1).ch == ':');
    CHECK(k.translate(KEY_1, 1).ch == '!');
    CHECK(k.translate(KEY_5, 1).ch == '%');
    CHECK(k.translate(KEY_BACKSLASH, 1).ch == '|');
    e = k.translate(KEY_ENTER, 1);
    CHECK(e.key == Key::Enter && e.shift);
    CHECK(k.translate(KEY_TAB, 1).key == Key::BackTab);
    k.translate(KEY_LEFTSHIFT, 0);
    CHECK(k.translate(KEY_LEFTBRACE, 1).ch == '[');
    CHECK(k.translate(KEY_APOSTROPHE, 1).ch == '\'');
    CHECK(k.translate(KEY_TAB, 1).key == Key::Tab);
    // Caps Lock: letters only, and shift gives lower case
    k.translate(KEY_CAPSLOCK, 1);
    k.translate(KEY_CAPSLOCK, 0);
    CHECK(k.translate(KEY_Q, 1).ch == 'Q');
    CHECK(k.translate(KEY_1, 1).ch == '1');
    k.translate(KEY_RIGHTSHIFT, 1);
    CHECK(k.translate(KEY_Q, 1).ch == 'q');
    k.translate(KEY_RIGHTSHIFT, 0);
    k.translate(KEY_CAPSLOCK, 1);
    CHECK(k.translate(KEY_Q, 1).ch == 'q');
    // F X Z C carry their arrows and repeat; other letters do not repeat
    e = k.translate(KEY_F, 1);
    CHECK(e.key == Key::Char && e.ch == 'f' && e.arrow == Key::Up);
    e = k.translate(KEY_X, 2);
    CHECK(e.arrow == Key::Down && e.repeat);
    CHECK(k.translate(KEY_Z, 1).arrow == Key::Left);
    CHECK(k.translate(KEY_C, 1).arrow == Key::Right);
    e = k.translate(KEY_D, 2);
    CHECK(e.key == Key::Char && e.ch == 'd' && e.repeat);
    CHECK(!k.translate(KEY_D, 1).repeat);
    CHECK(k.translate(KEY_ENTER, 2).key == Key::None);
    CHECK(k.translate(KEY_ESC, 2).key == Key::None);
    CHECK(k.translate(KEY_D, 0).key == Key::None);
    // Arrows, and Fn + ; . , / as on the Cardputer
    CHECK(k.translate(KEY_UP, 2).key == Key::Up);
    k.translate(KEY_FN, 1);
    CHECK(k.translate(KEY_SEMICOLON, 1).key == Key::Up);
    CHECK(k.translate(KEY_DOT, 2).key == Key::Down);
    CHECK(k.translate(KEY_COMMA, 1).key == Key::Left);
    CHECK(k.translate(KEY_SLASH, 1).key == Key::Right);
    CHECK(k.translate(KEY_GRAVE, 1).key == Key::Esc);
    k.translate(KEY_FN, 0);
    CHECK(k.translate(KEY_SLASH, 1).ch == '/');
    e = k.translate(KEY_BACKSPACE, 2);
    CHECK(e.key == Key::Backspace && e.repeat);
    CHECK(k.translate(KEY_DELETE, 1).key == Key::Backspace);
    CHECK(k.translate(KEY_ESC, 1).key == Key::Esc);
    CHECK(k.translate(KEY_SPACE, 1).ch == ' ');
}

void testFiles(const std::string& root){
    printf("file listing\n");
    const std::string dir = root + "/listing";
    CHECK(mkdirs(dir + "/sub.png"));   // a folder with an image's name is not listed
    for (const char* n : {"b.PNG", "A.jpg", "c.txt", "d.eptag", "e.Gif"}){
        FILE* f = fopen((dir + "/" + n).c_str(), "wb");
        if (f){
            fputs("x", f);
            fclose(f);
        }
    }
    const std::vector<DirEntry> imgs = listFiles(dir, {"png", "jpg", "jpeg", "bmp", "gif"});
    CHECK(imgs.size() == 3);
    if (imgs.size() == 3){
        CHECK(imgs[0].name == "A.jpg");
        CHECK(imgs[1].name == "b.PNG");
        CHECK(imgs[2].name == "e.Gif");
        CHECK(imgs[0].bytes == 1);
    }
    CHECK(listFiles(dir, {"eptag"}).size() == 1);
    CHECK(listFiles(root + "/missing", {"eptag"}).empty());
    CHECK(safeFileName("My tag: 1/2") == "My tag_ 1_2");
    CHECK(safeFileName("") == "design");
    CHECK(safeFileName("..hidden") == "hidden");
    CHECK(stem("a.b.eptag") == "a.b");
    CHECK(baseName("/x/y/z.png") == "z.png");
    CHECK(!templates().empty());
    CHECK(indexOfTemplate("status") >= 0);
    StateFile s;
    s.set("tag", "NEMR92943940");
    s.set("path", "/a b/c.eptag");
    CHECK(s.save(root + "/s.conf"));
    StateFile t;
    CHECK(t.load(root + "/s.conf"));
    CHECK(t.get("path") == "/a b/c.eptag");
    CHECK(t.get("none", "z") == "z");
}

void testApp(const std::string& root){
    Screen565 scr;
    Radio radio(true, false);
    radio.simStepMs = 0;
    radio.simScanMs = 0;
    App::Options o;
    o.simulate = true;
    o.splashMs = 0;
    o.paths = Paths::under(root + "/home");
    App a(o, radio);
    a.tick(0);
    scr.draw(a);

    printf("start and key modes\n");
    CHECK(a.screen == Screen::Tags);
    CHECK(a.mode() == KeyMode::Navigation);
    CHECK(a.tagRows.size() == 2);
    CHECK(fileExists(o.paths.registry));   // tags.conf written with the two known tags
    CHECK(a.design.width > 0 && a.design.height > 0);
    a.key(KeyEvent::chr('h'));
    CHECK(a.screen == Screen::Help && a.helpFrom == Screen::Tags);
    scr.draw(a);
    a.key(KeyEvent::chr('q'));
    CHECK(a.screen == Screen::Tags);
    a.key(KeyEvent::chr('x'));   // x is down in navigation
    CHECK(a.tagSel == 1);
    a.key(KeyEvent::chr('F'));   // F is up, either case
    CHECK(a.tagSel == 0);

    printf("scan (simulated)\n");
    a.key(KeyEvent::chr('r'));
    a.tick(10);
    CHECK(!a.scanning);
    CHECK(a.tagRows.size() == 2);
    if (a.tagRows.size() == 2){
        CHECK(a.tagRows[0].seen && a.tagRows[0].rssi < 0);
        CHECK(a.tagRows[1].seen);
    }
    scr.draw(a);

    printf("design: new text element and text entry\n");
    press(a, Key::Enter);
    CHECK(a.screen == Screen::Design);
    int w = 0, h = 0;
    a.tagSize(w, h);
    CHECK(a.design.width == w && a.design.height == h);
    const size_t n0 = a.design.elements.size();
    a.key(KeyEvent::chr('a'));
    CHECK(a.overlay == Overlay::Add);
    scr.draw(a);
    a.key(KeyEvent::chr('t'));
    CHECK(a.design.elements.size() == n0 + 1);
    CHECK(a.mode() == KeyMode::Text);
    CHECK(a.entry.multiline);
    scr.draw(a);
    // In text entry f x z c are letters, and every key types
    type(a, "fox {name}");
    CHECK(a.entry.text == "fox {name}");
    press(a, Key::Left, 8);   // the caret after "fo"
    press(a, Key::Backspace);
    CHECK(a.entry.text == "fx {name}");
    press(a, Key::Tab);   // capitals
    type(a, "o");
    CHECK(a.entry.text == "fOx {name}");
    press(a, Key::Tab);
    a.key(KeyEvent::of(Key::Down));
    a.key(KeyEvent::of(Key::Enter, true));   // Shift+Enter: a new line
    type(a, "2!");
    CHECK(a.entry.text == "fOx {name}\n2!");
    scr.draw(a);
    press(a, Key::Enter);
    CHECK(a.mode() == KeyMode::Navigation);
    eptag::Element* e = a.selected();
    CHECK(e && e->type == eptag::ElementType::Text && e->text == "fOx {name}\n2!");
    CHECK(a.modified);
    CHECK(a.overlay == Overlay::Props);
    scr.draw(a);
    // ESC cancels an entry: the text stays
    press(a, Key::Enter);   // the first field is the text
    CHECK(a.mode() == KeyMode::Text && a.entry.text == "fOx {name}\n2!");
    type(a, "zzz");
    press(a, Key::Esc);
    CHECK(a.mode() == KeyMode::Navigation && a.selected()->text == "fOx {name}\n2!");
    press(a, Key::Esc);
    CHECK(a.overlay == Overlay::None);
    // held keys: in navigation only the arrows repeat
    {
        const size_t m = a.design.elements.size();
        KeyEvent held = KeyEvent::of(Key::Backspace);
        held.repeat = true;
        a.key(held);
        KeyEvent copy = KeyEvent::chr('d');
        copy.repeat = true;
        a.key(copy);
        CHECK(a.design.elements.size() == m);
        const int x = a.selected()->x;
        KeyEvent right = KeyEvent::chr('c');
        right.repeat = true;
        a.key(right);
        CHECK(a.selected()->x == x + 1);
        a.key(KeyEvent::chr('u'));
        CHECK(a.selected()->x == x);
    }

    printf("move, resize, undo\n");
    e = a.selected();
    const int x0 = e->x, h0 = e->h;
    a.key(KeyEvent::chr('c'));   // right by the step (1)
    CHECK(a.selected()->x == x0 + 1);
    a.key(KeyEvent::chr('g'));   // step 8
    press(a, Key::Right);
    CHECK(a.selected()->x == x0 + 9);
    a.key(KeyEvent::chr('m'));   // resize
    CHECK(a.editMode == EditMode::Size);
    press(a, Key::Down);
    CHECK(a.selected()->h == h0 + 8);
    scr.draw(a);
    a.key(KeyEvent::chr('m'));
    a.key(KeyEvent::chr('g'));
    a.key(KeyEvent::chr('u'));   // the resize
    CHECK(a.selected()->h == h0);
    a.key(KeyEvent::chr('u'));   // the moves, one step
    CHECK(a.selected()->x == x0);
    a.key(KeyEvent::chr('y'));
    CHECK(a.selected()->x == x0 + 9);

    printf("rectangle and the properties panel\n");
    a.key(KeyEvent::chr('a'));
    a.key(KeyEvent::chr('r'));
    e = a.selected();
    CHECK(e && e->type == eptag::ElementType::Rect);
    CHECK(a.overlay == Overlay::Props && a.mode() == KeyMode::Navigation);
    const eptag::Paint fill0 = e->fill;
    a.key(KeyEvent::chr('c'));   // Fill: the next paint
    CHECK(a.selected()->fill != fill0);
    // X is a number field: only digits and '-' type
    const std::vector<Field> fields = fieldsFor(a.selected());
    const int xRow = static_cast<int>(std::find(fields.begin(), fields.end(), Field::X) - fields.begin());
    press(a, Key::Down, xRow);
    CHECK(a.propSel == xRow);
    press(a, Key::Enter);
    CHECK(a.mode() == KeyMode::Text && a.entry.numeric);
    clearEntry(a);
    type(a, "a1b2");
    CHECK(a.entry.text == "12");
    scr.draw(a);
    press(a, Key::Enter);
    CHECK(a.selected()->x == 12);
    press(a, Key::Esc);

    printf("element list and order\n");
    a.key(KeyEvent::chr('l'));
    CHECK(a.overlay == Overlay::List);
    scr.draw(a);
    const int selBefore = a.sel;
    press(a, Key::Left);   // towards the back
    CHECK(a.sel == selBefore - 1);
    CHECK(a.design.elements[a.sel].type == eptag::ElementType::Rect);
    press(a, Key::Esc);

    printf("values of the placeholders\n");
    a.key(KeyEvent::chr('v'));
    CHECK(a.overlay == Overlay::Values);
    const std::vector<std::string> keys = a.valueKeys();
    CHECK(std::find(keys.begin(), keys.end(), "name") != keys.end());
    a.valueSel = static_cast<int>(std::find(keys.begin(), keys.end(), "name") - keys.begin());
    press(a, Key::Enter);
    CHECK(a.mode() == KeyMode::Text);
    clearEntry(a);
    type(a, "Ana");
    press(a, Key::Enter);
    CHECK(a.sampleValue("name") == "Ana");
    scr.draw(a);
    press(a, Key::Esc);

    printf("paint into the paint layer\n");
    a.key(KeyEvent::chr('p'));
    CHECK(a.screen == Screen::Paint);
    a.cursorX = 20;
    a.cursorY = 20;
    a.key(KeyEvent::chr('3'));   // red
    press(a, Key::Enter);
    eptag::Element* layer = a.paintLayer(false);
    CHECK(layer != nullptr);
    if (layer){
        CHECK(layer->x == 0 && layer->y == 0 && layer->w == a.design.width && layer->h == a.design.height);
        CHECK(eptag::bitmapPixel(*layer, 20, 20) == 3);
        CHECK(a.design.elements.back().id == "paint");   // on top
    }
    CHECK(a.view().get(20, 20) == eptag::Ink::Red);
    a.key(KeyEvent::chr('1'));   // black
    a.key(KeyEvent::chr(' '));   // pen down: paints where it moves
    press(a, Key::Right, 4);
    a.key(KeyEvent::chr(' '));
    CHECK(a.view().get(24, 20) == eptag::Ink::Black);
    CHECK(a.view().get(25, 20) != eptag::Ink::Black || a.view().get(26, 20) != eptag::Ink::Black);
    // a line between two points, a brush of 3
    a.key(KeyEvent::chr('b'));
    a.key(KeyEvent::chr('b'));
    CHECK(a.brush == 3);
    a.cursorX = 40;
    a.cursorY = 40;
    a.key(KeyEvent::chr('l'));
    a.cursorX = 60;
    a.key(KeyEvent::chr('l'));
    CHECK(a.view().get(50, 41) == eptag::Ink::Black && a.view().get(50, 39) == eptag::Ink::Black);
    // yellow: kept yellow in the layer, drawn red on a tag without yellow
    a.key(KeyEvent::chr('b'));   // brushes 1 2 3 5 8: 3 -> 5 -> 8 -> 1
    a.key(KeyEvent::chr('b'));
    a.key(KeyEvent::chr('b'));
    CHECK(a.brush == 1);
    a.cursorX = 30;
    a.cursorY = 20;
    a.key(KeyEvent::chr('4'));
    CHECK(a.ink == 4);
    press(a, Key::Enter);
    if (eptag::Element* l = a.paintLayer(false)) CHECK(eptag::bitmapPixel(*l, 30, 20) == 4);
    {
        eptag::Profile p;
        const bool yellowTag = a.currentProfile(p) && p.hasYellow();
        CHECK(a.view().get(30, 20) == (yellowTag ? eptag::Ink::Yellow : eptag::Ink::Red));
    }
    scr.draw(a);
    // eraser: the layer goes transparent again
    a.key(KeyEvent::chr('e'));
    a.cursorX = 50;
    a.cursorY = 40;
    press(a, Key::Enter);
    layer = a.paintLayer(false);
    CHECK(layer && eptag::bitmapPixel(*layer, 50, 40) == 0);
    // undo the eraser
    a.key(KeyEvent::chr('u'));
    layer = a.paintLayer(false);
    CHECK(layer && eptag::bitmapPixel(*layer, 50, 40) == 2);
    press(a, Key::Esc);
    CHECK(a.screen == Screen::Design);
    CHECK(a.selected() && a.selected()->id == "paint");
    // a new element goes under the paint layer
    a.key(KeyEvent::chr('a'));
    a.key(KeyEvent::chr('e'));
    CHECK(a.design.elements.back().id == "paint");
    CHECK(a.selected() && a.selected()->type == eptag::ElementType::Ellipse);
    press(a, Key::Esc);

    printf("save, list and open\n");
    a.key(KeyEvent::chr('w'));
    CHECK(a.mode() == KeyMode::Text && a.entry.target == EntryFor::SaveName);
    clearEntry(a);
    type(a, "self test");
    press(a, Key::Enter);
    const std::string saved = joinPath(o.paths.designs, "self test.eptag");
    CHECK(fileExists(saved));
    CHECK(a.designPath == saved && !a.modified);
    const size_t elements = a.design.elements.size();
    a.key(KeyEvent::chr('o'));
    CHECK(a.screen == Screen::Files && a.filesTab == FilesTab::Designs);
    CHECK(a.files[0].size() == 1 && a.files[0][0].name == "self test.eptag");
    scr.draw(a);
    // saving again under the same name asks first
    press(a, Key::Esc);
    a.key(KeyEvent::chr('d'));   // a change
    a.designPath.clear();
    a.key(KeyEvent::chr('w'));
    clearEntry(a);
    type(a, "self test");
    press(a, Key::Enter);
    CHECK(a.confirm.active);
    scr.draw(a);
    press(a, Key::Esc);
    CHECK(!a.confirm.active && a.designPath.empty());
    a.key(KeyEvent::chr('o'));
    press(a, Key::Enter);
    CHECK(a.screen == Screen::Design && a.designPath == saved);
    CHECK(a.design.elements.size() == elements);

    printf("templates fitted to the tag\n");
    a.key(KeyEvent::chr('n'));
    CHECK(a.screen == Screen::Files && a.filesTab == FilesTab::Templates);
    CHECK(!a.files[2].empty() && a.files[2][0].templateIndex == -2);
    const int st = indexOfTemplate("status");
    a.filesSel[2] = st + 1;
    CHECK(!a.filesPreview().empty());
    scr.draw(a);
    press(a, Key::Enter);
    CHECK(a.screen == Screen::Design);
    a.tagSize(w, h);
    CHECK(a.design.width == w && a.design.height == h);
    CHECK(a.design.name == "Print status");
    CHECK(a.sizeMatchesTag());
    // the second tag (another size): a mismatch, then K fits it
    press(a, Key::Esc);
    a.key(KeyEvent::chr('x'));
    int w2 = 0, h2 = 0;
    a.tagSize(w2, h2);
    CHECK(w2 != w || h2 != h);
    press(a, Key::Enter);
    CHECK(!a.sizeMatchesTag());
    scr.draw(a);
    a.key(KeyEvent::chr('k'));
    CHECK(a.design.width == w2 && a.design.height == h2 && a.sizeMatchesTag());
    press(a, Key::Esc);
    a.key(KeyEvent::chr('f'));
    CHECK(a.tagSel == 0);

    printf("pictures: imported as an opaque PNG of at most 1024 px\n");
    CHECK(mkdirs(o.paths.images));
    const std::string pic = joinPath(o.paths.images, "photo.png");
    CHECK(eptag::writePng(pic, syntheticPicture(1500, 700)));
    CHECK(a.importPicture(pic, true));
    e = a.selected();
    CHECK(e && e->type == eptag::ElementType::Image);
    if (e){
        CHECK(eptag::isPng(e->src));
        eptag::RgbaImage img;
        CHECK(eptag::decodeImage(e->src, img));
        CHECK(img.width() == 1024 && img.height() == 478);
        bool opaque = true;
        for (size_t i = 3; i < img.data().size(); i += 4) opaque &= img.data()[i] == 255;
        CHECK(opaque);
    }
    CHECK(a.design.name == "photo");
    scr.draw(a);
    // from the images tab, into the design (I in DESIGN)
    const size_t before = a.design.elements.size();
    a.key(KeyEvent::chr('i'));
    CHECK(a.screen == Screen::Files && a.filesTab == FilesTab::Images && a.filesPurpose == FilesPurpose::Import);
    CHECK(a.files[1].size() == 1);
    scr.draw(a);
    press(a, Key::Enter);
    CHECK(a.screen == Screen::Design && a.design.elements.size() == before + 1);

    printf("send to the simulated tag, end to end\n");
    press(a, Key::Esc);
    CHECK(a.screen == Screen::Tags);
    a.key(KeyEvent::chr('s'));
    CHECK(a.screen == Screen::Send && a.send.state == SendState::Ready);
    scr.draw(a);
    eptag::Profile p;
    CHECK(a.currentProfile(p));
    press(a, Key::Enter);
    a.tick(20);
    CHECK(a.send.state == SendState::Done);
    CHECK(a.send.simulated);
    CHECK(static_cast<int>(radio.simulatedPayload().size()) == p.payloadBytes());
    CHECK(a.send.payloadBytes == static_cast<size_t>(p.payloadBytes()));
    CHECK(a.send.partCount > 0 && a.send.part == a.send.partCount);
    scr.draw(a);
    press(a, Key::Enter);
    CHECK(a.screen == Screen::Tags);
    CHECK(a.tagRows[0].lastSentSimulated && !a.tagRows[0].lastSent.empty());
    // the test pattern
    a.key(KeyEvent::chr('p'));
    CHECK(a.screen == Screen::Send && a.send.testPattern);
    press(a, Key::Enter);
    a.tick(30);
    CHECK(a.send.state == SendState::Done);
    press(a, Key::Esc);

    printf("tag setup\n");
    a.key(KeyEvent::chr('t'));
    CHECK(a.screen == Screen::Setup);
    scr.draw(a);
    press(a, Key::Down, static_cast<int>(SetupRow::Shift));
    press(a, Key::Right, 2);
    CHECK(a.setupTag.shift == 2 && a.setupModified);
    press(a, Key::Up, static_cast<int>(SetupRow::Shift) - static_cast<int>(SetupRow::Description));
    press(a, Key::Enter);
    CHECK(a.mode() == KeyMode::Text);
    clearEntry(a);
    type(a, "Kitchen shelf");
    press(a, Key::Enter);
    press(a, Key::Esc);   // saves
    CHECK(a.screen == Screen::Tags);
    const eptag::TagEntry* t = a.registry().find(a.tagRows[0].name);
    CHECK(t && t->shift == 2 && t->description == "Kitchen shelf");
    eptag::Registry reread;
    CHECK(eptag::Registry::loadFile(o.paths.registry, reread, false));
    t = reread.find(a.tagRows[0].name);
    CHECK(t && t->shift == 2 && t->description == "Kitchen shelf");

    printf("confirmations\n");
    press(a, Key::Backspace);
    CHECK(a.confirm.active);
    press(a, Key::Esc);
    CHECK(!a.confirm.active && a.tagRows.size() == 2);

    printf("a tag only the scan hears (Poshiji)\n");
    {
        eptag::FoundTag f;
        f.name = "37391610591C";
        CHECK(eptag::xteAddressFromName(f.name, f.address));
        f.randomAddress = false;
        f.rssi = -70;
        f.hasXte = true;
        f.xte.deviceNumber = 140;
        f.xte.batteryPercent = 87;
        f.xte.firmware = "4.0.2";
        radio.addSimulatedHeard(f);
    }
    a.key(KeyEvent::chr('r'));
    a.tick(10);
    CHECK(a.tagRows.size() == 3);
    if (a.tagRows.size() == 3){
        CHECK(!a.tagRows[2].registered && a.tagRows[2].battery == "87%");
        press(a, Key::Down, 2);
        CHECK(a.tagSel == 2);
        a.key(KeyEvent::chr('t'));
        CHECK(a.screen == Screen::Setup && a.setupTag.type == "PSJ-213" && a.setupModified);
        scr.draw(a);
        press(a, Key::Esc);   // adds it to the list with the advertised type
        CHECK(a.screen == Screen::Tags);
        const eptag::TagEntry* p = a.registry().find("37391610591C");
        CHECK(p && p->type == "PSJ-213");
        CHECK(a.tagRows.size() == 3 && a.tagRows[2].registered && a.tagRows[2].profileOk);
        if (a.tagRows.size() == 3) CHECK(a.tagRows[2].profile.hasYellow() && a.tagRows[2].profile.width == 250);
        // a listed tag opens TAG SETUP unchanged
        a.key(KeyEvent::chr('t'));
        CHECK(a.screen == Screen::Setup && !a.setupModified);
        press(a, Key::Esc);
        press(a, Key::Up, 2);
    }

    printf("session kept across runs\n");
    a.key(KeyEvent::chr('o'));
    press(a, Key::Enter);   // self test.eptag
    press(a, Key::Tab);     // the first element
    a.key(KeyEvent::chr('d'));
    CHECK(a.modified);
    const size_t kept = a.design.elements.size();
    a.saveSession();
    CHECK(fileExists(o.paths.autosave) && fileExists(o.paths.state));
    App b(o, radio);
    CHECK(b.design.elements.size() == kept);
    CHECK(b.designPath == saved && b.modified);
    // ESC on TAGS leaves the app
    b.tick(0);
    press(b, Key::Esc);
    CHECK(b.wantsQuit());
    // every screen once more, with a toast and the splash
    a.showToast("A TOAST");
    for (Screen s : {Screen::Splash, Screen::Tags, Screen::Design, Screen::Files, Screen::Paint, Screen::Send,
                     Screen::Setup, Screen::Help}){
        a.screen = s;
        scr.draw(a);
    }
    CHECK(scr.frames > 20);
}

}  // namespace

int runSelftest(){
    char tmpl[] = "/tmp/et01-selftest-XXXXXX";
    const char* root = mkdtemp(tmpl);
    if (!root){
        fprintf(stderr, "et01 --selftest: no temporary folder\n");
        return 1;
    }
    testKeyboard();
    testFiles(root);
    testApp(root);
    removeTree(root);
    printf("et01 self-test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}

}  // namespace et
