#pragma once

// Bluetooth LE on Linux without BlueZ's D-Bus API: discovery through the
// kernel's management socket, the GATT link through an L2CAP socket on the
// ATT channel (docs/design.md §10, §13.3). Needs root or the capabilities
// CAP_NET_ADMIN and CAP_NET_RAW (`setcap cap_net_admin,cap_net_raw+ep`).

#include "eptag/client.h"

namespace eptag {

class LinuxBle : public Ble {
public:
    // index: the controller (hci0 = 0); -1 = the first one the kernel lists
    explicit LinuxBle(int index = -1, const LogFn& log = LogFn()): index_(index), log_(log) {}

    bool scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
              std::string* err) override;
    // L2CAP ATT connect with a timeout (the given address type, then the
    // other one), then MTU, discovery (the protocol's service) and notifications
    std::unique_ptr<Transport> connect(uint64_t address, bool random, Protocol protocol, const LogFn& log,
                                       std::string* err) override;
    // After the transport is gone: waits up to 3 s for the kernel to drop the
    // link (the tag refreshes then), else asks for a disconnect
    bool closeLink(uint64_t address, bool random, std::string* err) override;

    int connectTimeoutMs = 10000;
    int fallbackTimeoutMs = 6000;
    int closeWaitMs = 3000;

private:
    bool openControl(int& fd, std::string* err);
    bool controller(int fd, std::string* err);   // picks index_, powers it on when it can
    void log(const std::string& m){
        if (log_) log_(m);
    }

    int   index_;
    LogFn log_;
};

// The message for EPERM: run as root or set the capabilities on this binary
std::string permissionHint();

}  // namespace eptag
