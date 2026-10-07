// MSM2 wall run on the host (HeroStateWallRunMoveLocal and the HeroStateWallRunMove it messages), all port code
// (port/wallrun): the entry TransitionWallRun 0x1127070 over HostWallHunter, OnEnter 0x14211e0, CheckTransitions
// 0x1422150 with the wall jump TransitionJump 0x1111680, Motion 0x1428000 with its message's receiver 0x141fd10,
// the batch 0x1423230 and OnExit 0x1422f60, over the HostWallProbe of the hero, whose ledge contour searches run
// over the LS LedgePaths (HostContourWorld) and the hero's LedgePathHunter. The wall run's jump up the wall
// (TransitionWallRunJump 0x1129240) runs HeroStateWallRunJump here too (msm2/wallrun_jumpstate.h): driver OnEnter
// 0x141afb0 and processor OnEnter 0x1419aa0, CheckTransitions 0x141b0d0 (back into the wall run through 0x1414610,
// or Fall), the batches and both OnExits. Measured frame order (dev/wallrun-dev5, dev/wallrun-dev7):
//   entry frame:  previous state's CheckTransitions -> request() [TransitionWallRun] -> its OnExit -> enter()
//                 [OnEnter] -> motion() -> batch()
//   wall run:     check() (true: left, OnExit ran) or motion() -> batch()
//   jump entry:   check() [wall run CheckTransitions, OnExit, jump OnEnters] -> motion() -> batch() of the jump
//   jump:         check() [0x141b0d0] -> motion() [batch 0x141b790: motion 0x141ba30, receiver 0x1419ce0] ->
//                 batch() [processor 0x141a8b0, vf20 0x1419f70, driver vf19 0x141b5f0, vf20]
//   landing:      check() [0x141b0d0, jump OnExits, wall run OnEnter] -> motion() -> batch() of the wall run
// The climb onto the ledge above (TransitionWallRunToLedge 0x1129840 from the wall run's CheckTransitions) runs
// HeroStateWallRunToLedge (msm2/wallrun_toledge.h) on the hero graph:
//   ToLedge entry: check() [wall run CheckTransitions, OnExit, driver OnEnter 0x14325b0, processor OnEnter
//                  0x1431470 (clip request, alignment, rate)] -> motion() -> batch()
//   ToLedge:       check() [0x1432800; true: JumpOverLedge, Fall or declined exits, both OnExits ran] -> motion()
//                  [layer 0's root motion through the hero's rows] -> batch() [update 0x1432ac0, camera event
//                  0x1432ed0 with dt]
// The stop on the wall (the wall run's top exit, request 0x1417d70) runs HeroStateWallRunIdle (msm2/wallrun_idle.h),
// in the jump's order (no recording enters it, so its frame order is not measured):
//   Idle entry:    check() [wall run CheckTransitions, OnExit, driver OnEnter 0x1417f90, processor OnEnter
//                  0x1417a10] -> motion() -> batch()
//   Idle:          check() [0x14182d0; true: Jump, Fall or declined exits; the re-entry 0x1414610 enters the wall
//                  run as the landing does] -> motion() [batch 0x1418790: motion 0x1419350, receiver 0x1417be0] ->
//                  batch() [driver 0x1418800, processor 0x1417c30 (anims on the hero graph), 0x1417d00]
// The jump up onto the wall the probe's jump hunt found (TransitionAnimToWallRun 0x112b2b0 from the wall run's
// CheckTransitions) runs HeroStateWallRunAnimToWallRun (HostWallRunAnimTo, wallrun_animto.h) in Idle's order, and
// the jump across to the wall the probe's fan A found (TransitionWallRunLeap 0x1128640) runs HeroStateWallRunLeap
// (HostWallRunLeap, wallrun_leap.h) in the same order. The turn around an outside corner (the corner hook request
// from the wall run's CheckTransitions) runs HeroStateWallRunCornerHook (HostWallRunCornerHook, wallrun_cornerhook.h)
// in ToLedge's order, and the climb over a low ledge (TryTopMount 0x11295d0, which also jumps over the ledge or
// mounts it through WallRunHost) runs HeroStateWallRunTopMount (HostWallRunTopMount, wallrun_topmount.h) in the same
// order.
// From a wall crawl (HostWallCrawl runs HeroStateWallCrawlToWallRun): requestFromCrawl() is the crawl's
// TransitionWallRun, probeBasis() / probeWall() are that state's probe calls, reenter() is its vf22.
// The hunter and the probe run every frame (hunterFrame() before the states, probeFrame() after them), and so do the
// steering assistant's (msm2/wallrun_assist.h) phase 0 collect and phase 3 issue; their queries resolve at issue time
// over World::sweep and are read on a later frame, as in MSM2. The driver, its
// OnEnter request, the receiver state, the mover and the configs come from a snapshot of MSM2 recordings
// (gta/plugin/tools/wallrun_tuning.py). The clips, their events and ranges, times and rates are the hero's anim
// graph (SwingAnim::heroGraph()), driven by the receiver's animation part 0x1420730 and the jump's clip calls.
//
// What MSM2's engine answered inside these functions on the dev/wallrun sessions is answered the same way here:
// no override volumes, lane markups, side-step records, character contacts or assist mode; the hero bytes
// +0xa0/+0xa8 1/0; the SSM byte +0xe38 0; the wall entity has no transform (the wall frame is the identity). Not
// MSM2 here (each marked STAND-IN in wallrun.cpp): the HeroMoverManager lifts the steering assistant reads (the
// host mover's capsule), the event WallRunOnEvent 0xd6f66c29 (not posted), the HeroMoverManager velocity (zero),
// the camera, sounds and the ability lock bookkeeping beyond WallRunHost::lock; in the jump the MSM2 mover attach; in ToLedge the mover attach, the
// HeroMoverManager feet, the camera hint and the probe's basis (inactive); in Idle the same and the mover's first
// bytes (the jump's base, zeros). The exits to states the host does not run (ledge, vault, anim to vaultable, wall run anim entry, corner sling, lane jumps, launch, vent, tunnel,
// swim, run, fall react, yank) decline.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "msm2/ledge.h"
#include "msm2/mover.h"
#include "msm2/mover_lift.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_idle.h"
#include "msm2/state_mount.h"
#include "msm2/state_run_request.h"
#include "msm2/wallcorner.h"
#include "msm2/wallhunter.h"
#include "msm2/wallrun.h"
#include "msm2/wallrun_cornerhook.h"
#include "msm2/wallrun_entry.h"
#include "msm2/wallrun_jump.h"
#include "msm2/wallrun_jumpstate.h"
#include "msm2/wallrun_tocrawl.h"
#include "msm2/wallrun_toledge.h"
#include "msm2/wallrun_wrjump.h"
#include "predict.h"
#include "tminput.h"
#include "wallprobe.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class CameraTargetCalls;
class CameraWorld;
class HostCamera;
class SwingAnim;
class WebRopes;

// 0x2c82a80(0xc0b28b0): MSM2's frame rate for its mode +0x2c, which is 0 (30 fps) in every recording.
constexpr float kMsm2FrameRate = 30.0f;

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
    float refreshPeriod;
    uint32_t jumpTypeId;
    alignas(16) msm2::wallrun::WallRunJumpLocal jumpDrv;
    msm2::wallrun::WallRunJumpEnterRequest jumpReq;
    alignas(16) msm2::wallrun::WallRunJumpRemote jumpProc;
    msm2::WallRunEnterRequest reentryReq;
    alignas(16) msm2::wallrun::WallRunToLedgeLocal toLedgeDrv;
    alignas(16) msm2::wallrun::WallRunToLedgeRemote toLedgeProc;
    uint32_t toLedgeTypeId;
    msm2::wallrun::WallRunCornerData cornerSling;  // HeroWallRunConfig CornerSlingData +0x140..+0x150
    // The ToLedge clip's bone 0xbc899af4 ('sync', a root joint) per clip frame: translation only.
    float syncFps;
    std::vector<Vec3> sync;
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
    HostCamera* heroCamera;   // [cache+0x108] HeroCameraManager
    CameraTargetCalls* cameraTarget;  // heroCamera's target
    CameraWorld* cameraWorld;  // heroCamera's world (its reset 0x105f0e0)
    msm2::mover::MoverStandard* mover;  // the hero's MoverStandard ([cache+0xf8]); the states write its +0x77c
    bool swinging;            // the hero's state is HeroStateSwing
    Vec3 swingAnchor;         // its Swing_WorldAttachA 0x1339490 while swinging
    WebRopes* webs;           // [cache+0x2e8] Hero::HeroRopeManager
    msm2::mover::MoverLifts* lifts;  // HeroMoverManager [cache+0xf0] +0xd18 (HostMover::lifts)
};

// The wall states' feet (0x350d190, 0x350d2f0, 0x350d030 with world 1, rate 0) on the hero's lift block.
inline void wallRunFeet(const WallRunFrame& f, const Vec3& v) { msm2::mover::WallFeet(*f.lifts, *f.mover, v); }
// HeroMoverManager 0x10ba910 then +0xd24, the capsule lift. 0x10ba910 also zeroes the settle blend +0xe98, which only
// the settle 0x10bcb40 reads; the host does not run it.
inline Vec3 wallRunManagerLift(const WallRunFrame& f) { return f.lifts->capsule; }
// 0x14156a0: HeroMoverManager vf14 0x350ada0 (msm2::mover::ResetMoverOffsets) with rate t, from the wall states'
// OnExits: the four channels' targets to zero at t. STAND-IN for its other two parts, which the host lacks: the body
// size selection vf15 0x10b9ff0 (recorded wall-state selections keep the standing size; see HostMover::liftReset) and
// the ground and turn defaults of the manager config +0x30..+0x5f (no hosted state changes those mover fields).
inline void wallRunManagerExit(const WallRunFrame& f, float t) {
    msm2::mover::MoverLifts& l = *f.lifts;
    msm2::mover::MoverStandard& m = *f.mover;
    msm2::mover::SetCapsuleLift(l, m, {0, 0, 0}, l.capsuleWorld, t, l.capsuleB1, l.capsuleCeiling);
    msm2::mover::SetLift(l.probe, m.offset, m.worldOffset, {0, 0, 0}, l.probe.world, t, l.probe.b1);
    msm2::mover::SetLift(l.lift3, m.offsetBC, m.worldBC, {0, 0, 0}, l.lift3.world, t, l.lift3.b1);
    msm2::mover::SetLift(l.lift4, m.offsetE0, m.worldE0, {0, 0, 0}, l.lift4.world, t, l.lift4.b1);
}

// 0x119e1c0 / 0x119e210: the hero mover's +0x77c 0xa0 (bit 5 stops its gravity vf22), set by the processor base
// OnEnter 0x1413870 of every wall run state and cleared by its OnExit 0x14138d0.
inline void wallRunMoverFlags(const WallRunFrame& f, bool on) {
    f.mover->flags2 = on ? f.mover->flags2 | 0xa0u : f.mover->flags2 & ~0xa0u;
}

// The host side the wall run calls back into: the traversal tracker, the ability lock and the jump out.
class WallRunHost {
public:
    virtual ~WallRunHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    virtual bool trackerF3e4() = 0;  // 0xf31010: HeroTraversalTracker +0x3e4 > 0
    // 0xf331d0: tracker +0x104 = normal, +0x110 = velDir, +0x11c = *dir (unchanged when dir is null).
    virtual void trackerWallInfo(const Vec3& normal, const Vec3& velDir, const Vec3* dir) = 0;
    virtual Vec3 trackerWallNormal() = 0;  // 0xf30780: tracker +0x104
    // OnEnter: tracker +0x104 = normal, +0x110 = velDir; returns tracker +0x3bc.
    virtual float trackerEnterWallInfo(const Vec3& normal, const Vec3& velDir) = 0;
    virtual float trackerF128() = 0;              // tracker +0x128
    virtual void trackerJumpBlend(float t) = 0;   // HTT_SetJumpBlend 0xf33280(trk, t, t)
    // HTT_SetReleaseBlend 0xf33110(trk, 1, 1), HTT_SetF3d0 0xf332d0(trk, 1), HTT_SetF3d8 0xf32890(trk, 1).
    virtual void trackerJumpExit() = 0;
    // HeroStateLedgePathBase OnEnter 0x12182b0 after its SetRef: 0xf32d30(tracker, &ref), the standing ledge.
    virtual void trackerLedge(const msm2::ledge::Entry& ref) = 0;
    // HeroAbilityLock [cache+0x60] counted lock 1 of set 3: vf10 0x33cf040(1, 3, 0) on, vf+0x58(1, 3) off.
    virtual void lock(bool on) = 0;
    // Idle's OnExit: HeroAbilityLock vf10(0x16, 2, t), lock 0x16 of set 2 for t seconds.
    virtual void timedLock(float t) = 0;
    virtual float heroGravity() = 0;              // 0xf2fcf0(actor)
    // HeroStateJump requested with jump data `d`: TransitionJump's (type 0x14) or CornerHook's (type 0x17); true
    // when the host took it.
    virtual bool jump(const msm2::state::FallData& d) = 0;
    // HeroStateFall requested by the CheckTransitions of the wall run jump and ToLedge (vel zero) or Idle (twice the
    // wall normal): HTM +0xb0 TransitionFall 0x1103dc0(tm, &vel, 1, 0); true when the host took it.
    virtual bool fall(const Vec3& vel) = 0;
    // HTM +0x400 TransitionPointLaunch 0x111cb10(tm, 0x4000, 0) from WallRunMove's and Idle's CheckTransitions;
    // true when the host took it.
    virtual bool pointLaunch(uint32_t flags) = 0;
    // HTM +0x600 TransitionJumpOverLedge 0x1129910(tm, speed, handle, t, flag, anim) from ToLedge's
    // CheckTransitions (HostOverLedge::jumpOverLedge, then AirDriver::enterOverLedge); true when the host took it.
    virtual bool jumpOverLedge(float speed, uint32_t handle, float t, bool flag, uint32_t anim) = 0;
    // HTM +0x608 TransitionWallRunTopCrest 0x1129d30(tm, &LedgeRef_Build(handle, t, flag), speed, 1) from
    // TransitionWallRunJump (HostOverLedge::topCrest, then AirDriver::enterOverLedge); true when the host took it.
    virtual bool topCrest(uint32_t handle, float t, bool flag, float speed) = 0;
    // HTM +0x520 TransitionWallCrawl 0x1123280(tm, &point, &normal, handle, &velDir) from TryWallCrawlTransition
    // 0x1427930 (HostWallCrawl::requestFromWallRun; point, normal and velDir in the wall entity's space); true when
    // the host took it. The wall run's OnExit runs, then check() returns true.
    virtual bool wallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& velDir) = 0;
    // HTM +0x300 0x1113130(tm, &d, 0, 0, 0) from TryTopMount (HostMount::mount); true when the host took it.
    virtual bool mount(const msm2::state::MountTarget& d) = 0;
    // TopMount's exits at its clip's end, in this order: HTM +0x2a8 TransitionGroundJump 0x110f620(tm, 0, 0, null,
    // null, 0.2), +0x70 TransitionRun 0x1103340, +0x68 TransitionIdle 0x1103080; WallRunMove's TryRun / TryIdle are
    // the same two requests with their own arguments (HostGround::requestRun / requestIdle). True when the host took
    // it; the wall run's OnExit runs, then the requested ground state enters.
    virtual bool groundJump() = 0;
    virtual bool run(const msm2::state::TransitionRunArgs& a) = 0;
    virtual bool idle(const msm2::state::TransitionIdleArgs& a) = 0;
};

class HostWallRun {
public:
    // anim: the hero graph (SwingAnim::heroGraph) and its clips' root tracks (SwingAnim::rootMotion).
    HostWallRun(const std::string& tuningPath, World& world, tslp::LedgeWorld& ledges, SwingAnim& anim);
    ~HostWallRun();
    // Mode entry: no wall run, hunter and probe reset.
    void reset();

    // HostWallHunter frame (batch A collect + input update, batch B issue), every frame before the states.
    void hunterFrame(const msm2::wallprobe::HunterInput& in, const msm2::wallprobe::HunterPose& pose);
    // HTM +0x5c8 TransitionWallRun(flags, dir, anim, minSpeed) from another state's CheckTransitions. true: the
    // wall run state was requested; enter() runs its OnEnter after the old state's OnExit (then motion() and batch()
    // this frame).
    bool request(uint32_t flags, const Vec3* dir, uint32_t anim, float minSpeed, const WallRunFrame& f, WallRunHost& h);
    // A side-by-side starts at the recorded entry, with only the hunter's world hit seeded for this request.
    bool requestSeeded(const WallRunStart& seed, const WallRunFrame& f, WallRunHost& h);
    void enter(const WallRunFrame& f, WallRunHost& h);
    // HTM +0x5c8 from the wall crawl's Move: TransitionWallRun(0x200, &dir, 0, 0), which asks for
    // HeroStateWallCrawlToWallRun instead of the wall run; corner is the hero's WallCornerHunter ([cache+0x298],
    // the records 0xf58b20 it reads). true: *out is that request (point, normal, wall handle and up); the wall run
    // is not entered.
    struct CrawlToWallRun {
        Vec3 point, normal;
        uint32_t handle;
        Vec3 up;
    };
    bool requestFromCrawl(const Vec3& dir, msm2::wallcorner::Hunter& corner, const WallRunFrame& f, WallRunHost& h,
                          CrawlToWallRun* out);
    // The crawl's ToWallRun TM slots (its driver's CheckTransitions 0x140dca0, with that state's normal and up): +0x5f0
    // TryTopMount 0x11295d0 (which also jumps over the ledge or mounts it through `h`), +0x5f8 TransitionWallRunToLedge
    // 0x1129840, +0x630 TransitionAnimToWallRun 0x112b2b0. true: taken; enterFromCrawl() then runs the requested
    // state's OnEnter after the crawl's OnExit (false from it: TryTopMount's request went to `h`).
    bool crawlTopMount(const Vec3& normal, const Vec3& dir, float speed, bool low, const WallRunFrame& f, WallRunHost& h);
    bool crawlToLedge(const Vec3& normal, const Vec3& dir, const WallRunFrame& f, WallRunHost& h);
    bool crawlAnimToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed, const WallRunFrame& f,
                            WallRunHost& h);
    bool enterFromCrawl(const WallRunFrame& f, WallRunHost& h);
    // vf22 0x1414610 of a state outside the wall run (the crawl's ToWallRun): its HeroStateWallRunMove request,
    // then the wall run's OnEnter, after that state's OnExit.
    void reenter(const msm2::wallrun::WallRunReentry& q, const WallRunFrame& f, WallRunHost& h);
    // The ground wall engage's request (0x112b700, built by msm2::wallcrawl::GroundWallRun): enter() runs its OnEnter
    // after the ground state's OnExit.
    void requestGround(const msm2::wallrun::WallRunEntryRequest& q, const WallRunFrame& f, WallRunHost& h);
    // TM +0x610 TransitionWallRunLedge(e, radius, height, b4) from the ledge grab's TransitionLedgeGrab (its hunter
    // entry). true: a request was taken; enterLedge() runs its OnEnter after the ledge grab's OnExit: the wall
    // run's for a WallRunMove request, else HeroStateWallRunRangedEntry's (then motion() and batch() this frame).
    bool requestLedge(const msm2::ledge::Entry& e, float radius, float height, bool b4, const WallRunFrame& f,
                      WallRunHost& h);
    void enterLedge(const WallRunFrame& f, WallRunHost& h);
    // CheckTransitions of the current state (wall run 0x1422150, jump 0x141b0d0). true: a transition out was taken
    // through `h` and the OnExits ran. The wall run's jump and the jump's landing back on the wall switch states
    // here and return false.
    bool check(const WallRunFrame& f, WallRunHost& h);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the active wall run state's
    // OnExits (HeroStateWallRunMove, its jump, idle, ToLedge or one of the entry / corner / leap / mount states).
    void leave(const WallRunFrame& f, WallRunHost& h);
    struct Motion {
        Vec3 disp;    // hero displacement this frame (MoverStandard_Move from the receiver)
        Vec3 facing;  // hero forward
    };
    // Wall run: Motion 0x1428000 and the receiver 0x141fd10 of its message. Jump: the batch 0x141b790.
    Motion motion(const WallRunFrame& f, WallRunHost& h);
    // Wall run: batch 0x1423230. Jump: the processor's prediction and vf20, the driver's vf19, vf20.
    void batch(const WallRunFrame& f, WallRunHost& h);
    // 0xf508b0([cache+0x290]) as the button prompt manager reads it: the probe's collect, then contour 1's result;
    // true with its +0x30, *pos = its point.
    bool topCrest(Vec3* pos);
    // HostWallProbe frame with the current state's basis (wall run: vel_dir, normal, disp; jump: 0x141a4a0 up,
    // -grav_dir; inactive outside both), then its contour searches (phase 5) over f.ledgeHunter, every frame after
    // the states.
    void probeFrame(const WallRunFrame& f);
    // The basis of a wall state outside the wall run (the crawl's ToWallRun) for the next probeFrame() only.
    void probeBasis(const msm2::wallprobe::WallBasis& b);
    // 0xf55f30 from a state outside the wall run: the probe's wall normal and offset, wallTime runs when timed.
    void probeWall(const Vec3& normal, const Vec3& offset, bool timed);
    // The probe as the wall states read it (WallRunProbe), current with the probe.
    const msm2::WallRunProbe& wallRunProbe();

    // In the wall run, its jump, ToLedge, AnimEntry, Idle, AnimToWallRun, Leap, CornerHook, CornerSling, TopMount or
    // RangedEntry.
    bool active() const;
    bool jumping() const;  // in HeroStateWallRunJump
    bool toLedge() const;  // in HeroStateWallRunToLedge
    bool animEntry() const;  // in HeroStateWallRunAnimEntry
    bool idle() const;     // in HeroStateWallRunIdle
    bool animToWallRun() const;  // in HeroStateWallRunAnimToWallRun
    bool leaping() const;        // in HeroStateWallRunLeap
    bool cornerHook() const;     // in HeroStateWallRunCornerHook
    bool cornerSling() const;    // in HeroStateWallRunCornerSling
    bool topMount() const;       // in HeroStateWallRunTopMount
    bool rangedEntry() const;    // in HeroStateWallRunRangedEntry
    const msm2::WallRunMove& driver() const;
    const msm2::wallrun::WallRunJumpLocal& jumpDriver() const;
    const HostWallHunter& hunter() const;
    HostWallHunter& hunter();
    WallProbeWorld& probeWorld();
    const HostWallProbe& probe() const;
    const msm2::WallRunSteeringAssistant& assistant() const;
    const WallRunTuning& tuning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
