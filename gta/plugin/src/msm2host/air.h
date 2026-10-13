// MSM2 airborne hero states in the host: one HeroStateJumpLocal / HeroStateFallLocal driver record (0x3c0; the
// OverLedge and TopCrest jumps extend it to 0x4f8, overledge.h) and processor (0x4e8), entered with the ported OnEnter (JumpOnEnter 0x12e82d0 / FallOnEnter 0x12d2db0), checked with the
// ported CheckTransitions (AirCheckTransitions 0x12e8950 / FallCheckTransitions 0x12d3260) and moved by the ported
// HeroStateJumpLocal_Motion 0x12f0380 (air motion vf41 0x12eb300; Fall: batch A 0x12d4640) and _Update 0x12f08d0.
// The swing step of CheckTransitions calls the ported TransitionSwing 0x1119d70: GTA ped -> Jump (from the ground)
// or Fall (airborne) -> Swing, as in MSM2 where no ground state calls TransitionSwing (docs/re/abilities/ground-entry.md).
//
// Each state starts from MSM2's driver and transition data at that state's first OnEnter in a recording, with its
// configs (tools/airtuning.py). What MSM2's engine answered inside these functions on the test set is answered the
// same way here (tests/host/air_survey.cpp, air_host.cpp); the anim graph is not ported, so its answers are
// stand-ins (marked STAND-IN).
//
// HeroStateAirFire (the RB web shot in the air, jump type 0x31, port/state/air_fire.cpp) is a HeroStateJump run by this driver:
// requested by TM +0x688 from the plain Jump / Fall / SwingJump checks (CheckEnv::Tm688 -> AirHooks::weaponFire), entered after
// their OnExits (enterAirFire), its CheckTransitions / vf25 / vf26 / vf27 / vf29 answered over the Jump check, its batch A (the
// target aim, the fire timer, the step row) around the Jump motion, whose vf60 slot is AirFire's. The weapon manager's side is
// AirFireWeapon (webshooter.cpp). Not MSM2's, named STAND-IN where they are: the jump kind (the plain jump's images with the
// AirFireConfig / AirFireSpeed class defaults, airFireKind), no lock-on picker, camera focus entities or combat component, no
// shot slow motion (the world time scale and the hero's own: vf60's channel test and actor scale), the Firing component's
// lifetime and firing-over test, and no HeroAirFireDataOverrideArray component.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <variant>

#include "msm2/abilities_dive.h"
#include "msm2/ability_lock.h"
#include "msm2/mover_lift.h"
#include "msm2/state_air.h"
#include "msm2/state_air_fire.h"
#include "msm2/state_air_motion.h"
#include "msm2/dodge_config.h"
#include "msm2/state_air_dodge.h"
#include "msm2/state_air_hit_react.h"
#include "msm2/state_dodge.h"
#include "msm2/state_dodge_batch.h"
#include "msm2/state_jump_dodge.h"
#include "msm2/state_jump_dodge_land.h"
#include "msm2/state_fall.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_ground_jump.h"
#include "msm2/state_weapon_fire.h"
#include "msm2/melee_transition.h"
#include "msm2/state_melee_air.h"
#include "msm2/state_landing.h"
#include "msm2/state_wall_attach_jump.h"
#include "msm2/tracker.h"
#include "msm2/tracker_fall.h"
#include "airtrick.h"
#include "dodge.h"
#include "kickcheck.h"
#include "melee_manager.h"
#include "dismount.h"
#include "fallproc.h"
#include "overledge.h"
#include "predict.h"
#include "surface.h"
#include "tminput.h"
#include "traversal.h"
#include "wam.h"

namespace msm2host {

class SwingAnim;

// MSM2 jump types (JumpLocal +0x354) used by the host.
// kJumpLaunch is the web zip's exit jump; kJumpPointLaunch is the point launch's jump 0x12df2d0(data, 0x2c); kJumpAirTrick
// is HeroStateAirTrick2Local; kJumpWall is the wall jump off a wall run (TransitionJump 0x1111680); kJumpOverLedge is
// HeroStateJumpOverLedgeLocal and HeroStateWallRunTopCrestLocal; kJumpWallAttach is the jump off a wall crawl (TM vf90
// 0x1112330), kJumpCrawlPerch the jumps off a wall crawl perch (TM vf91 0x1112620, vf92 0x1112830); kJumpMeleeAir is HeroStateMeleeAirLocal, the swing kick's windup. kJumpGround, kJumpSprint and kJumpStand are
// TransitionGroundJump's from Run (vf45 0x1305920) and Idle (vf20 0x1363bf0), kJumpPerch from HeroStateBeamIdle (vf12
// 0x120a530), kJumpParkourLaunch from HeroStateSprintMount (CheckTransitions 0x131b6a0). kJumpLedgeDown,
// kJumpLedgeStepDown and kJumpLedgeHandPlant are HeroStateJumpDismount's from TransitionJumpDownFromLedge 0x1113f00.
enum : uint32_t {
    kJumpGround = 0,
    kJumpSprint = 1,
    kJumpParkourLaunch = 2,
    kJumpStand = 3,
    kJumpOverLedge = 7,
    kJumpLedgeDown = 8,
    kJumpLedgeStepDown = 9,
    kJumpLedgeHandPlant = 0xa,
    kJumpFall = 0xb,
    kJumpHitReact = 0xe,  // HeroStateAirHitReact (TransitionHitReact 0x1115bc0)
    kJumpSwing = 0x11,
    kJumpLaunch = 0x12,
    kJumpWall = 0x14,
    kJumpCornerHook = 0x17,  // HeroStateWallRunCornerHook's jump (0x12df2d0)
    kJumpWallAttach = 0x18,
    kJumpCrawlPerch = 0x19,
    kJumpPerch = 0x1c,
    kJumpPointLaunch = 0x2c,
    kJumpAirFire = 0x31,    // HeroStateAirFire (TM +0x698 0x112d360)
    kJumpHandspring = 0x33,
    kJumpAirTrick = 0x38,
    kJumpMeleeAir = 0x39,
    kJumpDodgeGround = 0x20, // HeroStateJumpDodge from the ground (the roll's TransitionJump, DodgeType 0x1087060)
    kJumpDodgeWall = 0x21,   // HeroStateJumpDodge off a wall (TM +0x158 0x1108580 from HeroStateDodgeToWall)
    kJumpDodgePerch = 0x22,  // HeroStateJumpDodge, DodgeJumpFromPerch (TransitionJump with a kind)
    kJumpDodgeGrasp = 0x23,  // HeroStateJumpDodge off the dodge grasp (TM +0x158 0x1108580 from HeroStateWallGrasp)
    kJumpAirDodge = 0x24,    // HeroStateAirDodge, DodgeJumpFromAir (TransitionJump in the air)
    kJumpTraversalDodge = 0x2c  // HeroStateTraversalDodge (TM vf33 0x1106930)
};

// tools/airtuning.py snapshot.
struct AirTuning {
    struct Kind {
        alignas(16) uint8_t drv[0x3c0];
        alignas(16) uint8_t data[0xb0];
        uint8_t cfg39[0x7c];  // driver +0x268..+0x2e4 after the first Motion (vf39 entity config)
        uint32_t entityId;    // driver +0x35c
        msm2::state::AirCfg cfg;
        msm2::state::AirCfg2 cfg2;
        // The configs 0xf3c0d0 / 0xf3c610 give the kind's type while TM +0x7ff bit 2 or +0x801 bit 6 (an actor
        // targeting the hero within 50 m) is set: the set's override entry (setCombatOverrides); null: the same.
        const msm2::state::AirCfg* combatCfg = nullptr;
        const msm2::state::AirCfg2* combatCfg2 = nullptr;
        msm2::state::AirCfg combatCfgData;
        msm2::state::AirCfg2 combatCfg2Data;
        msm2::state::AirCfg3 cfg3;
        alignas(16) uint8_t proc[0x4e8];
    };
    // HeroStateAirFire (type 0x31): the plain jump's images with the configs of JumpConfigs.AirFireConfig / AirFireSpeed
    // (airFireKind). Not in the file: air.cpp builds it at load.
    Kind airFire;
    Kind swingJump, jump, fall, launchJump, pointLaunchJump, airTrick, wallJump, overLedge, wallAttach, meleeAir,
        sprintJump, standJump, perchJump, parkourLaunch, ledgeDown, ledgeHandPlant, ledgeStepDown, crawlPerchJump,
        handspringJump, cornerHookJump, jumpDodgeGround;
    // The dodges (testset/air_dodge): HeroStateTraversalDodgeLocal (type 0x2c, not looked up by type: kind(0x2c) is the
    // point launch's jump), HeroStateAirDodgeLocal (0x24) and HeroStateJumpDodgeLocal (0x22). jumpDodgeWall is the
    // JumpDodge off a wall (0x21, never recorded): jumpDodge's driver and processor images (the same state object),
    // its vf20 config 0xf3c0d0(actor, 0x21) = HeroDodgeConfig DodgeJumpFromWall +0x20 (setDodgeConfig); vf21 and
    // 0xf3c540 are 0x22's (both 0xf3c610's default branch, both drag profile DodgeJump). 0xf3c0d0 gives 0x23 (off the
    // wall grasp) the same DodgeJumpFromWall config: kind(0x23) is jumpDodgeWall.
    Kind traversalDodge, airDodge, jumpDodge, jumpDodgeWall;
    // HeroStateAirHitReactLocal (type 0xe): tools/airhitreact_tuning.py's airhitreact.tsahr next to the .tsair20
    // (dev/hitref-ahr). Its driver image is the HeroStateJumpLocal record; AirHitReactOnEnter writes the tail.
    Kind hitReact;
    // Fills jumpDodgeWall from jumpDodge and the hero's dodge config.
    void setDodgeConfig(const msm2::state::DodgeConfig& c);
    // HeroTraversalConfig's override entries (OverrideMode 0, the one entry of each set that has one; dev/combat-1
    // jo_cfg): the kinds' combat configs, and the ground jumps' (sprintMotionCombat ..). Checks each kind's recorded
    // standard words against the dumped standard data first.
    void setCombatOverrides();
    msm2::state::JumpMotionConfig sprintMotionCombat, parkourMotionCombat;
    msm2::state::GroundJumpSpeed sprintSpeedCombat, parkourSpeedCombat;
    float stickMin, stickDeadzone, ceilMargin, cfg1fe0;
    msm2::state::FallDiveConfig dive;
    float divePad;
    float fallCfgF10;  // 0xf3c610(actor, 0xb) +0x10
    float diveCfgF10;  // 0xf3c610(actor, 0xc) +0x10 (TransitionFall with request +0x99 bit 0)
    msm2::tracker::FallSpeedConfig fallSpeed;  // HeroTraversalConfig +0x68..+0x77
    msm2::state::JumpMotionConfig wallAttachMotion;  // 0xf3c0d0(actor, 0x18 and 0x19)
    msm2::state::JumpSpeedConfig wallAttachSpeed;    // 0xf3c610(actor, 0x18 and 0x19)
    // 0xf3c0d0 / 0xf3c610(actor, 0 and 3 / 1 / 2 / 0x1c)
    msm2::state::JumpMotionConfig standMotion, sprintMotion, parkourMotion, perchMotion;
    msm2::state::JumpMotionConfig ledgeDownMotion[3];  // 0xf3c0d0(actor, 8 / 9 / 10): ledge jump/step/hand-plant down
    msm2::state::GroundJumpSpeed standSpeed, sprintSpeed, parkourSpeed, perchSpeed;
    msm2::state::SprintMomentumConfig sprintMomentum;  // HeroTraversalConfig +0x1cc0 (SprintJumpMomentum)
    float sprintAngleMax, sprintMoveStart;              // +0x1cd0, +0x1cd4
    float diveImpactTime;  // +0x1ce0 DiveImpact.DiveImpactTime: a longer dive lands hard (FallLanding)
    msm2::state::JumpMotionConfig handspringMotion;  // 0xf3c0d0(actor, 0x33): HeroTraversalConfig +0x990
    msm2::state::GroundJumpSpeed handspringSpeed;    // 0xf3c610(actor, 0x33): +0x1b80
    alignas(16) uint8_t mover[0x690];
    // tools/airdive_tuning.py snapshot (.tad next to the .tsair20).
    struct Dive {
        msm2::abilities::SwingFailDiveData cfg;  // HeroTraversalConfig +0x7b0
        uint32_t requestType;  // .data 0xb24286c
        float exitTime;        // Air_ToDive early-transition event time (HeroStateAirDiveLocal +0x144)
    } airDive;
    const Kind& kind(uint32_t type) const;
};
std::unique_ptr<AirTuning> loadAirTuning(const std::string& path);

// The fall request HeroStateAirDiveLocal CheckTransitions 0x12bd530 builds for TM +0xb0 TransitionFall.
msm2::state::FallRequest airDiveFallRequest(const msm2::abilities::AirDiveFall& x);

class AirHooks;
class HostWam;
class AirCombatHost;

// The weapon side of HeroStateAirFire and its Local: the calls the state makes on the hero's weapon manager
// ([cache+0xd0] / [cache+0xd8], msm2/weapon_manager.h) and the WAM user. HostWebShooter implements it.
class AirFireWeapon {
public:
    virtual ~AirFireWeapon() = default;
    virtual uint32_t charges() = 0;                 // HeroWAMUser +0x11c ([[cache+0x1f0]+0x11c]): Firing starts inside the 2 s window
    virtual void ownerState(uint32_t v) = 0;        // 0x115ca20([cache+0xd0], v)
    virtual void ownerOverride(int32_t v) = 0;      // 0x115cbb0([cache+0xd0], v)
    virtual void ownerClear() = 0;                  // 0x115b440 (processor OnExit)
    virtual void managerExit() = 0;                 // 0x115d990 (Local OnExit)
    virtual bool firingOver() = 0;                  // 0x115e000([cache+0xd8])
    virtual bool firingActive() = 0;                // 0x115c720([cache+0xd0])
    // The shot's slow motion (msm2/hero_timescale.h): the melee system's air assist and the hero's time scale manager.
    virtual void slowMotion() = 0;                  // 0x10b9400([cache+0x178], 1, -1.0) (the listener)
    virtual void slowMotionEnd() = 0;               // 0x10b6c30([cache+0x178]) (Local OnExit)
    virtual bool slowMotionRunning() = 0;           // 0x1100990([cache+0xb0], 4)
    virtual float actorTimeScale() = 0;             // [actor+0x90]
    // The state's OnEnters are done: the weapon manager's own HeroWeaponStateFiring is entered (the same frame in MSM2).
    virtual void entered() = 0;
};

// The state HTM +0x168 0x1108c30 requested for a WAM move (TM +0x170's query, or an anim transition window's combat
// query): HeroStateMeleeAir with its data, or HeroStateMeleeTweakSync (the swing kick) with its melee data.
struct MeleeRequest {
    bool air = false;
    bool synced = false;  // HeroStateMeleeSynced (HostMeleeSynced); neither: the swing kick's HeroStateMeleeTweakSync
    bool intoCollision = false;  // with synced: HeroStateMeleeIntoCollision on the same host (intoData; data is its base part)
    msm2::state::MeleeIntoCollisionData intoData{};
    msm2::state::MeleeAirData airData{};
    msm2::state::MeleeData data{};
    uint32_t move = 0;  // the move handle (data +0x9c / +0x2f)
};
class HostAim;
class HostHunter;
class HostStickLock;

// What the host knows each airborne frame.
struct AirFrame {
    double now;  // host clock, seconds
    float dt;
    double inputDt;  // f64 0xc10e700 (Traversal::step)
    Mat4 xf;          // actor transform, origin at the feet
    Vec3 vel;         // ped velocity
    Mat4 camera;      // HeroCameraManager vf16 matrix
    Vec3 camForward;  // horizontal, unit
    Vec3 stickDir;    // StickWorldDirection 0x144e060: world direction of the left stick, zero inside the dead zone
    float stickMag;   // its magnitude
    float stick;      // InputQueryByHash 0x144da50: left stick magnitude
    float trigger;    // RT
    bool jumpHeld;    // A
    uint8_t* mover;        // MoverStandard image; the fall processor writes its flags (+0x154, +0x77c)
    float terminal;        // HeroTraversalTracker +0x154 (0xf34660)
    msm2::tracker::Tracker* tracker;          // the same tracker: JumpState 0xf2fcd0, FallMomentum 0xf2d8d0
    msm2::tracker::TrackerHost* trackerHost;
    const msm2::tracker::MomentumConfig* momentum;  // HeroSwingConfig +0xc00
    uint32_t speedStacks;  // HeroWebZipManager 0x1161fd0: re-zip count
    bool tmAe0;            // HTM +0xae0 != 0 (air driver vf36 zip flag 0x8000)
    const msm2::abilitylock::Lock* lock;  // HeroAbilityLock [cache+0x60]
    HostTmInput* input;                   // HeroButtonCache [TM+0x60] and the input clock
    World* world;                         // the landing predictor's sweeps and rays
    msm2::camera::CameraTargetBlender* blender;  // the camera actor's blender (air trick lead)
    const uint8_t* swingCfg;              // HeroSwingConfig, 0x10a0 bytes
    const HostStickLock* stickLock;       // the hero's HeroInputWorldLockToAngle (HostZip::stickLock)
    HostSurfaces* platform;               // the mover's rider (0x35139d0: MoverStandard +0x740)
    CameraTargetCalls* camTarget;         // the hero camera target (state OnEnter calls)
    msm2::webline::StateLineCalls* lines;  // the state web line calls on the hero's rope manager [cache+0x2e8]
    HostAim* aim;                          // [cache+0x118] AimAngleGeneratorLocal
    TmInputHost* inputHost;                // the aim update's stick
    HostDodge* dodge = nullptr;           // HeroDodgeManager [cache+0x168] and the dodge transitions
    msm2::zip::WebZipManager* zipManager = nullptr;
    uint32_t frame = 0;  // frame counter 0xc10e708
    msm2::mover::MoverLifts* lifts = nullptr;  // HeroMoverManager [cache+0xf0] +0xd18 (HostMover::lifts)
    int32_t aimType = 0;  // HeroAimManagerLocal [cache+0x128] +0x68 (HostAimManager)
    HostHunter* hunter = nullptr;  // SwingPointHunter [cache+0x280] (the traversal dodge's velocity override)
    AirHooks* hooks = nullptr;  // the swing side (exits outside check() reach the targeting through it)
    uint8_t* camMgr = nullptr;  // HeroCameraManager bytes (the hint +0x14c..+0x158 the traversal dodge writes)
    float swingCfgEc8 = 0;      // HeroSwingConfig +0xec8 (the traversal dodge's tracker speed limit)
};

// HostDodge's view of the hero this frame from an air frame; jumpBase / dodgeToWall: the current state's class.
HostDodge::Frame dodgeFrame(const AirFrame& f, msm2::state::TransitionManager& tm, bool jumpBase, bool dodgeToWall,
                            float heroGravity, float stickMin);

// What the swing side provides to the checks.
class AirHooks {
public:
    virtual ~AirHooks() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    virtual bool hunterPoint() = 0;         // SwingPointHunter has an attach point this frame
    virtual void startSwing(const msm2::state::SwingStartData& d) = 0;  // HeroStateSwing requested with that point
    virtual bool grounded() = 0;            // HeroStateJumpLocal vf26: landing detected
    virtual float groundHeight() = 0;       // MoverStandard +0x440: height of the hero above the ground
    // Air driver vf36 0x12eab40: TM_TransitionWebZip(flags, jump type): HeroStateZipToPointLaunch requested by
    // its point launch +0x400, or HeroStateWebZip started.
    enum class WebZipResult { None, Zip, PointLaunch };
    virtual WebZipResult webZip(uint32_t flags, uint32_t type) = 0;
    // HTM +0x468 TransitionWingsuitGlide(flags, 0, arg, anim); true when the glide was requested.
    virtual bool wingsuitGlide(uint32_t flags, const float* arg, uint32_t anim) = 0;
    // HTM +0x400 TM_TransitionPointLaunch(flags, 0); true when HeroStateZipToPointLaunch was requested.
    virtual bool pointLaunch(uint32_t flags) = 0;
    // HTM +0x408 vf129(0) (HostZip::crest): which transition it requested.
    enum class Crest { None, LedgeCrest, PointLaunch, Sling };
    virtual Crest ledgeCrest() = 0;
    // HTM +0x5c8 TransitionWallRun(flags, 0, 0, 0.0f); true when HeroStateWallRunMove was requested.
    virtual bool wallRun(uint32_t flags) = 0;
    // HTM +0x658 0x112bed0(&vel), the wall crawl air entry; true when HeroStateWallCrawlEnter was entered.
    virtual bool wallCrawl(const Vec3& vel) = 0;
    // HTM +0x668 TransitionWallGrasp 0x112c300(a, 0, -0.9, 0): the state it requested (HeroStateWallGrasp entered,
    // HeroStateWallRunMove, or a ledge grab's state).
    enum class GraspResult { None, Grasp, WallRun, LedgeGrab };
    virtual GraspResult wallGrasp(float a) = 0;
    // HTM +0x308 TransitionFreeRun 0x1112f90(0, &fwd, 0.785398, 1, apex); true when HeroStateSprintMount was
    // requested.
    virtual bool freeRun(const Vec3& fwd, bool apex) = 0;
    // HTM +0x6d0 TransitionPerch(force) (1 from the landing vf28); true when HeroStatePerchEnter or HeroStateBeamIdle
    // was entered.
    virtual bool perch(bool force) = 0;
    // HeroCameraManager 0x105fce0(cm, &h, 0, d): override slot 0's TargetSettle (the landing's 0x1062590).
    virtual void cameraSettle(const msm2::camera::CameraSettleDesc& d) = 0;
    // HTM +0x2b0 TransitionLedgeGrab 0x1110150(flags, actor); true when it requested HeroStateScaledAnimToLedge or the
    // mount it calls requested HeroStateSprintMount.
    virtual bool ledgeGrab(uint32_t flags) = 0;
    // HTM +0x260 TransitionWebLineFire 0x110c8a0(0, 1) (HostWebStrike): true when HeroStateWebLineFire was requested.
    virtual bool webLineFire() = 0;
    // HTM +0x170 0x1108b50: the WAM attack query (HostWam) and HTM +0x168 0x1108c30 on its move; true when that
    // requested HeroStateMeleeAir or HeroStateMeleeTweakSync (meleeRequest()).
    virtual bool meleeAttack() = 0;
    // HTM +0x168 0x1108c30 on an anim transition window's combat query buffer.
    virtual bool meleeTransition(const msm2::state::WamAttack& q) = 0;
    virtual const MeleeRequest& meleeRequest() = 0;
    virtual HostWam& wam() = 0;  // the hero's WAM components
    virtual MeleeGuests* meleeGuests() = 0;  // the GTA peds' reactions (HostEnemies): the guests of HeroStateMeleeAir's manager
    // The hero's air combat helper [cache+0x228] and the AirCombatMotion components (air_combat_host.h); null: none (the offline tests that build no hero).
    virtual AirCombatHost* airCombat() { return nullptr; }
    // HeroStateMeleeAirLocal's anim transition windows (0x11a0420 on the ground, 0x119fb80 in the air), its vf28 TM
    // +0x68 TransitionIdle(0, 0, 0, 0, -1, null, 1, ...) and TM +0x2a8(0, 4, 0, 0, 0.2): the requests the kick's
    // CheckTransitions makes too (Ported's KickHost), entered after the air driver's exit (Result::MeleeExit).
    virtual bool meleeWindow(bool ground, const KickCheckFrame& f, const msm2::state::TransitionWindow& w, uint32_t mask,
                             const msm2::state::AnimTransitionRequest& q) = 0;
    virtual bool meleeIdle() = 0;
    virtual bool meleeGroundJump() = 0;
    // The requested state's driver class for the air driver's OnExit (swing and web zip matter to it; 0 the others).
    virtual uint32_t meleeExitClass() = 0;
    // HTM +0xd0 TransitionDodgeToWall 0x11050c0 (the dodges' vf12): true when HeroStateDodgeToWall was requested.
    virtual bool dodgeToWall() = 0;
    // HTM +0x678 0x112cac0, the dodges' wall grasp (their vf33): the state it requested.
    virtual GraspResult dodgeWallGrasp() = 0;
    // The dodge drivers' +0x10 batches: the targeting's dodge-to-wall probe config, +0x1503e set (HostZip).
    virtual void dodgeWallArm(const msm2::state::DodgeWallConfig& c) = 0;
    virtual void dodgeWallClear() = 0;  // targeting +0x1503e = 0 (AirDodge OnExit's [cache+0x258])
    // HeroStateAirHitReactLocal's vf12: TM +0xc8 0x11048d0(window, 0, flags) in the air (HostDodge::roll): the dodge
    // state it requested.
    virtual std::optional<DodgeStateRequest> airRoll(float window, uint32_t flags) = 0;
    // TM vf208 +0x680 TransitionWallFlop 0x112cdc0(handle, c6): true when HeroStateWallFlop was requested.
    virtual bool wallFlop(uint32_t handle, float c6) = 0;
    virtual const msm2::state::HeroReactConfig& reactConfig() = 0;  // SharedHeroConfig +0x9c8 React (0x107df20)
    // 0x10bb290([cache+0xf0], 0x107c610([cache+0x80], mode)): HeroMoverManager +0xe9f = 1 and +0xe48 = the mode's
    // body size, which the per-frame body-size selection vf15 0x10b9ff0 applies; 0x10ba890 clears +0xe9f.
    virtual void bodySize(uint32_t mode) = 0;
    virtual void bodySizeClear() = 0;
    // HTM +0x688 TransitionWeapon(flags, 0, 0) from a Jump-family state's CheckTransitions (HostWebShooter::transitionAir):
    // true when it requested HeroStateAirFire, whose data is airFireRequest().
    virtual bool weaponFire(uint32_t flags) = 0;
    virtual const msm2::state::AirFireData& airFireRequest() = 0;
    virtual AirFireWeapon& airFireWeapon() = 0;
};

// Objects outside the driver that the OnEnters write. Air time 0xb24710c and facing blend 0xb247134 live in
// AirMotionGlobals.
struct AirEnterObjects {
    Vec3 carry{};  // 0xb247100
    uint32_t weapon744 = 0;
    msm2::state::WeaponD8Bytes d8{};
    uint8_t shakerF7c = 0;
    uint8_t cameraCd8 = 0;  // HeroCameraManager +0xcd8 (air trick)
};

// vf41's engine services as the host answers them. Virtual so tests/host/air_host.cpp can answer the inputs the
// host gets from GTA (stick, camera, mover) and the anim from a recording.
class HostAirMotionEnv : public msm2::state::AirMotionEnv {
public:
    enum class Processor { Jump, Fall, MeleeAir, AirDodge, JumpDodge };
    HostAirMotionEnv(const AirTuning& t, const AirTuning::Kind& k, const AirFrame& f, const msm2::state::TransitionManager& tm,
                     uint8_t* proc, double enterTime, SwingAnim& anim, Processor processor = Processor::Jump)
        : t_(t), k_(k), f_(f), tm_(tm), proc_(proc), enterTime_(enterTime), processor_(processor), anim_(anim) {}

    Vec3 res{}, facing{};  // message 0xcb86ef8f (displacement this frame) and 0xb37847ee
    uint8_t turn = 0;      // message 0x7a248ff0: MoverStandard_Move's turn (the facing at once)
    float rateScale = 1.0f;  // message 0x71e819a6: HeroStateFall vf41's x

    void Enter(uint32_t) override {}
    void Leave(uint32_t, const void*, uint32_t) override {}
    const msm2::state::AirMotionMover& Mover() override;
    // Driver vf20 / vf21: 0xf3c0d0 / 0xf3c610 answer the set's override entry while TM +0x7ff bit 2 or +0x801 bit 6.
    const msm2::state::AirCfg& Cfg() override { return combat() && k_.combatCfg ? *k_.combatCfg : k_.cfg; }
    const msm2::state::AirCfg2& Cfg2() override { return combat() && k_.combatCfg2 ? *k_.combatCfg2 : k_.cfg2; }
    bool combat() const {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(&tm_);
        return ((b[0x7ff] >> 2) & 1) || ((b[0x801] >> 6) & 1);
    }
    float TimeInState() override { return static_cast<float>(f_.now - enterTime_); }
    msm2::state::RootMotion Root() override;
    float StickInput() override { return f_.stick; }
    bool StickBlocked() override { return (tm_.f7c0 >> 4) & 1; }
    float AnimDuration() override;
    float AnimTime() override;
    msm2::Quat AnimRot(float t0, float t1) override;
    Vec3 StickWorldDir(float) override { return f_.stickDir; }
    Mat4 CameraMatrix() override { return f_.camera; }
    Vec3 StickTurn(const Vec3& dir, const Mat4& cam) override;
    void StickOverride(Vec3* dir) override;  // 0x145e9d0
    void Track(const Vec3&, Vec3*, float*) override {}  // 0xf31190: unchanged outside MSM2's traversal volumes
    void CameraAirVel(const Vec3&) override {}
    uint64_t Platform() override { return reinterpret_cast<uint64_t>(f_.platform->platform()); }
    uint64_t PlatformRef() override { return reinterpret_cast<uint64_t>(f_.platform->groundEntity(mover())); }
    uint64_t PlatformBody(uint64_t p) override {
        return reinterpret_cast<uint64_t>(f_.platform->Surface(reinterpret_cast<const void*>(p)));
    }
    void PlatformUpdate() override { f_.platform->step(mover()); }  // 0x3512df0: vf25's rider step
    Vec3 PlatformVel(uint64_t body) override {
        return msm2::surface::Velocity(*reinterpret_cast<const msm2::surface::MovingSurface*>(body));
    }
    bool HasTarget367(uint32_t) override { return true; }
    void Target367(Vec3*) override {}  // STAND-IN: fall assist component 0xf14c70 (moves res on 3 test-set frames)
    bool TrackerGravityOn() override;
    float TrackerGravity() override;
    void FacingUpdate(const Vec3&, Vec3*, bool) override {}  // 0xf31e30: unchanged outside MSM2's traversal volumes
    bool FacingOverride() override { return false; }
    void MsgSet(uint32_t key, const void* v, uint32_t size) override;
    void MsgSend() override;
    Vec3 MoverDisp() override;
    msm2::Quat PlatformRot() override { return f_.platform->yaw(); }
    bool JumpButton() override { return f_.jumpHeld; }
    const msm2::state::AirCfg3& Cfg3(const msm2::state::AirCfg&) override { return k_.cfg3; }
    float TrackerSpeedScale() override { return f_.tracker->aero; }  // 0xf2f5e0: +0x398
    bool TmAssist() override;
    uint32_t SpeedStacks() override { return f_.speedStacks; }
    void Touch107ddd0() override {}
    bool TypeKeepsDir(uint32_t) override { return false; }
    bool HasEnvironment() override { return true; }
    Vec3 EnvVel(const Vec3&, const Vec3&) override { return {0, 0, 0}; }  // 0x145d7f0: zero on every test-set call
    Vec3 EnvDisp(const Vec3&, const Vec3& d) override { return d; }  // 0x145e2e0: PlanarTraversalDeflectorVolume, none in Los Santos
    uint32_t MoverMode() override { return 2; }  // STAND-IN: MoverStandard vf18 (2 on most Fall calls)
    const msm2::state::AirMotionProc& Proc() override {
        return *reinterpret_cast<const msm2::state::AirMotionProc*>(proc_);
    }
    float TraversalCfg1fe0() override { return t_.cfg1fe0; }
    const msm2::state::AirEntity* Entity() override { return nullptr; }  // STAND-IN: no anim entity
    bool TrackerFacingOn() override { return false; }
    Vec3 TrackerFacing() override;
    bool TmNoCeiling() override { return false; }
    float Terminal() override { return f_.terminal; }
    bool HasVertical(uint32_t handle) override;
    bool Vertical(float, float, float, float*) override;
    float TmTurnScale() override;

protected:
    const msm2::mover::MoverStandard& mover() const {
        return *reinterpret_cast<const msm2::mover::MoverStandard*>(f_.mover);
    }

    uint32_t vertical_ = 0;  // the AirCombatMotion handle HasVertical last found (the fall driver's +0x3bc)
    const AirTuning& t_;
    const AirTuning::Kind& k_;
    const AirFrame& f_;
    const msm2::state::TransitionManager& tm_;
    uint8_t* proc_;
    double enterTime_;
    float messageGravity_ = 0.0f;
    uint8_t messageFields_ = 0;
    Processor processor_;
    SwingAnim& anim_;
};

// The landing state the driver's vf28 (FallLanding 0x12d3d70 / JumpLanding 0x12ea100 / HeroStateJumpDodgeLocal
// 0x12e34a0) requested: HeroStateRollLand (HeroStateAnimMotion data), HeroStateJumpLand, HeroStateJumpLandIdle or
// HeroStateJumpDodgeLand, and the actor matrix FallLanding set (JumpLandIdle's turn to the driver's velocity).
struct LandRequest {
    std::variant<msm2::state::AnimMotionData, msm2::state::JumpLandData, msm2::state::JumpLandIdleData,
                 msm2::state::JumpDodgeLandRequest, msm2::state::ReactRecoverRequest>
        data;
    std::optional<Mat4> transform;
};

class AirDriver {
public:
    enum class Result {
        None, Swing, Land, Zip, Glide, PointLaunch, LedgeCrest, WallRun, WallCrawl, Perch, SwingKick, SprintMount,
        LedgeGrab, DodgeToWall, MeleeExit, MeleeSynced, WallFlop, WebStrike
    };
    // The dodge state the driver runs: HeroStateTraversalDodge, HeroStateAirDodge or HeroStateJumpDodge.
    enum class Dodge : uint8_t { None, Traversal, Air, Jump };
    // The processor's motion message handler vf15 0x12dc5e0: vf41's facing spring rates, then MoverStandard_Move
    // with the driver's displacement, facing and turn.
    struct Motion {
        Vec3 disp;    // displacement this frame
        Vec3 facing;
        bool turn;
        Vec3 rates;   // MoverStandard +0x5c8
    };

    // animVars: the anim variable table [[0x9e9ba70]+0x20]+0x88 (64 entries).
    AirDriver(const AirTuning& t, float heroGravity, const msm2::state::FallMomentumConfig& momentum,
              const TrickTuning& trick, TrickAnim& trickAnim, SwingAnim& anim, const uint32_t* animVars);

    // HeroStateSwingJump from TransitionSwingJump's request (the release frame).
    void enterSwingJump(const msm2::state::SwingJumpRequest& r, const AirFrame& f);
    // The recorded jump data of jump type `type`, for callers that build their own HeroStateJump request.
    msm2::state::FallData jumpTemplate(uint32_t type) const;
    // HeroStateJump OnEnter with jump data `d` of jump type `type`.
    void enterJumpData(uint32_t type, const msm2::state::FallData& d, const AirFrame& f);
    // The dodge state of a TM transition's request (dodge.h): its driver and processor OnEnters.
    void enterDodge(const DodgeStateRequest& request, const AirFrame& f);
    // HeroStateAirHitReact from TransitionHitReact's request (after the current state's OnExits): driver OnEnter
    // 0x12c0fb0 around HeroStateJumpLocal_OnEnter, processor OnEnter 0x12c0630 around HeroStateJump_OnEnter.
    void enterHitReact(const msm2::state::AirHitReactBytes& request, const AirFrame& f);
    // HeroStateJumpOverLedge / HeroStateWallRunTopCrest from `ol`'s last request: JumpOnEnter, then the OverLedge
    // OnEnter tail (TopCrest: and its own). camMgr: the HeroCameraManager bytes, kept until the state is left.
    void enterOverLedge(const HostOverLedge& ol, const AirFrame& f, msm2::ledge::RefLookup& ledges, HostCamera& camera,
                        uint8_t* camMgr);
    // HeroStateJumpDismount from TransitionJumpDownFromLedge's request `req` (dismount.h). lock: HeroAbilityLock
    // [cache+0x60], whose locks 0x1f and 0x1c the state holds until it is left.
    void enterDismount(const msm2::state::FallData& req, const AirFrame& f, msm2::abilitylock::Lock& lock);
    // TransitionFall 0x1103dc0 with velocity f.vel and request `req` (null: the default request), forced, then
    // HeroStateFallLocal OnEnter.
    void enterFall(const AirFrame& f, const msm2::state::FallRequest* req);
    // Whether TransitionFall 0x1103dc0(&f.vel, force, req) is taken: forced, or the mover's ground gap (+0x6dc) below
    // -0.07. Past that gate force has no effect, so enterFall (forced) then enters the same Fall.
    bool fallTaken(const AirFrame& f, const msm2::state::FallRequest* req, bool force);
    // HTM +0x3b8 TransitionSwing(0) from a state outside the driver (the glide); true when the swing was requested
    // (AirHooks::startSwing ran).
    bool transitionSwing(const AirFrame& f, AirHooks& hooks);
    // TM +0xe0 TransitionJump(window, null, 0, flags, &d, null, -1, -1) and HTM +0x3b8 TransitionSwing(&r) as this
    // driver's CheckTransitions answers them, from a state outside the driver (the swing kick's air window 0x119fb80):
    // the dodge or swing requested, entered after that state's OnExit (enterDodge, AirHooks::startSwing).
    std::optional<DodgeStateRequest> transitionJump(const AirFrame& f, AirHooks& hooks, float window, uint32_t flags,
                                                    const msm2::state::SwingJumpData& d);
    std::optional<msm2::state::SwingStartData> transitionSwing(const AirFrame& f, AirHooks& hooks,
                                                               const msm2::state::SwingRequest& r);
    // HeroStateMeleeAir on AirHooks::meleeRequest(): OnEnter 0x12444a0 around HeroStateJumpLocal_OnEnter, the
    // processor's OnEnter 0x1242f30 with the melee manager's move start (HostWam::start).
    void enterWindup(const AirFrame& f, AirHooks& hooks);
    void meleeFace(const AirFrame& f, bool force);  // 0x1246ca0
    // HeroStateAirFire from AirHooks::airFireRequest(): the Local's vf10 and OnEnter 0x1221690 (around HeroStateJumpLocal's), the
    // processor's OnEnter 0x1221130 (around HeroStateJump_OnEnter), then the weapon's Firing entry (AirFireWeapon::entered).
    void enterAirFire(const AirFrame& f, AirHooks& hooks);
    // The WeaponFiredEvent (WeaponBase vf95): the Local's listener 0x1222150.
    void airFireEvent(AirFireWeapon& weapon);
    bool airFire() const { return airFire_; }
    // TM +0x170 or a window's TM +0x168 took a WAM move in a jump state: HeroStateMeleeAir (enterWindup), the swing
    // kick (Result::SwingKick) or HeroStateMeleeSynced (Result::MeleeSynced), the driver left.
    Result meleeTaken(const AirFrame& f, AirHooks& hooks);
    // A transition TM vf12 took before the state's CheckTransitions (TransitionHitReact 0x1115bc0) into a state
    // outside the driver with driver ClassInfo `driverClass`: the jump driver's OnExit, then the processor's.
    void leaveFor(uint32_t driverClass, const AirFrame& f);
    // A state change the driver does not see (swing, zip, launch pull): TransitionManager +0xa0.
    void stateChanged(double now);
    // Resets the TransitionManager (host mode entry).
    void reset();
    // Jump and Fall: CheckTransitions; the swing-fail dive HeroStateAirDive (entered from vf34) runs inside the
    // driver until its fall transition, the air trick HeroStateAirTrick2 (entered from vf32) until it leaves.
    Result check(const AirFrame& f, AirHooks& hooks);
    // Motion (Fall: batch A) and Update of this frame; the AirDive motion batch 0x12bd6e0 while diving.
    Motion motion(const AirFrame& f, AirHooks& hooks);
    // HTM batch update 0x113cf10 after the states of the frame. airborne: the hero is in a state this driver runs.
    void tmUpdate(float dt, uint32_t frame, uint8_t mover716, bool airborne);
    // The jump states' camera callback 0x12ec730 (jump_camera.h), from HeroCameraManager::Update before the camera
    // target update. hero: the actor's position; mover: the MoverStandard image.
    void cameraCallback(float dt, const Vec3& hero, const uint8_t* mover, CameraTargetCalls& target);
    bool diving() const { return diving_; }
    bool tricking() const { return tricking_; }
    bool overLedge() const { return overLedge_; }
    bool dismount() const { return dismountLock_ != nullptr; }
    bool windup() const { return windup_; }
    bool driverLive() const { return driverLive_; }  // a Jump-derived driver is entered and not exited (the air combat components' owner)
    // HeroStateMeleeAir with targets (its processor's SyncedAnimManagerGame, melee_manager.h): the synced attack its guests follow (as
    // HostMeleeSynced::enemy), its guest peds, and the move's hit on a ped as the melee manager delivered it (the driver's handler 0x1246980).
    EnemyHero meleeEnemy(const AirFrame& f) const;
    std::vector<int> meleeGuests() const { return windup_ && meleeMgr_.live() ? meleeGuestPeds_ : std::vector<int>{}; }
    void meleeHit(const AirFrame& f, int ped);
    // The move's start packets once its clip reaches the first impact: GTA's damage of them (World::hitPed), as HostMeleeSynced's.
    // Right before the hero's graph advances by dt: the rate controller's frame (system 0x3b6d10), then the manager's (MeleeManager::preAdvance), MSM2's order.
    void meleePreAdvance(HostWam& wam, float dt);
    std::vector<WamHit> meleeHitsDue(float dt);  // dt: the frame's step (the fire's lead, wam.h ImpactFireLead)
    float ceilMargin() const { return t_.ceilMargin; }  // .data 0x99e81d0
    bool dodging() const { return dodge_ != Dodge::None; }
    bool hitReacting() const { return hitReact_; }
    Dodge dodge() const { return dodge_; }

    uint32_t type() const { return drv().type; }
    float vy() const { return drv().vy; }
    // The driver as a component other states query (it keeps its fields after the state is left).
    double enterTime() const { return drv().enterTime; }
    const uint8_t* image() const { return drv_; }
    // The hero's HeroTransitionManager, shared with the swing state.
    msm2::state::TransitionManager& tm() { return tm_; }
    bool fall() const { return fall_; }
    // Processor vf28 0x12dce10: the landing predictor's time to land.
    float timeToLand(const uint8_t* mover) const;
    // The live processor's procFlags +0xf8 (0x119e2a0 tests them; bit 3 is set by the processor update FallUpdate).
    uint32_t procFlags() const { return reinterpret_cast<const msm2::state::FallProc*>(proc_)->procFlags; }
    // The live state's vf19 as the tracker frame 0xf348e0 calls it: HeroStateJumpLocal 0x12e9910 (JumpCanDive) or
    // HeroStateFallLocal 0x12d3290 (FallCanAutoDive). mover: the MoverStandard image.
    bool diveTest(double now, const uint8_t* mover) const;
    // The landing of the last check() that returned Result::Land.
    const LandRequest& landing() const { return landing_; }

private:
    const msm2::state::AirDriver& drv() const { return *reinterpret_cast<const msm2::state::AirDriver*>(drv_); }
    template <class T>
    T& as() { return *reinterpret_cast<T*>(drv_); }
    void begin(uint32_t type, bool fall, const AirFrame& f, uint32_t nextDriver = 0, uint32_t nextProc = 0,
               const msm2::state::FallData* nextData = nullptr);
    void driverEnter(const msm2::state::FallData& d, const AirFrame& f);
    void onEnter(const msm2::state::FallData& d, const AirFrame& f);
    // The processor's vf30 in batch A 0x12df410: HeroStateAirTrick2 0x12c2760 sets layer 0's rate to 1,
    // HeroStateMeleeAir 0x1243be0 does nothing, the jump processors run HeroStateJump's 0x12dd030.
    void jumpRate(const msm2::state::FallProc& p, const AirFrame& f);
    // The Jump state's processor OnEnter: HeroStateJump_OnEnter 0x12db620 with the state class's virtuals.
    void jumpProcEnter(const msm2::state::FallData& d, const AirFrame& f);
    // HeroStateAirTrick2 from the vf32 slot's request: driver OnEnter 0x12c3ba0, processor OnEnter 0x12c2680.
    void enterTrick(const AirFrame& f);
    // HeroStateAirTrick2Local OnExit 0x12c3ee0's tail.
    void exitTrick(const AirFrame& f);
    Result checkTrick(const AirFrame& f, AirHooks& hooks);
    // HeroStateMeleeAirLocal CheckTransitions 0x1244950 (vf26 0x1245de0, vf28 0x1245e80, vf27 JumpVf27, vf29 0x1245d90).
    Result checkMeleeAir(const AirFrame& f, AirHooks& hooks);
    Result checkState(const AirFrame& f, AirHooks& hooks);  // check() without the post-exit bookkeeping
    class AirFireCalls;  // HeroStateAirFire's engine calls (air.cpp)
    msm2::state::OverLedgeTail& overLedgeTail() { return *reinterpret_cast<msm2::state::OverLedgeTail*>(drv_ + 0x3a0); }
    msm2::state::OverLedgeLine& overLedgeLine() { return *reinterpret_cast<msm2::state::OverLedgeLine*>(proc_ + 0x498); }
    // The jump processor's vf35 0x12dddb0 with its class's vf36 (OverLedge 0x12f3170 in JumpOverLedge and the top
    // crest, else 0x12ddf90); MeleeAir's vf35 0x1243c40 is empty.
    void jumpLines(const AirFrame& f);
    // HeroStateJumpOverLedgeLocal OnExit 0x12f39d0.
    void exitOverLedge();
    msm2::state::JumpDismountTail& dismountTail() {
        return *reinterpret_cast<msm2::state::JumpDismountTail*>(drv_ + 0x3a0);
    }
    // HeroStateJumpDismountLocal OnExit 0x12e0360.
    void exitDismount();
    // Fall runs with the configs of the jump type in driver +0x358 (vf20 0x12e99e0), its own for 0x3e and 0xb.
    const AirTuning::Kind& cfgKind() const;
    // HeroStateJumpBase vf13's mover write when a jump state is left; the HeroStateFall processor's OnExit when Fall
    // is left for state class `next` (fallproc.h), its image kept for the next Fall entry.
    void leaveFall(uint32_t next, const msm2::state::FallData* nextData, const AirFrame& f);
    // The driver's vf28 on the landing frame: Result::Land with landing_, or Result::Perch (JumpLanding's TM +0x6d0).
    Result land(const AirFrame& f, AirHooks& hooks);
    // The jump driver's OnExit when the state is left for ClassInfo `next`: HeroStateJumpLocal 0x12e8050 or
    // HeroStateFallLocal 0x12d2f60 (port/state/air_onexit.cpp), then the AirTrick2 / JumpOverLedge / JumpDismount
    // tail. Once per driver entry.
    void exitDriver(uint32_t next, const AirFrame& f);
    // The ClassInfo of the state a check result enters (sling: vf129's AutoLaunchSling; Land: landing_'s state).
    uint32_t resultClass(Result r, bool sling) const;

    const AirTuning& t_;
    float heroGravity_;
    const msm2::state::FallMomentumConfig& momentum_;
    const AirTuning::Kind* kind_ = nullptr;
    alignas(16) uint8_t drv_[0x4f8] = {};
    alignas(16) uint8_t proc_[0x608] = {};  // HeroStateAirDodge's is the largest processor
    msm2::state::TransitionManager tm_{};
    AirEnterObjects obj_;
    msm2::state::AirMotionGlobals ag_{};
    uint8_t camFlag_ = 0;  // HeroCameraManager +0x1261
    bool fall_ = false;
    bool diving_ = false;
    msm2::abilities::AirDiveLocal dive_{};
    double diveEnter_ = 0;
    HostPredict predict_;
    HostAirTrick trick_;
    TrickAnim& trickAnim_;
    SwingAnim& anim_;
    bool tricking_ = false;
    bool overLedge_ = false;
    msm2::abilitylock::Lock* dismountLock_ = nullptr;  // set while in HeroStateJumpDismount
    uint8_t* camMgr_ = nullptr;
    msm2::ledge::RefLookup* ledges_ = nullptr;  // enterOverLedge's, for the OverLedge far end
    bool windup_ = false;
    bool airFire_ = false;               // HeroStateAirFire runs in the driver (jump type 0x31)
    AirFireWeapon* weapon_ = nullptr;     // its weapon side while airFire_
    msm2::state::MeleeAirStateType meleeType_{};  // the MeleeAir move's WAMHeroStateType_Air
    uint32_t meleeAnimFlags_ = 0;  // anim +0x74 as HeroStateMeleeAir's processor OnEnter writes it (no reader hosted)
    MeleeManager meleeMgr_;             // the MeleeAir processor's manager +0x498 (a move with targets)
    std::vector<int> meleeGuestPeds_;   // its guests (the peds the move's start packets went to)
    uint32_t meleeGuestClass_ = 0;      // their reaction class (the move's variety +0x24)
    float meleeJoinTime_ = 0.0f;        // the clip time of the move's first hit: the guests' reactions start then
    float meleeHitTime_ = 0.0f;         // the clip's first impact
    std::vector<WamHit> meleePending_;  // the start packets until then
    Dodge dodge_ = Dodge::None;
    // The dodge's request (DodgeStateRequest bytes), kept for the processor's exit tests.
    alignas(16) uint8_t dodgeRequest_[0xc4] = {};
    HostFallProc fallProc_;
    // The HeroStateFall processor between Fall entries; proc_ while in Fall.
    alignas(16) uint8_t fallImage_[0x4e8];
    bool inFall_ = false;  // the Fall processor was entered and not exited
    bool inJump_ = false;  // a jump state's processor OnEnter mover writes ran and its vf13's did not
    LandRequest landing_;
    // HeroStateAirHitReact: the driver tail +0x3a0 and processor tail +0x498 are drv_'s and proc_'s.
    bool hitReact_ = false;
    msm2::state::AirHitReactTail& hitTail() { return *reinterpret_cast<msm2::state::AirHitReactTail*>(drv_ + 0x3a0); }
    msm2::state::AirHitReactProcTail& hitProcTail() {
        return *reinterpret_cast<msm2::state::AirHitReactProcTail*>(proc_ + 0x498);
    }
    // HeroStateAirHitReactLocal vf12 0x12c1cf0 before JumpLocal_CheckTransitions: true when it left the state (r set).
    bool checkHitReact(const AirFrame& f, AirHooks& hooks, Result& r);
    bool driverLive_ = false;  // a Jump-derived driver was entered and its OnExit did not run
};

}  // namespace msm2host
