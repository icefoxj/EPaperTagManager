#include "cli.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>
#include <vector>

#include "att_sim.h"
#include "eptag/eptag.h"
#ifdef __linux__
#include "ble_linux.h"
#endif

namespace eptag {

namespace {

const char* const kUsage =
    "eptag " EPTAG_VERSION ": e-paper tags (Gicisky / PICKSMART and Poshiji PSJ, BLE) from the command line\n"
    "\n"
    "  eptag list [--seconds N]\n"
    "  eptag send --tag NAME (--design FILE [--set KEY=VALUE]... | --image FILE [--dither]\n"
    "             | --text \"L1|!L2\" | --test) [--preview OUT.png] [--no-send] [--simulate] [--verbose]\n"
    "  eptag render ...   as send, without sending (use --preview)\n"
    "  eptag tags         the known tags (tags.conf) and where the file is\n"
    "\n"
    "  --tag NAME       the advertised name (NEMR..., or 37391610591C on a Poshiji tag): its type comes\n"
    "                   from tags.conf, else from its advertisement\n"
    "  --type TYPE      the type when the tag is not in tags.conf (0033, 410B, PSJ-213, ...)\n"
    "  --design FILE    an .eptag design (Tag Studio); --set fills its {placeholders}\n"
    "  --image FILE     a PNG/JPEG/BMP/GIF picture, fitted; --dither for photos\n"
    "  --text \"A|!B\"    one centred line per |, ! = red\n"
    "  --test           the test pattern (rotation, mirror, visible rows)\n"
    "  --preview FILE   save what would be sent (.png, or .ppm)\n"
    "  --no-send        stop after drawing and encoding\n"
    "  --simulate       a simulated tag instead of Bluetooth\n"
    "  --seconds N      how long to scan (8)\n"
    "  --registry FILE  another tags.conf\n"
    "  --verbose        every packet\n";

struct Options {
    std::string command;
    std::string tag, type, design, image, text, preview, registry;
    bool        test = false, dither = false, noSend = false, simulate = false, verbose = false;
    int         seconds = 8;
    Values      values;
};

bool sameNoCase(const std::string& a, const std::string& b){
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++){
        if (toupper(static_cast<unsigned char>(a[i])) != toupper(static_cast<unsigned char>(b[i]))) return false;
    }
    return true;
}

int usageError(const std::string& m){
    fprintf(stderr, "eptag: %s\n(eptag --help for the options)\n", m.c_str());
    return 2;
}

// The first argument that is not an option is the command; options may come
// before or after it (eptag --simulate send --tag ... works too)
bool parse(int argc, char** argv, Options& o, std::string& err){
    for (int i = 1; i < argc; i++){
        const std::string a = argv[i];
        if (a.empty() || a[0] != '-'){
            if (!o.command.empty()){
                err = "unexpected argument \"" + a + "\"";
                return false;
            }
            o.command = a;
            continue;
        }
        auto value = [&](std::string& out) -> bool {
            if (i + 1 >= argc){
                err = a + " needs a value";
                return false;
            }
            out = argv[++i];
            return true;
        };
        if (a == "--tag"){
            if (!value(o.tag)) return false;
        } else if (a == "--type"){
            if (!value(o.type)) return false;
        } else if (a == "--design"){
            if (!value(o.design)) return false;
        } else if (a == "--image"){
            if (!value(o.image)) return false;
        } else if (a == "--text"){
            if (!value(o.text)) return false;
        } else if (a == "--preview"){
            if (!value(o.preview)) return false;
        } else if (a == "--registry"){
            if (!value(o.registry)) return false;
        } else if (a == "--set"){
            std::string kv;
            if (!value(kv)) return false;
            const size_t eq = kv.find('=');
            if (eq == std::string::npos || eq == 0){
                err = "--set takes KEY=VALUE (got \"" + kv + "\")";
                return false;
            }
            o.values[kv.substr(0, eq)] = kv.substr(eq + 1);
        } else if (a == "--seconds"){
            std::string s;
            if (!value(s)) return false;
            o.seconds = atoi(s.c_str());
            if (o.seconds < 1 || o.seconds > 120){
                err = "--seconds takes 1 to 120";
                return false;
            }
        } else if (a == "--test"){
            o.test = true;
        } else if (a == "--dither"){
            o.dither = true;
        } else if (a == "--no-send"){
            o.noSend = true;
        } else if (a == "--simulate"){
            o.simulate = true;
        } else if (a == "--verbose" || a == "-v"){
            o.verbose = true;
        } else {
            err = "unknown option " + a;
            return false;
        }
    }
    if (o.command.empty()){
        err = "no command";
        return false;
    }
    return true;
}

Registry loadRegistry(const Options& o, std::string& path){
    path = o.registry.empty() ? Registry::defaultPath() : o.registry;
    Registry r;
    std::string err;
    if (!Registry::loadFile(path, r, o.registry.empty(), &err)){
        fprintf(stderr, "warning: %s; using the two known tags\n", err.c_str());
        r = Registry::defaults();
    }
    return r;
}

std::unique_ptr<Ble> makeBle(const Options& o, const TagEntry* entry, std::string& err){
    if (o.simulate){
        std::unique_ptr<SimBle> sim(new SimBle());
        if (entry){
            FoundTag t;
            t.name = entry->name;
            entry->resolveAddress(t.address, t.randomAddress);
            t.rssi = -50;
            sim->tags.push_back(t);
        }
        return std::unique_ptr<Ble>(sim.release());
    }
#ifdef __linux__
    (void)err;
    LogFn log;
    if (o.verbose) log = [](const std::string& m){ printf("  %s\n", m.c_str()); };
    return std::unique_ptr<Ble>(new LinuxBle(-1, log));
#else
    err = "this build has no Bluetooth (Linux only): use --simulate or --no-send";
    return nullptr;
#endif
}

int cmdTags(const Options& o){
    std::string path;
    const Registry r = loadRegistry(o, path);
    printf("%s\n", path.c_str());
    for (const TagEntry& t : r.tags){
        Profile p;
        std::string origin, err;
        const bool ok = t.profile(p, &origin, &err);
        printf("  %-14s type %-5s %s\n", t.name.c_str(), t.type.empty() ? "?" : t.type.c_str(), t.description.c_str());
        printf("  %-14s %s\n", "", ok ? p.describe().c_str() : err.c_str());
    }
    return 0;
}

int cmdList(const Options& o){
    std::string path, err;
    const Registry reg = loadRegistry(o, path);
    std::unique_ptr<Ble> ble;
    if (o.simulate){
        std::unique_ptr<SimBle> sim(new SimBle());
        for (const TagEntry& t : reg.tags){
            FoundTag f;
            f.name = t.name;
            t.resolveAddress(f.address, f.randomAddress);
            f.rssi = -50;
            sim->tags.push_back(f);
        }
        ble.reset(sim.release());
    } else {
        ble = makeBle(o, nullptr, err);
        if (!ble){
            fprintf(stderr, "eptag: %s\n", err.c_str());
            return 1;
        }
    }
    printf("scanning for %d s...\n", o.seconds);
    std::vector<FoundTag> found;
    if (!ble->scan(o.seconds, std::function<bool(const FoundTag&)>(), found, &err)){
        fprintf(stderr, "eptag: %s\n", err.c_str());
        return 1;
    }
    if (found.empty()){
        printf("no tags found (a tag advertises every few seconds; is it near?)\n");
        return 0;
    }
    for (const FoundTag& f : found){
        const TagEntry* e = reg.find(f.name);
        if (!e) e = reg.findByAddress(f.address);
        char extra[96] = "";
        TagType type;
        if (f.hasXte && f.advertisedType(type)){
            snprintf(extra, sizeof(extra), "  type %s  %d %%  fw %s", type.text().c_str(), f.xte.batteryPercent,
                     f.xte.firmware.c_str());
        } else if (f.hasAdvert){
            snprintf(extra, sizeof(extra), "  type %04X  %.1f V  fw %04X", f.advert.typeCode, f.advert.batteryVolts,
                     f.advert.firmware);
        }
        printf("  %-14s %s %-6s %4d dBm%s%s%s\n", f.name.empty() ? "(no name)" : f.name.c_str(),
               formatAddress(f.address).c_str(), f.randomAddress ? "random" : "public", f.rssi, extra,
               e ? "  - " : "  - not in tags.conf", e ? e->description.c_str() : "");
    }
    return 0;
}

int cmdSend(Options o){
    if (o.command == "render") o.noSend = true;
    const int contents = !o.design.empty() + !o.image.empty() + !o.text.empty() + (o.test ? 1 : 0);
    if (contents != 1) return usageError("give one of --design, --image, --text or --test");

    Design design;
    std::string err;
    if (!o.design.empty() && !loadDesignFile(o.design, design, &err)){
        fprintf(stderr, "eptag: %s\n", err.c_str());
        return 1;
    }
    for (const std::string& w : design.warnings) fprintf(stderr, "warning: %s\n", w.c_str());
    if (o.tag.empty()) o.tag = design.tag;   // the tag a design was made for
    if (o.tag.empty()) return usageError("which tag? (--tag NAME)");

    std::string path;
    Registry reg = loadRegistry(o, path);
    TagEntry entry;
    if (const TagEntry* e = reg.find(o.tag)) entry = *e;
    else entry.name = o.tag;
    if (!o.type.empty()) entry.type = o.type;
    if (entry.type.empty() && !o.noSend && !o.simulate){
        // Not in tags.conf: its advertisement may carry the type (Poshiji tags always do)
        std::unique_ptr<Ble> probe = makeBle(o, nullptr, err);
        if (probe){
            printf("%s is not in %s: reading its type from its advertisement (%d s)...\n", o.tag.c_str(), path.c_str(),
                   o.seconds);
            fflush(stdout);
            uint64_t want = 0;
            bool random = false;
            const bool known = entry.resolveAddress(want, random);
            std::vector<FoundTag> found;
            probe->scan(o.seconds,
                        [&](const FoundTag& f){
                            TagType t;
                            if ((sameNoCase(f.name, entry.name) || (known && f.address == want)) && f.advertisedType(t)){
                                entry.type = t.text();
                                return false;
                            }
                            return true;
                        },
                        found, &err);
        }
    }
    if (entry.type.empty()){
        fprintf(stderr, "eptag: %s is not in %s and did not advertise its type: give it with --type (0033 for the "
                        "2.9\" tag, 410B for the 2.1\", PSJ-213 for the Poshiji 2.13\")\n", o.tag.c_str(), path.c_str());
        return 1;
    }
    Profile profile;
    std::string origin;
    if (!entry.profile(profile, &origin, &err)){
        fprintf(stderr, "eptag: %s\n", err.c_str());
        return 1;
    }
    printf("%s: %s\n", entry.name.c_str(), profile.describe().c_str());

    if (!o.image.empty()){
        std::vector<uint8_t> file;
        RgbaImage probe;
        if (!readFile(o.image, file)){
            fprintf(stderr, "eptag: cannot read %s\n", o.image.c_str());
            return 1;
        }
        if (!decodeImage(file, probe)){
            fprintf(stderr, "eptag: %s is not a PNG, JPEG, BMP or GIF this build can read\n", o.image.c_str());
            return 1;
        }
        design = imageDesign(file, profile, o.dither);
    } else if (!o.text.empty()){
        design = textDesign(o.text, profile);
    } else if (o.test){
        design = testPattern(profile);
    }
    const Bitmap drawing = renderForProfile(design, profile, o.values);

    if (!o.preview.empty()){
        const bool ppm = o.preview.size() > 4 && o.preview.compare(o.preview.size() - 4, 4, ".ppm") == 0;
        if (!(ppm ? writePpm(o.preview, drawing) : writePng(o.preview, drawing))){
            fprintf(stderr, "eptag: cannot write %s%s\n", o.preview.c_str(),
                    !ppm && !imageIoAvailable() ? " (this build writes .ppm only)" : "");
            return 1;
        }
        printf("preview: %s (%dx%d)\n", o.preview.c_str(), drawing.width(), drawing.height());
    }
    std::vector<uint8_t> payload;
    if (!preparePayload(drawing, profile, entry, payload, &err)){
        fprintf(stderr, "eptag: %s\n", err.c_str());
        return 1;
    }
    printf("encoded: %u bytes\n", static_cast<unsigned>(payload.size()));
    if (o.noSend) return 0;

    std::unique_ptr<Ble> ble = makeBle(o, &entry, err);
    if (!ble){
        fprintf(stderr, "eptag: %s\n", err.c_str());
        return 1;
    }
    SendOptions so;
    so.scanSeconds = o.seconds;
    if (o.verbose) so.log = [](const std::string& m){ printf("  %s\n", m.c_str()); };
    int lastTenth = -1;
    const char* unit = profile.protocol() == Protocol::Xte ? "block" : "part";
    const SendResult r = send(*ble, entry, drawing, so, [&](const SendProgress& p){
        if (p.phase == SendPhase::Uploading && p.partCount > 0){
            const int tenth = (p.part + 1) * 10 / p.partCount;
            if (tenth != lastTenth){
                printf("  %s %d of %d%s\n", unit, p.part + 1, p.partCount, p.resend ? " (resend)" : "");
                lastTenth = tenth;
            }
        } else if (!o.verbose && !p.message.empty()){
            printf("%s\n", p.message.c_str());
        }
        fflush(stdout);
    });
    if (o.simulate){
        const SimBle* sim = static_cast<const SimBle*>(ble.get());
        if (sim->lastProtocol == Protocol::Xte){
            printf("simulated tag: received an XTEK object of %u bytes; %s\n", static_cast<unsigned>(sim->lastReceived.size()),
                   sim->lastReceived == payload ? "identical to the payload" : "DIFFERENT from the payload");
        } else {
            printf("simulated tag: received %u bytes in %u parts; %s\n", static_cast<unsigned>(sim->lastReceived.size()),
                   static_cast<unsigned>(sim->lastPartLengths.size()),
                   sim->lastReceived == payload ? "identical to the payload" : "DIFFERENT from the payload");
        }
    }
    if (!r.ok){
        fprintf(stderr, "eptag: %s\n", r.error.c_str());
        return 1;
    }
    return 0;
}

}  // namespace

int cliMain(int argc, char** argv){
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--help") || !strcmp(argv[i], "-h") || (i == 1 && !strcmp(argv[i], "help"))){
            fputs(kUsage, stdout);
            return 0;
        }
        if (!strcmp(argv[i], "--version") || (i == 1 && !strcmp(argv[i], "version"))){
            printf("eptag %s\n", EPTAG_VERSION);
            return 0;
        }
    }
    Options o;
    std::string err;
    if (!parse(argc, argv, o, err)) return usageError(err);
    if (o.command == "list") return cmdList(o);
    if (o.command == "send" || o.command == "render") return cmdSend(o);
    if (o.command == "tags") return cmdTags(o);
    return usageError("unknown command " + o.command);
}

}  // namespace eptag
