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
    if (scan.width() != profile.scanWidth() || scan.height() != profile.scanHeight()){
        snprintf(s, sizeof(s), "the canvas is %dx%d, but the profile expects %dx%d", scan.width(), scan.height(),
                 profile.scanWidth(), profile.scanHeight());
        if (err) *err = s;
        return false;
    }
    // The Poshiji tags take their four colours in an XTEK object
    if (profile.format == PayloadFormat::Xtek){
        return xte::imageObject(xte::packPixels(scan), scan.width(), scan.height(), out, err);
    }
    if (profile.colors == ColorMode::BlackWhiteRedYellow){
        if (err) *err = "four-colour (BWRY) PickSmart tags use another format, which is not supported";
        return false;
    }
    std::vector<uint8_t> white, red;
    if (profile.colors == ColorMode::BlackWhiteYellow){
        // One colour plane, which a black-white-yellow tag shows in yellow
        Bitmap s = scan;
        for (uint8_t& v : s.data()){
            if (v == static_cast<uint8_t>(Ink::Yellow)) v = static_cast<uint8_t>(Ink::Red);
        }
        packPlanes(s, white, red);
    } else {
        packPlanes(scan, white, red);
    }
    return assemble(white, red, profile.hasSecondColor(), profile.format, scan.width(), scan.height(), out, err);
}

bool encode(const RgbaImage& scan, bool secondColor, PayloadFormat format, std::vector<uint8_t>& out,
            std::string* err){
    if (format == PayloadFormat::Xtek) return xte::imageObject(xte::packPixels(scan), scan.width(), scan.height(), out, err);
    std::vector<uint8_t> white, red;
    packPlanes(scan, white, red);
    return assemble(white, red, secondColor, format, scan.width(), scan.height(), out, err);
}

// ---------------------------------------------------------------- Poshiji (XTE)

namespace xte {

namespace {
// After the total length: one image, its record at offset 17, at x 0 and y 0
const uint8_t kObjectHeader[13] = {0x01, 0, 0, 0, 0x11, 0, 0, 0, 0, 0, 0, 0, 0};
const uint8_t kCompressionRle = 1;

void putBe32(uint8_t* p, uint32_t v){
    p[0] = static_cast<uint8_t>(v >> 24);
    p[1] = static_cast<uint8_t>(v >> 16);
    p[2] = static_cast<uint8_t>(v >> 8);
    p[3] = static_cast<uint8_t>(v);
}
uint32_t be32(const uint8_t* p){
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3];
}
uint32_t sumFrom12(const uint8_t* p, size_t n){
    uint32_t s = 0;
    for (size_t i = 12; i < n; i++) s += p[i];
    return s;
}
template <typename Img, typename CodeOf>
std::vector<uint8_t> pack(const Img& scan, CodeOf codeOf){
    const int rb = rowBytes(scan.width());
    std::vector<uint8_t> out(static_cast<size_t>(rb) * scan.height(), 0);
    for (int y = 0; y < scan.height(); y++){
        for (int x = 0; x < scan.width(); x++){
            out[static_cast<size_t>(y) * rb + x / 4] |= static_cast<uint8_t>(codeOf(x, y) << (6 - 2 * (x % 4)));
        }
    }
    return out;
}
}  // namespace

uint8_t code(Ink ink){
    return ink == Ink::Red ? Red : ink == Ink::Yellow ? Yellow : ink == Ink::White ? White : Black;
}

uint8_t code(const Rgb& c){
    return code(inkOfRgb(c));
}

std::vector<uint8_t> packPixels(const Bitmap& scan){
    return pack(scan, [&](int x, int y){ return code(scan.get(x, y)); });
}

std::vector<uint8_t> packPixels(const RgbaImage& scan){
    const std::vector<uint8_t>& px = scan.data();
    return pack(scan, [&](int x, int y){
        const size_t i = (static_cast<size_t>(y) * scan.width() + x) * 4;
        Rgb c;
        c.r = px[i];
        c.g = px[i + 1];
        c.b = px[i + 2];
        return code(c);
    });
}

std::vector<uint8_t> runLength(const uint8_t* d, size_t n){
    std::vector<uint8_t> out;
    out.reserve(n / 4 + 2);
    size_t pos = 0;
    while (pos < n){
        const uint8_t v = d[pos];
        size_t end = pos + 1;
        while (end < n && end - pos < 255 && d[end] == v) end++;
        out.push_back(static_cast<uint8_t>(end - pos));
        out.push_back(v);
        pos = end;
    }
    return out;
}

bool runLengthDecode(const uint8_t* d, size_t n, std::vector<uint8_t>& out){
    out.clear();
    if (n % 2) return false;
    for (size_t i = 0; i < n; i += 2){
        if (d[i] == 0) return false;
        out.insert(out.end(), d[i], d[i + 1]);
    }
    return true;
}

bool imageObject(const std::vector<uint8_t>& pixels, int width, int height, std::vector<uint8_t>& out, std::string* err){
    const size_t want = static_cast<size_t>(rowBytes(width)) * height;
    if (width <= 0 || height <= 0 || pixels.size() != want){
        char s[96];
        snprintf(s, sizeof(s), "expected %u bytes of packed pixels, got %u", static_cast<unsigned>(want),
                 static_cast<unsigned>(pixels.size()));
        if (err) *err = s;
        return false;
    }
    const size_t half = pixels.size() / 2;
    const std::vector<uint8_t> first = runLength(pixels.data(), half);
    const std::vector<uint8_t> second = runLength(pixels.data() + half, pixels.size() - half);
    const size_t dataLength = first.size() + second.size();
    out.assign(kDataOffset + dataLength, 0);
    out[0] = 'X';
    out[1] = 'T';
    out[2] = 'E';
    out[3] = 'K';
    memcpy(&out[12], kObjectHeader, sizeof(kObjectHeader));
    putBe32(&out[25], static_cast<uint32_t>(width));
    putBe32(&out[29], static_cast<uint32_t>(height));
    out[33] = kCompressionRle;
    putBe32(&out[34], static_cast<uint32_t>(dataLength));
    if (!first.empty()) memcpy(&out[kDataOffset], first.data(), first.size());
    if (!second.empty()) memcpy(&out[kDataOffset + first.size()], second.data(), second.size());
    putBe32(&out[4], sumFrom12(out.data(), out.size()));
    putBe32(&out[8], static_cast<uint32_t>(out.size()));
    return true;
}

bool parseObject(const uint8_t* obj, size_t n, Image& out, std::string* err){
    const char* problem = nullptr;
    if (n < static_cast<size_t>(kDataOffset) || memcmp(obj, "XTEK", 4) != 0) problem = "not an XTEK object";
    else if (be32(obj + 4) != sumFrom12(obj, n)) problem = "the XTEK object's sum does not match";
    else if (be32(obj + 8) != n) problem = "the XTEK object's length does not match";
    else if (memcmp(obj + 12, kObjectHeader, sizeof(kObjectHeader)) != 0 || obj[33] != kCompressionRle)
        problem = "the XTEK object is not one run-length coded full-screen record";
    else if (be32(obj + 34) != n - kDataOffset) problem = "the XTEK record's coded length does not match";
    if (!problem){
        out.width = static_cast<int>(be32(obj + 25));
        out.height = static_cast<int>(be32(obj + 29));
        if (!runLengthDecode(obj + kDataOffset, n - kDataOffset, out.pixels)) problem = "the XTEK run-length data is broken";
        else if (out.width <= 0 || out.height <= 0 || out.width > 4096 || out.height > 4096
                 || out.pixels.size() != static_cast<size_t>(rowBytes(out.width)) * out.height)
            problem = "the XTEK record's pixels do not fill its size";
    }
    if (problem){
        if (err) *err = problem;
        return false;
    }
    return true;
}

}  // namespace xte

}  // namespace eptag
