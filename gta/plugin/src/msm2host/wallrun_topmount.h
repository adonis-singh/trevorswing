// MSM2 HeroStateWallRunTopMount on the host (msm2/wallrun_topmount.h, all port code): TryTopMount 0x11295d0 from the
// wall run's CheckTransitions (its JumpOverLedge and mount go to WallRunHost, TopMount is requested here), the
// processor (OnEnter 0x1434970, OnExit 0x1434c40, motion batch 0x1434cc0, basis batch 0x1434d30) and the driver
// (OnEnter 0x1435dd0, CheckTransitions 0x1435ea0, OnExit 0x1436000), run by HostWallRun in ToLedge's order:
//   entry:  HostWallRun::check() [wall run CheckTransitions, OnExit, driver OnEnter, processor OnEnter] -> motion()
//           -> batch()
//   mount:  check() [0x1435ea0; true: WallRunHost::groundJump / run / idle, both OnExits ran] -> motion() [motion
//           batch] -> batch() [basis batch]
// The clip's sync joint is the hero graph's pose (SwingAnim::jointPosition); the ground sweep runs on World::sweep
// when issued and is read on a later frame.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/ledge.h"
#include "msm2/wallprobe.h"
#include "msm2/wallrun_topmount.h"
#include "wallrun.h"

namespace msm2host {

class SwingAnim;
class World;

// What TopMount reads from the wall run host this frame.
class WallRunTopMountHost {
public:
    virtual ~WallRunTopMountHost() = default;
    virtual const WallRunFrame& Frame() = 0;
    virtual WallRunHost& Host() = 0;
    virtual World& RayWorld() = 0;
    virtual void MoverMove(const Vec3& disp, const Vec3& facing) = 0;
    // 0xf508d0: the probe collection, then the probe's ledge contour (W+0x1aac).
    virtual const msm2::wallprobe::ContourResult& TopContour() = 0;
    virtual uint64_t ResolveLedge(uint32_t id) = 0;  // 0x28a8970 on a contour id: its LS LedgePath handle
};

class HostWallRunTopMount {
public:
    HostWallRunTopMount(SwingAnim& anim, msm2::ledge::RefLookup& ledges);
    ~HostWallRunTopMount();
    void reset();
    // TM +0x5f0 TryTopMount(normal, velDir, speed, low). true: JumpOverLedge or the mount was taken through
    // WallRunHost, or TopMount was requested (requested()); enter() then runs both OnEnters after the wall run's
    // OnExit.
    bool tryTopMount(const Vec3& velDir, float speed, bool low, WallRunTopMountHost& h);
    bool requested() const;
    void enter(WallRunTopMountHost& h);
    // The driver's CheckTransitions. true: an exit was taken through WallRunHost and both OnExits ran.
    bool check(WallRunTopMountHost& h);
    // The state's OnExits (a hit reaction taken before its CheckTransitions).
    void leave(WallRunTopMountHost& h);
    void motion(WallRunTopMountHost& h);
    void batch(WallRunTopMountHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
