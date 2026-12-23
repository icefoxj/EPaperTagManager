#include "att_sim.h"

namespace eptag {

namespace {

// The attribute table. PickSmart: FEF1 (0x0011/0x0012) + CCCD 0x0013, FEF2
// (0x0014/0x0015). XTE: write (0x0011/0x0012), notify (0x0013/0x0014) + CCCD 0x0015.
enum : uint16_t {
    kGap = 0x0001, kGapEnd = 0x0003, kNameDecl = 0x0002, kName = 0x0003,
    kService = 0x0010, kServiceEnd = 0x0015,
};

inline uint16_t le16(const uint8_t* p){ return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline void put16(std::vector<uint8_t>& v, uint16_t x){
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}

}  // namespace

SimGattServer::SimGattServer(Transport& tag, Protocol protocol, const SimGattOptions& o): tag_(tag), protocol_(protocol), o_(o) {
    if (protocol_ == Protocol::Xte){
        attrs_[0] = {0x0011, 0x0012, o_.xteWriteProps};
        attrs_[1] = {0x0013, 0x0014, o_.xteNotifyProps};
        cccd_ = 0x0015;
        notifyHandle_ = 0x0014;
    } else {
        attrs_[0] = {0x0011, 0x0012, o_.commandProps};
        attrs_[1] = {0x0014, 0x0015, o_.imageProps};
        cccd_ = 0x0013;
        notifyHandle_ = 0x0012;
    }
    if (o_.askMtuFirst){
        std::vector<uint8_t> req = {att::MtuReq};
        put16(req, 185);
        out_.push_back(req);
    }
}

void SimGattServer::putUuid(std::vector<uint8_t>& v, int which) const {
    if (protocol_ == Protocol::Xte){
        const uint8_t* u = which < 0 ? xte::kServiceUuid : which == 0 ? xte::kWriteUuid : xte::kNotifyUuid;
        v.insert(v.end(), u, u + 16);
        return;
    }
    const uint16_t u = static_cast<uint16_t>(o_.serviceUuid + (which < 0 ? 0 : which + 1));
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
        put16(n, notifyHandle_);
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
                uint16_t start, end;
                bool     gap, wide;
            } svcs[2] = {{kGap, kGapEnd, true, false}, {kService, kServiceEnd, false, wide()}};
            std::vector<uint8_t> r = {att::ReadByGroupRsp, 0};
            int len = 0;
            for (const Svc& s : svcs){
                if (s.start < start || s.start > end) continue;
                const int l = s.wide ? 20 : 6;
                if (len && l != len) break;   // one UUID size per response
                len = l;
                put16(r, s.start);
                put16(r, s.end);
                if (s.gap) put16(r, 0x1800);
                else putUuid(r, -1);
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
            // The device name (GAP), then the service's two characteristics
            struct Decl {
                uint16_t handle, value;
                uint8_t  props;
                int      which;   // -1: the device name
            } decls[3] = {{kNameDecl, kName, 0x02, -1},
                          {attrs_[0].decl, attrs_[0].value, attrs_[0].props, 0},
                          {attrs_[1].decl, attrs_[1].value, attrs_[1].props, 1}};
            std::vector<uint8_t> r = {att::ReadByTypeRsp, 0};
            int len = 0;
            for (const Decl& d : decls){
                if (d.handle < start || d.handle > end) continue;
                const bool w = d.which >= 0 && wide();
                const int l = w ? 21 : 7;
                if ((len && l != len) || static_cast<int>(r.size()) + l > 23) break;   // as an MTU of 23 would
                len = l;
                put16(r, d.handle);
                r.push_back(d.props);
                put16(r, d.value);
                if (d.which < 0) put16(r, 0x2A00);
                else putUuid(r, d.which);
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
            if (start <= cccd_ && cccd_ <= end){
                std::vector<uint8_t> r = {att::FindInfoRsp, 1};
                put16(r, cccd_);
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
            if (handle == cccd_){
                notifying_ = vn >= 1 && (v[0] & 1);
                if (req) reply({att::WriteRsp});
                break;
            }
            const uint8_t props = handle == attrs_[0].value ? attrs_[0].props : handle == attrs_[1].value ? attrs_[1].props : 0;
            const uint8_t needed = req ? att::PropWrite : att::PropWriteNoRsp;
            if (!(props & needed)){
                if (req) error(op, handle, 0x03);   // write not permitted
                break;
            }
            if (handle == attrs_[0].value) tag_.writeCommand(v, vn, nullptr);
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
    SimTransport(SimBle& owner, Protocol protocol, const LogFn& log)
        : owner_(owner), protocol_(protocol), tag_(owner.tagOptions), xteTag_(owner.xteOptions),
          server_(protocol == Protocol::Xte ? static_cast<Transport&>(xteTag_) : static_cast<Transport&>(tag_), protocol,
                  owner.gattOptions),
          client_(server_, log, protocol) {}
    ~SimTransport() override {
        owner_.lastProtocol = protocol_;
        if (protocol_ == Protocol::Xte){
            owner_.lastReceived = xteTag_.received();
            owner_.lastPartLengths.clear();
        } else {
            owner_.lastReceived = tag_.received();
            owner_.lastPartLengths = tag_.partLengths();
        }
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
    SimBle&         owner_;
    Protocol        protocol_;
    SimulatedTag    tag_;
    SimulatedXteTag xteTag_;
    SimGattServer   server_;
    GattClient      client_;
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

std::unique_ptr<Transport> SimBle::connect(uint64_t address, bool random, Protocol protocol, const LogFn& log,
                                           std::string* err){
    (void)address;
    (void)random;
    connects++;
    std::unique_ptr<SimTransport> t(new SimTransport(*this, protocol, log));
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
