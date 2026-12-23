#include "app.h"

#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <algorithm>

namespace et {

using eptag::Design;
using eptag::Element;
using eptag::ElementType;
using eptag::Paint;

namespace {

constexpr int kUndoLimit = 30;

// Undo kinds: repeated actions of one kind on one element make one undo step
constexpr int kUndoMove = 1, kUndoSize = 2, kUndoPaint = 3, kUndoField = 100;

// Confirmations
constexpr int kAskDeleteTag = 1, kAskDeleteFile = 2, kAskOverwrite = 3, kAskClearPaint = 4;

std::string upper(std::string s){
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string fmt(const char* f, ...) __attribute__((format(printf, 1, 2)));
std::string fmt(const char* f, ...){
    char b[256];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof(b), f, a);
    va_end(a);
    return b;
}

std::string sizeText(int w, int h){
    return fmt("%dX%d", w, h);
}

std::string kbText(long long bytes){
    if (bytes < 1024) return fmt("%lld B", bytes);
    if (bytes < 1024 * 1024) return fmt("%.1f KB", bytes / 1024.0);
    return fmt("%.1f MB", bytes / (1024.0 * 1024.0));
}

eptag::Ink inkOfValue(int v){
    return v == 1 ? eptag::Ink::White : v == 3 ? eptag::Ink::Red : v == 4 ? eptag::Ink::Yellow : eptag::Ink::Black;
}

int clampInt(int v, int lo, int hi){
    return v < lo ? lo : v > hi ? hi : v;
}

bool parseInt(const std::string& s, int& out){
    if (s.empty()) return false;
    char* end = nullptr;
    const long v = strtol(s.c_str(), &end, 10);
    if (!end || *end != 0 || v < -100000 || v > 100000) return false;
    out = static_cast<int>(v);
    return true;
}

bool parseNumber(const std::string& s, double& out){
    if (s.empty()) return false;
    std::string t = s;
    for (char& c : t){
        if (c == ',') c = '.';
    }
    char* end = nullptr;
    const double v = strtod(t.c_str(), &end);
    if (!end || *end != 0 || !(v == v)) return false;
    out = v;
    return true;
}

// UTF-8: the start of the character before / after byte offset i
size_t prevChar(const std::string& s, size_t i){
    if (i == 0) return 0;
    i--;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) i--;
    return i;
}

size_t nextChar(const std::string& s, size_t i){
    if (i >= s.size()) return s.size();
    i++;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) i++;
    return i;
}

std::string nowStamp(){
    const time_t t = time(nullptr);
    struct tm tm;
    if (t < 1700000000 || !localtime_r(&t, &tm)) return "";
    return fmt("%04d-%02d-%02d %02d:%02d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min);
}

// "2026-12-02 15:04" -> "15:04" today, else "12-02"
std::string shortStamp(const std::string& stamp){
    if (stamp.size() < 16) return stamp;
    const std::string today = nowStamp();
    if (today.size() >= 10 && today.compare(0, 10, stamp, 0, 10) == 0) return stamp.substr(11, 5);
    return stamp.substr(5, 5);
}

template <typename T>
void cycle(T& v, const std::vector<T>& options, int dir){
    size_t i = 0;
    while (i < options.size() && !(options[i] == v)) i++;
    if (i == options.size()){
        v = options[0];
        return;
    }
    const int n = static_cast<int>(options.size());
    v = options[static_cast<size_t>(((static_cast<int>(i) + dir) % n + n) % n)];
}

uint64_t fnv(const std::vector<uint8_t>& d){
    uint64_t h = 14695981039346656037ULL;
    for (uint8_t b : d){
        h ^= b;
        h *= 1099511628211ULL;
    }
    return h;
}

const char* alignName(eptag::HAlign a){
    return a == eptag::HAlign::Center ? "center" : a == eptag::HAlign::Right ? "right" : "left";
}

const char* valignName(eptag::VAlign a){
    return a == eptag::VAlign::Middle ? "middle" : a == eptag::VAlign::Bottom ? "bottom" : "top";
}

const char* fitName(eptag::ImageFit f){
    return f == eptag::ImageFit::Cover ? "cover" : f == eptag::ImageFit::Stretch ? "stretch" : "contain";
}

const char* onOff(bool b){ return b ? "on" : "off"; }

}  // namespace

// ---------------------------------------------------------------- keys

KeyEvent KeyEvent::of(Key k, bool shift){
    KeyEvent e;
    e.key = k;
    e.shift = shift;
    return e;
}

KeyEvent KeyEvent::chr(char c, bool shift){
    KeyEvent e;
    e.key = Key::Char;
    e.ch = c;
    e.shift = shift;
    switch (tolower(static_cast<unsigned char>(c))){
        case 'f': e.arrow = Key::Up; break;
        case 'x': e.arrow = Key::Down; break;
        case 'z': e.arrow = Key::Left; break;
        case 'c': e.arrow = Key::Right; break;
        default: break;
    }
    return e;
}

// ---------------------------------------------------------------- fields

const char* fieldLabel(Field f){
    switch (f){
        case Field::Name: return "NAME";
        case Field::Background: return "BACKGROUND";
        case Field::Text: return "TEXT";
        case Field::Font: return "FONT";
        case Field::Size: return "SIZE";
        case Field::Bold: return "BOLD";
        case Field::Color: return "COLOUR";
        case Field::Align: return "ALIGN";
        case Field::VAlign: return "V ALIGN";
        case Field::Wrap: return "WRAP";
        case Field::Fit: return "FIT";
        case Field::LineSpacing: return "LINE SPACING";
        case Field::Fill: return "FILL";
        case Field::Stroke: return "STROKE";
        case Field::StrokeWidth: return "STROKE W";
        case Field::Cut: return "45 CUT";
        case Field::Value: return "VALUE";
        case Field::Max: return "MAX";
        case Field::ImgFit: return "FIT";
        case Field::Dither: return "DITHER";
        case Field::Threshold: return "THRESHOLD";
        case Field::Red: return "RED";
        case Field::Yellow: return "YELLOW";
        case Field::Invert: return "INVERT";
        case Field::Brightness: return "BRIGHTNESS";
        case Field::Contrast: return "CONTRAST";
        case Field::X: return "X";
        case Field::Y: return "Y";
        case Field::W: return "W";
        case Field::H: return "H";
        case Field::X1: return "X1";
        case Field::Y1: return "Y1";
        case Field::X2: return "X2";
        case Field::Y2: return "Y2";
        case Field::Id: return "ID";
        case Field::ShowIf: return "SHOW IF";
    }
    return "";
}

FieldKind fieldKind(Field f){
    switch (f){
        case Field::Name:
        case Field::Text:
        case Field::Value:
        case Field::Id:
        case Field::ShowIf: return FieldKind::Text;
        case Field::LineSpacing:
        case Field::Max: return FieldKind::Number;
        case Field::Background:
        case Field::Font:
        case Field::Bold:
        case Field::Color:
        case Field::Align:
        case Field::VAlign:
        case Field::Wrap:
        case Field::Fit:
        case Field::Fill:
        case Field::Stroke:
        case Field::ImgFit:
        case Field::Dither:
        case Field::Red:
        case Field::Yellow:
        case Field::Invert: return FieldKind::Choice;
        default: return FieldKind::Int;
    }
}

std::vector<Field> fieldsFor(const Element* e){
    using F = Field;
    if (!e) return {F::Name, F::Background};
    switch (e->type){
        case ElementType::Text:
            return {F::Text, F::Font, F::Size, F::Bold, F::Color, F::Align, F::VAlign, F::Wrap, F::Fit, F::X, F::Y, F::W,
                    F::H, F::LineSpacing, F::Id, F::ShowIf};
        case ElementType::Rect:
            return {F::Fill, F::Stroke, F::StrokeWidth, F::Cut, F::X, F::Y, F::W, F::H, F::Id, F::ShowIf};
        case ElementType::Ellipse:
            return {F::Fill, F::Stroke, F::StrokeWidth, F::X, F::Y, F::W, F::H, F::Id, F::ShowIf};
        case ElementType::Line:
            return {F::Stroke, F::StrokeWidth, F::X1, F::Y1, F::X2, F::Y2, F::Id, F::ShowIf};
        case ElementType::Bar:
            return {F::Value, F::Max, F::Fill, F::Stroke, F::StrokeWidth, F::X, F::Y, F::W, F::H, F::Id, F::ShowIf};
        case ElementType::Image:
            return {F::ImgFit, F::Dither, F::Threshold, F::Red, F::Yellow, F::Invert, F::Brightness, F::Contrast, F::X, F::Y, F::W,
                    F::H, F::Id, F::ShowIf};
        case ElementType::Bitmap: return {F::X, F::Y, F::Id, F::ShowIf};
        default: return {F::Id, F::ShowIf};
    }
}

const char* setupLabel(SetupRow r){
    switch (r){
        case SetupRow::Description: return "DESCRIPTION";
        case SetupRow::Type: return "TYPE";
        case SetupRow::Mirror: return "MIRROR";
        case SetupRow::Shift: return "SHIFT ROWS";
        case SetupRow::Invert: return "INVERT 180";
        case SetupRow::Resolution: return "SCAN CANVAS";
        case SetupRow::AddressType: return "ADDRESS TYPE";
        default: return "";
    }
}

// ---------------------------------------------------------------- decode cache

eptag::ImageDecoder DecodeCache::decoder(){
    return [this](const std::vector<uint8_t>& file, eptag::RgbaImage& out) -> bool {
        const uint64_t h = fnv(file);
        for (Entry& e : entries_){
            if (e.hash == h && e.size == file.size()){
                if (e.ok) out = *e.image;
                return e.ok;
            }
        }
        Entry e;
        e.hash = h;
        e.size = file.size();
        e.image = std::make_shared<eptag::RgbaImage>();
        e.ok = eptag::decodeImage(file, *e.image);
        if (e.ok) out = *e.image;
        if (entries_.size() >= 4) entries_.erase(entries_.begin());
        entries_.push_back(e);
        return e.ok;
    };
}

// ---------------------------------------------------------------- app

App::App(const Options& o, Radio& radio): o_(o), radio_(radio){
    simulate = o.simulate || radio.simulated();
    std::string err;
    if (!eptag::Registry::loadFile(o_.paths.registry, registry_, o_.persist, &err)){
        registry_ = eptag::Registry::defaults();
        if (o_.persist && !fileExists(o_.paths.registry)) showToast("TAGS.CONF: " + err, true, 4000);
    }
    if (simulate) radio_.setSimulatedTags(registry_.tags);
    loadState();
    if (o_.splashMs == 0) screen = Screen::Tags;
}

void App::loadState(){
    state_.load(o_.paths.state);
    rebuildTagRows();
    const std::string tag = state_.get("tag");
    for (size_t i = 0; i < tagRows.size(); i++){
        if (upper(tagRows[i].name) == upper(tag)) tagSel = static_cast<int>(i);
    }
    Design d;
    std::string err;
    if (fileExists(o_.paths.autosave) && eptag::loadDesignFile(o_.paths.autosave, d, &err)){
        const std::string path = state_.get("path");
        loadDesign(d, path, state_.get("modified") == "1" || path.empty());
        modified = state_.get("modified") == "1";
    } else {
        newDesign(-2);
        modified = false;
    }
}

void App::saveSession(){
    if (!o_.persist) return;
    mkdirs(o_.paths.config);
    std::string err;
    eptag::saveDesignFile(o_.paths.autosave, design, &err);
    state_.set("path", designPath);
    state_.set("modified", modified ? "1" : "0");
    if (const eptag::TagEntry* t = currentTag()) state_.set("tag", t->name);
    state_.save(o_.paths.state);
}

bool App::takeChanged(){
    const bool c = changed_;
    changed_ = false;
    return c;
}

void App::showToast(const std::string& text, bool warn, uint32_t ms){
    toast.text = text;
    toast.warn = warn;
    toast.until = now + ms;
    changed_ = true;
}

void App::tick(uint32_t nowMs){
    now = nowMs;
    if (!started_){
        started_ = true;
        splashUntil_ = now + o_.splashMs;
        if (toast.until) toast.until = now + 4000;
    }
    if (screen == Screen::Splash && now >= splashUntil_){
        screen = Screen::Tags;
        changed_ = true;
    }
    if (!toast.text.empty() && now >= toast.until){
        toast.text.clear();
        changed_ = true;
    }
    pollRadio();
}

void App::pollRadio(){
    const RadioStatus st = radio_.status();
    if (st.job == Job::Scan){
        const bool was = scanning;
        scanning = st.running;
        if (scanning || was){
            scanElapsed = st.elapsedMs;
            changed_ = true;
        }
        bool differs = st.found.size() != found_.size();
        for (size_t i = 0; !differs && i < st.found.size(); i++){
            differs = st.found[i].address != found_[i].address || st.found[i].rssi != found_[i].rssi;
        }
        if (differs){
            found_ = st.found;
            rebuildTagRows();
            changed_ = true;
        }
        if (st.finished){
            radio_.acknowledge();
            scanning = false;
            scanError = st.scanOk ? std::string() : st.scanError;
            if (st.scanOk) showToast(fmt("SCAN: %d TAG%s SEEN%s", static_cast<int>(st.found.size()),
                                         st.found.size() == 1 ? "" : "S", simulate ? " (SIMULATED)" : ""));
            else showToast("SCAN FAILED", true, 3000);
            changed_ = true;
        }
    } else if (st.job == Job::Send && (st.running || st.finished)){
        if (send.state == SendState::Running){
            send.phase = st.progress.phase;
            send.part = st.progress.part;
            send.partCount = st.progress.partCount;
            send.resends = st.resends;
            if (!st.progress.message.empty()) send.message = st.progress.message;
            send.elapsedMs = st.elapsedMs;
            changed_ = true;
        }
        if (st.finished){
            radio_.acknowledge();
            send.state = st.result.ok ? SendState::Done : SendState::Failed;
            send.phase = st.result.ok ? eptag::SendPhase::Done : eptag::SendPhase::Failed;
            send.error = st.result.ok ? std::string() : st.result.error;
            send.payloadBytes = st.result.payloadBytes;
            send.linkClosed = st.result.linkClosed;
            send.elapsedMs = st.elapsedMs;
            if (st.result.upload.partCount > 0){
                send.partCount = st.result.upload.partCount;
                if (st.result.ok) send.part = send.partCount;
            }
            if (st.result.ok){
                const std::string stamp = nowStamp();
                if (simulate) simSent_[upper(st.tag)] = stamp.empty() ? "SIM" : stamp;
                else if (!stamp.empty()){
                    state_.set("sent." + upper(st.tag), stamp);
                    if (o_.persist) state_.save(o_.paths.state);
                }
                rebuildTagRows();
                showToast(simulate ? "SENT TO THE SIMULATED TAG" : "SENT: THE TAG REFRESHES NOW (15-30 S)");
            }
            changed_ = true;
        }
    }
}

// ---------------------------------------------------------------- tags

void App::rebuildTagRows(){
    const std::string keep = tagSel >= 0 && tagSel < static_cast<int>(tagRows.size()) ? tagRows[tagSel].name : "";
    tagRows.clear();
    auto fill = [&](TagRow& r){
        for (const eptag::FoundTag& f : found_){
            uint64_t a = 0;
            bool rnd = true;
            const eptag::TagEntry* e = registry_.find(r.name);
            const bool byAddress = e && e->resolveAddress(a, rnd) && a == f.address;
            if (upper(f.name) == upper(r.name) || byAddress){
                r.seen = true;
                r.rssi = f.rssi;
                if (f.hasXte) r.battery = fmt("%d%%", f.xte.batteryPercent);
                else if (f.hasAdvert && f.advert.batteryVolts > 0) r.battery = fmt("%.1fV", f.advert.batteryVolts);
            }
        }
        const std::string key = upper(r.name);
        if (simulate){
            const auto it = simSent_.find(key);
            if (it != simSent_.end()){
                r.lastSent = shortStamp(it->second);
                r.lastSentSimulated = true;
            }
        } else {
            r.lastSent = shortStamp(state_.get("sent." + key));
        }
    };
    for (const eptag::TagEntry& t : registry_.tags){
        TagRow r;
        r.name = t.name;
        r.description = t.description;
        r.type = t.type;
        r.registered = true;
        std::string err;
        r.profileOk = t.profile(r.profile, nullptr, &err);
        if (r.profileOk){
            const int v = r.profile.visibleHeight > 0 ? r.profile.visibleHeight : r.profile.height;
            r.sizeText = sizeText(r.profile.width, v);
        } else {
            r.sizeText = "?";
        }
        fill(r);
        tagRows.push_back(r);
    }
    // Tags the scan found that the registry does not know
    for (const eptag::FoundTag& f : found_){
        bool known = false;
        for (const TagRow& r : tagRows) known |= upper(r.name) == upper(f.name);
        uint64_t a = 0;
        bool rnd = true;
        for (const eptag::TagEntry& t : registry_.tags) known |= t.resolveAddress(a, rnd) && a == f.address;
        if (known || f.name.empty()) continue;
        TagRow r;
        r.name = f.name;
        r.description = "not in tags.conf: T sets its type";
        r.sizeText = "?";
        fill(r);
        tagRows.push_back(r);
    }
    tagSel = 0;
    for (size_t i = 0; i < tagRows.size(); i++){
        if (tagRows[i].name == keep) tagSel = static_cast<int>(i);
    }
    viewDirty_ = true;
}

const eptag::TagEntry* App::currentTag() const {
    if (tagSel < 0 || tagSel >= static_cast<int>(tagRows.size())) return nullptr;
    return registry_.find(tagRows[tagSel].name);
}

bool App::currentProfile(eptag::Profile& p) const {
    const eptag::TagEntry* t = currentTag();
    return t && t->profile(p);
}

void App::tagSize(int& w, int& h) const {
    eptag::Profile p;
    if (currentProfile(p)){
        w = p.width;
        h = p.visibleHeight > 0 ? p.visibleHeight : p.height;
    } else {
        w = 296;
        h = 128;
    }
}

bool App::sizeMatchesTag() const {
    eptag::Profile p;
    if (!currentProfile(p)) return true;
    const int v = p.visibleHeight > 0 ? p.visibleHeight : p.height;
    return design.width == p.width && (design.height == v || design.height == p.height);
}

void App::startScan(){
    if (scanning || radio_.busy()){
        showToast("THE RADIO IS BUSY", true);
        return;
    }
    if (simulate) radio_.setSimulatedTags(registry_.tags);
    scanError.clear();
    if (radio_.startScan(scanSeconds)){
        scanning = true;
        scanElapsed = 0;
    }
    pollRadio();
    changed_ = true;
}

void App::keyTags(const KeyEvent& k){
    const int n = static_cast<int>(tagRows.size());
    switch (k.key){
        case Key::Up: tagSel = std::max(0, tagSel - 1); viewDirty_ = true; return;
        case Key::Down: tagSel = std::min(n - 1, tagSel + 1); viewDirty_ = true; return;
        case Key::Enter: openDesignScreen(); return;
        case Key::Esc: quit_ = true; return;
        case Key::Backspace:
            if (n > 0 && tagRows[tagSel].registered){
                askConfirm("REMOVE " + upper(tagRows[tagSel].name) + " FROM TAGS.CONF?", "ENTER REMOVES", kAskDeleteTag,
                           tagSel);
            }
            return;
        case Key::Char: break;
        default: return;
    }
    switch (k.ch){
        case 'R': startScan(); break;
        case 'S': openSend(false); break;
        case 'T': openSetup(); break;
        case 'O': openFiles(FilesPurpose::Open, FilesTab::Designs); break;
        case 'N': openFiles(FilesPurpose::New, FilesTab::Templates); break;
        case 'P':
            if (currentTag()) openSend(true);
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- key dispatch

void App::key(const KeyEvent& in){
    changed_ = true;
    if (entry.active){
        keyEntry(in);
        return;
    }
    // In navigation only the arrows repeat: holding Backspace or D must not
    // delete or copy element after element
    if (in.repeat){
        const bool arrow = in.key == Key::Up || in.key == Key::Down || in.key == Key::Left || in.key == Key::Right ||
                           (in.key == Key::Char && in.arrow != Key::None);
        if (!arrow) return;
    }
    KeyEvent k = in;
    if (k.key == Key::Char && k.arrow != Key::None) k.key = k.arrow;
    if (k.key == Key::Char) k.ch = static_cast<char>(toupper(static_cast<unsigned char>(k.ch)));
    if (confirm.active){
        keyConfirm(k);
        return;
    }
    if (screen == Screen::Splash){
        screen = Screen::Tags;
        return;
    }
    if (screen == Screen::Help){
        screen = helpFrom;
        return;
    }
    if (k.key == Key::Char && (k.ch == 'H' || k.ch == '?' || k.ch == '/')){
        helpFrom = screen;
        screen = Screen::Help;
        return;
    }
    switch (screen){
        case Screen::Tags: keyTags(k); break;
        case Screen::Design:
            switch (overlay){
                case Overlay::Props: keyProps(k); break;
                case Overlay::List: keyList(k); break;
                case Overlay::Add: keyAdd(k); break;
                case Overlay::Values: keyValues(k); break;
                default: keyDesign(k); break;
            }
            break;
        case Screen::Files: keyFiles(k); break;
        case Screen::Paint: keyPaint(k); break;
        case Screen::Send: keySend(k); break;
        case Screen::Setup: keySetup(k); break;
        default: break;
    }
}

void App::askConfirm(const std::string& text, const std::string& yes, int action, int arg){
    confirm.active = true;
    confirm.text = text;
    confirm.yes = yes;
    confirm.action = action;
    confirm.arg = arg;
}

void App::keyConfirm(const KeyEvent& k){
    if (k.key == Key::Enter){
        confirm.active = false;
        doConfirmed(confirm.action, confirm.arg);
    } else if (k.key == Key::Esc){
        confirm.active = false;
    }
}

void App::doConfirmed(int action, int arg){
    switch (action){
        case kAskDeleteTag:
            if (arg >= 0 && arg < static_cast<int>(tagRows.size())){
                const std::string name = tagRows[arg].name;
                registry_.remove(name);
                saveRegistry();
                rebuildTagRows();
                showToast("REMOVED " + upper(name));
            }
            break;
        case kAskDeleteFile: {
            const int tab = arg / 10000, i = arg % 10000;
            if (tab < 2 && i < static_cast<int>(files[tab].size())){
                const std::string path = files[tab][i].path;
                if (removeFile(path)){
                    if (path == designPath) designPath.clear();
                    showToast("DELETED " + upper(baseName(path)));
                } else {
                    showToast("COULD NOT DELETE " + upper(baseName(path)), true);
                }
                refreshFiles();
            }
            break;
        }
        case kAskOverwrite:
            saveDesignAs(pendingName_);
            break;
        case kAskClearPaint:
            clearPaint();
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- text entry

void App::beginEntry(EntryFor target, int index, const std::string& label, const std::string& text, bool numeric,
                     bool multiline){
    entry = TextEntry();
    entry.active = true;
    entry.target = target;
    entry.index = index;
    entry.label = label;
    entry.text = text;
    entry.caret = text.size();
    entry.numeric = numeric;
    entry.multiline = multiline;
    changed_ = true;
}

void App::keyEntry(const KeyEvent& k){
    std::string& t = entry.text;
    switch (k.key){
        case Key::Char: {
            char c = k.ch;
            if (entry.caps && isalpha(static_cast<unsigned char>(c))) c = static_cast<char>(c ^ 0x20);
            if (entry.numeric && !(isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '.' || c == ',')) return;
            if (t.size() >= 400) return;
            t.insert(entry.caret, 1, c);
            entry.caret++;
            break;
        }
        case Key::Left: entry.caret = prevChar(t, entry.caret); break;
        case Key::Right: entry.caret = nextChar(t, entry.caret); break;
        case Key::Up: entry.caret = 0; break;
        case Key::Down: entry.caret = t.size(); break;
        case Key::Backspace:
            if (entry.caret > 0){
                const size_t p = prevChar(t, entry.caret);
                t.erase(p, entry.caret - p);
                entry.caret = p;
            }
            break;
        case Key::Tab:
        case Key::BackTab: entry.caps = !entry.caps; break;
        case Key::Enter:
            if (entry.multiline && k.shift){
                t.insert(entry.caret, 1, '\n');
                entry.caret++;
            } else {
                acceptEntry();
            }
            break;
        case Key::Esc: entry.active = false; break;
        default: break;
    }
}

void App::acceptEntry(){
    entry.active = false;
    const std::string text = entry.text;
    switch (entry.target){
        case EntryFor::Field:
            if (!setFieldText(static_cast<Field>(entry.index), text)) showToast("NOT A NUMBER", true);
            break;
        case EntryFor::SaveName: {
            std::string name = safeFileName(text);
            if (name.size() < 6 || name.compare(name.size() - 6, 6, ".eptag") != 0) name += ".eptag";
            const std::string path = joinPath(o_.paths.designs, name);
            if (fileExists(path) && path != designPath){
                pendingName_ = name;
                askConfirm(upper(name) + " EXISTS: REPLACE IT?", "ENTER REPLACES", kAskOverwrite);
            } else {
                saveDesignAs(name);
            }
            break;
        }
        case EntryFor::Value: {
            const std::vector<std::string> keys = valueKeys();
            if (entry.index >= 0 && entry.index < static_cast<int>(keys.size())) setValue(keys[entry.index], text);
            break;
        }
        case EntryFor::Setup: {
            const SetupRow r = static_cast<SetupRow>(entry.index);
            if (r == SetupRow::Description) setupTag.description = text;
            else if (r == SetupRow::Type){
                eptag::TagType type;
                if (text.empty()) setupTag.type.clear();
                else if (eptag::parseTagType(text, type)) setupTag.type = type.text();
                else {
                    showToast("NOT A TYPE (E.G. 0033 OR PSJ-213)", true);
                    return;
                }
            } else if (r == SetupRow::Shift){
                int v = 0;
                if (!parseInt(text, v)){
                    showToast("NOT A NUMBER", true);
                    return;
                }
                setupTag.shift = clampInt(v, -64, 64);
            } else if (r == SetupRow::Resolution){
                int w = 0, h = 0;
                if (text.empty()) setupTag.resolution.clear();
                else if (eptag::parseSize(text, w, h)) setupTag.resolution = fmt("%dx%d", w, h);
                else {
                    showToast("WRITE IT AS 128X296", true);
                    return;
                }
            }
            setupModified = true;
            break;
        }
        default: break;
    }
}

// ---------------------------------------------------------------- the design

eptag::Element* App::selected(){
    return sel >= 0 && sel < static_cast<int>(design.elements.size()) ? &design.elements[sel] : nullptr;
}

const eptag::Element* App::selected() const {
    return sel >= 0 && sel < static_cast<int>(design.elements.size()) ? &design.elements[sel] : nullptr;
}

void App::selectElement(int i){
    const int n = static_cast<int>(design.elements.size());
    sel = i < 0 || i >= n ? -1 : i;
    propSel = 0;
    propTop = 0;
    listSel = sel + 1;
    lastUndoKind_ = 0;
}

void App::changed(bool structure){
    modified = true;
    viewDirty_ = true;
    changed_ = true;
    if (structure){
        const int n = static_cast<int>(design.elements.size());
        if (sel >= n) sel = n - 1;
        listSel = sel + 1;
    }
}

void App::pushUndo(int kind){
    if (kind != 0 && kind == lastUndoKind_ && sel == lastUndoSel_) return;
    undo_.push_back(design);
    if (static_cast<int>(undo_.size()) > kUndoLimit) undo_.erase(undo_.begin());
    redo_.clear();
    lastUndoKind_ = kind;
    lastUndoSel_ = sel;
}

void App::undoStep(){
    if (undo_.empty()){
        showToast("NOTHING TO UNDO");
        return;
    }
    redo_.push_back(design);
    design = undo_.back();
    undo_.pop_back();
    lastUndoKind_ = 0;
    changed(true);
    showToast("UNDONE");
}

void App::redoStep(){
    if (redo_.empty()){
        showToast("NOTHING TO REDO");
        return;
    }
    undo_.push_back(design);
    design = redo_.back();
    redo_.pop_back();
    lastUndoKind_ = 0;
    changed(true);
    showToast("REDONE");
}

void App::loadDesign(const Design& d, const std::string& path, bool isModified){
    design = d;
    designPath = path;
    modified = isModified;
    undo_.clear();
    redo_.clear();
    lastUndoKind_ = 0;
    selectElement(-1);
    overlay = Overlay::None;
    viewDirty_ = true;
    changed_ = true;
    cursorX = design.width / 2;
    cursorY = design.height / 2;
    penDown = false;
    lineAnchor = false;
}

const eptag::Bitmap& App::view(){
    if (viewDirty_ || view_.width() != design.width || view_.height() != design.height){
        eptag::RenderOptions ro;
        eptag::Profile p;
        if (currentProfile(p)) ro = eptag::renderOptionsFor(p);   // else all four colours
        ro.decode = decodeCache_.decoder();
        view_ = eptag::render(design, eptag::Values(), ro);
        viewDirty_ = false;
    }
    return view_;
}

void App::openDesignScreen(){
    if (!tagRows.empty() && !tagRows[tagSel].registered){
        openSetup();
        showToast("SET THE TAG'S TYPE FIRST", true);
        return;
    }
    screen = Screen::Design;
    overlay = Overlay::None;
    viewDirty_ = true;
    if (!sizeMatchesTag()){
        int w, h;
        tagSize(w, h);
        showToast(fmt("DESIGN %dX%d, TAG %dX%d: K FITS IT", design.width, design.height, w, h), true, 3500);
    }
}

void App::newDesign(int templateIndex){
    int w, h;
    tagSize(w, h);
    Design d;
    std::string label = "BLANK";
    if (templateIndex >= 0 && templateIndex < static_cast<int>(templates().size())){
        std::string err;
        if (!eptag::parseDesign(templates()[templateIndex].json, d, &err)){
            showToast("TEMPLATE: " + upper(err), true);
            return;
        }
        if (d.width != w || d.height != h) d = eptag::scaleTo(d, w, h);
        label = upper(templates()[templateIndex].name);
    } else {
        d.width = w;
        d.height = h;
        d.name = "Untitled";
    }
    if (const eptag::TagEntry* t = currentTag()) d.tag = t->name;
    loadDesign(d, "", true);
    if (started_) showToast(fmt("NEW: %s %dX%d", label.c_str(), w, h));
}

bool App::openDesignFile(const std::string& path){
    Design d;
    std::string err;
    if (!eptag::loadDesignFile(path, d, &err)){
        showToast("CANNOT OPEN: " + upper(err), true, 4000);
        return false;
    }
    // The tag it was made for, when the registry knows it
    if (!d.tag.empty()){
        for (size_t i = 0; i < tagRows.size(); i++){
            if (tagRows[i].registered && upper(tagRows[i].name) == upper(d.tag)) tagSel = static_cast<int>(i);
        }
    }
    loadDesign(d, path, false);
    screen = Screen::Design;
    if (!sizeMatchesTag()){
        int w, h;
        tagSize(w, h);
        showToast(fmt("DESIGN %dX%d, TAG %dX%d: K FITS IT", d.width, d.height, w, h), true, 3500);
    } else {
        showToast("OPENED " + upper(baseName(path)));
    }
    if (!d.warnings.empty()) showToast(upper(d.warnings[0]), true, 3500);
    return true;
}

bool App::importPicture(const std::string& path, bool asNewDesign){
    std::vector<uint8_t> file, stored;
    eptag::RgbaImage decoded;
    std::string err;
    if (!eptag::readFile(path, file)){
        showToast("CANNOT READ " + upper(baseName(path)), true);
        return false;
    }
    if (!eptag::pictureForDesign(file, stored, &decoded, &err)){
        showToast(upper(err), true, 3500);
        return false;
    }
    if (asNewDesign){
        newDesign(-2);
        design.name = stem(path);
    } else {
        pushUndo();
    }
    Element e = Element::makeImage(0, 0, design.width, design.height, stored);
    e.id = stem(path);
    // Below the paint layer, so painting stays on top
    int at = static_cast<int>(design.elements.size());
    if (at > 0 && design.elements[at - 1].type == ElementType::Bitmap && design.elements[at - 1].id == "paint") at--;
    design.elements.insert(design.elements.begin() + at, e);
    selectElement(at);
    changed(true);
    screen = Screen::Design;
    overlay = Overlay::None;
    eptag::RgbaImage kept;
    eptag::decodeImage(stored, kept);
    if (stored == file) showToast(fmt("PICTURE %dX%d ADDED", decoded.width(), decoded.height()));
    else showToast(fmt("PICTURE %dX%d KEPT AS PNG %dX%d", decoded.width(), decoded.height(), kept.width(), kept.height()));
    return true;
}

bool App::saveDesignAs(const std::string& fileName){
    std::string name = safeFileName(fileName);
    if (name.size() < 6 || name.compare(name.size() - 6, 6, ".eptag") != 0) name += ".eptag";
    if (!mkdirs(o_.paths.designs)){
        showToast("CANNOT CREATE " + o_.paths.designs, true);
        return false;
    }
    const std::string path = joinPath(o_.paths.designs, name);
    if (design.name.empty() || design.name == "Untitled") design.name = stem(name);
    std::string err;
    if (!eptag::saveDesignFile(path, design, &err)){
        showToast("NOT SAVED: " + upper(err), true, 4000);
        return false;
    }
    designPath = path;
    modified = false;
    changed_ = true;
    showToast("SAVED " + upper(name));
    if (o_.persist){
        state_.set("path", designPath);
        state_.save(o_.paths.state);
    }
    return true;
}

void App::fitToTag(){
    int w, h;
    tagSize(w, h);
    if (design.width == w && design.height == h){
        showToast(fmt("ALREADY %dX%d", w, h));
        return;
    }
    pushUndo();
    const int s = sel;
    Design d = eptag::scaleTo(design, w, h);
    if (const eptag::TagEntry* t = currentTag()) d.tag = t->name;
    design = d;
    sel = s;
    changed(true);
    cursorX = std::min(cursorX, w - 1);
    cursorY = std::min(cursorY, h - 1);
    showToast(fmt("FITTED TO THE TAG: %dX%d", w, h));
}

bool App::elementBox(const Element& e, int& x, int& y, int& w, int& h){
    if (e.type == ElementType::Line){
        const int s = std::max(1, e.strokeWidth);
        const int lo = (s - 1) / 2;
        x = std::min(e.x1, e.x2) - lo;
        y = std::min(e.y1, e.y2) - lo;
        w = std::abs(e.x2 - e.x1) + s;
        h = std::abs(e.y2 - e.y1) + s;
        return true;
    }
    x = e.x;
    y = e.y;
    w = e.w;
    h = e.h;
    return e.type != ElementType::Unknown;
}

std::string App::elementSummary(const Element& e){
    std::string s = upper(eptag::elementTypeName(e.type));
    std::string detail;
    switch (e.type){
        case ElementType::Text: detail = e.text; break;
        case ElementType::Bar: detail = e.value; break;
        default: detail = e.id; break;
    }
    for (char& c : detail){
        if (c == '\n') c = ' ';
    }
    if (!detail.empty()) s += " " + detail;
    return s;
}

void App::addElement(ElementType type){
    const int W = design.width, H = design.height;
    Element e;
    switch (type){
        case ElementType::Text:
            e = Element::makeText(8, H / 2 - 14, W - 16, 28, "TEXT", eptag::FontFace::Sans, 20, true, Paint::Black);
            e.valign = eptag::VAlign::Middle;
            e.fit = true;
            break;
        case ElementType::Rect: e = Element::makeRect(W / 2 - 30, H / 2 - 15, 60, 30, Paint::None, Paint::Black, 2); break;
        case ElementType::Ellipse:
            e = Element::makeEllipse(W / 2 - 25, H / 2 - 20, 50, 40, Paint::None, Paint::Black, 2);
            break;
        case ElementType::Line: e = Element::makeLine(8, H / 2, W - 9, H / 2, Paint::Black, 2); break;
        case ElementType::Bar: e = Element::makeBar(8, H - 24, W - 16, 14, "50", 100.0, Paint::Black, Paint::Black, 1); break;
        case ElementType::Image: openFiles(FilesPurpose::Import, FilesTab::Images); return;
        default: return;
    }
    pushUndo();
    int at = static_cast<int>(design.elements.size());
    if (at > 0 && design.elements[at - 1].type == ElementType::Bitmap && design.elements[at - 1].id == "paint") at--;
    design.elements.insert(design.elements.begin() + at, e);
    selectElement(at);
    changed(true);
    overlay = Overlay::Props;
    if (type == ElementType::Text) beginEntry(EntryFor::Field, static_cast<int>(Field::Text), "TEXT", "", false, true);
}

void App::deleteSelected(){
    if (!selected()){
        showToast("NOTHING SELECTED: TAB SELECTS");
        return;
    }
    pushUndo();
    const std::string what = elementSummary(*selected());
    design.elements.erase(design.elements.begin() + sel);
    const int n = static_cast<int>(design.elements.size());
    selectElement(sel < n ? sel : n - 1);
    changed(true);
    showToast("DELETED " + what.substr(0, 24) + ": U UNDOES");
}

void App::duplicateSelected(){
    const Element* e = selected();
    if (!e){
        showToast("NOTHING SELECTED: TAB SELECTS");
        return;
    }
    pushUndo();
    Element c = *e;
    if (c.id == "paint") c.id = "paint-copy";
    c.x += 4;
    c.y += 4;
    c.x1 += 4;
    c.y1 += 4;
    c.x2 += 4;
    c.y2 += 4;
    design.elements.insert(design.elements.begin() + sel + 1, c);
    selectElement(sel + 1);
    changed(true);
    showToast("DUPLICATED");
}

void App::moveSelected(int dx, int dy){
    Element* e = selected();
    if (!e){
        showToast("NOTHING SELECTED: TAB SELECTS");
        return;
    }
    if (e->locked){
        showToast("LOCKED IN TAG STUDIO", true);
        return;
    }
    if (editMode == EditMode::Size && e->type == ElementType::Bitmap){
        showToast("A BITMAP KEEPS ITS SIZE", true);
        return;
    }
    pushUndo(editMode == EditMode::Move ? kUndoMove : kUndoSize);
    if (editMode == EditMode::Move){
        e->x += dx;
        e->y += dy;
        e->x1 += dx;
        e->y1 += dy;
        e->x2 += dx;
        e->y2 += dy;
    } else if (e->type == ElementType::Line){
        e->x2 += dx;
        e->y2 += dy;
    } else {
        e->w = std::max(1, e->w + dx);
        e->h = std::max(1, e->h + dy);
    }
    changed();
}

std::string App::fieldValue(Field f) const {
    const Element* e = selected();
    if (!e){
        if (f == Field::Name) return design.name;
        if (f == Field::Background) return eptag::paintName(design.background);
        return "";
    }
    switch (f){
        case Field::Text: return e->text;
        case Field::Font: return eptag::fontFaceName(e->font);
        case Field::Size: return fmt("%d", e->size);
        case Field::Bold: return onOff(e->bold);
        case Field::Color: return eptag::paintName(e->color);
        case Field::Align: return alignName(e->align);
        case Field::VAlign: return valignName(e->valign);
        case Field::Wrap: return onOff(e->wrap);
        case Field::Fit: return onOff(e->fit);
        case Field::LineSpacing: return fmt("%.2f", e->lineSpacing);
        case Field::Fill: return eptag::paintName(e->fill);
        case Field::Stroke: return eptag::paintName(e->stroke);
        case Field::StrokeWidth: return fmt("%d", e->strokeWidth);
        case Field::Cut: return fmt("%d", e->cut);
        case Field::Value: return e->value;
        case Field::Max: return fmt("%g", e->max);
        case Field::ImgFit: return fitName(e->imageFit);
        case Field::Dither: return onOff(e->dither);
        case Field::Threshold: return fmt("%d", e->threshold);
        case Field::Red: return onOff(e->red);
        case Field::Yellow: return onOff(e->yellow);
        case Field::Invert: return onOff(e->invert);
        case Field::Brightness: return fmt("%d", e->brightness);
        case Field::Contrast: return fmt("%d", e->contrast);
        case Field::X: return fmt("%d", e->x);
        case Field::Y: return fmt("%d", e->y);
        case Field::W: return fmt("%d", e->w);
        case Field::H: return fmt("%d", e->h);
        case Field::X1: return fmt("%d", e->x1);
        case Field::Y1: return fmt("%d", e->y1);
        case Field::X2: return fmt("%d", e->x2);
        case Field::Y2: return fmt("%d", e->y2);
        case Field::Id: return e->id;
        case Field::ShowIf: return e->showIf;
        default: return "";
    }
}

void App::adjustField(Field f, int dir){
    Element* e = selected();
    const int k = step == 1 ? 1 : 8;
    if (!e){
        if (f == Field::Background){
            pushUndo(kUndoField + static_cast<int>(f));
            cycle(design.background, std::vector<Paint>{Paint::White, Paint::Black, Paint::Red, Paint::Yellow}, dir);
            changed();
        }
        return;
    }
    if (e->locked){
        showToast("LOCKED IN TAG STUDIO", true);
        return;
    }
    const std::vector<Paint> paints = {Paint::White, Paint::Black, Paint::Red, Paint::Yellow, Paint::None};
    const std::vector<Paint> inks = {Paint::White, Paint::Black, Paint::Red, Paint::Yellow};
    pushUndo(kUndoField + static_cast<int>(f));
    switch (f){
        case Field::Font:
            cycle(e->font, std::vector<eptag::FontFace>{eptag::FontFace::Sans, eptag::FontFace::Tech, eptag::FontFace::Mech}, dir);
            break;
        case Field::Size: e->size = clampInt(e->size + dir * (step == 1 ? 1 : 4), 1, 400); break;
        case Field::Bold: e->bold = !e->bold; break;
        case Field::Color: cycle(e->color, inks, dir); break;
        case Field::Align:
            cycle(e->align, std::vector<eptag::HAlign>{eptag::HAlign::Left, eptag::HAlign::Center, eptag::HAlign::Right}, dir);
            break;
        case Field::VAlign:
            cycle(e->valign, std::vector<eptag::VAlign>{eptag::VAlign::Top, eptag::VAlign::Middle, eptag::VAlign::Bottom}, dir);
            break;
        case Field::Wrap: e->wrap = !e->wrap; break;
        case Field::Fit: e->fit = !e->fit; break;
        case Field::LineSpacing:
            e->lineSpacing = std::max(0.5, std::min(4.0, floor((e->lineSpacing + dir * (step == 1 ? 0.05 : 0.25)) * 100 + 0.5) / 100));
            break;
        case Field::Fill: cycle(e->fill, paints, dir); break;
        case Field::Stroke: cycle(e->stroke, paints, dir); break;
        case Field::StrokeWidth: e->strokeWidth = clampInt(e->strokeWidth + dir, 1, 64); break;
        case Field::Cut: e->cut = clampInt(e->cut + dir, 0, 200); break;
        case Field::Max: e->max = std::max(1.0, e->max + dir * (step == 1 ? 1 : 10)); break;
        case Field::ImgFit:
            cycle(e->imageFit, std::vector<eptag::ImageFit>{eptag::ImageFit::Contain, eptag::ImageFit::Cover, eptag::ImageFit::Stretch}, dir);
            break;
        case Field::Dither: e->dither = !e->dither; break;
        case Field::Threshold: e->threshold = clampInt(e->threshold + dir * (step == 1 ? 4 : 32), 0, 255); break;
        case Field::Red: e->red = !e->red; break;
        case Field::Yellow: e->yellow = !e->yellow; break;
        case Field::Invert: e->invert = !e->invert; break;
        case Field::Brightness: e->brightness = clampInt(e->brightness + dir * (step == 1 ? 5 : 25), -100, 100); break;
        case Field::Contrast: e->contrast = clampInt(e->contrast + dir * (step == 1 ? 5 : 25), -100, 100); break;
        case Field::X: e->x += dir * k; break;
        case Field::Y: e->y += dir * k; break;
        case Field::W: e->w = std::max(1, e->w + dir * k); break;
        case Field::H: e->h = std::max(1, e->h + dir * k); break;
        case Field::X1: e->x1 += dir * k; break;
        case Field::Y1: e->y1 += dir * k; break;
        case Field::X2: e->x2 += dir * k; break;
        case Field::Y2: e->y2 += dir * k; break;
        default: return;   // text fields: ENTER edits them
    }
    changed();
}

bool App::setFieldText(Field f, const std::string& text){
    Element* e = selected();
    if (!e){
        if (f == Field::Name){
            pushUndo();
            design.name = text;
            changed();
        }
        return true;
    }
    int v = 0;
    double d = 0;
    const FieldKind kind = fieldKind(f);
    if (kind == FieldKind::Int && !parseInt(text, v)) return false;
    if (kind == FieldKind::Number && !parseNumber(text, d)) return false;
    pushUndo();
    switch (f){
        case Field::Text: e->text = text; break;
        case Field::Value: e->value = text; break;
        case Field::Id: e->id = text; break;
        case Field::ShowIf: e->showIf = text; break;
        case Field::Size: e->size = clampInt(v, 1, 400); break;
        case Field::LineSpacing: e->lineSpacing = std::max(0.5, std::min(4.0, d)); break;
        case Field::StrokeWidth: e->strokeWidth = clampInt(v, 1, 64); break;
        case Field::Cut: e->cut = clampInt(v, 0, 200); break;
        case Field::Max: e->max = d > 0 ? d : 1.0; break;
        case Field::Threshold: e->threshold = clampInt(v, 0, 255); break;
        case Field::Brightness: e->brightness = clampInt(v, -100, 100); break;
        case Field::Contrast: e->contrast = clampInt(v, -100, 100); break;
        case Field::X: e->x = v; break;
        case Field::Y: e->y = v; break;
        case Field::W: e->w = std::max(1, v); break;
        case Field::H: e->h = std::max(1, v); break;
        case Field::X1: e->x1 = v; break;
        case Field::Y1: e->y1 = v; break;
        case Field::X2: e->x2 = v; break;
        case Field::Y2: e->y2 = v; break;
        default: break;
    }
    changed();
    return true;
}

std::vector<std::string> App::valueKeys() const {
    return eptag::placeholderKeys(design);
}

std::string App::sampleValue(const std::string& key) const {
    const std::string* v = design.sampleValue(key);
    return v ? *v : std::string();
}

void App::setValue(const std::string& key, const std::string& value){
    pushUndo();
    bool found = false;
    for (auto& kv : design.values){
        if (kv.first == key){
            kv.second = value;
            found = true;
        }
    }
    if (!found) design.values.push_back(std::make_pair(key, value));
    changed();
}

void App::keyDesign(const KeyEvent& k){
    const int n = static_cast<int>(design.elements.size());
    const int d = k.shift ? 8 : step;
    switch (k.key){
        case Key::Up: moveSelected(0, -d); return;
        case Key::Down: moveSelected(0, d); return;
        case Key::Left: moveSelected(-d, 0); return;
        case Key::Right: moveSelected(d, 0); return;
        case Key::Tab: selectElement(sel + 1 >= n ? -1 : sel + 1); return;
        case Key::BackTab: selectElement(sel < 0 ? n - 1 : sel - 1); return;
        case Key::Enter:
            overlay = Overlay::Props;
            propSel = 0;
            propTop = 0;
            return;
        case Key::Backspace: deleteSelected(); return;
        case Key::Esc:
            screen = Screen::Tags;
            overlay = Overlay::None;
            return;
        case Key::Char: break;
        default: return;
    }
    switch (k.ch){
        case ']': selectElement(sel + 1 >= n ? -1 : sel + 1); break;
        case '[': selectElement(sel < 0 ? n - 1 : sel - 1); break;
        case 'E':
            overlay = Overlay::Props;
            propSel = 0;
            propTop = 0;
            break;
        case 'M':
            editMode = editMode == EditMode::Move ? EditMode::Size : EditMode::Move;
            showToast(editMode == EditMode::Move ? "ARROWS MOVE" : "ARROWS RESIZE");
            break;
        case 'G':
            step = step == 1 ? 8 : 1;
            showToast(fmt("STEP %d PX", step));
            break;
        case 'L':
            overlay = Overlay::List;
            listSel = sel + 1;
            break;
        case 'A':
            overlay = Overlay::Add;
            addSel = 0;
            break;
        case 'V':
            overlay = Overlay::Values;
            valueSel = 0;
            valueTop = 0;
            break;
        case 'D': duplicateSelected(); break;
        case 'U': undoStep(); break;
        case 'Y': redoStep(); break;
        case 'P': {
            screen = Screen::Paint;
            clampCursor();
            penDown = false;
            lineAnchor = false;
            break;
        }
        case 'I': openFiles(FilesPurpose::Import, FilesTab::Images); break;
        case 'O': openFiles(FilesPurpose::Open, FilesTab::Designs); break;
        case 'N': openFiles(FilesPurpose::New, FilesTab::Templates); break;
        case 'W': {
            const std::string name = designPath.empty() ? safeFileName(design.name.empty() || design.name == "Untitled"
                                                                           ? std::string("design")
                                                                           : design.name)
                                                        : stem(designPath);
            beginEntry(EntryFor::SaveName, 0, "SAVE AS", name, false);
            break;
        }
        case 'K': fitToTag(); break;
        case 'S': openSend(false); break;
        default: break;
    }
}

void App::keyProps(const KeyEvent& k){
    const std::vector<Field> fields = fieldsFor(selected());
    const int n = static_cast<int>(fields.size());
    if (propSel >= n) propSel = n - 1;
    const Field f = fields[static_cast<size_t>(std::max(0, propSel))];
    switch (k.key){
        case Key::Up: propSel = std::max(0, propSel - 1); return;
        case Key::Down: propSel = std::min(n - 1, propSel + 1); return;
        case Key::Left: adjustField(f, -1); return;
        case Key::Right: adjustField(f, 1); return;
        case Key::Tab:
        case Key::BackTab: {
            const int m = static_cast<int>(design.elements.size());
            if (k.key == Key::Tab) selectElement(sel + 1 >= m ? -1 : sel + 1);
            else selectElement(sel < 0 ? m - 1 : sel - 1);
            return;
        }
        case Key::Enter: {
            const FieldKind kind = fieldKind(f);
            if (kind == FieldKind::Choice){
                adjustField(f, 1);
            } else {
                const Element* e = selected();
                if (e && e->locked){
                    showToast("LOCKED IN TAG STUDIO", true);
                    return;
                }
                beginEntry(EntryFor::Field, static_cast<int>(f), fieldLabel(f), fieldValue(f), kind != FieldKind::Text,
                           f == Field::Text);
            }
            return;
        }
        case Key::Esc: overlay = Overlay::None; return;
        case Key::Backspace:
            if (f == Field::Id || f == Field::ShowIf) setFieldText(f, "");
            return;
        case Key::Char: break;
        default: return;
    }
    switch (k.ch){
        case 'U': undoStep(); break;
        case 'Y': redoStep(); break;
        case 'G':
            step = step == 1 ? 8 : 1;
            showToast(fmt("STEP %d PX", step));
            break;
        default: break;
    }
}

void App::keyList(const KeyEvent& k){
    const int n = static_cast<int>(design.elements.size());
    switch (k.key){
        case Key::Up:
            listSel = std::max(0, listSel - 1);
            sel = listSel - 1;
            return;
        case Key::Down:
            listSel = std::min(n, listSel + 1);
            sel = listSel - 1;
            return;
        case Key::Left:
        case Key::Right: {
            // The drawing order: left = towards the back, right = towards the front
            const int i = listSel - 1, j = i + (k.key == Key::Left ? -1 : 1);
            if (i < 0 || j < 0 || j >= n) return;
            pushUndo();
            std::swap(design.elements[i], design.elements[j]);
            sel = j;
            listSel = j + 1;
            lastUndoKind_ = 0;
            changed();
            return;
        }
        case Key::Enter:
            sel = listSel - 1;
            overlay = Overlay::Props;
            propSel = 0;
            propTop = 0;
            return;
        case Key::Backspace:
            sel = listSel - 1;
            deleteSelected();
            listSel = sel + 1;
            return;
        case Key::Esc: overlay = Overlay::None; return;
        case Key::Char: break;
        default: return;
    }
    if (k.ch == 'D'){
        sel = listSel - 1;
        duplicateSelected();
        listSel = sel + 1;
    } else if (k.ch == 'U'){
        undoStep();
    } else if (k.ch == 'Y'){
        redoStep();
    }
}

void App::keyAdd(const KeyEvent& k){
    static const ElementType kTypes[6] = {ElementType::Text, ElementType::Rect, ElementType::Ellipse, ElementType::Line,
                                          ElementType::Bar, ElementType::Image};
    switch (k.key){
        case Key::Up: addSel = std::max(0, addSel - 1); return;
        case Key::Down: addSel = std::min(5, addSel + 1); return;
        case Key::Enter: overlay = Overlay::None; addElement(kTypes[addSel]); return;
        case Key::Esc: overlay = Overlay::None; return;
        case Key::Char: break;
        default: return;
    }
    const char* keys = "TREBLI";   // text, rect, ellipse, bar, line, image (picture)
    const ElementType byKey[6] = {ElementType::Text, ElementType::Rect, ElementType::Ellipse, ElementType::Bar,
                                  ElementType::Line, ElementType::Image};
    for (int i = 0; i < 6; i++){
        if (k.ch == keys[i]){
            overlay = Overlay::None;
            addElement(byKey[i]);
            return;
        }
    }
}

void App::keyValues(const KeyEvent& k){
    const std::vector<std::string> keys = valueKeys();
    const int n = static_cast<int>(keys.size());
    switch (k.key){
        case Key::Up: valueSel = std::max(0, valueSel - 1); return;
        case Key::Down: valueSel = std::min(n - 1, valueSel + 1); return;
        case Key::Enter:
            if (n > 0) beginEntry(EntryFor::Value, valueSel, "{" + keys[valueSel] + "}", sampleValue(keys[valueSel]), false);
            return;
        case Key::Backspace:
            if (n > 0) setValue(keys[valueSel], "");
            return;
        case Key::Esc: overlay = Overlay::None; return;
        case Key::Char:
            if (k.ch == 'U') undoStep();
            return;
        default: return;
    }
}

// ---------------------------------------------------------------- paint

eptag::Element* App::paintLayer(bool create){
    const int W = design.width, H = design.height;
    Element* old = nullptr;
    for (Element& e : design.elements){
        if (e.type == ElementType::Bitmap && e.id == "paint"){
            if (e.x == 0 && e.y == 0 && e.w == W && e.h == H) return &e;
            old = &e;
        }
    }
    if (!create) return old;
    Element layer;
    layer.type = ElementType::Bitmap;
    layer.id = "paint";
    layer.w = W;
    layer.h = H;
    eptag::resetBitmap(layer);
    if (old){
        // A paint layer of another size (the design was scaled): its pixels where they fall
        for (int j = 0; j < old->h; j++){
            for (int i = 0; i < old->w; i++) eptag::setBitmapPixel(layer, old->x + i, old->y + j, eptag::bitmapPixel(*old, i, j));
        }
        *old = layer;
        return old;
    }
    design.elements.push_back(layer);
    return &design.elements.back();
}

void App::paintAt(int x0, int y0, int x1, int y1){
    Element* layer = paintLayer(true);
    const int n = std::max(std::abs(x1 - x0), std::abs(y1 - y0));
    const int s = brush, o = (s - 1) / 2;
    for (int k = 0; k <= n; k++){
        const int cx = n == 0 ? x0 : x0 + static_cast<int>(floor((x1 - x0) * static_cast<double>(k) / n + 0.5));
        const int cy = n == 0 ? y0 : y0 + static_cast<int>(floor((y1 - y0) * static_cast<double>(k) / n + 0.5));
        for (int j = 0; j < s; j++){
            for (int i = 0; i < s; i++) eptag::setBitmapPixel(*layer, cx - o + i, cy - o + j, ink);
        }
    }
    changed(true);
}

void App::floodFill(int x, int y){
    const eptag::Bitmap img = view();
    if (x < 0 || y < 0 || x >= img.width() || y >= img.height()) return;
    const eptag::Ink target = img.get(x, y);
    if (ink != 0 && inkOfValue(ink) == target) return;
    pushUndo();
    Element* layer = paintLayer(true);
    std::vector<uint8_t> seen(static_cast<size_t>(img.width()) * img.height(), 0);
    std::vector<std::pair<int, int>> stack;
    stack.push_back(std::make_pair(x, y));
    while (!stack.empty()){
        const int cx = stack.back().first, cy = stack.back().second;
        stack.pop_back();
        if (cx < 0 || cy < 0 || cx >= img.width() || cy >= img.height()) continue;
        const size_t i = static_cast<size_t>(cy) * img.width() + cx;
        if (seen[i] || img.get(cx, cy) != target) continue;
        seen[i] = 1;
        eptag::setBitmapPixel(*layer, cx, cy, ink);
        stack.push_back(std::make_pair(cx + 1, cy));
        stack.push_back(std::make_pair(cx - 1, cy));
        stack.push_back(std::make_pair(cx, cy + 1));
        stack.push_back(std::make_pair(cx, cy - 1));
    }
    changed(true);
}

void App::clearPaint(){
    for (size_t i = 0; i < design.elements.size(); i++){
        if (design.elements[i].type == ElementType::Bitmap && design.elements[i].id == "paint"){
            pushUndo();
            design.elements.erase(design.elements.begin() + static_cast<long>(i));
            selectElement(-1);
            changed(true);
            showToast("PAINT LAYER CLEARED: U UNDOES");
            return;
        }
    }
    showToast("NOTHING PAINTED YET");
}

void App::clampCursor(){
    cursorX = clampInt(cursorX, 0, std::max(0, design.width - 1));
    cursorY = clampInt(cursorY, 0, std::max(0, design.height - 1));
}

void App::moveCursor(int dx, int dy){
    const int x0 = cursorX, y0 = cursorY;
    cursorX += dx;
    cursorY += dy;
    clampCursor();
    if (penDown && (cursorX != x0 || cursorY != y0)){
        pushUndo(kUndoPaint);
        paintAt(x0, y0, cursorX, cursorY);
    }
}

void App::keyPaint(const KeyEvent& k){
    const int d = k.shift ? 8 : step;
    switch (k.key){
        case Key::Up: moveCursor(0, -d); return;
        case Key::Down: moveCursor(0, d); return;
        case Key::Left: moveCursor(-d, 0); return;
        case Key::Right: moveCursor(d, 0); return;
        case Key::Enter:
            pushUndo();
            paintAt(cursorX, cursorY, cursorX, cursorY);
            return;
        case Key::Backspace: askConfirm("CLEAR THE WHOLE PAINT LAYER?", "ENTER CLEARS", kAskClearPaint); return;
        case Key::Esc:
            penDown = false;
            lineAnchor = false;
            screen = Screen::Design;
            for (size_t i = 0; i < design.elements.size(); i++){
                if (design.elements[i].type == ElementType::Bitmap && design.elements[i].id == "paint") selectElement(static_cast<int>(i));
            }
            return;
        case Key::Char: break;
        default: return;
    }
    switch (k.ch){
        case ' ':
            penDown = !penDown;
            lastUndoKind_ = 0;
            if (penDown){
                pushUndo(kUndoPaint);
                paintAt(cursorX, cursorY, cursorX, cursorY);
            }
            break;
        case '1': ink = 2; break;
        case '2': ink = 1; break;
        case '3': ink = 3; break;
        case '4': ink = 4; break;
        case '0':
        case 'E': ink = 0; break;
        case 'B': {
            static const int kSizes[5] = {1, 2, 3, 5, 8};
            int i = 0;
            while (i < 5 && kSizes[i] != brush) i++;
            brush = kSizes[(i + 1) % 5];
            break;
        }
        case 'G':
            step = step == 1 ? 8 : 1;
            break;
        case 'L':
            if (!lineAnchor){
                lineAnchor = true;
                anchorX = cursorX;
                anchorY = cursorY;
                showToast("LINE FROM HERE: MOVE, THEN L AGAIN");
            } else {
                lineAnchor = false;
                pushUndo();
                paintAt(anchorX, anchorY, cursorX, cursorY);
            }
            break;
        case 'K': floodFill(cursorX, cursorY); break;
        case 'U': undoStep(); break;
        case 'Y': redoStep(); break;
        default: break;
    }
}

// ---------------------------------------------------------------- files

void App::openFiles(FilesPurpose purpose, FilesTab tab){
    filesFrom = screen == Screen::Files ? filesFrom : screen;
    filesPurpose = purpose;
    filesTab = tab;
    overlay = Overlay::None;
    refreshFiles();
    screen = Screen::Files;
}

void App::refreshFiles(){
    int w, h;
    tagSize(w, h);
    for (auto& f : files) f.clear();
    for (const DirEntry& d : listFiles(o_.paths.designs, {"eptag"})){
        FileItem it;
        it.name = d.name;
        it.path = d.path;
        it.bytes = d.bytes;
        Design ds;
        std::string err;
        if (eptag::loadDesignFile(d.path, ds, &err)) it.info = sizeText(ds.width, ds.height) + "  " + kbText(d.bytes);
        else it.info = "UNREADABLE  " + kbText(d.bytes);
        files[0].push_back(it);
    }
    for (const DirEntry& d : listFiles(o_.paths.images, {"png", "jpg", "jpeg", "bmp", "gif"})){
        FileItem it;
        it.name = d.name;
        it.path = d.path;
        it.bytes = d.bytes;
        it.info = kbText(d.bytes);
        files[1].push_back(it);
    }
    FileItem blank;
    blank.name = "Blank";
    blank.templateIndex = -2;
    blank.info = sizeText(w, h);
    files[2].push_back(blank);
    for (size_t i = 0; i < templates().size(); i++){
        FileItem it;
        it.name = templates()[i].name;
        it.templateIndex = static_cast<int>(i);
        Design ds;
        if (eptag::parseDesign(templates()[i].json, ds)){
            it.info = sizeText(ds.width, ds.height);
            if (ds.width != w || ds.height != h) it.info += " > " + sizeText(w, h);
            if (!ds.name.empty()) it.name += "  " + ds.name;
        }
        files[2].push_back(it);
    }
    for (int t = 0; t < 3; t++){
        const int n = static_cast<int>(files[t].size());
        filesSel[t] = clampInt(filesSel[t], 0, std::max(0, n - 1));
    }
    previewTab_ = -1;
    changed_ = true;
}

const eptag::Bitmap& App::filesPreview(){
    const int t = static_cast<int>(filesTab);
    if (previewTab_ == t && previewSel_ == filesSel[t]) return filesPreview_;
    previewTab_ = t;
    previewSel_ = filesSel[t];
    filesPreview_ = eptag::Bitmap();
    if (files[t].empty()) return filesPreview_;
    const FileItem& it = files[t][filesSel[t]];
    eptag::Profile p;
    const bool haveProfile = currentProfile(p);
    Design d;
    std::string err;
    bool ok = false;
    if (filesTab == FilesTab::Designs){
        ok = eptag::loadDesignFile(it.path, d, &err);
    } else if (filesTab == FilesTab::Templates){
        if (it.templateIndex >= 0) ok = eptag::parseDesign(templates()[it.templateIndex].json, d, &err);
        else {
            int w, h;
            tagSize(w, h);
            d.width = w;
            d.height = h;
            ok = true;
        }
    } else {
        std::vector<uint8_t> file;
        if (eptag::readFile(it.path, file)){
            if (haveProfile) d = eptag::imageDesign(file, p, true);
            else {
                d.width = 296;
                d.height = 128;
                d.elements.push_back(Element::makeImage(0, 0, 296, 128, file));
            }
            ok = true;
        }
    }
    if (!ok) return filesPreview_;
    if (haveProfile){
        const eptag::Bitmap full = eptag::renderForProfile(d, p, eptag::Values(), decodeCache_.decoder());
        const int v = p.visibleHeight > 0 ? p.visibleHeight : p.height;
        filesPreview_ = eptag::Bitmap(full.width(), v);
        for (int y = 0; y < v; y++){
            for (int x = 0; x < full.width(); x++) filesPreview_.set(x, y, full.get(x, y));
        }
    } else {
        eptag::RenderOptions ro;
        ro.decode = decodeCache_.decoder();
        filesPreview_ = eptag::render(d, eptag::Values(), ro);
    }
    return filesPreview_;
}

void App::keyFiles(const KeyEvent& k){
    const int t = static_cast<int>(filesTab);
    const int n = static_cast<int>(files[t].size());
    switch (k.key){
        case Key::Up: filesSel[t] = std::max(0, filesSel[t] - 1); return;
        case Key::Down: filesSel[t] = std::min(std::max(0, n - 1), filesSel[t] + 1); return;
        case Key::Left: filesTab = static_cast<FilesTab>((t + 2) % 3); return;
        case Key::Right:
        case Key::Tab: filesTab = static_cast<FilesTab>((t + 1) % 3); return;
        case Key::Esc: screen = filesFrom; return;
        case Key::Backspace:
            if (n > 0 && filesTab != FilesTab::Templates){
                askConfirm("DELETE " + upper(files[t][filesSel[t]].name) + "?", "ENTER DELETES", kAskDeleteFile,
                           t * 10000 + filesSel[t]);
            }
            return;
        case Key::Enter: break;
        case Key::Char:
            if (k.ch == 'R') refreshFiles();
            return;
        default: return;
    }
    if (n == 0){
        showToast(filesTab == FilesTab::Images ? "PUT PICTURES IN ~/ET01/IMAGES" : "NO DESIGNS SAVED YET", true, 3000);
        return;
    }
    const FileItem it = files[t][filesSel[t]];
    switch (filesTab){
        case FilesTab::Designs: openDesignFile(it.path); break;
        case FilesTab::Images: importPicture(it.path, filesPurpose != FilesPurpose::Import); break;
        case FilesTab::Templates:
            newDesign(it.templateIndex);
            screen = Screen::Design;
            break;
    }
}

// ---------------------------------------------------------------- send

void App::openSend(bool testPattern){
    const eptag::TagEntry* tag = currentTag();
    if (!tag){
        showToast(tagRows.empty() ? "NO TAG: R SCANS" : "THE TAG HAS NO TYPE: T SETS IT", true, 3000);
        return;
    }
    eptag::Profile p;
    std::string err;
    if (!tag->profile(p, nullptr, &err)){
        showToast(upper(err), true, 3500);
        return;
    }
    send = SendView();
    send.tag = tag->name;
    send.profile = p;
    send.testPattern = testPattern;
    send.simulated = simulate;
    if (testPattern){
        send.what = "TEST PATTERN";
        send.drawing = eptag::renderForProfile(eptag::testPattern(p), p);
    } else {
        send.what = !design.name.empty() ? design.name : designPath.empty() ? std::string("design") : stem(designPath);
        send.drawing = eptag::renderForProfile(design, p, eptag::Values(), decodeCache_.decoder());
    }
    send.payloadBytes = static_cast<size_t>(p.payloadBytes());
    send.state = SendState::Ready;
    if (screen != Screen::Send) helpFrom = screen;
    sendFrom_ = screen;
    screen = Screen::Send;
}

void App::startSend(){
    const eptag::TagEntry* tag = registry_.find(send.tag);
    if (!tag){
        showToast("THE TAG IS NOT IN TAGS.CONF", true);
        return;
    }
    if (!radio_.startSend(*tag, send.drawing)){
        showToast("THE RADIO IS BUSY", true);
        return;
    }
    send.state = SendState::Running;
    send.phase = eptag::SendPhase::Preparing;
    send.message.clear();
    send.error.clear();
    pollRadio();
}

void App::keySend(const KeyEvent& k){
    if (send.state == SendState::Running){
        if (k.key == Key::Esc) showToast("SENDING: WAIT FOR THE END", true);
        return;
    }
    if (send.state == SendState::Ready){
        if (k.key == Key::Enter) startSend();
        else if (k.key == Key::Esc) screen = sendFrom_;
        return;
    }
    // Done or failed
    if (k.key == Key::Enter || k.key == Key::Esc) screen = sendFrom_;
    else if (k.key == Key::Char && k.ch == 'S'){
        send.state = SendState::Ready;
        startSend();
    }
}

// ---------------------------------------------------------------- setup

void App::openSetup(){
    if (tagRows.empty()) return;
    const TagRow& r = tagRows[tagSel];
    const eptag::TagEntry* t = registry_.find(r.name);
    setupTag = t ? *t : eptag::TagEntry();
    if (!t){
        // A tag only the scan knows: its name, and the type it advertises
        setupTag.name = r.name;
        for (const eptag::FoundTag& f : found_){
            eptag::TagType type;
            if (upper(f.name) == upper(r.name) && f.advertisedType(type)) setupTag.type = type.text();
        }
    }
    // A tag the list does not have yet, with the type it advertises: ESC adds it to the list
    setupModified = !t && !setupTag.type.empty();
    setupSel = 0;
    screen = Screen::Setup;
}

bool App::saveRegistry(){
    if (!o_.persist) return true;
    std::string err;
    if (!registry_.saveFile(o_.paths.registry, &err)){
        showToast("TAGS.CONF NOT SAVED: " + upper(err), true, 4000);
        return false;
    }
    return true;
}

void App::setupAdjust(int dir){
    const SetupRow r = static_cast<SetupRow>(setupSel);
    switch (r){
        case SetupRow::Type: {
            std::vector<std::string> types = {"0033", "410B"};
            for (const eptag::CatalogEntry& c : eptag::catalog()){
                const std::string code = fmt("%04X", c.deviceId);
                if (std::find(types.begin(), types.end(), code) == types.end()) types.push_back(code);
            }
            for (const eptag::XteModel& m : eptag::xteCatalog()) types.push_back(m.name);
            std::string cur = upper(setupTag.type);
            if (std::find(types.begin(), types.end(), cur) == types.end()) types.insert(types.begin(), cur.empty() ? "0033" : cur);
            cycle(cur, types, dir);
            setupTag.type = cur;
            break;
        }
        case SetupRow::Mirror:
            cycle(setupTag.mirror, std::vector<eptag::Tri>{eptag::Tri::Auto, eptag::Tri::On, eptag::Tri::Off}, dir);
            break;
        case SetupRow::Shift: setupTag.shift = clampInt(setupTag.shift + dir, -64, 64); break;
        case SetupRow::Invert: setupTag.invert = !setupTag.invert; break;
        case SetupRow::AddressType:
            setupTag.addressType = setupTag.addressType == "random" ? "public" : "random";
            break;
        default: return;
    }
    setupModified = true;
}

void App::keySetup(const KeyEvent& k){
    const int n = static_cast<int>(SetupRow::Count);
    const SetupRow r = static_cast<SetupRow>(setupSel);
    auto commit = [&](){
        if (!setupModified) return;
        eptag::TagEntry& e = registry_.upsert(setupTag.name);
        const std::string name = e.name;
        e = setupTag;
        e.name = name;
        if (saveRegistry()) showToast("TAGS.CONF SAVED");
        setupModified = false;
        rebuildTagRows();
        if (simulate) radio_.setSimulatedTags(registry_.tags);
    };
    switch (k.key){
        case Key::Up: setupSel = std::max(0, setupSel - 1); return;
        case Key::Down: setupSel = std::min(n - 1, setupSel + 1); return;
        case Key::Left: setupAdjust(-1); return;
        case Key::Right: setupAdjust(1); return;
        case Key::Enter:
            switch (r){
                case SetupRow::Description:
                    beginEntry(EntryFor::Setup, setupSel, "DESCRIPTION", setupTag.description, false);
                    break;
                case SetupRow::Type: beginEntry(EntryFor::Setup, setupSel, "TYPE (0033, PSJ-213)", setupTag.type, false); break;
                case SetupRow::Shift:
                    beginEntry(EntryFor::Setup, setupSel, "SHIFT ROWS", fmt("%d", setupTag.shift), true);
                    break;
                case SetupRow::Resolution:
                    beginEntry(EntryFor::Setup, setupSel, "SCAN CANVAS (EMPTY = FROM THE TYPE)", setupTag.resolution, false);
                    break;
                default: setupAdjust(1); break;
            }
            return;
        case Key::Esc:
            commit();
            screen = Screen::Tags;
            return;
        case Key::Char: break;
        default: return;
    }
    if (k.ch == 'T'){
        commit();
        openSend(true);
    }
}

}  // namespace et
