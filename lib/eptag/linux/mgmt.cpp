#include "mgmt.h"

#include <stdio.h>

namespace eptag {
namespace mgmt {

namespace {
inline uint16_t le16(const uint8_t* p){ return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline uint32_t le32(const uint8_t* p){
    return p[0] | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 | static_cast<uint32_t>(p[3]) << 24;
}
inline uint64_t addr48(const uint8_t* p){
    uint64_t a = 0;
    for (int i = 5; i >= 0; i--) a = a << 8 | p[i];   // little-endian on the wire
    return a;
}
inline void put16(std::vector<uint8_t>& v, uint16_t x){
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}
}  // namespace

std::string statusName(uint8_t s){
    const char* n = nullptr;
    switch (s){
        case 0x00: n = "success"; break;
        case 0x01: n = "unknown command"; break;
        case 0x02: n = "not connected"; break;
        case 0x03: n = "failed"; break;
        case 0x04: n = "connect failed"; break;
        case 0x05: n = "authentication failed"; break;
        case 0x06: n = "not paired"; break;
        case 0x07: n = "no resources"; break;
        case 0x08: n = "timeout"; break;
        case 0x09: n = "already connected"; break;
        case 0x0A: n = "busy"; break;
        case 0x0B: n = "rejected"; break;
        case 0x0C: n = "not supported"; break;
        case 0x0D: n = "invalid parameters"; break;
        case 0x0E: n = "disconnected"; break;
        case 0x0F: n = "not powered"; break;
        case 0x10: n = "cancelled"; break;
        case 0x11: n = "invalid index"; break;
        case 0x12: n = "blocked through rfkill"; break;
        case 0x13: n = "already paired"; break;
        case 0x14: n = "permission denied"; break;
        default: break;
    }
    char b[48];
    snprintf(b, sizeof(b), "%s (0x%02X)", n ? n : "status", s);
    return b;
}

std::vector<uint8_t> command(uint16_t opcode, uint16_t index, const std::vector<uint8_t>& params){
    std::vector<uint8_t> v;
    v.reserve(6 + params.size());
    put16(v, opcode);
    put16(v, index);
    put16(v, static_cast<uint16_t>(params.size()));
    v.insert(v.end(), params.begin(), params.end());
    return v;
}

std::vector<uint8_t> addressParam(uint64_t a, uint8_t type){
    std::vector<uint8_t> v;
    for (int i = 0; i < 6; i++) v.push_back(static_cast<uint8_t>(a >> (8 * i)));
    v.push_back(type);
    return v;
}

bool parseEvent(const uint8_t* d, size_t n, Event& out){
    if (n < 6) return false;
    const uint16_t len = le16(d + 4);
    if (n < 6u + len) return false;
    out.code = le16(d);
    out.index = le16(d + 2);
    out.params.assign(d + 6, d + 6 + len);
    return true;
}

bool parseReply(const Event& e, uint16_t& opcode, uint8_t& status, std::vector<uint8_t>* rest){
    if ((e.code != CommandComplete && e.code != CommandStatus) || e.params.size() < 3) return false;
    opcode = le16(e.params.data());
    status = e.params[2];
    if (rest) rest->assign(e.params.begin() + 3, e.params.end());
    return true;
}

bool parseIndexList(const std::vector<uint8_t>& r, std::vector<uint16_t>& out){
    out.clear();
    if (r.size() < 2) return false;
    const size_t count = le16(r.data());
    if (r.size() < 2 + 2 * count) return false;
    for (size_t i = 0; i < count; i++) out.push_back(le16(&r[2 + 2 * i]));
    return true;
}

bool parseInfo(const std::vector<uint8_t>& r, uint64_t& address, uint32_t& current){
    // address 6, version 1, manufacturer 2, supported settings 4, current settings 4, ...
    if (r.size() < 17) return false;
    address = addr48(r.data());
    current = le32(&r[13]);
    return true;
}

bool parseConnections(const std::vector<uint8_t>& r, std::vector<Connection>& out){
    out.clear();
    if (r.size() < 2) return false;
    const size_t count = le16(r.data());
    if (r.size() < 2 + 7 * count) return false;
    for (size_t i = 0; i < count; i++){
        Connection c;
        c.address = addr48(&r[2 + 7 * i]);
        c.type = r[2 + 7 * i + 6];
        out.push_back(c);
    }
    return true;
}

bool parseDeviceFound(const std::vector<uint8_t>& p, DeviceFoundEvent& out){
    // address 6, type 1, rssi 1 (signed), flags 4, eir length 2, eir
    if (p.size() < 14) return false;
    const size_t eirLen = le16(&p[12]);
    if (p.size() < 14 + eirLen) return false;
    out.address = addr48(p.data());
    out.addressType = p[6];
    out.rssi = static_cast<int8_t>(p[7]);
    out.flags = le32(&p[8]);
    out.eir.assign(p.begin() + 14, p.begin() + 14 + static_cast<long>(eirLen));
    return true;
}

void mergeAdvertising(const uint8_t* ad, size_t n, FoundTag& t){
    size_t i = 0;
    while (i < n){
        const size_t len = ad[i];
        if (len == 0) break;            // the rest is padding
        if (i + 1 + len > n) break;     // truncated: ignore it
        const uint8_t type = ad[i + 1];
        const uint8_t* v = ad + i + 2;
        const size_t vn = len - 1;
        switch (type){
            case 0x08:   // shortened local name: kept only when there is no complete one
                if (t.name.empty()) t.name.assign(reinterpret_cast<const char*>(v), vn);
                break;
            case 0x09:   // complete local name
                t.name.assign(reinterpret_cast<const char*>(v), vn);
                break;
            case 0x02:
            case 0x03:   // 16-bit service UUIDs
                for (size_t k = 0; k + 1 < vn; k += 2){
                    const uint16_t u = le16(v + k);
                    for (uint16_t s : kServiceShortIds){
                        if (u == s) t.hasService = true;
                    }
                }
                break;
            case 0xFF:   // manufacturer data: company id, then the tag's bytes
                if (vn >= 2 && le16(v) == kManufacturerId){
                    Advertisement a;
                    if (parseAdvertisement(v + 2, vn - 2, a)){
                        t.advert = a;
                        t.hasAdvert = true;
                    }
                } else if (vn >= 2 && le16(v) == kXteManufacturerId){
                    // A Poshiji tag alternates its record with "ff 01": the parser rejects that one
                    XteAdvertisement x;
                    if (parseXteAdvertisement(v + 2, vn - 2, x)){
                        t.xte = x;
                        t.hasXte = true;
                    }
                }
                break;
            default:
                break;
        }
        i += 1 + len;
    }
}

bool looksLikeTag(const FoundTag& t){
    return isTagName(t.name) || t.hasAdvert || t.hasService || t.hasXte;
}

}  // namespace mgmt
}  // namespace eptag
