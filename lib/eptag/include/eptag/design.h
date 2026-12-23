#pragma once

// The design format (.eptag, docs/design.md §5): a drawing as a list of
// elements, read and written as JSON. Tag Studio (Windows), the CardputerZero
// app and other programs share it: a design made on the PC is edited on the
// CardputerZero, and a program fills its {placeholders} with live values.

#include <stdint.h>

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "font.h"
#include "image.h"
#include "profile.h"

namespace eptag {

// An element's colour: an ink or nothing. Yellow came last, after None (the
// values are the C# Paint's).
enum class Paint : uint8_t { White, Black, Red, None, Yellow };
const char* paintName(Paint p);
bool        parsePaint(const std::string& s, Paint& out);

enum class ElementType : uint8_t { Rect, Ellipse, Line, Text, Image, Bitmap, Bar, Unknown };
const char* elementTypeName(ElementType t);

enum class HAlign : uint8_t { Left, Center, Right };
enum class VAlign : uint8_t { Top, Middle, Bottom };
enum class ImageFit : uint8_t { Contain, Cover, Stretch };

struct Element {
    ElementType type = ElementType::Rect;
    std::string typeName;            // as read, for unknown types
    std::string id;
    std::string showIf;
    bool        locked = false;

    // rect, ellipse, text, image, bitmap, bar: the box
    int x = 0, y = 0, w = 0, h = 0;
    // line: the end pixels
    int x1 = 0, y1 = 0, x2 = 0, y2 = 0;

    // rect, ellipse, line, bar
    Paint fill = Paint::None;
    Paint stroke = Paint::Black;
    int   strokeWidth = 1;
    int   cut = 0;                   // rect only

    // text
    std::string text;
    FontFace    font = FontFace::Sans;
    bool        bold = false;
    int         size = 16;           // em size in px
    Paint       color = Paint::Black;
    HAlign      align = HAlign::Left;
    VAlign      valign = VAlign::Top;
    bool        wrap = false;
    bool        fit = false;
    double      lineSpacing = 1.0;

    // image: the original file's bytes
    std::vector<uint8_t> src;
    ImageFit             imageFit = ImageFit::Contain;
    bool                 dither = true;
    int                  threshold = 128;
    bool                 red = true;
    bool                 yellow = true;
    bool                 invert = false;
    int                  brightness = 0;
    int                  contrast = 0;

    // bitmap: 2 bits per pixel as in the file (§6.7), rows padded to bytes;
    // a yellow pixel is red there and has its bit (1 per pixel, the first in
    // the top bit, rows padded to bytes) set in yellowBits, empty when no
    // pixel was ever yellow
    std::vector<uint8_t> bits;
    std::vector<uint8_t> yellowBits;

    // bar
    std::string value = "0";
    double      max = 100.0;

    static Element makeRect(int x, int y, int w, int h, Paint fill, Paint stroke = Paint::None, int strokeWidth = 1,
                            int cut = 0);
    static Element makeEllipse(int x, int y, int w, int h, Paint fill, Paint stroke = Paint::None, int strokeWidth = 1);
    static Element makeLine(int x1, int y1, int x2, int y2, Paint stroke = Paint::Black, int strokeWidth = 1);
    static Element makeText(int x, int y, int w, int h, const std::string& text, FontFace font = FontFace::Sans,
                            int size = 16, bool bold = false, Paint color = Paint::Black);
    static Element makeBar(int x, int y, int w, int h, const std::string& value, double max = 100.0,
                           Paint fill = Paint::Black, Paint stroke = Paint::Black, int strokeWidth = 1);
    static Element makeImage(int x, int y, int w, int h, const std::vector<uint8_t>& fileBytes);
    // A bitmap element from a Bitmap; transparentInk: pixels of that ink are
    // written as transparent (pass a value outside the inks, e.g. 255, for none)
    static Element makeBitmap(int x, int y, const Bitmap& b, int transparentInk = 255);
};

// Value of a bitmap element's pixel: 0 transparent, 1 white, 2 black, 3 red,
// 4 yellow (stored as red plus its yellow bit)
int  bitmapPixel(const Element& e, int x, int y);
void setBitmapPixel(Element& e, int x, int y, int value);
// Makes `bits` the right size for w x h (all transparent), yellowBits empty
void resetBitmap(Element& e);
// True when a yellow bit is set: the file then carries the `yellow` field
bool bitmapHasYellow(const Element& e);

struct Design {
    int         width = 296;
    int         height = 128;
    Paint       background = Paint::White;
    std::string tag;
    std::string name;
    std::vector<std::pair<std::string, std::string>> values;   // sample values, in order
    std::vector<Element> elements;
    std::vector<std::string> warnings;   // from parsing (unknown types skipped)

    const std::string* sampleValue(const std::string& key) const;
    Element*           findElement(const std::string& id);
};

using Values = std::map<std::string, std::string>;

bool        parseDesign(const std::string& json, Design& out, std::string* err = nullptr);
std::string writeDesign(const Design& d);
bool        loadDesignFile(const std::string& path, Design& out, std::string* err = nullptr);
bool        saveDesignFile(const std::string& path, const Design& d, std::string* err = nullptr);

// §5 ScaleTo: x and widths times w / width, y and heights times h / height
// (rounded half up), font sizes, stroke widths and cuts times the smaller
// ratio (at least 1; a 0 width or cut stays 0), bitmaps by nearest neighbour
Design scaleTo(const Design& d, int width, int height);

// {key} -> given value, else the design's sample value, else kept; {{ }} -> { }
std::string substitute(const std::string& text, const Values& given, const Design& d);
// showIf: drawn only when the value is set, non-empty and not 0/false/no/off
bool        isShown(const Element& e, const Values& given, const Design& d);

// The keys a caller can fill, in order, each once: the {placeholders} of every
// element's text and bar value, then its showIf key, element by element, then
// the keys of the design's sample values (the field list of Tag Studio)
std::vector<std::string> placeholderKeys(const Design& d);

// §6.9: frame, rulers, TOP, arrow, red block (and a yellow one left of it on
// a tag with yellow), size
Design testPattern(const Profile& profile);
// "L1|!L2" (docs/design.md §5, as the C# QuickDesigns): a width x height
// design with one centred sans-bold line per '|' in the visible rows, '!' =
// red (black on a tag without red), the largest common size from
// max(6, floor(r / 1.2)) down that fits width - 8
Design textDesign(const std::string& lines, const Profile& profile);
// A width x height design with the picture as one image element over the
// visible rows (contain, threshold 128, red on, dither as asked)
Design imageDesign(const std::vector<uint8_t>& fileBytes, const Profile& profile, bool dither);

}  // namespace eptag
