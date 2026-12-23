#pragma once

// A small GATT client over any ATT bearer: just what the tags need (MTU
// exchange, primary services, characteristics, the CCCD, writes,
// notifications). Portable: the Linux L2CAP socket is one AttLink
// (ble_linux.cpp), the simulated GATT server of att_sim.h is another, so the
// whole client is tested on any system.

#include <stdint.h>

#include <deque>
#include <string>
#include <vector>

#include "eptag/protocol.h"

namespace eptag {

namespace att {
enum : uint8_t {
    ErrorRsp = 0x01,
    MtuReq = 0x02,
    MtuRsp = 0x03,
    FindInfoReq = 0x04,
    FindInfoRsp = 0x05,
    FindByTypeReq = 0x06,
    FindByTypeRsp = 0x07,
    ReadByTypeReq = 0x08,
    ReadByTypeRsp = 0x09,
    ReadReq = 0x0A,
    ReadRsp = 0x0B,
    ReadByGroupReq = 0x10,
    ReadByGroupRsp = 0x11,
    WriteReq = 0x12,
    WriteRsp = 0x13,
    Notify = 0x1B,
    Indicate = 0x1D,
    Confirm = 0x1E,
    WriteCmd = 0x52,
};
enum : uint16_t { PrimaryService = 0x2800, Characteristic = 0x2803, Cccd = 0x2902 };
enum : uint8_t { PropWriteNoRsp = 0x04, PropWrite = 0x08, PropNotify = 0x10, PropIndicate = 0x20 };
enum : uint8_t { ErrAttributeNotFound = 0x0A, ErrRequestNotSupported = 0x06 };

// "invalid handle (0x01)" ...
std::string errorName(uint8_t code);
// A 16-bit UUID from its 2-byte or 16-byte (Bluetooth base) form; false for
// other 128-bit UUIDs
bool uuid16(const uint8_t* u, size_t n, uint16_t& out);
}  // namespace att

// One ATT bearer: send a PDU, receive the next one with a timeout
class AttLink {
public:
    virtual ~AttLink() {}
    virtual bool send(const uint8_t* pdu, size_t n, std::string* err) = 0;
    // > 0: the PDU's length; 0: timeout; < 0: the link failed (err set)
    virtual int receive(std::vector<uint8_t>& pdu, int timeoutMs, std::string* err) = 0;
    virtual void     sleepMs(int ms) = 0;
    virtual uint32_t nowMs() = 0;
};

struct GattHandles {
    Protocol protocol = Protocol::PickSmart;
    uint16_t serviceUuid = 0;      // 0xFEF0, 0xFDF0 or 0xFCF0; 0 for the XTE service (128-bit)
    uint16_t service = 0, serviceEnd = 0;
    uint16_t command = 0;          // FEF1's value handle; XTE: the write characteristic's
    uint8_t  commandProps = 0;
    uint16_t image = 0;            // FEF2's value handle; XTE: the write characteristic again
    uint8_t  imageProps = 0;
    uint16_t notify = 0;           // where the replies come from: FEF1, or XTE's notify characteristic
    uint8_t  notifyProps = 0;
    uint16_t cccd = 0;             // the notify characteristic's client characteristic configuration
};

class GattClient : public Transport {
public:
    static const int kWantedMtu = 247;   // 244-byte writes: a 4-byte index + 240 bytes

    explicit GattClient(AttLink& link, const LogFn& log = LogFn(), Protocol protocol = Protocol::PickSmart)
        : link_(link), log_(log) { h_.protocol = protocol; }

    // MTU exchange, discovery, notifications on. PickSmart: service FEF0, else
    // FDF0, else FCF0, and their +1 and +2 characteristics. Poshiji: the XTE
    // service and its write and notify characteristics (128-bit UUIDs). False
    // with a clear message.
    bool open(std::string* err);

    int                mtu() const { return mtu_; }
    const GattHandles& handles() const { return h_; }

    // Transport
    int  maxWriteSize() const override { return mtu_ - 3; }
    bool writeCommand(const uint8_t* data, size_t n, std::string* err) override;
    bool writeImage(const uint8_t* data, size_t n, std::string* err) override;
    int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) override;
    void discardPending() override;
    void sleepMs(int ms) override { link_.sleepMs(ms); }
    uint32_t nowMs() override { return link_.nowMs(); }

    int requestTimeoutMs = 10000;

private:
    // Sends a request and waits for its response (or an error response for
    // it), handling notifications and the peer's own requests meanwhile.
    // attError: the ATT error code, 0 when the response came.
    bool request(const std::vector<uint8_t>& pdu, uint8_t rspOpcode, std::vector<uint8_t>& rsp, uint8_t& attError,
                 std::string* err);
    // Notifications are queued; the peer's requests answered. True when the
    // PDU was consumed that way.
    bool handleUnsolicited(const std::vector<uint8_t>& pdu, std::string* err);
    bool write(uint16_t handle, uint8_t props, const uint8_t* data, size_t n, const char* what, std::string* err);
    bool findService(std::string* err);
    bool findCharacteristics(std::string* err);
    bool findCccd(std::string* err);
    void log(const std::string& m){
        if (log_) log_(m);
    }

    AttLink&                         link_;
    LogFn                            log_;
    int                              mtu_ = 23;
    GattHandles                      h_;
    uint16_t                         nextDecl_ = 0;   // the declaration after the notify one's (bounds its descriptors)
    std::deque<std::vector<uint8_t>> notes_;
};

}  // namespace eptag
