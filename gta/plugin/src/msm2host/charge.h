// MSM2's charged jump on the host, all port code (port/abilities/charge_jump.cpp, docs/re/abilities/charge-jump.md):
// the HeroTraversalTracker's charge 0xf34cb0 in the tracker frame, and IsChargeReady 0xf30f00 and the launch 0x1135770
// for TransitionGroundJump. The setups are a snapshot of HeroTraversalConfig (tools/charge_tuning.py,
// data/gta/tuning/charge.tscj).
//
// Not MSM2 here: no rebound charge button (0x1138590), no debug full charge, no HUD prompt and no charge events
// (nothing on the host shows or listens to them).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <string>

#include "msm2/abilities_charge_jump.h"
#include "msm2/state.h"

namespace msm2host {

class HostCharge {
public:
    explicit HostCharge(const std::string& tuningPath);
    // 0xf34cb0(trk, dt) on the tracker image. states: bit 1 << ChargeJumpState for each state class the current hero
    // state is (0: none of them).
    void update(uint8_t* trk, const msm2::state::TransitionManager& tm, uint32_t states, float dt);
    // 0xf30f00(trk).
    bool ready(const uint8_t* trk, const msm2::state::TransitionManager& tm) const;
    // 0x1135770(tm, &d, force).
    bool launch(msm2::state::SwingJumpData& d, const uint8_t* trk, const msm2::state::TransitionManager& tm,
                float force) const;

private:
    msm2::abilities::ChargeJumpSetup standard_{}, indoors_{};  // HeroTraversalConfig +0x1ce8, +0x1d88
    uint8_t input_ = 0;                                        // [cache+0x288] +0x254e
};

}  // namespace msm2host
