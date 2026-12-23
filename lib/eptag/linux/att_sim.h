#pragma once

// A simulated GATT server in front of a simulated tag: the attribute table of
// a Gicisky tag (a GAP service, then FEF0 with FEF1 + CCCD and FEF2) or of a
// Poshiji tag (a GAP service, then the XTE service with its write
// characteristic and its notify characteristic + CCCD, 128-bit UUIDs), so the
// GATT client and the whole send path run without a radio (tests and
// `eptag --simulate`). Time is virtual: a receive that times out advances
// the clock instead of waiting.

#include <deque>
#include <memory>

#include "att.h"
#include "eptag/client.h"
#include "eptag/sim.h"

namespace eptag {

struct SimGattOptions {
    int  serverMtu = 247;
    bool uuid128 = false;           // PickSmart: declare the service and characteristics with 128-bit UUIDs
    bool notifyBeforeWriteRsp = false;
    bool askMtuFirst = false;       // the tag sends its own MTU request after connecting
    uint8_t commandProps = 0x1C;    // write without response, write, notify
    uint8_t imageProps = 0x04;      // write without response
    uint16_t serviceUuid = 0xFEF0;
    uint8_t xteWriteProps = 0x04;   // XTE: write without response (as the user's PSJ-213 reports)
    uint8_t xteNotifyProps = 0x10;  // XTE: notify
};

class SimGattServer : public AttLink {
public:
    // tag: a SimulatedTag (PickSmart) or a SimulatedXteTag (protocol Xte)
    SimGattServer(Transport& tag, Protocol protocol, const SimGattOptions& o = SimGattOptions());
    explicit SimGattServer(SimulatedTag& tag, const SimGattOptions& o = SimGattOptions())
        : SimGattServer(tag, Protocol::PickSmart, o) {}

    bool     send(const uint8_t* pdu, size_t n, std::string* err) override;
    int      receive(std::vector<uint8_t>& pdu, int timeoutMs, std::string* err) override;
    void     sleepMs(int ms) override { now_ += static_cast<uint32_t>(ms > 0 ? ms : 0); }
    uint32_t nowMs() override { return now_; }

    bool notificationsOn() const { return notifying_; }
    int  answeredRequests() const { return answered_; }   // our MTU requests the client answered
    int  writeRequests() const { return writeReqs_; }
    int  writeCommands() const { return writeCmds_; }

private:
    // The two characteristics of the tag's service: 0 = the first (FEF1, or
    // XTE's write), 1 = the second (FEF2, or XTE's notify)
    struct Attr {
        uint16_t decl, value;
        uint8_t  props;
    };
    void reply(std::vector<uint8_t> pdu){ out_.push_back(pdu); }
    void error(uint8_t op, uint16_t handle, uint8_t code);
    void pullNotifications();
    bool wide() const { return protocol_ == Protocol::Xte || o_.uuid128; }
    // The service's UUID, or a characteristic's (which = 0 or 1), as it travels
    void putUuid(std::vector<uint8_t>& v, int which) const;

    Transport&                       tag_;
    Protocol                         protocol_;
    SimGattOptions                   o_;
    Attr                             attrs_[2];
    uint16_t                         cccd_ = 0, notifyHandle_ = 0;
    std::deque<std::vector<uint8_t>> out_;
    uint32_t                         now_ = 0;
    bool                             notifying_ = false;
    int                              answered_ = 0, writeReqs_ = 0, writeCmds_ = 0;
};

// A Ble with simulated tags behind it (eptag --simulate, tests): scan()
// reports `tags`; connect() puts a SimulatedTag (or, for the Xte protocol, a
// SimulatedXteTag) behind a SimGattServer and the real GattClient; what the
// tag stored is kept in lastReceived.
class SimBle : public Ble {
public:
    explicit SimBle(const SimulatedTagOptions& tag = SimulatedTagOptions(), const SimGattOptions& gatt = SimGattOptions())
        : tagOptions(tag), gattOptions(gatt) {}

    bool scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
              std::string* err) override;
    std::unique_ptr<Transport> connect(uint64_t address, bool random, Protocol protocol, const LogFn& log,
                                       std::string* err) override;
    bool closeLink(uint64_t address, bool random, std::string* err) override;

    SimulatedTagOptions    tagOptions;
    SimulatedXteTagOptions xteOptions;
    SimGattOptions         gattOptions;
    std::vector<FoundTag>  tags;
    std::vector<uint8_t>   lastReceived;      // the payload (PickSmart) or the XTEK object (Poshiji) the tag kept
    std::vector<int>       lastPartLengths;   // PickSmart
    Protocol               lastProtocol = Protocol::PickSmart;
    int                    connects = 0, closes = 0;
};

}  // namespace eptag
