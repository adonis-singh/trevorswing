// HeroStateDodgeToWall on the host (msm2/state_dodge_to_wall.h): the hero dodges onto the wall the targeting's
// dodge-to-wall probes found (HostZip::dodgeWallTarget), holds there and falls off. Requested by the swing kick's
// TweakSyncLocal vf27 0x125c110 through TM +0xd0 TransitionDodgeToWall 0x11050c0 (HostKickCheck).
// Frame order (dev/air_dodge 5197..5205, the hooks' qpc order): the old state's CheckTransitions requests it and its
// OnEnter pair runs (the driver's first: State_OnEnter's two calls) before HeroLocal's update; then, every frame, the
// driver batch 0x12d1290 (its TimeInPhase reads the advanced graph) and the processor batch +0x00, the motion 0x12d0700.
// The processor batch +0x28 (the entity follow 0x12d02a0) runs after the motion here (not recorded); GTA's walls are
// no entities, so it only recomputes the target from the unchanged point. Its CheckTransitions runs first in the frame.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
//
// The HeroDodgeManager ([cache+0x168]) is HostDodge: the state clears its air dodge cooldown (0x108a5a0), keeps the
// wall normal in its direction hint +0x1d3c (0x108a800, cleared by 0x1085cb0), which TM +0xe0 TransitionJump turns
// the dodge away from, and continues it on OnExit. Not on the host, named: the web line WebLineEventManager
// 0x28a42c0 / 0x10330e0 / 0x29bd730 (visual; the handle stays 0); the CVC collision scale 0x3520520 / 0x351fd90 (no
// MSM2 characters); the body size override 0x10bb290 / 0x10ba890 (HostMover's radius STAND-IN); the HeroCameraManager
// call 0x9d89b0 / 0x9d87f0, [cache+0x110] 0x10391f0 / 0x10391c0, [cache+0x1e8] 0xfb7110 / 0xfb6360, [cache+0x138]
// +0xa1e4 and the render z bias +0x9c (0x13daca0 / 0x2cf6400); HeroTargetTrackerGame [cache+0x140] (0xf2b370 /
// 0xf2b220). The state's TM exits to states the host does not run decline, as the swing kick's and WallGrasp's do:
// TM +0x1c0 0x110aa60, +0xf8 Parry 0x11064e0, +0x1f8 0x110af30 (combat), +0x260 0x110c8a0, +0x688 0x112d0b0,
// +0xc8 Roll 0x11048d0 (the dodge button: in the air TransitionJump, AirDodge away from the wall); TM +0x158 0x1108580
// requests HeroStateJumpDodge off the wall (the jump press with DodgeJumpFromWall enabled).
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/dodge_config.h"
#include "msm2/mover.h"
#include "msm2/mover_history.h"
#include "msm2/mover_lift.h"
#include "msm2/state.h"
#include "msm2/state_dodge_to_wall.h"
#include "dodge.h"
#include "ported.h"

namespace msm2host {

class HostWallHunter;

// What the state reads of the hero this frame.
struct DodgeWallFrame {
    double now;                                // the actor clock 0x29ba810
    float dt;                                  // State_Dt 0x29ba820 (the warp's facing step)
    Mat4 hero;                                 // the actor transform (scale 1)
    msm2::mover::MoverStandard* mover;         // [cache+0xf8]
    msm2::mover::MoverLifts* lifts;            // HeroMoverManager +0xd18 (HostMover::lifts)
    const msm2::mover::History* history;       // HeroMoverManager's position history
    msm2::state::TransitionManager* tm;
    HostWallHunter* hunter;                    // [cache+0x288]
};

// The traversal's side: the graph advance, the mover and the TM transitions the state takes.
class DodgeWallHost {
public:
    virtual ~DodgeWallHost() = default;
    virtual void animAdvance() = 0;  // 0x28d4560, after the state's CheckTransitions and OnEnter
    // HeroState_Move 0x119e880: MoverStandard_Move([cache+0xf8], &disp, &facing, turn, 0).
    virtual void move(const Vec3& disp, const Vec3& facing, bool turn) = 0;
    virtual void cameraModes() = 0;                    // [cache+0x108] +0x80 = 1, +0x84 = 2
    virtual bool ledgeGrab() = 0;                      // TM +0x2b0 TransitionLedgeGrab(0, 0)
    virtual bool wallRun() = 0;                        // TM +0x5c8 TransitionWallRun(0x80, 0, 0, 0)
    virtual bool melee() = 0;                          // TM +0x170(0.2) 0x1108b50
    virtual bool jumpPressed(float window) = 0;        // HeroButtonCache_Pressed([tm+0x60], 0xd69724b0, window, 0, 0)
    virtual bool fall(const Vec3& vel) = 0;            // TM +0xb0 TransitionFall(&vel, 1, null)
    virtual bool roll() = 0;                           // TM +0xc8 0x11048d0(0.0, 0, 0x82)
    virtual bool wallJump(const Vec3& normal) = 0;     // TM +0x158 0x1108580(&normal, 0x21, 0.2, 0)
};

class HostDodgeToWall {
public:
    // config: the hero's HeroDodgeConfig (SwingAnim::heroDodgeConfig); dodge: the hero's HeroDodgeManager.
    HostDodgeToWall(SwingAnim& anim, const msm2::state::DodgeConfig& config, HostDodge& dodge);
    ~HostDodgeToWall();
    // The request entered: the driver's OnEnter 0x12d0ce0, then the processor's 0x12cf4b0.
    void enter(const msm2::state::DodgeToWallData& r, const DodgeWallFrame& f, DodgeWallHost& h);
    // CheckTransitions 0x12d0ed0: true when a state was requested (then exit() and that state's entry).
    bool check(const DodgeWallFrame& f, DodgeWallHost& h);
    // The batches: the graph advance, the driver's 0x12d1290, the processor's motion 0x12d0700 and follow 0x12d02a0.
    void frame(const DodgeWallFrame& f, DodgeWallHost& h);
    // OnExit: the driver's 0x12d0e20, then the processor's 0x12cfa80.
    void exit(const DodgeWallFrame& f, DodgeWallHost& h);
    const msm2::state::DodgeToWallProc& processor() const;
    const msm2::state::DodgeToWallDriver& driver() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
