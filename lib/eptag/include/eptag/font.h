#pragma once

// The text faces of the design format (docs/design.md §6.5): two embedded
// TrueType fonts read by our own small parser (so C# and C++ draw the same
// outlines), and the house mech stroke font.

#include <stdint.h>

#include <string>
#include <vector>

namespace eptag {

enum class FontFace : uint8_t { Sans, Tech, Mech };

const char* fontFaceName(FontFace f);              // "sans", "tech", "mech"
bool        parseFontFace(const std::string& s, FontFace& out);

struct PointD {
    double x;
    double y;
};

// A glyf-outline TrueType font. Only what drawing text needs: cmap (format 4
// and 12), head, hhea, hmtx, loca, glyf (simple and composite glyphs).
class TrueTypeFont {
public:
    // The data must outlive the font (the embedded arrays do)
    bool load(const uint8_t* data, size_t size, std::string* err = nullptr);
    bool loaded() const { return data_ != nullptr; }

    int unitsPerEm() const { return upem_; }
    int glyphCount() const { return numGlyphs_; }
    int glyphIndex(uint32_t codePoint) const;   // 0 when the font has none
    int advanceWidth(int glyph) const;          // font units

    // One contour as TrueType points, composite transforms applied, in font
    // units (y up): on-curve flags kept, implied points not yet inserted
    struct Contour {
        std::vector<PointD> pts;
        std::vector<uint8_t> onCurve;
    };
    void glyphContours(int glyph, std::vector<Contour>& out) const;

private:
    void appendGlyph(int glyph, const double m[6], int depth, std::vector<Contour>& out) const;
    uint32_t glyphOffset(int glyph, uint32_t* length) const;

    const uint8_t* data_ = nullptr;
    size_t         size_ = 0;
    int            upem_ = 1000;
    int            numGlyphs_ = 0;
    int            numHMetrics_ = 0;
    int            locaFormat_ = 0;
    uint32_t       loca_ = 0, glyf_ = 0, hmtx_ = 0, cmap4_ = 0, cmap12_ = 0;
};

// The embedded Barlow Semi Condensed (Sans) and Chakra Petch (Tech), Medium
// or Bold. Null for Mech.
const TrueTypeFont* embeddedFont(FontFace face, bool bold);

// The mech stroke font (SP-01's table, SDRPlayer core/src/mechfont.cpp): each
// glyph is polylines on a grid 6 units tall. Doubles, written as the same
// literals as the C# table, so both languages start from identical values.
struct MechGlyph {
    uint32_t      ch;
    double        cols;
    const double* lines;   // {count, x0, y0, x1, y1, ...} ... 0; y up from the baseline
};
// a-z map to A-Z (plain ASCII, no accent folding); a code point with no
// glyph draws as the space
const MechGlyph& mechGlyph(uint32_t codePoint);
bool             mechHasGlyph(uint32_t codePoint);

}  // namespace eptag
