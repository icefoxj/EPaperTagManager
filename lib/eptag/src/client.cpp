#include "eptag/client.h"

#include <ctype.h>
#include <stdio.h>

#include "eptag/encode.h"

namespace eptag {

const char* sendPhaseName(SendPhase p){
    switch (p){
        case SendPhase::Preparing: return "preparing";
        case SendPhase::Scanning: return "scanning";
        case SendPhase::Connecting: return "connecting";
        case SendPhase::Uploading: return "uploading";
        case SendPhase::Closing: return "closing";
        case SendPhase::Done: return "done";
        default: return "failed";
    }
}

bool preparePayload(const Bitmap& drawing, const Profile& profile, const TagEntry& entry, std::vector<uint8_t>& payload,
                    std::string* err){
    const int V = profile.visibleHeight > 0 ? profile.visibleHeight : profile.height;
    Bitmap full;
    if (drawing.width() == profile.width && drawing.height() == profile.height) full = drawing;
    else if (drawing.width() == profile.width && drawing.height() == V) full = padTo(drawing, profile.width, profile.height, Ink::White);
    else {
        if (err){
            char m[160];
            snprintf(m, sizeof(m), "the drawing is %dx%d, but this tag takes %dx%d (or %dx%d visible)", drawing.width(),
                     drawing.height(), profile.width, profile.height, profile.width, V);
            *err = m;
        }
        return false;
    }
    if (!profile.hasSecondColor()){
        for (int y = 0; y < full.height(); y++){
            for (int x = 0; x < full.width(); x++){
                if (full.get(x, y) == Ink::Red) full.set(x, y, Ink::Black);
            }
        }
    }
    // The registry's fixes for a tag mounted upside down or shifted, on the
    // drawing as the C# command line does
    if (entry.invert) full = rotateCcw(full, 180);
    if (entry.shift) full = shift(full, 0, entry.shift, Ink::White);
    const Bitmap scan = toScanCanvas(full, profile);
    return encode(scan, profile, payload, err);
}

namespace {

std::string upper(std::string s){
    for (char& c : s) c = static_cast<char>(toupper(static_cast<unsigned char>(c)));
    return s;
}

class Sender {
public:
    Sender(const SendOptions& o, const SendProgressFn& p): o_(o), progress_(p) {}

    void phase(SendPhase ph, const std::string& message){
        log(message);
        if (!progress_) return;
        SendProgress p;
        p.phase = ph;
        p.message = message;
        progress_(p);
    }
    void log(const std::string& m){
        if (o_.log) o_.log(m);
    }
    SendResult fail(SendResult& r, const std::string& e){
        r.ok = false;
        r.error = e;
        phase(SendPhase::Failed, e);
        return r;
    }

    const SendOptions&    o_;
    const SendProgressFn& progress_;
};

}  // namespace

SendResult send(Ble& ble, const TagEntry& tag, const Bitmap& drawing, const SendOptions& o, const SendProgressFn& progress){
    SendResult r;
    Sender s(o, progress);
    std::string err, origin;
    s.phase(SendPhase::Preparing, "preparing the image for " + tag.name);
    if (!tag.profile(r.profile, &origin, &err)) return s.fail(r, err);
    s.log("profile (" + origin + "): " + r.profile.describe());
    std::vector<uint8_t> payload;
    if (!preparePayload(drawing, r.profile, tag, payload, &err)) return s.fail(r, err);
    r.payloadBytes = payload.size();

    uint64_t address = 0;
    bool random = true;
    const bool known = tag.resolveAddress(address, random);
    if (o.scanFirst){
        char m[96];
        snprintf(m, sizeof(m), "looking for %s (%d s)", tag.name.c_str(), o.scanSeconds);
        s.phase(SendPhase::Scanning, m);
        std::vector<FoundTag> found;
        bool seen = false;
        const std::string want = upper(tag.name);
        const bool ok = ble.scan(o.scanSeconds,
                                 [&](const FoundTag& f){
                                     if (upper(f.name) == want || (known && f.address == address)){
                                         address = f.address;
                                         random = f.randomAddress;
                                         seen = true;
                                         return false;   // found: stop scanning
                                     }
                                     return true;
                                 },
                                 found, &err);
        if (!ok) return s.fail(r, err);
        if (!seen){
            snprintf(m, sizeof(m), "%s was not seen in %d s: is it near, and not connected to another program?",
                     tag.name.c_str(), o.scanSeconds);
            return s.fail(r, m);
        }
    } else if (!known){
        return s.fail(r, "no address for " + tag.name + ": its name is not NEMR... and the registry gives none");
    }
    r.address = address;

    s.phase(SendPhase::Connecting, "connecting to " + formatAddress(address) + (random ? " (random)" : " (public)"));
    std::unique_ptr<Transport> t = ble.connect(address, random, o.log, &err);
    if (!t) return s.fail(r, err);

    s.phase(SendPhase::Uploading, "sending the image");
    r.upload = upload(*t, payload, o.upload,
                      [&](const UploadProgress& up){
                          if (!progress) return;
                          SendProgress p;
                          p.phase = SendPhase::Uploading;
                          p.part = up.part;
                          p.partCount = up.partCount;
                          p.resend = up.resend;
                          progress(p);
                      },
                      o.log);

    // The tag refreshes its screen when the link goes down
    s.phase(SendPhase::Closing, "closing the link (the tag refreshes now)");
    t.reset();
    r.linkClosed = ble.closeLink(address, random, &err);
    if (!r.linkClosed) s.log("warning: " + err);

    if (!r.upload.ok) return s.fail(r, r.upload.error);
    r.ok = true;
    char m[96];
    snprintf(m, sizeof(m), "done: %u bytes in %d parts, %.1f s", static_cast<unsigned>(r.payloadBytes), r.upload.partCount,
             r.upload.elapsedMs / 1000.0);
    s.phase(SendPhase::Done, m);
    return r;
}

SendResult sendDesign(Ble& ble, const TagEntry& tag, const Design& design, const Values& values, const SendOptions& o,
                      const SendProgressFn& progress){
    Profile p;
    std::string err;
    if (!tag.profile(p, nullptr, &err)){
        SendResult r;
        r.error = err;
        return r;
    }
    return send(ble, tag, renderForProfile(design, p, values), o, progress);
}

}  // namespace eptag
