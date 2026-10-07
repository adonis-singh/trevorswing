#include "actor_events.h"
#include "charge.h"

#include <cstring>
#include <fstream>
#include <stdexcept>

#include "perks.h"

namespace ab = msm2::abilities;
namespace st = msm2::state;

namespace msm2host {
namespace {

constexpr uint32_t kTraversalChargeBoostPerk = 0xb6b8510;

const ab::ChargeJumpTmBits& tmBits(const st::TransitionManager& tm) {
    return *reinterpret_cast<const ab::ChargeJumpTmBits*>(reinterpret_cast<const uint8_t*>(&tm) + 0x7c0);
}

float trackerCharge(const uint8_t* trk) {
    float v;
    std::memcpy(&v, trk + 0x2fc, 4);
    return v;
}

struct UpdateEnv final : ab::ChargeJumpEnv {
    uint32_t states;
    explicit UpdateEnv(uint32_t s) : states(s) {}
    bool HasA0() override { return true; }
    void AltBinding(bool*) override {}
    bool HasState() override { return true; }
    bool StateIs(ab::ChargeJumpState s) override { return (states >> int(s)) & 1; }
    const ab::PerkModifier* FastChargePerk() override { return Perks().chargeJumpFastCharge(); }
    void Event(uint32_t hash) override { sendActorEvent(hash); }
    bool GroundProbe() override { throw std::logic_error("0xf34cb0 probes the ground only with the charge input off"); }
    void HudShow(bool) override {}
    void HudHide() override {}
};

struct LaunchEnv final : ab::ChargeJumpLaunchEnv {
    bool DebugFullCharge() override { return false; }
    bool BoostPerk() override { return Perks().hasClass(kTraversalChargeBoostPerk); }
};

}  // namespace

HostCharge::HostCharge(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("HostCharge: cannot open " + path);
    char magic[8];
    in.read(magic, 8);
    if (!in || std::memcmp(magic, "TSCJ0001", 8) != 0) throw std::runtime_error("HostCharge: not a TSCJ0001 file: " + path);
    in.read(reinterpret_cast<char*>(&standard_), sizeof standard_);
    in.read(reinterpret_cast<char*>(&indoors_), sizeof indoors_);
    if (!in) throw std::runtime_error("HostCharge: truncated " + path);
}

void HostCharge::update(uint8_t* trk, const st::TransitionManager& tm, uint32_t states, float dt) {
    ab::ChargeJumpTimers t;
    std::memcpy(&t, trk + 0x2fc, sizeof t);
    UpdateEnv env(states);
    ab::ChargeJumpUpdate(t, trk[0x76e], trk[0x76d], input_, tmBits(tm), standard_.head, indoors_.head, dt, env);
    std::memcpy(trk + 0x2fc, &t, sizeof t);
}

bool HostCharge::ready(const uint8_t* trk, const st::TransitionManager& tm) const {
    return ab::ChargeJumpReady(trackerCharge(trk), tmBits(tm), standard_.head, indoors_.head);
}

bool HostCharge::launch(st::SwingJumpData& d, const uint8_t* trk, const st::TransitionManager& tm, float force) const {
    LaunchEnv env;
    return ab::ChargeJumpLaunch(d, trackerCharge(trk), tm.f7d4, force, tmBits(tm), standard_, indoors_, env);
}

}  // namespace msm2host
