#include "eptag/design.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "eptag/base64.h"
#include "eptag/json.h"

namespace eptag {

// ---------------------------------------------------------------- names

const char* paintName(Paint p){
    switch (p){
        case Paint::White: return "white";
        case Paint::Black: return "black";
        case Paint::Red: return "red";
        case Paint::Yellow: return "yellow";
        default: return "none";
    }
}

bool parsePaint(const std::string& s, Paint& out){
    if (s == "white") out = Paint::White;
    else if (s == "black") out = Paint::Black;
    else if (s == "red") out = Paint::Red;
    else if (s == "yellow") out = Paint::Yellow;
    else if (s == "none") out = Paint::None;
    else return false;
    return true;
}

const char* elementTypeName(ElementType t){
    switch (t){
        case ElementType::Rect: return "rect";
        case ElementType::Ellipse: return "ellipse";
        case ElementType::Line: return "line";
        case ElementType::Text: return "text";
        case ElementType::Image: return "image";
        case ElementType::Bitmap: return "bitmap";
        case ElementType::Bar: return "bar";
        default: return "unknown";
    }
}

namespace {

const char* const kAlignNames[] = {"left", "center", "right"};
const char* const kVAlignNames[] = {"top", "middle", "bottom"};
const char* const kFitNames[] = {"contain", "cover", "stretch"};

template <typename E, size_t N>
bool parseEnum(const std::string& s, const char* const (&names)[N], E& out){
    for (size_t i = 0; i < N; i++){
        if (s == names[i]){
            out = static_cast<E>(i);
            return true;
        }
    }
    return false;
}

ElementType typeOf(const std::string& s){
    for (int t = 0; t < static_cast<int>(ElementType::Unknown); t++){
        if (s == elementTypeName(static_cast<ElementType>(t))) return static_cast<ElementType>(t);
    }
    return ElementType::Unknown;
}

int rowBytes(int w){ return (w * 2 + 7) / 8; }

}  // namespace

// ---------------------------------------------------------------- elements

Element Element::makeRect(int x, int y, int w, int h, Paint fill, Paint stroke, int strokeWidth, int cut){
    Element e;
    e.type = ElementType::Rect;
    e.x = x;
    e.y = y;
    e.w = w;
    e.h = h;
    e.fill = fill;
    e.stroke = stroke;
    e.strokeWidth = strokeWidth;
    e.cut = cut;
    return e;
}

Element Element::makeEllipse(int x, int y, int w, int h, Paint fill, Paint stroke, int strokeWidth){
    Element e = makeRect(x, y, w, h, fill, stroke, strokeWidth);
    e.type = ElementType::Ellipse;
    return e;
}

Element Element::makeLine(int x1, int y1, int x2, int y2, Paint stroke, int strokeWidth){
    Element e;
    e.type = ElementType::Line;
    e.x1 = x1;
    e.y1 = y1;
    e.x2 = x2;
    e.y2 = y2;
    e.stroke = stroke;
    e.strokeWidth = strokeWidth;
    return e;
}

Element Element::makeText(int x, int y, int w, int h, const std::string& text, FontFace font, int size, bool bold,
                          Paint color){
    Element e;
    e.type = ElementType::Text;
    e.x = x;
    e.y = y;
    e.w = w;
    e.h = h;
    e.text = text;
    e.font = font;
    e.size = size;
    e.bold = bold;
    e.color = color;
    return e;
}

Element Element::makeBar(int x, int y, int w, int h, const std::string& value, double max, Paint fill, Paint stroke,
                         int strokeWidth){
    Element e = makeRect(x, y, w, h, fill, stroke, strokeWidth);
    e.type = ElementType::Bar;
    e.value = value;
    e.max = max;
    return e;
}

Element Element::makeImage(int x, int y, int w, int h, const std::vector<uint8_t>& fileBytes){
    Element e;
    e.type = ElementType::Image;
    e.x = x;
    e.y = y;
    e.w = w;
    e.h = h;
    e.src = fileBytes;
    return e;
}

Element Element::makeBitmap(int x, int y, const Bitmap& b, int transparentInk){
    Element e;
    e.type = ElementType::Bitmap;
    e.x = x;
    e.y = y;
    e.w = b.width();
    e.h = b.height();
    resetBitmap(e);
    for (int j = 0; j < e.h; j++){
        for (int i = 0; i < e.w; i++){
            const Ink ink = b.get(i, j);
            if (static_cast<int>(ink) == transparentInk) continue;
            setBitmapPixel(e, i, j, ink == Ink::White ? 1 : ink == Ink::Black ? 2 : ink == Ink::Yellow ? 4 : 3);
        }
    }
    return e;
}

namespace {
int yellowRowBytes(int w){ return (w + 7) / 8; }

bool yellowBit(const Element& e, int x, int y){
    const size_t i = static_cast<size_t>(y) * yellowRowBytes(e.w) + x / 8;
    return i < e.yellowBits.size() && (e.yellowBits[i] & (0x80 >> (x % 8))) != 0;
}
}  // namespace

int bitmapPixel(const Element& e, int x, int y){
    if (x < 0 || y < 0 || x >= e.w || y >= e.h) return 0;
    const size_t i = static_cast<size_t>(y) * rowBytes(e.w) + x / 4;
    if (i >= e.bits.size()) return 0;
    const int v = (e.bits[i] >> (6 - 2 * (x % 4))) & 3;   // the first pixel in the top two bits
    return v == 3 && yellowBit(e, x, y) ? 4 : v;
}

void setBitmapPixel(Element& e, int x, int y, int value){
    if (x < 0 || y < 0 || x >= e.w || y >= e.h) return;
    const size_t i = static_cast<size_t>(y) * rowBytes(e.w) + x / 4;
    if (i >= e.bits.size()) return;
    const int shift = 6 - 2 * (x % 4);
    const int v = value == 4 ? 3 : value & 3;
    e.bits[i] = static_cast<uint8_t>((e.bits[i] & ~(3 << shift)) | (v << shift));
    const size_t yi = static_cast<size_t>(y) * yellowRowBytes(e.w) + x / 8;
    const bool on = value == 4;
    if (!on && yi >= e.yellowBits.size()) return;
    const size_t need = static_cast<size_t>(yellowRowBytes(e.w)) * e.h;
    if (e.yellowBits.size() < need) e.yellowBits.resize(need, 0);
    const uint8_t mask = static_cast<uint8_t>(0x80 >> (x % 8));
    e.yellowBits[yi] = static_cast<uint8_t>(on ? e.yellowBits[yi] | mask : e.yellowBits[yi] & ~mask);
}

void resetBitmap(Element& e){
    e.bits.assign(e.w > 0 && e.h > 0 ? static_cast<size_t>(rowBytes(e.w)) * e.h : 0, 0);
    e.yellowBits.clear();
}

bool bitmapHasYellow(const Element& e){
    for (uint8_t b : e.yellowBits){
        if (b) return true;
    }
    return false;
}

// ---------------------------------------------------------------- design

const std::string* Design::sampleValue(const std::string& key) const {
    for (const auto& kv : values){
        if (kv.first == key) return &kv.second;
    }
    return nullptr;
}

Element* Design::findElement(const std::string& id){
    for (Element& e : elements){
        if (e.id == id) return &e;
    }
    return nullptr;
}

// ---------------------------------------------------------------- reading

namespace {

struct Reader {
    const Json&               o;
    std::vector<std::string>& warnings;
    std::string               where;

    void warn(const std::string& m){ warnings.push_back(where + ": " + m); }

    // Whole numbers: the JSON number rounded half up, kept within +-1000000
    // (the C# reader's limits); another JSON kind leaves the default
    void integer(const char* key, int& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (!j->isNumber()){
            warn(std::string(key) + " is not a number");
            return;
        }
        const double d = floor(j->asNumber() + 0.5);
        v = d < -1000000 ? -1000000 : d > 1000000 ? 1000000 : static_cast<int>(d);
    }
    void number(const char* key, double& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (j->isNumber()) v = j->asNumber();
        else warn(std::string(key) + " is not a number");
    }
    void boolean(const char* key, bool& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (j->isBool()) v = j->asBool();
        else warn(std::string(key) + " is not true or false");
    }
    void text(const char* key, std::string& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (j->isString()) v = j->asString();
        else warn(std::string(key) + " is not text");
    }
    // A bar's value: text, or a JSON number taken as its text ("value": 47)
    void valueText(const char* key, std::string& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (j->isString()) v = j->asString();
        else if (j->isNumber()) v = j->dump(-1);
        else warn(std::string(key) + " is not text or a number");
    }
    void paint(const char* key, Paint& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (!j->isString() || !parsePaint(j->asString(), v)) warn(std::string(key) + " is not white, black, red, yellow or none");
    }
    template <typename E, size_t N>
    void choice(const char* key, const char* const (&names)[N], E& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (!j->isString() || !parseEnum(j->asString(), names, v)) warn(std::string(key) + " has an unknown value");
    }
    void bytes(const char* key, std::vector<uint8_t>& v){
        const Json* j = o.find(key);
        if (!j) return;
        if (!j->isString() || !base64Decode(j->asString(), v)){
            v.clear();   // as the C# reader: not base64 = no data
            warn(std::string(key) + " is not base64");
        }
    }
};

void readBox(Reader& r, Element& e){
    r.integer("x", e.x);
    r.integer("y", e.y);
    r.integer("w", e.w);
    r.integer("h", e.h);
}

bool readElement(const Json& o, size_t index, Element& e, std::vector<std::string>& warnings){
    char where[32];
    snprintf(where, sizeof(where), "element %u", static_cast<unsigned>(index));
    Reader r{o, warnings, where};
    if (!o.isObject()){
        r.warn("not an object; skipped");
        return false;
    }
    std::string type;
    r.text("type", type);
    e = Element();
    e.typeName = type;
    e.type = typeOf(type);
    if (e.type == ElementType::Unknown){
        r.warn("unknown type \"" + type + "\"; skipped");
        return false;
    }
    r.text("id", e.id);
    r.text("showIf", e.showIf);
    r.boolean("locked", e.locked);
    switch (e.type){
        case ElementType::Rect:
        case ElementType::Ellipse:
            readBox(r, e);
            r.paint("fill", e.fill);
            r.paint("stroke", e.stroke);
            r.integer("strokeWidth", e.strokeWidth);
            if (e.type == ElementType::Rect) r.integer("cut", e.cut);
            break;
        case ElementType::Line:
            r.integer("x1", e.x1);
            r.integer("y1", e.y1);
            r.integer("x2", e.x2);
            r.integer("y2", e.y2);
            r.paint("stroke", e.stroke);
            r.integer("strokeWidth", e.strokeWidth);
            break;
        case ElementType::Text: {
            readBox(r, e);
            r.text("text", e.text);
            const Json* f = o.find("font");
            if (f && (!f->isString() || !parseFontFace(f->asString(), e.font))) r.warn("font is not sans, tech or mech");
            r.boolean("bold", e.bold);
            r.integer("size", e.size);
            r.paint("color", e.color);
            r.choice("align", kAlignNames, e.align);
            r.choice("valign", kVAlignNames, e.valign);
            r.boolean("wrap", e.wrap);
            r.boolean("fit", e.fit);
            r.number("lineSpacing", e.lineSpacing);
            break;
        }
        case ElementType::Image:
            readBox(r, e);
            r.bytes("src", e.src);
            r.choice("fit", kFitNames, e.imageFit);
            r.boolean("dither", e.dither);
            r.integer("threshold", e.threshold);
            r.boolean("red", e.red);
            r.boolean("yellow", e.yellow);
            r.boolean("invert", e.invert);
            r.integer("brightness", e.brightness);
            r.integer("contrast", e.contrast);
            e.brightness = e.brightness < -100 ? -100 : e.brightness > 100 ? 100 : e.brightness;
            e.contrast = e.contrast < -100 ? -100 : e.contrast > 100 ? 100 : e.contrast;
            break;
        case ElementType::Bitmap: {
            readBox(r, e);
            r.bytes("data", e.bits);
            const size_t need = e.w > 0 && e.h > 0 ? static_cast<size_t>(rowBytes(e.w)) * e.h : 0;
            if (e.bits.size() != need){
                r.warn("data does not match w x h; padded or cut");
                e.bits.resize(need, 0);
            }
            r.bytes("yellow", e.yellowBits);
            const size_t needYellow = e.w > 0 && e.h > 0 ? static_cast<size_t>((e.w + 7) / 8) * e.h : 0;
            if (!e.yellowBits.empty() && e.yellowBits.size() != needYellow){
                r.warn("yellow does not match w x h; padded or cut");
                e.yellowBits.resize(needYellow, 0);
            }
            break;
        }
        case ElementType::Bar:
            readBox(r, e);
            e.fill = Paint::Black;   // a bar's fill defaults to black, not none
            r.valueText("value", e.value);
            r.number("max", e.max);
            r.paint("fill", e.fill);
            r.paint("stroke", e.stroke);
            r.integer("strokeWidth", e.strokeWidth);
            break;
        default:
            break;
    }
    return true;
}

}  // namespace

bool parseDesign(const std::string& text, Design& out, std::string* err){
    Json root;
    std::string jerr;
    if (!Json::parse(text, root, &jerr)){
        if (err) *err = "not valid JSON: " + jerr;
        return false;
    }
    if (!root.isObject()){
        if (err) *err = "a design is a JSON object";
        return false;
    }
    const Json* format = root.find("format");
    if (!format || format->asString() != "eptag-design"){
        if (err) *err = "not a design (\"format\" is not \"eptag-design\")";
        return false;
    }
    Design d;
    Reader r{root, d.warnings, "design"};
    int version = 1;
    r.integer("version", version);
    if (version > 1){
        char m[96];
        snprintf(m, sizeof(m), "the design is version %d; this library reads version 1", version);
        if (err) *err = m;
        return false;
    }
    d.width = d.height = 0;   // no default size: a design states it
    r.integer("width", d.width);
    r.integer("height", d.height);
    if (d.width < 1 || d.width > 1024 || d.height < 1 || d.height > 1024){
        if (err) *err = "the drawing size must be 1 to 1024 pixels each way";
        return false;
    }
    r.paint("background", d.background);
    if (d.background == Paint::None) d.background = Paint::White;
    r.text("tag", d.tag);
    r.text("name", d.name);
    if (const Json* values = root.find("values")){
        if (values->isObject()){
            for (const Json::Member& m : values->members()){
                if (!m.second.isString()){
                    r.warn("value \"" + m.first + "\" is not text; ignored");
                    continue;
                }
                bool replaced = false;   // a repeated key keeps its first place, the last value
                for (auto& kv : d.values){
                    if (kv.first == m.first){
                        kv.second = m.second.asString();
                        replaced = true;
                    }
                }
                if (!replaced) d.values.push_back(std::make_pair(m.first, m.second.asString()));
            }
        } else {
            r.warn("values is not an object; ignored");
        }
    }
    if (const Json* elements = root.find("elements")){
        if (elements->isArray()){
            for (size_t i = 0; i < elements->items().size(); i++){
                Element e;
                if (readElement(elements->items()[i], i, e, d.warnings)) d.elements.push_back(std::move(e));
            }
        } else {
            r.warn("elements is not an array; ignored");
        }
    }
    out = std::move(d);
    return true;
}

// ---------------------------------------------------------------- writing

namespace {

// One element as a JSON object: geometry and the fields that differ from
// the type's defaults
Json elementJson(const Element& e){
    Json o = Json::object();
    o.set("type", Json::string(e.type == ElementType::Unknown ? e.typeName : elementTypeName(e.type)));
    if (!e.id.empty()) o.set("id", Json::string(e.id));
    if (!e.showIf.empty()) o.set("showIf", Json::string(e.showIf));
    if (e.locked) o.set("locked", Json::boolean(true));
    const Element def;
    auto box = [&](){
        o.set("x", Json::number(e.x));
        o.set("y", Json::number(e.y));
        o.set("w", Json::number(e.w));
        o.set("h", Json::number(e.h));
    };
    switch (e.type){
        case ElementType::Rect:
        case ElementType::Ellipse:
            box();
            if (e.fill != Paint::None) o.set("fill", Json::string(paintName(e.fill)));
            if (e.stroke != Paint::Black) o.set("stroke", Json::string(paintName(e.stroke)));
            if (e.strokeWidth != 1) o.set("strokeWidth", Json::number(e.strokeWidth));
            if (e.type == ElementType::Rect && e.cut != 0) o.set("cut", Json::number(e.cut));
            break;
        case ElementType::Line:
            o.set("x1", Json::number(e.x1));
            o.set("y1", Json::number(e.y1));
            o.set("x2", Json::number(e.x2));
            o.set("y2", Json::number(e.y2));
            if (e.stroke != Paint::Black) o.set("stroke", Json::string(paintName(e.stroke)));
            if (e.strokeWidth != 1) o.set("strokeWidth", Json::number(e.strokeWidth));
            break;
        case ElementType::Text:
            box();
            o.set("text", Json::string(e.text));
            if (e.font != FontFace::Sans) o.set("font", Json::string(fontFaceName(e.font)));
            if (e.bold) o.set("bold", Json::boolean(true));
            o.set("size", Json::number(e.size));
            if (e.color != Paint::Black) o.set("color", Json::string(paintName(e.color)));
            if (e.align != HAlign::Left) o.set("align", Json::string(kAlignNames[static_cast<int>(e.align)]));
            if (e.valign != VAlign::Top) o.set("valign", Json::string(kVAlignNames[static_cast<int>(e.valign)]));
            if (e.wrap) o.set("wrap", Json::boolean(true));
            if (e.fit) o.set("fit", Json::boolean(true));
            if (e.lineSpacing != 1.0) o.set("lineSpacing", Json::number(e.lineSpacing));
            break;
        case ElementType::Image:
            box();
            o.set("src", Json::string(base64Encode(e.src.data(), e.src.size())));
            if (e.imageFit != ImageFit::Contain) o.set("fit", Json::string(kFitNames[static_cast<int>(e.imageFit)]));
            if (!e.dither) o.set("dither", Json::boolean(false));
            if (e.threshold != def.threshold) o.set("threshold", Json::number(e.threshold));
            if (!e.red) o.set("red", Json::boolean(false));
            if (!e.yellow) o.set("yellow", Json::boolean(false));
            if (e.invert) o.set("invert", Json::boolean(true));
            if (e.brightness) o.set("brightness", Json::number(e.brightness));
            if (e.contrast) o.set("contrast", Json::number(e.contrast));
            break;
        case ElementType::Bitmap:
            box();
            o.set("data", Json::string(base64Encode(e.bits.data(), e.bits.size())));
            if (bitmapHasYellow(e)) o.set("yellow", Json::string(base64Encode(e.yellowBits.data(), e.yellowBits.size())));
            break;
        case ElementType::Bar:
            box();
            o.set("value", Json::string(e.value));
            o.set("max", Json::number(e.max));
            if (e.fill != Paint::Black) o.set("fill", Json::string(paintName(e.fill)));
            if (e.stroke != Paint::Black) o.set("stroke", Json::string(paintName(e.stroke)));
            if (e.strokeWidth != 1) o.set("strokeWidth", Json::number(e.strokeWidth));
            break;
        default:
            break;
    }
    return o;
}

// {"a":1,"b":2} as { "a": 1, "b": 2 }: one element per line, like the templates
std::string oneLine(const Json& o){
    std::string s = "{ ";
    for (size_t i = 0; i < o.members().size(); i++){
        if (i) s += ", ";
        s += Json::string(o.members()[i].first).dump(-1);
        s += ": ";
        s += o.members()[i].second.dump(-1);
    }
    return s + " }";
}

}  // namespace

std::string writeDesign(const Design& d){
    std::string s = "{\n  \"format\": \"eptag-design\",\n  \"version\": 1,\n";
    char b[64];
    snprintf(b, sizeof(b), "  \"width\": %d,\n  \"height\": %d,\n", d.width, d.height);
    s += b;
    s += "  \"background\": \"" + std::string(paintName(d.background)) + "\",\n";
    if (!d.tag.empty()) s += "  \"tag\": " + Json::string(d.tag).dump(-1) + ",\n";
    if (!d.name.empty()) s += "  \"name\": " + Json::string(d.name).dump(-1) + ",\n";
    if (!d.values.empty()){
        s += "  \"values\": {\n";
        for (size_t i = 0; i < d.values.size(); i++){
            s += "    " + Json::string(d.values[i].first).dump(-1) + ": " + Json::string(d.values[i].second).dump(-1);
            s += i + 1 < d.values.size() ? ",\n" : "\n";
        }
        s += "  },\n";
    }
    s += "  \"elements\": [";
    for (size_t i = 0; i < d.elements.size(); i++){
        s += i ? ",\n    " : "\n    ";
        s += oneLine(elementJson(d.elements[i]));
    }
    s += d.elements.empty() ? "]\n}\n" : "\n  ]\n}\n";
    return s;
}

bool loadDesignFile(const std::string& path, Design& out, std::string* err){
    FILE* f = fopen(path.c_str(), "rb");
    if (!f){
        if (err) *err = "cannot open " + path;
        return false;
    }
    std::string text;
    char buf[8192];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    fclose(f);
    std::string e;
    if (!parseDesign(text, out, &e)){
        if (err) *err = path + ": " + e;
        return false;
    }
    return true;
}

bool saveDesignFile(const std::string& path, const Design& d, std::string* err){
    const std::string text = writeDesign(d);
    FILE* f = fopen(path.c_str(), "wb");
    if (!f || fwrite(text.data(), 1, text.size(), f) != text.size()){
        if (f) fclose(f);
        if (err) *err = "cannot write " + path;
        return false;
    }
    if (fclose(f) != 0){
        if (err) *err = "cannot write " + path;
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- scaling

namespace {

int scaled(int v, double s){ return static_cast<int>(floor(v * s + 0.5)); }

// Sizes and stroke widths: the smaller ratio, at least 1 (0 stays 0 for
// stroke widths and cuts, which mean "none")
int scaledSize(int v, double m, bool zeroStays){
    if (zeroStays && v == 0) return 0;
    const int r = scaled(v, m);
    return r < 1 ? 1 : r;
}

}  // namespace

Design scaleTo(const Design& d, int width, int height){
    Design out = d;
    if (d.width == width && d.height == height) return out;
    const double sx = width / static_cast<double>(d.width);
    const double sy = height / static_cast<double>(d.height);
    const double m = sx < sy ? sx : sy;
    out.width = width;
    out.height = height;
    for (Element& e : out.elements){
        const Element o = e;
        switch (e.type){
            case ElementType::Line:
                e.x1 = scaled(o.x1, sx);
                e.x2 = scaled(o.x2, sx);
                e.y1 = scaled(o.y1, sy);
                e.y2 = scaled(o.y2, sy);
                e.strokeWidth = scaledSize(o.strokeWidth, m, true);
                break;
            case ElementType::Bitmap:
                e.x = scaled(o.x, sx);
                e.y = scaled(o.y, sy);
                e.w = scaled(o.w, sx);
                e.h = scaled(o.h, sy);
                // Pixels by nearest neighbour, integer division as the C# code
                resetBitmap(e);
                for (int j = 0; j < e.h; j++){
                    for (int i = 0; i < e.w; i++) setBitmapPixel(e, i, j, bitmapPixel(o, i * o.w / e.w, j * o.h / e.h));
                }
                break;
            default:
                e.x = scaled(o.x, sx);
                e.y = scaled(o.y, sy);
                e.w = scaled(o.w, sx);
                e.h = scaled(o.h, sy);
                if (e.type == ElementType::Rect || e.type == ElementType::Ellipse || e.type == ElementType::Bar){
                    e.strokeWidth = scaledSize(o.strokeWidth, m, true);
                }
                if (e.type == ElementType::Rect) e.cut = scaledSize(o.cut, m, true);
                if (e.type == ElementType::Text) e.size = scaledSize(o.size, m, false);
                break;
        }
    }
    return out;
}

// ---------------------------------------------------------------- placeholders

namespace {

const std::string* lookUp(const std::string& key, const Values& given, const Design& d){
    const auto it = given.find(key);
    if (it != given.end()) return &it->second;   // an empty string counts as given
    return d.sampleValue(key);
}

// The scan of §6.8, shared by substitute() and placeholderKeys()
template <typename OnKey>
std::string scan(const std::string& s, OnKey onKey){
    std::string out;
    size_t i = 0;
    while (i < s.size()){
        const char c = s[i];
        if (c == '{' && i + 1 < s.size() && s[i + 1] == '{'){
            out += '{';
            i += 2;
        } else if (c == '}' && i + 1 < s.size() && s[i + 1] == '}'){
            out += '}';
            i += 2;
        } else if (c == '{'){
            const size_t close = s.find('}', i + 1);
            if (close == std::string::npos){
                out.append(s, i, std::string::npos);
                break;
            }
            const std::string key = s.substr(i + 1, close - i - 1);
            const std::string* v = onKey(key);
            if (v) out += *v;
            else out.append(s, i, close - i + 1);
            i = close + 1;
        } else {
            out += c;
            i++;
        }
    }
    return out;
}

std::string trim(const std::string& s){
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

bool equalsNoCase(const std::string& a, const char* b){
    size_t i = 0;
    for (; b[i]; i++){
        if (i >= a.size()) return false;
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        if (c != b[i]) return false;
    }
    return i == a.size();
}

}  // namespace

std::string substitute(const std::string& text, const Values& given, const Design& d){
    return scan(text, [&](const std::string& key){ return lookUp(key, given, d); });
}

bool isShown(const Element& e, const Values& given, const Design& d){
    if (e.showIf.empty()) return true;
    const std::string* v = lookUp(e.showIf, given, d);
    if (!v) return false;
    const std::string t = trim(*v);
    return !(t.empty() || t == "0" || equalsNoCase(t, "false") || equalsNoCase(t, "no") || equalsNoCase(t, "off"));
}

std::vector<std::string> placeholderKeys(const Design& d){
    std::vector<std::string> keys;
    auto add = [&](const std::string& k){
        if (k.empty()) return;
        for (const std::string& have : keys){
            if (have == k) return;
        }
        keys.push_back(k);
    };
    // Per element its text's or value's keys, then its showIf; then the
    // design's own sample values (the C# order)
    for (const Element& e : d.elements){
        if (e.type == ElementType::Text || e.type == ElementType::Bar){
            scan(e.type == ElementType::Text ? e.text : e.value, [&](const std::string& key) -> const std::string* {
                add(key);
                return nullptr;
            });
        }
        add(e.showIf);
    }
    for (const auto& kv : d.values) add(kv.first);
    return keys;
}

// ---------------------------------------------------------------- generated designs

Design testPattern(const Profile& p){
    Design d;
    const int W = p.width, H = p.height, V = p.visibleHeight > 0 ? p.visibleHeight : p.height;
    d.width = W;
    d.height = H;
    d.name = "Test pattern";
    d.elements.push_back(Element::makeRect(0, 0, W, H, Paint::None, Paint::Black, 1));
    for (int x = 0; x < W; x += 8){
        const int len = x % 32 == 0 ? 8 : 4;
        d.elements.push_back(Element::makeLine(x, 0, x, len - 1));
        d.elements.push_back(Element::makeLine(x, H - 1, x, H - len));
    }
    for (int y = 0; y < H; y += 8){
        const int len = y % 32 == 0 ? 8 : 4;
        d.elements.push_back(Element::makeLine(0, y, len - 1, y));
        d.elements.push_back(Element::makeLine(W - 1, y, W - len, y));
    }
    if (V < H){
        for (int x = 0; x < W; x += 8) d.elements.push_back(Element::makeLine(x, V - 1, x + 3, V - 1));
    }
    d.elements.push_back(Element::makeText(12, 8, 120, 30, "TOP", FontFace::Sans, 28, true));
    const int cx = W / 2;
    d.elements.push_back(Element::makeLine(cx, 30, cx, V - 12, Paint::Black, 4));
    d.elements.push_back(Element::makeLine(cx, 12, cx - 12, 26, Paint::Black, 4));
    d.elements.push_back(Element::makeLine(cx, 12, cx + 12, 26, Paint::Black, 4));
    d.elements.push_back(Element::makeRect(W - 60, V - 40, 48, 28, Paint::Red, Paint::None));
    if (p.hasYellow()) d.elements.push_back(Element::makeRect(W - 112, V - 40, 48, 28, Paint::Yellow, Paint::None));
    char size[32];
    snprintf(size, sizeof(size), "%d\xC3\x97%d", W, H);   // U+00D7
    d.elements.push_back(Element::makeText(12, V - 28, 120, 16, size, FontFace::Sans, 14));
    return d;
}

}  // namespace eptag
