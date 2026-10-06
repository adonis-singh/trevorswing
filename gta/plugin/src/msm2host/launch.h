// MSM2 point launch on the host (HeroStateZipToPointLaunch), all port code (port/launch): the entry
// TM_TransitionPointLaunch 0x111cb10 over HostPerch's resolved target, the driver OnEnter 0x13a5300 and the
// processor OnEnter vf11 0x1399e70, and the launch frame. Measured frame order (dev/launch-19/-20, docs/re/
// pointlaunch.md):
//   entry frame:  previous state's CheckTransitions -> start() [perch update inside Target()] -> previous
//                 state's OnExit -> enter() [driver OnEnter, then processor OnEnter] -> motion()
//   launch frame: check() (true: left, OnExit ran) or motion() ... -> HostPerch::frame() -> batchB()
// motion() = driver UpdateMotion 0x13ab400 (exit probe, fade, sounds), then batch A 0x139e0e0 (processor
// BatchStep: vf32 per-phase motion, vf35, vf34 phase change, vf33 play rate). check() = CheckTransitions
// 0x13a5ae0: the exits, then the launch block (LaunchVelocity, ObstacleAdjust, the HeroStateJump request).
// batchB() = batch B 0x13a8b30 (dodge clear sphere, path clear tests, entity matrices, camera request); MSM2
// runs it between the perch setup and the perch issue, both of which resolve at issue time here, so it runs
// after HostPerch::frame(). Collision queries resolve at issue time over World::sweep and are read on a later
// frame, as in MSM2. Configs and the driver and processor images come from a snapshot of MSM2 recordings
// (gta/plugin/tools/launch_tuning.py). Clip instances, durations, ranges and events come from the host's hero
// graph (Graph::Probe, Graph::FirstEvent), the root deltas 0x28cbdd0 / 0x28cbd40 and the graph root records
// +0x538/+0x5b0/+0x628 from SwingAnim::rootMotion (clip root tracks, not the engine's codec), so the processor times and moves the clips the
// host plays. Facing requests 0x28c8f30 run msm2::anim::RequestFacing on the host graph's layer 0.
//
// The flight shake, its fade and the exit shake run on HostShakes (msm2host/camera_shake.h); the driver camera
// (vf20 in enter(), the callback in camera()) is msm2/launch_camera.h on LaunchHost::Camera().
// Not MSM2 here (each marked STAND-IN in launch.cpp): the depth of field request, HeroLocal +0x12c, sounds, the
// hero signals and messages, the plant entity (td +0x48), hero component 0xc22b210 (mover time scales,
// lifted feet) and HeroMoverManager's velocity offsets. The processor's mover writes go to the hero's MoverStandard
// image (LaunchFrame::mover). The payloads of
// the zip and planted clip events are not decoded and throw. LS targets are static LedgePaths: no CustomPointLaunch, BendableLine, bone
// locators or moving target (TargetVelocity false, intercept 0); the paths that need them throw. The exits to
// states the host does not run (PointLaunchTunnel, ScaledAnimToLedge) decline.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/launch.h"
#include "msm2/launch_camera.h"
#include "msm2/launch_tm.h"
#include "msm2/mover_lift.h"
#include "msm2/ledge.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class HostPerch;
class HostShakes;
class PerkSet;
class SwingAnim;
class WebRopes;

// What the launch reads from the hero, the input and the HeroTransitionManager this frame.
struct LaunchFrame {
    double now;
    float dt;
    uint32_t frame;              // frame counter 0xc10e708
    Mat4 hero;                   // hero world matrix (feet origin)
    Vec3 moverVel;               // MoverStandard GetVelocity, excludePlatform 1
    Vec3 moverVelPlatform;       // excludePlatform 0 (ZipSpeedSetupAlt)
    float moverSpeed;            // HeroMoverManager vf26 0x350bac0(0.2, 1, 0): average speed over the last 1 s
    float moverHeight;           // fmin(0x35139b0(mover), mover +0x6e0)
    float moverF6dc;             // mover +0x6dc
    // MoverStandard image: the processor writes +0x104, +0x154 (bits 0, 18), +0x5f4..+0x617 and +0x77c (0xa0, 0x200).
    uint8_t* mover;
    msm2::mover::MoverLifts* lifts;  // hero component 0xc22b210, HeroMoverManager +0xd18 (HostMover::lifts)
    Vec3 stickDir;               // StickWorldDirection 0x144e060 (dead zone 0.02)
    float stickMag;
    msm2::launch::TmFields* tm;  // HTM +0x6e0..+0xa30: hero matrix, velocity, flags, the transition's frame
    float trackerSpeed;          // HeroTraversalTracker +0x328
    float trackerMomentum;       // 0xf2f7b0: max(tracker +0x338, +0x334)
    Vec3 trackerWallNormal;      // HeroTraversalTracker +0x104, the wall normal of the last wall state
    msm2::ledge::Entry trackerLedge;  // HeroTraversalTracker +0x54, the ledge ref 0xf32d30 sets
    // Input object +0xba80, 0x320 bytes: the button prompt slots the transition reads (slots 4 and 0xe hold the
    // id of the target they prompt for).
    const uint8_t* input;
    WebRopes* webs;  // the hero's rope manager [cache+0x2e8], for the launch's web lines (vf36 0x139cf50)
};

// The host side the launch calls back into: the hero's input, the tracker and the transitions out. A transition
// returning true means the host has left the launch state.
class LaunchHost {
public:
    virtual ~LaunchHost() = default;
    virtual bool Pressed(uint32_t action, float window) = 0;  // 0x1056720(input, action, window, 0, 0)
    virtual void Consume(uint32_t action) = 0;                // 0x1056b90(input, action)
    virtual bool Gate() = 0;                                  // 0x1139300(HTM, 0)
    virtual bool TransitionPerch(bool same) = 0;              // HTM vf+0x460 (perch record type 0x14)
    // 0x1148210([[HTM+0x658]+0x258]): the perch record the zip crest's targeting holds (flags bit 10), or null.
    virtual const msm2::launch::PerchRecord* TargetAlt() = 0;
    // 0x119fac0(driver, HeroStateJump 0xb245e90, data): jump data 0x12dec80, jump type +0x91 = 0x2c (0x12df2d0),
    // +0x58 Vel.y, +0x5c HorzSpeed, +0x60 RiseGravity, +0x64 FallGravity, +0x2c Anim, +0x74 1.0, +0x94 |= 8 with
    // FlagF4, direction Facing (0x12ded50 with up (0, 1, 0)).
    virtual bool Jump(const msm2::launch::LaunchOut& j) = 0;
    virtual bool Fall(const Vec3& vel) = 0;               // HTM +0xb0 TransitionFall 0x1103dc0(&vel, 1, 0)
    virtual bool TmJump(uint32_t flag) = 0;               // HTM +0xe0 TM_TransitionJump(0.2, 0, 0, flag, 0, 0, -1, -1)
    virtual bool Tm170(float t) = 0;                      // HTM +0x170 0x1108b50(t)
    virtual bool Tm86e0() = 0;                            // 0x11386e0(HTM)
    virtual bool ToTarget(uint8_t arg) = 0;               // HTM +0x478 0x1120dd0(target entity, arg)
    virtual bool LedgePerch(uint32_t mode, float dist) = 0;  // HTM +0x6d8 0x112e540(target entity, dist, 0, mode, 0)
    virtual void TrackerHint() = 0;                       // OnEnter: 0xf32fd0(tracker, 1), tracker +0x76e |= 0x10
    virtual void TrackerFallMode0() = 0;                  // 0xf329f0(tracker, 0, 0, 0)
    // OnExit after a launch: SetReleaseBlend(1, 1), SetJumpBlend(-1, 1), SetF3d0(1), SetF3d8(1), 0xf32450(stick,
    // power).
    virtual void TrackerLaunch(float stick, float power) = 0;
    virtual void TrackerReset() = 0;                      // OnExit: 0xf32fd0(tracker, 0), tracker +0x76e &= 0xef
    virtual void TrackerExit() = 0;                       // processor OnExit with +0x507: 0xf2f430, tracker +0x13a = 1
    virtual void RiderRelease() = 0;                      // processor OnExit: 0x3533ce0(0x35139d0(mover), 0)
    virtual void TrackerLedge(const msm2::ledge::Entry& ref) = 0;  // StartFlying: 0xf32d30(tracker, &ref)
    virtual void TrackerF32780() = 0;                     // StartFlying with +0x4fe: tracker +0x1bc = 0
    virtual void TrackerPerch() = 0;  // driver OnExit, camera mode 8: tracker +0x3ec = 0.1 (0xf329e0), +0x3f0 = 0.66 (0xf32d20)
    // 0x144c390 (on) / 0x144c5b0 (off): HeroAbilityLock vf10(0x25, 2, 0) / vf11(0x25, 2), and HeroAttackImmunity
    // +0x50 += 1 / -= 1 (floored at 0), which nothing on the host reads.
    virtual void AbilityLock(bool on) = 0;
    // HeroCameraManager ([cache+0x108]) in OnExit 0x13a6ba0. The flight shake release 0x1062330 runs on HostShakes;
    // +0x1261 = 1 is not written, nothing on the host reads it.
    // SwingCam (cm+0xc98) 0xf73880 / 0xf73920, mode 6 module (cm+0x868) 0xf714b0 / 0xf71630, +0x830..+0x83b = 0,
    // +0xd0 &= 0x5f.
    virtual void CameraExitReset() = 0;
    virtual int32_t CameraForcedMode1() = 0;  // cm +0x790: FollowController forced mode slot 1
    virtual void CameraClearMode1() = 0;      // 0xf7bfc0(cm+0x3a8, 1)
    virtual void CameraTargetMode() = 0;      // cm +0x80 = 1, +0x84 = 2
    virtual uint32_t CameraSlot0() = 0;       // cm +0x220: override slot 0's handle
    virtual void CameraSlot0Release() = 0;    // 0x105c380(cm, 0, 1)
    // The driver camera vf20..vf27 (msm2/launch_camera.h).
    virtual msm2::launch::LaunchCameraManager& Camera() = 0;
};

class HostLaunch {
public:
    // anim: the hero graph (SwingAnim::heroGraph, whose data must carry the launch's event payload types) and its
    // clips' root tracks (SwingAnim::clipRoot).
    HostLaunch(const std::string& tuningPath, tslp::LedgeWorld& ledges, HostPerch& perch, HostShakes& shakes,
               SwingAnim& anim, const PerkSet& perks);
    ~HostLaunch();
    // Mode entry: no launch active, no collision queries pending.
    void reset();

    enum class Start { None, Launch, Other };
    // TM_TransitionPointLaunch 0x111cb10 (HTM +0x400, flags, arg3). Launch: the transition requested the launch
    // state; after the previous state's OnExit, enter() runs the OnEnters (then motion() this frame). Other: it took
    // a transition through `h` (perch).
    // Callers and flags: swing CheckTransitions (0, point id), air states (0x100010, 0), the zip crest (0x601, 0),
    // wall run (0x4000, 0), air tricks (0x100010, 0).
    Start start(uint32_t flags, uint32_t arg3, const LaunchFrame& f, LaunchHost& h);
    // HeroStateZipToPointLaunchLocal::OnEnter 0x13a5300, the processor OnEnter vf11 0x1399e70, then the driver's
    // camera vf20 0x13a9650 (testset/point_launch frame 185: after OnEnter, before the camera update).
    void enter(const LaunchFrame& f, LaunchHost& h);
    // CheckTransitions 0x13a5ae0. true: a transition was taken through `h` and OnExit 0x13a6ba0 ran.
    bool check(const LaunchFrame& f, LaunchHost& h);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const LaunchFrame& f, LaunchHost& h);
    struct Motion {
        Vec3 disp;      // hero displacement this frame (HeroState_Move / MoverStandard_Move velocity * dt / hold)
        Vec3 facing;    // hero forward
        bool setUp;     // the hold set the mover up axis (0x3509be0)
        Vec3 up;
        uint8_t tmA56;  // HTM +0xa56 (0x113a4c0)
        float tm9c;     // HTM +0x9c (0x113a470)
    };
    // UpdateMotion 0x13ab400, then batch A 0x139e0e0.
    Motion motion(const LaunchFrame& f, LaunchHost& h, World& w);
    // Batch B 0x13a8b30 (after HostPerch::frame()).
    void batchB(const LaunchFrame& f, World& w);
    // The driver's camera callback 0x13a9610 (StateUpdateCameraCallbackEvent, inside HeroCameraManager::Update
    // before the target update): UpdateEntityMatrices 0x13abe50, then vf21 0x13a7290 with the camera's dt. f has
    // the moved hero.
    void camera(const LaunchFrame& f, LaunchHost& h, World& w);

    bool active() const;
    const msm2::launch::ZipToPointLaunchLocal& driver() const;
    const msm2::launch::ZipToPointLaunch& processor() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
