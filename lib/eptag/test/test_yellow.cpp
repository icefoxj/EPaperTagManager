// Yellow, the fourth ink (docs/design.md §5, §6.1, §6.6, §6.7), as the C#
// YellowTests: the colour rules, the bitmap element's yellow bits, the file,
// pictures, the test pattern and the payloads.

#include "check.h"
#include "eptag/eptag.h"

using namespace eptag;

namespace {

Profile psj213(){
    const XteModel* m = xteModelByName("PSJ-213");
    return m ? m->profile : Profile();
}

Profile tagA(){
    Profile p;
    profileForType(0x0033, p);
    return p;
}

}  // namespace

TEST(yellow_fit_ink){
    CHECK(fitInk(Ink::Yellow, true, true) == Ink::Yellow);
    CHECK(fitInk(Ink::Yellow, true, false) == Ink::Red);
    CHECK(fitInk(Ink::Yellow, false, true) == Ink::Yellow);
    CHECK(fitInk(Ink::Yellow, false, false) == Ink::Black);
    CHECK(fitInk(Ink::Red, true, false) == Ink::Red);
    CHECK(fitInk(Ink::Red, false, true) == Ink::Yellow);
    CHECK(fitInk(Ink::Red, false, false) == Ink::Black);
    CHECK(fitInk(Ink::White, false, false) == Ink::White);
    CHECK(fitInk(Ink::Black, true, true) == Ink::Black);
}

TEST(yellow_profiles_know_their_colours){
    const Profile psj = psj213(), a = tagA();
    CHECK(psj.hasRed() && psj.hasYellow());
    CHECK(std::string(psj.colorLetters()) == "BWRY");
    CHECK(a.hasRed() && !a.hasYellow());
    CHECK(std::string(a.colorLetters()) == "BWR");
}

TEST(yellow_canvas_without_yellow_draws_red){
    Canvas bwr(10, 10, Ink::Yellow, true, false);
    CHECK(bwr.bitmap().get(0, 0) == Ink::Red);
    bwr.rect(2, 2, 4, 4, Paint::Yellow);
    CHECK(bwr.bitmap().get(3, 3) == Ink::Red);
    Canvas bw(10, 10, Ink::White, false, false);
    bw.rect(2, 2, 4, 4, Paint::Yellow);
    CHECK(bw.bitmap().get(3, 3) == Ink::Black);
    Canvas all(10, 10);
    all.rect(2, 2, 4, 4, Paint::Yellow);
    CHECK(all.bitmap().get(3, 3) == Ink::Yellow);
}

TEST(yellow_bitmap_element_bits){
    Element b;
    b.type = ElementType::Bitmap;
    b.w = 10;
    b.h = 3;
    resetBitmap(b);
    CHECK(!bitmapHasYellow(b));
    setBitmapPixel(b, 9, 2, 4);
    setBitmapPixel(b, 0, 0, 3);
    CHECK_EQ_INT(bitmapPixel(b, 9, 2), 4);
    CHECK_EQ_INT(bitmapPixel(b, 0, 0), 3);
    CHECK(bitmapHasYellow(b));
    CHECK_EQ_INT(static_cast<int>(b.yellowBits.size()), 2 * 3);
    // In the 2-bit data the pixel is red: a reader without yellow draws it red
    CHECK_EQ_INT((b.bits[2 * 3 + 2] >> 4) & 3, 3);
    setBitmapPixel(b, 9, 2, 2);
    CHECK_EQ_INT(bitmapPixel(b, 9, 2), 2);
    CHECK(!bitmapHasYellow(b));
}

TEST(yellow_in_the_file){
    Design d;
    d.width = 20;
    d.height = 10;
    d.background = Paint::Yellow;
    d.elements.push_back(Element::makeRect(0, 0, 5, 5, Paint::Yellow, Paint::Red));
    d.elements.push_back(Element::makeText(0, 0, 10, 10, "x", FontFace::Sans, 12, false, Paint::Yellow));
    Element img = Element::makeImage(0, 0, 4, 4, std::vector<uint8_t>());
    img.yellow = false;
    d.elements.push_back(img);
    Bitmap plain(4, 2);
    plain.set(1, 1, Ink::Red);
    d.elements.push_back(Element::makeBitmap(0, 0, plain, static_cast<int>(Ink::White)));
    Bitmap painted(9, 2);
    painted.set(8, 1, Ink::Yellow);
    d.elements.push_back(Element::makeBitmap(0, 0, painted, static_cast<int>(Ink::White)));

    const std::string json = writeDesign(d);
    Design back;
    std::string err;
    CHECK(parseDesign(json, back, &err));
    CHECK(back.background == Paint::Yellow);
    CHECK(back.elements[0].fill == Paint::Yellow);
    CHECK(back.elements[1].color == Paint::Yellow);
    CHECK(!back.elements[2].yellow);
    CHECK(back.elements[3].yellowBits.empty());
    CHECK_EQ_INT(bitmapPixel(back.elements[4], 8, 1), 4);
    CHECK(writeDesign(back) == json);

    // The C# file of the same design reads the same
    const char* csharp = "{ \"format\": \"eptag-design\", \"version\": 1, \"width\": 20, \"height\": 10, "
                         "\"elements\": [ { \"type\": \"bitmap\", \"x\": 0, \"y\": 0, \"w\": 9, \"h\": 2, "
                         "\"data\": \"wAAAAAAA\", \"yellow\": \"wA==\" } ] }";
    Design c;
    CHECK(parseDesign(csharp, c, &err));
    CHECK_EQ_INT(static_cast<int>(c.elements[0].yellowBits.size()), 4);   // padded
    CHECK_EQ_INT(bitmapPixel(c.elements[0], 0, 0), 4);
    // The bit alone does not make yellow: the 2-bit value must be red
    CHECK_EQ_INT(bitmapPixel(c.elements[0], 1, 0), 0);
}

TEST(yellow_scaling_keeps_yellow_pixels){
    Design d;
    d.width = 20;
    d.height = 10;
    Bitmap b(4, 4);
    b.set(3, 3, Ink::Yellow);
    d.elements.push_back(Element::makeBitmap(0, 0, b, static_cast<int>(Ink::White)));
    const Design s = scaleTo(d, 40, 20);
    CHECK_EQ_INT(bitmapPixel(s.elements[0], 7, 7), 4);
    CHECK_EQ_INT(bitmapPixel(s.elements[0], 5, 5), 0);
}

TEST(yellow_pictures_only_on_a_tag_with_yellow){
    RgbaImage img = RgbaImage::filled(4, 1, kWhiteRgb);
    img.set(0, 0, Rgb{255, 255, 0});
    img.set(1, 0, Rgb{255, 215, 0});
    img.set(2, 0, Rgb{255, 255, 150});
    img.set(3, 0, Rgb{255, 150, 0});
    QuantizeOptions q;
    q.yellow = true;
    const Bitmap four = quantize(img, q);
    CHECK(four.get(0, 0) == Ink::Yellow && four.get(1, 0) == Ink::Yellow);
    CHECK(four.get(2, 0) == Ink::White && four.get(3, 0) == Ink::Red);
    const Bitmap three = quantize(img);
    CHECK(three.get(0, 0) == Ink::White && three.get(1, 0) == Ink::White && three.get(3, 0) == Ink::Red);
    CHECK(inkOfRgb(Rgb{255, 255, 0}) == Ink::Yellow);
}

TEST(yellow_test_pattern){
    const Profile psj = psj213();
    const Bitmap drawn = renderForProfile(testPattern(psj), psj);
    CHECK(drawn.get(psj.width - 90, psj.visibleHeight - 26) == Ink::Yellow);
    const Bitmap a = renderForProfile(testPattern(tagA()), tagA());
    CHECK_EQ_INT(a.count(Ink::Yellow), 0);
}

TEST(yellow_payloads){
    // Yellow is sent red to a tag with red...
    const Profile a = tagA();
    TagEntry entry;
    entry.name = "NEMR92943940";
    std::vector<uint8_t> payload;
    CHECK(preparePayload(Bitmap(a.width, a.height, Ink::Yellow), a, entry, payload));
    bool allRed = payload.size() == static_cast<size_t>(2 * a.planeBytes());
    for (size_t i = a.planeBytes(); allRed && i < payload.size(); i++) allRed = payload[i] == 0xFF;
    CHECK(allRed);

    // ...and a black-white-yellow PickSmart tag takes yellow in its colour plane
    Profile bwy;
    bwy.name = "test BWY";
    bwy.width = 8;
    bwy.height = 8;
    bwy.colors = ColorMode::BlackWhiteYellow;
    bwy.format = PayloadFormat::Planes;
    bwy.visibleHeight = 8;
    Bitmap drawing(8, 8);
    drawing.set(0, 0, Ink::Red);
    drawing = forColors(drawing, bwy.hasRed(), bwy.hasYellow());
    CHECK(drawing.get(0, 0) == Ink::Yellow);
    std::vector<uint8_t> out;
    CHECK(encode(toScanCanvas(drawing, bwy), bwy, out));
    CHECK_EQ_INT(out[bwy.planeBytes()], 0x80);
}

TEST(yellow_invert_leaves_both_colours){
    RgbaImage img = RgbaImage::filled(3, 1, kWhiteRgb);
    img.set(0, 0, kYellowRgb);
    img.set(1, 0, kRedRgb);
    Canvas c(3, 1);
    ImageStyle st;
    st.dither = false;
    st.invert = true;
    c.image(0, 0, 3, 1, img, st);
    CHECK(c.bitmap().get(0, 0) == Ink::Yellow);
    CHECK(c.bitmap().get(1, 0) == Ink::Red);
    CHECK(c.bitmap().get(2, 0) == Ink::Black);
}
