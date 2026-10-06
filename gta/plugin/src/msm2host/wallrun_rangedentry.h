// MSM2 HeroStateWallRunRangedEntry on the host (msm2/wallrun_rangedentry.h, all port code): TransitionWallRunLedge
// (TM +0x610 0x112a1f0) from the ledge grab's hunter entry, the processor (OnEnter 0x1346820, OnExit 0x1346b90,
// batch 1 0x1346c10, batch 2 0x1346d30) and the driver (OnEnter 0x1348100, CheckTransitions 0x13481a0, OnExit
// 0x1348260, batch 0x1348300), run by HostWallRun in CornerSling's order:
//   entry: the ledge grab's CheckTransitions [TransitionLedgeGrab -> request(); a WallRunMove request goes to
//          HostWallRun::reenter, this state to enter()] -> motion() -> batch()
//   jump: check() [0x13481a0; true: into the wall run through TransitionWallRun (b4 ? 0x8013 : 0x13) or the fall,
//         both OnExits ran] -> motion() [batch 1] -> batch() [batch 2, then the driver's batch]
// The clip's Start/StopWebLineEvents shoot the lines on the hero's WebRopes.
// STAND-INs: no MSM2 mover wall attach, the host's walls are not entities (wall handle 0, entity space is
// world space), the wall run taken notice [[tm+0x658]+0x60] vf+0x50 is not sent.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/ledge.h"
#include "msm2/wallrun_rangedentry.h"
#include "wallrun.h"
#include "wallrun_cornerhook.h"

namespace msm2host {

class SwingAnim;

class HostWallRunRangedEntry {
public:
    HostWallRunRangedEntry(SwingAnim& anim, World& world, const WallRunTuning& tuning);
    ~HostWallRunRangedEntry();
    void reset();
    // TransitionWallRunLedge(e, radius, height, b4) from TransitionLedgeGrab. true: a request was taken, either the
    // WallRunMove one (reentry() set, for HostWallRun::reenter) or this state's (requested(), for enter()), each
    // after the ledge grab's OnExit.
    bool request(const msm2::ledge::Entry& e, float radius, float height, bool b4, WallRunCornerHost& h);
    const msm2::wallrun::WallRunReentry* reentry() const;
    bool requested() const;
    void enter(WallRunCornerHost& h);
    // The driver's CheckTransitions. true: an exit was taken through `h` (WallRunFrom or WallRunHost::fall) and both
    // OnExits ran.
    bool check(WallRunCornerHost& h);
    // The state's OnExits (a hit reaction taken before its CheckTransitions).
    void leave(WallRunCornerHost& h);
    void motion(WallRunCornerHost& h);
    void batch(WallRunCornerHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
