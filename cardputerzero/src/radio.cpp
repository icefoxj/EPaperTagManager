#include "radio.h"

#include <chrono>

#include "att_sim.h"
#ifdef __linux__
#include "ble_linux.h"
#endif

namespace et {

Radio::Radio(bool simulate, bool threaded): simulate_(simulate), threaded_(threaded) {}

Radio::~Radio(){
    join();
}

uint32_t Radio::nowMs() const {
    static const auto t0 = std::chrono::steady_clock::now();
    return static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
}

void Radio::join(){
    if (worker_.joinable()) worker_.join();
}

bool Radio::busy(){
    std::lock_guard<std::mutex> l(m_);
    return st_.running;
}

void Radio::setSimulatedTags(const std::vector<eptag::TagEntry>& tags){
    std::lock_guard<std::mutex> l(m_);
    simTags_ = tags;
}

void Radio::addSimulatedHeard(const eptag::FoundTag& tag){
    std::lock_guard<std::mutex> l(m_);
    simHeard_.push_back(tag);
}

RadioStatus Radio::status(){
    std::lock_guard<std::mutex> l(m_);
    RadioStatus s = st_;
    if (s.running) s.elapsedMs = nowMs() - startedMs_;
    return s;
}

void Radio::acknowledge(){
    std::lock_guard<std::mutex> l(m_);
    st_.finished = false;
}

std::vector<uint8_t> Radio::simulatedPayload(){
    std::lock_guard<std::mutex> l(m_);
    return simPayload_;
}

std::unique_ptr<eptag::Ble> Radio::makeBle(const eptag::TagEntry* only){
    if (simulate_){
        std::unique_ptr<eptag::SimBle> sim(new eptag::SimBle());
        std::vector<eptag::TagEntry> tags;
        std::vector<eptag::FoundTag> heard;
        {
            std::lock_guard<std::mutex> l(m_);
            tags = simTags_;
            heard = simHeard_;
        }
        if (only) tags = {*only};
        int rssi = -52;
        for (const eptag::TagEntry& t : tags){
            eptag::FoundTag f;
            f.name = t.name;
            t.resolveAddress(f.address, f.randomAddress);
            f.rssi = rssi;          // simulated: not a measurement
            rssi -= 9;
            sim->tags.push_back(f);
        }
        if (!only){
            for (const eptag::FoundTag& f : heard){
                bool listed = false;
                for (const eptag::FoundTag& s : sim->tags) listed |= s.address == f.address;
                if (!listed) sim->tags.push_back(f);
            }
        }
        return std::unique_ptr<eptag::Ble>(sim.release());
    }
#ifdef __linux__
    return std::unique_ptr<eptag::Ble>(new eptag::LinuxBle());
#else
    return nullptr;
#endif
}

bool Radio::startScan(int seconds){
    {
        std::lock_guard<std::mutex> l(m_);
        if (st_.running) return false;
    }
    join();
    {
        std::lock_guard<std::mutex> l(m_);
        st_ = RadioStatus();
        st_.job = Job::Scan;
        st_.running = true;
        st_.scanSeconds = seconds;
        startedMs_ = nowMs();
    }
    eptag::TagEntry none;
    eptag::Bitmap empty;
    if (threaded_) worker_ = std::thread([this, seconds, none, empty](){ run(Job::Scan, seconds, none, empty); });
    else run(Job::Scan, seconds, none, empty);
    return true;
}

bool Radio::startSend(const eptag::TagEntry& tag, const eptag::Bitmap& drawing){
    {
        std::lock_guard<std::mutex> l(m_);
        if (st_.running) return false;
    }
    join();
    {
        std::lock_guard<std::mutex> l(m_);
        st_ = RadioStatus();
        st_.job = Job::Send;
        st_.running = true;
        st_.tag = tag.name;
        startedMs_ = nowMs();
    }
    if (threaded_) worker_ = std::thread([this, tag, drawing](){ run(Job::Send, 0, tag, drawing); });
    else run(Job::Send, 0, tag, drawing);
    return true;
}

void Radio::run(Job job, int seconds, const eptag::TagEntry& tag, const eptag::Bitmap& drawing){
    const bool slow = simulate_ && threaded_;
    auto pause = [](int ms){
        if (ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    };

    if (job == Job::Scan){
        std::unique_ptr<eptag::Ble> ble = makeBle(nullptr);
        std::vector<eptag::FoundTag> found;
        std::string err;
        bool ok = false;
        if (!ble){
            err = "this build has no Bluetooth: use --simulate";
        } else {
            // Every sighting updates the list at once, so tags appear while the scan runs
            auto onTag = [&](const eptag::FoundTag& f) -> bool {
                if (slow) pause(simScanMs / 3);
                std::lock_guard<std::mutex> l(m_);
                bool known = false;
                for (eptag::FoundTag& g : st_.found){
                    if (g.address == f.address){
                        g = f;
                        known = true;
                    }
                }
                if (!known) st_.found.push_back(f);
                return true;
            };
            ok = ble->scan(seconds, onTag, found, &err);
            if (slow) pause(simScanMs / 3);
        }
        std::lock_guard<std::mutex> l(m_);
        if (ok) st_.found = found;
        st_.scanOk = ok;
        st_.scanError = ok ? std::string() : err;
        st_.elapsedMs = nowMs() - startedMs_;
        st_.running = false;
        st_.finished = true;
        return;
    }

    std::unique_ptr<eptag::Ble> ble = makeBle(&tag);
    eptag::SendResult r;
    if (!ble){
        r.error = "this build has no Bluetooth: use --simulate";
    } else {
        eptag::SendOptions o;
        o.log = [this](const std::string& line){
            std::lock_guard<std::mutex> l(m_);
            st_.log.push_back(line);
            if (st_.log.size() > 40) st_.log.erase(st_.log.begin());
        };
        r = eptag::send(*ble, tag, drawing, o, [&](const eptag::SendProgress& p){
            {
                std::lock_guard<std::mutex> l(m_);
                const bool keepMessage = p.message.empty() && p.phase == st_.progress.phase;
                const std::string message = st_.progress.message;
                st_.progress = p;
                if (keepMessage) st_.progress.message = message;
                if (p.resend) st_.resends++;
            }
            if (slow) pause(p.phase == eptag::SendPhase::Uploading && p.partCount > 0 ? simStepMs : 6 * simStepMs);
        });
        if (simulate_){
            const eptag::SimBle* sim = static_cast<const eptag::SimBle*>(ble.get());
            std::lock_guard<std::mutex> l(m_);
            simPayload_ = sim->lastReceived;
        }
    }
    std::lock_guard<std::mutex> l(m_);
    st_.result = r;
    if (!r.ok && st_.progress.phase != eptag::SendPhase::Failed){
        st_.progress.phase = eptag::SendPhase::Failed;
        st_.progress.message = r.error;
    }
    st_.elapsedMs = nowMs() - startedMs_;
    st_.running = false;
    st_.finished = true;
}

}  // namespace et
