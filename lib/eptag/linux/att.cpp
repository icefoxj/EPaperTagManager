#include "att.h"

#include <stdio.h>
#include <string.h>

namespace eptag {

namespace att {

std::string errorName(uint8_t code){
    const char* n = nullptr;
    switch (code){
        case 0x01: n = "invalid handle"; break;
        case 0x02: n = "read not permitted"; break;
        case 0x03: n = "write not permitted"; break;
        case 0x04: n = "invalid PDU"; break;
        case 0x05: n = "insufficient authentication"; break;
        case 0x06: n = "request not supported"; break;
        case 0x07: n = "invalid offset"; break;
        case 0x08: n = "insufficient authorization"; break;
        case 0x0A: n = "attribute not found"; break;
        case 0x0D: n = "invalid attribute value length"; break;
        case 0x0E: n = "unlikely error"; break;
        case 0x0F: n = "insufficient encryption"; break;
        case 0x11: n = "insufficient resources"; break;
        default: break;
    }
    char s[64];
    snprintf(s, sizeof(s), "%s (0x%02X)", n ? n : code >= 0x80 ? "application error" : "ATT error", code);
    return s;
}

bool uuid16(const uint8_t* u, size_t n, uint16_t& out){
    if (n == 2){
        out = static_cast<uint16_t>(u[0] | u[1] << 8);
        return true;
    }
    // 0000xxxx-0000-1000-8000-00805F9B34FB, little-endian on the air
    static const uint8_t base[12] = {0xFB, 0x34, 0x9B, 0x5F, 0x80, 0x00, 0x00, 0x80, 0x00, 0x10, 0x00, 0x00};
    if (n != 16 || memcmp(u, base, 12) != 0 || u[14] != 0 || u[15] != 0) return false;
    out = static_cast<uint16_t>(u[12] | u[13] << 8);
    return true;
}

}  // namespace att

namespace {

inline uint16_t le16(const uint8_t* p){ return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline void put16(std::vector<uint8_t>& v, uint16_t x){
    v.push_back(static_cast<uint8_t>(x));
    v.push_back(static_cast<uint8_t>(x >> 8));
}

bool isRequest(uint8_t op){
    // Requests a server answers; commands (bit 6) and notifications are not answered
    switch (op){
        case 0x02: case 0x04: case 0x06: case 0x08: case 0x0A: case 0x0C: case 0x0E: case 0x10:
        case 0x12: case 0x16: case 0x18: case 0x20:
            return true;
        default:
            return false;
    }
}

}  // namespace

bool GattClient::handleUnsolicited(const std::vector<uint8_t>& pdu, std::string* err){
    const uint8_t op = pdu[0];
    if ((op == att::Notify || op == att::Indicate) && pdu.size() >= 3){
        if (op == att::Indicate){
            const uint8_t confirm = att::Confirm;
            if (!link_.send(&confirm, 1, err)) return true;
        }
        if (le16(&pdu[1]) == h_.notify) notes_.push_back(std::vector<uint8_t>(pdu.begin() + 3, pdu.end()));
        return true;
    }
    if (isRequest(op)){
        // The tag asking us something (we host no GATT server): answer, or
        // it would drop the link after the ATT timeout
        std::vector<uint8_t> rsp;
        if (op == att::MtuReq){
            rsp.push_back(att::MtuRsp);
            put16(rsp, kWantedMtu);
            if (pdu.size() >= 3){
                const int theirs = le16(&pdu[1]);
                const int m = theirs < kWantedMtu ? theirs : kWantedMtu;
                if (m >= 23) mtu_ = m;
            }
        } else {
            rsp.push_back(att::ErrorRsp);
            rsp.push_back(op);
            put16(rsp, pdu.size() >= 3 ? le16(&pdu[1]) : 0);
            rsp.push_back(att::ErrRequestNotSupported);
        }
        link_.send(rsp.data(), rsp.size(), err);
        return true;
    }
    return false;
}

bool GattClient::request(const std::vector<uint8_t>& pdu, uint8_t rspOpcode, std::vector<uint8_t>& rsp, uint8_t& attError,
                         std::string* err){
    attError = 0;
    if (!link_.send(pdu.data(), pdu.size(), err)) return false;
    const uint32_t start = link_.nowMs();
    for (;;){
        const int elapsed = static_cast<int>(link_.nowMs() - start);
        const int left = requestTimeoutMs - elapsed;
        int n = left > 0 ? link_.receive(rsp, left, err) : 0;
        if (n < 0) return false;
        if (n == 0){
            char m[96];
            snprintf(m, sizeof(m), "the tag did not answer ATT request 0x%02X in %d s", pdu[0], requestTimeoutMs / 1000);
            if (err) *err = m;
            return false;
        }
        if (rsp[0] == rspOpcode) return true;
        if (rsp[0] == att::ErrorRsp && rsp.size() >= 5 && rsp[1] == pdu[0]){
            attError = rsp[4];
            return true;
        }
        if (!handleUnsolicited(rsp, err)) log("ignored an unexpected ATT PDU " + packets::hex(rsp.data(), rsp.size()));
    }
}

bool GattClient::open(std::string* err){
    // 1. MTU: 247 is needed for 244-byte writes
    std::vector<uint8_t> req, rsp;
    uint8_t e = 0;
    req.push_back(att::MtuReq);
    put16(req, kWantedMtu);
    if (!request(req, att::MtuRsp, rsp, e, err)) return false;
    if (e == 0 && rsp.size() >= 3){
        const int theirs = le16(&rsp[1]);
        mtu_ = theirs < kWantedMtu ? theirs : kWantedMtu;
        if (mtu_ < 23) mtu_ = 23;
    } else {
        log("the tag refused the MTU exchange (" + att::errorName(e) + "); MTU 23");
        mtu_ = 23;
    }
    if (!findService(err) || !findCharacteristics(err) || !findCccd(err)) return false;

    // 2. Notifications on FEF1 (XTE: on the notify characteristic)
    const uint8_t on[2] = {0x01, 0x00};
    req.assign({att::WriteReq});
    put16(req, h_.cccd);
    req.insert(req.end(), on, on + 2);
    if (!request(req, att::WriteRsp, rsp, e, err)) return false;
    if (e){
        if (err) *err = "the tag refused to enable notifications: " + att::errorName(e);
        return false;
    }
    char m[200];
    if (h_.protocol == Protocol::Xte){
        snprintf(m, sizeof(m), "GATT: XTE service (0x%04X-0x%04X), write 0x%04X (props 0x%02X), notify 0x%04X (props "
                 "0x%02X), CCCD 0x%04X, MTU %d", h_.service, h_.serviceEnd, h_.command, h_.commandProps, h_.notify,
                 h_.notifyProps, h_.cccd, mtu_);
    } else {
        snprintf(m, sizeof(m), "GATT: service 0x%04X (0x%04X-0x%04X), commands 0x%04X (props 0x%02X), image 0x%04X "
                 "(props 0x%02X), CCCD 0x%04X, MTU %d", h_.serviceUuid, h_.service, h_.serviceEnd, h_.command,
                 h_.commandProps, h_.image, h_.imageProps, h_.cccd, mtu_);
    }
    log(m);
    return true;
}

bool GattClient::findService(std::string* err){
    // All primary services (Read By Group Type): finds the service whether it
    // is declared with a 16-bit or a 128-bit UUID
    struct Found {
        uint16_t uuid, start, end;   // uuid: 0 when the service has another 128-bit UUID (wide)
        uint8_t  wide[16];
    };
    std::vector<Found> services;
    uint16_t start = 0x0001;
    std::vector<uint8_t> req, rsp;
    for (int guard = 0; guard < 256; guard++){
        req.assign({att::ReadByGroupReq});
        put16(req, start);
        put16(req, 0xFFFF);
        put16(req, att::PrimaryService);
        uint8_t e = 0;
        if (!request(req, att::ReadByGroupRsp, rsp, e, err)) return false;
        if (e == att::ErrAttributeNotFound) break;
        if (e){
            if (err) *err = "service discovery failed: " + att::errorName(e);
            return false;
        }
        if (rsp.size() < 2 || rsp[1] < 6) break;
        const size_t len = rsp[1];
        uint16_t last = start;
        for (size_t i = 2; i + len <= rsp.size(); i += len){
            Found f;
            f.start = le16(&rsp[i]);
            f.end = le16(&rsp[i + 2]);
            uint16_t u = 0;
            f.uuid = att::uuid16(&rsp[i + 4], len - 4, u) ? u : 0;
            memset(f.wide, 0, sizeof(f.wide));
            if (len - 4 == 16) memcpy(f.wide, &rsp[i + 4], 16);
            services.push_back(f);
            last = f.end;
        }
        if (last == 0xFFFF || last < start) break;
        start = static_cast<uint16_t>(last + 1);
    }
    if (h_.protocol == Protocol::Xte){
        for (const Found& f : services){
            if (!f.uuid && memcmp(f.wide, xte::kServiceUuid, 16) == 0){
                h_.service = f.start;
                h_.serviceEnd = f.end;
                return true;
            }
        }
        if (err) *err = "the tag has no XTE service (00002760-08c2-11e1-9073-0e8ac72e1001): is it a Poshiji tag?";
        return false;
    }
    static const uint16_t wanted[3] = {0xFEF0, 0xFDF0, 0xFCF0};
    for (uint16_t w : wanted){
        for (const Found& f : services){
            if (f.uuid == w){
                h_.serviceUuid = w;
                h_.service = f.start;
                h_.serviceEnd = f.end;
                return true;
            }
        }
    }
    if (err) *err = "the tag has no service FEF0 (nor FDF0 or FCF0): is it a Gicisky/PICKSMART tag?";
    return false;
}

bool GattClient::findCharacteristics(std::string* err){
    uint16_t start = h_.service;
    std::vector<uint8_t> req, rsp;
    bool afterNotify = false;
    const bool xte = h_.protocol == Protocol::Xte;
    while (start <= h_.serviceEnd){
        req.assign({att::ReadByTypeReq});
        put16(req, start);
        put16(req, h_.serviceEnd);
        put16(req, att::Characteristic);
        uint8_t e = 0;
        if (!request(req, att::ReadByTypeRsp, rsp, e, err)) return false;
        if (e == att::ErrAttributeNotFound) break;
        if (e){
            if (err) *err = "characteristic discovery failed: " + att::errorName(e);
            return false;
        }
        if (rsp.size() < 2 || rsp[1] < 7) break;
        const size_t len = rsp[1];
        uint16_t last = start;
        for (size_t i = 2; i + len <= rsp.size(); i += len){
            const uint16_t decl = le16(&rsp[i]);
            const uint8_t props = rsp[i + 2];
            const uint16_t value = le16(&rsp[i + 3]);
            last = decl;
            if (afterNotify && !nextDecl_) nextDecl_ = decl;
            if (xte){
                if (len - 5 != 16) continue;
                if (memcmp(&rsp[i + 5], xte::kWriteUuid, 16) == 0){
                    h_.command = h_.image = value;
                    h_.commandProps = h_.imageProps = props;
                } else if (memcmp(&rsp[i + 5], xte::kNotifyUuid, 16) == 0){
                    h_.notify = value;
                    h_.notifyProps = props;
                    afterNotify = true;
                }
                continue;
            }
            uint16_t u = 0;
            if (!att::uuid16(&rsp[i + 5], len - 5, u)) continue;
            if (u == h_.serviceUuid + 1){
                h_.command = h_.notify = value;
                h_.commandProps = h_.notifyProps = props;
                afterNotify = true;
            } else if (u == h_.serviceUuid + 2){
                h_.image = value;
                h_.imageProps = props;
            }
        }
        if (last >= h_.serviceEnd) break;
        start = static_cast<uint16_t>(last + 1);
    }
    char m[128];
    if (xte){
        if (!h_.command || !h_.notify){
            if (err) *err = std::string("the XTE service lacks its ") + (!h_.command ? "write" : "notify") + " characteristic";
            return false;
        }
        if (!(h_.notifyProps & (att::PropNotify | att::PropIndicate))){
            if (err) *err = "the XTE notify characteristic does not notify";
            return false;
        }
        return true;
    }
    if (!h_.command || !h_.image){
        snprintf(m, sizeof(m), "the service 0x%04X lacks the characteristic 0x%04X", h_.serviceUuid,
                 !h_.command ? h_.serviceUuid + 1 : h_.serviceUuid + 2);
        if (err) *err = m;
        return false;
    }
    if (!(h_.commandProps & (att::PropNotify | att::PropIndicate))){
        snprintf(m, sizeof(m), "the characteristic 0x%04X does not notify", h_.serviceUuid + 1);
        if (err) *err = m;
        return false;
    }
    return true;
}

bool GattClient::findCccd(std::string* err){
    const uint16_t end = nextDecl_ ? static_cast<uint16_t>(nextDecl_ - 1) : h_.serviceEnd;
    uint16_t start = static_cast<uint16_t>(h_.notify + 1);
    std::vector<uint8_t> req, rsp;
    while (start <= end && start != 0){
        req.assign({att::FindInfoReq});
        put16(req, start);
        put16(req, end);
        uint8_t e = 0;
        if (!request(req, att::FindInfoRsp, rsp, e, err)) return false;
        if (e) break;
        if (rsp.size() < 2) break;
        const size_t len = rsp[1] == 1 ? 4 : 18;
        uint16_t last = start;
        for (size_t i = 2; i + len <= rsp.size(); i += len){
            const uint16_t handle = le16(&rsp[i]);
            uint16_t u = 0;
            if (att::uuid16(&rsp[i + 2], len - 2, u) && u == att::Cccd){
                h_.cccd = handle;
                return true;
            }
            last = handle;
        }
        if (last >= end) break;
        start = static_cast<uint16_t>(last + 1);
    }
    // Most stacks put the CCCD right after the value: try it
    log("no CCCD found by Find Information; trying the handle after the value");
    h_.cccd = static_cast<uint16_t>(h_.notify + 1);
    (void)err;
    return true;
}

bool GattClient::write(uint16_t handle, uint8_t props, const uint8_t* data, size_t n, const char* what, std::string* err){
    if (static_cast<int>(n) > maxWriteSize()){
        char m[160];
        snprintf(m, sizeof(m), "a write of %u bytes does not fit the MTU of %d (an MTU of %u is needed)",
                 static_cast<unsigned>(n), mtu_, static_cast<unsigned>(n + 3));
        if (err) *err = m;
        return false;
    }
    // PickSmart: with response when the characteristic allows it, else without
    // (docs/design.md §3), as the Windows transport does. XTE: without
    // response, as hass-ble-esl writes.
    std::vector<uint8_t> pdu;
    const bool withResponse = h_.protocol == Protocol::Xte ? !(props & att::PropWriteNoRsp) : (props & att::PropWrite) != 0;
    pdu.push_back(withResponse ? att::WriteReq : att::WriteCmd);
    put16(pdu, handle);
    pdu.insert(pdu.end(), data, data + n);
    if (pdu[0] == att::WriteCmd) return link_.send(pdu.data(), pdu.size(), err);
    std::vector<uint8_t> rsp;
    uint8_t e = 0;
    if (!request(pdu, att::WriteRsp, rsp, e, err)) return false;
    if (e){
        if (err) *err = std::string("the tag refused a write to the ") + what + " characteristic: " + att::errorName(e);
        return false;
    }
    return true;
}

bool GattClient::writeCommand(const uint8_t* data, size_t n, std::string* err){
    return write(h_.command, h_.commandProps, data, n, "command", err);
}

bool GattClient::writeImage(const uint8_t* data, size_t n, std::string* err){
    return write(h_.image, h_.imageProps, data, n, "image", err);
}

int GattClient::readNotification(std::vector<uint8_t>& out, int timeoutMs, std::string* err){
    const uint32_t start = link_.nowMs();
    std::vector<uint8_t> pdu;
    for (;;){
        if (!notes_.empty()){
            out = notes_.front();
            notes_.pop_front();
            return out.empty() ? 1 : static_cast<int>(out.size());
        }
        const int left = timeoutMs - static_cast<int>(link_.nowMs() - start);
        if (left <= 0) return 0;
        const int n = link_.receive(pdu, left, err);
        if (n < 0) return -1;
        if (n == 0) return 0;
        if (!handleUnsolicited(pdu, err)) log("ignored an unexpected ATT PDU " + packets::hex(pdu.data(), pdu.size()));
    }
}

void GattClient::discardPending(){
    notes_.clear();
    // Whatever already arrived: requests answered, notifications dropped
    std::vector<uint8_t> pdu;
    std::string err;
    while (link_.receive(pdu, 0, &err) > 0) handleUnsolicited(pdu, &err);
    notes_.clear();
}

}  // namespace eptag
