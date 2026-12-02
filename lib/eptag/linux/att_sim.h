#pragma once

// A simulated GATT server in front of a SimulatedTag: the attribute table of
// a Gicisky tag (a GAP service, then FEF0 with FEF1 + CCCD and FEF2), so the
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
    bool uuid128 = false;           // declare the service and characteristics with 128-bit UUIDs
    bool notifyBeforeWriteRsp = false;
    bool askMtuFirst = false;       // the tag sends its own MTU request after connecting
    uint8_t commandProps = 0x1C;    // write without response, write, notify
    uint8_t imageProps = 0x04;      // write without response
    uint16_t serviceUuid = 0xFEF0;
};

class SimGattServer : public AttLink {
public:
    explicit SimGattServer(SimulatedTag& tag, const SimGattOptions& o = SimGattOptions());

    bool     send(const uint8_t* pdu, size_t n, std::string* err) override;
    int      receive(std::vector<uint8_t>& pdu, int timeoutMs, std::string* err) override;
    void     sleepMs(int ms) override { now_ += static_cast<uint32_t>(ms > 0 ? ms : 0); }
    uint32_t nowMs() override { return now_; }

    bool notificationsOn() const { return notifying_; }
    int  answeredRequests() const { return answered_; }   // our MTU requests the client answered
    int  writeRequests() const { return writeReqs_; }
    int  writeCommands() const { return writeCmds_; }

private:
    void reply(std::vector<uint8_t> pdu){ out_.push_back(pdu); }
    void error(uint8_t op, uint16_t handle, uint8_t code);
    void pullNotifications();
    void putUuid(std::vector<uint8_t>& v, uint16_t u) const;

    SimulatedTag&                    tag_;
    SimGattOptions                   o_;
    std::deque<std::vector<uint8_t>> out_;
    uint32_t                         now_ = 0;
    bool                             notifying_ = false;
    int                              answered_ = 0, writeReqs_ = 0, writeCmds_ = 0;
};

// A Ble with simulated tags behind it (eptag --simulate, tests): scan()
// reports `tags`; connect() puts a SimulatedTag behind a SimGattServer and
// the real GattClient; what the tag stored is kept in lastReceived.
class SimBle : public Ble {
public:
    explicit SimBle(const SimulatedTagOptions& tag = SimulatedTagOptions(), const SimGattOptions& gatt = SimGattOptions())
        : tagOptions(tag), gattOptions(gatt) {}

    bool scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
              std::string* err) override;
    std::unique_ptr<Transport> connect(uint64_t address, bool random, const LogFn& log, std::string* err) override;
    bool closeLink(uint64_t address, bool random, std::string* err) override;

    SimulatedTagOptions   tagOptions;
    SimGattOptions        gattOptions;
    std::vector<FoundTag> tags;
    std::vector<uint8_t>  lastReceived;
    std::vector<int>      lastPartLengths;
    int                   connects = 0, closes = 0;
};

}  // namespace eptag
