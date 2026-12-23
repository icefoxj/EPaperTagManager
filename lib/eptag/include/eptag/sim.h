#pragma once

// A tag that answers like the real one: for the tests, `eptag --simulate` and
// trying a program without Bluetooth. Ports of the C# SimulatedTag and
// SimulatedXteTag.

#include <deque>

#include "encode.h"
#include "protocol.h"

namespace eptag {

struct SimulatedTagOptions {
    int  messageSize = 244;    // announced in the answer to 01
    bool dropFirstStart = false;
    int  repeatPart = -1;      // after receiving this part, ask for it again...
    int  repeatCount = 1;      // ...this many times
    int  errorAtPart = -1;     // instead of asking for this part, answer 05 errorCode
    uint8_t errorCode = 0x01;
    int  doneAfterPart = -1;   // answer 05 08 right after this part
    bool silent = false;       // never answer
    int  maxWriteSize = 512;
};

struct WrittenPacket {
    const char*          target;   // "FEF1" or "FEF2"
    std::vector<uint8_t> data;
};

class SimulatedTag : public Transport {
public:
    explicit SimulatedTag(const SimulatedTagOptions& options = SimulatedTagOptions()): o_(options) {}

    int  maxWriteSize() const override { return o_.maxWriteSize; }
    bool writeCommand(const uint8_t* data, size_t n, std::string* err) override;
    bool writeImage(const uint8_t* data, size_t n, std::string* err) override;
    int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) override;
    void discardPending() override { queue_.clear(); }

    const std::vector<WrittenPacket>& written() const { return written_; }
    const std::vector<uint8_t>&       received() const { return received_; }
    bool                              hasReceived() const { return haveSize_; }
    const std::vector<int>&           partLengths() const { return partLengths_; }

private:
    void notify(const std::vector<uint8_t>& m);
    void requestPart(int part);
    int  partSize() const { return o_.messageSize - 4; }

    SimulatedTagOptions              o_;
    std::deque<std::vector<uint8_t>> queue_;
    std::vector<WrittenPacket>       written_;
    std::vector<uint8_t>             received_;
    std::vector<int>                 partLengths_;
    bool                             haveSize_ = false;
    bool                             droppedStart_ = false;
    int                              repeatsDone_ = 0;
};

struct SimulatedXteTagOptions {
    int  maxWriteSize = 244;   // bytes a write the "link" lets through
    int  loseBlock = -1;       // lose this block (a congested link): the end command is then refused
    bool noise = false;        // a notification that is not an XTE reply before each reply
    std::vector<uint8_t> startReplyBody;   // instead of 01 ff bd, when not empty
    bool silent = false;       // never answer
};

// A Poshiji tag (docs/design.md §3.2): joins the writes into frames, checks
// their lengths and checksums, collects the blocks and, at the end command,
// takes the object apart; it answers 04 ff only when the object is whole and
// valid
class SimulatedXteTag : public Transport {
public:
    explicit SimulatedXteTag(const SimulatedXteTagOptions& options = SimulatedXteTagOptions()): o_(options) {}

    int  maxWriteSize() const override { return o_.maxWriteSize; }
    bool writeCommand(const uint8_t* data, size_t n, std::string* err) override;
    bool writeImage(const uint8_t* data, size_t n, std::string* err) override;   // refused: there is no such characteristic
    int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) override;
    void discardPending() override { queue_.clear(); }

    const std::vector<WrittenPacket>&        written() const { return written_; }
    const std::vector<std::vector<uint8_t>>& frames() const { return frames_; }
    // The object, once the end command found it whole and valid
    const std::vector<uint8_t>& received() const { return received_; }
    bool                        hasImage() const { return hasImage_; }
    const xte::Image&           image() const { return image_; }
    const std::string&          problem() const { return problem_; }

private:
    void handle(const std::vector<uint8_t>& frame);
    void finish();
    void reply(const std::vector<uint8_t>& body);

    SimulatedXteTagOptions            o_;
    std::deque<std::vector<uint8_t>>  queue_;
    std::vector<WrittenPacket>        written_;
    std::vector<uint8_t>              pending_;
    std::vector<std::vector<uint8_t>> frames_;
    std::vector<uint8_t>              object_, received_;
    bool                              started_ = false, blockMissing_ = false, hasImage_ = false;
    int                               nextBlock_ = 0, blockCount_ = 0;
    xte::Image                        image_;
    std::string                       problem_;
};

}  // namespace eptag
