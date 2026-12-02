#pragma once

// The area-average resampler of docs/design.md §6.6 step 4 (arithmetic in
// §6.10), shared by the image element (render.cpp) and toDesignPicture
// (image.cpp), so a picture is scaled the same way wherever it is scaled.
// Internal to the library: not a public header.
//
// Destination pixel (i, j) covers the source rectangle
// [i*iw/dw, (i+1)*iw/dw) x [j*ih/dh, (j+1)*ih/dh); each source pixel adds its
// overlap area (x overlap * y overlap) times its value, source rows outer and
// columns inner, and the sum is divided by the footprint's area. The C#
// reference is ImageRenderer.Resample.

#include <math.h>
#include <stddef.h>

#include <algorithm>

namespace eptag {
namespace detail {

// One destination row j. value(sx, sy, c): channel c (0, 1, 2) of source
// pixel (sx, sy) as a double. out: dw * 3 doubles, three channels per pixel.
template <typename Value>
void areaAverageRow3(int iw, int ih, int dw, int dh, int j, const Value& value, double* out){
    const double sy0 = static_cast<double>(static_cast<long long>(j) * ih) / dh;
    const double sy1 = static_cast<double>(static_cast<long long>(j + 1) * ih) / dh;
    const int ya = static_cast<int>(floor(sy0)), yb = std::min(static_cast<int>(ceil(sy1)), ih);
    for (int i = 0; i < dw; i++){
        const double sx0 = static_cast<double>(static_cast<long long>(i) * iw) / dw;
        const double sx1 = static_cast<double>(static_cast<long long>(i + 1) * iw) / dw;
        const int xa = static_cast<int>(floor(sx0)), xb = std::min(static_cast<int>(ceil(sx1)), iw);
        double r = 0, g = 0, b = 0;
        for (int sy = ya; sy < yb; sy++){
            const double oy2 = std::min(sy1, sy + 1.0) - std::max(sy0, static_cast<double>(sy));
            for (int sx = xa; sx < xb; sx++){
                const double ox2 = std::min(sx1, sx + 1.0) - std::max(sx0, static_cast<double>(sx));
                r += ox2 * oy2 * value(sx, sy, 0);
                g += ox2 * oy2 * value(sx, sy, 1);
                b += ox2 * oy2 * value(sx, sy, 2);
            }
        }
        const double area = (sx1 - sx0) * (sy1 - sy0);
        double* o = out + static_cast<size_t>(i) * 3;
        o[0] = r / area;
        o[1] = g / area;
        o[2] = b / area;
    }
}

// The whole picture: out gets dw * dh * 3 doubles, row by row
template <typename Value>
void areaAverage3(int iw, int ih, int dw, int dh, const Value& value, double* out){
    for (int j = 0; j < dh; j++) areaAverageRow3(iw, ih, dw, dh, j, value, out + static_cast<size_t>(j) * dw * 3);
}

}  // namespace detail
}  // namespace eptag
