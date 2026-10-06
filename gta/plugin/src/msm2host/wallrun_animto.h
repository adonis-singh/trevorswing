// MSM2 HeroStateWallRunAnimToWallRun on the host (msm2/wallrun_animto.h, port/wallrun/animto.cpp): the jump from a
// wall run up onto the wall its probe's jump hunt found. HostWallRun runs it as one of its wall states, in Idle's
// order (no recording enters it, so its frame order is not measured):
//   entry:  check() [wall run CheckTransitions -> request() (TransitionAnimToWallRun 0x112b2b0), wall run OnExit,
//           enter(): driver OnEnter 0x1412fc0, processor OnEnter 0x14125e0 (clip request, rate, start bone)]
//           -> motion() -> batch()
//   state:  check() [driver CheckTransitions 0x1413030; true: back into the wall run (vf22 0x1414610) or the wall
//           jump, both OnExits ran] -> motion() [batch 1 0x14129e0: the step toward the target, the rays ahead]
//           -> batch() [batch 2 0x1412a70, driver batch B 0x14132c0: the frames; then, once OnEnter registered it,
//           the camera event vf27 0x142d640 that HeroCameraManager::Update runs each frame]
// The clip, its events, times, root motion and the 'sync' bone are the hero graph's (SwingAnim). The host's walls
// are not entities, so entity space is world space and the wall and target frames are the identity. Not MSM2 here
// (each marked STAND-IN in wallrun_animto.cpp): the MSM2 mover attach. MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallprobe.h"
#include "msm2/wallrun_animto.h"
#include "msm2/wallrun_reentry.h"
#include "wallrun.h"

namespace msm2host {

class SwingAnim;
class World;

// What the state reads from and does through the wall run host (HostWallRun's states share these).
class WallRunAnimToHost {
public:
    virtual ~WallRunAnimToHost() = default;
    virtual const WallRunFrame& Frame() = 0;
    virtual WallRunHost& Host() = 0;
    virtual World& RayWorld() = 0;
    // 0xf50970: the probe's collect-all 0xf4fd90, then its jump hunt (W+0x1974).
    virtual const msm2::wallprobe::JumpHunt& Hunt() = 0;
    virtual const msm2::WallRunProbe& WallProbe() = 0;  // [cache+0x290], current with the probe
    virtual float TimeInState() = 0;
    virtual bool CacheActionHeld(uint32_t hash) = 0;
    virtual Vec3 StickWorld(float* mag, float* angle) = 0;
    virtual void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) = 0;
    // The mover's anim mode, [cache+0xf8] +0x154 bit 0.
    virtual void MoverAnimFlag(bool on) = 0;
    // MoverStandard_Move 0x35145b0: the hero displacement and forward of this frame.
    virtual void MoverMove(const Vec3& disp, const Vec3& facing) = 0;
    // tm +0x2c0 TransitionJump 0x1111680.
    virtual bool TryJump(const Vec3& velDir, const Vec3& normal, bool a, bool b) = 0;
    // vf22 0x1414610's request of HeroStateWallRunMove (the wall run's OnEnter follows once the OnExits ran).
    virtual bool RequestWallRun(const msm2::wallrun::WallRunReentry& q) = 0;
};

class HostWallRunAnimTo {
public:
    // The driver and processor bases (to +0x1d8 / +0x184) are the wall run jump's from the tuning snapshot.
    HostWallRunAnimTo(SwingAnim& anim, const WallRunTuning& tuning);
    ~HostWallRunAnimTo();
    void reset();
    // TransitionAnimToWallRun 0x112b2b0(tm, &normal, &velDir, handle, speed) from the wall run's CheckTransitions,
    // tmPos = tm +0x710. true: the state was requested; enter() runs its OnEnters after the wall run's OnExit.
    bool request(const Vec3& tmPos, const Vec3& normal, const Vec3& velDir, uint32_t handle, float speed,
                 WallRunAnimToHost& h);
    bool requested() const;
    void enter(WallRunAnimToHost& h);
    // CheckTransitions 0x1413030. true: left (both OnExits ran); the re-entry went through h.RequestWallRun.
    bool check(const msm2::wallrun::WallRunReentryTm& tm, WallRunAnimToHost& h);
    // The state's OnExits (a hit reaction taken before its CheckTransitions).
    void leave(WallRunAnimToHost& h);
    // Batch 1: the processor's step (MoverMove), then its rays (World::ray, read on the next frame).
    void motion(WallRunAnimToHost& h);
    // Batch 2 and batch B: the processor's and the driver's frames, then the camera event.
    void batch(WallRunAnimToHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
