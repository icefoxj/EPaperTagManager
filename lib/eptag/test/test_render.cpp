// The renderer's rules (docs/design.md §6) by exact pixel counts, the text
// layout, placeholders, showIf, bars, bitmaps, scaling, and the design files
// (every template read, written and read again).

#include <string.h>

#include <algorithm>

#include "check.h"
#include "eptag/eptag.h"

using namespace eptag;

namespace {

Design loadTemplate(const char* name){
    Design d;
    std::string err;
    if (!loadDesignFile(check::root() + "/templates/" + name + ".eptag", d, &err)) printf("  %s\n", err.c_str());
    return d;
}

int count(const Bitmap& b, Ink ink){ return b.count(ink); }

// The covered columns of a row, as "first..last" spans
int firstInk(const Bitmap& b, int y, Ink ink){
    for (int x = 0; x < b.width(); x++){
        if (b.get(x, y) == ink) return x;
    }
    return -1;
}

}  // namespace

TEST(rect_fill_stroke_and_cut){
    Canvas c(40, 30);
    c.rect(2, 3, 10, 6, Paint::Black);
    CHECK_EQ_INT(count(c.bitmap(), Ink::Black), 60);
    CHECK(c.bitmap().get(2, 3) == Ink::Black && c.bitmap().get(11, 8) == Ink::Black && c.bitmap().get(12, 8) == Ink::White);

    Canvas s(40, 30);
    s.rect(0, 0, 10, 10, Paint::Red, Paint::Black, 2);   // a 2 px frame inside the box, red inside
    CHECK_EQ_INT(count(s.bitmap(), Ink::Black), 100 - 36);
    CHECK_EQ_INT(count(s.bitmap(), Ink::Red), 36);

    // A cut of 3 removes the pixels whose centres are within 3 of a corner
    // along the diagonal: (i + 0.5) + (j + 0.5) < 3 -> 3 pixels per corner
    Canvas k(40, 30);
    k.rect(0, 0, 10, 10, Paint::Black, Paint::None, 1, 3);
    CHECK_EQ_INT(count(k.bitmap(), Ink::Black), 100 - 4 * 3);
    CHECK(k.bitmap().get(0, 0) == Ink::White && k.bitmap().get(2, 0) == Ink::Black);

    Canvas clip(8, 8);
    clip.rect(-4, -4, 8, 8, Paint::Black);   // clipped to the canvas
    CHECK_EQ_INT(count(clip.bitmap(), Ink::Black), 16);
}

TEST(ellipse_and_line_rules){
    Canvas e(20, 20);
    e.ellipse(0, 0, 10, 10, Paint::Black);
    // Centres inside the circle of radius 5 about (5, 5): 80 pixels
    CHECK_EQ_INT(count(e.bitmap(), Ink::Black), 80);
    Canvas r(20, 20);
    r.ellipse(0, 0, 10, 10, Paint::None, Paint::Black, 1);
    CHECK(count(r.bitmap(), Ink::Black) > 0 && count(r.bitmap(), Ink::Black) < 80);
    CHECK(r.bitmap().get(5, 5) == Ink::White);

    // A horizontal line from pixel 2 to 9, 1 px: exactly those 8 pixels
    Canvas l(20, 20);
    l.line(2, 5, 9, 5, Paint::Black, 1);
    CHECK_EQ_INT(count(l.bitmap(), Ink::Black), 8);
    // 2 px wide: two rows (half-open across), rows 4 and 5
    Canvas l2(20, 20);
    l2.line(2, 5, 9, 5, Paint::Black, 2);
    // The ends reach h = 1 px past the end centres: centres 1.5 ... 9.5, 9 columns
    CHECK_EQ_INT(count(l2.bitmap(), Ink::Black), 18);
    CHECK(l2.bitmap().get(5, 4) == Ink::Black && l2.bitmap().get(5, 5) == Ink::Black && l2.bitmap().get(5, 6) == Ink::White);
    // A single-pixel line (both ends the same) is that pixel
    Canvas p(5, 5);
    p.line(2, 2, 2, 2, Paint::Red, 1);
    CHECK_EQ_INT(count(p.bitmap(), Ink::Red), 1);
    // Red on a black-and-white canvas is black
    Canvas bw(5, 5, Ink::White, false, false);
    bw.line(0, 0, 4, 0, Paint::Red, 1);
    CHECK_EQ_INT(count(bw.bitmap(), Ink::Red), 0);
    CHECK_EQ_INT(count(bw.bitmap(), Ink::Black), 5);
}

TEST(fill_rule_nonzero){
    // Two overlapping squares wound the same way stay filled where they overlap
    Bitmap b(20, 20);
    std::vector<std::vector<PointD>> polys = {
        {{2, 2}, {12, 2}, {12, 12}, {2, 12}},
        {{6, 6}, {16, 6}, {16, 16}, {6, 16}},
    };
    fillPolygons(b, polys, Ink::Black);
    CHECK_EQ_INT(b.count(Ink::Black), 100 + 100 - 36);
    // Wound the other way, the inner square is a hole
    Bitmap h(20, 20);
    std::vector<std::vector<PointD>> hole = {
        {{2, 2}, {18, 2}, {18, 18}, {2, 18}},
        {{6, 6}, {6, 14}, {14, 14}, {14, 6}},
    };
    fillPolygons(h, hole, Ink::Black);
    CHECK_EQ_INT(h.count(Ink::Black), 256 - 64);
}

TEST(fonts_load_and_measure){
    for (int face = 0; face < 2; face++){
        for (int bold = 0; bold < 2; bold++){
            const TrueTypeFont* f = embeddedFont(static_cast<FontFace>(face), bold != 0);
            CHECK(f && f->loaded());
            CHECK_EQ_INT(f->unitsPerEm(), 1000);
            CHECK(f->glyphIndex('A') > 0);
            CHECK(f->glyphIndex(0xE9) > 0);       // é: Latin-1
            CHECK(f->glyphIndex(0x4E2D) == 0);    // no CJK: glyph 0
            std::vector<TrueTypeFont::Contour> c;
            f->glyphContours(f->glyphIndex('O'), c);
            CHECK(c.size() == 2);                 // outer and inner
            f->glyphContours(f->glyphIndex(0xC9), c);   // É: a composite in most fonts
            CHECK(c.size() >= 2);
        }
    }
    CHECK(embeddedFont(FontFace::Mech, false) == nullptr);
    Canvas c(10, 10);
    const double w = c.textWidth("AB", FontFace::Sans, false, 20);
    const TrueTypeFont* f = embeddedFont(FontFace::Sans, false);
    CHECK_NEAR(w, (f->advanceWidth(f->glyphIndex('A')) + f->advanceWidth(f->glyphIndex('B'))) * 0.02, 1e-9);
}

TEST(mech_font_table){
    CHECK(mechHasGlyph('A') && mechHasGlyph('a') && mechHasGlyph('0') && mechHasGlyph(0xB0) && mechHasGlyph(','));
    CHECK(!mechHasGlyph(0xE9));                       // no accent folding
    CHECK(mechGlyph(0xE9).ch == ' ');                  // unknown: the space
    CHECK(mechGlyph('q').ch == 'Q');
    CHECK_NEAR(mechGlyph(',').cols, 1.0, 0);
    CHECK_NEAR(mechGlyph(',').lines[2], 1.4, 0);       // SP-01's comma, as a double literal
    // Width: sum of cols * u + 2 wt, minus the last wt; 0 when empty
    Canvas c(10, 10);
    const int S = 20;
    const double cap = 0.7 * S, wt = 2, u = (cap - wt) / 6;   // wt = floor(20 * 0.09 + 0.5) = 2
    CHECK_NEAR(c.textWidth("A1", FontFace::Mech, false, S), (4 * u + wt + wt) + (2 * u + wt + wt) - wt, 1e-12);
    CHECK_NEAR(c.textWidth("", FontFace::Mech, false, S), 0, 0);
}

TEST(text_layout_wrap_and_fit){
    // Wrap: greedy on words, spaces dropped at the breaks
    const std::vector<std::string> lines = layoutLines("one two  three\r\n\nfour", FontFace::Sans, false, 16, true, 60);
    CHECK(lines.size() >= 3);
    CHECK(lines.back() == "four");
    CHECK(std::find(lines.begin(), lines.end(), std::string()) != lines.end());   // the empty paragraph
    for (const std::string& l : lines) CHECK(l.empty() || (l[0] != ' ' && l.back() != ' '));
    // Without wrap: paragraphs as they are, spaces kept
    const std::vector<std::string> raw = layoutLines("a  b\nc", FontFace::Sans, false, 16, false, 10);
    CHECK(raw.size() == 2 && raw[0] == "a  b" && raw[1] == "c");

    TextStyle st;
    st.size = 60;
    st.fit = true;
    const int S = fitSize("PRINTING", st, 80, 40);
    CHECK(S < 60 && S >= 6);
    Canvas c(10, 10);
    CHECK(c.textWidth("PRINTING", FontFace::Sans, false, S) <= 80);
    CHECK(S * 1.2 <= 40);
    CHECK(c.textWidth("PRINTING", FontFace::Sans, false, S + 1) > 80 || (S + 1) * 1.2 > 40);
    st.size = 5;
    CHECK_EQ_INT(fitSize("WIDE TEXT THAT CANNOT FIT", st, 10, 10), 5);   // below 6: unchanged
}

TEST(text_draws_inside_its_line_box){
    Canvas c(120, 40);
    TextStyle st;
    st.size = 20;
    st.valign = VAlign::Middle;
    st.align = HAlign::Center;
    c.textBox(0, 0, 120, 40, "HI", st);
    int top = 40, bottom = -1, left = 120, right = -1;
    for (int y = 0; y < 40; y++){
        for (int x = 0; x < 120; x++){
            if (c.bitmap().get(x, y) != Ink::Black) continue;
            top = std::min(top, y);
            bottom = std::max(bottom, y);
            left = std::min(left, x);
            right = std::max(right, x);
        }
    }
    // Capitals 0.7 em = 14 px, centred in the 24 px line box, the box centred
    CHECK(bottom - top + 1 >= 13 && bottom - top + 1 <= 15);
    CHECK(top >= 11 && bottom <= 28);
    CHECK(std::abs((left + right) - 119) <= 4);   // side bearings differ a little
}

TEST(placeholders_and_show_if){
    Design d;
    d.values.push_back(std::make_pair("state", "IDLE"));
    d.values.push_back(std::make_pair("error", ""));
    Values v;
    v["percent"] = "47";
    CHECK(substitute("{percent}% {state} {missing} {{x}}", v, d) == "47% IDLE {missing} {x}");
    CHECK(substitute("open {brace", v, d) == "open {brace");
    CHECK(substitute("a}}b}c", v, d) == "a}b}c");
    v["state"] = "";
    CHECK(substitute("[{state}]", v, d) == "[]");   // an empty value counts as given

    Element e = Element::makeText(0, 0, 10, 10, "x");
    e.showIf = "error";
    CHECK(!isShown(e, Values(), d));                // sample value empty
    Values on;
    on["error"] = " nozzle clog ";
    CHECK(isShown(e, on, d));
    const char* falsy[] = {"0", "false", "No", "OFF", " ", ""};
    for (const char* f : falsy){
        on["error"] = f;
        CHECK(!isShown(e, on, d));
    }
    e.showIf = "unknown";
    CHECK(!isShown(e, Values(), d));

    const Design status = loadTemplate("status");
    const std::vector<std::string> keys = placeholderKeys(status);
    CHECK(!keys.empty() && keys[0] == "printer");
    CHECK(std::find(keys.begin(), keys.end(), "error") != keys.end());
}

TEST(bar_values){
    auto filled = [](const char* value, double max){
        Design d;
        d.width = 110;
        d.height = 10;
        d.elements.push_back(Element::makeBar(0, 0, 110, 10, value, max, Paint::Red, Paint::Black, 5));
        return render(d).count(Ink::Red);
    };
    // Inner box 100 x 0 rows? h - 2s = 0: use a taller bar
    auto filledTall = [](const char* value, double max, Paint stroke){
        Design d;
        d.width = 104;
        d.height = 12;
        d.elements.push_back(Element::makeBar(0, 0, 104, 12, value, max, Paint::Red, stroke, 2));
        return render(d).count(Ink::Red);
    };
    CHECK_EQ_INT(filled("50", 100), 0);                       // no inner rows
    CHECK_EQ_INT(filledTall("47", 100, Paint::Black), 47 * 8);
    CHECK_EQ_INT(filledTall(" 12,5 ", 100, Paint::Black), 13 * 8);   // round(12.5) = 13
    CHECK_EQ_INT(filledTall("47%", 100, Paint::Black), 0);           // not a number: 0
    CHECK_EQ_INT(filledTall(".5", 1, Paint::Black), 0);
    CHECK_EQ_INT(filledTall("5.", 10, Paint::Black), 0);
    CHECK_EQ_INT(filledTall("1e1", 10, Paint::Black), 100 * 8);
    CHECK_EQ_INT(filledTall("150", 100, Paint::Black), 100 * 8);     // clamped
    CHECK_EQ_INT(filledTall("-5", 100, Paint::Black), 0);
    CHECK_EQ_INT(filledTall("50", 0, Paint::Black), 0);              // max <= 0
    CHECK_EQ_INT(filledTall("50", 100, Paint::None), 52 * 12);       // no frame: s = 0
}

TEST(bitmap_element_round_trip){
    Bitmap b(13, 5, Ink::White);
    b.set(0, 0, Ink::Black);
    b.set(12, 4, Ink::Red);
    b.set(6, 2, Ink::Black);
    Element e = Element::makeBitmap(3, 2, b, static_cast<int>(Ink::White));   // white = transparent
    CHECK_EQ_INT(bitmapPixel(e, 0, 0), 2);
    CHECK_EQ_INT(bitmapPixel(e, 12, 4), 3);
    CHECK_EQ_INT(bitmapPixel(e, 1, 0), 0);
    Design d;
    d.width = 20;
    d.height = 10;
    d.background = Paint::Red;
    d.elements.push_back(e);
    Design back;
    CHECK(parseDesign(writeDesign(d), back));
    CHECK(back.elements.size() == 1 && back.elements[0].bits == e.bits);
    const Bitmap r = render(back);
    CHECK(r.get(3, 2) == Ink::Black && r.get(15, 6) == Ink::Red && r.get(4, 2) == Ink::Red && r.get(9, 4) == Ink::Black);
    CHECK_EQ_INT(r.count(Ink::Black), 2);
    // Short data is padded with transparent pixels
    Design shortData;
    CHECK(parseDesign("{\"format\":\"eptag-design\",\"width\":8,\"height\":8,\"elements\":[{\"type\":\"bitmap\",\"x\":0,"
                      "\"y\":0,\"w\":8,\"h\":8,\"data\":\"qqo=\"}]}", shortData));
    CHECK(shortData.elements[0].bits.size() == 16);
    CHECK(!shortData.warnings.empty());
}

TEST(design_reading_rules){
    Design d;
    std::string err;
    CHECK(!parseDesign("[]", d, &err));
    CHECK(!parseDesign("{\"format\":\"other\",\"width\":10,\"height\":10}", d, &err));
    CHECK(!parseDesign("{\"format\":\"eptag-design\",\"version\":2,\"width\":10,\"height\":10}", d, &err));
    CHECK(!parseDesign("{\"format\":\"eptag-design\",\"height\":10}", d, &err));   // no width
    CHECK(!parseDesign("{\"format\":\"eptag-design\",\"width\":2000,\"height\":10}", d, &err));
    const char* json = "{\"format\":\"eptag-design\",\"width\":10.5,\"height\":9.4,\"background\":\"Black\","
                       "\"values\":{\"a\":\"1\",\"n\":5},\"elements\":["
                       "{\"type\":\"star\"},"
                       "{\"type\":\"text\",\"x\":\"3\",\"text\":7,\"font\":\"MECH\",\"size\":12.5},"
                       "{\"type\":\"bar\",\"value\":47.5,\"fill\":\"pink\"},"
                       "{\"type\":\"image\",\"brightness\":250,\"contrast\":-300,\"src\":\"not base64!\"}]}";
    CHECK(parseDesign(json, d, &err));
    CHECK_EQ_INT(d.width, 11);                       // rounded half up
    CHECK_EQ_INT(d.height, 9);
    CHECK(d.background == Paint::White);             // names are exact lower case
    CHECK(d.values.size() == 1 && d.values[0].first == "a");   // only strings
    CHECK(d.elements.size() == 3);                   // the star skipped...
    CHECK(!d.warnings.empty());                      // ...with a warning
    CHECK(d.elements[0].x == 0 && d.elements[0].text.empty() && d.elements[0].font == FontFace::Sans);
    CHECK_EQ_INT(d.elements[0].size, 13);
    CHECK(d.elements[1].value == "47.5" && d.elements[1].fill == Paint::Black);
    CHECK(d.elements[2].brightness == 100 && d.elements[2].contrast == -100 && d.elements[2].src.empty());
}

TEST(templates_round_trip){
    const char* names[] = {"message", "badge", "price", "shelf", "status"};
    for (const char* n : names){
        const Design d = loadTemplate(n);
        CHECK(!d.elements.empty());
        CHECK(d.warnings.empty());
        Design back;
        std::string err;
        const std::string text = writeDesign(d);
        CHECK(parseDesign(text, back, &err));
        CHECK(writeDesign(back) == text);
        CHECK(render(back) == render(d));
        CHECK(render(scaleTo(d, 250, 122)).width() == 250);
    }
}

TEST(scale_to_rules){
    Design d;
    d.width = 296;
    d.height = 128;
    d.elements.push_back(Element::makeRect(10, 20, 100, 50, Paint::Black, Paint::Red, 3, 4));
    d.elements.push_back(Element::makeText(0, 0, 50, 20, "A", FontFace::Sans, 30));
    d.elements.push_back(Element::makeLine(0, 0, 295, 127, Paint::Black, 0));
    Bitmap b(4, 2, Ink::White);
    b.set(1, 0, Ink::Black);
    b.set(3, 1, Ink::Red);
    d.elements.push_back(Element::makeBitmap(100, 100, b));
    const Design s = scaleTo(d, 250, 122);
    const double sx = 250 / 296.0, sy = 122 / 128.0, m = std::min(sx, sy);
    CHECK_EQ_INT(s.elements[0].x, static_cast<int>(floor(10 * sx + 0.5)));
    CHECK_EQ_INT(s.elements[0].y, static_cast<int>(floor(20 * sy + 0.5)));
    CHECK_EQ_INT(s.elements[0].w, static_cast<int>(floor(100 * sx + 0.5)));
    CHECK_EQ_INT(s.elements[0].strokeWidth, static_cast<int>(floor(3 * m + 0.5)));
    CHECK_EQ_INT(s.elements[0].cut, static_cast<int>(floor(4 * m + 0.5)));
    CHECK_EQ_INT(s.elements[1].size, static_cast<int>(floor(30 * m + 0.5)));
    CHECK_EQ_INT(s.elements[2].strokeWidth, 0);      // 0 stays 0
    CHECK_EQ_INT(s.elements[2].x2, 249);
    const Element& sb = s.elements[3];
    CHECK_EQ_INT(sb.w, 3);                           // floor(4 * 0.845 + 0.5)
    CHECK_EQ_INT(sb.h, 2);
    CHECK_EQ_INT(bitmapPixel(sb, 0, 0), bitmapPixel(d.elements[3], 0, 0));
    CHECK_EQ_INT(bitmapPixel(sb, 2, 1), bitmapPixel(d.elements[3], 2 * 4 / 3, 1));
}

TEST(generated_designs){
    Profile a, b;
    CHECK(profileForType(0x0033, a));
    CHECK(profileForType(0x410B, b));
    const Design pa = testPattern(a);
    CHECK(pa.width == 296 && pa.height == 128);
    const Bitmap ra = renderForProfile(pa, a);
    CHECK(ra.width() == 296 && ra.height() == 128 && ra.count(Ink::Red) == 48 * 28);
    const Bitmap rb = renderForProfile(testPattern(b), b);
    CHECK(rb.width() == 250 && rb.height() == 128);
    CHECK(rb.get(0, 121) == Ink::Black);             // the dashed row V - 1
    const Design card = textDesign("HELLO|!WORLD", b);
    CHECK(card.elements.size() == 2 && card.elements[1].color == Paint::Red && card.height == 128);
    CHECK_EQ_INT(card.elements[0].h, (122 - 8) / 2);
    const Bitmap rc = renderForProfile(card, b);
    CHECK(rc.count(Ink::Red) > 0);
    for (int x = 0; x < 250; x++) CHECK(rc.get(x, 125) == Ink::White);   // below the visible rows
    // A 296 x 128 design on the 250 x 122 tag: scaled, then padded
    const Bitmap scaled = renderForProfile(loadTemplate("status"), b);
    CHECK(scaled.width() == 250 && scaled.height() == 128);
    CHECK(firstInk(scaled, 127, Ink::Black) == -1);
}
