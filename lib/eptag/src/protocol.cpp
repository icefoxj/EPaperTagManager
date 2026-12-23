#include "eptag/protocol.h"

#include <stdio.h>

namespace eptag {

// ---------------------------------------------------------------- packets

namespace packets {

std::vector<uint8_t> start(){ return {0x01}; }

std::vector<uint8_t> size(uint32_t payloadBytes){
    // 8 bytes as atc1441 and hass-ble-esl (a 6th byte of 01 would mean real
    // QuickLZ in hass-ble-esl, which is not used)
    return {0x02, static_cast<uint8_t>(payloadBytes), static_cast<uint8_t>(payloadBytes >> 8),
            static_cast<uint8_t>(payloadBytes >> 16), static_cast<uint8_t>(payloadBytes >> 24), 0, 0, 0};
}

std::vector<uint8_t> imageStart(){ return {0x03}; }

int partCount(int payloadBytes, int partSize){
    return partSize > 0 ? (payloadBytes + partSize - 1) / partSize : 0;
}

std::vector<uint8_t> part(int index, const std::vector<uint8_t>& payload, int partSize){
    const long offset = static_cast<long>(index) * partSize;
    if (index < 0 || partSize <= 0 || offset >= static_cast<long>(payload.size())) return {};
    const size_t length = payload.size() - offset < static_cast<size_t>(partSize) ? payload.size() - offset
                                                                                  : static_cast<size_t>(partSize);
    std::vector<uint8_t> p(4 + length);
    p[0] = static_cast<uint8_t>(index);
    p[1] = static_cast<uint8_t>(index >> 8);
    p[2] = static_cast<uint8_t>(index >> 16);
    p[3] = static_cast<uint8_t>(index >> 24);
    for (size_t i = 0; i < length; i++) p[4 + i] = payload[offset + i];
    return p;
}

std::string hex(const uint8_t* data, size_t n){
    std::string s;
    char b[4];
    for (size_t i = 0; i < n; i++){
        snprintf(b, sizeof(b), i ? " %02X" : "%02X", data[i]);
        s += b;
    }
    return s;
}

}  // namespace packets

// ---------------------------------------------------------------- replies

Reply parseReply(const uint8_t* d, size_t n){
    Reply r;
    if (n >= 3 && d[0] == 0x01){
        r.kind = Reply::Kind::Start;
        r.value = d[1] | d[2] << 8;
    } else if (n >= 2 && d[0] == 0x02){
        r.kind = Reply::Kind::Size;
        r.value = d[1];
    } else if (n >= 6 && d[0] == 0x05 && d[1] == 0x00){
        r.kind = Reply::Kind::PartRequest;
        r.value = static_cast<int>(d[2] | d[3] << 8 | d[4] << 16 | static_cast<uint32_t>(d[5]) << 24);
    } else if (n >= 2 && d[0] == 0x05 && d[1] == 0x08){
        r.kind = Reply::Kind::Done;
    } else if (n >= 2 && d[0] == 0x05 && d[1] != 0x00){
        r.kind = Reply::Kind::Error;
        r.value = d[1];
    }
    return r;
}

std::string Reply::describe() const {
    char s[64];
    switch (kind){
        case Kind::Start: snprintf(s, sizeof(s), "01 (message size %d)", value); break;
        case Kind::Size: snprintf(s, sizeof(s), "02 %02X", value); break;
        case Kind::PartRequest: snprintf(s, sizeof(s), "05 00 (part %d)", value); break;
        case Kind::Done: snprintf(s, sizeof(s), "05 08 (done)"); break;
        case Kind::Error: snprintf(s, sizeof(s), "05 %02X (error)", value); break;
        default: snprintf(s, sizeof(s), "an unknown answer"); break;
    }
    return s;
}

// ---------------------------------------------------------------- upload

namespace {

class Uploader {
public:
    Uploader(Transport& t, const UploadOptions& o, const ProgressFn& p, const LogFn& l): t_(t), o_(o), progress_(p), log_(l) {}

    UploadResult run(const std::vector<uint8_t>& payload){
        UploadResult r;
        const uint32_t t0 = t_.nowMs();
        if (payload.empty()){
            r.error = "there is nothing to send";
            return r;
        }
        // Give the tag time after the notifications were enabled (hass-ble-esl NOTIFY_SETTLE_S)
        t_.sleepMs(o_.notifySettleMs);

        int messageSize = 0;
        if (!startProbe(messageSize, r.error)) return r;
        const int partSize = messageSize - 4;
        char s[200];
        if (partSize <= 0){
            snprintf(s, sizeof(s), "the tag announced messages of %d bytes, which makes no sense", messageSize);
            r.error = s;
            return r;
        }
        if (partSize != o_.expectedPartSize){
            snprintf(s, sizeof(s), "warning: the tag asked for parts of %d bytes (the sources say %d)", partSize,
                     o_.expectedPartSize);
            log(s);
        }
        const int maxWrite = t_.maxWriteSize();
        if (maxWrite >= 0 && maxWrite < messageSize){
            snprintf(s, sizeof(s),
                     "this link writes only %d bytes at a time (MTU %d), but each part has %d bytes: an MTU of at "
                     "least %d is needed",
                     maxWrite, maxWrite + 3, messageSize, messageSize + 3);
            r.error = s;
            return r;
        }

        if (!command(packets::size(static_cast<uint32_t>(payload.size())), r.error)) return r;
        Reply rep;
        if (!expect(rep, true, r.error)) return r;
        if (rep.kind != Reply::Kind::Size || rep.value != 0){
            snprintf(s, sizeof(s), "the tag refused the size of %u bytes (%s)", static_cast<unsigned>(payload.size()),
                     rep.describe().c_str());
            r.error = s;
            return r;
        }
        if (!command(packets::imageStart(), r.error)) return r;
        if (!expect(rep, false, r.error)) return r;
        if (rep.kind != Reply::Kind::PartRequest){
            r.error = "unexpected answer to command 03 (" + rep.describe() + ")";
            return r;
        }
        sendParts(payload, partSize, rep.value, r);
        r.elapsedMs = t_.nowMs() - t0;
        return r;
    }

private:
    void log(const std::string& m){
        if (log_) log_(m);
    }

    bool command(const std::vector<uint8_t>& p, std::string& err){
        log("-> FEF1 " + packets::hex(p));
        return t_.writeCommand(p.data(), p.size(), &err);
    }

    // Sends 01 up to startProbeAttempts times: the tag may ignore the first
    // right after the notifications are enabled (hass-ble-esl)
    bool startProbe(int& messageSize, std::string& err){
        std::vector<uint8_t> data;
        char s[200];
        for (int attempt = 1; attempt <= o_.startProbeAttempts; attempt++){
            t_.discardPending();
            if (!command(packets::start(), err)) return false;
            const int n = t_.readNotification(data, o_.startProbeTimeoutMs, &err);
            if (n < 0) return false;
            if (n == 0){
                snprintf(s, sizeof(s), "no answer to 01 (attempt %d of %d)", attempt, o_.startProbeAttempts);
                log(s);
                continue;
            }
            log("<- FEF1 " + packets::hex(data));
            const Reply r = parseReply(data.data(), data.size());
            if (r.kind != Reply::Kind::Start){
                err = "unexpected answer to command 01: " + packets::hex(data);
                return false;
            }
            messageSize = r.value;
            return true;
        }
        snprintf(s, sizeof(s),
                 "the tag did not answer command 01 after %d attempts: check that it is near and that no other "
                 "program (nRF Connect, a browser) is connected to it",
                 o_.startProbeAttempts);
        err = s;
        return false;
    }

    bool expect(Reply& out, bool ignoreLateStart, std::string& err){
        std::vector<uint8_t> data;
        for (;;){
            const int n = t_.readNotification(data, o_.replyTimeoutMs, &err);
            if (n < 0) return false;
            if (n == 0){
                char s[96];
                snprintf(s, sizeof(s), "the tag stopped answering (waited %.1f s)", o_.replyTimeoutMs / 1000.0);
                err = s;
                return false;
            }
            log("<- FEF1 " + packets::hex(data));
            out = parseReply(data.data(), data.size());
            // A repeated 01 whose answer came late shows up now: ignore it
            if (ignoreLateStart && out.kind == Reply::Kind::Start){
                log("late answer to a repeated 01; ignored");
                continue;
            }
            return true;
        }
    }

    void sendParts(const std::vector<uint8_t>& payload, int partSize, int firstPart, UploadResult& r){
        const int total = packets::partCount(static_cast<int>(payload.size()), partSize);
        int part = firstPart, lastRequested = firstPart, sameCount = 1;
        r.partCount = total;
        r.partSize = partSize;
        char s[200];
        for (;;){
            if (part < 0 || part >= total){
                snprintf(s, sizeof(s), "the tag asked for part %d, but there are only %d (0 to %d)", part, total, total - 1);
                r.error = s;
                return;
            }
            const std::vector<uint8_t> packet = packets::part(part, payload, partSize);
            log("-> FEF2 " + packets::hex(packet));
            if (!t_.writeImage(packet.data(), packet.size(), &r.error)) return;
            r.sends++;
            if (progress_){
                UploadProgress p;
                p.part = part;
                p.partCount = total;
                p.resend = sameCount > 1;
                progress_(p);
            }
            Reply rep;
            if (!expect(rep, false, r.error)) return;
            switch (rep.kind){
                case Reply::Kind::Done:
                    // A "done" before the last part is an incomplete transfer
                    if (part + 1 < total){
                        snprintf(s, sizeof(s), "the tag answered 05 08 after part %d, with %d parts still to go", part,
                                 total - part - 1);
                        r.error = s;
                        return;
                    }
                    r.ok = true;
                    return;
                case Reply::Kind::PartRequest:
                    if (rep.value == lastRequested){
                        sameCount++;
                        r.resends++;
                        if (sameCount >= o_.maxSamePartRequests){
                            snprintf(s, sizeof(s), "the transfer stopped: the tag asked for part %d %d times in a row",
                                     rep.value, sameCount);
                            r.error = s;
                            return;
                        }
                        snprintf(s, sizeof(s), "the tag asked for part %d again; resend %d", rep.value, sameCount - 1);
                        log(s);
                        // A tag still storing the previous part tends to refuse an
                        // immediate resend (hass-ble-esl)
                        t_.sleepMs(o_.resendBackoffMs * (sameCount - 1));
                    } else {
                        sameCount = 1;
                        lastRequested = rep.value;
                    }
                    part = rep.value;
                    break;
                case Reply::Kind::Error:
                    snprintf(s, sizeof(s), "the tag returned error 05 %02X after part %d", rep.value, part);
                    r.error = s;
                    return;
                default:
                    snprintf(s, sizeof(s), "unexpected answer after part %d (%s)", part, rep.describe().c_str());
                    r.error = s;
                    return;
            }
        }
    }

    Transport&           t_;
    const UploadOptions& o_;
    const ProgressFn&    progress_;
    const LogFn&         log_;
};

}  // namespace

UploadResult upload(Transport& transport, const std::vector<uint8_t>& payload, const UploadOptions& options,
                    const ProgressFn& progress, const LogFn& log){
    return Uploader(transport, options, progress, log).run(payload);
}

// ---------------------------------------------------------------- Poshiji (XTE)

namespace xte {

// 00002760-08c2-11e1-9073-0e8ac72e1001 and its characteristics, little-endian
const uint8_t kServiceUuid[16] = {0x01, 0x10, 0x2E, 0xC7, 0x8A, 0x0E, 0x73, 0x90,
                                  0xE1, 0x11, 0xC2, 0x08, 0x60, 0x27, 0x00, 0x00};
const uint8_t kWriteUuid[16] = {0x01, 0x00, 0x2E, 0xC7, 0x8A, 0x0E, 0x73, 0x90,
                                0xE1, 0x11, 0xC2, 0x08, 0x60, 0x27, 0x00, 0x00};
const uint8_t kNotifyUuid[16] = {0x02, 0x00, 0x2E, 0xC7, 0x8A, 0x0E, 0x73, 0x90,
                                 0xE1, 0x11, 0xC2, 0x08, 0x60, 0x27, 0x00, 0x00};
const std::vector<uint8_t> kStartReply = {0x01, 0xFF, 0xBD};
const std::vector<uint8_t> kEndReply = {0x04, 0xFF};

uint8_t checksum(const uint8_t* d, size_t n){
    unsigned s = 0;
    for (size_t i = 0; i < n; i++) s += d[i];
    return static_cast<uint8_t>(s);
}

std::vector<uint8_t> command(const std::vector<uint8_t>& payload){
    if (payload.size() > static_cast<size_t>(kMaxCommandPayload)) return {};
    std::vector<uint8_t> f = {'X', 'T', 'E', 0x01, static_cast<uint8_t>(6 + payload.size()),
                              checksum(payload.data(), payload.size())};
    f.insert(f.end(), payload.begin(), payload.end());
    return f;
}

std::vector<uint8_t> start(uint32_t n){
    return command({kCommandStart, static_cast<uint8_t>(n >> 24), static_cast<uint8_t>(n >> 16),
                    static_cast<uint8_t>(n >> 8), static_cast<uint8_t>(n)});
}

std::vector<uint8_t> end(){ return command({kCommandEnd, 0x00}); }

int blockCount(size_t n){ return static_cast<int>((n + kBlockDataSize - 1) / kBlockDataSize); }

std::vector<std::vector<uint8_t>> blocks(const std::vector<uint8_t>& obj){
    const int count = blockCount(obj.size());
    std::vector<std::vector<uint8_t>> out;
    if (count < 1 || count > 255) return out;
    for (int number = 0; number < count; number++){
        const size_t offset = static_cast<size_t>(number) * kBlockDataSize;
        const size_t length = obj.size() - offset < static_cast<size_t>(kBlockDataSize) ? obj.size() - offset
                                                                                        : static_cast<size_t>(kBlockDataSize);
        std::vector<uint8_t> payload;
        payload.reserve(2 + length);
        payload.push_back(static_cast<uint8_t>(count));
        payload.push_back(static_cast<uint8_t>(number));
        payload.insert(payload.end(), obj.begin() + offset, obj.begin() + offset + length);
        const size_t total = 7 + payload.size();
        std::vector<uint8_t> f = {'X', 'T', 'E', 0x02, static_cast<uint8_t>(total >> 8), static_cast<uint8_t>(total),
                                  checksum(payload.data(), payload.size())};
        f.insert(f.end(), payload.begin(), payload.end());
        out.push_back(f);
    }
    return out;
}

std::vector<uint8_t> reply(const std::vector<uint8_t>& body){
    std::vector<uint8_t> f = {'X', 'T', 'E', 0x04, static_cast<uint8_t>(6 + body.size()), checksum(body.data(), body.size())};
    f.insert(f.end(), body.begin(), body.end());
    return f;
}

int replyBody(const uint8_t* f, size_t n, std::vector<uint8_t>& body, std::string* err){
    if (n < 4 || f[0] != 'X' || f[1] != 'T' || f[2] != 'E' || f[3] != 0x04) return 0;
    if (n < 6){
        if (err) *err = "the tag sent a truncated XTE reply";
        return -1;
    }
    const size_t length = f[4];
    if (length < 7 || length > n){
        char s[96];
        snprintf(s, sizeof(s), "the tag sent an XTE reply with a bad length (%u of %u bytes)", static_cast<unsigned>(length),
                 static_cast<unsigned>(n));
        if (err) *err = s;
        return -1;
    }
    body.assign(f + 6, f + length);
    if (checksum(body.data(), body.size()) != f[5]){
        if (err) *err = "the tag sent an XTE reply with a bad checksum";
        return -1;
    }
    return 1;
}

namespace {

class XteUploader {
public:
    XteUploader(Transport& t, const UploadOptions& o, const ProgressFn& p, const LogFn& l): t_(t), o_(o), progress_(p), log_(l) {}

    eptag::UploadResult run(const std::vector<uint8_t>& obj){
        eptag::UploadResult r;
        const uint32_t t0 = t_.nowMs();
        char s[200];
        if (obj.empty()){
            r.error = "there is nothing to send";
            return r;
        }
        const std::vector<std::vector<uint8_t>> frames = blocks(obj);
        if (frames.empty()){
            snprintf(s, sizeof(s), "an XTE object of %u bytes needs more than 255 blocks", static_cast<unsigned>(obj.size()));
            r.error = s;
            return r;
        }
        const int maxWrite = t_.maxWriteSize();
        chunk_ = maxWrite >= 0 && maxWrite < o_.maxChunk ? maxWrite : o_.maxChunk;
        if (chunk_ < o_.minChunk){
            snprintf(s, sizeof(s), "this link writes only %d bytes at a time; an XTE tag needs at least %d", chunk_, o_.minChunk);
            r.error = s;
            return r;
        }
        snprintf(s, sizeof(s), "XTE object of %u bytes in %u blocks, written %d bytes at a time",
                 static_cast<unsigned>(obj.size()), static_cast<unsigned>(frames.size()), chunk_);
        log(s);
        t_.sleepMs(o_.notifySettleMs);

        if (!commandAndReply(start(static_cast<uint32_t>(obj.size())), kStartReply, "start", r.error)) return r;
        // The blocks are not answered: the end command's reply says whether the tag has the picture
        for (size_t i = 0; i < frames.size(); i++){
            snprintf(s, sizeof(s), "-> block %u/%u (%u bytes): ", static_cast<unsigned>(i + 1),
                     static_cast<unsigned>(frames.size()), static_cast<unsigned>(frames[i].size()));
            log(s + packets::hex(frames[i].data(), 9) + " ...");
            if (!writeFrame(frames[i], r.error)) return r;
            r.sends++;
            if (progress_){
                eptag::UploadProgress p;
                p.part = static_cast<int>(i);
                p.partCount = static_cast<int>(frames.size());
                progress_(p);
            }
        }
        if (!commandAndReply(end(), kEndReply, "end", r.error)) return r;
        r.ok = true;
        r.partCount = static_cast<int>(frames.size());
        r.partSize = kBlockDataSize;
        r.elapsedMs = t_.nowMs() - t0;
        return r;
    }

private:
    void log(const std::string& m){
        if (log_) log_(m);
    }

    bool writeFrame(const std::vector<uint8_t>& f, std::string& err){
        for (size_t off = 0; off < f.size(); off += static_cast<size_t>(chunk_)){
            if (off && o_.chunkGapMs > 0) t_.sleepMs(o_.chunkGapMs);
            const size_t n = f.size() - off < static_cast<size_t>(chunk_) ? f.size() - off : static_cast<size_t>(chunk_);
            if (!t_.writeCommand(f.data() + off, n, &err)) return false;
        }
        return true;
    }

    bool commandAndReply(const std::vector<uint8_t>& frame, const std::vector<uint8_t>& expected, const char* name,
                         std::string& err){
        t_.discardPending();
        log("-> " + packets::hex(frame));
        if (!writeFrame(frame, err)) return false;
        const uint32_t start = t_.nowMs();
        std::vector<uint8_t> data, body;
        char s[240];
        // Bounded too by the count, for a Transport whose clock does not move
        for (int seen = 0; seen < 64; seen++){
            const int left = o_.replyTimeoutMs - static_cast<int>(t_.nowMs() - start);
            const int n = left > 0 ? t_.readNotification(data, left, &err) : 0;
            if (n < 0) return false;
            if (n == 0) break;
            log("<- " + packets::hex(data));
            const int kind = replyBody(data.data(), data.size(), body, &err);
            if (kind < 0) return false;
            if (kind == 0) continue;   // not an XTE reply (the tag's other notifications)
            if (body == expected) return true;
            snprintf(s, sizeof(s), "the tag answered %s (expected %s)", packets::hex(body).c_str(),
                     packets::hex(expected).c_str());
            err = s;
            return false;
        }
        if (std::string(name) == "end"){
            snprintf(s, sizeof(s), "the tag did not confirm the picture (no answer to the end command in %.1f s); some "
                     "blocks may have been lost: try again", o_.replyTimeoutMs / 1000.0);
        } else {
            snprintf(s, sizeof(s), "the tag did not answer the %s command in %.1f s: check that it is near and that no "
                     "other program is connected to it", name, o_.replyTimeoutMs / 1000.0);
        }
        err = s;
        return false;
    }

    Transport&           t_;
    const UploadOptions& o_;
    const ProgressFn&    progress_;
    const LogFn&         log_;
    int                  chunk_ = 0;
};

}  // namespace

eptag::UploadResult upload(Transport& transport, const std::vector<uint8_t>& object, const UploadOptions& options,
                           const ProgressFn& progress, const LogFn& log){
    return XteUploader(transport, options, progress, log).run(object);
}

}  // namespace xte

UploadResult uploadFor(Protocol protocol, Transport& transport, const std::vector<uint8_t>& payload,
                       const UploadOptions& pickSmart, const xte::UploadOptions& poshiji, const ProgressFn& progress,
                       const LogFn& log){
    if (protocol == Protocol::Xte) return xte::upload(transport, payload, poshiji, progress, log);
    return upload(transport, payload, pickSmart, progress, log);
}

}  // namespace eptag
