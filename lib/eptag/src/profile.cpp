#include "eptag/profile.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

namespace eptag {

int Profile::payloadBytes() const {
    if (format == PayloadFormat::Planes) return planeBytes() * planeCount();
    return 4 + planeCount() * scanWidth() * (7 + scanHeight() / 8);
}

Profile Profile::withScanSize(int sw, int sh) const {
    Profile p = *this;
    char n[96];
    snprintf(n, sizeof(n), ", canvas %dx%d", sw, sh);
    p.name += n;
    p.width = isSideways() ? sh : sw;
    p.height = isSideways() ? sw : sh;
    p.visibleHeight = p.height;
    return p;
}

std::string Profile::describe() const {
    static const char* const kColors[] = {"BW", "BWR", "BWY", "BWRY"};
    char s[256];
    snprintf(s, sizeof(s), "%s: drawing %dx%d, canvas %dx%d, rotation %d, mirror %s, %s, %s, %d bytes", name.c_str(),
             width, height, scanWidth(), scanHeight(), rotationCcw, mirrorX ? "on" : "off",
             kColors[static_cast<int>(colors) & 3], format == PayloadFormat::Planes ? "planes" : "lines",
             payloadBytes());
    return s;
}

// ---------------------------------------------------------------- decodeTypes

DecodedType decodeType(uint16_t code){
    DecodedType d;
    d.code = code;
    d.resolutionIndex = (code >> 5) & 63;
    d.display = static_cast<DisplayKind>((code >> 3) & 3);
    d.colorCode = ((code >> 1) & 3) + ((code >> 10) & 12);
    d.compression = (code & 0x4000) == 0;
    // atc1441's table gives the canvas width x height; indices outside it
    // leave the uploader's fields as they were (here: 0 = unknown)
    static const int kSizes[][2] = {{104, 212}, {128, 296}, {400, 300}, {384, 640}, {640, 960}, {132, 250},
                                    {96, 196},  {480, 640}, {128, 250}, {800, 480}, {480, 280}};
    if (d.resolutionIndex < 11){
        d.canvasWidth = kSizes[d.resolutionIndex][0];
        d.canvasHeight = kSizes[d.resolutionIndex][1];
    }
    // TFT, EPA and EPA2 mirror; EPA1 does not. Bit 0 (singleDoubleMirror) is unused.
    d.mirror = d.display != DisplayKind::Epa1;
    return d;
}

bool DecodedType::toProfile(Profile& out, std::string* err) const {
    char s[160];
    if (!knownSize()){
        snprintf(s, sizeof(s), "type 0x%04X has resolution index %d, which atc1441 does not know: give the resolution",
                 code, resolutionIndex);
        if (err) *err = s;
        return false;
    }
    if (!knownColors()){
        snprintf(s, sizeof(s), "type 0x%04X has colour code %d, which is not supported", code, colorCode);
        if (err) *err = s;
        return false;
    }
    snprintf(s, sizeof(s), "type 0x%04X (decodeTypes)", code);
    Profile p;
    p.name = s;
    p.colors = colors();
    p.format = compression ? PayloadFormat::Lines : PayloadFormat::Planes;
    p.mirrorX = mirror;
    if (canvasWidth < canvasHeight){
        p.width = canvasHeight;
        p.height = canvasWidth;
        p.rotationCcw = 270;
        p.visibleHeight = canvasWidth;
    } else {
        p.width = canvasWidth;
        p.height = canvasHeight;
        p.rotationCcw = 0;
        p.visibleHeight = canvasHeight;
    }
    out = p;
    return true;
}

// ---------------------------------------------------------------- catalogue

namespace {
Profile model(const char* name, int w, int h, int rot, bool mx, ColorMode c, int visible){
    Profile p;
    p.name = name;
    p.width = w;
    p.height = h;
    p.rotationCcw = rot;
    p.mirrorX = mx;
    p.mirrorY = false;
    p.colors = c;
    p.format = PayloadFormat::Planes;
    p.visibleHeight = visible;
    return p;
}
}  // namespace

// From hass-ble-esl's catalogue (custom_components/ble_esl/esl_ble/picksmart/
// devices.py): only black-and-white or BWR models with no real QuickLZ
const std::vector<CatalogEntry>& catalog(){
    static const std::vector<CatalogEntry> kModels = {
        {0x000B, model("2.1\" BWR 212x104", 212, 104, 270, true, ColorMode::BlackWhiteRed, 104)},
        // gicisky-tag draws only 122 rows on this model; the bottom 6 are off the screen
        {0x010B, model("2.1\" BWR 250x128", 250, 128, 270, true, ColorMode::BlackWhiteRed, 122)},
        {0x0028, model("2.9\" BW 296x128", 296, 128, 90, false, ColorMode::BlackWhite, 128)},
        {0x0033, model("2.9\" BWR 296x128", 296, 128, 90, false, ColorMode::BlackWhiteRed, 128)},
        {0x004B, model("4.2\" BWR 400x300", 400, 300, 0, false, ColorMode::BlackWhiteRed, 300)},
    };
    return kModels;
}

bool profileForType(uint16_t typeCode, Profile& out, std::string* origin, std::string* err){
    const int deviceId = typeCode & 0x3FFF;
    char s[96];
    for (const CatalogEntry& e : catalog()){
        if (e.deviceId == deviceId){
            out = e.profile;
            if (origin){
                snprintf(s, sizeof(s), "hass-ble-esl catalogue (model 0x%04X)", deviceId);
                *origin = s;
            }
            return true;
        }
    }
    if (!decodeType(typeCode).toProfile(out, err)) return false;
    if (origin) *origin = "atc1441 decodeTypes";
    return true;
}

bool parseTypeCode(const std::string& text, uint16_t& out){
    std::string t;
    for (char c : text){
        if (!isspace(static_cast<unsigned char>(c))) t += c;
    }
    if (t.size() > 2 && t[0] == '0' && (t[1] == 'x' || t[1] == 'X')) t = t.substr(2);
    if (t.empty() || t.size() > 4) return false;
    for (char c : t){
        if (!isxdigit(static_cast<unsigned char>(c))) return false;
    }
    out = static_cast<uint16_t>(strtoul(t.c_str(), nullptr, 16));
    return true;
}

bool parseSize(const std::string& text, int& width, int& height){
    // "128x296", "128X296" or with the UTF-8 multiplication sign (C3 97)
    std::string t;
    for (size_t i = 0; i < text.size(); i++){
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == 0xC3 && i + 1 < text.size() && static_cast<unsigned char>(text[i + 1]) == 0x97){
            t += 'x';
            i++;
        } else if (c == 'X'){
            t += 'x';
        } else if (!isspace(c)){
            t += static_cast<char>(c);
        }
    }
    const size_t x = t.find('x');
    if (x == std::string::npos || x == 0 || x + 1 >= t.size()) return false;
    for (size_t i = 0; i < t.size(); i++){
        if (i != x && !isdigit(static_cast<unsigned char>(t[i]))) return false;
    }
    width = atoi(t.substr(0, x).c_str());
    height = atoi(t.substr(x + 1).c_str());
    return width > 0 && height > 0;
}

}  // namespace eptag
