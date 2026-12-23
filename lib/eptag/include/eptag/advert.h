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
// NEMR... or PICKSMART (what the tags call themselves after a battery change).
// Poshiji tags are known by their manufacturer data: their names look like
// any 12 hex digits.
bool isTagName(const std::string& name);

// ---------------------------------------------------------------- Poshiji (XTE)

constexpr uint16_t kXteManufacturerId = 0x5258;   // "XR" on the wire

// The record after the manufacturer id 0x5258 (hass-ble-esl xte/wire.py). The
// tag alternates it with a 2-byte "ff 01", which the parser rejects.
struct XteAdvertisement {
    uint8_t     recordType = 0;        // FD, FE, FC or 04
    uint8_t     hardwareRevision = 0;
    std::string firmware;              // byte 2 BCD major.minor, byte 3: "4.0.2"
    int         deviceNumber = 0;      // bytes 4-5 big-endian: the model (140 = PSJ-213)
    int         batteryPercent = 0;    // byte 6, at most 100
    int         chipType = 0;          // byte 7 high nibble
    int         txPower = 0;           // byte 7 low nibble
};
bool parseXteAdvertisement(const uint8_t* data, size_t n, XteAdvertisement& out);
// A Poshiji tag is named after its address, the bytes reversed: "37391610591C"
// is the tag at 1C:59:10:16:39:37
bool xteAddressFromName(const std::string& name, uint64_t& out);
std::string xteNameFromAddress(uint64_t address);
// The two top bits 11: the pattern of a static random address
inline bool looksStaticRandom(uint64_t address){ return (address >> 46) == 3; }

}  // namespace eptag
