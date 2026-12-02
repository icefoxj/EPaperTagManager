// A printer's status on an e-paper tag: the concept for HM-01 (CrealityHiMonitor
// on the CardputerZero), which would call this every 5 minutes while a print
// runs. Not wired into HM-01 yet; this example shows the whole use of the
// library in one page:
//
//   print_status --tag NEMR92943940 state=PRINTING percent=47 eta=14:32 left=1:25
//                layer=120/300 file=benchy.gcode [--preview out.png] [--no-send] [--simulate]
//
// In HM-01 the loop would be, with the values it already has from the printer:
//
//   eptag::Design card;
//   eptag::loadDesignFile("/usr/share/et01/templates/status.eptag", card);   // or a design from Tag Studio
//   const eptag::TagEntry* tag = registry.find("NEMR92943940");
//   every 5 minutes, and once at the end of a print (state=DONE) or on an error (error=...):
//       eptag::Values v = {{"state", "PRINTING"}, {"percent", "47"}, {"eta", "14:32"}, ...};
//       eptag::sendDesign(ble, *tag, card, v);     // about 10-20 s with the screen refresh
//
// Five minutes keeps the tag's battery and its screen (an e-paper refresh takes
// seconds and wears the panel a little) well within their life, and a
// printer's progress does not need more.

#include <stdio.h>
#include <string.h>

#include <memory>
#include <string>

#include "att_sim.h"
#include "eptag/eptag.h"
#ifdef __linux__
#include "ble_linux.h"
#endif

int main(int argc, char** argv){
    std::string tagName = "NEMR92943940", templatePath = "templates/status.eptag", preview;
    bool noSend = false, simulate = false;
    eptag::Values values;
    for (int i = 1; i < argc; i++){
        const std::string a = argv[i];
        if (a == "--tag" && i + 1 < argc) tagName = argv[++i];
        else if (a == "--template" && i + 1 < argc) templatePath = argv[++i];
        else if (a == "--preview" && i + 1 < argc) preview = argv[++i];
        else if (a == "--no-send") noSend = true;
        else if (a == "--simulate") simulate = true;
        else if (a.find('=') != std::string::npos && a[0] != '-') values[a.substr(0, a.find('='))] = a.substr(a.find('=') + 1);
        else {
            fprintf(stderr, "usage: print_status [--tag NAME] [--template FILE] [--preview OUT.png] [--no-send] "
                            "[--simulate] key=value...\n");
            return 2;
        }
    }

    // 1. The card: a design with {placeholders}; missing values use the
    //    design's sample values
    eptag::Design card;
    std::string err;
    if (!eptag::loadDesignFile(templatePath, card, &err)){
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }

    // 2. The tag: its type (and so its size and colours) from tags.conf
    const eptag::Registry registry = eptag::Registry::loadDefault();
    const eptag::TagEntry* tag = registry.find(tagName);
    if (!tag){
        fprintf(stderr, "%s is not in %s\n", tagName.c_str(), eptag::Registry::defaultPath().c_str());
        return 1;
    }
    eptag::Profile profile;
    if (!tag->profile(profile, nullptr, &err)){
        fprintf(stderr, "%s\n", err.c_str());
        return 1;
    }

    // 3. Draw it (scaled to the tag when it was designed for another size)
    const eptag::Bitmap drawing = eptag::renderForProfile(card, profile, values);
    if (!preview.empty() && eptag::writePng(preview, drawing)) printf("preview: %s\n", preview.c_str());
    if (noSend) return 0;

    // 4. Send it: scan, connect, upload, close (the tag refreshes then)
    std::unique_ptr<eptag::Ble> ble;
    if (simulate){
        std::unique_ptr<eptag::SimBle> sim(new eptag::SimBle());
        eptag::FoundTag f;
        f.name = tag->name;
        tag->resolveAddress(f.address, f.randomAddress);
        sim->tags.push_back(f);
        ble.reset(sim.release());
    } else {
#ifdef __linux__
        ble.reset(new eptag::LinuxBle());
#else
        fprintf(stderr, "Bluetooth needs Linux: use --simulate or --no-send\n");
        return 1;
#endif
    }
    const eptag::SendResult r = eptag::send(*ble, *tag, drawing, eptag::SendOptions(),
                                            [](const eptag::SendProgress& p){
                                                // one line per phase (the parts are not printed)
                                                if (p.phase != eptag::SendPhase::Uploading || p.partCount == 0){
                                                    printf("[%s] %s\n", eptag::sendPhaseName(p.phase),
                                                           p.message.c_str());
                                                }
                                            });
    if (!r.ok){
        fprintf(stderr, "not sent: %s\n", r.error.c_str());
        return 1;
    }
    return 0;
}
