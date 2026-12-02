#pragma once

// The drawing turned into the bytes a tag expects (docs/design.md §3): the
// scan canvas (rotation, then mirrors, like hass-ble-esl's scan_order), then
// the planes packed row by row, most significant bit first.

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

// A scan canvas encoded with the profile's options
bool encode(const Bitmap& scan, const Profile& profile, std::vector<uint8_t>& out, std::string* err = nullptr);
// Exactly as atc1441's getPixelData, from RGBA, with the real red plane in
// the Lines format (atc1441 sends zeros there)
bool encode(const RgbaImage& scan, bool secondColor, PayloadFormat format, std::vector<uint8_t>& out,
            std::string* err = nullptr);

}  // namespace eptag
