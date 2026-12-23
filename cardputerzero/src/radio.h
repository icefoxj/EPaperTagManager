#pragma once

// The Bluetooth jobs of et01 on a worker thread, so the screen and the keys
// stay alive while a scan or an upload runs (eptag::send blocks for the
// scan, the upload and the refresh wait). One job at a time. The app polls
// status() from its tick.
//
// LinuxBle (kernel mgmt socket + L2CAP ATT, docs/design.md §10) on the
// device; SimBle with --simulate (a simulated tag behind a simulated GATT
// server: the whole send path without a radio). Simulated jobs are slowed
// down a little so the progress can be seen; tests run them synchronously
// and at full speed.

#include <stdint.h>

#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "eptag/eptag.h"

namespace et {

enum class Job : uint8_t { None, Scan, Send };

struct RadioStatus {
    Job  job = Job::None;
    bool running = false;
    bool finished = false;          // the last job ended and the app has not acknowledged it

    // scan: what was seen so far (strongest first when done)
    std::vector<eptag::FoundTag> found;
    bool        scanOk = true;
    std::string scanError;
    int         scanSeconds = 0;
    uint32_t    elapsedMs = 0;      // since the job started

    // send
    std::string         tag;
    eptag::SendProgress progress;
    int                 resends = 0;
    eptag::SendResult   result;
    std::vector<std::string> log;   // the last lines of the protocol log
};

class Radio {
public:
    // simulate: SimBle instead of LinuxBle; threaded: false runs each job
    // inside start*() (the self-test)
    explicit Radio(bool simulate, bool threaded = true);
    ~Radio();
    Radio(const Radio&) = delete;
    Radio& operator=(const Radio&) = delete;

    bool simulated() const { return simulate_; }
    bool busy();

    // The tags the simulated radio "sees" (the registry's), with --simulate
    void setSimulatedTags(const std::vector<eptag::TagEntry>& tags);
    // A tag the simulated scan also hears, as it advertises (tests: a tag not in the list)
    void addSimulatedHeard(const eptag::FoundTag& tag);

    bool startScan(int seconds);
    bool startSend(const eptag::TagEntry& tag, const eptag::Bitmap& drawing);

    RadioStatus status();
    void        acknowledge();      // clears `finished`

    // What the last simulated upload delivered to the simulated tag (tests)
    std::vector<uint8_t> simulatedPayload();

    int simStepMs = 25;             // delay per progress step of a simulated send (0 in tests)
    int simScanMs = 1200;           // length of a simulated scan

private:
    std::unique_ptr<eptag::Ble> makeBle(const eptag::TagEntry* only);
    void run(Job job, int seconds, const eptag::TagEntry& tag, const eptag::Bitmap& drawing);
    void join();
    uint32_t nowMs() const;

    bool simulate_;
    bool threaded_;
    std::mutex m_;
    std::thread worker_;
    RadioStatus st_;
    std::vector<eptag::TagEntry> simTags_;
    std::vector<eptag::FoundTag> simHeard_;
    std::vector<uint8_t> simPayload_;
    uint32_t startedMs_ = 0;
};

}  // namespace et
