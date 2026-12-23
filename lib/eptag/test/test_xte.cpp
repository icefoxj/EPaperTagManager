// The Poshiji (XTE) side, as the C# XteTests: the picture against
// hass-ble-esl's own bytes (testdata/vectors/hass-xte-*), the frames, the
// advertisement, the catalogue and the types, the upload against the
// simulated tag, the GATT client on the XTE attribute table and the whole
// send() path.

#include <string.h>

#include "att.h"
#include "att_sim.h"
#include "check.h"
#include "eptag/eptag.h"
#include "mgmt.h"

using namespace eptag;

namespace {

std::vector<uint8_t> vec(const std::string& name){
    std::vector<uint8_t> d;
    if (!readFile(check::root() + "/testdata/vectors/" + name, d)) printf("  cannot read %s\n", name.c_str());
    return d;
}

std::vector<uint8_t> hex(const char* s){
    std::vector<uint8_t> out;
    int half = -1;
    for (; *s; s++){
        const char c = *s;
        int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (v < 0) continue;
        if (half < 0) half = v;
        else {
            out.push_back(static_cast<uint8_t>(half << 4 | v));
            half = -1;
        }
    }
    return out;
}

bool same(const std::vector<uint8_t>& want, const std::vector<uint8_t>& got){
    if (want.size() != got.size()){
        printf("  sizes differ: %u, expected %u\n", static_cast<unsigned>(got.size()), static_cast<unsigned>(want.size()));
        return false;
    }
    for (size_t i = 0; i < want.size(); i++){
        if (want[i] != got[i]){
            printf("  bytes differ at %u: %02X, expected %02X\n", static_cast<unsigned>(i), got[i], want[i]);
            return false;
        }
    }
    return true;
}

Profile psj213(){
    const XteModel* m = xteModelByName("PSJ-213");
    return m ? m->profile : Profile();
}

// The generator's second picture (tools/vectors/gen-references.py, bands_250x122)
Bitmap bands(){
    Bitmap b(250, 122, Ink::White);
    for (int x = 0; x < 250; x++){
        for (int y = 0; y < 122; y++){
            if (x >= 10 && x < 120 && y >= 10 && y < 60) b.set(x, y, Ink::Black);
            else if (x >= 130 && x < 240 && y >= 20 && y < 110) b.set(x, y, Ink::Red);
            else if (y == 100) b.set(x, y, Ink::Black);
        }
    }
    return b;
}

// The generator's third picture (bands_bwry_250x122): the bands, then yellow
// 10..119 x 66..95 and a yellow row at y = 112
Bitmap bandsBwry(){
    Bitmap b = bands();
    for (int x = 0; x < 250; x++){
        for (int y = 0; y < 122; y++){
            if ((x >= 10 && x < 120 && y >= 66 && y < 96) || y == 112) b.set(x, y, Ink::Yellow);
        }
    }
    return b;
}

std::vector<uint8_t> bandsObject(){
    const Profile p = psj213();
    std::vector<uint8_t> obj;
    encode(toScanCanvas(bands(), p), p, obj);
    return obj;
}

std::vector<uint8_t> joined(const std::vector<std::vector<uint8_t>>& frames){
    std::vector<uint8_t> all;
    for (const std::vector<uint8_t>& f : frames) all.insert(all.end(), f.begin(), f.end());
    return all;
}

xte::UploadOptions fast(){
    xte::UploadOptions o;
    o.notifySettleMs = 0;
    o.replyTimeoutMs = 300;
    return o;
}

}  // namespace

TEST(xte_psj213_random_picture_matches_hass){
    const Profile p = psj213();
    const std::vector<uint8_t> in = vec("input-250x122.rgba");
    RgbaImage drawing(250, 122);
    if (in.size() == drawing.data().size()) memcpy(drawing.data().data(), in.data(), in.size());
    const RgbaImage scan = toScanCanvas(drawing, p);
    CHECK_EQ_INT(scan.width(), 122);
    CHECK_EQ_INT(scan.height(), 250);
    const std::vector<uint8_t> pixels = xte::packPixels(scan);
    CHECK(same(vec("hass-xte-psj213-pixels.bin"), pixels));
    CHECK_EQ_INT(static_cast<int>(pixels.size()), p.payloadBytes());
    std::vector<uint8_t> obj;
    CHECK(encode(scan, p.hasSecondColor(), p.format, obj));
    CHECK(same(vec("hass-xte-psj213-object.bin"), obj));
    CHECK(same(vec("hass-xte-psj213-blocks.bin"), joined(xte::blocks(obj))));
    CHECK(same(hex("585445010b2a0100003bee"), xte::start(static_cast<uint32_t>(obj.size()))));
}

TEST(xte_psj213_bands_match_hass_bitmap_path){
    const Profile p = psj213();
    const Bitmap scan = toScanCanvas(bands(), p);
    CHECK(same(vec("hass-xte-psj213-bands-pixels.bin"), xte::packPixels(scan)));
    std::vector<uint8_t> obj;
    CHECK(encode(scan, p, obj));
    CHECK(same(vec("hass-xte-psj213-bands-object.bin"), obj));
    CHECK(same(vec("hass-xte-psj213-bands-blocks.bin"), joined(xte::blocks(obj))));
    CHECK(same(hex("585445010b720100000b66"), xte::start(static_cast<uint32_t>(obj.size()))));
}

TEST(xte_psj213_four_colours_match_hass){
    const Profile p = psj213();
    const Bitmap scan = toScanCanvas(bandsBwry(), p);
    CHECK(same(vec("hass-xte-psj213-bwry-pixels.bin"), xte::packPixels(scan)));
    std::vector<uint8_t> obj;
    CHECK(encode(scan, p, obj));
    CHECK(same(vec("hass-xte-psj213-bwry-object.bin"), obj));
    CHECK(same(vec("hass-xte-psj213-bwry-blocks.bin"), joined(xte::blocks(obj))));
    CHECK(same(hex("585445010b180100001106"), xte::start(static_cast<uint32_t>(obj.size()))));

    // The RGB path codes the same pixels
    std::vector<uint8_t> fromRgb;
    CHECK(encode(toScanCanvas(toRgba(bandsBwry()), p), p.hasSecondColor(), p.format, fromRgb));
    CHECK(same(obj, fromRgb));

    // The same picture as a design in the four inks, through the send path
    Design d;
    d.width = 250;
    d.height = 122;
    d.elements.push_back(Element::makeRect(10, 10, 110, 50, Paint::Black, Paint::None));
    d.elements.push_back(Element::makeRect(0, 100, 250, 1, Paint::Black, Paint::None));
    d.elements.push_back(Element::makeRect(130, 20, 110, 90, Paint::Red, Paint::None));
    d.elements.push_back(Element::makeRect(10, 66, 110, 30, Paint::Yellow, Paint::None));
    d.elements.push_back(Element::makeRect(0, 112, 250, 1, Paint::Yellow, Paint::None));
    TagEntry entry;
    entry.name = "37391610591C";
    entry.type = "PSJ-213";
    std::vector<uint8_t> payload;
    CHECK(preparePayload(renderForProfile(d, p), p, entry, payload));
    CHECK(same(obj, payload));
}

TEST(xte_object_comes_apart){
    const std::vector<uint8_t> obj = bandsObject();
    xte::Image img;
    std::string err;
    CHECK(xte::parseObject(obj.data(), obj.size(), img, &err));
    CHECK_EQ_INT(img.width, 122);
    CHECK_EQ_INT(img.height, 250);
    CHECK_EQ_INT(img.at(0, 249), xte::White);           // the drawing's top-left corner
    CHECK_EQ_INT(img.at(25, 249 - 135), xte::Red);      // drawing (135, 25)
    CHECK_EQ_INT(img.at(15, 249 - 15), xte::Black);     // drawing (15, 15)
    std::vector<uint8_t> broken = obj;
    broken.back() ^= 1;
    CHECK(!xte::parseObject(broken.data(), broken.size(), img, &err));
    Rgb yellow = {255, 255, 0}, red = {200, 40, 40}, grey = {60, 60, 60};
    Rgb paleYellow = {255, 255, 200};
    CHECK_EQ_INT(xte::code(yellow), xte::Yellow);
    CHECK_EQ_INT(xte::code(paleYellow), xte::White);
    CHECK_EQ_INT(xte::code(red), xte::Red);
    CHECK_EQ_INT(xte::code(grey), xte::Black);
    CHECK_EQ_INT(xte::code(Ink::Yellow), xte::Yellow);
}

TEST(xte_run_length_and_halves){
    std::vector<uint8_t> d(256, 0x55);
    d.push_back(0xAA);
    d.push_back(0xAA);
    CHECK(same(hex("ff55015502aa"), xte::runLength(d.data(), d.size())));
    std::vector<uint8_t> raw(256 * 120), back;
    for (size_t i = 0; i < raw.size(); i++) raw[i] = static_cast<uint8_t>(i);
    const std::vector<uint8_t> rl = xte::runLength(raw.data(), raw.size());
    CHECK(xte::runLengthDecode(rl.data(), rl.size(), back) && back == raw);

    // hass-ble-esl: each 15000-byte half of 0xAA is 58 runs of 255 and one of 210
    std::vector<uint8_t> obj;
    CHECK(xte::imageObject(std::vector<uint8_t>(30000, 0xAA), 400, 300, obj));
    std::vector<uint8_t> half;
    for (int i = 0; i < 58; i++){
        half.push_back(0xFF);
        half.push_back(0xAA);
    }
    half.push_back(0xD2);
    half.push_back(0xAA);
    std::vector<uint8_t> both = half;
    both.insert(both.end(), half.begin(), half.end());
    CHECK(same(both, std::vector<uint8_t>(obj.begin() + 38, obj.end())));
    CHECK(same(hex("01000000110000000000000000"), std::vector<uint8_t>(obj.begin() + 12, obj.begin() + 25)));
    CHECK(same(hex("000001900000012c01000000ec"), std::vector<uint8_t>(obj.begin() + 25, obj.begin() + 38)));
    CHECK(memcmp(obj.data(), "XTEK", 4) == 0);
    CHECK_EQ_INT(xte::rowBytes(122), 31);
    CHECK_EQ_INT(psj213().payloadBytes(), 7750);
    CHECK(!xte::imageObject(std::vector<uint8_t>(7625), 122, 250, obj));
}

TEST(xte_frames){
    CHECK(same(hex("585445010b2d0100002804"), xte::start(10244)));
    CHECK(same(hex("5854450108040400"), xte::end()));
    std::vector<uint8_t> obj;
    for (int i = 0; i < 256 * 40; i++) obj.push_back(static_cast<uint8_t>(i));
    obj.insert(obj.end(), {'t', 'e', 's', 't'});
    const std::vector<std::vector<uint8_t>> b = xte::blocks(obj);
    CHECK_EQ_INT(static_cast<int>(b.size()), 9);
    std::vector<uint8_t> back;
    for (size_t i = 0; i < b.size(); i++){
        CHECK_EQ_INT(static_cast<int>(b[i].size()), i < 8 ? 1220 : 565);
        CHECK(memcmp(b[i].data(), "XTE\x02", 4) == 0);
        CHECK_EQ_INT(b[i][4] << 8 | b[i][5], static_cast<int>(b[i].size()));
        CHECK_EQ_INT(b[i][6], xte::checksum(b[i].data() + 7, b[i].size() - 7));
        CHECK_EQ_INT(b[i][7], 9);
        CHECK_EQ_INT(b[i][8], static_cast<int>(i));
        back.insert(back.end(), b[i].begin() + 9, b[i].end());
    }
    CHECK(back == obj);
    std::vector<uint8_t> raw(30000), big;
    for (size_t i = 0; i < raw.size(); i++) raw[i] = static_cast<uint8_t>(i);
    CHECK(xte::imageObject(raw, 400, 300, big));
    CHECK_EQ_INT(static_cast<int>(big.size()), 60038);
    CHECK_EQ_INT(static_cast<int>(xte::blocks(big).size()), 50);
}

TEST(xte_replies){
    std::vector<uint8_t> body;
    std::string err;
    const std::vector<uint8_t> start = xte::reply(xte::kStartReply);
    CHECK_EQ_INT(xte::replyBody(start.data(), start.size(), body, &err), 1);
    CHECK(body == xte::kStartReply);
    // The real tag pads its 16-byte notification with zeros after the length
    const std::vector<uint8_t> padded = hex("58544504 08 03 04FF 0000000000000000");
    CHECK_EQ_INT(xte::replyBody(padded.data(), padded.size(), body, &err), 1);
    CHECK(body == xte::kEndReply);
    const uint8_t other[2] = {0xFF, 0x01};
    CHECK_EQ_INT(xte::replyBody(other, 2, body, &err), 0);
    std::vector<uint8_t> bad = xte::reply(xte::kEndReply);
    bad[5] ^= 1;
    CHECK_EQ_INT(xte::replyBody(bad.data(), bad.size(), body, &err), -1);
    const uint8_t shortOne[5] = {'X', 'T', 'E', 4, 7};
    CHECK_EQ_INT(xte::replyBody(shortOne, 5, body, &err), -1);
    const uint8_t longLen[7] = {'X', 'T', 'E', 4, 0x20, 0, 0};
    CHECK_EQ_INT(xte::replyBody(longLen, 7, body, &err), -1);
}

TEST(xte_advertisements_and_names){
    struct Case {
        const char* hex;
        int         device;
        const char* firmware;
        int         battery;
    } cases[] = {
        {"fd024002009a64060102ffff1a", 154, "4.0.2", 100},
        {"fd024001009c64060102ffff1a", 156, "4.0.1", 100},
        {"fd024002008c5f060102ffff1c", 140, "4.0.2", 95},
        {"0402400300996406ff01ffff1c", 153, "4.0.3", 100},
        {"fd024103009905060102ffff1b", 153, "4.1.3", 5},
        {"FD024002008C63060102FFFF1B", 140, "4.0.2", 99},   // the user's two PSJ-213 (2026-12-23)
        {"FD024002008C64060102FFFF1C", 140, "4.0.2", 100},
    };
    for (const Case& c : cases){
        const std::vector<uint8_t> d = hex(c.hex);
        XteAdvertisement a;
        CHECK(parseXteAdvertisement(d.data(), d.size(), a));
        CHECK_EQ_INT(a.deviceNumber, c.device);
        CHECK(a.firmware == c.firmware);
        CHECK_EQ_INT(a.batteryPercent, c.battery);
        CHECK(xteModelByDevice(c.device) != nullptr);
    }
    XteAdvertisement a;
    const std::vector<uint8_t> all = hex("fd024002009964060102ffff1e");
    CHECK(parseXteAdvertisement(all.data(), all.size(), a));
    CHECK(a.recordType == 0xFD && a.hardwareRevision == 2 && a.chipType == 0 && a.txPower == 6);
    const char* rejected[] = {"ff01", "fd0240020099", "00024002009964060102ffff1e", "00000000000000000000000000"};
    for (const char* r : rejected){
        const std::vector<uint8_t> d = hex(r);
        CHECK(!parseXteAdvertisement(d.data(), d.size(), a));
    }
    uint64_t addr = 0;
    CHECK(xteAddressFromName("37391610591C", addr) && addr == 0x1C5910163937ULL);
    CHECK(xteAddressFromName("37391800b9b9", addr) && addr == 0xB9B900183937ULL);
    CHECK(xteNameFromAddress(0x37AD10193937ULL) == "37391910AD37");
    CHECK(!xteAddressFromName("NEMR92943940", addr));

    // The scan: manufacturer data 0x5258, the alternating "ff 01" does not erase it
    FoundTag t;
    const uint8_t record[] = {0x10, 0xFF, 0x58, 0x52, 0xFD, 0x02, 0x40, 0x02, 0x00, 0x8C, 0x63, 0x06, 0x01, 0x02, 0xFF, 0xFF, 0x1B,
                              0x0D, 0x09, '3', '7', '3', '9', '1', '6', '1', '0', '5', '9', '1', 'C'};
    mgmt::mergeAdvertising(record, sizeof(record), t);
    const uint8_t other[] = {0x05, 0xFF, 0x58, 0x52, 0xFF, 0x01};
    mgmt::mergeAdvertising(other, sizeof(other), t);
    CHECK(t.hasXte && t.xte.deviceNumber == 140 && t.name == "37391610591C");
    CHECK(mgmt::looksLikeTag(t));
    TagType type;
    CHECK(t.advertisedType(type) && type.text() == "PSJ-213");
    CHECK(t.batteryText() == "99 %");
}

TEST(xte_catalogue_and_types){
    const XteModel* m = xteModelByDevice(140);
    CHECK(m && strcmp(m->name, "PSJ-213") == 0);
    CHECK(xteModelByName("psj213") == m);
    CHECK(m && m->profile.width == 250 && m->profile.height == 122 && m->profile.rotationCcw == 90);
    CHECK(m && m->profile.protocol() == Protocol::Xte && m->profile.hasSecondColor());
    Profile p;
    std::string err;
    CHECK(!profileForXteDevice(97, p, nullptr, &err) && err.find("another layout") != std::string::npos);
    CHECK(!profileForXteDevice(141, p, nullptr, &err) && err.find("141") != std::string::npos);

    struct Case {
        const char* text;
        Protocol    protocol;
        int         code;
        const char* written;
    } cases[] = {
        {"PSJ-213", Protocol::Xte, 140, "PSJ-213"},
        {"psj213", Protocol::Xte, 140, "PSJ-213"},
        {"XTE 97", Protocol::Xte, 97, "XTE 97"},
        {"0033", Protocol::PickSmart, 0x0033, "0033"},
        {"0x410b", Protocol::PickSmart, 0x410B, "410B"},
    };
    for (const Case& c : cases){
        TagType t, again;
        CHECK(parseTagType(c.text, t));
        CHECK(t.protocol == c.protocol && t.code == c.code);
        CHECK(t.text() == c.written);
        CHECK(parseTagType(t.text(), again) && again == t);
    }
    const char* bad[] = {"", "PSJ-999", "XTE", "zz"};
    for (const char* b : bad){
        TagType t;
        CHECK(!parseTagType(b, t));
    }
}

TEST(xte_registry_entries){
    Registry r;
    std::string err;
    CHECK(r.parse("[37391610591C]\ntype = PSJ-213\ndescription = Poshiji 2.13\"\n", &err));
    const TagEntry* e = r.find("37391610591c");
    CHECK(e != nullptr);
    if (!e) return;
    Profile p;
    std::string origin;
    CHECK(e->profile(p, &origin, &err));
    CHECK(p.protocol() == Protocol::Xte && p.width == 250 && p.height == 122);
    CHECK(origin.find("PSJ-213") != std::string::npos);
    uint64_t a = 0;
    bool random = true;
    CHECK(e->resolveAddress(a, random) && a == 0x1C5910163937ULL && !random);
    Registry again;
    CHECK(again.parse(r.write(), &err) && again.find("37391610591C") && again.find("37391610591C")->type == "PSJ-213");
    // A hex-looking name listed as PickSmart is not read as a Poshiji address
    TagEntry pick;
    pick.name = "37391610591C";
    pick.type = "0033";
    CHECK(!pick.resolveAddress(a, random));
    TagEntry unsupported;
    unsupported.name = "X";
    unsupported.type = "XTE 106";
    CHECK(!unsupported.profile(p, nullptr, &err));
}

TEST(xte_upload_against_the_simulated_tag){
    const std::vector<uint8_t> obj = vec("hass-xte-psj213-object.bin");
    SimulatedXteTag tag;
    std::vector<int> parts;
    const UploadResult r = xte::upload(tag, obj, fast(), [&](const UploadProgress& p){ parts.push_back(p.part); });
    CHECK(r.ok);
    if (!r.ok) printf("  %s\n", r.error.c_str());
    CHECK_EQ_INT(r.partCount, 13);
    CHECK(tag.received() == obj);
    CHECK(tag.hasImage() && same(vec("hass-xte-psj213-pixels.bin"), tag.image().pixels));
    CHECK(tag.frames().front() == xte::start(static_cast<uint32_t>(obj.size())));
    CHECK(tag.frames().back() == xte::end());
    std::vector<uint8_t> blocks;
    for (size_t i = 1; i + 1 < tag.frames().size(); i++) blocks.insert(blocks.end(), tag.frames()[i].begin(), tag.frames()[i].end());
    CHECK(same(vec("hass-xte-psj213-blocks.bin"), blocks));
    size_t longest = 0;
    for (const WrittenPacket& w : tag.written()) longest = w.data.size() > longest ? w.data.size() : longest;
    CHECK_EQ_INT(static_cast<int>(longest), 244);
    CHECK_EQ_INT(static_cast<int>(parts.size()), 13);
    CHECK(uploadFor(Protocol::Xte, tag, obj, UploadOptions(), fast()).ok);
}

TEST(xte_upload_failures){
    const std::vector<uint8_t> obj = bandsObject();
    {
        SimulatedXteTagOptions o;
        o.maxWriteSize = 20;
        SimulatedXteTag tag(o);
        CHECK(xte::upload(tag, obj, fast()).ok);
    }
    {
        SimulatedXteTagOptions o;
        o.maxWriteSize = 19;
        SimulatedXteTag tag(o);
        CHECK(!xte::upload(tag, obj, fast()).ok && tag.written().empty());
    }
    {
        SimulatedXteTagOptions o;
        o.noise = true;
        SimulatedXteTag tag(o);
        CHECK(xte::upload(tag, obj, fast()).ok);
    }
    {
        SimulatedXteTagOptions o;
        o.loseBlock = 1;
        SimulatedXteTag tag(o);
        const UploadResult r = xte::upload(tag, obj, fast());
        CHECK(!r.ok && r.error.find("04 01") != std::string::npos);
        CHECK(tag.problem().find("blocks missing") != std::string::npos && !tag.hasImage());
    }
    {
        SimulatedXteTagOptions o;
        o.startReplyBody = {0x01, 0x00};
        SimulatedXteTag tag(o);
        const UploadResult r = xte::upload(tag, obj, fast());
        CHECK(!r.ok && r.error.find("01 00") != std::string::npos && tag.frames().size() == 1);
    }
    {
        SimulatedXteTagOptions o;
        o.silent = true;
        SimulatedXteTag tag(o);
        const UploadResult r = xte::upload(tag, obj, fast());
        CHECK(!r.ok && r.error.find("start command") != std::string::npos);
    }
    {
        SimulatedXteTag tag;
        xte::UploadOptions slow = xte::UploadOptions::slow();
        slow.notifySettleMs = 0;
        slow.replyTimeoutMs = 300;
        CHECK(xte::upload(tag, obj, slow).ok);
        size_t longest = 0;
        for (const WrittenPacket& w : tag.written()) longest = w.data.size() > longest ? w.data.size() : longest;
        CHECK_EQ_INT(static_cast<int>(longest), 182);
    }
}

TEST(xte_gatt_discovery_and_upload){
    SimulatedXteTag tag;
    SimGattServer server(tag, Protocol::Xte);
    GattClient client(server, LogFn(), Protocol::Xte);
    std::string err;
    CHECK(client.open(&err));
    if (!err.empty()) printf("  %s\n", err.c_str());
    CHECK_EQ_INT(client.handles().command, 0x0012);
    CHECK_EQ_INT(client.handles().notify, 0x0014);
    CHECK_EQ_INT(client.handles().cccd, 0x0015);
    CHECK(server.notificationsOn());
    const std::vector<uint8_t> obj = bandsObject();
    const UploadResult r = xte::upload(client, obj, fast());
    CHECK(r.ok);
    if (!r.ok) printf("  %s\n", r.error.c_str());
    CHECK(tag.received() == obj);
    // Written without response, as hass-ble-esl does; only the CCCD write is a request
    CHECK_EQ_INT(server.writeRequests(), 1);
    CHECK(server.writeCommands() > 10);

    // A PickSmart client finds no FEF0 on a Poshiji tag, and the other way round
    SimulatedXteTag tag2;
    SimGattServer server2(tag2, Protocol::Xte);
    GattClient wrong(server2);
    CHECK(!wrong.open(&err) && err.find("FEF0") != std::string::npos);
    SimulatedTag pick;
    SimGattServer server3(pick);
    GattClient wrong2(server3, LogFn(), Protocol::Xte);
    CHECK(!wrong2.open(&err) && err.find("XTE service") != std::string::npos);
}

TEST(xte_send_through_simulated_ble){
    SimBle ble;
    TagEntry tag;
    tag.name = "37391610591C";
    tag.type = "PSJ-213";
    FoundTag f;
    f.name = tag.name;
    tag.resolveAddress(f.address, f.randomAddress);
    ble.tags.push_back(f);
    Design d;
    CHECK(loadDesignFile(check::root() + "/templates/status.eptag", d));
    Values v;
    v["percent"] = "47";
    SendOptions so;
    so.xteUpload = fast();
    int blocks = 0;
    const SendResult r = sendDesign(ble, tag, d, v, so, [&](const SendProgress& sp){
        if (sp.phase == SendPhase::Uploading && sp.partCount > 0) blocks = sp.partCount;
    });
    CHECK(r.ok);
    if (!r.ok) printf("  %s\n", r.error.c_str());
    CHECK(r.profile.protocol() == Protocol::Xte);
    CHECK(ble.lastProtocol == Protocol::Xte);
    CHECK_EQ_INT(static_cast<int>(ble.lastReceived.size()), static_cast<int>(r.payloadBytes));
    xte::Image img;
    CHECK(xte::parseObject(ble.lastReceived.data(), ble.lastReceived.size(), img));
    CHECK(img.width == 122 && img.height == 250);
    CHECK(blocks >= 1);
}
