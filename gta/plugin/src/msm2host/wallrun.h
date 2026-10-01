// MSM2 wall run on the host (HeroStateWallRunMoveLocal and the HeroStateWallRunMove it messages), all port code
// (port/wallrun): the entry TransitionWallRun 0x1127070 over HostWallHunter, OnEnter 0x14211e0, CheckTransitions
// 0x1422150 with the wall jump TransitionJump 0x1111680, Motion 0x1428000 with its message's receiver 0x141fd10,
// the batch 0x1423230 and OnExit 0x1422f60, over the HostWallProbe of the hero, whose ledge contour searches run
// over the LS LedgePaths (HostContourWorld) and the hero's LedgePathHunter. Measured frame order
// (dev/wallrun-dev5):
//   entry frame:  previous state's CheckTransitions -> start() [TransitionWallRun, OnEnter] -> motion() -> batch()
//   wall run:     check() (true: left, OnExit ran) or motion() -> batch()
// The hunter and the probe run every frame (hunterFrame() before the states, probeFrame() after them); their
// queries resolve at issue time over World::sweep and are read on a later frame, as in MSM2. The driver, its
// OnEnter request, the receiver state, the mover, the configs and the clips come from a snapshot of MSM2
// recordings (gta/plugin/tools/wallrun_tuning.py).
//
// What MSM2's engine answered inside these functions on the dev/wallrun sessions is answered the same way here:
// no override volumes, lane markups, side-step records, character contacts or assist mode; the hero bytes
// +0xa0/+0xa8 1/0; the SSM byte +0xe38 0; the wall entity has no transform (the wall frame is the identity). Not
// MSM2 here (each marked STAND-IN in wallrun.cpp): the steering assistant pull (its +0x364 is 0), the anim graph
// (the clip player times the snapshot's clips, the receiver's animation part 0x1420730 only switches clips), the
// facing request 0x28c8f30 (declined), ValidateWallRunPositionForSwing 0x113e080 (true), the HeroMoverManager
// velocity (zero), the camera, sounds and the ability lock bookkeeping beyond WallRunHost::lock. The exits to
// states the host does not run (wall run jump, leap, top mount, ledge, vault, corner sling and hook, lane jumps,
// wall crawl, launch, vent, tunnel, swim, run, idle) decline.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/ledge.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/wallhunter.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_entry.h"
#include "msm2/wallrun_jump.h"
#include "msm2/wallrun_wrjump.h"
#include "tminput.h"
#include "wallprobe.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

// tools/wallrun_tuning.py snapshot.
struct WallRunTuning {
    struct Speed {
        msm2::WallRunSpeedPair a, b;  // 0x107c6f0 / 0x107ce90
    };
    alignas(16) msm2::WallRunMove drv;
    msm2::WallRunEnterRequest req;
    alignas(16) msm2::WallRunRemote remote;
    msm2::WallRunMover mover;
    msm2::WallRunConfig run;
    std::map<std::pair<uint8_t, uint8_t>, Speed> speed;  // by (sel0, sel1)
    std::map<uint8_t, msm2::WallRunAngleConfig> angle;   // by sel
    std::map<int, msm2::wallrun::WallRunEngageConfig> engage;  // 0 standard, 1 swing, 2 wingsuit
    msm2::wallrun::WallJumpConfig jump;
    msm2::WallRunSteeringAssistant assistant;
    float refreshPeriod;
    uint32_t jumpTypeId;
    std::map<uint32_t, msm2::wallrun::AnimClipInfo> clips;
};
std::unique_ptr<WallRunTuning> loadWallRunTuning(const std::string& path);

// What the wall run reads from the hero, the input and the HeroTransitionManager this frame.
struct WallRunFrame {
    double now;               // game clock 0xc10e6e0
    float dt;
    uint32_t frame;           // frame counter 0xc10e708
    Mat4 hero;                // hero world matrix (feet origin)
    Vec3 moverVel;            // MoverStandard vf+0x80(m, &v, 1)
    float moverHeight;        // MoverStandard +0x6e0: height above the ground, at most 50
    Mat4 camera;              // 0x2985240 camera matrix
    msm2::state::TransitionManager* tm;  // after the HTM input update 0x113d250 of this frame
    HostTmInput* input;       // after HostTmInput::frame of this frame
    TmInputHost* inputHost;
    const msm2::ledge::Hunter* ledgeHunter;  // the hero's LedgePathHunter (HostPerch's), null: none
};

// The host side the wall run calls back into: the traversal tracker, the ability lock and the jump out.
class WallRunHost {
public:
    virtual ~WallRunHost() = default;
    virtual bool trackerF3e4() = 0;  // 0xf31010: HeroTraversalTracker +0x3e4 > 0
    // 0xf331d0: tracker +0x104 = normal, +0x110 = velDir, +0x11c = dir.
    virtual void trackerWallInfo(const Vec3& normal, const Vec3& velDir, const Vec3& dir) = 0;
    // OnEnter: tracker +0x104 = normal, +0x110 = velDir; returns tracker +0x3bc.
    virtual float trackerEnterWallInfo(const Vec3& normal, const Vec3& velDir) = 0;
    virtual float trackerF128() = 0;              // tracker +0x128
    virtual void trackerJumpBlend(float t) = 0;   // HTT_SetJumpBlend 0xf33280(trk, t, t)
    // HTT_SetReleaseBlend 0xf33110(trk, 1, 1), HTT_SetF3d0 0xf332d0(trk, 1), HTT_SetF3d8 0xf32890(trk, 1).
    virtual void trackerJumpExit() = 0;
    // HeroAbilityLock [cache+0x60] counted lock 1 of set 3: vf10 0x33cf040(1, 3, 0) on, vf+0x58(1, 3) off.
    virtual void lock(bool on) = 0;
    virtual float heroGravity() = 0;              // 0xf2fcf0(actor)
    // HeroStateJump requested by TransitionJump with jump data `d` (type 0x14); true when the host took it.
    virtual bool jump(const msm2::state::FallData& d) = 0;
};

class HostWallRun {
public:
    HostWallRun(const std::string& tuningPath, World& world, tslp::LedgeWorld& ledges);
    ~HostWallRun();
    // Mode entry: no wall run, hunter and probe reset.
    void reset();

    // HostWallHunter frame (batch A collect + input update, batch B issue), every frame before the states.
    void hunterFrame(const msm2::wallprobe::HunterInput& in, const msm2::wallprobe::HunterPose& pose);
    // HTM +0x5c8 TransitionWallRun(flags, dir, anim, minSpeed) from another state's CheckTransitions. true: the
    // wall run state was requested and OnEnter ran (then motion() and batch() this frame).
    bool start(uint32_t flags, const Vec3* dir, uint32_t anim, float minSpeed, const WallRunFrame& f, WallRunHost& h);
    // CheckTransitions 0x1422150. true: a transition was taken through `h` and OnExit 0x1422f60 ran.
    bool check(const WallRunFrame& f, WallRunHost& h);
    struct Motion {
        Vec3 disp;    // hero displacement this frame (MoverStandard_Move from the receiver)
        Vec3 facing;  // hero forward
    };
    // Motion 0x1428000 and the receiver 0x141fd10 of its message.
    Motion motion(const WallRunFrame& f, WallRunHost& h);
    // Batch 0x1423230.
    void batch(const WallRunFrame& f, WallRunHost& h);
    // HostWallProbe frame with the wall run's basis (inactive outside the wall run), then its contour searches
    // (phase 5) over f.ledgeHunter, every frame after the states.
    void probeFrame(const WallRunFrame& f);

    bool active() const;
    const msm2::WallRunMove& driver() const;
    const HostWallHunter& hunter() const;
    HostWallHunter& hunter();
    WallProbeWorld& probeWorld();
    const HostWallProbe& probe() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
