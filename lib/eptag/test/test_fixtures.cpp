// The C# renderer's images (testdata/render/, written by the .NET tests) drawn
// again here: both renderers follow docs/design.md §6 and §6.10, so every
// pixel must match. Each mismatch is reported with its count and the first
// differing pixel, so a difference can be traced to one rule.

#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "eptag/eptag.h"

using namespace eptag;

namespace {

std::string unescape(const std::string& s){
    std::string out;
    for (size_t i = 0; i < s.size(); i++){
        if (s[i] == '%' && i + 2 < s.size()){
            out += static_cast<char>(strtol(s.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

struct Fixture {
    std::string name;
    bool        red = true;
    bool        yellow = true;
    Values      values;
};

std::vector<Fixture> readList(const std::string& path){
    std::vector<Fixture> list;
    std::vector<uint8_t> bytes;
    if (!readFile(path, bytes)) return list;
    const std::string text(bytes.begin(), bytes.end());
    size_t pos = 0;
    while (pos < text.size()){
        size_t nl = text.find('\n', pos);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(pos, nl - pos);
        pos = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        Fixture f;
        f.name = line.substr(0, colon);
        size_t i = colon + 1;
        while (i < line.size()){
            while (i < line.size() && line[i] == ' ') i++;
            const size_t end = std::min(line.find(' ', i), line.size());
            const std::string kv = line.substr(i, end - i);
            i = end;
            const size_t eq = kv.find('=');
            if (eq == std::string::npos) continue;
            const std::string k = unescape(kv.substr(0, eq)), v = unescape(kv.substr(eq + 1));
            if (k == "red") f.red = v != "0";
            else if (k == "yellow") f.yellow = v != "0";
            else f.values[k] = v;
        }
        list.push_back(f);
    }
    return list;
}

Ink fixtureInk(const uint8_t* p, bool& ok){
    ok = true;
    if (p[0] == 255 && p[1] == 255 && p[2] == 255) return Ink::White;
    if (p[0] == 0 && p[1] == 0 && p[2] == 0) return Ink::Black;
    if (p[0] == 255 && p[1] == 0 && p[2] == 0) return Ink::Red;
    if (p[0] == 255 && p[1] == 255 && p[2] == 0) return Ink::Yellow;
    ok = false;
    return Ink::White;
}

const char* inkName(Ink i){
    return i == Ink::White ? "white" : i == Ink::Black ? "black" : i == Ink::Yellow ? "yellow" : "red";
}

}  // namespace

TEST(render_fixtures_match_csharp){
    const std::string dir = check::root() + "/testdata/render/";
    const std::vector<Fixture> list = readList(dir + "fixtures.txt");
    if (list.empty()){
        printf("  (no testdata/render/fixtures.txt: skipped)\n");
        return;
    }
    if (!imageIoAvailable()) printf("  (built without stb: image fixtures cannot match)\n");
    int matched = 0;
    for (const Fixture& f : list){
        Design d;
        std::string err;
        const bool parsed = loadDesignFile(dir + f.name + ".eptag", d, &err);
        CHECK(parsed);
        if (!parsed){
            printf("  %s: %s\n", f.name.c_str(), err.c_str());
            continue;
        }
        RgbaImage expected;
        const bool read = readPpm(dir + f.name + ".ppm", expected);
        CHECK(read);
        if (!read){
            printf("  %s: cannot read the .ppm\n", f.name.c_str());
            continue;
        }
        RenderOptions o;
        o.red = f.red;
        o.yellow = f.yellow;
        const Bitmap got = render(d, f.values, o);
        if (got.width() != expected.width() || got.height() != expected.height()){
            check::failures()++;
            printf("  %-28s size %dx%d, expected %dx%d\n", f.name.c_str(), got.width(), got.height(), expected.width(),
                   expected.height());
            continue;
        }
        int diff = 0, firstX = -1, firstY = -1;
        Ink firstGot = Ink::White, firstWant = Ink::White;
        for (int y = 0; y < got.height(); y++){
            for (int x = 0; x < got.width(); x++){
                bool ok = true;
                const Ink want = fixtureInk(&expected.data()[(static_cast<size_t>(y) * expected.width() + x) * 4], ok);
                if (ok && got.get(x, y) == want) continue;
                if (diff++ == 0){
                    firstX = x;
                    firstY = y;
                    firstGot = got.get(x, y);
                    firstWant = want;
                }
            }
        }
        check::checks()++;
        if (diff){
            check::failures()++;
            printf("  %-28s %5d pixels differ; first (%d, %d): %s, expected %s\n", f.name.c_str(), diff, firstX, firstY,
                   inkName(firstGot), inkName(firstWant));
            if (getenv("EPTAG_DUMP")) writePpm("/tmp/eptag-" + f.name + ".ppm", got);
        } else {
            matched++;
        }
    }
    printf("  %d of %d fixtures identical to the C# renderer\n", matched, static_cast<int>(list.size()));

    // The comparison can fail: the colour shapes drawn with red differ from
    // the black-and-white image of the same design
    Design shapes;
    RgbaImage bw;
    if (loadDesignFile(dir + "shapes.eptag", shapes) && readPpm(dir + "shapes-bw.ppm", bw)){
        const Bitmap colour = render(shapes);
        int differ = 0;
        for (int y = 0; y < colour.height() && y < bw.height(); y++){
            for (int x = 0; x < colour.width() && x < bw.width(); x++){
                bool ok = true;
                if (colour.get(x, y) != fixtureInk(&bw.data()[(static_cast<size_t>(y) * bw.width() + x) * 4], ok)) differ++;
            }
        }
        CHECK(differ > 0);
    }
}
