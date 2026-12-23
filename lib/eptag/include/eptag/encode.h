#pragma once

// The drawing turned into the bytes a tag expects (docs/design.md §3): the
// scan canvas (rotation, then mirrors, like hass-ble-esl's scan_order), then
// the planes packed row by row, most significant bit first, or, for a Poshiji
// tag, the 2-bit pixels in an XTEK object (§3.2).

#include <stdint.h>

#include <string>
#include <vector>

#include "image.h"
#include "profile.h"

namespace eptag {

constexpr uint8_t kLineHeader = 0x75;

// Empty result when the drawing is not profile.width x profile.height
Bitmap    toScanCanvas(const Bitmap& drawing, const Profile& profile);
RgbaImage toScanCanvas(const RgbaImage& drawing, const Profile& profile);

// White plane (1 = white) and red plane (1 = red), MSB first, a last partial
// byte padded with zeros
void packPlanes(const Bitmap& scan, std::vector<uint8_t>& white, std::vector<uint8_t>& red);
// The same from RGBA with atc1441's per-pixel rules: a pixel can set both bits
void packPlanes(const RgbaImage& scan, std::vector<uint8_t>& white, std::vector<uint8_t>& red);

// The Lines format: 4 bytes of total size (uint32 LE, including these 4, as
// atc1441, hass-ble-esl and OpenEPaperLink count it), then per plane one line
// "75 n+7 n 00 00 00 00" + n bytes for each of `lines` lines
bool lineBlocks(const std::vector<uint8_t>& white, const std::vector<uint8_t>* red, int lines, int linePixels,
                std::vector<uint8_t>& out, std::string* err = nullptr);

// A scan canvas encoded with the profile's options (an XTEK object for a Poshiji profile)
bool encode(const Bitmap& scan, const Profile& profile, std::vector<uint8_t>& out, std::string* err = nullptr);
// Exactly as atc1441's getPixelData, from RGBA, with the real red plane in
// the Lines format (atc1441 sends zeros there)
bool encode(const RgbaImage& scan, bool secondColor, PayloadFormat format, std::vector<uint8_t>& out,
            std::string* err = nullptr);

// ---------------------------------------------------------------- Poshiji (XTE)
// Written from hass-ble-esl's xte/image.py and wire.py, checked against its own
// output (testdata/vectors/hass-xte-*)
namespace xte {

enum : uint8_t { Black = 0, White = 1, Yellow = 2, Red = 3 };   // the 2-bit codes
constexpr int kDataOffset = 38;   // where the run-length data starts in the object

// Four pixels a byte, each row padded to whole bytes
inline int rowBytes(int width){ return (width + 3) / 4; }
// Black, White or Red: designs have three inks, yellow is never produced
uint8_t code(Ink ink);
// Red when the pixel is red (§6.6), else white when it is light, else black
uint8_t code(const Rgb& c);
// Row by row, the first pixel in the high bits, rows padded with black
std::vector<uint8_t> packPixels(const Bitmap& scan);
std::vector<uint8_t> packPixels(const RgbaImage& scan);
// (count, value) pairs, a run split every 255 bytes
std::vector<uint8_t> runLength(const uint8_t* data, size_t n);
// The inverse; false when the pairs are broken
bool runLengthDecode(const uint8_t* data, size_t n, std::vector<uint8_t>& out);
// The XTEK object of one full-screen record; the halves of the pixels are coded apart
bool imageObject(const std::vector<uint8_t>& pixels, int width, int height, std::vector<uint8_t>& out,
                 std::string* err = nullptr);

struct Image {
    int                  width = 0, height = 0;
    std::vector<uint8_t> pixels;
    uint8_t at(int x, int y) const { return static_cast<uint8_t>(pixels[y * rowBytes(width) + x / 4] >> (6 - 2 * (x % 4)) & 3); }
};
// Takes an object apart (the simulated tag, the tests): magic, sum, lengths, the one record
bool parseObject(const uint8_t* obj, size_t n, Image& out, std::string* err = nullptr);

}  // namespace xte

}  // namespace eptag
