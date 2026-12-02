#include "eptag/encode.h"

#include <stdio.h>
#include <string.h>

namespace eptag {

namespace {
template <typename Img>
Img scanOf(const Img& drawing, const Profile& p){
    if (drawing.width() != p.width || drawing.height() != p.height) return Img();
    Img scan = rotateCcw(drawing, p.rotationCcw);
    if (p.mirrorX) scan = mirrorHorizontal(scan);
    if (p.mirrorY) scan = mirrorVertical(scan);
    return scan;
}

void putU32(uint8_t* p, uint32_t v){
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
    p[2] = static_cast<uint8_t>(v >> 16);
    p[3] = static_cast<uint8_t>(v >> 24);
}
}  // namespace

Bitmap toScanCanvas(const Bitmap& drawing, const Profile& profile){ return scanOf(drawing, profile); }
RgbaImage toScanCanvas(const RgbaImage& drawing, const Profile& profile){ return scanOf(drawing, profile); }

void packPlanes(const Bitmap& scan, std::vector<uint8_t>& white, std::vector<uint8_t>& red){
    const size_t count = static_cast<size_t>(scan.width()) * scan.height();
    white.assign((count + 7) / 8, 0);
    red.assign((count + 7) / 8, 0);
    const std::vector<uint8_t>& px = scan.data();
    for (size_t i = 0; i < count; i++){
        const uint8_t mask = static_cast<uint8_t>(1 << (7 - (i % 8)));
        if (px[i] == static_cast<uint8_t>(Ink::White)) white[i / 8] |= mask;
        if (px[i] == static_cast<uint8_t>(Ink::Red)) red[i / 8] |= mask;
    }
}

void packPlanes(const RgbaImage& scan, std::vector<uint8_t>& white, std::vector<uint8_t>& red){
    const size_t count = static_cast<size_t>(scan.width()) * scan.height();
    white.assign((count + 7) / 8, 0);
    red.assign((count + 7) / 8, 0);
    const std::vector<uint8_t>& px = scan.data();
    for (size_t i = 0; i < count; i++){
        Rgb c;
        c.r = px[i * 4];
        c.g = px[i * 4 + 1];
        c.b = px[i * 4 + 2];
        const uint8_t mask = static_cast<uint8_t>(1 << (7 - (i % 8)));
        if (luminance(c) > 128) white[i / 8] |= mask;
        if (isRed(c)) red[i / 8] |= mask;
    }
}

bool lineBlocks(const std::vector<uint8_t>& white, const std::vector<uint8_t>* red, int lines, int linePixels,
                std::vector<uint8_t>& out, std::string* err){
    char s[128];
    if (linePixels % 8 != 0){
        snprintf(s, sizeof(s), "the Lines format needs lines of a multiple of 8 pixels (these have %d)", linePixels);
        if (err) *err = s;
        return false;
    }
    const int lineBytes = linePixels / 8;
    if (lineBytes + 7 > 255){
        snprintf(s, sizeof(s), "lines of %d bytes do not fit the 1-byte header", lineBytes);
        if (err) *err = s;
        return false;
    }
    const std::vector<uint8_t>* planes[2] = {&white, red};
    const int nPlanes = red ? 2 : 1;
    out.assign(4 + static_cast<size_t>(nPlanes) * lines * (7 + lineBytes), 0);
    size_t pos = 4;
    for (int p = 0; p < nPlanes; p++){
        const std::vector<uint8_t>& plane = *planes[p];
        for (int line = 0; line < lines; line++){
            out[pos++] = kLineHeader;
            out[pos++] = static_cast<uint8_t>(lineBytes + 7);
            out[pos++] = static_cast<uint8_t>(lineBytes);
            pos += 4;   // QuickLZ control word zero: literals only
            const size_t from = static_cast<size_t>(line) * lineBytes;
            for (int k = 0; k < lineBytes; k++) out[pos + k] = from + k < plane.size() ? plane[from + k] : 0;
            pos += lineBytes;
        }
    }
    putU32(out.data(), static_cast<uint32_t>(out.size()));
    return true;
}

namespace {
bool assemble(const std::vector<uint8_t>& white, const std::vector<uint8_t>& red, bool second, PayloadFormat f,
              int lines, int linePixels, std::vector<uint8_t>& out, std::string* err){
    if (f == PayloadFormat::Planes){
        out = white;
        if (second) out.insert(out.end(), red.begin(), red.end());
        return true;
    }
    return lineBlocks(white, second ? &red : nullptr, lines, linePixels, out, err);
}
}  // namespace

bool encode(const Bitmap& scan, const Profile& profile, std::vector<uint8_t>& out, std::string* err){
    char s[160];
    if (profile.colors == ColorMode::BlackWhiteRedYellow){
        if (err) *err = "four-colour (BWRY) tags use another format, which is not supported";
        return false;
    }
    if (scan.width() != profile.scanWidth() || scan.height() != profile.scanHeight()){
        snprintf(s, sizeof(s), "the canvas is %dx%d, but the profile expects %dx%d", scan.width(), scan.height(),
                 profile.scanWidth(), profile.scanHeight());
        if (err) *err = s;
        return false;
    }
    std::vector<uint8_t> white, red;
    packPlanes(scan, white, red);
    return assemble(white, red, profile.hasSecondColor(), profile.format, scan.width(), scan.height(), out, err);
}

bool encode(const RgbaImage& scan, bool secondColor, PayloadFormat format, std::vector<uint8_t>& out,
            std::string* err){
    std::vector<uint8_t> white, red;
    packPlanes(scan, white, red);
    return assemble(white, red, secondColor, format, scan.width(), scan.height(), out, err);
}

}  // namespace eptag
