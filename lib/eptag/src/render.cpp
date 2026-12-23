// The renderer of docs/design.md §6, evaluated in the order of §6.10 so that
// the C# renderer and this one produce the same doubles and the same pixels.
// Build with -ffp-contract=off: a fused multiply-add would round differently.

#include "eptag/render.h"

#include <locale.h>
#include <math.h>
#include <stdlib.h>

#include <algorithm>

#include "area_average.h"
#include "eptag/imageio.h"
#include "eptag/json.h"

namespace eptag {

namespace {

int iround(double v){ return static_cast<int>(floor(v + 0.5)); }   // §6.1: half up, both languages

// An int range from doubles, clamped first so that huge values cannot overflow
int clampToInt(double v, int lo, int hi){
    if (!(v >= lo)) return lo;   // also NaN
    if (v > hi) return hi;
    return static_cast<int>(v);
}

// ------------------------------------------------------------ text metrics

struct MechMetrics {
    double c, u, h;
    int    wt;
};

MechMetrics mechMetrics(int S, bool bold){
    MechMetrics m;
    m.c = 0.7 * S;
    const int wt = static_cast<int>(floor(S * (bold ? 0.14 : 0.09) + 0.5));
    m.wt = bold ? (wt < 2 ? 2 : wt) : (wt < 1 ? 1 : wt);
    m.u = (m.c - m.wt) / 6;
    m.h = m.wt / 2.0;
    return m;
}

double measureLine(const std::string& s, FontFace face, bool bold, int size){
    double w = 0.0;
    size_t i = 0;
    if (face == FontFace::Mech){
        const MechMetrics m = mechMetrics(size, bold);
        bool any = false;
        while (i < s.size()){
            const MechGlyph& g = mechGlyph(nextCodePoint(s, i));
            w += g.cols * m.u + m.wt + m.wt;
            any = true;
        }
        return any ? w - m.wt : 0.0;   // the last glyph's spacing is not part of the line
    }
    const TrueTypeFont* f = embeddedFont(face, bold);
    if (!f || !f->loaded()) return 0.0;
    const double k = size / static_cast<double>(f->unitsPerEm());
    while (i < s.size()) w += f->advanceWidth(f->glyphIndex(nextCodePoint(s, i))) * k;
    return w;
}

// ------------------------------------------------------------ glyph outlines

struct PolyBuilder {
    std::vector<PointD>& poly;
    PointD               cur;

    void lineTo(const PointD& p){
        poly.push_back(p);
        cur = p;
    }
    // 8 lines at t = 1/8 ... 8/8 (§6.5), on the mapped points (§6.10)
    void quadTo(const PointD& c, const PointD& p){
        const PointD p0 = cur;
        for (int n = 1; n <= 8; n++){
            const double t = n / 8.0;
            const double mt = 1 - t;
            PointD q;
            q.x = mt * mt * p0.x + 2 * t * mt * c.x + t * t * p.x;
            q.y = mt * mt * p0.y + 2 * t * mt * c.y + t * t * p.y;
            poly.push_back(q);
        }
        cur = p;
    }
};

PointD midpoint(const PointD& a, const PointD& b){
    PointD m;
    m.x = (a.x + b.x) * 0.5;
    m.y = (a.y + b.y) * 0.5;
    return m;
}

void appendGlyphPolys(const TrueTypeFont& f, int glyph, double penX, double baseline, double k,
                      std::vector<std::vector<PointD>>& polys){
    std::vector<TrueTypeFont::Contour> contours;
    f.glyphContours(glyph, contours);
    std::vector<PointD> P;
    for (const TrueTypeFont::Contour& ct : contours){
        const size_t n = ct.pts.size();
        if (n == 0) continue;
        P.resize(n);
        for (size_t i = 0; i < n; i++){
            P[i].x = penX + ct.pts[i].x * k;
            P[i].y = baseline - ct.pts[i].y * k;
        }
        // The start: the first point if on-curve; else the last if on-curve;
        // else the midpoint of the two
        PointD start;
        size_t from = 0, to = n;   // the points walked after the start
        if (ct.onCurve[0]){
            start = P[0];
            from = 1;
        } else if (ct.onCurve[n - 1]){
            start = P[n - 1];
            to = n - 1;
        } else {
            start = midpoint(P[0], P[n - 1]);
        }
        polys.push_back(std::vector<PointD>());
        std::vector<PointD>& poly = polys.back();
        poly.push_back(start);
        PolyBuilder b{poly, start};
        bool   haveCtrl = false;
        PointD ctrl = start;
        for (size_t i = from; i <= to; i++){
            const bool closing = i == to;
            const PointD& q = closing ? start : P[i];
            const bool on = closing || ct.onCurve[i];
            if (on){
                if (haveCtrl) b.quadTo(ctrl, q);
                else b.lineTo(q);
                haveCtrl = false;
            } else if (haveCtrl){
                const PointD m = midpoint(ctrl, q);
                b.quadTo(ctrl, m);
                ctrl = q;
            } else {
                ctrl = q;
                haveCtrl = true;
            }
        }
    }
}

// ------------------------------------------------------------ number parsing

std::string trimSpace(const std::string& s){
    size_t a = 0, b = s.size();
    auto space = [](char c){ return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };   // the C# TrimAscii set
    while (a < b && space(s[a])) a++;
    while (b > a && space(s[b - 1])) b--;
    return s.substr(a, b - a);
}

// §6.8: trimmed, ',' -> '.', and the whole text must match
// [+-]?[0-9]+(\.[0-9]+)?([eE][+-]?[0-9]+)? (".5", "5." and "47%" are 0)
double parseBarValue(const std::string& text){
    std::string s = trimSpace(text);
    for (char& c : s){
        if (c == ',') c = '.';
    }
    const size_t n = s.size();
    size_t i = 0;
    auto digits = [&](){
        const size_t from = i;
        while (i < n && s[i] >= '0' && s[i] <= '9') i++;
        return i > from;
    };
    if (i < n && (s[i] == '+' || s[i] == '-')) i++;
    if (!digits()) return 0.0;
    if (i < n && s[i] == '.'){
        i++;
        if (!digits()) return 0.0;
    }
    if (i < n && (s[i] == 'e' || s[i] == 'E')){
        i++;
        if (i < n && (s[i] == '+' || s[i] == '-')) i++;
        if (!digits()) return 0.0;
    }
    if (i != n) return 0.0;
    // strtod follows the C locale's decimal point; a host program may have
    // changed it (setlocale), so write the number the way strtod reads it
    const char point = localeconv()->decimal_point[0];
    if (point != '.'){
        for (char& c : s){
            if (c == '.') c = point;
        }
    }
    return strtod(s.c_str(), nullptr);
}

}  // namespace

// ---------------------------------------------------------------- fill rule

void fillPolygons(Bitmap& b, const std::vector<std::vector<PointD>>& polys, Ink ink){
    struct Edge {
        double x0, y0, x1, y1;
    };
    std::vector<Edge> edges;
    double minY = 0, maxY = 0;
    for (const std::vector<PointD>& p : polys){
        const size_t n = p.size();
        if (n < 2) continue;
        for (size_t i = 0; i < n; i++){
            const PointD& a = p[i];
            const PointD& c = p[(i + 1) % n];
            if (a.y == c.y) continue;   // horizontal edges never cross a row centre
            const Edge e = {a.x, a.y, c.x, c.y};
            if (edges.empty()){
                minY = std::min(a.y, c.y);
                maxY = std::max(a.y, c.y);
            }
            minY = std::min(minY, std::min(a.y, c.y));
            maxY = std::max(maxY, std::max(a.y, c.y));
            edges.push_back(e);
        }
    }
    if (edges.empty()) return;
    const int W = b.width(), H = b.height();
    const int j0 = clampToInt(floor(minY) - 1, 0, H), j1 = clampToInt(ceil(maxY) + 1, 0, H);
    struct Crossing {
        double x;
        int    winding;
    };
    std::vector<Crossing> xs;
    for (int j = j0; j < j1; j++){
        const double yc = j + 0.5;
        xs.clear();
        for (const Edge& e : edges){
            int winding;
            if (e.y0 <= yc && yc < e.y1) winding = 1;
            else if (e.y1 <= yc && yc < e.y0) winding = -1;
            else continue;
            const Crossing c = {e.x0 + (yc - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0), winding};
            xs.push_back(c);
        }
        std::stable_sort(xs.begin(), xs.end(), [](const Crossing& a, const Crossing& c){ return a.x < c.x; });
        int w = 0;
        for (size_t k = 0; k + 1 < xs.size(); k++){
            w += xs[k].winding;
            if (w == 0) continue;
            // Centres in [xa, xb): i from ceil(xa - 0.5) to ceil(xb - 0.5) - 1
            const int i0 = clampToInt(ceil(xs[k].x - 0.5), 0, W);
            const int i1 = clampToInt(ceil(xs[k + 1].x - 0.5), 0, W);
            for (int i = i0; i < i1; i++) b.set(i, j, ink);
        }
    }
}

// ---------------------------------------------------------------- layout

std::vector<std::string> layoutLines(const std::string& text, FontFace face, bool bold, int size, bool wrap, int boxWidth){
    std::string t;
    t.reserve(text.size());
    for (char c : text){
        if (c != '\r') t += c;
    }
    std::vector<std::string> lines;
    size_t start = 0;
    for (;;){
        const size_t nl = t.find('\n', start);
        const std::string para = t.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        if (!wrap){
            lines.push_back(para);
        } else {
            // Words: runs of characters other than U+0020
            std::vector<std::string> words;
            size_t i = 0;
            while (i < para.size()){
                while (i < para.size() && para[i] == ' ') i++;
                const size_t w0 = i;
                while (i < para.size() && para[i] != ' ') i++;
                if (i > w0) words.push_back(para.substr(w0, i - w0));
            }
            if (words.empty()){
                lines.push_back(std::string());
            } else {
                std::string line = words[0];
                for (size_t k = 1; k < words.size(); k++){
                    const std::string candidate = line + " " + words[k];
                    if (measureLine(candidate, face, bold, size) <= boxWidth){
                        line = candidate;
                    } else {
                        lines.push_back(line);
                        line = words[k];
                    }
                }
                lines.push_back(line);
            }
        }
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return lines;
}

namespace {

bool fits(const std::vector<std::string>& lines, const TextStyle& st, int S, int boxW, int boxH){
    for (const std::string& l : lines){
        if (measureLine(l, st.face, st.bold, S) > boxW) return false;
    }
    const double P = S * 1.2 * st.lineSpacing;
    const double H = (static_cast<int>(lines.size()) - 1) * P + 1.2 * S;
    return H <= boxH;
}

}  // namespace

int fitSize(const std::string& text, const TextStyle& st, int boxW, int boxH){
    int S = st.size;
    if (!st.fit) return S;
    while (S > 6 && !fits(layoutLines(text, st.face, st.bold, S, st.wrap, boxW), st, S, boxW, boxH)) S--;
    return S;
}

// ---------------------------------------------------------------- canvas

namespace {
Paint paintOf(Ink ink){
    return ink == Ink::White ? Paint::White : ink == Ink::Red ? Paint::Red : ink == Ink::Yellow ? Paint::Yellow : Paint::Black;
}
}  // namespace

Canvas::Canvas(int width, int height, Ink background, bool red, bool yellow)
    : b_(width, height, fitInk(background, red, yellow)), red_(red), yellow_(yellow) {}

Canvas::Canvas(const Profile& p, Ink background): Canvas(p.width, p.height, background, p.hasRed(), p.hasYellow()) {}

void Canvas::clear(Ink ink){ b_.fill(fitInk(ink, red_, yellow_)); }

Ink Canvas::paintInk(Paint p) const {
    const Ink ink = p == Paint::White ? Ink::White : p == Paint::Red ? Ink::Red : p == Paint::Yellow ? Ink::Yellow : Ink::Black;
    return fitInk(ink, red_, yellow_);
}

void Canvas::set(int x, int y, Paint p){
    if (p == Paint::None || x < 0 || y < 0 || x >= b_.width() || y >= b_.height()) return;
    b_.set(x, y, paintInk(p));
}

void Canvas::pixel(int x, int y, Paint p){ set(x, y, p); }

void Canvas::rect(int x, int y, int w, int h, Paint fill, Paint stroke, int s, int cut){
    if (w <= 0 || h <= 0) return;
    const int x0 = x, x1 = x + w, y0 = y, y1 = y + h;
    const double c = cut;
    const bool hasStroke = stroke != Paint::None && s > 0;
    const double ci = c + s * sqrt(2.0);   // the inner shape's diagonal limit, from the outer box
    const int ix0 = x0 + s, ix1 = x1 - s, iy0 = y0 + s, iy1 = y1 - s;
    const int i0 = std::max(x0, 0), i1 = std::min(x1, b_.width());
    const int j0 = std::max(y0, 0), j1 = std::min(y1, b_.height());
    for (int j = j0; j < j1; j++){
        const double py = j + 0.5;
        for (int i = i0; i < i1; i++){
            const double px = i + 0.5;
            // Inside the box already (the loops); the cuts
            if (cut > 0){
                if ((px - x0) + (py - y0) < c || (x1 - px) + (py - y0) < c || (x1 - px) + (y1 - py) < c ||
                    (px - x0) + (y1 - py) < c){
                    continue;
                }
            }
            bool inner = true;
            if (hasStroke){
                inner = px >= ix0 && px < ix1 && py >= iy0 && py < iy1;
                if (inner && cut > 0){
                    inner = (px - x0) + (py - y0) >= ci && (x1 - px) + (py - y0) >= ci && (x1 - px) + (y1 - py) >= ci &&
                            (px - x0) + (y1 - py) >= ci;
                }
            }
            if (inner) set(i, j, fill);
            else set(i, j, stroke);
        }
    }
}

void Canvas::ellipse(int x, int y, int w, int h, Paint fill, Paint stroke, int s){
    if (w <= 0 || h <= 0) return;
    const double cx = x + w / 2.0, cy = y + h / 2.0;
    const double a = w / 2.0, b = h / 2.0;
    const bool hasStroke = stroke != Paint::None && s > 0;
    const double ai = a - s, bi = b - s;
    const bool innerEmpty = ai <= 0 || bi <= 0;
    const int i0 = std::max(x, 0), i1 = std::min(x + w, b_.width());
    const int j0 = std::max(y, 0), j1 = std::min(y + h, b_.height());
    for (int j = j0; j < j1; j++){
        const double py = j + 0.5;
        for (int i = i0; i < i1; i++){
            const double px = i + 0.5;
            const double u = (px - cx) / a, v = (py - cy) / b;
            if (!(u * u + v * v <= 1.0)) continue;
            bool inner = true;
            if (hasStroke){
                if (innerEmpty){
                    inner = false;
                } else {
                    const double ui = (px - cx) / ai, vi = (py - cy) / bi;
                    inner = ui * ui + vi * vi <= 1.0;
                }
            }
            if (inner) set(i, j, fill);
            else set(i, j, stroke);
        }
    }
}

void Canvas::line(int x1, int y1, int x2, int y2, Paint stroke, int width){
    if (stroke == Paint::None || width <= 0) return;
    lineF(x1 + 0.5, y1 + 0.5, x2 + 0.5, y2 + 0.5, width, stroke);
}

void Canvas::lineF(double ax, double ay, double bx, double by, double width, Paint p){
    if (p == Paint::None || !(width > 0)) return;
    const double ex = bx - ax, ey = by - ay;
    const double L = sqrt(ex * ex + ey * ey);
    double dx = 1.0, dy = 0.0;
    if (L > 0){
        dx = ex / L;
        dy = ey / L;
    }
    const double nx = -dy, ny = dx;
    const double mx = (ax + bx) * 0.5, my = (ay + by) * 0.5;
    const double h = width / 2.0;
    const double half = L / 2 + h;
    // The pixels to test: the bounding box of the four corners M ± d·half ±
    // n·h, one pixel wider each way (the test below decides, so a wider box
    // only costs time, and cannot depend on how the corners round)
    double minX = mx, maxX = mx, minY = my, maxY = my;
    for (int sd = -1; sd <= 1; sd += 2){
        for (int sn = -1; sn <= 1; sn += 2){
            const double cx = mx + sd * dx * half + sn * nx * h;
            const double cy = my + sd * dy * half + sn * ny * h;
            minX = std::min(minX, cx);
            maxX = std::max(maxX, cx);
            minY = std::min(minY, cy);
            maxY = std::max(maxY, cy);
        }
    }
    const int i0 = clampToInt(floor(minX) - 1, 0, b_.width()), i1 = clampToInt(ceil(maxX) + 1, 0, b_.width());
    const int j0 = clampToInt(floor(minY) - 1, 0, b_.height()), j1 = clampToInt(ceil(maxY) + 1, 0, b_.height());
    for (int j = j0; j < j1; j++){
        const double py = j + 0.5;
        const double qy = py - my;
        for (int i = i0; i < i1; i++){
            const double px = i + 0.5;
            const double qx = px - mx;
            const double along = qx * dx + qy * dy;
            const double across = qx * nx + qy * ny;
            if (-h <= across && across < h && -half <= along && along < half) set(i, j, p);
        }
    }
}

void Canvas::bar(int x, int y, int w, int h, double value, double max, Paint fill, Paint stroke, int strokeWidth){
    // No frame when the stroke is none: the fill then starts at the box
    const int s = stroke == Paint::None ? 0 : std::max(0, strokeWidth);
    if (s > 0) rect(x, y, w, h, Paint::None, stroke, s, 0);
    double f = 0.0;
    if (max > 0){
        f = value / max;
        if (!(f >= 0)) f = 0;   // also NaN
        if (f > 1) f = 1;
    }
    const int filled = static_cast<int>(floor(f * (w - 2 * s) + 0.5));
    if (filled > 0) rect(x + s, y + s, filled, h - 2 * s, fill, Paint::None);
}

double Canvas::textWidth(const std::string& s, FontFace face, bool bold, int size) const {
    return measureLine(s, face, bold, size);
}

void Canvas::text(double x, double baseline, const std::string& s, FontFace face, bool bold, int size, Paint color){
    if (color == Paint::None || s.empty()) return;
    size_t i = 0;
    double penX = x;
    if (face == FontFace::Mech){
        const MechMetrics m = mechMetrics(size, bold);
        while (i < s.size()){
            const MechGlyph& g = mechGlyph(nextCodePoint(s, i));
            const double* d = g.lines;
            while (*d > 0){
                const int n = static_cast<int>(*d++);
                for (int k = 0; k + 1 < n; k++){
                    const double ax = penX + d[2 * k] * m.u + m.h;
                    const double ay = baseline - (d[2 * k + 1] * m.u + m.h);
                    const double bx = penX + d[2 * k + 2] * m.u + m.h;
                    const double by = baseline - (d[2 * k + 3] * m.u + m.h);
                    lineF(ax, ay, bx, by, m.wt, color);
                }
                d += 2 * n;
            }
            penX += g.cols * m.u + m.wt + m.wt;
        }
        return;
    }
    const TrueTypeFont* f = embeddedFont(face, bold);
    if (!f || !f->loaded()) return;
    const double k = size / static_cast<double>(f->unitsPerEm());
    std::vector<std::vector<PointD>> polys;
    while (i < s.size()){
        const int g = f->glyphIndex(nextCodePoint(s, i));
        appendGlyphPolys(*f, g, penX, baseline, k, polys);
        penX += f->advanceWidth(g) * k;
    }
    // All the line's contours together, so overlapping glyphs stay filled
    fillPolygons(b_, polys, paintInk(color));
}

int Canvas::textBox(int x, int y, int w, int h, const std::string& s, const TextStyle& st){
    const int S = fitSize(s, st, w, h);
    const std::vector<std::string> lines = layoutLines(s, st.face, st.bold, S, st.wrap, w);
    const int n = static_cast<int>(lines.size());
    const double P = S * 1.2 * st.lineSpacing;
    const double H = (n - 1) * P + 1.2 * S;
    double top = y;
    if (st.valign == VAlign::Middle) top = y + (h - H) / 2;
    else if (st.valign == VAlign::Bottom) top = y + h - H;
    for (int k = 0; k < n; k++){
        const double width = measureLine(lines[k], st.face, st.bold, S);
        double lx = x;
        if (st.align == HAlign::Center) lx = x + (w - width) / 2;
        else if (st.align == HAlign::Right) lx = x + w - width;
        const double baseline = top + 0.95 * S + k * P;
        text(lx, baseline, lines[k], st.face, st.bold, S, st.color);
    }
    return S;
}

void Canvas::image(int x, int y, int w, int h, const RgbaImage& img, const ImageStyle& st){
    const int iw = img.width(), ih = img.height();
    if (w <= 0 || h <= 0 || iw <= 0 || ih <= 0) return;
    int dw = w, dh = h, ox = x, oy = y;
    if (st.fit != ImageFit::Stretch){
        const double rw = static_cast<double>(w) / iw, rh = static_cast<double>(h) / ih;
        const double s = st.fit == ImageFit::Contain ? std::min(rw, rh) : std::max(rw, rh);
        dw = std::max(1, iround(iw * s));
        dh = std::max(1, iround(ih * s));
        ox = x + static_cast<int>(floor((w - dw) / 2.0));
        oy = y + static_cast<int>(floor((h - dh) / 2.0));
    }

    // Steps 1-2 for one source channel value: over white, then contrast and
    // brightness, all in doubles (computed where used: a photo's worth of
    // doubles would not fit a small device)
    const double gain = 1 + st.contrast / 100.0;
    const double lift = st.brightness * 1.28;
    const uint8_t* px = img.data().data();
    auto channel = [&](int sx, int sy, int c) -> double {
        const uint8_t* p = px + (static_cast<size_t>(sy) * iw + sx) * 4;
        const int alpha = p[3];
        double v = (p[c] * alpha + 255 * (255 - alpha)) / 255.0;
        v = (v - 128) * gain + 128 + lift;
        return v < 0 ? 0.0 : v > 255 ? 255.0 : v;
    };

    // Step 4: area average (src/area_average.h, shared with toDesignPicture)
    std::vector<double> rgb(static_cast<size_t>(dw) * dh * 3);
    detail::areaAverage3(iw, ih, dw, dh, channel, rgb.data());

    // Steps 5-6
    QuantizeOptions q;
    q.red = st.red && red_;
    q.yellow = st.yellow && yellow_;
    q.dither = st.dither;
    q.threshold = st.threshold;
    q.invert = st.invert;
    const Bitmap out = quantizeChannels(dw, dh, rgb, q);

    // Step 7: clipped to the box and to the canvas
    for (int j = 0; j < dh; j++){
        const int py = oy + j;
        if (py < y || py >= y + h) continue;
        for (int i = 0; i < dw; i++){
            const int pxl = ox + i;
            if (pxl < x || pxl >= x + w) continue;
            set(pxl, py, paintOf(out.get(i, j)));
        }
    }
}

void Canvas::blit(int x, int y, const Bitmap& b, int transparentInk){
    for (int j = 0; j < b.height(); j++){
        for (int i = 0; i < b.width(); i++){
            const Ink ink = b.get(i, j);
            if (static_cast<int>(ink) == transparentInk) continue;
            set(x + i, y + j, paintOf(ink));
        }
    }
}

void Canvas::draw(const Element& e, const Design& d, const Values& values, const ImageDecoder& decode){
    if (!isShown(e, values, d)) return;
    switch (e.type){
        case ElementType::Rect:
            rect(e.x, e.y, e.w, e.h, e.fill, e.stroke, e.strokeWidth, e.cut);
            break;
        case ElementType::Ellipse:
            ellipse(e.x, e.y, e.w, e.h, e.fill, e.stroke, e.strokeWidth);
            break;
        case ElementType::Line:
            line(e.x1, e.y1, e.x2, e.y2, e.stroke, e.strokeWidth);
            break;
        case ElementType::Text: {
            TextStyle st;
            st.face = e.font;
            st.bold = e.bold;
            st.size = e.size;
            st.color = e.color;
            st.align = e.align;
            st.valign = e.valign;
            st.wrap = e.wrap;
            st.fit = e.fit;
            st.lineSpacing = e.lineSpacing;
            textBox(e.x, e.y, e.w, e.h, substitute(e.text, values, d), st);
            break;
        }
        case ElementType::Image: {
            if (e.src.empty()) break;
            RgbaImage img;
            const bool ok = decode ? decode(e.src, img) : decodeImage(e.src, img);
            if (!ok) break;   // an undecodable picture draws nothing
            ImageStyle st;
            st.fit = e.imageFit;
            st.dither = e.dither;
            st.threshold = e.threshold;
            st.red = e.red;
            st.yellow = e.yellow;
            st.invert = e.invert;
            st.brightness = e.brightness;
            st.contrast = e.contrast;
            image(e.x, e.y, e.w, e.h, img, st);
            break;
        }
        case ElementType::Bitmap:
            for (int j = 0; j < e.h; j++){
                for (int i = 0; i < e.w; i++){
                    const int v = bitmapPixel(e, i, j);
                    if (v) set(e.x + i, e.y + j, v == 1 ? Paint::White : v == 2 ? Paint::Black : v == 4 ? Paint::Yellow : Paint::Red);
                }
            }
            break;
        case ElementType::Bar:
            bar(e.x, e.y, e.w, e.h, parseBarValue(substitute(e.value, values, d)), e.max, e.fill, e.stroke,
                e.strokeWidth);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------- designs

namespace {
Ink inkOf(Paint p){
    return p == Paint::Black ? Ink::Black : p == Paint::Red ? Ink::Red : p == Paint::Yellow ? Ink::Yellow : Ink::White;
}
}  // namespace

RenderOptions renderOptionsFor(const Profile& p){
    RenderOptions o;
    o.red = p.hasRed();
    o.yellow = p.hasYellow();
    return o;
}

Bitmap render(const Design& d, const Values& values, const RenderOptions& options){
    Canvas c(d.width, d.height, inkOf(d.background), options.red, options.yellow);
    for (const Element& e : d.elements) c.draw(e, d, values, options.decode);
    return c.bitmap();
}

Bitmap renderForProfile(const Design& d, const Profile& p, const Values& values, const ImageDecoder& decode){
    const int V = p.visibleHeight > 0 ? p.visibleHeight : p.height;
    RenderOptions o = renderOptionsFor(p);
    o.decode = decode;
    // A design of the full drawing (the test pattern) is drawn as it is
    if (d.width == p.width && d.height == p.height) return render(d, values, o);
    const Bitmap visible = render(d.width == p.width && d.height == V ? d : scaleTo(d, p.width, V), values, o);
    return padTo(visible, p.width, p.height, Ink::White);
}

// The text card of §6.9 (C# QuickDesigns.Text): a W x H design, one centred
// sans bold line per '|' part, '!' = red
Design textDesign(const std::string& text, const Profile& p){
    const int W = p.width, V = p.visibleHeight > 0 ? p.visibleHeight : p.height;
    Design d;
    d.width = W;
    d.height = p.height;
    d.name = "Text";
    std::vector<std::string> lines;
    std::vector<bool> red;
    size_t start = 0;
    for (;;){
        const size_t bar = text.find('|', start);
        const std::string l = text.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
        const bool r = !l.empty() && l[0] == '!';
        lines.push_back(r ? l.substr(1) : l);
        red.push_back(r);
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    const int n = static_cast<int>(lines.size());
    const int row = (V - 8) / n;
    int S = std::max(6, static_cast<int>(floor(row / 1.2)));
    for (;;){
        bool wider = false;
        for (int k = 0; !wider && k < n; k++) wider = measureLine(lines[k], FontFace::Sans, true, S) > W - 8;
        if (!wider || S <= 6) break;
        S--;
    }
    for (int k = 0; k < n; k++){
        Element e = Element::makeText(4, 4 + k * row, W - 8, row, lines[k], FontFace::Sans, S, true,
                                      red[k] ? Paint::Red : Paint::Black);
        e.align = HAlign::Center;
        e.valign = VAlign::Middle;
        d.elements.push_back(e);
    }
    return d;
}

// The image card of §6.9 (C# QuickDesigns.Image): a W x H design with one
// picture fitted to the visible rows
Design imageDesign(const std::vector<uint8_t>& fileBytes, const Profile& p, bool dither){
    Design d;
    d.width = p.width;
    d.height = p.height;
    d.name = "Image";
    Element e = Element::makeImage(0, 0, p.width, p.visibleHeight > 0 ? p.visibleHeight : p.height, fileBytes);
    e.dither = dither;
    d.elements.push_back(e);
    return d;
}

}  // namespace eptag
