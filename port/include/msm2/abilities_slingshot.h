// Slingshot (HeroStateSlingshotPlantLocal): charge 0x13129f0, CheckTransitions 0x1311540, launch 0x1311f20.
// Layouts of MSM2 v1.131.0.0. docs/re/abilities/slingshot.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/wallrun.h"
#include "msm2/zip.h"
#include "msm2/zip_td.h"

namespace msm2::abilities {

// HeroMomentumMoveData (reflection, 0x30).
struct MomentumMoveData {
  uint8_t hdr[0x20];
  float Boost, BoostCap, RetriggerDelay, DecayDelay;  // +0x20
};
static_assert(offsetof(MomentumMoveData, DecayDelay) == 0x2c && sizeof(MomentumMoveData) == 0x30);

// HeroSlingshotSetup (reflection, 0xc8).
struct SlingshotSetup {
  uint8_t hdr[8];
  float ChargeTimeZero, ChargeTimeFull;  // +0x08
  zip::SlingshotData ChargeZero;         // +0x10
  zip::SlingshotData ChargeFull;         // +0x38
  zip::SlingshotData ChargeFullBoosted;  // +0x60
  MomentumMoveData MomentumReward;       // +0x88
  uint8_t aeroHdr[8];                    // +0xb8 AeroReward (HeroSlingshotAeroData, 0x10)
  float AeroMeterMax, AeroMeterDelay;    // +0xc0
};
static_assert(offsetof(SlingshotSetup, ChargeZero) == 0x10 && offsetof(SlingshotSetup, ChargeFull) == 0x38 &&
              offsetof(SlingshotSetup, ChargeFullBoosted) == 0x60 && offsetof(SlingshotSetup, MomentumReward) == 0x88 &&
              offsetof(SlingshotSetup, AeroMeterMax) == 0xc0 && sizeof(SlingshotSetup) == 0xc8);

// HeroSlingshotConfig (reflection, 0x200), getter 0x107dc30.
struct SlingshotConfig {
  uint8_t hdr[0x30];
  SlingshotSetup Standard;  // +0x30
  SlingshotSetup Super;     // +0xf8
  uint8_t camera[0x40];     // +0x1c0 SlingshotCameraData
};
static_assert(offsetof(SlingshotConfig, Standard) == 0x30 && offsetof(SlingshotConfig, Super) == 0xf8 &&
              sizeof(SlingshotConfig) == 0x200);

// Perk modifier data (0x1590e40 of a perk component): op +0x20 (0 set, 1 add, 2 multiply), value +0x24.
struct PerkModifier {
  uint8_t hdr[0x20];
  uint32_t op;
  float value;
};
static_assert(offsetof(PerkModifier, value) == 0x24);
// 0x1585840: base modified by the perk (other ops leave it unchanged).
float PerkModify(float base, const PerkModifier& m);

// HeroStateSlingshotPlantLocal (0x190).
struct SlingshotLocal {
  uint8_t base[0x140];     // +0x10 actor, +0x110 TM, +0x128 pointer cache, +0x130 input
  Vec3 startPos;           // +0x140 actor position at entry
  Vec3 enterDir;           // +0x14c request direction, made horizontal when it points down
  Vec3 aimDir;             // +0x158 unit launch direction (aim steering 0x1312420)
  float charge;            // +0x164 Ramp(chargeTime, ChargeTimeZero, ChargeTimeFull)
  float chargeTime;        // +0x168
  float aimReleased;       // +0x16c time since kAimMode was last down
  uint8_t charging;        // +0x170 kWebZip or kAimMode down every frame since entry
  uint8_t aimLetGo;        // +0x171 latched once aimReleased > 0.07, or the hero drifted from startPos
  uint8_t beam172, beam173;  // +0x172, +0x173 beam-idle exit allowed
  uint8_t aimViewNew;      // +0x174 the aim view request is not made yet
  uint8_t cameraSet;       // +0x175 the slingshot camera blend is applied (0x1311d50)
  uint8_t super;           // +0x176 SlingshotSetupSuper
  uint8_t launched;        // +0x177
  uint32_t aimView;        // +0x178 handle of the aim view request (0x105fce0)
  float yaw;               // +0x17c aim yaw from enterDir, degrees
  uint8_t beamTarget[8];   // +0x180 (0x34d2d20 resolves it)
  float beamParam;         // +0x188
  uint8_t pad18c[4];
};
static_assert(offsetof(SlingshotLocal, startPos) == 0x140 && offsetof(SlingshotLocal, enterDir) == 0x14c &&
              offsetof(SlingshotLocal, aimDir) == 0x158 && offsetof(SlingshotLocal, charging) == 0x170 &&
              offsetof(SlingshotLocal, super) == 0x176 && offsetof(SlingshotLocal, aimView) == 0x178 &&
              offsetof(SlingshotLocal, beamTarget) == 0x180 && offsetof(SlingshotLocal, beamParam) == 0x188 &&
              sizeof(SlingshotLocal) == 0x190);

// HeroStateSlingshotPlant transition data (0x6c), constructor 0x1310120 on TransitionData_InitBase 0x3674cd0.
// Not written: +0x1d..+0x20, +0x23 and +0x69..+0x6b.
struct SlingshotTD {
  uint32_t type;            // +0x00 .data 0xb24932c
  uint8_t size;             // +0x04 0x6c
  uint8_t base05[0x1f];
  uint32_t beamTarget[2];   // +0x24 tracker +0x88 on a beam or perch (HTM +0x7d0 bit 19 or 20), else 0
  float beamParam;          // +0x2c tracker +0x90
  uint32_t rightHandle[2];  // +0x30 0x34d2ea0 of the entry's +0xc0 entity
  uint32_t leftHandle[2];   // +0x38 of the entry's +0xbc entity
  Vec3 dir;                 // +0x40 Norm(ZipTarget target - hero), (0, 0, 1) by the constructor
  Vec3 left, right;         // +0x4c, +0x58 ZipTarget attach points (0x1392e00, 0x1392f00)
  uint8_t hasLeft, hasRight;  // +0x64, +0x65
  uint8_t beam, perch;      // +0x66, +0x67 HTM +0x7d0 bits 19, 20
  uint8_t super;            // +0x68 the entry is a zip-to-perch entry (type 0x12)
  uint8_t pad69[3];
};
static_assert(offsetof(SlingshotTD, beamTarget) == 0x24 && offsetof(SlingshotTD, dir) == 0x40 &&
              offsetof(SlingshotTD, hasLeft) == 0x64 && offsetof(SlingshotTD, super) == 0x68 &&
              sizeof(SlingshotTD) == 0x6c);

constexpr uint32_t kActionWebZip = 0x8eed688b;
constexpr uint32_t kActionAimMode = 0x514d1888;

struct SlingshotChargeEnv {
  virtual bool ActionDown(uint32_t action) = 0;         // 0x1056910([TM+0x60], action, 0)
  virtual const PerkModifier* FastChargePerk() = 0;     // SlingshotLaunchFastChargePerk 0xb6b6620, or null
};
// 0x13129f0.
void SlingshotCharge(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotChargeEnv& env);

struct SlingshotLaunchEnv {
  virtual bool ChargeBoostPerk() = 0;  // TraversalChargeBoostPerk 0xb6b8510 (inside 0x1396590)
  virtual void TrackerReset() = 0;     // 0xf329f0(tracker, 0, 0, 0)
  virtual void TrackerLaunch(const Vec3& vel) = 0;  // 0xf37ca0(tracker, &vel, &vel)
  virtual void Lockout(float t) = 0;   // 0x1162150([cache+0x260], t, 0)
  virtual bool RequestSwingJump(const Vec3& vel, const state::SwingJumpData& d) = 0;  // HTM +0x3c0(vel, d, 0x12, 8)
  virtual void LaunchSound() = 0;      // 0x2a3eea0(0xbb51c20, 0xb2d0c359, ...)
  virtual void ReleaseBlend(float a, float b) = 0;  // 0xf33110(tracker, a, b)
  virtual void MomentumReward(float boost, float cap, float decay, float retrigger) = 0;  // 0xf37bf0
  virtual void AeroReward(float a, float max, float delay) = 0;                           // 0xf2d830
};
// 0x1311f20. The original also stores hero position + up + 50 * aimDir in the solver's parameter block; the
// solver 0x1396590 only reads the direction, so it is not computed here.
bool SlingshotLaunch(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotLaunchEnv& env);

struct SlingshotCheckEnv : SlingshotLaunchEnv {
  virtual bool Ready() = 0;            // 0x1310850(processor): +0x140 != +0x144
  virtual bool TransitionBeamIdle(float param) = 0;  // HTM +0x6d8(0x34d2d20(&+0x180), param, 0x5908cfae, 0x210, 0)
  virtual bool TransitionIdle() = 0;   // HTM +0x68(1, 0, 0, 1, 0x1e6e13d8, 0, 1.0f, 0, 0, 0, 1, 0, 0)
};
// 0x1311540.
bool SlingshotCheckTransitions(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotCheckEnv& env);

constexpr uint32_t kActionJump = 0xd69724b0;

// HeroTransitionManager TransitionSlingshot 0x111bd60 (HTM +0x3e8). TransitionWebZip 0x111b670 calls it with the
// ZipTarget it built (zip::ZipTargetBuild); HeroStateAimModePreFire OnEnter 0x1357b50 calls it too.
struct SlingshotTransitionEnv : zip::ZipTDWorld {
  virtual bool ActionDown(uint32_t action) = 0;  // 0x1056910([TM+0x60], action, 1)
  virtual bool CombatBlocked() = 0;              // [[cache]+0xd8] +0x934 bit 4
  virtual uint8_t TargetingZipComp() = 0;        // [cache+0x258] +0x15041
  virtual bool Perk() = 0;                       // SlingshotLaunchPerk 0xb6b6720 on the actor, or byte 0xb223c42
  virtual Mat4 EntityWorld(uint32_t id) = 0;     // 0x3967b0(0x28a8970(id))
  virtual bool JumpHeld() = 0;                   // 0x1056430([TM+0x60], kJump, 0.2, -1, 0, 0)
  virtual void Rumble() = 0;                     // [cache+0x60] vf+0x50(0x26, 2, 0.05)
  virtual void Tracker88(uint32_t handle[2], float* param) = 0;  // [cache+0x250] +0x88 (8 bytes), +0x90
  virtual bool Request(const SlingshotTD& td) = 0;  // [TM+0x50] vf+0x50(HeroStateSlingshotPlant 0xb2492b0, &td)
};
// zt: the caller's ZipTarget; the builders write it.
bool TransitionSlingshot(state::TransitionManager& tm, uint8_t (&zt)[0x64], uint32_t tdType, SlingshotTransitionEnv& env);

// Driver OnEnter 0x1311330.
struct SlingshotEnterEnv {
  virtual void BaseEnter() = 0;                  // 0x3678b70
  virtual Vec3 ActorPosition() = 0;              // 0x29ba760
  virtual void Rumble() = 0;                     // [cache+0x60] vf+0x50(0x26, 2, 0)
  virtual void CameraHold() = 0;                 // 0x105c230([cache+0x108])
  // 0x1311d50 with the config's camera asset (+0x1d4, the high word or else the low one) nonzero: asset lookup
  // 0x3093c20 and the blend on [cache+0x108] +0x3a8 with +0x1e0, +0x1e4, 1/+0x1e8.
  virtual void CameraBlendIn(const SlingshotConfig& cfg) = 0;
  virtual void EnterSound() = 0;                 // 0x2a3eea0(0xbb51c20, 0xc05fd6bc, actor id, ...)
};
void SlingshotOnEnter(SlingshotLocal& d, const SlingshotTD& td, const SlingshotConfig& cfg, SlingshotEnterEnv& env);

// Driver update 0x1312880: charge 0x13129f0, aim steering 0x1312420, then aimLetGo when the hero drifted more
// than 8 along enterDir or 4 across it from startPos.
struct SlingshotStepEnv : SlingshotChargeEnv {
  virtual float Axis(uint32_t action) = 0;       // [[d+0x130]+0x50] axis 0x29e1050 + 0x29de7d0; 0 without it
  virtual Vec3 ActorPosition() = 0;              // 0x29ba760
  // 0x105fce0([cache+0x108], &h, 0, {aim, 1080, 540, 540, 3, 0, 0, 0, -1, 2.0, -1, 2, [ClassInfo+0x60], 0}).
  virtual uint32_t AimViewRequest(const Vec3& aim) = 0;
  virtual void AimViewUpdate(uint32_t handle, const Vec3& aim) = 0;  // 0x29bd7b0(&h), when it resolves 0x9ad7c0
};
void SlingshotAim(SlingshotLocal& d, float dt, SlingshotStepEnv& env);
void SlingshotStep(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotStepEnv& env);

// Driver OnExit 0x1311690. next: the next state's ClassInfo is not null.
struct SlingshotExitEnv {
  virtual void BaseExit() = 0;                   // 0x119f330
  virtual bool HasRumble() = 0;                  // [cache+0x60]
  virtual void RumbleStop() = 0;                 // vf+0x58(0x26, 2)
  virtual void RumbleRelease() = 0;              // vf+0x50(0x4d, 2, 1.0)
  virtual bool HasCamera() = 0;                  // [cache+0x108]
  virtual void CameraRelease() = 0;              // 0x105c380(cam, 0, 0)
  // 0xf7bf50(cam+0x3a8, +0x1ec, +0x1f0, |+0x1f4| > 1e-10 ? 1/+0x1f4 : 0, 0.01) when [cache+0x80] is set.
  virtual void CameraBlendOut(const SlingshotConfig& cfg) = 0;
  virtual void CameraShake() = 0;                // [cam+0x1a8] entity's component 0xc1fe940: 0x3333f10(30, 0), 0x3333eb0(3)
  virtual void CancelSound() = 0;                // 0x2a3eea0(0xbb51c20, 0x6cf989ce, actor id, ...)
};
void SlingshotOnExit(SlingshotLocal& d, bool next, const SlingshotConfig& cfg, SlingshotExitEnv& env);

// ---- processor HeroStateSlingshotPlant (0x190)

struct SlingshotProc {
  uint8_t base[0x100];      // +0x10 actor, +0xf0 pointer cache
  Vec3 dir;                 // +0x100 request direction
  Vec3 face;                // +0x10c dir made horizontal: the facing request
  uint32_t rightId, leftId; // +0x118, +0x11c 0x34d2e50 of the request's +0x30 / +0x38 handles
  Vec3 right, left;         // +0x120, +0x12c web anchors (request +0x58 / +0x4c), followed on their entities
  uint32_t rightBone, leftBone;  // +0x138, +0x13c bone the anchor follows (0x13106b0)
  uint32_t anim;            // +0x140 playing: animSling, animCharge or animChargeIdle
  // +0x144..+0x150 Stand_Pivot_ToSling_2H, Slingshot_Charge_Ground, Slingshot_Charge_Idle_Ground,
  // Slingshot_ChargeToJump_Ground (perch: Slingshot_Sling_Perch, _Charge_Perch, _Charge_Idle_Perch, _ChargeToJump_Perch)
  uint32_t animSling, animCharge, animChargeIdle, animToJump;
  float chargeTime;         // +0x154 0.35: the sling clip's rate makes it last this long
  float f158;               // +0x158 1.0
  float pullTime;           // +0x15c time in animCharge / animChargeIdle
  float pull;               // +0x160 graph float Pull_Time
  uint8_t faceOn;           // +0x164 facing request each update
  uint8_t pad165[3];
  uint64_t lineAsset;       // +0x168 web line asset of the clip's line event
  uint32_t lineLeft, lineRight;  // +0x170, +0x174 web line handles (to left / right, 0x1310fa0)
  float lineTime;           // +0x178 layer 0 time when the lines fire (the sling clip's event 0xc2b52c3b)
  uint8_t linesFired;       // +0x17c
  uint8_t pad17d[3];
  uint32_t macro;           // +0x180 HeroMacroState handle
  uint32_t beamId;          // +0x184 0x34d2e50 of the request's beam target
  float beamParam;          // +0x188
  uint8_t pad18c[4];
};
static_assert(offsetof(SlingshotProc, dir) == 0x100 && offsetof(SlingshotProc, rightBone) == 0x138 &&
              offsetof(SlingshotProc, anim) == 0x140 && offsetof(SlingshotProc, faceOn) == 0x164 &&
              offsetof(SlingshotProc, lineAsset) == 0x168 && offsetof(SlingshotProc, macro) == 0x180 &&
              sizeof(SlingshotProc) == 0x190);

struct SlingshotProcEnv {
  virtual void BaseEnter() = 0;                  // 0x3673ab0
  virtual void BaseExit() = 0;                   // 0x3674a80
  virtual uint32_t HandleId(const uint32_t h[2]) = 0;  // 0x34d2e50: 0 when the handle does not resolve
  virtual uint32_t MacroSet(uint32_t bits) = 0;  // [cache+0xa8] vf+0x50
  virtual void MacroClear(uint32_t handle) = 0;  // vf+0x58, when the handle and [cache+0xa8] are set
  virtual void MoverFlags(bool b0, bool b7, bool b5) = 0;  // 0x119e8f0: mover +0x154 bit 0, +0x77c bits 7 and 5
  // Entity id (0x28a8970) resolves: actor component 0xc22cdf0 0x3534390(id, 1, 0), and the entity's component
  // 0xae9d900 0xba4e20(actor id).
  virtual void RiderAttach(uint32_t id) = 0;
  virtual void RiderDetach() = 0;                // actor component 0xc22cdf0: 0x3533ce0(0)
  virtual void GraphReset() = 0;                 // 0x28cb150(graph, 0)
  virtual uint64_t RequestClip(uint32_t anim, float blend) = 0;  // 0x28c7080(graph, &h, anim, 0, blend, 0)
  virtual float ClipLength(uint64_t h) = 0;      // 0x28b6720 instance +0x400, 1.0 without one
  virtual void SetRate(float rate) = 0;          // 0x28ce590(graph, rate, 0)
  // 0x28d2480 layer 0 instance, its event 0xc2b52c3b (0x3256dd0): time and line asset. False without one.
  virtual bool LineEvent(float* time, uint64_t* asset) = 0;
  virtual bool NearEnd(float threshold) = 0;     // 0x28cb900(graph, threshold, 0)
  virtual float LayerLength() = 0;               // 0x28cc330(graph, 0)
  virtual void SetGraphFloat(uint32_t hash, float v) = 0;  // 0x28cebc0
  virtual void LookAtReset() = 0;                // 0x1160dc0([cache+0x1f8])
  virtual void LookAtLimits(float lo, float hi) = 0;  // 0x1160dd0
  virtual void LookAt(float dt, const Vec3& target) = 0;  // 0x11618b0(ik, dt, &target, 1)
  virtual Vec3 ActorPosition() = 0;              // 0x29ba760
  virtual Mat4 HeroMatrix() = 0;                 // [[p+0x10]], identity 0xa019980 when null
  // The beam target id (0x28a8970) with entity component 0xae9d900: 0xba40e0 then its point 0xba4b40 at t.
  virtual bool BeamComponentPoint(uint32_t id, float t, Vec3* p) = 0;
  // Else the id's object when it is a zip point (+0x5f == 4): its matrix and local point 0x310f440(+0x80, t).
  virtual bool BeamZipPointFrame(uint32_t id, float t, Mat4& m, Vec3& local) = 0;
  virtual uint8_t Facing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30(graph, facing, &r)
  virtual void HeroMove(const Vec3& disp, const Vec3& facing, bool face) = 0;  // 0x119e880(p, &d, &f, face)
  // 0x13106b0 when the id resolves: the anchor on the entity (its position, or a bone). False otherwise.
  virtual bool AnchorFollow(uint32_t id, Vec3* p, uint32_t* bone) = 0;
  virtual void WebLines(bool exiting) = 0;       // 0x13111f0
  virtual void WebLinesFire(float dt) = 0;       // 0x1310fa0: lineTime, linesFired, the line handles
  virtual bool HasLineSystem() = 0;              // [cache+0x2e8]
  virtual void LineRelease(uint32_t* handle) = 0;  // 0xab25e0(lines, handle, 0, 0)
};
// 0x130fab0.
void SlingshotProcOnEnter(SlingshotProc& p, const SlingshotTD& td, SlingshotProcEnv& env);
// phaseA 0x1310b20 (the processor batch 0x13100b0 runs it with dt * the actor's time scale).
void SlingshotProcUpdate(SlingshotProc& p, float dt, SlingshotProcEnv& env);
// 0x130ff80.
void SlingshotProcOnExit(SlingshotProc& p, SlingshotProcEnv& env);
// 0x1310fa0 (the env's WebLinesFire): once the time in phase (0x3673d20(p, 0)) reaches +0x178 and the lines have
// not fired (+0x17c), a kind-3 line per side on [cache+0x2e8] (user 0x100): slot 0 to the left (+0x170; far end the
// bone +0x13c of +0x11c, else the point +0x12c), slot 1 to the right (+0x174; +0x138 of +0x118, else +0x120). The
// config is the line event's RopeConfig asset when +0x168 is an asset ref.
void SlingshotLinesFire(SlingshotProc& p, float timeInPhase, webline::StateLineCalls& c);
// 0x1310850, the driver's CheckTransitions gate: the charge clip has ended.
inline bool SlingshotReady(const SlingshotProc& p) { return p.anim != p.animSling; }

}  // namespace msm2::abilities
