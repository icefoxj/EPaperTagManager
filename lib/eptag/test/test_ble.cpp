// The Bluetooth side without a radio: the GATT client against the simulated
// GATT server (discovery, MTU, notifications, write types, the peer's own
// requests), the whole send() path, and the management API packets.

#include <string.h>

#include <algorithm>

#include "att.h"
#include "att_sim.h"
#include "check.h"
#include "eptag/eptag.h"
#include "mgmt.h"

using namespace eptag;

namespace {

UploadOptions fast(){
    UploadOptions o;
    o.notifySettleMs = 0;
    o.startProbeTimeoutMs = 50;
    o.replyTimeoutMs = 300;
    o.resendBackoffMs = 0;
    return o;
}

std::vector<uint8_t> payloadOf(size_t n){
    std::vector<uint8_t> d(n);
    for (size_t i = 0; i < n; i++) d[i] = static_cast<uint8_t>(i * 7 + 3);
    return d;
}

}  // namespace

TEST(gatt_discovery_and_upload){
    SimulatedTag tag;
    SimGattServer server(tag);
    GattClient client(server);
    std::string err;
    CHECK(client.open(&err));
    CHECK_EQ_INT(client.mtu(), 247);
    CHECK_EQ_INT(client.maxWriteSize(), 244);
    CHECK_EQ_INT(client.handles().serviceUuid, 0xFEF0);
    CHECK_EQ_INT(client.handles().command, 0x0012);
    CHECK_EQ_INT(client.handles().image, 0x0015);
    CHECK_EQ_INT(client.handles().cccd, 0x0013);
    CHECK(server.notificationsOn());
    const std::vector<uint8_t> payload = payloadOf(9472);
    const UploadResult r = upload(client, payload, fast());
    CHECK(r.ok);
    if (!r.ok) printf("  %s\n", r.error.c_str());
    CHECK(tag.received() == payload);
    CHECK_EQ_INT(r.partCount, 40);
    // FEF1 has "write": commands with response; FEF2 only "write without"
    CHECK(server.writeRequests() >= 4);    // CCCD + 01 + 02 + 03
    CHECK_EQ_INT(server.writeCommands(), 40);
}

TEST(gatt_128_bit_uuids_and_late_responses){
    SimGattOptions o;
    o.uuid128 = true;
    o.notifyBeforeWriteRsp = true;   // the notification overtakes the write response
    o.askMtuFirst = true;            // and the tag asks for its own MTU first
    o.serviceUuid = 0xFDF0;
    SimulatedTag tag;
    SimGattServer server(tag, o);
    GattClient client(server);
    std::string err;
    CHECK(client.open(&err));
    if (!err.empty()) printf("  %s\n", err.c_str());
    CHECK_EQ_INT(client.handles().serviceUuid, 0xFDF0);
    CHECK_EQ_INT(server.answeredRequests(), 1);
    const std::vector<uint8_t> payload = payloadOf(1000);
    CHECK(upload(client, payload, fast()).ok);
    CHECK(tag.received() == payload);
}

TEST(gatt_write_types_follow_the_properties){
    SimGattOptions o;
    o.commandProps = att::PropWriteNoRsp | att::PropNotify;   // no "write": commands without response
    o.imageProps = att::PropWrite;                             // the image with response
    SimulatedTag tag;
    SimGattServer server(tag, o);
    GattClient client(server);
    CHECK(client.open(nullptr));
    CHECK(upload(client, payloadOf(500), fast()).ok);
    CHECK_EQ_INT(server.writeCommands(), 3);    // 01, 02, 03
    CHECK_EQ_INT(server.writeRequests(), 1 + 3);   // CCCD + 3 parts
}

TEST(gatt_small_mtu_is_a_clear_error){
    SimGattOptions o;
    o.serverMtu = 23;
    SimulatedTag tag;
    SimGattServer server(tag, o);
    GattClient client(server);
    CHECK(client.open(nullptr));
    CHECK_EQ_INT(client.mtu(), 23);
    const UploadResult r = upload(client, payloadOf(9472), fast());
    CHECK(!r.ok);
    CHECK(r.error.find("MTU of at least 247") != std::string::npos);
}

TEST(gatt_missing_service_and_silence){
    SimGattOptions o;
    o.serviceUuid = 0x1234;
    SimulatedTag tag;
    SimGattServer server(tag, o);
    GattClient client(server);
    std::string err;
    CHECK(!client.open(&err));
    CHECK(err.find("FEF0") != std::string::npos);

    // A server that never answers: the request times out (virtual time)
    class Mute : public AttLink {
    public:
        bool send(const uint8_t*, size_t, std::string*) override { return true; }
        int receive(std::vector<uint8_t>&, int t, std::string*) override {
            now += static_cast<uint32_t>(t);
            return 0;
        }
        void     sleepMs(int ms) override { now += static_cast<uint32_t>(ms); }
        uint32_t nowMs() override { return now; }
        uint32_t now = 0;
    } mute;
    GattClient silent(mute);
    CHECK(!silent.open(&err));
    CHECK(err.find("did not answer") != std::string::npos);
}

TEST(send_through_simulated_ble){
    SimBle ble;
    const Registry reg = Registry::defaults();
    const TagEntry& tagB = *reg.find("NEMR92129491");
    FoundTag f;
    f.name = tagB.name;
    tagB.resolveAddress(f.address, f.randomAddress);
    ble.tags.push_back(f);
    Profile p;
    CHECK(tagB.profile(p));
    Design d;
    CHECK(loadDesignFile(check::root() + "/templates/status.eptag", d));
    Values v;
    v["percent"] = "80";
    std::vector<SendPhase> phases;
    SendOptions so;
    so.upload = fast();
    const SendResult r = sendDesign(ble, tagB, d, v, so, [&](const SendProgress& sp){
        if (phases.empty() || phases.back() != sp.phase) phases.push_back(sp.phase);
    });
    CHECK(r.ok);
    if (!r.ok) printf("  %s\n", r.error.c_str());
    CHECK(r.linkClosed);
    CHECK_EQ_INT(ble.connects, 1);
    CHECK_EQ_INT(ble.closes, 1);
    std::vector<uint8_t> payload;
    CHECK(preparePayload(renderForProfile(d, p, v), p, tagB, payload));
    CHECK(ble.lastReceived == payload);
    CHECK_EQ_INT(payload.size(), p.payloadBytes());
    const SendPhase want[] = {SendPhase::Preparing, SendPhase::Scanning, SendPhase::Connecting, SendPhase::Uploading,
                              SendPhase::Closing, SendPhase::Done};
    CHECK(phases.size() == 6 && std::equal(phases.begin(), phases.end(), want));

    // A tag that is not there
    SimBle empty;
    const SendResult missing = send(empty, tagB, renderForProfile(d, p, v), so);
    CHECK(!missing.ok && missing.error.find("not seen") != std::string::npos);
    // A drawing of the wrong size
    const SendResult wrong = send(ble, tagB, Bitmap(10, 10), so);
    CHECK(!wrong.ok && wrong.error.find("10x10") != std::string::npos);
}

TEST(prepare_payload_fixes){
    const Registry reg = Registry::defaults();
    TagEntry a = *reg.find("NEMR92943940");
    Profile p;
    CHECK(a.profile(p));
    Bitmap drawing(296, 128, Ink::White);
    drawing.set(0, 0, Ink::Black);
    std::vector<uint8_t> plain, inverted, shifted;
    CHECK(preparePayload(drawing, p, a, plain));
    a.invert = true;
    CHECK(preparePayload(drawing, p, a, inverted));
    std::vector<uint8_t> expect;
    CHECK(encode(toScanCanvas(rotateCcw(drawing, 180), p), p, expect));
    CHECK(inverted == expect && inverted != plain);
    a.invert = false;
    a.shift = 3;
    CHECK(preparePayload(drawing, p, a, shifted));
    CHECK(encode(toScanCanvas(shift(drawing, 0, 3, Ink::White), p), p, expect));
    CHECK(shifted == expect);
}

TEST(mgmt_packets){
    const std::vector<uint8_t> start = mgmt::command(mgmt::StartDiscovery, 0, {mgmt::DiscoveryLe});
    CHECK(start == std::vector<uint8_t>({0x23, 0x00, 0x00, 0x00, 0x01, 0x00, 0x06}));
    const std::vector<uint8_t> list = mgmt::command(mgmt::ReadIndexList, mgmt::NoIndex);
    CHECK(list == std::vector<uint8_t>({0x03, 0x00, 0xFF, 0xFF, 0x00, 0x00}));
    CHECK(mgmt::addressParam(0xFFFF92943940ULL, mgmt::AddrLeRandom) ==
          std::vector<uint8_t>({0x40, 0x39, 0x94, 0x92, 0xFF, 0xFF, 0x02}));

    // Command Complete for Read Index List: two controllers
    const uint8_t cc[] = {0x01, 0x00, 0xFF, 0xFF, 0x09, 0x00, 0x03, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00};
    mgmt::Event ev;
    CHECK(mgmt::parseEvent(cc, sizeof(cc), ev));
    uint16_t op = 0;
    uint8_t status = 0xFF;
    std::vector<uint8_t> rest;
    CHECK(mgmt::parseReply(ev, op, status, &rest) && op == mgmt::ReadIndexList && status == 0);
    std::vector<uint16_t> idx;
    CHECK(mgmt::parseIndexList(rest, idx) && idx.size() == 2 && idx[0] == 0 && idx[1] == 1);
    CHECK(!mgmt::parseEvent(cc, 8, ev));   // truncated

    // Get Connections: one LE random link
    const std::vector<uint8_t> conns = {0x01, 0x00, 0x40, 0x39, 0x94, 0x92, 0xFF, 0xFF, 0x02};
    std::vector<mgmt::Connection> cs;
    CHECK(mgmt::parseConnections(conns, cs) && cs.size() == 1 && cs[0].address == 0xFFFF92943940ULL && cs[0].type == 2);

    // Read Info: address, version, manufacturer, supported, current (powered)
    std::vector<uint8_t> info = {0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x09, 0x02, 0x00, 0xFF, 0xFF, 0x00, 0x00,
                                 0x81, 0x00, 0x00, 0x00};
    info.resize(280, 0);
    uint64_t own = 0;
    uint32_t settings = 0;
    CHECK(mgmt::parseInfo(info, own, settings) && own == 0x060504030201ULL && (settings & mgmt::SettingPowered));
    CHECK(mgmt::statusName(0x12).find("rfkill") != std::string::npos);
}

TEST(mgmt_device_found_and_advertising){
    // Device Found: FF:FF:92:94:39:40 LE random, -60 dBm, flags 0, EIR with
    // flags, the manufacturer data 0x5053 and (in a second event) the name
    const uint8_t adv[] = {0x02, 0x01, 0x06,                                     // flags
                           0x08, 0xFF, 0x53, 0x50, 0x33, 0x1E, 0x01, 0x02, 0x00,   // manufacturer data
                           0x03, 0x03, 0xF0, 0xFE};                             // 16-bit UUIDs: FEF0
    std::vector<uint8_t> p = {0x40, 0x39, 0x94, 0x92, 0xFF, 0xFF, 0x02, static_cast<uint8_t>(-60), 0, 0, 0, 0,
                              sizeof(adv), 0};
    p.insert(p.end(), adv, adv + sizeof(adv));
    mgmt::DeviceFoundEvent df;
    CHECK(mgmt::parseDeviceFound(p, df));
    CHECK(df.address == 0xFFFF92943940ULL && df.addressType == mgmt::AddrLeRandom && df.rssi == -60);
    FoundTag t;
    mgmt::mergeAdvertising(df.eir.data(), df.eir.size(), t);
    CHECK(t.hasAdvert && t.advert.typeCode == 0x0033 && t.hasService && t.name.empty());
    CHECK(mgmt::looksLikeTag(t));
    const uint8_t scanRsp[] = {0x0D, 0x09, 'N', 'E', 'M', 'R', '9', '2', '9', '4', '3', '9', '4', '0'};
    mgmt::mergeAdvertising(scanRsp, sizeof(scanRsp), t);
    CHECK(t.name == "NEMR92943940" && t.hasAdvert);   // merged, not replaced
    // Truncated or padded data never reads past the end
    const uint8_t bad[] = {0x05, 0x09, 'A', 'B'};
    FoundTag u;
    mgmt::mergeAdvertising(bad, sizeof(bad), u);
    CHECK(u.name.empty());
    const uint8_t padded[] = {0x03, 0x08, 'X', 'Y', 0x00, 0x00};
    mgmt::mergeAdvertising(padded, sizeof(padded), u);
    CHECK(u.name == "XY" && !mgmt::looksLikeTag(u));
    p[12] = 200;   // an EIR length beyond the event
    CHECK(!mgmt::parseDeviceFound(p, df));
}

TEST(att_helpers){
    const uint8_t s16[2] = {0xF1, 0xFE};
    uint16_t u = 0;
    CHECK(att::uuid16(s16, 2, u) && u == 0xFEF1);
    const uint8_t s128[16] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00, 0xF2, 0xFE, 0, 0};
    CHECK(att::uuid16(s128, 16, u) && u == 0xFEF2);
    uint8_t other[16];
    memcpy(other, s128, 16);
    other[0] = 0;
    CHECK(!att::uuid16(other, 16, u));
    CHECK(att::errorName(0x0A).find("attribute not found") != std::string::npos);
}
