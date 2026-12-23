#pragma once

// ET-01 E-Paper Tags (et01) on the M5Stack CardputerZero: the app's state
// and behaviour, with no screen and no keyboard device (docs/design.md §10).
// main.cpp feeds it keys and time and draws it with ui.cpp; selftest.cpp
// drives it in the tests; previews.cpp renders its screens to PNG.
//
// Two key modes:
//   navigation  arrows, and F / X / Z / C as arrows (as on the launcher's own
//               screens); letters are commands, case ignored
//   text entry  every printable key types; Enter accepts, ESC cancels
//               (TAB toggles capitals, Shift+Enter a new line in a text)

#include <stdint.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "eptag/eptag.h"
#include "files.h"
#include "radio.h"

namespace et {

constexpr int kScreenW = 320;
constexpr int kScreenH = 170;

// ---------------------------------------------------------------- keys

enum class Key : uint8_t { None, Up, Down, Left, Right, Enter, Esc, Tab, BackTab, Backspace, Char };

struct KeyEvent {
    Key  key = Key::None;
    char ch = 0;              // Key::Char: the character typed (shift applied)
    Key  arrow = Key::None;   // F / X / Z / C: the arrow they stand for in navigation mode
    bool shift = false;       // shift held: 8 px steps; Shift+Enter is a new line in text entry
    bool repeat = false;      // auto-repeat of a held key: taken in text entry, and for the arrows in navigation

    static KeyEvent of(Key k, bool shift = false);
    // A typed character; f, x, z, c (either case) carry their arrow
    static KeyEvent chr(char c, bool shift = false);
};

enum class KeyMode : uint8_t { Navigation, Text };

// ---------------------------------------------------------------- screens

enum class Screen : uint8_t { Splash, Tags, Design, Files, Paint, Send, Setup, Help };
enum class Overlay : uint8_t { None, Props, List, Add, Values };
enum class FilesTab : uint8_t { Designs, Images, Templates };
enum class FilesPurpose : uint8_t { Open, Import, New };
enum class EditMode : uint8_t { Move, Size };
enum class SendState : uint8_t { Ready, Running, Done, Failed };

// The fields of the PROPERTIES panel (and of the design itself)
enum class Field : uint8_t {
    Name, Background, Text, Font, Size, Bold, Color, Align, VAlign, Wrap, Fit, LineSpacing, Fill, Stroke, StrokeWidth,
    Cut, Value, Max, ImgFit, Dither, Threshold, Red, Yellow, Invert, Brightness, Contrast, X, Y, W, H, X1, Y1, X2, Y2,
    Id, ShowIf
};
enum class FieldKind : uint8_t { Text, Int, Number, Choice };

const char* fieldLabel(Field f);
FieldKind   fieldKind(Field f);
// The fields shown for an element (the design's own when e is null)
std::vector<Field> fieldsFor(const eptag::Element* e);

// The rows of TAG SETUP
enum class SetupRow : uint8_t { Description, Type, Mirror, Shift, Invert, Resolution, AddressType, Count };
const char* setupLabel(SetupRow r);

// What a finished text entry is for
enum class EntryFor : uint8_t { None, Field, SaveName, Value, Setup };

struct TextEntry {
    bool        active = false;
    EntryFor    target = EntryFor::None;
    int         index = 0;          // the Field, value row or SetupRow it edits
    std::string label;
    std::string text;
    size_t      caret = 0;          // byte offset
    bool        numeric = false;    // digits, '-' and '.' only
    bool        caps = false;       // letters typed with the other case (TAB)
    bool        multiline = false;  // Shift+Enter inserts a new line
};

struct TagRow {
    std::string name;
    std::string description;
    std::string type;               // empty: not in the registry, or no type
    bool        registered = false;
    bool        profileOk = false;
    eptag::Profile profile;
    std::string sizeText;           // "296X128"
    bool        seen = false;       // in the last scan
    int         rssi = 0;
    std::string battery;            // "3.0V" (PickSmart) or "99%" (Poshiji), empty when not advertised
    std::string lastSent;           // "15:04" or "12-01", "" never; simulated sends are marked
    bool        lastSentSimulated = false;
};

struct FileItem {
    std::string name;               // shown
    std::string path;               // designs and images
    std::string info;               // "296X128  4.1 KB"
    int         templateIndex = -1; // templates: index into templates(); -2 = blank
    long long   bytes = 0;
};

struct Toast {
    std::string text;
    bool        warn = false;
    uint32_t    until = 0;
};

struct Confirm {
    bool        active = false;
    std::string text;               // the question
    std::string yes;                // "ENTER DELETES"
    int         action = 0;
    int         arg = 0;
};

struct SendView {
    SendState      state = SendState::Ready;
    std::string    tag;
    std::string    what;            // the design's name, or "TEST PATTERN"
    eptag::Profile profile;
    eptag::Bitmap  drawing;         // what goes to the tag (profile.width x profile.height)
    bool           testPattern = false;
    eptag::SendPhase phase = eptag::SendPhase::Preparing;
    int            part = 0, partCount = 0, resends = 0;
    std::string    message;
    std::string    error;
    size_t         payloadBytes = 0;
    uint32_t       elapsedMs = 0;
    bool           simulated = false;
    bool           linkClosed = false;
};

struct SysInfo {
    int  battery = -1;              // %, -1 unknown
    bool charging = false;
    char clock[8] = {0};            // "15:04" or empty
};

// A decoded-picture cache for the renderer: a design with a photo is drawn
// at every key press, and decoding the PNG each time would be slow
class DecodeCache {
public:
    eptag::ImageDecoder decoder();
    void clear(){ entries_.clear(); }

private:
    struct Entry {
        uint64_t hash = 0;
        size_t   size = 0;
        std::shared_ptr<eptag::RgbaImage> image;
        bool     ok = false;
    };
    std::vector<Entry> entries_;
};

class App {
public:
    struct Options {
        bool     simulate = false;
        Paths    paths;
        uint32_t splashMs = 1600;
        bool     persist = true;    // write tags.conf, et01.conf and the autosave
    };

    App(const Options& o, Radio& radio);

    // ---- input and time
    void    key(const KeyEvent& k);
    void    tick(uint32_t nowMs);
    KeyMode mode() const { return entry.active ? KeyMode::Text : KeyMode::Navigation; }
    bool    wantsQuit() const { return quit_; }
    bool    takeChanged();          // something to redraw since the last call
    void    setSystem(const SysInfo& s){ sys = s; }
    // Writes the design being edited and the state (on exit and on SIGTERM)
    void    saveSession();

    // ---- what the screens show
    Screen   screen = Screen::Splash;
    Screen   helpFrom = Screen::Tags;
    Overlay  overlay = Overlay::None;
    TextEntry entry;
    Toast    toast;
    Confirm  confirm;
    SysInfo  sys;
    uint32_t now = 0;
    bool     simulate = false;

    // tags
    std::vector<TagRow> tagRows;
    int  tagSel = 0;
    bool scanning = false;
    int  scanSeconds = 10;
    uint32_t scanElapsed = 0;
    std::string scanError;

    // the design
    eptag::Design design;
    std::string   designPath;       // "" = not saved yet
    bool          modified = false;
    int           sel = -1;         // selected element, -1 = the design itself
    EditMode      editMode = EditMode::Move;
    int           step = 1;         // 1 or 8 px
    int           propSel = 0, propTop = 0;
    int           listSel = 0, listTop = 0;   // row 0 = the design, row k = element k - 1
    int           addSel = 0;
    int           valueSel = 0, valueTop = 0;

    // paint
    int  cursorX = 0, cursorY = 0;
    int  ink = 2;                   // bitmap values: 0 transparent (eraser), 1 white, 2 black, 3 red, 4 yellow
    int  brush = 1;
    bool penDown = false;
    bool lineAnchor = false;
    int  anchorX = 0, anchorY = 0;

    // files
    FilesTab     filesTab = FilesTab::Designs;
    FilesPurpose filesPurpose = FilesPurpose::Open;
    Screen       filesFrom = Screen::Tags;
    std::vector<FileItem> files[3];
    int          filesSel[3] = {0, 0, 0};
    int          filesTop[3] = {0, 0, 0};

    // send and setup
    SendView send;
    int      setupSel = 0;
    eptag::TagEntry setupTag;       // being edited
    bool     setupModified = false;

    // ---- helpers for the screens (and the tests)
    const eptag::TagEntry* currentTag() const;
    bool               currentProfile(eptag::Profile& p) const;
    void               tagSize(int& w, int& h) const;   // the current tag's drawing size: width x visible rows
    const eptag::Bitmap& view();                         // the design rendered (cached)
    const eptag::Bitmap& filesPreview();                 // the selected file, as the tag would show it
    std::string        fieldValue(Field f) const;        // the selected element's (or the design's) value as text
    std::vector<std::string> valueKeys() const;          // the design's {placeholders}
    std::string        sampleValue(const std::string& key) const;
    bool               sizeMatchesTag() const;
    eptag::Element*    selected();
    const eptag::Element* selected() const;
    eptag::Element*    paintLayer(bool create);           // the canvas-sized bitmap element "paint"
    static bool        elementBox(const eptag::Element& e, int& x, int& y, int& w, int& h);
    static std::string elementSummary(const eptag::Element& e);   // "TEXT {PRINTER}"
    int                undoCount() const { return static_cast<int>(undo_.size()); }

    // ---- actions (keys call these; the tests and previews too)
    void openDesignScreen();
    void newDesign(int templateIndex);                    // -2 blank, else templates() index; at the tag's size
    bool openDesignFile(const std::string& path);
    bool importPicture(const std::string& path, bool asNewDesign);
    bool saveDesignAs(const std::string& name);           // into Paths::designs, ".eptag" added
    void fitToTag();
    void addElement(eptag::ElementType type);
    void deleteSelected();
    void duplicateSelected();
    void moveSelected(int dx, int dy);                    // MOVE or SIZE, by editMode
    void adjustField(Field f, int dir);                   // left / right in PROPERTIES
    bool setFieldText(Field f, const std::string& text);  // a text entry's result
    void setValue(const std::string& key, const std::string& value);
    void paintAt(int x0, int y0, int x1, int y1);         // brush squares along a line, current ink
    void floodFill(int x, int y);
    void clearPaint();
    void undoStep();
    void redoStep();
    void startScan();
    void openSend(bool testPattern);
    void startSend();
    void openSetup();
    bool saveRegistry();
    void openFiles(FilesPurpose purpose, FilesTab tab);
    void refreshFiles();
    void rebuildTagRows();
    void showToast(const std::string& text, bool warn = false, uint32_t ms = 2200);
    void beginEntry(EntryFor target, int index, const std::string& label, const std::string& text, bool numeric,
                    bool multiline = false);

    eptag::Registry& registry(){ return registry_; }
    const Paths&     paths() const { return o_.paths; }

private:
    void keyEntry(const KeyEvent& k);
    void keyTags(const KeyEvent& k);
    void keyDesign(const KeyEvent& k);
    void keyProps(const KeyEvent& k);
    void keyList(const KeyEvent& k);
    void keyAdd(const KeyEvent& k);
    void keyValues(const KeyEvent& k);
    void keyFiles(const KeyEvent& k);
    void keyPaint(const KeyEvent& k);
    void keySend(const KeyEvent& k);
    void keySetup(const KeyEvent& k);
    void keyConfirm(const KeyEvent& k);
    void acceptEntry();
    void askConfirm(const std::string& text, const std::string& yes, int action, int arg = 0);
    void doConfirmed(int action, int arg);

    void pushUndo(int kind = 0);   // kind != 0: repeated actions of one kind (and element) make one step
    void changed(bool structure = false);
    void selectElement(int i);
    void loadDesign(const eptag::Design& d, const std::string& path, bool isModified);
    void loadState();
    void pollRadio();
    void setupAdjust(int dir);
    void moveCursor(int dx, int dy);
    void clampCursor();

    Options        o_;
    Radio&         radio_;
    eptag::Registry registry_;
    StateFile      state_;
    std::map<std::string, std::string> simSent_;   // simulated sends: kept in memory only
    std::vector<eptag::FoundTag> found_;           // the last scan
    std::string    pendingName_;                   // a save waiting for "replace?"
    Screen         sendFrom_ = Screen::Tags;
    bool           quit_ = false;
    bool           changed_ = true;
    uint32_t       splashUntil_ = 0;
    bool           started_ = false;

    eptag::Bitmap  view_;
    bool           viewDirty_ = true;
    DecodeCache    decodeCache_;
    eptag::Bitmap  filesPreview_;
    int            previewTab_ = -1, previewSel_ = -1;

    std::vector<eptag::Design> undo_, redo_;
    int            lastUndoKind_ = 0;
    int            lastUndoSel_ = -2;
};

}  // namespace et
