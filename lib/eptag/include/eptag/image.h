#pragma once

// Images: the tag's inks (Bitmap) and plain RGBA pictures (RgbaImage),
// the reduction of a picture to the inks (the 2026-12-02 rules, from
// atc1441's getPixelData), and the quarter turns, mirrors and shifts that
// map a drawing to the panel's scan order.

#include <stdint.h>

#include <string>
#include <vector>

namespace eptag {

// The colours of a tag: black and white, and red, yellow or both. The values
// are what Bitmap stores (the C# Ink's too).
enum class Ink : uint8_t { White = 0, Black = 1, Red = 2, Yellow = 3 };

struct Rgb {
    uint8_t r = 0;
    uint8_t g = 0;
    uint8_t b = 0;
};

constexpr Rgb kWhiteRgb = {255, 255, 255};
constexpr Rgb kBlackRgb = {0, 0, 0};
constexpr Rgb kRedRgb = {255, 0, 0};
constexpr Rgb kYellowRgb = {255, 255, 0};

Rgb rgbOf(Ink ink);

// The ink a tag with these colours shows for `ink` (docs/design.md §6.1): a
// colour the tag lacks becomes its other colour (yellow -> red, red ->
// yellow), else black. C# TagBitmap.Fit.
Ink fitInk(Ink ink, bool red, bool yellow);

// An image as the tag shows it: one ink per pixel, row by row.
class Bitmap {
public:
    Bitmap() {}
    Bitmap(int width, int height, Ink fill = Ink::White);

    int  width() const { return w_; }
    int  height() const { return h_; }
    bool empty() const { return w_ <= 0 || h_ <= 0; }

    // Outside the image get() returns White and set() does nothing
    Ink  get(int x, int y) const;
    void set(int x, int y, Ink ink);
    void fill(Ink ink);
    int  count(Ink ink) const;

    const std::vector<uint8_t>& data() const { return px_; }
    std::vector<uint8_t>&       data() { return px_; }

    bool operator==(const Bitmap& o) const { return w_ == o.w_ && h_ == o.h_ && px_ == o.px_; }
    bool operator!=(const Bitmap& o) const { return !(*this == o); }

private:
    int w_ = 0;
    int h_ = 0;
    std::vector<uint8_t> px_;
};

// 4 bytes per pixel (R, G, B, A), row by row: the order of an HTML canvas's
// ImageData, which made comparing with atc1441's code easy.
class RgbaImage {
public:
    RgbaImage() {}
    RgbaImage(int width, int height);   // all bytes zero
    static RgbaImage filled(int width, int height, Rgb c);

    int  width() const { return w_; }
    int  height() const { return h_; }
    bool empty() const { return w_ <= 0 || h_ <= 0; }

    Rgb  get(int x, int y) const;       // outside: white
    void set(int x, int y, Rgb c);      // alpha 255; outside: nothing

    const std::vector<uint8_t>& data() const { return px_; }
    std::vector<uint8_t>&       data() { return px_; }

private:
    int w_ = 0;
    int h_ = 0;
    std::vector<uint8_t> px_;
};

// What a tag with these colours can show: fitInk() on every pixel (C#
// TagBitmap.ForColors)
Bitmap forColors(const Bitmap& b, bool red, bool yellow);

// atc1441's rules: white when the luminance passes 128 (or the threshold),
// red when R > 170 and G < 170; and yellow, on a tag that has it, when
// R > 170, G > 170 and B < 128 (docs/design.md §6.6).
double luminance(Rgb c);
bool   isRed(Rgb c);
bool   isYellow(Rgb c);
// The ink of a pixel already reduced to the four colours (C# TagBitmap.FromRgba)
Ink    inkOfRgb(Rgb c);

struct QuantizeOptions {
    bool   red = true;          // false on tags without red
    bool   dither = false;      // Floyd-Steinberg on the luminance; red and yellow never take error
    double threshold = 128.0;
    bool   invert = false;      // swap white and black after the reduction (red and yellow stay)
    bool   yellow = false;      // true on tags with yellow
};

// BwrQuantizer in the C# core
Bitmap quantize(const RgbaImage& src, const QuantizeOptions& options = QuantizeOptions());
// The same quantizer on double channels (r, g, b per pixel, row by row): what
// the image element uses after brightness, contrast and resampling (§6.6)
Bitmap quantizeChannels(int width, int height, const std::vector<double>& rgb,
                        const QuantizeOptions& options = QuantizeOptions());

RgbaImage toRgba(const Bitmap& b);

// docs/design.md §5 "Pictures": a picture kept in a design is at most this
// many pixels a side (C# PictureFile.MaxSide)
constexpr int kPictureMaxSide = 1024;
// The pixels of a picture as a design keeps it (C# PictureFile.ToDesignPng
// before the PNG encoding): opaque (each channel laid over white with the
// alpha), scaled down by the §6.6 area average when a side is over
// kPictureMaxSide, rounded half up to bytes. imageio.h's toDesignPng() adds
// the PNG encoding.
RgbaImage toDesignPicture(const RgbaImage& src);

// Quarter turns counter-clockwise (Pillow's rotate(deg, expand=True), as the
// hass-ble-esl profiles use), mirrors and shifts. Each returns a new image.
// degrees must be a multiple of 90; anything else returns an empty image.
Bitmap rotateCcw(const Bitmap& src, int degrees);
Bitmap mirrorHorizontal(const Bitmap& src);
Bitmap mirrorVertical(const Bitmap& src);
Bitmap shift(const Bitmap& src, int dx, int dy, Ink fill = Ink::White);

RgbaImage rotateCcw(const RgbaImage& src, int degrees);
RgbaImage mirrorHorizontal(const RgbaImage& src);
RgbaImage mirrorVertical(const RgbaImage& src);

// Copies src into a new width x height bitmap at (0, 0), the rest filled:
// pads a drawing of the visible rows to the full panel height
Bitmap padTo(const Bitmap& src, int width, int height, Ink fill = Ink::White);

}  // namespace eptag
