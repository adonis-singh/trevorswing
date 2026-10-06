// MSM2 perching on the host, all port code (port/state/beam.cpp, state_beam.h): the air states' perch enter
// TransitionPerch (HTM vf218 0x112e110, +0x6d0) over the near-ledge record HostZip selects, TransitionBeamIdle
// (HTM vf219 0x112e540, +0x6d8), HeroStatePerchEnter (processor OnEnter 0x134ca10 and update 0x134d700, Local
// OnEnter / batch 0x134ea20 / OnExit and CheckTransitions 0x134e2e0), HeroStateBeamIdle (processor OnEnter
// 0x1208350 and the motion 0x12099b0 of its update 0x1209580, Local OnEnter / batches 0x1204d00 and 0x120b370 /
// OnExit and CheckTransitions 0x120a530), HeroStateBeamIdleChargeJump, BeamIdle crouched while the traversal
// tracker charges a jump (requested by BeamIdle vfa0 0x120b040 and BeamMove through 0x1204780; processor OnEnter
// 0x1209de0 and vf23 0x1209e10, CheckTransitions 0x120a0d0) and HeroStateBeamMove, the walk along the perch that
// BeamIdle's move request 0x1204860 starts (processor state_beam_move_proc.h, Local state_beam_move.h). RE notes:
// docs/re/abilities/perch.md.
//
// Frame order (assumed, as HostWallCrawl): HeroBeamCollision's results 0xf11e00 (its batch A) and the hero
// BeamPathFinder's results pass 0xf96510 (state_beam_finder.h); CheckTransitions of
// the current state; a transition taken runs the old state's Local OnExit (then BeamMove's processor OnExit; the
// other processor OnExits are not ported) and the new state's processor, then Local, OnEnter (BeamMove: the Local's
// init 0x120cdf0 and the processor's 0x120b720 first); then the processor update and the Local batches (PerchEnter:
// update, batch; BeamIdle: batch A, motion, batch B; ChargeJump: batch A, motion, vf23, batch B; BeamMove: batch A,
// processor update, batch B); then
// HeroBeamCollision's side sweeps 0xf11820 from the ref (its batch B) and the finder's update pass 0xf93640. The
// sweeps and capsule casts run at once on World and their hits answer the next frame's results (the finder's hop
// sweeps: the next 0xf93c60). BeamMove's messages reach its processor when sent (batch A's graph message: vf16
// and the mover move; vf21's: 0x120c410).
//
// The hero graph is SwingAnim::heroGraph() (advanced by the host before the states); its data must carry the perch
// classes and the event payload types the states query (0x3bff28c9, 0xfaac5e2, 0x372bbe14 with its DriverName). Not
// MSM2 here (each
// marked STAND-IN in beam.cpp): the camera's look-at layer floats and
// jump blend, the hand IK, sounds, the processor OnExits of PerchEnter / BeamIdle and vfa0 (hand pose),
// the source state bit 0x29deee0 tests (0 here), HeroBeamCollision's charge-jump arc tests 0xf11bc0 / 0xf120d0, the
// BeamIdle perch mode of [cache+0x278] (-1), the [cache+0xe8] points (none near), camera flag writes, the actor events 0xf2f3e0 / 0xf328e0, the clip
// variant variable of its clip start (not set), its driver batch 0x29ba030 and update message (stamped only), the
// entity clock (0: the phase clock is the game clock). The transitions to states the host does not run
// decline: DynamicSplineMove, the beam hop 0x12045f0, the next beam 0x1203f70, the perch-to-perch launch and the
// other TM slots. The side exits (0x1204be0 with TM vf102, TM vf104 +0x340 and vf99 +0x318) are ported and go to the
// host's free-run launch, free-run mount and ledge drop through BeamHost. LS ledges have no platform and no
// 0xae9d900 or markup 0xb1f0c00 component.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/camera_layout.h"
#include "msm2/launch_tm.h"
#include "msm2/mover.h"
#include "msm2/state.h"
#include "msm2/state_beam.h"
#include "msm2/state_beam_finder.h"
#include "msm2/state_beam_move.h"
#include "msm2/state_jump_down.h"
#include "msm2/tracker.h"
#include "tminput.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class SwingAnim;
class HostAim;
class HostShakes;

// tools/beam_tuning.py snapshot.
struct BeamTuning {
    msm2::state::BeamWalkConfig walk;    // HeroTraversalConfig.BeamWalkConfig
    msm2::state::PerchTypeIds ids;       // u32 globals 0xb237e0c, 0xb2378bc, 0xb24d1fc
    msm2::state::BeamMoveSpeeds speeds;  // the kBeam HeroSpeedConfig (0x107cb80([cache+0x80], 10))
    uint32_t chargeJumpId;               // u32 global 0xb2379bc (HeroStateBeamIdleChargeJump)
};
std::unique_ptr<BeamTuning> loadBeamTuning(const std::string& path);

// What the perch reads from the hero, the input and the HeroTransitionManager this frame.
struct BeamFrame {
    double now;       // game clock 0xc10e6e0
    float dt;
    double inputDt;   // the frame dt HostTmInput::frame took
    Mat4 hero;        // placed hero world matrix (feet origin), after the preceding mover job
    Vec3 moverVel;    // MoverStandard vf+0x80(m, &v, 0)
    float camTurnX, camTurnY;   // HeroCameraManager vf+0x90 / vf+0x98
    Mat4 cameraMatrix;          // [cache+0x108] vf+0x80
    HostAim* aim;               // [cache+0x118] AimAngleGeneratorLocal
    msm2::state::TransitionManager* tm;  // after the HTM input update 0x113d250 of this frame
    HostTmInput* input;                  // after HostTmInput::frame of this frame
    TmInputHost* inputHost;              // StickWorldDirection's hero reads
    World* world;                        // HeroBeamCollision's side sweeps, the BeamPathFinder's casts
    const msm2::ledge::Hunter* hunter;   // the hero's LedgePathHunter (list 6: the finder's hop candidates)
    float moverRadius;                   // MoverStandard +0x78, the hero capsule's radius
    msm2::tracker::Tracker* tracker;     // [cache+0x250] HeroTraversalTracker: the charge, the standing ledge
    uint8_t* moverImage;                 // MoverStandard image; the processors write +0x154 (bit 2: fixed ground)
    msm2::camera::FollowController* camera;  // HeroCameraManager +0x3a8: BeamMove's camera alignment (0x120fde0)
    HostShakes* shakes;                  // the camera shake manager HeroCameraManager vf+0xc0 spawns on
    msm2::mover::MoverWorld* moverEnv;    // same moverImage/actor; frame dt set before the states, job after them
    float stickMin;                       // global 0x99c181c, the TM side exits' stick threshold
};

// The host side: the transitions out of the perch states (true when the host took the transition and has left the
// perch state) and the ability lock.
class BeamHost {
public:
    virtual ~BeamHost() = default;
    // TransitionGroundJump tm vf+0x2a8(type, flags, dir, d, window) (0x110f620); dir and d may be null.
    virtual bool groundJump(uint8_t type, uint32_t flags, const Vec3* dir, const msm2::state::SwingJumpData* d,
                            float window) = 0;
    // TransitionJump tm vf+0xe0(window, 0, 1, 0, 0, 0, -1.0, -1).
    virtual bool jump(float window) = 0;
    // TransitionFall tm vf+0xb0(&vel, 1, 0).
    virtual bool fall(const Vec3& vel) = 0;
    // TransitionWebZip tm vf+0x3e0(flags, 0, 0): HeroStateZipToPointLaunch requested by the point launch +0x400,
    // HeroStateWebZip started, or neither.
    enum class Zip { None, Web, PointLaunch };
    virtual Zip webZip(uint32_t flags) = 0;
    // HeroAbilityLock [cache+0x60] vf+0x50(index, set, time).
    virtual void addLock(uint32_t index, uint32_t set, float time) = 0;
    // The walk-off 0x1204a40's HeroStateRun request: the hero leaves the perch on foot.
    virtual bool run(const msm2::state::BeamRunRequest& r) = 0;
    // 0x114f520 on the zip targeting [cache+0x258]: the perch gather skips the entity of handle for time seconds.
    virtual void skipPerched(uint64_t handle, float time) = 0;
    // MoverStandard_Move 0x35145b0's facing part on the hero at `hero`: `snap` (the turn argument) sets mover +0x77c
    // bit 0, the facing at once; else the spring with the mover's +0x5c8 rates turns toward `facing`. The perch states
    // never set the rates (0x3514e50 has no caller in them). Returns the hero's rotation after.
    virtual msm2::Mat3 turn(const Mat4& hero, const Vec3& facing, bool snap) = 0;
    // 0x28d4560, the graph advance: after the state's CheckTransitions and OnEnter, before its batches.
    virtual void animAdvance() = 0;
    // The side exits' TM transitions: vf102 0x1114d00(0), the free-run launch off the ground (0x1204be0's); vf100
    // TransitionJumpDownFromLedge 0x1113f00 (vf99 0x1113e10's); vf105 0x1114e70(tm, 0, 0, 0, 0, perched entity, 0)
    // (vf104 0x1114df0's; the LS perch has no markup component 0xb1f0c00).
    virtual bool groundFreeRun() = 0;
    virtual bool jumpDown(const msm2::state::JumpDownParams& p) = 0;
    virtual bool freeRunLaunch() = 0;
};

class HostBeam {
public:
    enum class State { None, PerchEnter, BeamIdle, ChargeJump, BeamMove };

    // rng: the state of Xorshift128 0x307ec20 (image 0xc149df8), which BeamIdle's fidget timer draws from.
    HostBeam(const std::string& tuningPath, tslp::LedgeWorld& ledges, SwingAnim& anim, uint32_t (&rng)[4]);
    ~HostBeam();
    // Mode entry: no perch.
    void reset();
    // The air states' TransitionPerch (HTM vf218, Fall CheckTransitions step 10) on rec, the record
    // HostZip::nearPerchTarget() selects (null: none). true: PerchEnter or BeamIdle was requested; run the old
    // state's OnExit, then requestedEntry() for its OnEnter and batches.
    bool perchRequest(const BeamFrame& f, const msm2::launch::PerchRecord* rec, bool force, BeamHost& h);
    // TransitionBeamIdle (HTM +0x6d8) on LS path entity (path index + 1) at t: true when BeamIdle was requested and
    // entered, and its batches ran this frame.
    bool idleEntry(const BeamFrame& f, uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40, BeamHost& h);
    // idleEntry in two steps, for a caller whose OnExits run between them: idleRequest is TransitionBeamIdle alone
    // (true: requested); requestedEntry then enters it and runs its batches this frame.
    bool idleRequest(const BeamFrame& f, uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40, BeamHost& h);
    void requestedEntry(const BeamFrame& f, BeamHost& h);
    // The LedgeRef on the LS point perch (perch type 4) closest to p, for a start perched there (the recorded openings
    // take off from point perches: jump type 0x1c without a charge); throws when none is within 5 m.
    msm2::ledge::Entry nearestPointPerch(Vec3 p) const;
    // One frame of the active perch state. false: the perch was left through `h` (the Local OnExit ran) and nothing
    // else of it ran this frame.
    bool frame(const BeamFrame& f, BeamHost& h);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const BeamFrame& f, BeamHost& h);

    bool active() const;
    State state() const;
    const Mat4& pose() const;   // hero world matrix while active
    Vec3 velocity() const;      // hero velocity of the last frame while active
    const msm2::ledge::Entry& ref() const;  // the perched LedgeRef while active
    const msm2::state::BeamPathFinder& finder() const;
    const msm2::state::BeamMoveLocal& moveLocal() const;  // the BeamMove Local while in BeamMove
    const msm2::state::BeamIdleProc& idleProc() const;    // the BeamIdle processor while in BeamIdle / ChargeJump
    const msm2::state::BeamIdleLocal& idleLocal() const;  // the BeamIdle Local while in BeamIdle / ChargeJump

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
