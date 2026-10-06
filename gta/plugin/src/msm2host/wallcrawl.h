// MSM2 wall crawl on the host, all port code (port/wallcrawl): the air entry 0x112bed0 (HTM +0x658, air
// CheckTransitions step 19) over the hero's HostWallHunter, HeroStateWallCrawlEnter (shared 0x13e0cd0.. and driver
// 0x13e2960..), Idle and Move (drivers 0x13e7e60.. / 0x13e9fc0.. and their shared halves 0x13e69e0.. /
// 0x13e8cd0..), ToJump, ToFall and ToStand (0x1400760.. / 0x13fe370.. / 0x1402360..), WallCrawlToWallRun (shared
// 0x140b630.., driver 0x140dc10..; the wall run side through WallCrawlHost) and WallRunToWallCrawl (shared
// 0x1405d50.., driver 0x14077d0..; requested by the wall run through requestFromWallRun), Corner (shared 0x13dd150..,
// driver 0x13df780..; over a roof edge it hands over to the host's ground), Perch (shared 0x13ef880.., driver
// 0x13f19f0..; after 8 s of Idle, TM +0x570 / +0x590, with WallCrawlPerchClearanceChecker 0x13f1700; its jumps through
// WallCrawlHost::perchJump / perchDrop), WallGrasp (TransitionWallGrasp 0x112c300
// from the air checks' step 22 and 0x112c7e0 from the swing's, shared 0x133fb70.., driver 0x1340f70..; it enters the
// crawl through HTM vf161
// 0x1122a00), the HTM transitions between them
// (0x1123360, 0x1123510, 0x1125ff0, 0x1126250, 0x11266f0, 0x1123280, 0x1124820), the hero's WallCornerHunter
// (HostWallCorner) over World::ray and its WallCrawlSurfaceProbe (0xf5bdf0, the bend over an edge into graph variable
// 0xa1eeb2b6). The states move the hero through the hero's MoverStandard (HostMover: Move 0x35145b0, the pose move
// 0x3514690, the teleport 0x35130e0, the up 0x3509be0, modes and flags) and switch HeroMoverManager's crawl mode
// (HostMover::crawlStart: MoveProcessorBodyWallCrawl and MoveProcessorGroundWallCrawl's surface probes). RE notes:
// docs/re/abilities/wall-crawl.md, docs/re/abilities/wall-corner.md.
//
// Frame order: CheckTransitions of the current driver; a transition taken runs the old state's OnExit pair (driver,
// then shared; assumed) and the new state's activation and OnEnter, driver then shared (recorded for Move in
// dev/wallcrawl-5: 0x13e9ff0 returns before 0x13e8d60 starts; assumed for the others); then driver batch A, the
// driver's message into the shared state, shared batch A, WallCornerHunter phases 0 and 1, the mover job
// (HostMover::step), hunter phase 2 and its ray batches, driver batch B,
// shared batch B, hunter phase 3 (the hunter's place recorded in dev/wallcorner-2; the rest assumed), the surface
// probe (not recorded; it reads the hunter's records of this frame). Frames without the crawl run the hunter, then
// the probe.
//
// The hero graph is SwingAnim::heroGraph() (advanced by the host before the states); its data must carry the crawl
// classes and the event payload types the states query (anim/graph_data.py EVENT_TYPES). Root motion over a time range
// is SwingAnim::rootMotion. The IK Move and Idle switch (0x13db050 / 0x13daa60: the chains of the hero's chain-target
// component, the IKManager's arm flags, WallCrawlCustomIKTargets) runs after each crawl frame's batches on the entity
// pose (ikMask). Not MSM2 here (each marked STAND-IN in wallcrawl.cpp): the camera, the perch's IK (0x13db1c0) and
// Corner's foot IK at the roof (batch A 0x13dd4f0: ground fit 0x325f3f0), sounds, LOD and z bias calls (no-ops),
// WallCrawlTracker (+0x50 0, +0x58 kept), the body processor's +0x160 (0), HeroMoverManager's lift channels
// (setters are no-ops, the capsule lift +0xd24 reads 0), the HeroCameraManager (driver +0x118: the host camera's matrix;
// mode and target requests dropped),
// the Enter state's capsule shape, WallRunToWallCrawl's capsule and its anim component end test 0x3673dc0 (false:
// the state ends at its clip's 0x3bff28c9 event), ToWallRun's HeroState_Move (MoverStandard_Move turning at once),
// and Corner's ground processor landed bit (a ray along world up at the
// feet). Recorded answers: TrackerReady 0xf310a0 false, TrackerQuery 0xf31e30 false,
// TrackerSteer 0xf31670 unchanged (dev/wallcrawl-4), camera hold 0x1059910 0 (47/47 calls). GTA walls have no entity
// transform (entity space is world space) and no crawl cylinders. The transitions to states the host does not run
// decline: TM +0x260, web zip, ground jump and the rest of Move's and Idle's TM slots, ToWallRun's TM +0x7a0 (0x11319b0,
// the combat choreography: no HeroCombatChoreoManager partners on the host), and WallGrasp's attacks (TM +0x1c0, +0x1f8, +0x170),
// perch (+0x260) and wall jumps (+0x2c8 0x1111fe0, +0x158 0x1108580). WallGrasp on the host: no grasp of vehicles
// (as the crawl entry; their transforms are not followed), the traversal tracker arm 0xf31110,
// the effect 0xaa3f038b, HeroMoverManager's feet and the [cache+0x140] push are no-ops. Systems the host does not
// have, so their calls are no-ops in every state: HeroTargetTrackerGame ([cache+0x140]: 0xf2b370 / 0xf2b220 offset
// its targeting origin by +0x2e60), the mover's platform component (+0x740: 0x3533ce0 re-arms or clears the
// platform link, 0x35357e0 / 0x119f190 attach; no moving platforms), look-at ([cache+0x2c8], [cache+0x2f8]).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/ik.h"
#include "msm2/mover_history.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_idle.h"
#include "msm2/state_run_request.h"
#include "msm2/wallcrawl.h"
#include "msm2/wallcrawl_entry.h"
#include "msm2/wallcrawl_grasp.h"
#include "msm2/wallcrawl_ik.h"
#include "msm2/wallcrawl_shared.h"
#include "msm2/wallcrawl_tostand.h"
#include "msm2/wallcrawl_towallrun.h"
#include "mover.h"
#include "tminput.h"
#include "wallcorner.h"
#include "wallprobe.h"

namespace msm2host {

class CameraTargetCalls;
class GtaCameraWorld;
class HostAim;
class HostCamera;
class HostShakes;
class SwingAnim;

// tools/wallcrawl_tuning.py snapshot.
struct WallCrawlTuning {
    msm2::wallcrawl::CrawlAirConfig air;   // WallRunConfig +0x1c0
    msm2::wallcrawl::CrawlConfig crawl;    // HeroTraversalConfig.WallClimbConfig
    msm2::wallcrawl::SpeedConfig speed;    // driver vf30 +0x20
    int32_t steerMode;                     // .data 0xb25ad30
    uint8_t altClip;                       // .data 0x99e8375
    int32_t speedCount;                    // [0x9e9ba70] +0xc
    uint32_t speedBefore;                  // the word before the array, read as entry -1
    uint32_t speedEnum[32];                // [[0x9e9ba70] +0x20], the first 32 of speedCount
    msm2::wallcrawl::GraspConfig grasp;    // HeroTraversalConfig.WallGraspConfig +0x80
    msm2::wallcrawl::CrawlGroundConfig ground;  // WallRunConfig +0x1a8
};
std::unique_ptr<WallCrawlTuning> loadWallCrawlTuning(const std::string& path);

// What the crawl reads from the hero, the input and the HeroTransitionManager this frame.
struct WallCrawlFrame {
    double now;               // game clock 0xc10e6e0
    float dt;
    uint32_t frame;           // frame counter 0xc10e708
    Mat4 hero;                // hero world matrix (feet origin); while the crawl is active, its pose()
    Vec3 moverVel;            // MoverStandard vf+0x80(m, &v, 1)
    Mat4 camera;              // 0x2985240 camera matrix
    msm2::state::TransitionManager* tm;  // after the HTM input update 0x113d250 of this frame
    HostTmInput* input;       // after HostTmInput::frame of this frame
    TmInputHost* inputHost;
    HostCamera* heroCamera;   // [cache+0x108] HeroCameraManager
    GtaCameraWorld* cameraWorld;      // heroCamera's world
    CameraTargetCalls* cameraTarget;  // heroCamera's target
    HostShakes* shakes;               // the camera shake manager heroCamera vf+0xc0 spawns on
    HostAim* aim;                     // [cache+0x118] AimAngleGeneratorLocal
};

// The host side: hero gravity, the ability lock and the exits out of the crawl.
class WallCrawlHost {
public:
    virtual ~WallCrawlHost() = default;
    virtual float heroGravity() = 0;  // 0xf2fcf0(actor)
    // HeroAbilityLock [cache+0x60] counted lock 1 of set 3: vf+0x50(1, 3, 0.0) on, vf+0x58(1, 3) off.
    virtual void lock(bool on) = 0;
    // ToJump's end: TM vf+0x2d0(&up). true when the host took it.
    virtual bool jump(const Vec3& up) = 0;
    // Perch's jumps, TM +0x2d8 TransitionPerchJump 0x1112620 and +0x2e0 TransitionPerchDrop 0x1112830 (&fwd, window):
    // HeroStateJump of type 0x19. true when the host took it.
    virtual bool perchJump(const Vec3& fwd, float window) = 0;
    virtual bool perchDrop(const Vec3& fwd, float window) = 0;
    // The dodge grasp's jump press (grasp request +0xa4 bit 6): TM +0x158 0x1108580(&normal, 0x23, window, 0),
    // HeroStateJumpDodge away from the wall. true when the host took it.
    virtual bool jumpDodge(const Vec3& normal, float window) = 0;
    // TM vf+0xb0 TransitionFall(&vel, force, r): ToFall's end and the swing grasp's (force 1, a request), ToWallRun's
    // (force 1, r null), the wall grasp's (0x112c300 / 0x112c7e0: force 0, r null). true when taken.
    virtual bool fall(const Vec3& vel, const msm2::state::FallRequest* r, bool force) = 0;
    // TransitionToFall's swing jump: TM vf+0x3c0(&(-0, -1, -0), jd, 0xff, 0), jd = SwingJumpData 0xf3b840 with
    // +0 0xaa782917 and +0x18 / +0x1c = gravity.
    virtual bool swingJump(float gravity) = 0;
    // The ground states when the hero stands upright on the floor: TM +0x68 TransitionIdle 0x1103080 and TM +0x70
    // TransitionRun 0x1103340 with the crawl's arguments (Idle's and Move's checks, ToStand's end, the corner's end),
    // TM +0x2a8 TransitionGroundJump 0x110f620(3, 0x22, no direction, no data, 0.2) and TM +0xc8 TransitionRoll
    // 0x11048d0(0.2, 0, 0) (the corner's end). true when the host took it.
    virtual bool idle(const msm2::state::TransitionIdleArgs& a) = 0;
    virtual bool run(const msm2::state::TransitionRunArgs& a) = 0;
    virtual bool groundJump() = 0;
    virtual bool roll() = 0;
    // Idle's and Move's TM +0x3e0 TransitionWebZip 0x111b670(flags, 0, 0): true when the host took the point launch.
    virtual bool webZip(uint32_t flags) = 0;
    // The wall run side (HostWallRun) of crawl to wall run.
    // Move's TM +0x5c8 TransitionWallRun(0x200, &dir, 0, 0.0) (0x1127070 from a crawl; it reads the corner hunter's
    // records 0xf58b20): true when it requested HeroStateWallCrawlToWallRun, with the request's wall ref, point,
    // normal and up written into *q (the rest as the ctor 0x140bef0 left it).
    virtual bool wallRunFromCrawl(const Vec3& dir, msm2::wallcorner::Hunter& corner,
                                  msm2::wallcrawl::ToWallRunRequest* q) = 0;
    // ToWallRun's end: the HeroStateWallRunMove request vf22 0x1414610 built. true when the host took it.
    virtual bool reenterWallRun(const msm2::wallrun::WallRunReentry& q) = 0;
    // ToWallRun's TM +0x5f0 TryTopMount 0x11295d0, +0x5f8 TransitionWallRunToLedge 0x1129840 and +0x630
    // TransitionAnimToWallRun 0x112b2b0 (the wall run side, HostWallRun): true when the host took it.
    virtual bool topMount(const Vec3& normal, const Vec3& dir, float speed, bool low) = 0;
    virtual bool toLedge(const Vec3& normal, const Vec3& dir) = 0;
    virtual bool animToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed, float time) = 0;
    // The ground engage's HeroStateWallRunMove request (0x112b700: the hunter's attach point, up (0, 1, 0), +0x68 and
    // +0x6b set). true when the host took it.
    virtual bool groundWallRun(const msm2::wallrun::WallRunEntryRequest& q) = 0;
    // WallGrasp's TM +0x5c8 TransitionWallRun(flags, dir, 0, 0.0): 0x101 toward the wall from the air, 0x80 without
    // a direction from the state. true when it requested HeroStateWallRunMove.
    virtual bool wallRun(uint32_t flags, const Vec3* dir) = 0;
    // WallGrasp's TM +0x2b0 TransitionLedgeGrab(flags, 0): 6 from the air, 0 from the state. true when it requested a
    // state.
    virtual bool ledgeGrab(uint32_t flags) = 0;
    // The hero's WallContourProbe ([cache+0x290], component 0xb1f48c0) and 0xf55f30(W, &point, &normal, &disp, timed).
    virtual const msm2::WallRunProbe& wallRunProbe() = 0;
    virtual void probeWall(const Vec3& normal, const Vec3& disp, bool timed) = 0;
    // The hero config 0x107dd60 (component 0xb220220): the wall run tuning's WallRunConfig.
    virtual const msm2::WallRunConfig& wallRunConfig() = 0;
    // 0xf331d0(actor, &normal, &dir, null): the traversal tracker's wall.
    virtual void trackerWallInfo(const Vec3& normal, const Vec3& dir) = 0;
    // 0x28d4560, the graph advance: after the state's CheckTransitions and OnEnter, before its batches.
    virtual void animAdvance() = 0;
};

class HostWallCrawl {
public:
    enum class State { None, Enter, Idle, Move, ToJump, ToFall, ToStand, ToWallRun, FromWallRun, Corner, Grasp, Perch };

    // hunter and probeWorld are the hero's (HostWallRun's): the crawl never resets or frames the hunter. mover is the
    // hero's: while the crawl is active its actor is the hero's pose and the crawl runs its frames. history: the
    // HeroMoverManager's mover history (ToFall's velocity). rng: the engine RNG state (.data 0xc149df8, Xorshift128
    // 0x307ec20) the host's other ports draw from.
    HostWallCrawl(const std::string& tuningPath, World& world, SwingAnim& anim, HostWallHunter& hunter,
                  WallProbeWorld& probeWorld, HostMover& mover, const msm2::mover::History& history,
                  uint32_t (&rng)[4]);
    ~HostWallCrawl();
    // Mode entry: no crawl, the mover out of crawl mode.
    void reset();
    // Air CheckTransitions step 19 (0x112bed0 with the mover velocity). true: HeroStateWallCrawlEnter was requested;
    // enterRequested() follows the air state's OnExit.
    bool airEntry(const WallCrawlFrame& f, WallCrawlHost& h);
    // Idle's, Run's and JumpLand's TM +0x640 0x112b6c0 on the ground: true when it requested the crawl's Enter
    // (enterRequested enters it) or, through `h` (groundWallRun), HeroStateWallRunMove.
    bool groundEngage(const WallCrawlFrame& f, WallCrawlHost& h);
    // Activation, OnEnter and batches of the Enter/Grasp request, after the old state's OnExit.
    void enterRequested(const WallCrawlFrame& f, WallCrawlHost& h);
    // TransitionWallGrasp 0x112c300(a, p3, p4, p5) on the hero mover's body contact: (a, 0, -0.9, 0) from the air
    // CheckTransitions step 22, (0.5, 1, 0.8, 1) from the swing kick's vf27. true when it requested a state:
    // HeroStateWallGrasp (enterRequested follows the old OnExit), or the wall run or ledge grab through `h`.
    bool airGrasp(const WallCrawlFrame& f, WallCrawlHost& h, float a, bool p3, float p4, uint8_t p5);
    // HTM vf206 0x112c7e0 from the swing's exit check on the swing collider's wall hit (vel the swing velocity, normal
    // the hit's): as airGrasp, HeroStateWallGrasp (enterRequested follows the swing's OnExit) or the wall run through
    // `h`.
    bool swingGrasp(const WallCrawlFrame& f, WallCrawlHost& h, const Vec3& vel, const Vec3& normal);
    // HTM vf207 0x112cac0, the dodges' wall grasp (maxAngle: HeroDodgeConfig DodgeIntoWallGraspMaxAngle): as airGrasp.
    bool dodgeGrasp(const WallCrawlFrame& f, WallCrawlHost& h, float maxAngle);
    // The wall run's TransitionWallCrawl (TM +0x520, 0x1123280) from TryWallCrawlTransition 0x1427930, inside the wall
    // run's CheckTransitions: true when it requested HeroStateWallRunToWallCrawl (point, normal and dir in entity
    // space). The host then runs the wall run's OnExits and enterFromWallRun.
    bool requestFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h, const Vec3& point, const Vec3& normal,
                            uint32_t entity, const Vec3& dir);
    // Activation and OnEnter of the requested HeroStateWallRunToWallCrawl (driver, then shared) and its batches, from
    // the hero as the wall run left it; frame() runs it from the next frame on and hands over to Move or Idle.
    void enterFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h);
    // One frame of the active crawl. false: the crawl was left through `h` (jump, fall, swing jump, ground, or from
    // Grasp a wall run or ledge grab; the crawl's OnExit pair ran) and nothing else of the crawl ran this frame.
    bool frame(const WallCrawlFrame& f, WallCrawlHost& h);
    // TransitionHitReact's release on a wall (HTM +0x5a0 TransitionWallCrawlToFall 0x1126250(1, 0, 0), before the
    // crawl state's CheckTransitions): true when it requested HeroStateWallCrawlToFall; hitReleaseEnter then runs the
    // crawl state's OnExits, ToFall's OnEnters and this frame's batches.
    bool hitRelease(const WallCrawlFrame& f, WallCrawlHost& h);
    void hitReleaseEnter(const WallCrawlFrame& f, WallCrawlHost& h);
    // TransitionHitReact took a reaction outside the crawl (Enter, ToJump, ToFall, ... carry no wall macro bit): the
    // crawl state's OnExits toward it.
    void leave(const WallCrawlFrame& f, WallCrawlHost& h);
    // The StateUpdateCameraCallbackEvent callback the active state registered, which HeroCameraManager::Update
    // 0x10665a0 runs before the camera target update 0x1064220.
    void cameraCallback(const WallCrawlFrame& f);
    // WallCornerHunter's frame (all four phases), then WallCrawlSurfaceProbe's, in every frame in which neither
    // airEntry nor frame returned true; those run both within the crawl's frame. MSM2 runs both every frame.
    void hunterFrame(const WallCrawlFrame& f);
    // WallCrawlTracker's frame 0xf5cff0, which HTM vf12 0x1102720 runs while the actor has one (from the first crawl
    // on), before the HTM input update 0x113d250. input after HostTmInput::frame of this frame.
    void trackerFrame(HostTmInput& input, TmInputHost& host, float dt);
    // The hero's WallCornerHunter: ToStand, the edge turn and the surface collect read it, and so does
    // TransitionWallRun (0x1127070: record +0x226 and +0x194).
    const HostWallCorner& corner() const;
    // The wall probe's basis while the crawl runs ToWallRun, phase 3 (0xf56fe0, set_wall): vf19 0x140deb0 of the
    // driver, up and rawNormal from it, then vf20 0x140bd80 of the shared state, offset 0x140c060 and timed; active
    // (assumed: the driver reads the probe's point from 1e-4 s on). Call between the states and the probe's frame.
    // false, and b untouched, in the other states.
    bool wallBasis(const WallCrawlFrame& f, WallCrawlHost& h, msm2::wallprobe::WallBasis* b);

    // The IK pass of the last crawl frame (the hero's chain targets, IKManager, WallCrawlCustomIKTargets and the IK
    // service on the entity pose): the chains stored (a bit per chain of the hero's IK rig) and per chain, in world
    // space, its end joint and the locator named by the chain as stored, the slot's target for the end joint, both
    // after the solve, and the slot's weight; the hero matrix the pose was solved on (the body fit's tilt and lift);
    // WallCrawlCustomIKTargets while the crawl has it.
    struct IkChain {
        Mat4 end, locator, target, endSolved, locatorSolved;
        float weight;
    };
    uint32_t ikMask() const;
    const IkChain& ikChain(int chain) const;
    const Mat4& ikBody() const;
    const msm2::wallcrawl::IkTargets* ikTargets() const;

    bool active() const;
    State state() const;
    const Mat4& pose() const;       // hero world matrix while active (the mover's actor)
    const msm2::wallcrawl::MoveLocal& move() const;
    uint32_t macro() const;         // HeroMacroState +0x4c bits the crawl states set (vf+0x50) and LeaveCrawl clears

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
