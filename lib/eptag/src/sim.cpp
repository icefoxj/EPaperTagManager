#include "eptag/sim.h"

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

}  // namespace eptag
