#pragma once

// Drawing, by the rules of docs/design.md §6 that the C# renderer follows too:
// pixel centres, doubles, round half up. render() draws a design; Canvas is
// the same drawing for code that does not use JSON.

#include <functional>
#include <string>
#include <vector>

#include "design.h"
#include "image.h"

namespace eptag {

// Decodes an image file (PNG, JPEG, BMP, GIF) to RGBA. imageio.h's
// decodeImage() is the default when the library is built with stb.
using ImageDecoder = std::function<bool(const std::vector<uint8_t>& file, RgbaImage& out)>;

// The tag's colours (a black-and-white tag: both false). A colour the tag
// lacks draws as its other colour, else black (fitInk); pictures get only the
// colours the tag has.
struct RenderOptions {
    bool         red = true;
    bool         yellow = true;
    ImageDecoder decode;       // empty: decodeImage() if available, else images are skipped
};
RenderOptions renderOptionsFor(const Profile& profile);

struct TextStyle {
    FontFace face = FontFace::Sans;
    bool     bold = false;
    int      size = 16;          // em size in px
    Paint    color = Paint::Black;
    HAlign   align = HAlign::Left;
    VAlign   valign = VAlign::Top;
    bool     wrap = false;
    bool     fit = false;
    double   lineSpacing = 1.0;
};

struct ImageStyle {
    ImageFit fit = ImageFit::Contain;
    bool     dither = true;
    int      threshold = 128;
    bool     red = true;
    bool     invert = false;
    int      brightness = 0;
    int      contrast = 0;
    bool     yellow = true;
};

class Canvas {
public:
    // All four colours by default; a black-and-white tag needs both flags false
    Canvas(int width, int height, Ink background = Ink::White, bool red = true, bool yellow = true);
    // The profile's drawing size and colours
    explicit Canvas(const Profile& profile, Ink background = Ink::White);

    int           width() const { return b_.width(); }
    int           height() const { return b_.height(); }
    bool          red() const { return red_; }
    bool          yellow() const { return yellow_; }
    const Bitmap& bitmap() const { return b_; }
    Bitmap&       bitmap() { return b_; }

    void clear(Ink ink);
    void pixel(int x, int y, Paint p);
    void rect(int x, int y, int w, int h, Paint fill, Paint stroke = Paint::None, int strokeWidth = 1, int cut = 0);
    void ellipse(int x, int y, int w, int h, Paint fill, Paint stroke = Paint::None, int strokeWidth = 1);
    void line(int x1, int y1, int x2, int y2, Paint stroke = Paint::Black, int width = 1);
    // A line with float end points (no +0.5): what the mech font strokes are
    void lineF(double ax, double ay, double bx, double by, double width, Paint p);
    void bar(int x, int y, int w, int h, double value, double max, Paint fill = Paint::Black,
             Paint stroke = Paint::Black, int strokeWidth = 1);

    // One line of text with its baseline at (x, baseline), x the left edge
    void   text(double x, double baseline, const std::string& s, FontFace face, bool bold, int size, Paint color);
    double textWidth(const std::string& s, FontFace face, bool bold, int size) const;
    // Laid out in a box (§6.5); returns the size used (after fit)
    int    textBox(int x, int y, int w, int h, const std::string& s, const TextStyle& st);

    // A picture fitted in a box (§6.6)
    void image(int x, int y, int w, int h, const RgbaImage& img, const ImageStyle& st = ImageStyle());
    // A bitmap 1:1; pixels equal to transparentInk (255 = none) are skipped
    void blit(int x, int y, const Bitmap& b, int transparentInk = 255);

    // One design element (placeholders and showIf resolved against d)
    void draw(const Element& e, const Design& d, const Values& values = Values(),
              const ImageDecoder& decode = ImageDecoder());

private:
    void set(int x, int y, Paint p);
    Ink  paintInk(Paint p) const;   // the ink this canvas draws for a paint (not None)

    Bitmap b_;
    bool   red_ = true;
    bool   yellow_ = true;
};

Bitmap render(const Design& d, const Values& values = Values(), const RenderOptions& options = RenderOptions());

// The design at the profile's drawing size (width x height): a design of
// width x height or width x visibleHeight is drawn as it is, any other size
// is scaled to width x visibleHeight (scaleTo); rows below are white
Bitmap renderForProfile(const Design& d, const Profile& profile, const Values& values = Values(),
                        const ImageDecoder& decode = ImageDecoder());

// §6.5 layout helpers (exposed for editors: caret placement, measuring)
std::vector<std::string> layoutLines(const std::string& text, FontFace face, bool bold, int size, bool wrap, int boxWidth);
int fitSize(const std::string& text, const TextStyle& st, int boxWidth, int boxHeight);

// The fill rule of §6.5 for any closed polygons (non-zero winding, pixel centres)
void fillPolygons(Bitmap& b, const std::vector<std::vector<PointD>>& polys, Ink ink);

}  // namespace eptag
