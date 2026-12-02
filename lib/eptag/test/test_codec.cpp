// The encoders against the reference implementations' bytes (testdata/vectors,
// generated from atc1441's getPixelData, hass-ble-esl and gicisky-tag), the
// type decoder against atc1441's table, the advertisement and the addresses.

#include <string.h>

#include "check.h"
#include "eptag/eptag.h"

using namespace eptag;

namespace {

std::vector<uint8_t> vector_(const std::string& name){
    std::vector<uint8_t> d;
    if (!readFile(check::root() + "/testdata/vectors/" + name, d)) printf("  cannot read %s\n", name.c_str());
    return d;
}

RgbaImage rgba(const std::string& name, int w, int h){
    const std::vector<uint8_t> d = vector_(name);
    RgbaImage img(w, h);
    if (d.size() == static_cast<size_t>(w) * h * 4) memcpy(img.data().data(), d.data(), d.size());
    return img;
}

// Equal, or the first differing offset printed
bool sameBytes(const std::vector<uint8_t>& want, const std::vector<uint8_t>& got, size_t from = 0, size_t to = 0){
    if (!to) to = want.size();
    if (want.size() != got.size()){
        printf("  sizes differ: %u, expected %u\n", static_cast<unsigned>(got.size()), static_cast<unsigned>(want.size()));
        return false;
    }
    for (size_t i = from; i < to; i++){
        if (want[i] != got[i]){
            printf("  bytes differ at %u: %02X, expected %02X\n", static_cast<unsigned>(i), got[i], want[i]);
            return false;
        }
    }
    return true;
}

std::vector<uint8_t> encodeLikeAtc1441(uint16_t code){
    const DecodedType t = decodeType(code);
    char name[48];
    snprintf(name, sizeof(name), "input-%dx%d.rgba", t.canvasWidth, t.canvasHeight);
    RgbaImage canvas = rgba(name, t.canvasWidth, t.canvasHeight);
    if (t.mirror) canvas = mirrorHorizontal(canvas);
    std::vector<uint8_t> out;
    encode(canvas, t.hasSecondColor(), t.compression ? PayloadFormat::Lines : PayloadFormat::Planes, out);
    return out;
}

Profile profileOf(uint16_t code){
    Profile p;
    profileForType(code, p);
    return p;
}

}  // namespace

TEST(type_decoder_matches_atc1441_table){
    std::vector<uint8_t> bytes = vector_("atc1441-types.json");
    Json list;
    CHECK(Json::parse(std::string(bytes.begin(), bytes.end()), list));
    CHECK(list.isArray() && list.items().size() >= 8);
    for (const Json& e : list.items()){
        uint16_t code = 0;
        CHECK(parseTypeCode(e.find("type")->asString(), code));
        const DecodedType t = decodeType(code);
        char w[16] = "", h[16] = "";
        if (t.knownSize()){
            snprintf(w, sizeof(w), "%d", t.canvasWidth);
            snprintf(h, sizeof(h), "%d", t.canvasHeight);
        }
        CHECK(e.find("width")->asString() == w);
        CHECK(e.find("height")->asString() == h);
        CHECK(e.find("mirror")->asBool() == t.mirror);
        CHECK(e.find("secondColor")->asBool() == t.hasSecondColor());
        CHECK(e.find("compression")->asBool() == t.compression);
    }
    const DecodedType b = decodeType(0x410B);
    CHECK_EQ_INT(b.resolutionIndex, 8);
    CHECK_EQ_INT(b.canvasWidth, 128);
    CHECK_EQ_INT(b.canvasHeight, 250);
    CHECK(b.mirror && !b.compression && b.display == DisplayKind::Epa);
}

TEST(profiles_of_the_two_tags){
    Profile a = profileOf(0x0033);
    CHECK_EQ_INT(a.width, 296);
    CHECK_EQ_INT(a.height, 128);
    CHECK_EQ_INT(a.payloadBytes(), 9472);
    Profile b;
    std::string origin;
    CHECK(profileForType(0x410B, b, &origin));
    CHECK_EQ_INT(b.width, 250);
    CHECK_EQ_INT(b.height, 128);
    CHECK_EQ_INT(b.visibleHeight, 122);
    CHECK_EQ_INT(b.rotationCcw, 270);
    CHECK(b.mirrorX);
    CHECK_EQ_INT(b.scanWidth(), 128);
    CHECK_EQ_INT(b.scanHeight(), 250);
    CHECK(b.format == PayloadFormat::Planes);
    CHECK(!origin.empty());
}

TEST(golden_hass_0033_planes){
    const Profile p = profileOf(0x0033);
    std::vector<uint8_t> out;
    CHECK(encode(toScanCanvas(rgba("input-296x128.rgba", 296, 128), p), p.hasSecondColor(), p.format, out));
    CHECK(sameBytes(vector_("hass-0033-planes.bin"), out));
}

TEST(golden_hass_0033_lines){
    Profile p = profileOf(0x0033);
    p.format = PayloadFormat::Lines;
    std::vector<uint8_t> out;
    CHECK(encode(toScanCanvas(rgba("input-296x128.rgba", 296, 128), p), p.hasSecondColor(), p.format, out));
    CHECK(sameBytes(vector_("hass-0033-lines.bin"), out));
}

TEST(golden_hass_010B_planes){
    const Profile p = profileOf(0x410B);
    std::vector<uint8_t> out;
    CHECK(encode(toScanCanvas(rgba("input-250x128.rgba", 250, 128), p), p.hasSecondColor(), p.format, out));
    CHECK(sameBytes(vector_("hass-010B-planes.bin"), out));
}

TEST(golden_gicisky_250x122){
    // gicisky-tag pads each column with zeros (black in the white plane): the
    // 6 rows below the visible 122 are black here to compare
    const RgbaImage small = rgba("input-250x122.rgba", 250, 122);
    RgbaImage drawing(250, 128);
    for (int y = 0; y < 128; y++){
        for (int x = 0; x < 250; x++){
            const Rgb c = y < 122 ? small.get(x, y) : kBlackRgb;
            drawing.set(x, y, c);
        }
    }
    const Profile p = profileOf(0x410B);
    std::vector<uint8_t> white, red, out;
    packPlanes(toScanCanvas(drawing, p), white, red);
    CHECK(lineBlocks(white, &red, 250, 128, out));
    const std::vector<uint8_t> want = vector_("gicisky-250x122.bin");
    CHECK(want.size() == out.size());
    // Divergence 2: gicisky-tag leaves the header's 4 bytes out of the size
    const uint32_t wantSize = want[0] | want[1] << 8 | want[2] << 16 | static_cast<uint32_t>(want[3]) << 24;
    const uint32_t gotSize = out[0] | out[1] << 8 | out[2] << 16 | static_cast<uint32_t>(out[3]) << 24;
    CHECK(gotSize == wantSize + 4);
    CHECK(sameBytes(want, out, 4));
}

TEST(golden_atc1441_getPixelData){
    const uint16_t codes[] = {0x402B, 0x410B, 0x4109, 0x0030};
    for (uint16_t c : codes){
        char name[32];
        snprintf(name, sizeof(name), "atc1441-%04X.bin", c);
        const bool same = sameBytes(vector_(name), encodeLikeAtc1441(c));
        CHECK(same);
        if (!same) printf("  (%s)\n", name);
    }
}

TEST(golden_atc1441_0032_except_its_red_bug){
    const int lines = 128, lineBytes = 296 / 8, lineSize = 7 + lineBytes, blackEnd = 4 + lines * lineSize;
    const std::vector<uint8_t> want = vector_("atc1441-0032.bin");
    const std::vector<uint8_t> got = encodeLikeAtc1441(0x0032);
    CHECK(sameBytes(want, got, 0, blackEnd));
    bool ourRed = false, theirsZero = true, headers = true;
    for (int line = 0; line < lines; line++){
        const int start = blackEnd + line * lineSize;
        for (int i = 0; i < 7; i++) headers = headers && want[start + i] == got[start + i];
        for (int i = 7; i < lineSize; i++){
            theirsZero = theirsZero && want[start + i] == 0;   // atc1441 reads past its black plane
            ourRed = ourRed || got[start + i] != 0;
        }
    }
    CHECK(headers);
    CHECK(theirsZero);
    CHECK(ourRed);
}

TEST(white_drawing_for_tag_a){
    const Profile p = profileOf(0x0033);
    std::vector<uint8_t> out;
    CHECK(encode(toScanCanvas(Bitmap(296, 128, Ink::White), p), p, out));
    CHECK_EQ_INT(out.size(), 9472);
    bool white = true, noRed = true;
    for (size_t i = 0; i < out.size(); i++){
        if (i < 4736) white = white && out[i] == 0xFF;
        else noRed = noRed && out[i] == 0x00;
    }
    CHECK(white && noRed);
}

TEST(bitmap_and_rgba_paths_agree){
    // A quantized picture encodes the same through the Bitmap path
    const Profile p = profileOf(0x0033);
    const RgbaImage img = rgba("input-296x128.rgba", 296, 128);
    const Bitmap q = quantize(img);
    std::vector<uint8_t> a, b;
    CHECK(encode(toScanCanvas(q, p), p, a));
    CHECK(encode(toScanCanvas(toRgba(q), p), p.hasSecondColor(), p.format, b));
    CHECK(a == b);
}

TEST(advertisement_and_addresses){
    const uint8_t adv[5] = {0x33, 0x1E, 0x01, 0x02, 0x00};
    Advertisement a;
    CHECK(parseAdvertisement(adv, 5, a));
    CHECK_EQ_INT(a.typeCode, 0x0033);
    CHECK_NEAR(a.batteryVolts, 3.0, 1e-9);
    CHECK_EQ_INT(a.firmware, 0x0102);
    CHECK(!parseAdvertisement(adv, 4, a));
    uint64_t addr = 0;
    CHECK(addressFromName("NEMR92943940", addr));
    CHECK(formatAddress(addr) == "FF:FF:92:94:39:40");
    CHECK(looksStaticRandom(addr));
    CHECK(!addressFromName("NEMR9294394", addr));
    CHECK(parseAddress("ff:ff:92:12:94:91", addr));
    CHECK(formatAddress(addr) == "FF:FF:92:12:94:91");
    CHECK(isTagName("NEMR92129491") && isTagName("PICKSMART") && !isTagName("Phone"));
}

TEST(base64_and_json){
    const uint8_t d[5] = {0, 1, 2, 0xFE, 0xFF};
    const std::string s = base64Encode(d, 5);
    CHECK(s == "AAEC/v8=");
    std::vector<uint8_t> back;
    CHECK(base64Decode(s, back) && back == std::vector<uint8_t>(d, d + 5));
    CHECK(!base64Decode("AAEC/v8", back) && back.empty());     // not whole quads
    CHECK(!base64Decode("AAEC_v8=", back));                    // URL-safe: not standard
    CHECK(base64Decode(" AAEC\n/v8= ", back) && back.size() == 5);

    Json j;
    std::string err;
    CHECK(Json::parse("{\"a\": [1, 2.5, -3e2], \"s\": \"\\u00e9\\ud83d\\ude00\", \"t\": true, \"n\": null}", j, &err));
    CHECK(j.find("a")->items().size() == 3);
    CHECK_NEAR(j.find("a")->items()[2].asNumber(), -300.0, 0);
    CHECK(j.find("s")->asString() == "\xC3\xA9\xF0\x9F\x98\x80");
    CHECK(j.find("t")->asBool());
    CHECK(j.find("n")->isNull());
    Json again;
    CHECK(Json::parse(j.dump(), again) && again.dump(-1) == j.dump(-1));
    CHECK(!Json::parse("{\"a\": }", j, &err));
    CHECK(!err.empty());
    CHECK_EQ_INT(Json::number(2.5).asInt(), 3);    // half up
    CHECK_EQ_INT(Json::number(-2.5).asInt(), -2);
}

namespace {

// The synthetic pictures of the C# cross-check: every channel and the alpha vary
RgbaImage syntheticPicture(int w, int h){
    RgbaImage img(w, h);
    uint8_t* p = img.data().data();
    for (int y = 0; y < h; y++){
        for (int x = 0; x < w; x++){
            uint8_t* q = p + (static_cast<size_t>(y) * w + x) * 4;
            q[0] = static_cast<uint8_t>((x * 7 + y * 3) & 255);
            q[1] = static_cast<uint8_t>((x * y) & 255);
            q[2] = static_cast<uint8_t>((x + 2 * y) & 255);
            q[3] = static_cast<uint8_t>((x * 5 + y * 11) % 256);
        }
    }
    return img;
}

unsigned long long fnv1a(const std::vector<uint8_t>& d){
    unsigned long long h = 14695981039346656037ULL;
    for (uint8_t b : d){
        h ^= b;
        h *= 1099511628211ULL;
    }
    return h;
}

}  // namespace

TEST(design_pictures){
    // Opaque over white, rounded half up: (100 * 128 + 255 * 127) / 255 = 177.196
    RgbaImage small(2, 1);
    uint8_t* s = small.data().data();
    const uint8_t px[8] = {100, 50, 200, 128, 10, 20, 30, 255};
    memcpy(s, px, 8);
    RgbaImage o = toDesignPicture(small);
    CHECK(o.width() == 2 && o.height() == 1);
    CHECK_EQ_INT(o.data()[0], 177);
    CHECK_EQ_INT(o.data()[1], 152);   // (50 * 128 + 32385) / 255 = 152.1
    CHECK_EQ_INT(o.data()[2], 227);   // (200 * 128 + 32385) / 255 = 227.4
    CHECK_EQ_INT(o.data()[3], 255);
    CHECK_EQ_INT(o.data()[4], 10);
    CHECK_EQ_INT(o.data()[7], 255);

    // 2048 x 1024 of 2 x 2 blocks of 0 and 200 -> 1024 x 512 of 100
    RgbaImage big(2048, 1024);
    for (int y = 0; y < 1024; y++){
        for (int x = 0; x < 2048; x++){
            const uint8_t v = ((x + y) & 1) ? 200 : 0;
            const Rgb c = {v, v, v};
            big.set(x, y, c);
        }
    }
    o = toDesignPicture(big);
    CHECK(o.width() == 1024 && o.height() == 512);
    CHECK(o.get(0, 0).r == 100 && o.get(1023, 511).g == 100 && o.get(500, 300).b == 100);

    // The C# reference (PictureFile.ToDesignPng, 2026-12-02): size and the FNV-1a
    // of the decoded pixels for the same synthetic pictures
    struct Case {
        int w, h, dw, dh;
        unsigned long long fnv;
    };
    const Case cases[] = {{1500, 700, 1024, 478, 0xD6476F665A0BB33CULL},
                          {1030, 1030, 1024, 1024, 0xA60950F8037B1B37ULL},
                          {2000, 10, 1024, 5, 0xF1BB9ECCC6AEBB66ULL},
                          {300, 200, 300, 200, 0xE804472D0F7697CCULL}};
    for (const Case& c : cases){
        const RgbaImage pic = toDesignPicture(syntheticPicture(c.w, c.h));
        CHECK_EQ_INT(pic.width(), c.dw);
        CHECK_EQ_INT(pic.height(), c.dh);
        CHECK(fnv1a(pic.data()) == c.fnv);
    }

    // PNG in and out: the stored file decodes to exactly those pixels
    if (imageIoAvailable()){
        const RgbaImage src = syntheticPicture(1500, 700);
        const std::vector<uint8_t> png = toDesignPng(src);
        CHECK(isPng(png));
        RgbaImage back;
        CHECK(decodeImage(png, back));
        CHECK(back.width() == 1024 && back.height() == 478);
        CHECK(fnv1a(back.data()) == 0xD6476F665A0BB33CULL);
        CHECK(!isDesignReadyPicture(png, src));      // the source is too large
        CHECK(isDesignReadyPicture(png, back));

        // A PNG within the limit goes in as it is; a larger one is re-encoded
        std::vector<uint8_t> smallPng, stored;
        CHECK(encodePng(syntheticPicture(300, 200), smallPng));
        RgbaImage decoded;
        CHECK(pictureForDesign(smallPng, stored, &decoded) && stored == smallPng);
        CHECK(decoded.width() == 300 && decoded.height() == 200);
        std::vector<uint8_t> bigPng;
        CHECK(encodePng(syntheticPicture(1030, 1030), bigPng));
        CHECK(pictureForDesign(bigPng, stored) && stored != bigPng && isPng(stored));
        CHECK(decodeImage(stored, back) && back.width() == 1024 && fnv1a(back.data()) == 0xA60950F8037B1B37ULL);
        std::string err;
        CHECK(!pictureForDesign(std::vector<uint8_t>(10, 0x42), stored, nullptr, &err) && !err.empty());
    }
    CHECK(!isPng(std::vector<uint8_t>(4, 0x89)));
}
