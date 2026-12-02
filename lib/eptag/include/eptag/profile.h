#pragma once

// Everything needed to draw and encode for one kind of tag: the drawing size,
// how it turns and mirrors into the scan canvas, the colours and the payload
// format. Known models come from the hass-ble-esl catalogue; other type codes
// are decoded like atc1441's decodeTypes.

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
};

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

    bool hasSecondColor() const { return colors != ColorMode::BlackWhite; }
    bool isSideways() const { return rotationCcw % 180 != 0; }
    int  scanWidth() const { return isSideways() ? height : width; }
    int  scanHeight() const { return isSideways() ? width : height; }
    int  planeBytes() const { return (scanWidth() * scanHeight() + 7) / 8; }
    int  planeCount() const { return hasSecondColor() ? 2 : 1; }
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
// "128x296" (also with 'X' or the multiplication sign)
bool parseSize(const std::string& text, int& width, int& height);

}  // namespace eptag
