// MSM2's HeroStateRun on the host, all port code (port/state/run.cpp, run_proc.cpp, state_run.h): the RunLocal driver
// (activation vf10 0x13022e0, OnEnter vf11 0x13027c0, phase A 0x1308910, phase B 0x130a1d0, CheckTransitions vf12
// 0x1302b90, OnExit vf13 0x1302bf0) and its processor (OnEnter 0x12ff7a0, the Action message vf15 0x12ff8e0, OnExit
// 0x12ff6f0). docs/re/abilities/ground-locomotion.md "Hosting map" says where each env answer comes from.
//
// Frame order (RunLocal's update subscription 0x1307b90 on the state clock): CheckTransitions; phase A, whose Action
// message runs the processor's vf15 and the mover move at once; phase B. The host advances the graph (RunHost::
// animAdvance) after CheckTransitions and before phase A, and steps the mover after phase B.
//
// The hero graph is SwingAnim::heroGraph(); its data must carry Run's classes (start, loop, stop, turn and the gait
// set) and the event payloads the driver reads (0x372bbe14 idle events). Not MSM2 here (each marked STAND-IN in
// run.cpp): the foot effects and sounds, the drift handle and its component, the timers 0x119f570 / 0x119f540, the
// combat mode +0x888 and the message subscriptions (the host runs the handlers directly). The transitions to states
// the host does not run decline (Death, Swim, Drag, Captured, pickups and carryables, Parry, BotStruggle, yanks, the
// strafe and aim states, the other TM slots); no goto targets. The avoid list is GTA's peds on foot within 10 m
// (RunFrame::avoid); its flags +0x174 stay 0 as on MSM2's flat take.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "msm2/ability_lock.h"
#include "msm2/state.h"
#include "msm2/state_run.h"
#include "msm2/state_jump_land.h"
#include "msm2/state_melee_land.h"
#include "msm2/tracker.h"
#include "tminput.h"
#include "traversal.h"

namespace msm2host {

class HostAim;
class HostMover;
class SwingAnim;

// tools/run_tuning.py snapshot.
struct RunTuning {
    msm2::state::RunSpeedCfg speed[3];   // walk, run, sprint: SharedHeroConfig Motion.AccelItemList [0], [1], [2]
    msm2::state::RunSteerCfg steer[3];   // walk, run, sprint: Motion.TurnItemList [0], [1], [2]
    msm2::state::RunSpeedTable table;    // 0x107ca30([cache+0x80])
    msm2::state::RunMomentumCfg momentum;  // HeroTraversalConfig +0x1cc0
    float slopeRate;                     // SharedHeroConfig 0x107df40 +0xd90
    std::vector<uint32_t> gaitEnum;      // [[0x9e9ba70] +0x20]
    uint32_t gaitHash(int32_t index) const {
        // Static table9e9c6c0 has a zero preceding word9e9c6bc. Native Idle1363450 reads it for stance-1;
        // dev/ground-boundaries entries6054/7046/8258 confirm driver+174 becomes0.
        return index == -1 ? 0u : gaitEnum.at(size_t(index));
    }
    std::vector<msm2::state::RunVariant> variants;  // processor vf32 0x1301c40's container (0x1eff7d0)
    struct LandLimits { float fall, speed; };  // 0x144c000: FlavorAnim.LandData +8/+12, or the enabled override
    std::optional<LandLimits> landLimits;      // TSRN0002; legacy snapshots cannot host a landing
};
std::unique_ptr<RunTuning> loadRunTuning(const std::string& path);

// What Run reads from the hero, the input and the HeroTransitionManager this frame.
struct RunFrame {
    double now;       // game clock 0xc10e6e0
    float dt;
    double frameDt;   // global 0xc10e6e8
    Mat4 camera;      // 0x2985240 camera matrix
    msm2::state::TransitionManager* tm;  // after the HTM input update 0x113d250 of this frame
    HostTmInput* input;                  // after HostTmInput::frame of this frame
    TmInputHost* inputHost;              // StickWorldDirection's hero reads
    HostAim* aim;                        // [cache+0x118] AimAngleGeneratorLocal
    msm2::tracker::Tracker* tracker;     // [cache+0x250] HeroTraversalTracker
    msm2::abilitylock::Lock* lock;  // [cache+0x60] HeroAbilityLock
    int32_t aimType;                      // HeroAimManagerLocal [cache+0x128] +0x68 (HostAimManager)
    float macroTime;                      // HeroMacroState [cache+0xa8] +0x78 (GroundFrame::macroTime)
    const msm2::state::AvoidPoint* avoid = nullptr;  // the avoid list [cache+0x2c0] +0x178 (GroundFrame::avoid)
    int32_t avoidCount = 0;                           // +0x184
};

// The host side: Run's exits and the graph advance. An exit returns true when the host requested its state; HostRun
// then runs Run's OnExits (driver, then processor) and frame() returns false, and the host enters the state.
class RunHost {
public:
    virtual ~RunHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    // TM +0xb0 TransitionFall 0x1103dc0(&vel, force, &request), the request with +0x98 bit 3 = sprint. Unforced it
    // falls only when -0.07 > MoverStandard +0x6dc; the host applies that.
    virtual bool fall(const Vec3& vel, bool force, bool sprint) = 0;
    // Driver vf45 0x1305920, the ground jump (port/state/ground_jump.cpp).
    virtual bool jump() = 0;
    // TM +0x68 TransitionIdle 0x1103080(0, 0, 0, flag, anim, dir, blend, ...): HeroStateIdle.
    virtual bool idle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) = 0;
    virtual bool landingIdle(bool force, bool flag, uint32_t anim) = 0;
    // HeroState_RequestTransition 0x119fac0 of HeroStateMeleeLandIdle (0xb23b7c0) from MeleeLand's vf52 0x1250120.
    virtual bool meleeLandIdle(const msm2::state::MeleeLandIdleData& data) = 0;
    virtual bool run(int32_t mode) = 0;
    virtual bool landingJump(uint8_t type, uint32_t flags, const msm2::state::SwingJumpData& data, float window) = 0;
    virtual int32_t cameraMode() = 0;
    virtual void cameraLandBlend() = 0;
    // TM +0x88 0x1103a90(1, 0): Idle with anim 0xcfaf971b.
    virtual bool blockedStop() = 0;
    // TM +0x640 0x112b6c0: the crawl's Enter or the wall run (HostWallCrawl::groundEngage).
    virtual bool wallEngage() = 0;
    // TM +0x5c8 TransitionWallRun 0x1127070(8, 0, 0, 0.0).
    virtual bool wallRun() = 0;
    // TM +0x3e0 TransitionWebZip 0x111b670(mode, 0, 0).
    virtual bool webZip(uint32_t mode) = 0;
    // TM +0x6b0 0x112d740 (PerchEnter) and +0x6b8 0x112d910(1) (BeamMove).
    virtual bool perch() = 0;
    virtual bool beamMove() = 0;
    // TM vf102 0x1114d00(0): the free-run launch off the ground (a mount or a ground jump).
    virtual bool freeRun() = 0;
    // TM +0xc8 0x11048d0(t, 0, 0): the dodge roll.
    virtual bool roll(float t) = 0;
    // 0x28d4560, the graph advance: after CheckTransitions and OnEnter, before phase A.
    virtual void animAdvance() = 0;
    // TM +0x170 0x1108b50: the WAM attack (GroundHost::melee).
    virtual bool melee() = 0;
    virtual bool webLineFire() = 0;  // HTM +0x260 (GroundHost::webLineFire)
    virtual bool weaponFire() = 0;   // HTM +0x688 (GroundHost::weaponFire)
};

class HostRun {
public:
    HostRun(const std::string& tuningPath, SwingAnim& anim, HostMover& mover, uint32_t (&rng)[4]);
    ~HostRun();
    // Mode entry: no Run, no sprint momentum carried.
    void reset();
    // Activation and OnEnter of the Run a TM +0x78 request started (driver, then processor), then its phase A and B.
    void enter(const RunFrame& f, const msm2::state::RunEnterData& data, RunHost& h);
    void enterLanding(const RunFrame& f, const msm2::state::JumpLandData& data, RunHost& h);
    // HeroStateMeleeLand (state_melee_land.h): JumpLand with the driver's vf10-vf13 and vf52 and the processor's vf11
    // overridden; the rest of its frame is JumpLand's.
    void enterMeleeLanding(const RunFrame& f, const msm2::state::MeleeLandData& data, RunHost& h);
    // One frame of the active Run: CheckTransitions, then (none taken) the graph advance, phase A and phase B. false:
    // an exit through `h` was requested, Run's OnExits ran, and nothing else of Run ran this frame.
    bool frame(const RunFrame& f, RunHost& h);
    // The active state's OnExits for a transition its CheckTransitions did not take (TransitionHitReact from TM vf12).
    void leave(const RunFrame& f, RunHost& h);

    bool active() const;
    uint32_t macro() const;
    const RunTuning& tuning() const;
    const msm2::state::RunDriver& driver() const;
    const msm2::state::RunProc& proc() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
