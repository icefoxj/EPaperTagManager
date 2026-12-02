#pragma once

// What a tag advertises, and its address.

#include <stdint.h>

#include <string>

namespace eptag {

constexpr uint16_t kManufacturerId = 0x5053;
// The services hass-ble-esl recognises as PickSmart (const.py)
constexpr uint16_t kServiceShortIds[3] = {0xFEF0, 0xFDF0, 0xFCF0};

// The 5 bytes after the manufacturer id 0x5053 (hass-ble-esl wire.py)
struct Advertisement {
    uint16_t typeCode = 0;      // (byte 4 << 8) | byte 0: the atc1441 uploader's type
    int      deviceId = 0;      // low 14 bits: the model in hass-ble-esl's catalogue
    double   batteryVolts = 0;  // byte 1 in tenths of a volt
    uint16_t firmware = 0;      // (byte 2 << 8) | byte 3
};
bool parseAdvertisement(const uint8_t* data, size_t n, Advertisement& out);

// A tag named "NEMRxxyyzzkk" has the address FF:FF:xx:yy:zz:kk (gicisky-tag)
bool addressFromName(const std::string& name, uint64_t& out);
// "FF:FF:92:94:39:40", "FF-FF-92-94-39-40" or "FFFF92943940"
bool parseAddress(const std::string& text, uint64_t& out);
std::string formatAddress(uint64_t address);
// NEMR... or PICKSMART (what the tags call themselves after a battery change)
bool isTagName(const std::string& name);
// The two top bits 11: the pattern of a static random address
inline bool looksStaticRandom(uint64_t address){ return (address >> 46) == 3; }

}  // namespace eptag
