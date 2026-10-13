// MSM2's ground states on the host, all port code: HeroStateIdle (processor and HeroStateIdleLocal, state_idle.h) and
// HeroStateRun (HostRun, run.h), each entering the other through the TM requests TransitionRun 0x1103340,
// TransitionIdle 0x1103080 and PathBlockedStop 0x1103a90. RE notes: docs/re/abilities/ground-locomotion.md.
//
// Idle's frame (HeroStateIdleLocal on the state clock, falls_landings): CheckTransitions (vf20, then vf21); the graph
// advance and its AllowRunTransitionEvent (the processor's IdleEvent 0x1361df0); the processor update vf20; phase A,
// whose motion message runs the processor's vf15 (the mover move) at once; phase B (the look message). An entry runs
// the activations (vf10) and OnEnters (driver, then processor), the graph advance, phase A and phase B. The host
// does not advance the graph itself while a ground state runs.
//
// The hero moves by MoverStandard_Move on HostMover; the host steps the mover after the states. The hero graph is
// SwingAnim::heroGraph(); its data must carry the Idle classes (0xecb475a5 loop, 0xcfaf971b turn, the landing and
// stance clips). Not MSM2 here (each marked STAND-IN in ground.cpp): fidgets (0xa8e4d0 taken as true), the combat,
// leg IK and camera components, graph +0x74 / +0x48 and the forced graph update, the tracker path probe 0xf31740.
// Charged Idle, AlertedIdle and Idle/Run/roll landings use their native processors and drivers. Strafe requests decline.
// HeroStateAimModeIdle (TM +0x298, from Idle's checks, TransitionIdle with the aim set and JumpLandIdle's AimIdle slot) is
// Idle with its overrides (state_aim_mode_idle.h): its frame is the check, the graph advance, its processor batch's
// graph rate and Idle's phase B (its first driver batch builds no message).
// HeroStateMeleeLandIdle is JumpLandIdle with its overrides and HeroStateMeleeLand JumpLand with its overrides
// (state_melee_land.h), framed as those. HeroStateRoll (state_roll.h), the ground dodge roll TM +0xc8 requests, runs
// its processor and HeroStateRollLocal: CheckTransitions, the graph advance, the processor's batches (the recovery
// clip, the clip rate), the driver's (the motion message, the action message).
// HeroStateHitReact (state_hit_react_state.h), the hit reaction TransitionHitReact requests (HostGround::hitReact from
// any ground state, request() from another move's exit), and HeroStateReactRecover (state_react_recover.h), the get-up
// a knockdown's HitReact requests, run their processors and drivers in Roll's frame order: CheckTransitions, the graph
// advance, the processor batch, the driver's action and update batches.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/ability_lock.h"
#include "msm2/dropoff.h"
#include "msm2/state.h"
#include "msm2/state_hit_react_state.h"
#include "msm2/state_idle.h"
#include "msm2/state_jump_dodge_land.h"
#include "msm2/state_jump_land_idle.h"
#include "msm2/state_melee_land.h"
#include "msm2/state_roll.h"
#include "msm2/state_run.h"
#include "msm2/state_react_recover.h"
#include "msm2/state_run_request.h"
#include "msm2/state_anim_motion.h"
#include "msm2/tracker.h"
#include "tminput.h"
#include "traversal.h"

namespace msm2host {

class HostAim;
class HostMover;
class HostRun;
class SwingAnim;

// What the ground states read from the hero, the input and the HeroTransitionManager this frame.
struct GroundFrame {
    double now;       // game clock 0xc10e6e0
    float dt;
    double frameDt;   // global 0xc10e6e8
    Mat4 camera;      // 0x2985240 camera matrix
    float camTurnX, camTurnY;            // HeroCameraManager vf+0x90 / vf+0x98: the camera stick
    msm2::state::TransitionManager* tm;  // after the HTM input update 0x113d250 of this frame
    HostTmInput* input;                  // after HostTmInput::frame of this frame
    TmInputHost* inputHost;              // StickWorldDirection's hero reads
    HostAim* aim;                        // [cache+0x118] AimAngleGeneratorLocal
    msm2::tracker::Tracker* tracker;     // [cache+0x250] HeroTraversalTracker
    msm2::abilitylock::Lock* lock;        // [cache+0x60] HeroAbilityLock
    const msm2::dropoff::DropoffHunter* dropoff;  // the hero's DropoffHunter after this frame's collect
    int32_t aimType;  // HeroAimManagerLocal [cache+0x128] +0x68 after this frame's update (HostAimManager)
    // HeroMacroState [cache+0xa8] +0x78: seconds since its macro bit 0 was last set (its batch 0xf1b930 zeroes it
    // while bit 0 is set, else adds the frame's dt; 100 at construction, 0xf1b250). Run's activation starts with its
    // start clip (move_intro) only above 0.1 (0x130268b).
    float macroTime;
    // The avoid list [cache+0x2c0] (fn_1095540, every frame before the hero state): the entities within 10 m of the
    // hero (at most 64, +0x180), each with its position, velocity and distance; the host's are GTA's peds on foot.
    const msm2::state::AvoidPoint* avoid = nullptr;
    int32_t avoidCount = 0;
    // Hero::Attitude [cache+0x2a8] +0x50 after this frame's phase A (HostAttitude::mode): 1 or 2 is the combat stance, whose Idle is HeroStateAlertedIdle.
    int32_t attitude = 0;
};

// The host side: the exits out of the ground states (true when the host requested the state; the states' OnExits
// then run and frame() returns false, and the host enters it) and the graph advance.
class GroundHost {
public:
    virtual ~GroundHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    // TM +0xb0 TransitionFall 0x1103dc0(&vel, force, &request), the request with +0x98 bit 3 = sprint. Unforced it
    // falls only when -0.07 > MoverStandard +0x6dc; the host applies that.
    virtual bool fall(const Vec3& vel, bool force, bool sprint) = 0;
    // Run's vf45 0x1305920, the ground jump (port/state/ground_jump.cpp).
    virtual bool jump() = 0;
    // 0xfc6450([cache+0x208], 0.0), HeroStateAimModeIdleLocal's OnEnter: the attack picker's buffered press is dropped.
    virtual void aimTargetTick() = 0;
    // TM +0x2a8 TransitionGroundJump 0x110f620(type, flags, no direction, no data, window): Idle vf20.
    virtual bool groundJump(uint8_t type, uint32_t flags, float window) = 0;
    virtual bool landingJump(uint8_t type, uint32_t flags, const msm2::state::SwingJumpData& data, float window) = 0;
    virtual int32_t cameraMode() = 0;
    virtual void cameraLandBlend() = 0;
    virtual void cameraTargetMode(int mode, int blend) = 0; // HeroCameraManager +80/+84
    virtual bool landingFall(const Vec3& vel, const msm2::state::FallRequest& data) = 0;
    // TM +0x640 0x112b6c0: the crawl's Enter or the wall run (HostWallCrawl::groundEngage).
    virtual bool wallEngage() = 0;
    // TM +0x5c8 TransitionWallRun 0x1127070(8, 0, 0, 0.0).
    virtual bool wallRun() = 0;
    // TM +0x3e0 TransitionWebZip 0x111b670(mode, type, 0): type is the jump type of the zip press window (used
    // without mode bit 5).
    virtual bool webZip(uint32_t mode, uint32_t type) = 0;
    // TM +0x6b0 0x112d740 (PerchEnter) and +0x6b8 0x112d910(a) (BeamMove: Run 1, Idle 0).
    virtual bool perch() = 0;
    virtual bool beamMove(uint8_t a) = 0;
    // TM +0x6d0 TransitionPerch(1) 0x112e110, HeroStateJumpDodgeLand's check.
    virtual bool perchForce() = 0;
    // HeroDodgeManager_Continue 0x1089220 (JumpDodgeLand's processor OnExit).
    virtual void dodgeContinue() = 0;
    // 0xf0cb30 on the hero's DropoffHunter (JumpDodgeLand's motion).
    virtual void dropoffDirection(const Vec3& v) = 0;
    // TM +0xc8 0x11048d0(t, 0, flags): the dodge roll. A HeroStateRoll request comes back through HostGround::request.
    // flags: 0, or 0x40 from HeroStateRoll at a drop edge (the next roll's request +0x2d bit 0).
    virtual bool roll(float t, uint32_t flags) = 0;
    // TM +0xe0 TransitionJump(window, dir, 0, flags, data, null, -1.0, -1): HeroStateRoll's jump (and its air exit).
    virtual bool dodgeJump(float window, const Vec3* dir, uint32_t flags, const msm2::state::SwingJumpData* data) = 0;
    // HeroDodgeManager [cache+0x168]: Start 0x1088d40(mgr, type, 0, &dir, 1), the counter record 0x1087740 +0x88 bit 3,
    // the hint 0x108a800 and its clear 0x1085cb0 (HeroStateRoll).
    virtual void dodgeStart(int32_t type, const Vec3& dir) = 0;
    virtual bool dodgeCounterRecord(uint32_t target) = 0;
    virtual void dodgeHint(const Vec3& dir) = 0;
    virtual void dodgeHintClear() = 0;
    // The hero's DropoffHunter [cache+0xe8] +0x490 = dir, +0x49c = 1 (HeroStateRoll); 0x11396f0 clears +0x49c at the
    // next state change.
    virtual void dropoffOverride(const Vec3& dir) = 0;
    // PredictTrajectory 0x1455380 on a state's result block (HeroStateRoll's +0x110).
    virtual bool predict(msm2::predict::TrajectoryResult& r, const msm2::predict::PredictArgs& a) = 0;
    // TM vf102 0x1114d00(0): the free-run launch off the ground.
    virtual bool freeRun() = 0;
    // HeroHealth [cache+0x90] 0xee6940 (on) / 0xee5d60 (off): the immunity bit of a KnockbackLevel (HeroStateHitReact).
    virtual void immunity(uint32_t bit, bool on) = 0;
    // HeroDodgeManager [cache+0x168] 0x108a5f0 (HeroStateHitReact's OnEnter).
    virtual void dodgeReset() = 0;
    // HeroDodgeManager +0x1d98 & 0xc: TM +0xb8 0x1104390 takes the dodge roll TM +0xc8(0.2, 0, 0) then.
    virtual bool dodgeQueued() = 0;
    // SharedHeroConfig +0x9c8 React (0x107df20).
    virtual const msm2::state::HeroReactConfig& reactConfig() = 0;
    // 0x28d4560, the graph advance: after CheckTransitions and OnEnter, before the batches.
    virtual void animAdvance() = 0;
    // TM +0x170 0x1108b50(0.2): the WAM attack query and TM +0x168 on its move (Ported::meleeAttack); the melee state
    // it requested is entered after the ground state's OnExits.
    virtual bool melee() = 0;
    // HTM +0x260 TransitionWebLineFire 0x110c8a0(0, 1) (Ported's HostWebStrike): true when HeroStateWebLineFire was
    // requested; it is entered after the ground state's OnExits.
    virtual bool webLineFire() = 0;
    // HTM +0x688 TransitionWeapon 0x112d0b0(0, 0, 0) (Ported's HostWebShooter): true when HeroStateStationaryFire
    // was requested; it is entered after the ground state's OnExits.
    virtual bool weaponFire() = 0;
    // HTM 0x11396f0 at every hero state change, before the new state's OnEnter: HeroCameraManager vf34 0x1058d10's
    // target part (HostCamera::targetStateChange), which releases a traversal state's camera target (the Fall's
    // pinned point, mode 3) back to the hero.
    virtual void stateChange() = 0;
};

class HostGround {
public:
    enum class State {
        None, Idle, Run, JumpLandIdle, JumpLand, IdleChargeJump, RollLand, AimModeIdle, MeleeLand, MeleeLandIdle,
        JumpDodgeLand, Roll, HitReact, ReactRecover
    };

    // rng: the state of Xorshift128 0x307ec20 (image 0xc149df8). The stance tags come from run's tuning (gaitEnum).
    HostGround(SwingAnim& anim, HostMover& mover, HostRun& run, uint32_t (&rng)[4]);
    ~HostGround();
    // Mode entry: no ground state.
    void reset();
    // Another state's CheckTransitions (or the mode entry) requesting a ground state: TM +0x68 TransitionIdle
    // 0x1103080 and TM +0x70 TransitionRun 0x1103340 (false when they declined; f.tm and the mover's actor as at the
    // call), or RequestTransition 0x119fac0 with the state's data: HeroStateJumpLandIdle 0xb250bc0, HeroStateJumpLand
    // 0xb246af0, HeroStateRollLand 0xb248310, HeroStateMeleeLand 0xb23b6c0, HeroStateMeleeLandIdle 0xb23b7c0. The
    // requested state enters with enterRequested, after the requesting state's OnExits.
    bool requestIdle(const GroundFrame& f, const msm2::state::TransitionIdleArgs& a, GroundHost& h);
    bool requestRun(const GroundFrame& f, const msm2::state::TransitionRunArgs& a, GroundHost& h);
    bool requestAimIdle(const GroundFrame& f, uint32_t anim, GroundHost& h);  // TM +0x298 0x110f3c0(anim, 0)
    void request(const msm2::state::RunEnterData& data);  // HeroStateRun 0xb248790
    void request(const msm2::state::JumpLandIdleData& data);
    void request(const msm2::state::JumpLandData& data);
    void request(const msm2::state::AnimMotionData& data);
    void request(const msm2::state::MeleeLandData& data);
    void request(const msm2::state::MeleeLandIdleData& data);
    void request(const msm2::state::JumpDodgeLandRequest& data);  // HeroStateJumpDodgeLand 0xb2465b0 (JumpDodge vf28)
    void request(const msm2::state::RollRequest& data);           // HeroStateRoll 0xb248220 (TM +0xc8 TransitionRoll)
    void request(const msm2::state::HitReactRequest& data);       // HeroStateHitReact 0xb231600 (TransitionHitReact)
    void request(const msm2::state::ReactRecoverRequest& data);   // HeroStateReactRecover 0xb231c00
    // TransitionHitReact 0x1115bc0 from TM vf12 0x1102720 before the active ground state's CheckTransitions: its OnExits,
    // then HeroStateHitReact's entry with `data`.
    void hitReact(const GroundFrame& f, GroundHost& h, const msm2::state::HitReactRequest& data);
    // TransitionHitReact into a state outside the ground (HeroStateAirHitReact): the active state's OnExits.
    void leave(const GroundFrame& f, GroundHost& h);
    void enterRequested(const GroundFrame& f, GroundHost& h);
    // One frame of the active state. false: it was left through `h` and nothing else of it ran.
    bool frame(const GroundFrame& f, GroundHost& h);
    uint32_t macro() const;  // HeroMacroState flags written by the hosted processors

    State state() const;
    bool alertedIdle() const;  // State::Idle as HeroStateAlertedIdle (entered while the attitude was 1 or 2)
    const msm2::state::IdleProc& idleProc() const;
    const msm2::state::IdleDriver& idleDriver() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
