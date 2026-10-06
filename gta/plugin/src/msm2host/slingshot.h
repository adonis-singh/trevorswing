// MSM2's ground slingshot on the host, all port code (port/abilities/slingshot.cpp, abilities_slingshot.h):
// TransitionSlingshot (HTM +0x3e8 0x111bd60, tried by TransitionWebZip 0x111b670 after the point launch with its
// ZipTarget) and HeroStateSlingshotPlant: processor OnEnter 0x130fab0 / update 0x1310b20 / OnExit 0x130ff80, Local
// OnEnter 0x1311330 / CheckTransitions 0x1311540 (launch 0x1311f20) / update 0x1312880 / OnExit 0x1311690. The
// launch requests HeroStateSwingJump type 0x12 (HTM +0x3c0, flags 8) through SlingshotHost. RE notes:
// docs/re/abilities/slingshot.md.
//
// Frame order (as HostBeam): CheckTransitions; a transition taken runs the Local OnExit, then the processor's;
// otherwise the Local update (charge, aim) and the processor update (hero move, clips, Pull_Time). Entry: the
// processor, then the Local, OnEnter, then the frame's updates without CheckTransitions.
//
// Not MSM2 here (STAND-IN in slingshot.cpp): the hero moves by the processor's displacement and takes its facing at
// once (HeroState_Move 0x119e880 without the mover); no rumble, sounds, rider component, the anchored
// entities' pull 0x13111f0, anchor bone follow (LS anchors are world points), base state OnEnter / OnExit, combat
// component or macro state. The web lines 0x1310fa0 and their release run on SlingshotFrame::lines. The cancel
// TransitionIdle (aim released) enters MSM2's Idle; the beam / perch slingshot (HTM +0x7d0 bits
// 19 / 20, TransitionBeamIdle) is not reached from the ground.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/abilities_slingshot.h"
#include "msm2/camera.h"
#include "msm2/state.h"
#include "msm2/tracker.h"
#include "tminput.h"
#include "traversal.h"

namespace msm2host {

class SwingAnim;
class PerkSet;

// The state's HeroCameraManager ([cache+0x108]) calls on the hero camera.
class SlingshotCamera {
public:
    virtual ~SlingshotCamera() = default;
    // 0x1311d50: the slingshot's aim-context camera asset as the controller's block override, blend spring
    // {gain, damp, speed}.
    virtual void blockIn(float gain, float damp, float speed) = 0;
    // 0x105fce0(cm, &h, 0, d) into slot 0: the handle, 0 when refused.
    virtual uint32_t settle(const msm2::camera::CameraSettleDesc& d) = 0;
    // 0x29bd7b0(&h) resolving to a FollowModifierTargetFacing: 0x9ad7c0 (its direction).
    virtual void settleDir(uint32_t h, const Vec3& dir) = 0;
    virtual void release() = 0;  // 0x105c380(cm, 0, 0)
    // 0xf7bf50(cm+0x3a8, gain, damp, speed, delay).
    virtual void blockOut(float gain, float damp, float speed, float delay) = 0;
    // The camera target's CameraTargetBlender (component 0xc1fe940 of [cm+0x1a8]): 0x3333f10(30, 0), 0x3333eb0(3).
    virtual void shake() = 0;
};

// What the slingshot reads from the hero, the input and the HeroTransitionManager this frame.
struct SlingshotFrame {
    float dt;
    Mat4 hero;                           // hero world matrix (feet origin); while active, pose()
    msm2::state::TransitionManager* tm;  // after the HTM input update of this frame
    HostTmInput* input;                  // after HostTmInput::frame of this frame
    msm2::tracker::Tracker* tracker;     // [cache+0x250]
    msm2::tracker::TrackerHost* trackerHost;
    const msm2::tracker::MomentumConfig* momentum;  // HeroSwingConfig +0xc00
    float aeroMeterMax;                  // HeroSwingConfig +0x1028
    const PerkSet* perks;
    uint8_t zipComp;                     // zip targeting [cache+0x258] +0x15041
    uint8_t* moverImage;                 // MoverStandard image: 0x119e8f0 writes +0x154 bit 0, +0x77c bits 7 and 5
    msm2::webline::StateLineCalls* lines;  // the hero's rope manager [cache+0x2e8]
    SlingshotCamera* camera;
};

// The host side of the exits.
class SlingshotHost {
public:
    virtual ~SlingshotHost() = default;
    // HTM +0x3c0 TransitionSwingJump(vel, d, 0x12, 8).
    virtual bool swingJump(const Vec3& vel, const msm2::state::SwingJumpData& d) = 0;
    // 0x1162150([cache+0x260], t, 0): the re-zip lockout.
    virtual void zipLockout(float t) = 0;
    // HTM +0x68 TransitionIdle: back on the ground.
    virtual bool idle() = 0;
    // 0x28d4560, the graph advance: after the state's CheckTransitions, before its step.
    virtual void animAdvance() = 0;
};

class HostSlingshot {
public:
    HostSlingshot(const msm2::abilities::SlingshotConfig& cfg, SwingAnim& anim);
    ~HostSlingshot();
    void reset();
    // TransitionSlingshot 0x111bd60 with 0x111b670's ZipTarget zt and the zip world w (target entry, zip points,
    // attach handles). true: HeroStateSlingshotPlant was requested; enter() runs its OnEnters.
    bool request(const SlingshotFrame& f, uint8_t (&zt)[0x64], msm2::zip::ZipTDWorld& w);
    void enter(const SlingshotFrame& f);
    // One frame; entry: the frame of enter() (no CheckTransitions). false: the state was left through `h` (both
    // OnExits ran) and nothing else of it ran.
    bool frame(const SlingshotFrame& f, bool entry, SlingshotHost& h);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const SlingshotFrame& f, SlingshotHost& h);

    bool active() const;
    const Mat4& pose() const;  // hero world matrix while active
    const msm2::abilities::SlingshotLocal& local() const;
    const msm2::abilities::SlingshotProc& processor() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
