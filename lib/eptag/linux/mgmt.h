#pragma once

// The packets of the BlueZ management API (the kernel's mgmt control
// channel, doc/mgmt-api.txt in BlueZ) that discovery and link control need,
// built and parsed without OS headers so they are tested anywhere.

#include <stdint.h>

#include <string>
#include <vector>

#include "eptag/client.h"

namespace eptag {
namespace mgmt {

enum : uint16_t {
    // Commands
    ReadIndexList = 0x0003,
    ReadInfo = 0x0004,
    SetPowered = 0x0005,
    Disconnect = 0x0014,
    GetConnections = 0x0015,
    StartDiscovery = 0x0023,
    StopDiscovery = 0x0024,
    // Events
    CommandComplete = 0x0001,
    CommandStatus = 0x0002,
    IndexRemoved = 0x0005,
    DeviceConnected = 0x000B,
    DeviceDisconnected = 0x000C,
    DeviceFound = 0x0012,
    Discovering = 0x0013,
};
enum : uint16_t { NoIndex = 0xFFFF };
enum : uint8_t { AddrBrEdr = 0x00, AddrLePublic = 0x01, AddrLeRandom = 0x02 };
enum : uint8_t { DiscoveryLe = 0x06 };   // LE public + random
enum : uint8_t {
    StatusSuccess = 0x00,
    StatusNotConnected = 0x02,
    StatusBusy = 0x0A,
    StatusNotPowered = 0x0F,
    StatusInvalidIndex = 0x11,
    StatusRfkilled = 0x12,
    StatusPermissionDenied = 0x14,
};
enum : uint32_t { SettingPowered = 0x00000001 };

// "busy (0x0A)" ...
std::string statusName(uint8_t status);

std::vector<uint8_t> command(uint16_t opcode, uint16_t index, const std::vector<uint8_t>& params = std::vector<uint8_t>());
// The 7-byte address parameter (6 bytes little-endian + type) of Disconnect & co.
std::vector<uint8_t> addressParam(uint64_t address, uint8_t type);

struct Event {
    uint16_t             code = 0;
    uint16_t             index = 0;
    std::vector<uint8_t> params;
};
bool parseEvent(const uint8_t* data, size_t n, Event& out);

// Command Complete / Command Status: the command it answers and its status;
// rest = Command Complete's return parameters
bool parseReply(const Event& e, uint16_t& opcode, uint8_t& status, std::vector<uint8_t>* rest = nullptr);

bool parseIndexList(const std::vector<uint8_t>& rest, std::vector<uint16_t>& indexes);
// Read Controller Information: the current settings (bit 0 = powered) and address
bool parseInfo(const std::vector<uint8_t>& rest, uint64_t& address, uint32_t& currentSettings);
struct Connection {
    uint64_t address;
    uint8_t  type;
};
bool parseConnections(const std::vector<uint8_t>& rest, std::vector<Connection>& out);

struct DeviceFoundEvent {
    uint64_t             address = 0;
    uint8_t              addressType = 0;
    int                  rssi = -127;
    uint32_t             flags = 0;
    std::vector<uint8_t> eir;
};
bool parseDeviceFound(const std::vector<uint8_t>& params, DeviceFoundEvent& out);

// Advertising data / scan response (AD structures): the local name, the
// tag's manufacturer data (company 0x5053) and its service UUIDs. Fields
// already known are kept when a packet lacks them (advertising and scan
// response arrive as separate events).
void mergeAdvertising(const uint8_t* ad, size_t n, FoundTag& tag);
// A Gicisky/PICKSMART tag by its name, manufacturer data or service
bool looksLikeTag(const FoundTag& t);

}  // namespace mgmt
}  // namespace eptag
