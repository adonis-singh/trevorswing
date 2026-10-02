// MSM2 HeroStateWallRunCornerSling on the host (msm2/wallrun_cornersling.h, all port code): the transition from the
// wall run's CheckTransitions (TransitionCornerSling 0x1128820), the processor (OnEnter 0x1341a70, OnExit 0x1341db0,
// motion batch 0x1341e40, frames batch 0x1341eb0) and the driver (OnEnter 0x13431b0, CheckTransitions 0x1343370,
// OnExit 0x1343610, camera batch 0x13436e0), run by HostWallRun in CornerHook's order:
//   entry: HostWallRun::check() [wall run CheckTransitions, OnExit, driver OnEnter, processor OnEnter] -> motion()
//          -> batch()
//   sling: check() [0x1343370; true: back into the wall run through TransitionWallRun 0x1127070 (0, 0, 0, 0) or
//          the jump (WallRunHost::jump, type 0x14), both OnExits ran] -> motion() [processor motion batch] ->
//          batch() [processor frames batch, driver camera batch]
// STAND-INs: no MSM2 mover flags or wall attach, no web line system ([cache+0x2e8]: the line at the corner is never
// shot), no camera manager (no 180 camera, corner flag +0xe64 or hint 0x105fce0), no event system (0x2a3eea0).
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallrun.h"
#include "msm2/wallrun_cornersling.h"
#include "wallrun.h"
#include "wallrun_cornerhook.h"

namespace msm2host {

class SwingAnim;

class HostWallRunCornerSling {
public:
    HostWallRunCornerSling(SwingAnim& anim, const WallRunTuning& tuning);
    ~HostWallRunCornerSling();
    void reset();
    // TransitionCornerSling from the wall run's CheckTransitions with force 0; blocked is tm +0x7c0 bit 25 and stick
    // tm +0x760. true: requested, and enter() runs both OnEnters after the wall run's OnExit.
    bool request(const Vec3& velDir, const Vec3& dir, const Vec3& sling, bool blocked, const Vec3& stick,
                 WallRunCornerHost& h);
    bool requested() const;
    void enter(WallRunCornerHost& h);
    // The driver's CheckTransitions. true: an exit was taken through `h` (CornerWallRun or WallRunHost::jump) and
    // both OnExits ran.
    bool check(WallRunCornerHost& h);
    void motion(WallRunCornerHost& h);
    void batch(WallRunCornerHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
