// MSM2 airborne hero states in the host: a HeroStateJumpLocal / HeroStateFallLocal driver record and the hero's
// HeroTransitionManager, checked every frame with the ported CheckTransitions (msm2::state::AirCheckTransitions
// 0x12e8950 / FallCheckTransitions 0x12d3260). Its swing step calls the ported TransitionSwing 0x1119d70. This is
// the only way the host enters a swing: GTA ped -> Jump (from the ground) or Fall (airborne) -> Swing, as in MSM2
// where no ground state calls TransitionSwing (docs/re/abilities/ground-entry.md).
//
// Slots for abilities that are not ported return false. The air motion itself (HeroStateJumpLocal_Motion 0x12f0380)
// is not ported yet: the stand-in integrates it.
#pragma once
#include <cstdint>

#include "msm2/state_air.h"
#include "traversal.h"

namespace msm2host {

// MSM2 jump types (JumpLocal +0x354) used by the host.
enum : uint32_t { kJumpGround = 0, kJumpSwing = 0x11, kJumpLaunch = 0x12 };

// What the stand-in provides to the MSM2 checks.
class AirHooks {
public:
    virtual ~AirHooks() = default;
    virtual bool hunterPoint() = 0;         // SwingPointHunter has an attach point this frame
    virtual void startSwing(const msm2::state::SwingStartData& d) = 0;  // HeroStateSwing requested with that point
    virtual bool grounded() = 0;            // HeroStateJumpLocal vf26: landing detected
    virtual float groundHeight() = 0;       // MoverStandard +0x440: height of the hero above the ground
};

struct AirFrame {
    double now;       // host clock, seconds
    float dt;
    Vec3 pos, prevPos, vel, forward;
    Vec3 camForward;  // horizontal, unit
    Vec3 stickDir;    // world direction of the left stick (horizontal, unit), stickMag its magnitude
    float stickMag;
    float trigger;    // RT
};

class AirDriver {
public:
    enum class Result { None, Swing, Land };

    // OnEnter: a new airborne state of `type` (Fall uses FallCheckTransitions). Keeps the TransitionManager.
    // `since`: host time the ped became airborne; earlier than f.now when GTA's own fall preceded the mode switch,
    // so the state's time counts GTA's airtime as MSM2's Fall counts its own.
    void begin(uint32_t type, bool fall, const AirFrame& f, double since);
    // A state change the driver does not see (swing, zip, launch pull): TransitionManager +0xa0.
    void stateChanged(double now);
    // Resets the TransitionManager (host mode entry).
    void reset();
    Result check(const AirFrame& f, AirHooks& hooks);

    uint32_t type() const { return d_.type; }
    // The hero's HeroTransitionManager, shared with the swing state.
    msm2::state::TransitionManager& tm() { return tm_; }
    bool fall() const { return fall_; }

private:
    msm2::state::JumpLocal d_{};
    msm2::state::TransitionManager tm_{};
    msm2::state::JumpProcessor proc_{};
    msm2::state::AirMover mover_{};
    bool fall_ = false;
};

}  // namespace msm2host
