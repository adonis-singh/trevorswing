// MSM2 HeroStateScaledAnimToLedge on the host, all port code (port/state/scaled_ledge.cpp, docs/re/
// swing-state-machine.md "ScaledAnimToLedge"): the driver (Local 0xb2390e0, or Jump 0xb238fe0 for the ledge grab's
// jump request) and the processor 0xb238de0 that plays the request's clip and warps its root motion onto the ledge.
// Frame order as in MSM2's state machine:
//   entry frame:  enter() = driver OnEnter 0x121f490 / 0x121ee30, then processor OnEnter 0x121bc90; motion()
//   later frames: check() = CheckTransitions 0x121f7b0 / 0x121ee60 (an exit runs both OnExits), else motion()
// motion() = driver batch A, processor batch 0x121c300, driver batch B, camera motion vf19 0x121ff90. The entry frame's
// batch A sets the exit time CheckTransitions compares against (-1 before it).
// Clips, events, durations and root motion come from the host's hero graph (Graph::Probe, Graph::FirstEvent,
// SwingAnim::rootMotion / jointPosition); the sync bone 0xbc899af4 has identity rotation and unit scale on the
// ScaledAnimToLedge clips (wallrun_tuning.py), so its pose is the joint position. Collision queries resolve at issue
// time over World::sweep and are read on a later frame, as in MSM2.
//
// vf19's camera curve is built by ledge::InitFromPoints (0x29e86d0).
// Not MSM2 here (each marked STAND-IN in scaledledge.cpp): the reswing web line effect and its fx handles and the
// indoor test 0x14543b0.
// LS ledges are static LedgePaths: no path component motion, activation or platform.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/freerun.h"
#include "msm2/state_air_crest.h"
#include "msm2/state_jump_down.h"
#include "msm2/state_ledge_vault.h"
#include "msm2/state_scaled_ledge.h"
#include "msm2/tracker.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class SwingAnim;
struct LedgeGrabTuning;

// What the state reads from the hero this frame.
struct ScaledLedgeFrame {
    float dt;
    uint32_t frame;                      // frame counter 0xc10e708 (collision results are read on a later frame)
    Mat4 hero;                           // hero world matrix (feet origin)
    float moverRadius;                   // MoverStandard +0x78
    msm2::state::TransitionManager* tm;  // +0xa88 written by the over-ledge exit
    bool sprint;                         // Input_AnalogAbove 0x29df9b0(input, kSprint 0x83646ce7, 0)
    World* world;
    uint8_t* moverImage;                 // MoverStandard image; the processor writes +0x154 and +0x77c
    msm2::tracker::Tracker* tracker;     // [cache+0x250]: the processor OnEnter sets its standing ledge
    double now;                          // game clock 0xc10e6e0
    // [cache+0x240]: the processor batch sets pointOverride to the ledge point (0x10a4a60), its OnExit clears it
    // (0x109d720).
    msm2::freerun::FreeRunTargeting* targeting;
};

// The HeroCameraManager calls of the driver.
class ScaledLedgeCamera {
public:
    virtual ~ScaledLedgeCamera() = default;
    // cam +0xd0 |= 0xa0; with motion cam +0x80 = 3, +0x84 = 2, returns cam +0x1f0 after 0x1061090(cam, 0, &it,
    // 0x19); else cam +0x80 = 1, +0x84 = 2 and the return is unused.
    virtual Vec3 enter(bool motion) = 0;
    virtual void blend(float rate) = 0;      // 0xf7df50(cam+0x3a8, 6, 1), 0xf7df10(cam+0x3a8, rate)
    virtual void exit() = 0;                 // cam +0xd0 &= 0x5f, 0xf7bfc0(cam+0x3a8, 1)
    virtual void move(const Vec3& pos) = 0;  // 0x1061090(cam, 0, &pos, 1), 0x105f0e0(cam, -1, 0)
};

// The transitions CheckTransitions 0x121f7b0 calls on the TM; true when that state was requested (the caller enters it
// after check() returns Taken).
class ScaledLedgeExits {
public:
    virtual ~ScaledLedgeExits() = default;
    virtual bool wallRun() = 0;      // TM +0x5c8 TransitionWallRun(3, 0, 0, 0.0) on a path with flag 9
    virtual bool sprintMount() = 0;  // TM +0x348, the free-run launch 0x1114e70(1, 0, 0, 0, null, 0)
    // TM +0x320 TransitionJumpDownFromLedge 0x1113f00: {0, the actor's forward, 0, 0.0, 0, 0, 0}.
    virtual bool jumpDown(const msm2::state::JumpDownParams& p) = 0;
};

// The state CheckTransitions requested; both OnExits have run.
enum class ScaledLedgeExit {
    None,
    Taken,        // a ScaledLedgeExits call requested its state
    BeamIdle,     // HeroStateBeamIdle 0xb237840 on the ledge: beamAnim(), beamTimed()
    LedgeVault,   // HeroStateLedgeVault 0xb2388e0 with ledgeVault()
    OverLedge,    // HeroStateJumpOverLedge 0xb2475b0 with overLedge()
    ScaledLedge,  // HeroStateScaledAnimToLedge again with request()
    Fall,         // TM +0xb0 TransitionFall(&(0, 0, 0), 1, null)
};

// The tracker writes of the over-ledge exit (HeroTraversalTracker [cache+0x250]).
struct ScaledLedgeTrackerBlend {
    float release[2];  // HTT_SetReleaseBlend 0xf33110
    float jump[2];     // HTT_SetJumpBlend 0xf33280
    float f3d0;        // 0xf332d0
    float f3d8;        // 0xf32890
};

class HostScaledLedge {
public:
    // overLedgeType: HeroStateJumpOverLedge transition data type id (global 0xb24762c, OverLedgeTuning::typeId).
    // moverHeight: MoverStandard +0x70 for the LedgePath component lookups. heroGravity: 0xf2fcf0(actor).
    HostScaledLedge(const LedgeGrabTuning& tuning, uint32_t overLedgeType, float heroGravity, tslp::LedgeWorld& ledges,
                    float moverHeight, SwingAnim& anim);
    ~HostScaledLedge();

    // jump: the request is the Jump variant's (HostLedgeGrab::jump()).
    void enter(const msm2::state::ScaledLedgeJumpData& r, bool jump, const ScaledLedgeFrame& f, ScaledLedgeCamera& cam);
    ScaledLedgeExit check(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam, ScaledLedgeExits& exits);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam, ScaledLedgeExits& exits);
    // MoverStandard_Move of the processor: the displacement and facing of this frame.
    struct Motion {
        Vec3 step;
        Vec3 facing;
    };
    Motion motion(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam);

    uint32_t beamAnim() const;
    bool beamTimed() const;
    const msm2::state::LedgeVaultData& ledgeVault() const;
    const msm2::state::OverLedgeData& overLedge() const;
    const ScaledLedgeTrackerBlend& trackerBlend() const;
    const msm2::state::ScaledLedgeJumpData& request() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
