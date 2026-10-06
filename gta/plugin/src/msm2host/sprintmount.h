// MSM2 HeroStateSprintMount (processor 0xb24a1f0 + Local driver 0xb24a2e0) and HeroStateSprintMountToVault
// (0xb24a4e0 + its Local driver) on the host, all port code (port/state/sprint_mount.cpp, docs/re/abilities/
// sprint-mount.md): the free-run mount that HostMount requests. Both run on the ScaledAnimToLedge base
// (scaledledge_base.h: HostScaledLedge's processor and driver worlds over this state's own SprintMountProc /
// SprintMountDriver). Frame order as in MSM2's state machine:
//   request frame: enter() = driver OnEnter 0x131b150 / 0x131dce0, processor OnEnter 0x1318650 / 0x131da30, then
//                  this frame's batches
//   later frames:  frame() = CheckTransitions 0x131b6a0 / 0x131dd40 (an exit runs both OnExits), else the batches
// Batches: driver batch A 0x131cbe0, processor 0x131a550, driver batch B 0x131cc50, camera motion vf19 0x131c500.
//
// Clips, events, durations, root motion and joints come from the host's hero graph as in HostScaledLedge; the clip
// instance the port reads (AnimClip) is a copy of the ag::Instance, and the rate the port writes to it goes to the
// graph when that instance is layer 0's current one.
// Not MSM2 here (each marked STAND-IN in sprintmount.cpp): the transitions the host does not run (strafe, custom
// parkour exit, chain to wall and 0x1113b30) decline, and the hero systems the host does not keep (traversal
// component, game events, ability lock, head look, collision ignore list, mover flags).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/dropoff.h"
#include "msm2/state.h"
#include "msm2/state_mount.h"
#include "msm2/state_sprint_mount.h"
#include "scaledledge.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class HostFreeRun;
class HostTmInput;
class SwingAnim;
class TmInputHost;
struct LedgeGrabTuning;

// What the state reads from the hero, the input and the HeroTransitionManager this frame.
struct SprintMountFrame {
    double now;                                   // game clock 0xc10e6e0
    double frameDt;                               // 0xc10e6e8
    float dt;                                     // the batches' dt
    double inputDt;                               // f64 0xc10e700: this frame's entry in the input histories
    uint32_t frame;                               // frame counter 0xc10e708
    Mat4 hero;                                    // hero world matrix (feet origin)
    float moverRadius;                            // MoverStandard +0x78
    Vec3 moverUp;                                 // MoverStandard vf17
    float moverF6dc;                              // MoverStandard +0x6dc
    msm2::state::SprintMountMover mover;          // the MoverStandard fields CheckTransitions reads
    msm2::Mat3 camera;                            // [cache+0x108] vf15: camera basis rows (forward is row 2)
    const msm2::dropoff::DropoffHunter* dropoff;  // the hero's DropoffHunter after this frame's collect
    msm2::state::TransitionManager* tm;
    HostTmInput* input;                           // after HostTmInput::frame of this frame
    TmInputHost* inputHost;
    World* world;
    uint8_t* moverImage;                          // MoverStandard image; the processor writes +0x154 and +0x77c
    msm2::tracker::Tracker* tracker;              // [cache+0x250]: the processor OnEnter sets its standing ledge
};

// The HeroCameraManager calls of the state beyond the ScaledAnimToLedge driver's.
class SprintMountCamera : public ScaledLedgeCamera {
public:
    virtual void collision(bool on) = 0;           // 0x105f890(cm, on)
    virtual uint32_t handle() = 0;                 // cm +0x220
    virtual void release() = 0;                    // 0x105c380(cm, 0, 0)
    virtual void targetAt(const Vec3& p) = 0;      // 0x1061090(cm, 0, &p, 1)
    // 0x29bd7b0(h) is a FollowModifierTargetFacing (0xae74670): 0x9ad7c0(it, dir), true; else false.
    virtual bool facingUpdate(uint32_t h, const Vec3& dir) = 0;
    virtual uint32_t facingCreate(const Vec3& dir) = 0;  // 0x105fce0(cm, &h, 0, {dir, 360, 720, 0.5, .., -1})
};

// The exits of the state; true when the host took the transition. The state then runs its OnExits.
class SprintMountHost {
public:
    virtual ~SprintMountHost() = default;
    // TM +0x68 (0, 0, 0, anim != 0, anim, 0, 1.0, ...): HeroStateIdle with the exit clip, 0 for the default.
    virtual bool idle(uint32_t anim) = 0;
    // TM +0x70 (type, 0, 1, anim != 0, anim, anim, 0x6c5e4010, 0.01, ...): HeroStateRun with the exit clip.
    virtual bool move(uint32_t type, uint32_t anim) = 0;
    // TM +0xb0 TransitionFall(&vel, a, null).
    virtual bool fall(const Vec3& vel, bool a) = 0;
    // TM +0x2a8 (a, b, &dir, jd, 0.2): the jump off the ledge.
    virtual bool jump(uint8_t a, uint32_t b, const Vec3& dir, const msm2::state::SwingJumpData* jd) = 0;
    // TM +0x320 TransitionJumpDownFromLedge 0x1113f00(&p): the drop off the ledge.
    virtual bool jumpDown(const msm2::state::JumpDownParams& p) = 0;
    // RequestTransition HeroStateJumpLand 0xb246af0 (data 0x12e5f60: +0x48 anim, +0x4c var, +0x50 speed).
    virtual bool jumpLand(uint32_t anim, float var, float speed) = 0;
    // RequestTransition HeroStateVaultDismount 0xb24ba40 (data 0x133d560: +0x30 anim, +0x34 radius, +0x38 bits,
    // +0x24 dir).
    virtual bool vaultDismount(uint32_t anim, float radius, uint8_t bits, const Vec3* dir) = 0;
    // TM +0x348 (0, a, b, 1, ledge entity, 0), the chained mount: HostMount::freeRunLaunch(false, a, b, true,
    // false); its request enters this state again after the exit.
    virtual bool freeRunLaunch(bool a, bool b) = 0;
    // TM +0x3e0 TransitionWebZip 0x111b670(flags, 0, 0).
    virtual bool webZip(uint32_t flags) = 0;
    // TM +0x6d8 TransitionBeamIdle 0x112e540(ledge entity, t, anim, 0x10, 0) on the mounted ledge.
    virtual bool beamIdle(uint64_t ledge, float t, uint32_t anim) = 0;
    // 0x28d4560, the graph advance: after the state's CheckTransitions and OnEnter, before its batches.
    virtual void animAdvance() = 0;
};

class HostSprintMount {
public:
    // animVars: the anim variable table from index 0x22 ([[0x9e9ba70]+0x20]+0x88, TSTUNE animVars), which holds the
    // vault variants [[0xa885c28]+0x20]. freeRun: the hero's HostFreeRun (NextTarget 0x10a0920(1, 1), hunter reset
    // 0x10a3130). moverHeight: MoverStandard +0x70.
    HostSprintMount(const LedgeGrabTuning& tuning, const uint32_t (&animVars)[64], tslp::LedgeWorld& ledges,
                    float moverHeight, SwingAnim& anim, HostFreeRun& freeRun);
    ~HostSprintMount();

    // The request from HostMount (MountHost::requestSprintMount / requestVault), entered and its batches run:
    // MoverStandard_Move of this frame. The graph must have a clip playing on layer 0 (the entry clip).
    HostScaledLedge::Motion enter(const msm2::state::SprintMountRequest& r, const SprintMountFrame& f,
                                  SprintMountHost& h, SprintMountCamera& cam);
    HostScaledLedge::Motion enter(const msm2::state::VaultRequest& r, const SprintMountFrame& f, SprintMountHost& h,
                                  SprintMountCamera& cam);
    // One frame of the active state. false: it was left through `h` (both OnExits ran) and nothing else of the
    // state ran; else *motion is this frame's MoverStandard_Move.
    bool frame(const SprintMountFrame& f, SprintMountHost& h, SprintMountCamera& cam, HostScaledLedge::Motion* motion);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const SprintMountFrame& f, SprintMountHost& h, SprintMountCamera& cam);

    bool active() const;
    bool toVault() const;  // the active state is HeroStateSprintMountToVault

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
