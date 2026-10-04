#include "answers.h"

#include <cstring>
#include <fstream>
#include <stdexcept>

namespace msm2host::answers {

namespace {
std::ofstream out;
uint32_t current = 0;
}  // namespace

TrackerUpdate trackerUpdate(const msm2::tracker::UpdateIn& in, const uint8_t* trk, const uint8_t* mover) {
    TrackerUpdate a{};
    a.dt = in.dt;
    std::memcpy(a.config, in.momentum.config, kSwingConfigSize);
    std::memcpy(a.low, in.low.bytes, kSetupSize);
    std::memcpy(a.high, in.high.bytes, kSetupSize);
    std::memcpy(a.fixed, in.fixed.bytes, kSetupSize);
    a.dataOverride = in.dataOverride;
    a.hasTrackerSetup = in.trackerSetup.bytes != nullptr;
    a.mover716 = in.mover716;
    a.tmFixedSetup = in.tmFixedSetup;
    a.tmNoSpeedMomentum = in.tmNoSpeedMomentum;
    a.tm802b5 = in.tm802b5;
    a.tmAe0 = in.tmAe0;
    a.moverVel = in.moverVel;
    a.moverVelNoPlatform = in.moverVelNoPlatform;
    a.tm7a8 = in.tm7a8;
    a.tm760 = in.tm760;
    a.tm740 = in.tm740;
    a.moverHeight = in.moverHeight;
    a.tm7d4 = in.tm7d4;
    std::memcpy(a.trk, trk, msm2::tracker::kTrackerSize);
    std::memcpy(a.mover, mover, kMoverSize);
    return a;
}

void open(const std::string& path) {
    out.open(path, std::ios::binary | std::ios::trunc);
    if (!out) throw std::runtime_error("cannot write " + path);
}

void close() { out.close(); }

bool enabled() { return out.is_open(); }

void frame(uint32_t scriptFrame) { current = scriptFrame; }

void put(Kind kind, const void* data, uint32_t size) {
    if (!out.is_open()) return;
    const uint32_t head[3] = {static_cast<uint32_t>(kind), current, size};
    out.write(reinterpret_cast<const char*>(head), sizeof head);
    out.write(static_cast<const char*>(data), size);
}

std::vector<Record> read(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::vector<Record> r;
    uint32_t head[3];
    while (in.read(reinterpret_cast<char*>(head), sizeof head)) {
        Record rec{static_cast<Kind>(head[0]), head[1], std::vector<uint8_t>(head[2])};
        if (!in.read(reinterpret_cast<char*>(rec.data.data()), head[2])) throw std::runtime_error(path + ": cut record");
        r.push_back(std::move(rec));
    }
    return r;
}

}  // namespace msm2host::answers
