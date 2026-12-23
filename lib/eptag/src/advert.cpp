#include "eptag/advert.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>

namespace eptag {

bool parseAdvertisement(const uint8_t* d, size_t n, Advertisement& out){
    if (n != 5) return false;
    out.typeCode = static_cast<uint16_t>(d[4] << 8 | d[0]);
    out.deviceId = out.typeCode & 0x3FFF;
    out.batteryVolts = d[1] / 10.0;
    out.firmware = static_cast<uint16_t>(d[2] << 8 | d[3]);
    return true;
}

namespace {
bool hexOnly(const std::string& s){
    if (s.empty()) return false;
    for (char c : s){
        if (!isxdigit(static_cast<unsigned char>(c))) return false;
    }
    return true;
}

bool startsWithNoCase(const std::string& s, const char* prefix){
    size_t i = 0;
    for (; prefix[i]; i++){
        if (i >= s.size() || toupper(static_cast<unsigned char>(s[i])) != toupper(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}
}  // namespace

bool addressFromName(const std::string& name, uint64_t& out){
    if (name.size() != 12 || !startsWithNoCase(name, "NEMR")) return false;
    const std::string low = name.substr(4);
    if (!hexOnly(low)) return false;
    out = 0xFFFF00000000ULL | static_cast<uint64_t>(strtoull(low.c_str(), nullptr, 16));
    return true;
}

bool parseAddress(const std::string& text, uint64_t& out){
    std::string hex;
    for (char c : text){
        if (c == ':' || c == '-' || isspace(static_cast<unsigned char>(c))) continue;
        hex += c;
    }
    if (hex.size() != 12 || !hexOnly(hex)) return false;
    out = static_cast<uint64_t>(strtoull(hex.c_str(), nullptr, 16));
    return true;
}

std::string formatAddress(uint64_t a){
    char s[24];
    snprintf(s, sizeof(s), "%02X:%02X:%02X:%02X:%02X:%02X", static_cast<unsigned>((a >> 40) & 0xFF),
             static_cast<unsigned>((a >> 32) & 0xFF), static_cast<unsigned>((a >> 24) & 0xFF),
             static_cast<unsigned>((a >> 16) & 0xFF), static_cast<unsigned>((a >> 8) & 0xFF),
             static_cast<unsigned>(a & 0xFF));
    return s;
}

bool isTagName(const std::string& name){
    if (startsWithNoCase(name, "NEMR")) return true;
    return name.size() == 9 && startsWithNoCase(name, "PICKSMART");
}

bool parseXteAdvertisement(const uint8_t* d, size_t n, XteAdvertisement& out){
    if (n < 8 || (d[0] != 0xFD && d[0] != 0xFE && d[0] != 0xFC && d[0] != 0x04)) return false;
    char fw[24];
    snprintf(fw, sizeof(fw), "%d.%d.%d", d[2] >> 4, d[2] & 0x0F, d[3]);
    out.recordType = d[0];
    out.hardwareRevision = d[1];
    out.firmware = fw;
    out.deviceNumber = d[4] << 8 | d[5];
    out.batteryPercent = d[6] > 100 ? 100 : d[6];
    out.chipType = d[7] >> 4;
    out.txPower = d[7] & 0x0F;
    return true;
}

bool xteAddressFromName(const std::string& name, uint64_t& out){
    if (name.size() != 12 || !hexOnly(name)) return false;
    const uint64_t reversed = static_cast<uint64_t>(strtoull(name.c_str(), nullptr, 16));
    uint64_t a = 0;
    for (int i = 0; i < 6; i++) a = a << 8 | ((reversed >> (8 * i)) & 0xFF);
    out = a;
    return true;
}

std::string xteNameFromAddress(uint64_t a){
    std::string s;
    char b[4];
    for (int i = 0; i < 6; i++){
        snprintf(b, sizeof(b), "%02X", static_cast<unsigned>((a >> (8 * i)) & 0xFF));
        s += b;
    }
    return s;
}

}  // namespace eptag
