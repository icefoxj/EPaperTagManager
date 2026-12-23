#include "eptag/registry.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "eptag/advert.h"

namespace eptag {

namespace {

std::string trim(const std::string& s){
    size_t a = 0, b = s.size();
    while (a < b && isspace(static_cast<unsigned char>(s[a]))) a++;
    while (b > a && isspace(static_cast<unsigned char>(s[b - 1]))) b--;
    return s.substr(a, b - a);
}

std::string lower(std::string s){
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

bool sameNoCase(const std::string& a, const std::string& b){
    return a.size() == b.size() && lower(a) == lower(b);
}

bool parseBool(const std::string& v, bool& out){
    const std::string l = lower(v);
    if (l == "on" || l == "true" || l == "yes" || l == "1") out = true;
    else if (l == "off" || l == "false" || l == "no" || l == "0") out = false;
    else return false;
    return true;
}

}  // namespace

// ---------------------------------------------------------------- entries

bool TagEntry::profile(Profile& out, std::string* origin, std::string* err) const {
    TagType t;
    if (type.empty()){
        if (err) *err = "the registry has no type for " + name + " (add \"type = 0033\", \"type = PSJ-213\" or the right one to its section)";
        return false;
    }
    if (!parseTagType(type, t)){
        if (err) *err = "the type \"" + type + "\" of " + name + " is neither a PickSmart hex code (0033, 410B) nor a Poshiji model (PSJ-213)";
        return false;
    }
    std::string from;
    if (!profileForTagType(t, out, &from, err)) return false;
    if (origin) *origin = t.describe() + ", " + from;
    // The overrides, in the order of the C# command line: scan size, then mirror
    if (!resolution.empty()){
        int w = 0, h = 0;
        if (!parseSize(resolution, w, h)){
            if (err) *err = "the resolution \"" + resolution + "\" of " + name + " is not WIDTHxHEIGHT (for example 128x296)";
            return false;
        }
        out = out.withScanSize(w, h);
    }
    if (mirror != Tri::Auto){
        const bool on = mirror == Tri::On;
        if (on != out.mirrorX){
            out.mirrorX = on;
            out.name += on ? ", mirror on" : ", mirror off";
        }
    }
    return true;
}

bool TagEntry::resolveAddress(uint64_t& a, bool& random) const {
    // public unless told otherwise: both of the user's tags report LE public addresses (CardputerZero scan, 2026-12-02)
    random = lower(addressType) == "random";
    if (!address.empty()) return parseAddress(address, a);
    if (addressFromName(name, a)) return true;
    // A Poshiji name is the address reversed; not for a tag listed as PickSmart
    TagType t;
    if (tagType(t) && t.protocol == Protocol::PickSmart) return false;
    return xteAddressFromName(name, a);
}

// ---------------------------------------------------------------- registry

Registry Registry::defaults(){
    Registry r;
    TagEntry a;
    a.name = "NEMR92943940";
    a.description = "Tag A, 2.9\" BWR";
    a.type = "0033";
    r.tags.push_back(a);
    TagEntry b;
    b.name = "NEMR92129491";
    b.description = "Tag B, 2.1\" BWR";
    b.type = "410B";
    r.tags.push_back(b);
    return r;
}

std::string Registry::defaultPath(){
    const char* xdg = getenv("XDG_CONFIG_HOME");
    if (xdg && *xdg) return std::string(xdg) + "/et01/tags.conf";
    const char* home = getenv("HOME");
    if (home && *home) return std::string(home) + "/.config/et01/tags.conf";
#ifdef _WIN32
    const char* appdata = getenv("APPDATA");
    if (appdata && *appdata) return std::string(appdata) + "\\et01\\tags.conf";
#endif
    return "tags.conf";
}

bool Registry::parse(const std::string& text, std::string* err){
    tags.clear();
    TagEntry* cur = nullptr;
    size_t pos = 0;
    int lineNo = 0;
    char m[160];
    while (pos <= text.size()){
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = trim(text.substr(pos, nl - pos));
        pos = nl + 1;
        lineNo++;
        if (lineNo == 1 && line.size() >= 3 && static_cast<uint8_t>(line[0]) == 0xEF) line = trim(line.substr(3));   // BOM
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line[0] == '['){
            const size_t close = line.find(']');
            const std::string name = close == std::string::npos ? "" : trim(line.substr(1, close - 1));
            if (name.empty()){
                snprintf(m, sizeof(m), "line %d: a section is [TAG NAME]", lineNo);
                if (err) *err = m;
                return false;
            }
            cur = &upsert(name);
            continue;
        }
        const size_t eq = line.find('=');
        if (eq == std::string::npos){
            snprintf(m, sizeof(m), "line %d: expected key = value", lineNo);
            if (err) *err = m;
            return false;
        }
        if (!cur){
            snprintf(m, sizeof(m), "line %d: a key before the first [TAG NAME] section", lineNo);
            if (err) *err = m;
            return false;
        }
        const std::string key = lower(trim(line.substr(0, eq)));
        const std::string value = trim(line.substr(eq + 1));
        bool ok = true;
        if (key == "type") cur->type = value;
        else if (key == "description") cur->description = value;
        else if (key == "resolution") cur->resolution = value;
        else if (key == "address") cur->address = value;
        else if (key == "address_type"){
            const std::string l = lower(value);
            ok = l == "random" || l == "public";
            if (ok) cur->addressType = l;
        } else if (key == "mirror"){
            const std::string l = lower(value);
            bool b = false;
            if (l == "auto" || l.empty()) cur->mirror = Tri::Auto;
            else if ((ok = parseBool(l, b))) cur->mirror = b ? Tri::On : Tri::Off;
        } else if (key == "invert"){
            ok = parseBool(value, cur->invert);
        } else if (key == "shift"){
            char* end = nullptr;
            const long v = strtol(value.c_str(), &end, 10);
            ok = !value.empty() && end && *end == 0 && v > -1000 && v < 1000;
            if (ok) cur->shift = static_cast<int>(v);
        }
        // Unknown keys are kept out quietly: a newer program may have written them
        if (!ok){
            snprintf(m, sizeof(m), "line %d: \"%s\" is not a valid value for %s", lineNo, value.c_str(), key.c_str());
            if (err) *err = m;
            return false;
        }
    }
    return true;
}

std::string Registry::write() const {
    std::string s =
        "# E-paper tags known to eptag and the ET-01 app (docs/design.md section 7).\n"
        "# [NAME] is the advertised name; type is the hex type code.\n"
        "# Optional: mirror = auto | on | off, resolution = 128x296, shift = 0 (rows, + down),\n"
        "# invert = off (turn 180 degrees), address = FF:FF:92:94:39:40, address_type = public | random\n";
    for (const TagEntry& t : tags){
        s += "\n[" + t.name + "]\n";
        if (!t.type.empty()) s += "type = " + t.type + "\n";
        if (!t.description.empty()) s += "description = " + t.description + "\n";
        if (t.mirror != Tri::Auto) s += std::string("mirror = ") + (t.mirror == Tri::On ? "on" : "off") + "\n";
        if (!t.resolution.empty()) s += "resolution = " + t.resolution + "\n";
        if (t.shift){
            char b[32];
            snprintf(b, sizeof(b), "shift = %d\n", t.shift);
            s += b;
        }
        if (t.invert) s += "invert = on\n";
        if (!t.address.empty()) s += "address = " + t.address + "\n";
        if (!t.addressType.empty() && t.addressType != "public") s += "address_type = " + t.addressType + "\n";
    }
    return s;
}

bool Registry::saveFile(const std::string& path, std::string* err) const {
    makeParentDirs(path);
    const std::string text = write();
    FILE* f = fopen(path.c_str(), "wb");
    bool ok = f && fwrite(text.data(), 1, text.size(), f) == text.size();
    if (f && fclose(f) != 0) ok = false;
    if (!ok && err) *err = "cannot write " + path;
    return ok;
}

bool Registry::loadFile(const std::string& path, Registry& out, bool createIfMissing, std::string* err){
    FILE* f = fopen(path.c_str(), "rb");
    if (!f){
        if (errno == ENOENT && createIfMissing){
            out = defaults();
            return out.saveFile(path, err);
        }
        if (err) *err = "cannot open " + path;
        return false;
    }
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    fclose(f);
    Registry r;
    std::string e;
    if (!r.parse(text, &e)){
        if (err) *err = path + ": " + e;
        return false;
    }
    out = r;
    return true;
}

Registry Registry::loadDefault(){
    Registry r;
    if (!loadFile(defaultPath(), r, true)) r = defaults();
    return r;
}

const TagEntry* Registry::find(const std::string& name) const {
    for (const TagEntry& t : tags){
        if (sameNoCase(t.name, name)) return &t;
    }
    return nullptr;
}

const TagEntry* Registry::findByAddress(uint64_t address) const {
    for (const TagEntry& t : tags){
        uint64_t a = 0;
        bool random = true;
        if (t.resolveAddress(a, random) && a == address) return &t;
    }
    return nullptr;
}

TagEntry& Registry::upsert(const std::string& name){
    for (TagEntry& t : tags){
        if (sameNoCase(t.name, name)) return t;
    }
    TagEntry t;
    t.name = name;
    tags.push_back(t);
    return tags.back();
}

bool Registry::remove(const std::string& name){
    for (size_t i = 0; i < tags.size(); i++){
        if (sameNoCase(tags[i].name, name)){
            tags.erase(tags.begin() + static_cast<long>(i));
            return true;
        }
    }
    return false;
}

bool makeParentDirs(const std::string& filePath){
    for (size_t i = 1; i < filePath.size(); i++){
        if (filePath[i] != '/' && filePath[i] != '\\') continue;
        const std::string dir = filePath.substr(0, i);
        if (dir.size() == 2 && dir[1] == ':') continue;   // a Windows drive
#ifdef _WIN32
        if (_mkdir(dir.c_str()) != 0 && errno != EEXIST) return false;
#else
        if (mkdir(dir.c_str(), 0755) != 0 && errno != EEXIST) return false;
#endif
    }
    return true;
}

}  // namespace eptag
