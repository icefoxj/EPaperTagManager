#include "att_sim.h"

namespace eptag {

namespace {

// The attribute table
enum : uint16_t {
    kGap = 0x0001, kGapEnd = 0x0003, kNameDecl = 0x0002, kName = 0x0003,
    kService = 0x0010, kCommandDecl = 0x0011, kCommand = 0x0012, kCccd = 0x0013, kImageDecl = 0x0014, kImage = 0x0015,
    kServiceEnd = 0x0015,
};

inline uint16_t le16(const uint8_t* p){ return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline void put16(std::vector<uint8_t>& v, uint16_t x){
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}

struct Decl {
    uint16_t handle, value, uuid;
    uint8_t  props;
    bool     wide;   // a 128-bit UUID
};

}  // namespace

SimGattServer::SimGattServer(SimulatedTag& tag, const SimGattOptions& o): tag_(tag), o_(o) {
    if (o_.askMtuFirst){
        std::vector<uint8_t> req = {att::MtuReq};
        put16(req, 185);
        out_.push_back(req);
    }
}

void SimGattServer::putUuid(std::vector<uint8_t>& v, uint16_t u) const {
    if (!o_.uuid128){
        put16(v, u);
        return;
    }
    static const uint8_t base[12] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00};
    v.insert(v.end(), base, base + 12);
    put16(v, u);
    v.push_back(0);
    v.push_back(0);
}

void SimGattServer::error(uint8_t op, uint16_t handle, uint8_t code){
    std::vector<uint8_t> e = {att::ErrorRsp, op};
    put16(e, handle);
    e.push_back(code);
    reply(e);
}

void SimGattServer::pullNotifications(){
    std::vector<uint8_t> note;
    while (tag_.readNotification(note, 0, nullptr) > 0){
        if (!notifying_) continue;   // the CCCD was never written: the client hears nothing
        std::vector<uint8_t> n = {att::Notify};
        put16(n, kCommand);
        n.insert(n.end(), note.begin(), note.end());
        reply(n);
    }
}

bool SimGattServer::send(const uint8_t* p, size_t n, std::string* err){
    (void)err;
    if (n == 0) return true;
    const uint8_t op = p[0];
    switch (op){
        case att::MtuReq: {
            std::vector<uint8_t> r = {att::MtuRsp};
            put16(r, static_cast<uint16_t>(o_.serverMtu));
            reply(r);
            break;
        }
        case att::MtuRsp:
            answered_++;
            break;
        case att::ReadByGroupReq: {
            if (n < 7) return true;
            const uint16_t start = le16(p + 1), end = le16(p + 3);
            // GAP (always 16-bit), then the tag's service
            struct Svc {
                uint16_t start, end, uuid;
                bool     wide;
            } svcs[2] = {{kGap, kGapEnd, 0x1800, false}, {kService, kServiceEnd, o_.serviceUuid, o_.uuid128}};
            std::vector<uint8_t> r = {att::ReadByGroupRsp, 0};
            int len = 0;
            for (const Svc& s : svcs){
                if (s.start < start || s.start > end) continue;
                const int l = s.wide ? 20 : 6;
                if (len && l != len) break;   // one UUID size per response
                len = l;
                put16(r, s.start);
                put16(r, s.end);
                if (s.wide) putUuid(r, s.uuid);
                else put16(r, s.uuid);
            }
            if (!len) error(op, start, att::ErrAttributeNotFound);
            else {
                r[1] = static_cast<uint8_t>(len);
                reply(r);
            }
            break;
        }
        case att::ReadByTypeReq: {
            if (n < 7) return true;
            const uint16_t start = le16(p + 1), end = le16(p + 3), type = le16(p + 5);
            if (type != att::Characteristic){
                error(op, start, att::ErrAttributeNotFound);
                break;
            }
            const Decl decls[3] = {{kNameDecl, kName, 0x2A00, 0x02, false},
                                   {kCommandDecl, kCommand, static_cast<uint16_t>(o_.serviceUuid + 1), o_.commandProps, o_.uuid128},
                                   {kImageDecl, kImage, static_cast<uint16_t>(o_.serviceUuid + 2), o_.imageProps, o_.uuid128}};
            std::vector<uint8_t> r = {att::ReadByTypeRsp, 0};
            int len = 0;
            for (const Decl& d : decls){
                if (d.handle < start || d.handle > end) continue;
                const int l = d.wide ? 21 : 7;
                if ((len && l != len) || static_cast<int>(r.size()) + l > 23) break;   // as an MTU of 23 would
                len = l;
                put16(r, d.handle);
                r.push_back(d.props);
                put16(r, d.value);
                if (d.wide) putUuid(r, d.uuid);
                else put16(r, d.uuid);
            }
            if (!len) error(op, start, att::ErrAttributeNotFound);
            else {
                r[1] = static_cast<uint8_t>(len);
                reply(r);
            }
            break;
        }
        case att::FindInfoReq: {
            if (n < 5) return true;
            const uint16_t start = le16(p + 1), end = le16(p + 3);
            if (start <= kCccd && kCccd <= end){
                std::vector<uint8_t> r = {att::FindInfoRsp, 1};
                put16(r, kCccd);
                put16(r, att::Cccd);
                reply(r);
            } else {
                error(op, start, att::ErrAttributeNotFound);
            }
            break;
        }
        case att::WriteReq:
        case att::WriteCmd: {
            if (n < 3) return true;
            const uint16_t handle = le16(p + 1);
            const uint8_t* v = p + 3;
            const size_t vn = n - 3;
            const bool req = op == att::WriteReq;
            if (req) writeReqs_++;
            else writeCmds_++;
            if (vn > static_cast<size_t>(o_.serverMtu - 3)){
                if (req) error(op, handle, 0x0D);
                break;
            }
            if (handle == kCccd){
                notifying_ = vn >= 1 && (v[0] & 1);
                if (req) reply({att::WriteRsp});
                break;
            }
            const uint8_t props = handle == kCommand ? o_.commandProps : handle == kImage ? o_.imageProps : 0;
            const uint8_t needed = req ? att::PropWrite : att::PropWriteNoRsp;
            if (!(props & needed)){
                if (req) error(op, handle, 0x03);   // write not permitted
                break;
            }
            if (handle == kCommand) tag_.writeCommand(v, vn, nullptr);
            else tag_.writeImage(v, vn, nullptr);
            if (o_.notifyBeforeWriteRsp) pullNotifications();
            if (req) reply({att::WriteRsp});
            pullNotifications();
            break;
        }
        case att::Confirm:
            break;
        default:
            if (op & 0x40) break;   // a command: never answered
            error(op, n >= 3 ? le16(p + 1) : 0, att::ErrRequestNotSupported);
            break;
    }
    return true;
}

int SimGattServer::receive(std::vector<uint8_t>& pdu, int timeoutMs, std::string* err){
    (void)err;
    if (out_.empty()){
        now_ += static_cast<uint32_t>(timeoutMs > 0 ? timeoutMs : 0);
        return 0;
    }
    pdu = out_.front();
    out_.pop_front();
    return static_cast<int>(pdu.size());
}

}  // namespace eptag

namespace eptag {

namespace {

// The simulated tag, its GATT server and our client, as one Transport
class SimTransport : public Transport {
public:
    SimTransport(SimBle& owner, const LogFn& log)
        : owner_(owner), tag_(owner.tagOptions), server_(tag_, owner.gattOptions), client_(server_, log) {}
    ~SimTransport() override {
        owner_.lastReceived = tag_.received();
        owner_.lastPartLengths = tag_.partLengths();
    }
    bool open(std::string* err){ return client_.open(err); }

    int  maxWriteSize() const override { return client_.maxWriteSize(); }
    bool writeCommand(const uint8_t* d, size_t n, std::string* err) override { return client_.writeCommand(d, n, err); }
    bool writeImage(const uint8_t* d, size_t n, std::string* err) override { return client_.writeImage(d, n, err); }
    int  readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err) override {
        return client_.readNotification(out, timeoutMs, err);
    }
    void     discardPending() override { client_.discardPending(); }
    void     sleepMs(int ms) override { server_.sleepMs(ms); }
    uint32_t nowMs() override { return server_.nowMs(); }

private:
    SimBle&       owner_;
    SimulatedTag  tag_;
    SimGattServer server_;
    GattClient    client_;
};

}  // namespace

bool SimBle::scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
                  std::string* err){
    (void)seconds;
    (void)err;
    found.clear();
    for (const FoundTag& t : tags){
        found.push_back(t);
        if (onTag && !onTag(t)) break;
    }
    return true;
}

std::unique_ptr<Transport> SimBle::connect(uint64_t address, bool random, const LogFn& log, std::string* err){
    (void)address;
    (void)random;
    connects++;
    std::unique_ptr<SimTransport> t(new SimTransport(*this, log));
    if (!t->open(err)) return nullptr;
    return std::unique_ptr<Transport>(t.release());
}

bool SimBle::closeLink(uint64_t address, bool random, std::string* err){
    (void)address;
    (void)random;
    (void)err;
    closes++;
    return true;
}

}  // namespace eptag
