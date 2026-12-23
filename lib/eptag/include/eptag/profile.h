#pragma once

// Everything needed to draw and encode for one kind of tag: the drawing size,
// how it turns and mirrors into the scan canvas, the colours and the payload
// format. Known models come from the hass-ble-esl catalogue; other PickSmart
// type codes are decoded like atc1441's decodeTypes. The Poshiji (XTE) models
// come from hass-ble-esl's XTE catalogue, by the device number they advertise.

#include <stdint.h>

#include <string>
#include <vector>

namespace eptag {

// Same order as atc1441's decodeTypes
enum class ColorMode : uint8_t { BlackWhite = 0, BlackWhiteRed = 1, BlackWhiteYellow = 2, BlackWhiteRedYellow = 3 };
enum class DisplayKind : uint8_t { Tft = 0, Epa = 1, Epa1 = 2, Epa2 = 3 };

enum class PayloadFormat : uint8_t {
    Planes,   // white plane then red plane, no header
    Lines,    // 4-byte size header, each line "75 n+7 n 00 00 00 00" + n bytes
    Xtek,     // Poshiji: 2 bits a pixel, run-length coded in an XTEK object (docs/design.md §3.2)
};

// The Bluetooth protocol a tag speaks (docs/design.md §3): the payload format decides it
enum class Protocol : uint8_t { PickSmart, Xte };

struct Profile {
    std::string   name;
    int           width = 0;          // drawing width (the tag as it is seen)
    int           height = 0;         // drawing height
    int           rotationCcw = 0;    // drawing -> scan canvas, 0/90/180/270
    bool          mirrorX = false;    // after the rotation
    bool          mirrorY = false;
    ColorMode     colors = ColorMode::BlackWhiteRed;
    PayloadFormat format = PayloadFormat::Planes;
    int           visibleHeight = 0;  // rows of the drawing the panel really shows, from the top

    // A colour besides black and white (a second plane in the PickSmart formats)
    bool hasSecondColor() const { return colors != ColorMode::BlackWhite; }
    bool hasRed() const { return colors == ColorMode::BlackWhiteRed || colors == ColorMode::BlackWhiteRedYellow; }
    bool hasYellow() const { return colors == ColorMode::BlackWhiteYellow || colors == ColorMode::BlackWhiteRedYellow; }
    // "BW", "BWR", "BWY" or "BWRY"
    const char* colorLetters() const;
    Protocol protocol() const { return format == PayloadFormat::Xtek ? Protocol::Xte : Protocol::PickSmart; }
    bool isSideways() const { return rotationCcw % 180 != 0; }
    int  scanWidth() const { return isSideways() ? height : width; }
    int  scanHeight() const { return isSideways() ? width : height; }
    int  planeBytes() const { return (scanWidth() * scanHeight() + 7) / 8; }
    int  planeCount() const { return hasSecondColor() ? 2 : 1; }
    // Xtek: the packed pixels before the run-length coding (rows padded to 4 pixels)
    int  payloadBytes() const;

    // A copy with another scan canvas (atc1441's Width x Height fields),
    // keeping the rotation, mirror and colours
    Profile withScanSize(int scanWidth, int scanHeight) const;

    std::string describe() const;
};

struct DecodedType {
    uint16_t    code = 0;
    int         resolutionIndex = 0;
    int         canvasWidth = 0;    // 0 when atc1441 does not know the index
    int         canvasHeight = 0;
    DisplayKind display = DisplayKind::Tft;
    int         colorCode = 0;
    bool        mirror = false;
    bool        compression = false;

    bool knownSize() const { return canvasWidth > 0 && canvasHeight > 0; }
    bool knownColors() const { return colorCode >= 0 && colorCode <= 3; }
    ColorMode colors() const { return static_cast<ColorMode>(colorCode & 3); }
    bool hasSecondColor() const { return colorCode >= 1 && colorCode <= 4; }

    // A portrait canvas is drawn landscape and turned 270 degrees (with the
    // EPA mirror: the scan order of gicisky-tag and hass-ble-esl's 0x010B)
    bool toProfile(Profile& out, std::string* err) const;
};

// atc1441's decodeTypes (ATC_GICISKY_Paper_Image_Upload.html)
DecodedType decodeType(uint16_t code);

struct CatalogEntry {
    int     deviceId;
    Profile profile;
};
const std::vector<CatalogEntry>& catalog();

// The model by the low 14 bits of the type (as hass-ble-esl does), else
// decodeTypes. origin says which one answered.
bool profileForType(uint16_t typeCode, Profile& out, std::string* origin = nullptr, std::string* err = nullptr);

// "0033", "0x410B", "410b"
bool parseTypeCode(const std::string& text, uint16_t& out);

// ---------------------------------------------------------------- Poshiji (XTE)

struct XteModel {
    const char* name;           // "PSJ-213"
    int         deviceNumber;   // what the advertisement carries (140)
    Profile     profile;
};
// hass-ble-esl's XTE catalogue (xte/devices.py), the PSJ-213 first
const std::vector<XteModel>& xteCatalog();
const XteModel* xteModelByDevice(int deviceNumber);
// "PSJ-213", also "psj213"
const XteModel* xteModelByName(const std::string& name);
// Device numbers whose pixels are grouped in nibbles: not supported (hass-ble-esl const.py)
bool xteUnsupportedPacking(int deviceNumber);
bool profileForXteDevice(int deviceNumber, Profile& out, std::string* origin = nullptr, std::string* err = nullptr);

// A tag's type as the registry writes it: a PickSmart code ("0033") or a
// Poshiji model ("PSJ-213"; "XTE 97" for a device number outside the catalogue)
struct TagType {
    Protocol protocol = Protocol::PickSmart;
    int      code = 0;   // the PickSmart type code or the Poshiji device number

    std::string text() const;       // "0033", "PSJ-213", "XTE 97"
    std::string describe() const;   // "type 0x0033", "Poshiji PSJ-213 (device 140)"
    bool operator==(const TagType& o) const { return protocol == o.protocol && code == o.code; }
};
bool parseTagType(const std::string& text, TagType& out);
bool profileForTagType(const TagType& type, Profile& out, std::string* origin = nullptr, std::string* err = nullptr);
// "128x296" (also with 'X' or the multiplication sign)
bool parseSize(const std::string& text, int& width, int& height);

}  // namespace eptag
