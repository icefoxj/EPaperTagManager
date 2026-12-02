#include "eptag/font.h"

#include <string.h>

namespace eptag {

// ---------------------------------------------------------------- faces

const char* fontFaceName(FontFace f){
    switch (f){
        case FontFace::Tech: return "tech";
        case FontFace::Mech: return "mech";
        default: return "sans";
    }
}

bool parseFontFace(const std::string& s, FontFace& out){
    if (s == "sans") out = FontFace::Sans;
    else if (s == "tech") out = FontFace::Tech;
    else if (s == "mech") out = FontFace::Mech;
    else return false;
    return true;
}

// ---------------------------------------------------------------- TrueType

namespace {

inline uint32_t u16(const uint8_t* p){ return static_cast<uint32_t>(p[0]) << 8 | p[1]; }
inline int i16(const uint8_t* p){ return static_cast<int16_t>(static_cast<uint16_t>(p[0] << 8 | p[1])); }
inline uint32_t u32(const uint8_t* p){
    return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 | p[3];
}
inline double f2dot14(const uint8_t* p){ return i16(p) / 16384.0; }

void fail(std::string* err, const char* m){
    if (err) *err = m;
}

}  // namespace

bool TrueTypeFont::load(const uint8_t* d, size_t n, std::string* err){
    data_ = nullptr;
    if (!d || n < 12){
        fail(err, "not a TrueType font (too short)");
        return false;
    }
    const uint32_t tables = u16(d + 4);
    if (12 + 16 * static_cast<size_t>(tables) > n){
        fail(err, "not a TrueType font (truncated table directory)");
        return false;
    }
    uint32_t head = 0, maxp = 0, hhea = 0, cmap = 0;
    loca_ = glyf_ = hmtx_ = cmap4_ = cmap12_ = 0;
    for (uint32_t i = 0; i < tables; i++){
        const uint8_t* rec = d + 12 + 16 * i;
        const uint32_t off = u32(rec + 8), len = u32(rec + 12);
        if (off > n || len > n - off){
            fail(err, "a table of the font lies outside the file");
            return false;
        }
        if (!memcmp(rec, "head", 4)) head = off;
        else if (!memcmp(rec, "maxp", 4)) maxp = off;
        else if (!memcmp(rec, "hhea", 4)) hhea = off;
        else if (!memcmp(rec, "hmtx", 4)) hmtx_ = off;
        else if (!memcmp(rec, "loca", 4)) loca_ = off;
        else if (!memcmp(rec, "glyf", 4)) glyf_ = off;
        else if (!memcmp(rec, "cmap", 4)) cmap = off;
    }
    if (!head || !maxp || !hhea || !hmtx_ || !loca_ || !glyf_ || !cmap){
        fail(err, "the font lacks one of head, maxp, hhea, hmtx, loca, glyf, cmap (only glyf outlines are read)");
        return false;
    }
    upem_ = static_cast<int>(u16(d + head + 18));
    locaFormat_ = i16(d + head + 50);
    numGlyphs_ = static_cast<int>(u16(d + maxp + 4));
    numHMetrics_ = static_cast<int>(u16(d + hhea + 34));
    if (upem_ <= 0 || numHMetrics_ <= 0){
        fail(err, "the font's head or hhea makes no sense");
        return false;
    }

    // The Unicode subtable: 3/10, else 3/1, else 0/any (the C# reader's order)
    const uint32_t count = u16(d + cmap + 2);
    int bestRank = 1000;
    uint32_t best = 0;
    for (uint32_t i = 0; i < count; i++){
        const uint8_t* rec = d + cmap + 4 + 8 * i;
        const uint32_t platform = u16(rec), encoding = u16(rec + 2);
        int rank = 1000;
        if (platform == 3 && encoding == 10) rank = 0;
        else if (platform == 3 && encoding == 1) rank = 1;
        else if (platform == 0) rank = 2;
        if (rank < bestRank){
            bestRank = rank;
            best = cmap + u32(rec + 4);
        }
    }
    if (!best || best + 16 > n){
        fail(err, "the font has no Unicode cmap");
        return false;
    }
    const uint32_t format = u16(d + best);
    if (format == 4) cmap4_ = best;
    else if (format == 12) cmap12_ = best;
    else {
        fail(err, "the font's cmap is neither format 4 nor 12");
        return false;
    }
    data_ = d;
    size_ = n;
    return true;
}

int TrueTypeFont::glyphIndex(uint32_t cp) const {
    if (!data_) return 0;
    if (cmap4_){
        if (cp >= 0xFFFF) return 0;
        const uint8_t* t = data_ + cmap4_;
        const uint32_t segCount = u16(t + 6) / 2;
        const uint8_t* ends = t + 14;
        const uint8_t* starts = ends + 2 * segCount + 2;
        const uint8_t* deltas = starts + 2 * segCount;
        const uint8_t* ranges = deltas + 2 * segCount;
        for (uint32_t s = 0; s < segCount; s++){
            if (u16(ends + 2 * s) < cp) continue;
            const uint32_t start = u16(starts + 2 * s);
            if (start > cp) return 0;
            const int delta = i16(deltas + 2 * s);
            const uint32_t rangeOffset = u16(ranges + 2 * s);
            if (rangeOffset == 0) return static_cast<int>((cp + delta) & 0xFFFF);
            const uint8_t* addr = ranges + 2 * s + rangeOffset + 2 * (cp - start);
            if (addr + 2 > data_ + size_) return 0;
            const uint32_t g = u16(addr);
            return g ? static_cast<int>((g + delta) & 0xFFFF) : 0;
        }
        return 0;
    }
    const uint8_t* t = data_ + cmap12_;
    const uint32_t groups = u32(t + 12);
    for (uint32_t i = 0; i < groups; i++){
        const uint8_t* rec = t + 16 + 12 * i;
        if (rec + 12 > data_ + size_) break;
        const uint32_t first = u32(rec), last = u32(rec + 4);
        if (cp >= first && cp <= last) return static_cast<int>(u32(rec + 8) + (cp - first));
    }
    return 0;
}

int TrueTypeFont::advanceWidth(int glyph) const {
    if (!data_) return 0;
    int i = glyph < numHMetrics_ - 1 ? glyph : numHMetrics_ - 1;   // past the last metric: the last one
    if (i < 0) i = 0;
    return static_cast<int>(u16(data_ + hmtx_ + 4 * i));
}

uint32_t TrueTypeFont::glyphOffset(int glyph, uint32_t* length) const {
    uint32_t start, end;
    if (locaFormat_){
        start = u32(data_ + loca_ + 4 * glyph);
        end = u32(data_ + loca_ + 4 * glyph + 4);
    } else {
        start = u16(data_ + loca_ + 2 * glyph) * 2;
        end = u16(data_ + loca_ + 2 * glyph + 2) * 2;
    }
    *length = end > start ? end - start : 0;
    return glyf_ + start;
}

void TrueTypeFont::glyphContours(int glyph, std::vector<Contour>& out) const {
    out.clear();
    if (!data_) return;
    const double identity[6] = {1, 0, 0, 1, 0, 0};
    appendGlyph(glyph, identity, 0, out);
}

// m = {a, b, c, d, dx, dy}: x' = a * x + c * y + dx, y' = b * x + d * y + dy in
// font units, evaluated as the C# reader does (docs/design.md §6.10)
void TrueTypeFont::appendGlyph(int glyph, const double m[6], int depth, std::vector<Contour>& out) const {
    if (glyph < 0 || glyph >= numGlyphs_ || depth > 8) return;
    uint32_t length = 0;
    const uint32_t off = glyphOffset(glyph, &length);
    if (length == 0) return;   // an empty glyph (the space)
    if (off + length > size_ || length < 10) return;
    const uint8_t* p = data_ + off;
    const uint8_t* const end = p + length;
    const int contourCount = i16(p);
    p += 10;
    const double a = m[0], b = m[1], c = m[2], d = m[3], dx = m[4], dy = m[5];

    if (contourCount >= 0){
        if (p + 2 * contourCount + 2 > end) return;
        std::vector<int> ends(contourCount);
        for (int i = 0; i < contourCount; i++) ends[i] = static_cast<int>(u16(p + 2 * i));
        p += 2 * contourCount;
        const int pointCount = contourCount == 0 ? 0 : ends[contourCount - 1] + 1;
        p += 2 + u16(p);   // skip the instructions (no hinting)

        std::vector<uint8_t> flags(pointCount);
        for (int i = 0; i < pointCount;){
            if (p >= end) return;
            const uint8_t f = *p++;
            flags[i++] = f;
            if (f & 8){
                if (p >= end) return;
                int repeat = *p++;
                while (repeat-- > 0 && i < pointCount) flags[i++] = f;
            }
        }
        std::vector<int> xs(pointCount), ys(pointCount);
        int v = 0;
        for (int i = 0; i < pointCount; i++){
            const uint8_t f = flags[i];
            if (f & 2){
                if (p >= end) return;
                const int delta = *p++;
                v += (f & 16) ? delta : -delta;
            } else if (!(f & 16)){
                if (p + 2 > end) return;
                v += i16(p);
                p += 2;
            }
            xs[i] = v;
        }
        v = 0;
        for (int i = 0; i < pointCount; i++){
            const uint8_t f = flags[i];
            if (f & 4){
                if (p >= end) return;
                const int delta = *p++;
                v += (f & 32) ? delta : -delta;
            } else if (!(f & 32)){
                if (p + 2 > end) return;
                v += i16(p);
                p += 2;
            }
            ys[i] = v;
        }
        int first = 0;
        for (int k = 0; k < contourCount; k++){
            const int last = ends[k];
            if (last < first) continue;
            Contour ct;
            ct.pts.resize(last - first + 1);
            ct.onCurve.resize(last - first + 1);
            for (int i = first; i <= last; i++){
                const double x = xs[i], y = ys[i];
                ct.pts[i - first].x = a * x + c * y + dx;
                ct.pts[i - first].y = b * x + d * y + dy;
                ct.onCurve[i - first] = flags[i] & 1;
            }
            out.push_back(ct);
            first = last + 1;
        }
        return;
    }

    // Composite: each component's transform, then ours
    enum : uint32_t { ArgsAreWords = 0x0001, ArgsAreXy = 0x0002, HaveScale = 0x0008, More = 0x0020,
                      XyScale = 0x0040, TwoByTwo = 0x0080 };
    for (;;){
        if (p + 4 > end) return;
        const uint32_t flags = u16(p);
        const int component = static_cast<int>(u16(p + 2));
        p += 4;
        double arg1, arg2;
        if (flags & ArgsAreWords){
            if (p + 4 > end) return;
            arg1 = i16(p);
            arg2 = i16(p + 2);
            p += 4;
        } else {
            if (p + 2 > end) return;
            arg1 = static_cast<int8_t>(p[0]);
            arg2 = static_cast<int8_t>(p[1]);
            p += 2;
        }
        double ca = 1, cb = 0, cc = 0, cd = 1;
        if (flags & HaveScale){
            if (p + 2 > end) return;
            ca = cd = f2dot14(p);
            p += 2;
        } else if (flags & XyScale){
            if (p + 4 > end) return;
            ca = f2dot14(p);
            cd = f2dot14(p + 2);
            p += 4;
        } else if (flags & TwoByTwo){
            if (p + 8 > end) return;
            ca = f2dot14(p);
            cb = f2dot14(p + 2);
            cc = f2dot14(p + 4);
            cd = f2dot14(p + 6);
            p += 8;
        }
        // Point matching (args are point numbers) is not supported: the
        // component then sits at the origin, as in the C# reader
        const double ox = (flags & ArgsAreXy) ? arg1 : 0;
        const double oy = (flags & ArgsAreXy) ? arg2 : 0;
        const double n[6] = {a * ca + c * cb, b * ca + d * cb, a * cc + c * cd, b * cc + d * cd,
                             a * ox + c * oy + dx, b * ox + d * oy + dy};
        appendGlyph(component, n, depth + 1, out);
        if (!(flags & More)) break;
    }
}

// ---------------------------------------------------------------- embedded

namespace {
#include "fonts_data.inc"
}  // namespace

const TrueTypeFont* embeddedFont(FontFace face, bool bold){
    if (face == FontFace::Mech) return nullptr;
    // Loaded on first use; a function-local static is initialised once even
    // when two threads render at the same time (C++11), then only read
    struct Fonts {
        TrueTypeFont f[4];
        Fonts(){
            f[0].load(kSansMedium, kSansMediumSize);
            f[1].load(kSansBold, kSansBoldSize);
            f[2].load(kTechMedium, kTechMediumSize);
            f[3].load(kTechBold, kTechBoldSize);
        }
    };
    static const Fonts fonts;
    return &fonts.f[(face == FontFace::Tech ? 2 : 0) + (bold ? 1 : 0)];
}

// ---------------------------------------------------------------- mech

namespace {

// SP-01's table (SDRPlayer core/src/mechfont.cpp, itself from FilamentDryer
// cad/mech.py and LineStudio's MechFont.cs) as double literals, the same as
// the C# MechGlyphs table: {count, x0, y0, x1, y1, ...} per polyline, then 0;
// y up from the baseline, 6 units to the cap line.
const double G_space[] = {0};
const double G_dash[]  = {2, 0, 3, 3, 3, 0};
const double G_slash[] = {2, 0, 0, 3, 6, 0};
const double G_dot[]   = {2, 0, 0, 0, 0.6, 0};
const double G_colon[] = {2, 0, 0.6, 0, 1.4, 2, 0, 4.0, 0, 4.8, 0};
const double G_gt[]    = {3, 0, 6, 3, 3, 0, 0, 0};
const double G_lt[]    = {3, 3, 6, 0, 3, 3, 0, 0};
const double G_plus[]  = {2, 0, 3, 4, 3, 2, 2, 1, 2, 5, 0};
const double G_pct[]   = {2, 0.4, 0, 3.6, 6,
                         5, 0, 4.2, 1.6, 4.2, 1.6, 6, 0, 6, 0, 4.2,
                         5, 2.4, 0, 4, 0, 4, 1.8, 2.4, 1.8, 2.4, 0, 0};
const double G_deg[]   = {5, 0, 4.5, 1.5, 4.5, 1.5, 6, 0, 6, 0, 4.5, 0};
// New in SP-01, for RDS text and hints: , ! ' " ( ) = ? _ * [ ] & #
const double G_comma[] = {2, 1, 1.4, 0, 0, 0};
const double G_excl[]  = {2, 0, 6, 0, 2, 2, 0, 0, 0, 0.6, 0};
const double G_apos[]  = {2, 0, 6, 0, 4.5, 0};
const double G_quot[]  = {2, 0, 6, 0, 4.5, 2, 1.5, 6, 1.5, 4.5, 0};
const double G_lpar[]  = {4, 1.5, 6, 0, 4.5, 0, 1.5, 1.5, 0, 0};
const double G_rpar[]  = {4, 0, 6, 1.5, 4.5, 1.5, 1.5, 0, 0, 0};
const double G_eq[]    = {2, 0, 2, 3, 2, 2, 0, 4, 3, 4, 0};
const double G_quest[] = {6, 0, 5, 1, 6, 3, 6, 4, 5, 4, 3.5, 2, 2, 2, 2, 0, 2, 0.6, 0};
const double G_under[] = {2, 0, 0, 4, 0, 0};
const double G_star[]  = {2, 1, 1.5, 3, 4.5, 2, 3, 1.5, 1, 4.5, 2, 0, 3, 4, 3, 0};
const double G_lbrk[]  = {4, 1.5, 6, 0, 6, 0, 0, 1.5, 0, 0};
const double G_rbrk[]  = {4, 0, 6, 1.5, 6, 1.5, 0, 0, 0, 0};
const double G_amp[]   = {7, 4, 0, 1, 4, 1, 6, 2.5, 6, 2.5, 4.5, 0, 1.5, 1.5, 0,
                         3, 1.5, 0, 3, 0, 4, 1.5, 0};
const double G_hash[]  = {2, 1, 0, 1.6, 6, 2, 2.4, 0, 3, 6, 2, 0, 2, 4, 2, 2, 0, 4, 4, 4, 0};
const double G_0[] = {7, 1, 0, 4, 0, 4, 5, 3, 6, 0, 6, 0, 1, 1, 0, 0};
const double G_1[] = {3, 0, 4.5, 2, 6, 2, 0, 0};
const double G_2[] = {5, 0, 6, 3, 6, 4, 5, 4, 4, 0, 0, 2, 0, 0, 4, 0, 0};
const double G_3[] = {6, 0, 6, 3, 6, 4, 5, 4, 1, 3, 0, 0, 0, 2, 1.5, 3, 4, 3, 0};
const double G_4[] = {3, 3, 0, 3, 6, 0, 2, 2, 0, 2, 4, 2, 0};
const double G_5[] = {8, 4, 6, 0, 6, 0, 3, 3, 3, 4, 2, 4, 1, 3, 0, 0, 0, 0};
const double G_6[] = {6, 4, 6, 1, 6, 0, 5, 0, 0, 4, 0, 4, 3, 2, 4, 3, 0, 3, 0};
const double G_7[] = {4, 0, 6, 4, 6, 4, 5, 1.5, 0, 0};
const double G_8[] = {9, 1, 0, 3, 0, 4, 1, 4, 5, 3, 6, 1, 6, 0, 5, 0, 1, 1, 0, 2, 0, 3, 4, 3, 0};
const double G_9[] = {6, 0, 0, 3, 0, 4, 1, 4, 6, 0, 6, 0, 3, 2, 0, 3, 4, 3, 0};
const double G_A[] = {6, 0, 0, 0, 5, 1, 6, 3, 6, 4, 5, 4, 0, 2, 0, 2.5, 4, 2.5, 0};
const double G_B[] = {2, 0, 0, 0, 6,
                     6, 0, 6, 3, 6, 4, 5, 4, 4, 3, 3, 0, 3,
                     5, 3, 3, 4, 2, 4, 1, 3, 0, 0, 0, 0};
const double G_C[] = {6, 4, 6, 1, 6, 0, 5, 0, 1, 1, 0, 4, 0, 0};
const double G_D[] = {7, 0, 0, 3, 0, 4, 1, 4, 5, 3, 6, 0, 6, 0, 0, 0};
const double G_E[] = {4, 4, 6, 0, 6, 0, 0, 4, 0, 2, 0, 3, 3, 3, 0};
const double G_F[] = {3, 4, 6, 0, 6, 0, 0, 2, 0, 3, 3, 3, 0};
const double G_G[] = {9, 4, 5, 3, 6, 1, 6, 0, 5, 0, 1, 1, 0, 4, 0, 4, 3, 2, 3, 0};
const double G_H[] = {2, 0, 0, 0, 6, 2, 4, 0, 4, 6, 2, 0, 3, 4, 3, 0};
const double G_I[] = {2, 0, 0, 0, 6, 0};
const double G_J[] = {5, 4, 6, 4, 1, 3, 0, 1, 0, 0, 1, 0};
const double G_K[] = {2, 0, 0, 0, 6, 3, 4, 6, 1, 3, 4, 0, 2, 0, 3, 1, 3, 0};
const double G_L[] = {3, 0, 6, 0, 0, 4, 0, 0};
const double G_M[] = {5, 0, 0, 0, 6, 2, 3.5, 4, 6, 4, 0, 0};
const double G_N[] = {4, 0, 0, 0, 6, 4, 0, 4, 6, 0};
const double G_O[] = {9, 1, 0, 3, 0, 4, 1, 4, 5, 3, 6, 1, 6, 0, 5, 0, 1, 1, 0, 0};
const double G_P[] = {2, 0, 0, 0, 6, 6, 0, 6, 3, 6, 4, 5, 4, 4, 3, 3, 0, 3, 0};
const double G_Q[] = {9, 1, 0, 3, 0, 4, 1, 4, 5, 3, 6, 1, 6, 0, 5, 0, 1, 1, 0, 2, 2.5, 1.5, 4, 0, 0};
const double G_R[] = {2, 0, 0, 0, 6,
                     6, 0, 6, 3, 6, 4, 5, 4, 4, 3, 3, 0, 3,
                     3, 3, 3, 4, 2, 4, 0, 0};
const double G_S[] = {10, 4, 6, 1, 6, 0, 5, 0, 4, 1, 3, 3, 3, 4, 2, 4, 1, 3, 0, 0, 0, 0};
const double G_T[] = {2, 0, 6, 4, 6, 2, 2, 6, 2, 0, 0};
const double G_U[] = {6, 0, 6, 0, 1, 1, 0, 3, 0, 4, 1, 4, 6, 0};
const double G_V[] = {5, 0, 6, 0, 2, 2, 0, 4, 2, 4, 6, 0};
const double G_W[] = {5, 0, 6, 0, 0, 2, 2, 4, 0, 4, 6, 0};
const double G_X[] = {2, 0, 0, 4, 6, 2, 0, 6, 4, 0, 0};
const double G_Y[] = {3, 0, 6, 2, 3, 4, 6, 2, 2, 3, 2, 0, 0};
const double G_Z[] = {4, 0, 6, 4, 6, 0, 0, 4, 0, 0};

const MechGlyph kGlyphs[] = {
    {' ', 3, G_space}, {'-', 3, G_dash}, {'/', 3, G_slash}, {'.', 0, G_dot},
    {':', 0, G_colon}, {'>', 3, G_gt},   {'<', 3, G_lt},    {'+', 4, G_plus},
    {'%', 4, G_pct},   {0xB0, 1.5, G_deg},
    {',', 1, G_comma}, {'!', 0, G_excl},  {'\'', 0, G_apos}, {'"', 1.5, G_quot},
    {'(', 1.5, G_lpar}, {')', 1.5, G_rpar}, {'=', 3, G_eq}, {'?', 4, G_quest},
    {'_', 4, G_under}, {'*', 4, G_star},  {'[', 1.5, G_lbrk}, {']', 1.5, G_rbrk},
    {'&', 4, G_amp},   {'#', 4, G_hash},
    {'0', 4, G_0}, {'1', 2, G_1}, {'2', 4, G_2}, {'3', 4, G_3}, {'4', 4, G_4},
    {'5', 4, G_5}, {'6', 4, G_6}, {'7', 4, G_7}, {'8', 4, G_8}, {'9', 4, G_9},
    {'A', 4, G_A}, {'B', 4, G_B}, {'C', 4, G_C}, {'D', 4, G_D}, {'E', 4, G_E},
    {'F', 4, G_F}, {'G', 4, G_G}, {'H', 4, G_H}, {'I', 0, G_I}, {'J', 4, G_J},
    {'K', 4, G_K}, {'L', 4, G_L}, {'M', 4, G_M}, {'N', 4, G_N}, {'O', 4, G_O},
    {'P', 4, G_P}, {'Q', 4, G_Q}, {'R', 4, G_R}, {'S', 4, G_S}, {'T', 4, G_T},
    {'U', 4, G_U}, {'V', 4, G_V}, {'W', 4, G_W}, {'X', 4, G_X}, {'Y', 4, G_Y},
    {'Z', 4, G_Z},
};

}  // namespace

const MechGlyph& mechGlyph(uint32_t cp){
    if (cp >= 'a' && cp <= 'z') cp -= 32;   // plain ASCII: no accent folding
    for (const MechGlyph& g : kGlyphs){
        if (g.ch == cp) return g;
    }
    return kGlyphs[0];   // the space
}

bool mechHasGlyph(uint32_t cp){
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    for (const MechGlyph& g : kGlyphs){
        if (g.ch == cp) return true;
    }
    return false;
}

}  // namespace eptag
