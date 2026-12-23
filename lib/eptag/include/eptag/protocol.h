#pragma once

// The upload conversation with a tag (docs/design.md §3): PickSmart, 01 -> 02
// size -> 03 -> the parts the tag asks for -> 05 08; Poshiji (XTE, §3.2), the
// start command -> the object's blocks -> the end command. Blocking, over a
// Transport; run it in a thread of its own in an interactive program.

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

#include "profile.h"

namespace eptag {

namespace packets {
std::vector<uint8_t> start();                    // 01
std::vector<uint8_t> size(uint32_t payloadBytes);  // 02 + uint32 LE + 00 00 00
std::vector<uint8_t> imageStart();               // 03
int                  partCount(int payloadBytes, int partSize);
// index (uint32 LE) + up to partSize bytes; empty when the part does not exist
std::vector<uint8_t> part(int index, const std::vector<uint8_t>& payload, int partSize);
std::string          hex(const uint8_t* data, size_t n);
inline std::string   hex(const std::vector<uint8_t>& d){ return hex(d.data(), d.size()); }
}  // namespace packets

// A notification of the command characteristic, read
struct Reply {
    enum class Kind : uint8_t { Start, Size, PartRequest, Done, Error, Unknown };
    Kind kind = Kind::Unknown;
    int  value = 0;   // Start: message size; Size: status; PartRequest: part; Error: code
    std::string describe() const;
};
Reply parseReply(const uint8_t* data, size_t n);

// The link to one tag. PickSmart: the command characteristic (FEF1, with
// notifications) and the image characteristic (FEF2). Poshiji (XTE): every
// frame goes through writeCommand to the write characteristic (...0001,
// without response), the replies come from the notify characteristic
// (...0002). Implementations: the Linux ATT client, the simulated tags, and
// any other BLE stack (an ESP32's NimBLE, for one).
class Transport {
public:
    virtual ~Transport() {}
    // Bytes one write can carry (MTU - 3), or -1 when not known
    virtual int  maxWriteSize() const { return -1; }
    virtual bool writeCommand(const uint8_t* data, size_t n, std::string* err) = 0;
    virtual bool writeImage(const uint8_t* data, size_t n, std::string* err) = 0;
    // The next notification: its length (> 0), 0 on timeout, < 0 when the
    // link failed (err says why)
    virtual int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) = 0;
    virtual void discardPending() = 0;
    // Time, so that the protocol needs no OS: the defaults do not wait
    virtual void     sleepMs(int ms){ (void)ms; }
    virtual uint32_t nowMs(){ return 0; }
};

// Timing and limits; the defaults come from hass-ble-esl (const.py)
struct UploadOptions {
    int notifySettleMs = 200;        // after enabling notifications, before the first 01
    int startProbeTimeoutMs = 400;   // wait for each 01's answer
    int startProbeAttempts = 3;      // the tag may ignore the first 01
    int replyTimeoutMs = 10000;      // any other answer
    int maxSamePartRequests = 6;     // give up at this many requests in a row for one part
    int resendBackoffMs = 50;        // the n-th request in a row waits backoff x (n - 1)
    int expectedPartSize = 240;      // every source saw this; another value logs a warning
};

struct UploadProgress {
    int  part = 0;
    int  partCount = 0;
    bool resend = false;
};

struct UploadResult {
    bool        ok = false;
    std::string error;
    int         partCount = 0;
    int         partSize = 0;
    int         sends = 0;
    int         resends = 0;
    uint32_t    elapsedMs = 0;
};

using ProgressFn = std::function<void(const UploadProgress&)>;
using LogFn = std::function<void(const std::string&)>;

UploadResult upload(Transport& transport, const std::vector<uint8_t>& payload,
                    const UploadOptions& options = UploadOptions(), const ProgressFn& progress = ProgressFn(),
                    const LogFn& log = LogFn());

// ---------------------------------------------------------------- Poshiji (XTE)
// hass-ble-esl's xte/wire.py, const.py and writer.py (docs/design.md §3.2)
namespace xte {

// The 128-bit UUIDs in the order they travel (little-endian)
extern const uint8_t kServiceUuid[16];   // 00002760-08c2-11e1-9073-0e8ac72e1001
extern const uint8_t kWriteUuid[16];     // ...0001: commands and blocks, written without response
extern const uint8_t kNotifyUuid[16];    // ...0002: the replies
constexpr int     kBlockDataSize = 1211;  // a 1220-byte block less its 9-byte header
constexpr int     kMaxCommandPayload = 249;
constexpr uint8_t kCommandStart = 0x01, kCommandEnd = 0x04;

uint8_t checksum(const uint8_t* d, size_t n);   // the low byte of the sum
// XTE 01, the frame length (one byte), the payload's checksum, the payload
std::vector<uint8_t> command(const std::vector<uint8_t>& payload);
std::vector<uint8_t> start(uint32_t objectLength);   // 01 + the length (uint32 BE)
std::vector<uint8_t> end();                          // 04 00
int blockCount(size_t objectLength);
// XTE 02, the frame length (uint16 BE), the checksum, then the block count,
// its number and up to 1211 bytes of the object; empty when it needs more
// than 255 blocks
std::vector<std::vector<uint8_t>> blocks(const std::vector<uint8_t>& obj);
// A reply as the tag sends it: XTE 04, length, checksum, body
std::vector<uint8_t> reply(const std::vector<uint8_t>& body);
// 1 and the body for an XTE 04 reply, 0 for any other notification (ignored),
// -1 for a malformed reply (err says why)
int replyBody(const uint8_t* frame, size_t n, std::vector<uint8_t>& body, std::string* err);
extern const std::vector<uint8_t> kStartReply;   // 01 ff bd
extern const std::vector<uint8_t> kEndReply;     // 04 ff

struct UploadOptions {
    int notifySettleMs = 500;   // some adapters drop a write right after the CCCD write
    int replyTimeoutMs = 5000;  // each command's reply
    int maxChunk = 244;         // the longest write; the link may lower it
    int minChunk = 20;          // a link that writes less is refused
    int chunkGapMs = 0;         // between the writes of one frame
    // Smaller writes, 30 ms apart: hass-ble-esl's settings after a failed attempt
    static UploadOptions slow(){
        UploadOptions o;
        o.maxChunk = 182;
        o.chunkGapMs = 30;
        return o;
    }
};

// The start command (answered 01 ff bd), the blocks (not answered), the end
// command (answered 04 ff once the tag has the picture)
UploadResult upload(Transport& transport, const std::vector<uint8_t>& object, const UploadOptions& options = UploadOptions(),
                    const ProgressFn& progress = ProgressFn(), const LogFn& log = LogFn());

}  // namespace xte

// The upload for the profile's protocol
UploadResult uploadFor(Protocol protocol, Transport& transport, const std::vector<uint8_t>& payload,
                       const UploadOptions& pickSmart = UploadOptions(), const xte::UploadOptions& poshiji = xte::UploadOptions(),
                       const ProgressFn& progress = ProgressFn(), const LogFn& log = LogFn());

}  // namespace eptag
