#include "eptag/image.h"

#include <math.h>
#include <string.h>

#include <algorithm>

#include "area_average.h"

namespace eptag {

Rgb rgbOf(Ink ink){
    switch (ink){
        case Ink::Black: return kBlackRgb;
        case Ink::Red: return kRedRgb;
        case Ink::Yellow: return kYellowRgb;
        default: return kWhiteRgb;
    }
}

Ink fitInk(Ink ink, bool red, bool yellow){
    if (ink == Ink::Red && !red) return yellow ? Ink::Yellow : Ink::Black;
    if (ink == Ink::Yellow && !yellow) return red ? Ink::Red : Ink::Black;
    return ink;
}

Bitmap forColors(const Bitmap& b, bool red, bool yellow){
    Bitmap out = b;
    if (red && yellow) return out;
    for (uint8_t& v : out.data()) v = static_cast<uint8_t>(fitInk(static_cast<Ink>(v), red, yellow));
    return out;
}

// ---------------------------------------------------------------- Bitmap

Bitmap::Bitmap(int width, int height, Ink fill){
    if (width <= 0 || height <= 0) return;
    w_ = width;
    h_ = height;
    px_.assign(static_cast<size_t>(width) * height, static_cast<uint8_t>(fill));
}

Ink Bitmap::get(int x, int y) const {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return Ink::White;
    return static_cast<Ink>(px_[static_cast<size_t>(y) * w_ + x]);
}

void Bitmap::set(int x, int y, Ink ink){
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    px_[static_cast<size_t>(y) * w_ + x] = static_cast<uint8_t>(ink);
}

void Bitmap::fill(Ink ink){
    for (uint8_t& p : px_) p = static_cast<uint8_t>(ink);
}

int Bitmap::count(Ink ink) const {
    int n = 0;
    for (uint8_t p : px_) n += p == static_cast<uint8_t>(ink);
    return n;
}

// ---------------------------------------------------------------- RgbaImage

RgbaImage::RgbaImage(int width, int height){
    if (width <= 0 || height <= 0) return;
    w_ = width;
    h_ = height;
    px_.assign(static_cast<size_t>(width) * height * 4, 0);
}

RgbaImage RgbaImage::filled(int width, int height, Rgb c){
    RgbaImage img(width, height);
    for (int y = 0; y < img.h_; y++){
        for (int x = 0; x < img.w_; x++) img.set(x, y, c);
    }
    return img;
}

Rgb RgbaImage::get(int x, int y) const {
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return kWhiteRgb;
    const size_t i = (static_cast<size_t>(y) * w_ + x) * 4;
    Rgb c;
    c.r = px_[i];
    c.g = px_[i + 1];
    c.b = px_[i + 2];
    return c;
}

void RgbaImage::set(int x, int y, Rgb c){
    if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
    const size_t i = (static_cast<size_t>(y) * w_ + x) * 4;
    px_[i] = c.r;
    px_[i + 1] = c.g;
    px_[i + 2] = c.b;
    px_[i + 3] = 255;
}

// ---------------------------------------------------------------- reduction

double luminance(Rgb c){
    return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
}

bool isRed(Rgb c){
    return c.r > 170 && c.g < 170;
}

bool isYellow(Rgb c){
    return c.r > 170 && c.g > 170 && c.b < 128;
}

Ink inkOfRgb(Rgb c){
    return isRed(c) ? Ink::Red : isYellow(c) ? Ink::Yellow : luminance(c) > 128 ? Ink::White : Ink::Black;
}

namespace {
// accent: 0 for a pixel decided by its luminance, else the ink it takes
void spread(std::vector<double>& gray, const std::vector<uint8_t>& accent, int w, int h, int x, int y, double amount){
    if (x < 0 || x >= w || y >= h) return;
    const size_t i = static_cast<size_t>(y) * w + x;
    if (!accent[i]) gray[i] += amount;
}
}  // namespace

// The red and yellow decisions are thresholds with no error diffusion, so grey
// areas do not fill with coloured dots (gicisky-tag's "combined" mode has the
// same idea)
Bitmap quantizeChannels(int w, int h, const std::vector<double>& rgb, const QuantizeOptions& o){
    Bitmap out(w, h);
    if (w <= 0 || h <= 0 || rgb.size() < static_cast<size_t>(w) * h * 3) return out;
    std::vector<double> gray(static_cast<size_t>(w) * h);
    std::vector<uint8_t> accent(static_cast<size_t>(w) * h);
    for (size_t i = 0; i < gray.size(); i++){
        const double r = rgb[3 * i], g = rgb[3 * i + 1], b = rgb[3 * i + 2];
        gray[i] = 0.2126 * r + 0.7152 * g + 0.0722 * b;
        accent[i] = static_cast<uint8_t>(o.red && r > 170 && g < 170 ? Ink::Red
                                         : o.yellow && r > 170 && g > 170 && b < 128 ? Ink::Yellow
                                         : Ink::White);
    }
    for (int y = 0; y < h; y++){
        for (int x = 0; x < w; x++){
            const size_t i = static_cast<size_t>(y) * w + x;
            if (accent[i]){
                out.set(x, y, static_cast<Ink>(accent[i]));
                continue;
            }
            const bool white = gray[i] > o.threshold;
            out.set(x, y, (white != o.invert) ? Ink::White : Ink::Black);
            if (!o.dither) continue;
            const double error = gray[i] - (white ? 255.0 : 0.0);
            spread(gray, accent, w, h, x + 1, y, error * 7 / 16);
            spread(gray, accent, w, h, x - 1, y + 1, error * 3 / 16);
            spread(gray, accent, w, h, x, y + 1, error * 5 / 16);
            spread(gray, accent, w, h, x + 1, y + 1, error * 1 / 16);
        }
    }
    return out;
}

Bitmap quantize(const RgbaImage& src, const QuantizeOptions& o){
    const int w = src.width(), h = src.height();
    std::vector<double> rgb(static_cast<size_t>(w) * h * 3);
    for (int y = 0; y < h; y++){
        for (int x = 0; x < w; x++){
            const Rgb c = src.get(x, y);
            const size_t i = (static_cast<size_t>(y) * w + x) * 3;
            rgb[i] = c.r;
            rgb[i + 1] = c.g;
            rgb[i + 2] = c.b;
        }
    }
    return quantizeChannels(w, h, rgb, o);
}

RgbaImage toRgba(const Bitmap& b){
    RgbaImage img(b.width(), b.height());
    for (int y = 0; y < b.height(); y++){
        for (int x = 0; x < b.width(); x++) img.set(x, y, rgbOf(b.get(x, y)));
    }
    return img;
}

// ---------------------------------------------------------------- pictures in designs

RgbaImage toDesignPicture(const RgbaImage& src){
    const int w = src.width(), h = src.height();
    if (w <= 0 || h <= 0) return RgbaImage();
    // C# PictureFile.ToDesignPng: scale = min(1, 1024 / max side), sizes rounded half up
    const double scale = std::min(1.0, kPictureMaxSide / static_cast<double>(std::max(w, h)));
    const int dw = std::max(1, static_cast<int>(floor(w * scale + 0.5)));
    const int dh = std::max(1, static_cast<int>(floor(h * scale + 0.5)));

    // Each channel over white, computed where it is used (as the image
    // element does): a photo's worth of doubles would not fit a small device
    const uint8_t* px = src.data().data();
    auto overWhite = [&](int sx, int sy, int c) -> double {
        const uint8_t* p = px + (static_cast<size_t>(sy) * w + sx) * 4;
        const int a = p[3];
        return (p[c] * a + 255 * (255 - a)) / 255.0;
    };
    auto toByte = [](double v) -> uint8_t {
        const int i = static_cast<int>(floor(v + 0.5));
        return static_cast<uint8_t>(i < 0 ? 0 : i > 255 ? 255 : i);
    };

    RgbaImage out(dw, dh);
    uint8_t* o = out.data().data();
    if (dw == w && dh == h){
        for (int y = 0; y < h; y++){
            for (int x = 0; x < w; x++){
                uint8_t* q = o + (static_cast<size_t>(y) * w + x) * 4;
                for (int c = 0; c < 3; c++) q[c] = toByte(overWhite(x, y, c));
                q[3] = 255;
            }
        }
        return out;
    }
    // Row by row (the same sums as the whole resample: a row's footprints
    // depend only on its index), so one row of doubles is held at a time
    std::vector<double> row(static_cast<size_t>(dw) * 3);
    for (int j = 0; j < dh; j++){
        detail::areaAverageRow3(w, h, dw, dh, j, overWhite, row.data());
        for (int i = 0; i < dw; i++){
            uint8_t* q = o + (static_cast<size_t>(j) * dw + i) * 4;
            for (int c = 0; c < 3; c++) q[c] = toByte(row[static_cast<size_t>(i) * 3 + c]);
            q[3] = 255;
        }
    }
    return out;
}

// ---------------------------------------------------------------- transforms

namespace {

int normalize(int degrees){
    return ((degrees % 360) + 360) % 360;
}

// The same remapping for both image types: each source pixel (x, y) goes to
// the destination the function gives
template <typename Img, typename Fn>
Img remap(const Img& src, Img dst, int bytes, Fn destOf){
    const int sw = src.width(), dw = dst.width();
    for (int y = 0; y < src.height(); y++){
        for (int x = 0; x < sw; x++){
            int dx = 0, dy = 0;
            destOf(x, y, dx, dy);
            memcpy(&dst.data()[(static_cast<size_t>(dy) * dw + dx) * bytes],
                   &src.data()[(static_cast<size_t>(y) * sw + x) * bytes], bytes);
        }
    }
    return dst;
}

template <typename Img>
Img rotateAny(const Img& src, int degrees, int bytes){
    const int w = src.width(), h = src.height();
    switch (normalize(degrees)){
        case 0: return src;
        // the top-right corner becomes the top-left
        case 90: return remap(src, Img(h, w), bytes, [w](int x, int y, int& dx, int& dy){ dx = y; dy = w - 1 - x; });
        case 180: return remap(src, Img(w, h), bytes, [w, h](int x, int y, int& dx, int& dy){ dx = w - 1 - x; dy = h - 1 - y; });
        // 270 counter-clockwise = 90 clockwise
        case 270: return remap(src, Img(h, w), bytes, [h](int x, int y, int& dx, int& dy){ dx = h - 1 - y; dy = x; });
        default: return Img();
    }
}

template <typename Img>
Img mirrorH(const Img& src, int bytes){
    const int w = src.width();
    return remap(src, Img(src.width(), src.height()), bytes, [w](int x, int y, int& dx, int& dy){ dx = w - 1 - x; dy = y; });
}

template <typename Img>
Img mirrorV(const Img& src, int bytes){
    const int h = src.height();
    return remap(src, Img(src.width(), src.height()), bytes, [h](int x, int y, int& dx, int& dy){ dx = x; dy = h - 1 - y; });
}

}  // namespace

Bitmap rotateCcw(const Bitmap& src, int degrees){ return rotateAny(src, degrees, 1); }
Bitmap mirrorHorizontal(const Bitmap& src){ return mirrorH(src, 1); }
Bitmap mirrorVertical(const Bitmap& src){ return mirrorV(src, 1); }
RgbaImage rotateCcw(const RgbaImage& src, int degrees){ return rotateAny(src, degrees, 4); }
RgbaImage mirrorHorizontal(const RgbaImage& src){ return mirrorH(src, 4); }
RgbaImage mirrorVertical(const RgbaImage& src){ return mirrorV(src, 4); }

Bitmap shift(const Bitmap& src, int dx, int dy, Ink fill){
    Bitmap out(src.width(), src.height(), fill);
    for (int y = 0; y < src.height(); y++){
        const int ty = y + dy;
        if (ty < 0 || ty >= src.height()) continue;
        for (int x = 0; x < src.width(); x++){
            const int tx = x + dx;
            if (tx >= 0 && tx < src.width()) out.set(tx, ty, src.get(x, y));
        }
    }
    return out;
}

Bitmap padTo(const Bitmap& src, int width, int height, Ink fill){
    Bitmap out(width, height, fill);
    for (int y = 0; y < src.height() && y < height; y++){
        for (int x = 0; x < src.width() && x < width; x++) out.set(x, y, src.get(x, y));
    }
    return out;
}

}  // namespace eptag
