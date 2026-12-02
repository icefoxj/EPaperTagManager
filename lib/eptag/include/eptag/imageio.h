#pragma once

// Image files through stb_image / stb_image_write (third_party/stb). Only
// this module includes stb; build with EPTAG_NO_STB to leave it out, and the
// rest of the library (the renderer skips image elements) still works.

#include <stdint.h>

#include <string>
#include <vector>

#include "image.h"

namespace eptag {

bool imageIoAvailable();
// PNG, JPEG, BMP, GIF (first frame), TGA, PSD, PNM; to RGBA
bool decodeImage(const std::vector<uint8_t>& file, RgbaImage& out);
bool readFile(const std::string& path, std::vector<uint8_t>& out);
bool writeFile(const std::string& path, const std::vector<uint8_t>& data);
bool writePng(const std::string& path, const RgbaImage& img);
bool writePng(const std::string& path, const Bitmap& b);          // pure white / black / red
// Binary PPM (P6), pure colours: the render fixtures' format
bool writePpm(const std::string& path, const Bitmap& b);
bool readPpm(const std::string& path, RgbaImage& out);

// PNG in memory (RGBA, 8 bits a channel); false without stb
bool encodePng(const RgbaImage& img, std::vector<uint8_t>& out);
// The PNG signature
bool isPng(const std::vector<uint8_t>& file);

// Pictures in designs (docs/design.md §5): only PNG decodes to the same
// pixels in C# and C++, so a picture goes into a design as PNG, at most
// kPictureMaxSide a side, opaque.
//
// True when the file can go in as it is: a PNG no larger than
// kPictureMaxSide a side (C# PictureFile.IsDesignReady)
bool isDesignReadyPicture(const std::vector<uint8_t>& file, const RgbaImage& decoded);
// toDesignPicture() encoded as PNG (C# PictureFile.ToDesignPng); empty
// without stb or when encoding fails
std::vector<uint8_t> toDesignPng(const RgbaImage& img);
// What an editor stores for an imported file (PNG, JPEG, BMP, GIF): the file
// itself when it is design-ready, else toDesignPng() of it. decoded (optional)
// receives the decoded picture. False, with a reason, when it does not decode.
bool pictureForDesign(const std::vector<uint8_t>& file, std::vector<uint8_t>& out, RgbaImage* decoded = nullptr,
                      std::string* err = nullptr);

}  // namespace eptag
