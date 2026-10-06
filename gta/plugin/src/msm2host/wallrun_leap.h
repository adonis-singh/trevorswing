// MSM2 HeroStateWallRunLeap on the host (msm2/wallrun_leap.h, all port code): TransitionWallRunLeap 0x1128640 from
// the wall run's CheckTransitions (TM +0x5d0), the processor (OnEnter 0x1343e90, OnExit 0x1344460, batch A 0x1344560
// motion, batch B 0x13445d0 frames) and the driver (CheckTransitions 0x1346430, batch 0x1346520), run by HostWallRun
// in Idle's order:
//   entry:  HostWallRun::check() [wall run CheckTransitions, OnExit, processor OnEnter] -> motion() -> batch()
//   Leap:   check() [0x1346430; true: back into the wall run through TransitionWallRun 0x1127070 (flags 0x4043,
//           anim 0xf0be60c6) or Fall, OnExit ran] -> motion() [batch A] -> batch() [batch B, driver batch]
// Frame A is the hero's matrix (the hero is the entity kHeroKey), frame B the target wall's, the identity for the
// host's walls (not entities). STAND-INs: no MSM2 mover attach, no HeroMoverManager feet, no enter sound or
// launch rumble.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallprobe.h"
#include "msm2/wallrun_leap.h"
#include "wallrun.h"

namespace msm2host {

class SwingAnim;

// What the Leap reads from the wall run host this frame.
class WallRunLeapHost {
public:
    virtual ~WallRunLeapHost() = default;
    virtual const WallRunFrame& Frame() = 0;
    virtual WallRunHost& Host() = 0;
    virtual msm2::wallrun::WallRunLeapTm LeapTm() = 0;
    virtual bool LeapPressed() = 0;  // HeroButtonCache_Pressed 0x1056720(cache, 0xd69724b0, 0.2, 0, 0)
    virtual void LeapConsume() = 0;  // HeroButtonCache_Consume 0x1056b90(cache, 0xd69724b0, 0, 0, 0)
    // 0xf50c70(W, &point, &normal, &handle) after the probe's collect.
    virtual bool LeapTarget(Vec3* point, Vec3* normal, uint32_t* handle) = 0;
    // 0xf508b0(W): the probe's collect, then contour 1's result (W +0x1b74).
    virtual const msm2::wallprobe::ContourResult& LedgeContour() = 0;
    virtual void MoverMove(const Vec3& disp, const Vec3& facing) = 0;
    // TM +0x5c8 TransitionWallRun(0x4043, 0, 0xf0be60c6, 0.0f): true when the wall run was requested.
    virtual bool LeapWallRun() = 0;
};

class HostWallRunLeap {
public:
    HostWallRunLeap(SwingAnim& anim, const WallRunTuning& tuning);
    ~HostWallRunLeap();
    void reset();
    // TransitionWallRunLeap from the wall run's CheckTransitions. true: the Leap was requested; enter() runs its
    // OnEnter after the wall run's OnExit.
    bool request(WallRunLeapHost& h);
    bool requested() const;
    void enter(WallRunLeapHost& h);
    // The driver's CheckTransitions. true: an exit was taken through `h` (LeapWallRun or WallRunHost::fall) and
    // the OnExit ran.
    bool check(WallRunLeapHost& h);
    // The state's OnExits (a hit reaction taken before its CheckTransitions).
    void leave(WallRunLeapHost& h);
    void motion(WallRunLeapHost& h);
    void batch(WallRunLeapHost& h);
    // 0xf56fe0's basis while in the Leap: 0x1344d50 and 0x13452c0 on the processor, then its target wall normal.
    Vec3 probeNormal(WallRunLeapHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
