// Linux sockets for LinuxBle. The Bluetooth socket structures and constants
// are defined here (they are the kernel's ABI) so that no BlueZ development
// headers are needed to build.

#include "ble_linux.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "att.h"
#include "mgmt.h"

namespace eptag {

namespace {

// ---------------------------------------------------------------- kernel ABI

const int kAfBluetooth = 31;   // AF_BLUETOOTH
const int kProtoL2cap = 0;     // BTPROTO_L2CAP
const int kProtoHci = 1;       // BTPROTO_HCI
const uint16_t kChannelControl = 3;   // HCI_CHANNEL_CONTROL
const uint16_t kCidAtt = 4;
const uint8_t kLePublic = 1, kLeRandom = 2;   // BDADDR_LE_PUBLIC / _RANDOM

struct SockaddrHci {
    sa_family_t family;
    uint16_t    dev;
    uint16_t    channel;
};

struct SockaddrL2 {
    sa_family_t family;
    uint16_t    psm;        // little-endian
    uint8_t     bdaddr[6];  // little-endian
    uint16_t    cid;        // little-endian
    uint8_t     bdaddrType;
};

uint16_t toLe16(uint16_t v){
    const uint8_t b[2] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)};
    uint16_t r;
    memcpy(&r, b, 2);
    return r;
}

uint32_t monotonicMs(){
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<uint32_t>(ts.tv_sec * 1000u + ts.tv_nsec / 1000000);
}

void sleepFor(int ms){
    if (ms <= 0) return;
    timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (ms % 1000) * 1000000L;
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR){}
}

std::string errnoText(const char* what, int e){
    char b[160];
    snprintf(b, sizeof(b), "%s: %s (errno %d)", what, strerror(e), e);
    return b;
}

// "Bluetooth is blocked by rfkill (soft)": empty when nothing blocks it
std::string rfkillBlock(){
    DIR* d = opendir("/sys/class/rfkill");
    if (!d) return "";
    std::string result;
    while (dirent* ent = readdir(d)){
        if (strncmp(ent->d_name, "rfkill", 6) != 0) continue;
        const std::string base = std::string("/sys/class/rfkill/") + ent->d_name + "/";
        auto readText = [](const std::string& path){
            char buf[32] = {0};
            FILE* f = fopen(path.c_str(), "r");
            if (!f) return std::string();
            const size_t n = fread(buf, 1, sizeof(buf) - 1, f);
            fclose(f);
            std::string s(buf, n);
            while (!s.empty() && (s.back() == '\n' || s.back() == ' ')) s.pop_back();
            return s;
        };
        if (readText(base + "type") != "bluetooth") continue;
        const bool hard = readText(base + "hard") == "1", soft = readText(base + "soft") == "1";
        if (hard) result = "Bluetooth is blocked by a hardware switch (rfkill, hard)";
        else if (soft && result.empty()) result = "Bluetooth is blocked by rfkill: run  rfkill unblock bluetooth";
    }
    closedir(d);
    return result;
}

// ---------------------------------------------------------------- mgmt socket

class Mgmt {
public:
    using Handler = std::function<void(const mgmt::Event&)>;

    ~Mgmt(){
        if (fd >= 0) ::close(fd);
    }

    bool open(std::string* err){
        fd = ::socket(kAfBluetooth, SOCK_RAW | SOCK_CLOEXEC, kProtoHci);
        if (fd < 0){
            const int e = errno;
            if (err){
                if (e == EAFNOSUPPORT) *err = "this kernel has no Bluetooth support (AF_BLUETOOTH)";
                else if (e == EPERM || e == EACCES) *err = permissionHint();
                else *err = errnoText("cannot open the Bluetooth management socket", e);
            }
            return false;
        }
        SockaddrHci a;
        memset(&a, 0, sizeof(a));
        a.family = kAfBluetooth;
        a.dev = mgmt::NoIndex;   // HCI_DEV_NONE
        a.channel = kChannelControl;
        if (::bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0){
            const int e = errno;
            if (err) *err = (e == EPERM || e == EACCES) ? permissionHint() : errnoText("cannot bind the management socket", e);
            return false;
        }
        return true;
    }

    // One event: 1, timeout: 0, failure: -1
    int readEvent(mgmt::Event& ev, int timeoutMs, std::string* err){
        pollfd p = {fd, POLLIN, 0};
        const int r = ::poll(&p, 1, timeoutMs < 0 ? 0 : timeoutMs);
        if (r < 0){
            if (errno == EINTR) return 0;
            if (err) *err = errnoText("poll on the management socket", errno);
            return -1;
        }
        if (r == 0) return 0;
        uint8_t buf[1024];
        const ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n < 0){
            if (err) *err = errnoText("read from the management socket", errno);
            return -1;
        }
        return mgmt::parseEvent(buf, static_cast<size_t>(n), ev) ? 1 : 0;
    }

    // Sends a command and waits for its Command Complete / Status; other
    // events go to the handler meanwhile
    bool call(uint16_t op, uint16_t index, const std::vector<uint8_t>& params, uint8_t& status, std::vector<uint8_t>* rest,
              std::string* err, const Handler& other = Handler()){
        const std::vector<uint8_t> pkt = mgmt::command(op, index, params);
        // On a socket without CAP_NET_ADMIN the kernel takes a command it does not allow by queueing a Command
        // Status "Permission Denied" and returns 0 from send(), not -1 (seen on the CardputerZero, 2026-12-02): wait
        // for that status like any other, so the caller can say how to grant the capabilities.
        const ssize_t sent = ::send(fd, pkt.data(), pkt.size(), 0);
        if (sent < 0 || (sent > 0 && sent != static_cast<ssize_t>(pkt.size()))){
            if (err) *err = errnoText("write to the management socket", sent < 0 ? errno : EIO);
            return false;
        }
        const uint32_t start = monotonicMs();
        mgmt::Event ev;
        while (static_cast<int>(monotonicMs() - start) < 5000){
            const int r = readEvent(ev, 5000 - static_cast<int>(monotonicMs() - start), err);
            if (r < 0) return false;
            if (r == 0) continue;
            uint16_t replyOp = 0;
            if (mgmt::parseReply(ev, replyOp, status, rest) && replyOp == op && ev.index == index) return true;
            if (other) other(ev);
        }
        char m[80];
        snprintf(m, sizeof(m), "the kernel did not answer management command 0x%04X", op);
        if (err) *err = m;
        return false;
    }

    int fd = -1;
};

// ---------------------------------------------------------------- ATT link

class SocketLink : public AttLink {
public:
    explicit SocketLink(int fd): fd_(fd) {}
    ~SocketLink() override {
        if (fd_ >= 0){
            ::shutdown(fd_, SHUT_RDWR);
            ::close(fd_);
        }
    }

    bool send(const uint8_t* pdu, size_t n, std::string* err) override {
        for (int attempt = 0; attempt < 50; attempt++){
            const ssize_t w = ::send(fd_, pdu, n, MSG_NOSIGNAL);
            if (w == static_cast<ssize_t>(n)) return true;
            if (w < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)){
                pollfd p = {fd_, POLLOUT, 0};
                ::poll(&p, 1, 100);   // the controller's buffers are full: wait for room
                continue;
            }
            if (err) *err = linkError(w < 0 ? errno : EIO, "write");
            return false;
        }
        if (err) *err = "the link accepted no data for 5 s";
        return false;
    }

    int receive(std::vector<uint8_t>& pdu, int timeoutMs, std::string* err) override {
        pollfd p = {fd_, POLLIN, 0};
        const int r = ::poll(&p, 1, timeoutMs < 0 ? 0 : timeoutMs);
        if (r < 0){
            if (errno == EINTR) return 0;
            if (err) *err = errnoText("poll", errno);
            return -1;
        }
        if (r == 0) return 0;
        uint8_t buf[1024];
        const ssize_t n = ::recv(fd_, buf, sizeof(buf), 0);
        if (n == 0){
            if (err) *err = "the tag closed the link";
            return -1;
        }
        if (n < 0){
            if (errno == EAGAIN || errno == EINTR) return 0;
            if (err) *err = linkError(errno, "read");
            return -1;
        }
        pdu.assign(buf, buf + n);
        return static_cast<int>(n);
    }

    void     sleepMs(int ms) override { sleepFor(ms); }
    uint32_t nowMs() override { return monotonicMs(); }

private:
    static std::string linkError(int e, const char* what){
        if (e == ENOTCONN || e == ECONNRESET || e == EPIPE) return "the Bluetooth link dropped";
        return errnoText(what, e);
    }
    int fd_;
};

// The connected tag: the socket, the GATT client on it
class LinuxTransport : public Transport {
public:
    LinuxTransport(int fd, Protocol protocol, const LogFn& log): link_(fd), client_(link_, log, protocol) {}
    bool open(std::string* err){ return client_.open(err); }

    int  maxWriteSize() const override { return client_.maxWriteSize(); }
    bool writeCommand(const uint8_t* d, size_t n, std::string* err) override { return client_.writeCommand(d, n, err); }
    bool writeImage(const uint8_t* d, size_t n, std::string* err) override { return client_.writeImage(d, n, err); }
    int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) override {
        return client_.readNotification(out, timeoutMs, err);
    }
    void     discardPending() override { client_.discardPending(); }
    void     sleepMs(int ms) override { link_.sleepMs(ms); }
    uint32_t nowMs() override { return link_.nowMs(); }

private:
    SocketLink link_;
    GattClient client_;
};

// The controller heard the tag but did not set the link up. The kernel turns HCI statuses it has no errno for into
// ENOSYS (bt_to_errno), among them 0x3E "connection failed to be established": the first send from the CardputerZero
// to a PSJ-213 failed so (2026-12-24, "Function not implemented"), and the next attempt went through.
bool linkSetupFailed(int e){
    return e == ENOSYS || e == ECONNABORTED || e == ECONNRESET || e == EIO;
}

// One L2CAP ATT connection attempt: the socket, or -1 with errno-like `e`
int connectAtt(uint64_t address, uint8_t type, int timeoutMs, int& e){
    const int fd = ::socket(kAfBluetooth, SOCK_SEQPACKET | SOCK_CLOEXEC | SOCK_NONBLOCK, kProtoL2cap);
    if (fd < 0){
        e = errno;
        return -1;
    }
    SockaddrL2 local;
    memset(&local, 0, sizeof(local));
    local.family = kAfBluetooth;
    local.cid = toLe16(kCidAtt);
    local.bdaddrType = kLePublic;   // the controller's own address, as BlueZ's btgatt-client binds
    if (::bind(fd, reinterpret_cast<sockaddr*>(&local), sizeof(local)) != 0){
        e = errno;
        ::close(fd);
        return -1;
    }
    SockaddrL2 remote;
    memset(&remote, 0, sizeof(remote));
    remote.family = kAfBluetooth;
    remote.cid = toLe16(kCidAtt);
    for (int i = 0; i < 6; i++) remote.bdaddr[i] = static_cast<uint8_t>(address >> (8 * i));
    remote.bdaddrType = type;
    if (::connect(fd, reinterpret_cast<sockaddr*>(&remote), sizeof(remote)) != 0 && errno != EINPROGRESS){
        e = errno;
        ::close(fd);
        return -1;
    }
    pollfd p = {fd, POLLOUT, 0};
    const int r = ::poll(&p, 1, timeoutMs);
    if (r <= 0){
        e = r == 0 ? ETIMEDOUT : errno;
        ::close(fd);   // also cancels the pending LE connection
        return -1;
    }
    int soError = 0;
    socklen_t len = sizeof(soError);
    if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &soError, &len) != 0) soError = errno;
    if (soError){
        e = soError;
        ::close(fd);
        return -1;
    }
    return fd;
}

}  // namespace

std::string permissionHint(){
    char path[512];
    const ssize_t n = ::readlink("/proc/self/exe", path, sizeof(path) - 1);
    const std::string exe = n > 0 ? std::string(path, static_cast<size_t>(n)) : "the program";
    return "permission denied for Bluetooth: run as root, or give the program the capabilities once:\n"
           "  sudo setcap cap_net_admin,cap_net_raw+ep " + exe;
}

bool LinuxBle::controller(int fd, std::string* err){
    Mgmt m;
    m.fd = fd;
    uint8_t status = 0;
    std::vector<uint8_t> rest;
    bool ok = true;
    if (index_ < 0){
        ok = m.call(mgmt::ReadIndexList, mgmt::NoIndex, {}, status, &rest, err);
        std::vector<uint16_t> list;
        if (ok && (status != 0 || !mgmt::parseIndexList(rest, list) || list.empty())){
            if (err) *err = "no Bluetooth controller found (is the adapter present and its driver loaded?)";
            ok = false;
        }
        if (ok) index_ = list[0];
    }
    uint32_t settings = 0;
    uint64_t own = 0;
    if (ok){
        ok = m.call(mgmt::ReadInfo, static_cast<uint16_t>(index_), {}, status, &rest, err);
        if (ok && (status != 0 || !mgmt::parseInfo(rest, own, settings))){
            char b[96];
            snprintf(b, sizeof(b), "no Bluetooth controller hci%d (%s)", index_, mgmt::statusName(status).c_str());
            if (err) *err = b;
            ok = false;
        }
    }
    if (ok && !(settings & mgmt::SettingPowered)){
        const std::string blocked = rfkillBlock();
        if (!blocked.empty()){
            if (err) *err = blocked;
            ok = false;
        } else {
            char b[48];
            snprintf(b, sizeof(b), "hci%d is off: powering it on", index_);
            log(b);
            ok = m.call(mgmt::SetPowered, static_cast<uint16_t>(index_), {1}, status, nullptr, err);
            if (ok && status != 0){
                if (err){
                    if (status == mgmt::StatusRfkilled) *err = "Bluetooth is blocked by rfkill: run  rfkill unblock bluetooth";
                    else if (status == mgmt::StatusPermissionDenied) *err = permissionHint();
                    else *err = "cannot power the Bluetooth controller on: " + mgmt::statusName(status);
                }
                ok = false;
            }
        }
    }
    m.fd = -1;   // borrowed
    return ok;
}

bool LinuxBle::openControl(int& fd, std::string* err){
    Mgmt m;
    if (!m.open(err)) return false;
    fd = m.fd;
    m.fd = -1;   // the caller owns it now
    if (!controller(fd, err)){
        ::close(fd);
        fd = -1;
        return false;
    }
    return true;
}

bool LinuxBle::scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
                    std::string* err){
    found.clear();
    Mgmt m;
    if (!openControl(m.fd, err)) return false;
    const uint16_t index = static_cast<uint16_t>(index_);
    std::vector<FoundTag> all;
    bool stop = false;

    auto onEvent = [&](const mgmt::Event& ev){
        if (ev.code != mgmt::DeviceFound || ev.index != index || stop) return;
        mgmt::DeviceFoundEvent df;
        if (!mgmt::parseDeviceFound(ev.params, df)) return;
        if (df.addressType != mgmt::AddrLePublic && df.addressType != mgmt::AddrLeRandom) return;
        FoundTag* t = nullptr;
        for (FoundTag& have : all){
            if (have.address == df.address) t = &have;
        }
        if (!t){
            all.push_back(FoundTag());
            t = &all.back();
            t->address = df.address;
        }
        t->randomAddress = df.addressType == mgmt::AddrLeRandom;
        t->rssi = df.rssi;
        mgmt::mergeAdvertising(df.eir.data(), df.eir.size(), *t);
        if (mgmt::looksLikeTag(*t) && onTag && !onTag(*t)) stop = true;
    };

    uint8_t status = 0;
    if (!m.call(mgmt::StartDiscovery, index, {mgmt::DiscoveryLe}, status, nullptr, err, onEvent)) return false;
    bool started = status == 0;
    if (status == mgmt::StatusBusy){
        log("another program is already scanning; listening to its results");
    } else if (status == mgmt::StatusPermissionDenied){
        if (err) *err = permissionHint();
        return false;
    } else if (status != 0){
        if (err){
            if (status == mgmt::StatusRfkilled) *err = "Bluetooth is blocked by rfkill: run  rfkill unblock bluetooth";
            else *err = "cannot start a Bluetooth scan: " + mgmt::statusName(status);
        }
        return false;
    }

    const uint32_t t0 = monotonicMs();
    const int total = seconds * 1000;
    mgmt::Event ev;
    while (!stop){
        const int left = total - static_cast<int>(monotonicMs() - t0);
        if (left <= 0) break;
        const int r = m.readEvent(ev, left, err);
        if (r < 0) return false;
        if (r == 0) continue;
        if (ev.code == mgmt::Discovering && ev.index == index && ev.params.size() >= 2 && ev.params[1] == 0 && started){
            // The kernel ends an LE discovery after about 10 s: start another
            uint8_t s2 = 0;
            std::string e2;
            if (!m.call(mgmt::StartDiscovery, index, {mgmt::DiscoveryLe}, s2, nullptr, &e2, onEvent) || s2 != 0) started = false;
            continue;
        }
        onEvent(ev);
    }
    if (started){
        std::string ignored;
        m.call(mgmt::StopDiscovery, index, {mgmt::DiscoveryLe}, status, nullptr, &ignored, onEvent);
    }
    for (const FoundTag& t : all){
        if (mgmt::looksLikeTag(t)) found.push_back(t);
    }
    return true;
}

std::unique_ptr<Transport> LinuxBle::connect(uint64_t address, bool random, Protocol protocol, const LogFn& log,
                                             std::string* err){
    const uint8_t first = random ? kLeRandom : kLePublic;
    const uint8_t types[2] = {first, first == kLeRandom ? kLePublic : kLeRandom};
    const int timeouts[2] = {connectTimeoutMs, fallbackTimeoutMs};
    int fd = -1, e = 0;
    bool retried = false, again = false;
    for (int i = 0; i < 2 && fd < 0; i++){
        if (i && !again && log) log(std::string("no answer as a ") + (types[0] == kLeRandom ? "random" : "public") +
                          " address; trying it as " + (types[1] == kLeRandom ? "random" : "public"));
        again = false;
        fd = connectAtt(address, types[i], timeouts[i], e);
        if (fd >= 0) break;
        if (e == EPERM || e == EACCES){
            if (err) *err = permissionHint();
            return nullptr;
        }
        if (e == EAFNOSUPPORT || e == EPROTONOSUPPORT){
            if (err) *err = "this kernel has no Bluetooth L2CAP support";
            return nullptr;
        }
        // The radio heard the tag but the link was not set up: try the same address once more
        if (linkSetupFailed(e) && !retried){
            retried = again = true;
            if (log) log("the link was not set up (" + std::string(strerror(e)) + "); trying again");
            sleepFor(300);
            i--;
            continue;
        }
        // Only a silent tag is worth a second try with the other address type
        if (e != ETIMEDOUT && e != EHOSTDOWN && e != EHOSTUNREACH && e != ECONNREFUSED) break;
    }
    if (fd < 0){
        if (err){
            if (e == ETIMEDOUT || e == EHOSTDOWN || e == EHOSTUNREACH)
                *err = "could not connect to " + formatAddress(address) +
                       ": is the tag near, and not connected to another device (a phone, a browser)?";
            else if (e == EBUSY || e == EALREADY)
                *err = "the controller is busy with another connection to " + formatAddress(address) +
                       " (bluetoothd may be connected to it: bluetoothctl disconnect " + formatAddress(address) + ")";
            else if (linkSetupFailed(e))
                *err = "could not connect to " + formatAddress(address) + ": the link was not set up, twice (" +
                       errnoText("the kernel said", e) + "). Try again, closer to the tag";
            else
                *err = errnoText(("connect to " + formatAddress(address)).c_str(), e);
        }
        return nullptr;
    }
    std::unique_ptr<LinuxTransport> t(new LinuxTransport(fd, protocol, log));
    if (!t->open(err)) return nullptr;
    return std::unique_ptr<Transport>(t.release());
}

bool LinuxBle::closeLink(uint64_t address, bool random, std::string* err){
    Mgmt m;
    if (!openControl(m.fd, err)) return false;
    const uint16_t index = static_cast<uint16_t>(index_);
    const uint32_t t0 = monotonicMs();
    uint8_t status = 0;
    std::vector<uint8_t> rest;
    std::vector<mgmt::Connection> conns;
    for (;;){
        if (!m.call(mgmt::GetConnections, index, {}, status, &rest, err)) return false;
        bool up = false;
        if (status == 0 && mgmt::parseConnections(rest, conns)){
            for (const mgmt::Connection& c : conns){
                if (c.address == address) up = true;
            }
        }
        if (!up) return true;
        if (static_cast<int>(monotonicMs() - t0) >= closeWaitMs) break;
        sleepFor(200);
    }
    // Another holder (bluetoothd) keeps the link up: the tag only refreshes
    // when it goes down
    log("the link is still up after the socket closed: disconnecting");
    if (!m.call(mgmt::Disconnect, index, mgmt::addressParam(address, random ? mgmt::AddrLeRandom : mgmt::AddrLePublic),
                status, nullptr, err)){
        return false;
    }
    if (status == 0 || status == mgmt::StatusNotConnected) return true;
    if (err) *err = "could not close the link (the tag refreshes when it closes): " + mgmt::statusName(status);
    return false;
}

}  // namespace eptag
