#pragma once

// One call to put a picture on a tag: registry entry -> profile -> scan
// canvas -> payload -> scan, connect, upload, close (docs/design.md §4). The
// BLE stack is behind the Ble interface: LinuxBle on the CardputerZero
// (linux/ble_linux.h), a simulated one in the tests.

#include <stdint.h>

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "advert.h"
#include "design.h"
#include "protocol.h"
#include "registry.h"
#include "render.h"

namespace eptag {

struct FoundTag {
    uint64_t         address = 0;
    bool             randomAddress = true;
    std::string      name;
    int              rssi = -127;
    bool             hasAdvert = false;    // manufacturer data 0x5053 seen (PickSmart)
    Advertisement    advert;
    bool             hasService = false;   // FEF0 / FDF0 / FCF0 advertised
    bool             hasXte = false;       // manufacturer data 0x5258 seen (Poshiji)
    XteAdvertisement xte;

    // The type the advertisement gave: a Poshiji device number or a PickSmart code
    bool advertisedType(TagType& out) const {
        if (hasXte){
            out.protocol = Protocol::Xte;
            out.code = xte.deviceNumber;
            return true;
        }
        if (hasAdvert){
            out.protocol = Protocol::PickSmart;
            out.code = advert.typeCode;
            return true;
        }
        return false;
    }
    // Battery as advertised: "3.0 V", "99 %", or empty
    std::string batteryText() const;
};

class Ble {
public:
    virtual ~Ble() {}
    // Scans up to `seconds`; onTag sees every update of a tag-like device and
    // returns true to go on, false to stop early. found: the tags, strongest first.
    virtual bool scan(int seconds, const std::function<bool(const FoundTag&)>& onTag, std::vector<FoundTag>& found,
                      std::string* err) = 0;
    // Opens the link and the tag's characteristics for the protocol (PickSmart: FEF0's FEF1 and FEF2; Poshiji: the
    // XTE service's write and notify characteristics)
    virtual std::unique_ptr<Transport> connect(uint64_t address, bool random, Protocol protocol, const LogFn& log,
                                               std::string* err) = 0;
    // After the transport is gone: makes sure the link is down (the tag
    // refreshes its screen only then). False when it is still up.
    virtual bool closeLink(uint64_t address, bool random, std::string* err) = 0;
};

enum class SendPhase : uint8_t { Preparing, Scanning, Connecting, Uploading, Closing, Done, Failed };
const char* sendPhaseName(SendPhase p);

struct SendProgress {
    SendPhase   phase = SendPhase::Preparing;
    int         part = 0;
    int         partCount = 0;
    bool        resend = false;
    std::string message;
};

struct SendOptions {
    int                scanSeconds = 8;
    bool               scanFirst = true;   // find the tag first (its address type, and it must be awake)
    UploadOptions      upload;             // PickSmart
    xte::UploadOptions xteUpload;          // Poshiji; after a failed upload to a tag the next one is slow()
    LogFn              log;
};

struct SendResult {
    bool         ok = false;
    std::string  error;
    Profile      profile;
    uint64_t     address = 0;
    size_t       payloadBytes = 0;
    UploadResult upload;
    bool         linkClosed = false;
};

using SendProgressFn = std::function<void(const SendProgress&)>;

// The drawing (profile.width x profile.height, or the visible rows only,
// padded) with the entry's invert and shift, turned into the payload
bool preparePayload(const Bitmap& drawing, const Profile& profile, const TagEntry& entry,
                    std::vector<uint8_t>& payload, std::string* err = nullptr);

SendResult send(Ble& ble, const TagEntry& tag, const Bitmap& drawing, const SendOptions& options = SendOptions(),
                const SendProgressFn& progress = SendProgressFn());
// Renders the design for the tag's profile (scaled when its size differs), then send()
SendResult sendDesign(Ble& ble, const TagEntry& tag, const Design& design, const Values& values = Values(),
                      const SendOptions& options = SendOptions(), const SendProgressFn& progress = SendProgressFn());

}  // namespace eptag
