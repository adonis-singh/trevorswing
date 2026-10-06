// MSM2 HeroStateWallRunCornerHook on the host (msm2/wallrun_cornerhook.h, all port code): the request from the wall
// run's CheckTransitions (WallRunCornerHookRequest), the processor (OnEnter 0x14158e0, OnExit 0x1415b40, batch
// 0x1415c20 motion) and the driver (OnEnter 0x1416550, CheckTransitions 0x14165b0, OnExit 0x14167f0, camera batch
// 0x1416860), run by HostWallRun in ToLedge's order:
//   entry:  HostWallRun::check() [wall run CheckTransitions, OnExit, driver OnEnter, processor OnEnter] -> motion()
//           -> batch()
//   corner: check() [0x14165b0; true: back into the wall run through TransitionWallRun 0x1127070 (0, 0, 0, 0) or
//           the jump (WallRunHost::jump, type 0x17), both OnExits ran] -> motion() [processor batch] -> batch()
//           [driver camera batch]
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallrun.h"
#include "msm2/wallrun_cornerhook.h"
#include "wallrun.h"

namespace msm2host {

class SwingAnim;

// What CornerHook and CornerSling read from the wall run host this frame.
class WallRunCornerHost {
public:
    virtual ~WallRunCornerHost() = default;
    virtual const WallRunFrame& Frame() = 0;
    virtual WallRunHost& Host() = 0;
    virtual float TimeInState() = 0;
    virtual void MoverMove(const Vec3& disp, const Vec3& facing) = 0;
    // TM +0x5c8 TransitionWallRun(flags, 0, 0, 0.0f): true when the wall run was requested.
    virtual bool WallRunFrom(uint32_t flags) = 0;
    // [cache+0x288].
    virtual HostWallHunter& Hunter() = 0;
};

// CornerHook / CornerSling CameraHint 0x105fce0(cm, &out, 0, &hint): the hint is a CameraSettleDesc for slot 0.
void CornerCameraHint(HostCamera& cam, const msm2::wallrun::WallRunCornerCameraHint& hint, double time);
// The corner states' web line config: HeroSwingConfig +0x7d8 WallRunCornerRopeConfig.
constexpr uint32_t kCornerRopeConfig = 0x7d8;

class HostWallRunCornerHook {
public:
    HostWallRunCornerHook(SwingAnim& anim, const WallRunTuning& tuning);
    ~HostWallRunCornerHook();
    void reset();
    // The request from the wall run's CheckTransitions (dist_check). enter() runs both OnEnters after the wall run's
    // OnExit.
    void request(const msm2::wallrun::WallRunCornerHookRequest& q);
    bool requested() const;
    void enter(WallRunCornerHost& h);
    // The driver's CheckTransitions. true: an exit was taken through `h` (WallRunFrom or WallRunHost::jump) and
    // both OnExits ran.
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
