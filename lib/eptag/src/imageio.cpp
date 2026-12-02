// Files and image codecs: the only source that includes stb_image and
// stb_image_write (lib/eptag/third_party/stb, public domain / MIT). Build with
// EPTAG_NO_STB to leave them out (then images are not decoded and previews
// are PPM only).

#include "eptag/imageio.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <utility>

#ifndef EPTAG_NO_STB
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#if __GNUC__ >= 7
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#pragma GCC diagnostic ignored "-Wtype-limits"
#pragma GCC diagnostic ignored "-Wshadow"
#endif
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO          // files are read here, so paths behave the same on every system
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_ONLY_BMP
#define STBI_ONLY_GIF
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "../third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "../third_party/stb/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
#endif

namespace eptag {

bool imageIoAvailable(){
#ifdef EPTAG_NO_STB
    return false;
#else
    return true;
#endif
}

bool readFile(const std::string& path, std::vector<uint8_t>& out){
    out.clear();
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.insert(out.end(), buf, buf + n);
    const bool ok = !ferror(f);
    fclose(f);
    return ok;
}

bool writeFile(const std::string& path, const std::vector<uint8_t>& data){
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    if (fclose(f) != 0) ok = false;
    return ok;
}

bool decodeImage(const std::vector<uint8_t>& file, RgbaImage& out){
#ifdef EPTAG_NO_STB
    (void)file;
    (void)out;
    return false;
#else
    if (file.empty() || file.size() > 0x7FFFFFFF) return false;
    int w = 0, h = 0, n = 0;
    // GIF: the first frame. No gamma or colour-profile handling, as the C#
    // decoder: the file's 8-bit values are used as they are.
    stbi_uc* px = stbi_load_from_memory(file.data(), static_cast<int>(file.size()), &w, &h, &n, 4);
    if (!px) return false;
    out = RgbaImage(w, h);
    memcpy(out.data().data(), px, static_cast<size_t>(w) * h * 4);
    stbi_image_free(px);
    return true;
#endif
}

#ifndef EPTAG_NO_STB
namespace {
void appendBytes(void* ctx, void* data, int size){
    std::vector<uint8_t>* v = static_cast<std::vector<uint8_t>*>(ctx);
    const uint8_t* p = static_cast<const uint8_t*>(data);
    v->insert(v->end(), p, p + size);
}
}  // namespace
#endif

bool encodePng(const RgbaImage& img, std::vector<uint8_t>& out){
    out.clear();
#ifdef EPTAG_NO_STB
    (void)img;
    return false;
#else
    if (img.empty()) return false;
    if (!stbi_write_png_to_func(appendBytes, &out, img.width(), img.height(), 4, img.data().data(), img.width() * 4)){
        out.clear();
        return false;
    }
    return true;
#endif
}

bool writePng(const std::string& path, const RgbaImage& img){
    std::vector<uint8_t> png;
    return encodePng(img, png) && writeFile(path, png);
}

bool isPng(const std::vector<uint8_t>& file){
    static const uint8_t kSignature[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    return file.size() >= 8 && memcmp(file.data(), kSignature, 8) == 0;
}

bool isDesignReadyPicture(const std::vector<uint8_t>& file, const RgbaImage& decoded){
    return isPng(file) && decoded.width() <= kPictureMaxSide && decoded.height() <= kPictureMaxSide;
}

std::vector<uint8_t> toDesignPng(const RgbaImage& img){
    std::vector<uint8_t> png;
    encodePng(toDesignPicture(img), png);
    return png;
}

bool pictureForDesign(const std::vector<uint8_t>& file, std::vector<uint8_t>& out, RgbaImage* decoded, std::string* err){
    out.clear();
    RgbaImage img;
    if (!decodeImage(file, img)){
        if (err) *err = imageIoAvailable() ? "not a picture this library decodes (PNG, JPEG, BMP, GIF)"
                                           : "this build has no picture decoder (EPTAG_NO_STB)";
        return false;
    }
    if (isDesignReadyPicture(file, img)) out = file;
    else out = toDesignPng(img);
    if (decoded) *decoded = std::move(img);
    if (out.empty()){
        if (err) *err = "could not encode the picture as PNG";
        return false;
    }
    return true;
}

bool writePng(const std::string& path, const Bitmap& b){
    return writePng(path, toRgba(b));
}

bool writePpm(const std::string& path, const Bitmap& b){
    char header[64];
    const int n = snprintf(header, sizeof(header), "P6\n%d %d\n255\n", b.width(), b.height());
    std::vector<uint8_t> data(header, header + n);
    data.reserve(data.size() + static_cast<size_t>(b.width()) * b.height() * 3);
    for (int y = 0; y < b.height(); y++){
        for (int x = 0; x < b.width(); x++){
            const Rgb c = rgbOf(b.get(x, y));
            data.push_back(c.r);
            data.push_back(c.g);
            data.push_back(c.b);
        }
    }
    return writeFile(path, data);
}

bool readPpm(const std::string& path, RgbaImage& out){
    std::vector<uint8_t> d;
    if (!readFile(path, d)) return false;
    size_t i = 0;
    // The header: magic, width, height, maxval, with comments and white space
    auto token = [&](std::string& t) -> bool {
        t.clear();
        for (;;){
            while (i < d.size() && (d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n')) i++;
            if (i < d.size() && d[i] == '#'){
                while (i < d.size() && d[i] != '\n') i++;
                continue;
            }
            break;
        }
        while (i < d.size() && !(d[i] == ' ' || d[i] == '\t' || d[i] == '\r' || d[i] == '\n')) t += static_cast<char>(d[i++]);
        return !t.empty();
    };
    std::string magic, ws, hs, ms;
    if (!token(magic) || magic != "P6" || !token(ws) || !token(hs) || !token(ms)) return false;
    const int w = atoi(ws.c_str()), h = atoi(hs.c_str()), maxval = atoi(ms.c_str());
    if (w <= 0 || h <= 0 || maxval != 255) return false;
    i++;   // the single white space after maxval
    if (d.size() < i + static_cast<size_t>(w) * h * 3) return false;
    out = RgbaImage(w, h);
    for (int p = 0; p < w * h; p++){
        uint8_t* o = &out.data()[static_cast<size_t>(p) * 4];
        o[0] = d[i + 3 * p];
        o[1] = d[i + 3 * p + 1];
        o[2] = d[i + 3 * p + 2];
        o[3] = 255;
    }
    return true;
}

}  // namespace eptag
