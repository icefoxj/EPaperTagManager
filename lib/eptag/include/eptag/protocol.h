#pragma once

// The upload conversation with a tag (docs/design.md §3): 01 -> 02 size -> 03
// -> the parts the tag asks for -> 05 08. Blocking, over a Transport; run it
// in a thread of its own in an interactive program.

#include <stdint.h>

#include <functional>
#include <string>
#include <vector>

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

// The link to one tag: the command characteristic (FEF1, with notifications)
// and the image characteristic (FEF2). Implementations: the Linux ATT client,
// the simulated tag, and any other BLE stack (an ESP32's NimBLE, for one).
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

}  // namespace eptag
