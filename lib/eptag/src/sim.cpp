#include "eptag/sim.h"

#include <stdio.h>

namespace eptag {

void SimulatedTag::notify(const std::vector<uint8_t>& m){
    if (!o_.silent) queue_.push_back(m);
}

void SimulatedTag::requestPart(int part){
    notify({0x05, 0x00, static_cast<uint8_t>(part), static_cast<uint8_t>(part >> 8), static_cast<uint8_t>(part >> 16),
            static_cast<uint8_t>(part >> 24)});
}

bool SimulatedTag::writeCommand(const uint8_t* data, size_t n, std::string* err){
    (void)err;
    written_.push_back({"FEF1", std::vector<uint8_t>(data, data + n)});
    if (n == 0) return true;
    switch (data[0]){
        case 0x01:
            if (o_.dropFirstStart && !droppedStart_){
                droppedStart_ = true;
                break;
            }
            notify({0x01, static_cast<uint8_t>(o_.messageSize & 0xFF), static_cast<uint8_t>(o_.messageSize >> 8)});
            break;
        case 0x02: {
            if (n < 5){
                notify({0x02, 0x01});
                break;
            }
            const uint32_t size = data[1] | data[2] << 8 | data[3] << 16 | static_cast<uint32_t>(data[4]) << 24;
            received_.assign(size, 0);
            haveSize_ = true;
            notify({0x02, 0x00});
            break;
        }
        case 0x03:
            requestPart(0);
            break;
        default:
            break;
    }
    return true;
}

bool SimulatedTag::writeImage(const uint8_t* data, size_t n, std::string* err){
    (void)err;
    written_.push_back({"FEF2", std::vector<uint8_t>(data, data + n)});
    if (!haveSize_ || n < 4){
        notify({0x05, 0x01});
        return true;
    }
    const int index = static_cast<int>(data[0] | data[1] << 8 | data[2] << 16 | static_cast<uint32_t>(data[3]) << 24);
    const int length = static_cast<int>(n) - 4;
    const long offset = static_cast<long>(index) * partSize();
    if (length > partSize() || offset + length > static_cast<long>(received_.size())){
        notify({0x05, 0x02});
        return true;
    }
    for (int i = 0; i < length; i++) received_[offset + i] = data[4 + i];
    partLengths_.push_back(length);

    if (o_.doneAfterPart == index){
        notify({0x05, 0x08});
    } else if (o_.repeatPart == index && repeatsDone_ < o_.repeatCount){
        repeatsDone_++;
        requestPart(index);
    } else if (o_.errorAtPart == index + 1){
        notify({0x05, o_.errorCode});
    } else if (static_cast<long>(index + 1) * partSize() >= static_cast<long>(received_.size())){
        notify({0x05, 0x08});
    } else {
        requestPart(index + 1);
    }
    return true;
}

int SimulatedTag::readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err){
    (void)timeoutMs;
    (void)err;
    // Answers are queued synchronously by the writes: an empty queue is a timeout
    if (queue_.empty()) return 0;
    out = queue_.front();
    queue_.pop_front();
    return static_cast<int>(out.size());
}

// ---------------------------------------------------------------- Poshiji (XTE)

bool SimulatedXteTag::writeCommand(const uint8_t* data, size_t n, std::string* err){
    written_.push_back({"XTE", std::vector<uint8_t>(data, data + n)});
    if (o_.maxWriteSize > 0 && static_cast<int>(n) > o_.maxWriteSize){
        if (err) *err = "the simulated link takes fewer bytes a write";
        return false;
    }
    pending_.insert(pending_.end(), data, data + n);
    for (;;){
        if (pending_.size() < 5) return true;
        if (pending_[0] != 'X' || pending_[1] != 'T' || pending_[2] != 'E'){
            if (err) *err = "the simulated tag received bytes that do not start an XTE frame";
            return false;
        }
        size_t length = 0;
        if (pending_[3] == 0x01) length = pending_[4];
        else if (pending_[3] == 0x02){
            if (pending_.size() < 6) return true;
            length = static_cast<size_t>(pending_[4] << 8 | pending_[5]);
        } else {
            if (err) *err = "the simulated tag received an XTE frame of an unknown kind";
            return false;
        }
        if (length < 6 || pending_.size() < length) return true;
        std::vector<uint8_t> frame(pending_.begin(), pending_.begin() + length);
        pending_.erase(pending_.begin(), pending_.begin() + length);
        frames_.push_back(frame);
        handle(frame);
    }
}

bool SimulatedXteTag::writeImage(const uint8_t* data, size_t n, std::string* err){
    (void)data;
    (void)n;
    if (err) *err = "an XTE tag has no image characteristic";
    return false;
}

int SimulatedXteTag::readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err){
    (void)timeoutMs;
    (void)err;
    if (queue_.empty()) return 0;
    out = queue_.front();
    queue_.pop_front();
    return static_cast<int>(out.size());
}

void SimulatedXteTag::reply(const std::vector<uint8_t>& body){
    if (o_.silent) return;
    if (o_.noise) queue_.push_back({0xFF, 0x01});
    queue_.push_back(xte::reply(body));
}

void SimulatedXteTag::handle(const std::vector<uint8_t>& f){
    if (f[3] == 0x01){
        const uint8_t* payload = f.data() + 6;
        const size_t pn = f.size() - 6;
        if (f[4] != f.size() || pn == 0 || xte::checksum(payload, pn) != f[5]){
            reply({0xEE});
            return;
        }
        if (payload[0] == xte::kCommandStart && pn == 5){
            const size_t len = static_cast<size_t>(payload[1]) << 24 | static_cast<size_t>(payload[2]) << 16
                               | static_cast<size_t>(payload[3]) << 8 | payload[4];
            object_.assign(len, 0);
            started_ = true;
            nextBlock_ = 0;
            blockCount_ = xte::blockCount(len);
            blockMissing_ = false;
            reply(o_.startReplyBody.empty() ? xte::kStartReply : o_.startReplyBody);
        } else if (payload[0] == xte::kCommandEnd){
            finish();
        }
        return;
    }
    // A block: XTE 02, length (uint16 BE), checksum, count, number, data
    if (f.size() < 9 || !started_ || xte::checksum(f.data() + 7, f.size() - 7) != f[6]){
        blockMissing_ = true;
        return;
    }
    const int count = f[7], number = f[8];
    if (number == o_.loseBlock){
        nextBlock_ = number + 1;
        blockMissing_ = true;
        return;
    }
    const size_t offset = static_cast<size_t>(number) * xte::kBlockDataSize;
    const size_t dn = f.size() - 9;
    if (count != blockCount_ || number != nextBlock_ || offset + dn > object_.size()
        || (number + 1 < count && dn != static_cast<size_t>(xte::kBlockDataSize))){
        blockMissing_ = true;
        return;
    }
    for (size_t i = 0; i < dn; i++) object_[offset + i] = f[9 + i];
    nextBlock_ = number + 1;
}

void SimulatedXteTag::finish(){
    char s[96];
    if (!started_) problem_ = "the end command came before a start command";
    else if (blockMissing_ || nextBlock_ != blockCount_){
        snprintf(s, sizeof(s), "blocks missing (%d of %d received in order)", nextBlock_, blockCount_);
        problem_ = s;
    } else if (xte::parseObject(object_.data(), object_.size(), image_, &problem_)){
        received_ = object_;
        hasImage_ = true;
        problem_.clear();
        reply(xte::kEndReply);
        return;
    }
    reply({xte::kCommandEnd, 0x01});
}

}  // namespace eptag
