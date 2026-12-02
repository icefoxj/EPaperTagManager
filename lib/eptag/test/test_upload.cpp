// The upload protocol against the simulated tag: the C# ImageUploaderTests
// scenarios, so both libraries behave alike.

#include <string.h>

#include <algorithm>

#include "check.h"
#include "eptag/eptag.h"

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
    uint32_t x = 42;
    for (size_t i = 0; i < n; i++){
        x = x * 1103515245u + 12345u;
        d[i] = static_cast<uint8_t>(x >> 16);
    }
    return d;
}

bool contains(const std::string& s, const char* what){ return s.find(what) != std::string::npos; }

}  // namespace

TEST(upload_tag_a_image_in_40_parts){
    SimulatedTag tag;
    const std::vector<uint8_t> payload = payloadOf(9472);
    int progressCalls = 0;
    const UploadResult r = upload(tag, payload, fast(), [&](const UploadProgress&){ progressCalls++; });
    CHECK(r.ok);
    CHECK_EQ_INT(r.partCount, 40);
    CHECK_EQ_INT(r.partSize, 240);
    CHECK_EQ_INT(r.resends, 0);
    CHECK_EQ_INT(progressCalls, 40);
    CHECK(tag.received() == payload);
    CHECK_EQ_INT(tag.partLengths().back(), 112);
    const std::vector<WrittenPacket>& w = tag.written();
    CHECK(w[0].data == std::vector<uint8_t>({0x01}));
    CHECK(w[1].data == std::vector<uint8_t>({0x02, 0x00, 0x25, 0x00, 0x00, 0x00, 0x00, 0x00}));
    CHECK(w[2].data == std::vector<uint8_t>({0x03}));
    bool allImage = true;
    for (size_t i = 3; i < w.size(); i++) allImage = allImage && !strcmp(w[i].target, "FEF2");
    CHECK(allImage);
    CHECK(std::vector<uint8_t>(w.back().data.begin(), w.back().data.begin() + 4) ==
          std::vector<uint8_t>({0x27, 0x00, 0x00, 0x00}));
}

TEST(upload_repeats_an_ignored_start){
    SimulatedTagOptions o;
    o.dropFirstStart = true;
    SimulatedTag tag(o);
    const std::vector<uint8_t> payload = payloadOf(1000);
    CHECK(upload(tag, payload, fast()).ok);
    int starts = 0;
    for (const WrittenPacket& p : tag.written()) starts += p.data.size() == 1 && p.data[0] == 0x01;
    CHECK_EQ_INT(starts, 2);
    CHECK(tag.received() == payload);
}

TEST(upload_resends_a_part_asked_again){
    SimulatedTagOptions o;
    o.repeatPart = 5;
    SimulatedTag tag(o);
    const std::vector<uint8_t> payload = payloadOf(9472);
    const UploadResult r = upload(tag, payload, fast());
    CHECK(r.ok);
    CHECK_EQ_INT(r.resends, 1);
    CHECK_EQ_INT(r.sends, 41);
    CHECK(tag.received() == payload);
}

TEST(upload_gives_up_on_a_part_asked_too_often){
    SimulatedTagOptions o;
    o.repeatPart = 5;
    o.repeatCount = 10;
    SimulatedTag tag(o);
    const UploadResult r = upload(tag, payloadOf(9472), fast());
    CHECK(!r.ok);
    CHECK(contains(r.error, "part 5"));
}

TEST(upload_reports_the_tags_error_code){
    SimulatedTagOptions o;
    o.errorAtPart = 3;
    o.errorCode = 0x07;
    SimulatedTag tag(o);
    const UploadResult r = upload(tag, payloadOf(9472), fast());
    CHECK(!r.ok);
    CHECK(contains(r.error, "05 07"));
}

TEST(upload_reports_a_silent_tag){
    SimulatedTagOptions o;
    o.silent = true;
    SimulatedTag tag(o);
    const UploadResult r = upload(tag, payloadOf(100), fast());
    CHECK(!r.ok);
    CHECK(contains(r.error, "command 01"));
    CHECK_EQ_INT(tag.written().size(), 3);
}

TEST(upload_rejects_an_early_done){
    SimulatedTagOptions o;
    o.doneAfterPart = 10;
    SimulatedTag tag(o);
    const UploadResult r = upload(tag, payloadOf(9472), fast());
    CHECK(!r.ok);
    CHECK(contains(r.error, "05 08"));
}

TEST(upload_rejects_a_small_mtu){
    SimulatedTagOptions o;
    o.maxWriteSize = 100;
    SimulatedTag tag(o);
    const UploadResult r = upload(tag, payloadOf(9472), fast());
    CHECK(!r.ok);
    CHECK(contains(r.error, "MTU"));
}

TEST(protocol_replies_and_parts){
    const uint8_t start[] = {0x01, 0xF4, 0x00}, size[] = {0x02, 0x00}, part[] = {0x05, 0x00, 0x27, 0x00, 0x00, 0x00},
                  done[] = {0x05, 0x08}, error[] = {0x05, 0x03}, shortPart[] = {0x05, 0x00, 0x01}, odd[] = {0x7F};
    Reply r = parseReply(start, 3);
    CHECK(r.kind == Reply::Kind::Start && r.value == 244);
    r = parseReply(size, 2);
    CHECK(r.kind == Reply::Kind::Size && r.value == 0);
    r = parseReply(part, 6);
    CHECK(r.kind == Reply::Kind::PartRequest && r.value == 39);
    CHECK(parseReply(done, 2).kind == Reply::Kind::Done);
    r = parseReply(error, 2);
    CHECK(r.kind == Reply::Kind::Error && r.value == 3);
    CHECK(parseReply(shortPart, 3).kind == Reply::Kind::Unknown);
    CHECK(parseReply(odd, 1).kind == Reply::Kind::Unknown);

    const std::vector<uint8_t> payload = payloadOf(500);
    const std::vector<uint8_t> last = packets::part(2, payload, 240);
    CHECK_EQ_INT(last.size(), 24);
    CHECK(last[0] == 2 && last[1] == 0 && last[2] == 0 && last[3] == 0);
    CHECK(std::equal(payload.begin() + 480, payload.end(), last.begin() + 4));
    CHECK(packets::part(3, payload, 240).empty());
}
