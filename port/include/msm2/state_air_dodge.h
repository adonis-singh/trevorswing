// HeroStateAirDodge (docs/re/abilities/dodge.md): the driver HeroStateAirDodgeLocal (vtable 0x5452900, 0x3d8 bytes),
// whose motion overrides vf22, vf52, vf56, vf57 and vf60 run inside AirMotionAirDodge (state_air_motion.h), and the
// processor (AirDodgeProc).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_jump_exit.h"
#include "msm2/state_transition_jump.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// +0x3d0 bits.
constexpr uint8_t kAirDodgeTarget = 1;  // the request's volume target exists: OnEnter faced it, vf57 turns toward it
constexpr uint8_t kAirDodgeAlign = 2;   // vf41 aligns the facing with the clip's root motion; vf57 reports a turn
constexpr uint8_t kAirDodgeEarly = 4;   // vf25 may leave before the clip ends
constexpr uint8_t kAirDodgeTmExit = 8;  // vf12 tries HeroTransitionManager vf26 once the intro is over

// The driver after its HeroStateJumpLocal record (+0x3a0). Set by OnEnter 0x12bee30.
struct AirDodgeTail {
  uint32_t target;              // +0x3a0 handle of the request's +0x9c (request +0xa4 bit 2)
  uint8_t pad3a4[4];
  const DodgeAirEntry* data;    // +0x3a8 0x10862b0([cache+0x168], type)
  float introEnd;               // +0x3b0 actor value 0xf7b9026f (vf39): clip time the intro ends
  float riseRate;               // +0x3b4 rate at which vf56 moves introVel.y to 0 (vf41)
  float faceEnd;                // +0x3b8 actor value 0x654cd1bc, 0.25 when negative; -1 before vf39
  float dragTime;               // +0x3bc time since the intro ended (vf56)
  uint8_t pad3c0[4];
  Vec3 introVel;                // +0x3c4 the request's +0x40
  uint8_t flags;                // +0x3d0 kAirDodge*
  uint8_t f3d1;                 // +0x3d1 OnExit calls 0x10b6c30([cache+0x178])
  uint8_t pad3d2[6];
};
static_assert(sizeof(AirDodgeTail) == 0x3d8 - 0x3a0 && offsetof(AirDodgeTail, data) == 0x8 &&
              offsetof(AirDodgeTail, introVel) == 0x3c4 - 0x3a0 && offsetof(AirDodgeTail, flags) == 0x3d0 - 0x3a0);

struct AirDodgeEnterCalls {
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  virtual void JumpOnEnter() = 0;                        // HeroStateJumpLocal OnEnter 0x12e82d0(this, request)
  virtual const DodgeAirEntry* DataOf(uint32_t type) = 0;  // 0x10862b0([cache+0x168], type)
  virtual uint64_t Entity(uint32_t handle) = 0;          // 0x28a8970(&handle), 0 when gone
  // 0x12fb650(&out, &facing, &tmp, &dir, actor, &stickDir, DodgeTypeOfJump(type), entity): faces the target.
  virtual void FaceTarget(Vec3& facing, const Vec3& dir, const Vec3& stickDir, uint32_t kind, uint64_t entity) = 0;
  virtual Vec3 Forward() = 0;                            // actor transform row 2 (default 0xa019980)
  virtual void Cache1e8Enter() = 0;                      // 0xfb7150([cache+0x1e8])
  virtual void TrackerFallMode0() = 0;                   // 0xf329f0([cache+0x250], 0, 0, 0)
  virtual void Cache208Enter() = 0;                      // 0xfc6630([cache+0x208], 1, 0, 0)
};
// OnEnter 0x12bee30. request: the AirDodge request (JumpDodgeRequest, +0x34 direction, +0x40 velocity).
void AirDodgeOnEnter(AirMotionDriver& d, AirDodgeTail& t, const uint8_t* request, AirDodgeEnterCalls& c);

struct AirDodgeExitCalls {
  virtual void Cache1e8Exit() = 0;   // 0xfb6360([cache+0x1e8]) when set
  virtual void Cache258Clear() = 0;  // [cache+0x258] +0x1503e = 0 when set
  virtual void Cache208Exit() = 0;   // 0xfc5da0([cache+0x208]) when set
  virtual void Cache178Exit() = 0;   // 0x10b6c30([cache+0x178]) when set
  virtual void JumpOnExit() = 0;     // HeroStateJumpLocal OnExit 0x12e8050(this, next)
};
// OnExit vf13 0x12bf060.
void AirDodgeOnExit(const AirDodgeTail& t, AirDodgeExitCalls& c);

struct AirDodgeCheckCalls {
  virtual float AnimTime() = 0;  // 0x28cc750([cache+0x50], 0)
  virtual bool TmVf26() = 0;     // [drv+0x110] vf +0xd0
};
// vf12 0x12bf100 before the base CheckTransitions 0x12e8950: true when it left through HeroTransitionManager vf26.
bool AirDodgeVf12(const AirDodgeTail& t, float f268, AirDodgeCheckCalls& c);

struct AirDodgeEarlyCalls {
  virtual float TimeInState() = 0;   // 0x3673d70(drv)
  virtual float AnimDuration() = 0;  // 0x28cc330([cache+0x50], 0)
  virtual float AnimTime() = 0;      // 0x28cc750([cache+0x50], 0)
};
// vf25 0x12bfa90: the clip is still before min(+0x270, its duration) while early exits are allowed.
bool AirDodgeVf25(AirDodgeTail& t, float f270, AirDodgeEarlyCalls& c);

// vf26 0x12bfd90: false while the hero graph's layer 0 plays (g+0xa0 bit 0 without g+0xa8 bit 0), else jumpVf26().
template <class F>
bool AirDodgeVf26(const HeroObj50& g, F jumpVf26) {
  if ((g.fa0 & 1) && !(g.fa8 & 1)) return false;
  return jumpVf26();
}

// vf27 0x12bfd30: moverF6dc is [cache+0xf8]+0x6dc.
bool AirDodgeVf27(const AirDodgeTail& t, float moverF6dc, const HeroObj50& g);

struct AirDodgeVf33Calls {
  virtual float TimeInState() = 0;  // 0x3673d70(drv)
  virtual float AnimTime() = 0;     // 0x28cc750([cache+0x50], 0)
  virtual bool CacheB8Vf678() = 0;  // [cache+0xb8] vf +0x678
};
// vf33 0x12bfa10.
bool AirDodgeVf33(const AirDodgeTail& t, AirDodgeVf33Calls& c);

struct AirDodgeVf39Calls {
  virtual void LoadEntityConfig() = 0;         // HeroStateJumpLocal_LoadEntityConfig 0x12eac20
  virtual float ActorValue(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
};
// vf39 0x12bf1a0 (once, while +0x360 is clear).
void AirDodgeVf39(AirDodgeTail& t, uint8_t f360, float& f278, AirDodgeVf39Calls& c);

// vf29 0x12bfb70: TransitionFall with the mover's velocity (env.Velocity is not called).
bool AirDodgeVf29(const JumpLocal& d, const AirMover& m, JumpFallEnv& env);

// What the AirDodge overrides inside the air motion obtain beyond AirMotionEnv.
struct AirDodgeMotionCalls {
  virtual Vec3 LayerRootTranslation() = 0;  // 0x28ccad0([cache+0x50], &out): out +0x14
  virtual float AnimTime() = 0;             // 0x28cc750([cache+0x50], 0)
  virtual float TimeInPhase() = 0;          // 0x3673d20(drv, 0)
  virtual void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], facing, &r)
  virtual Vec3 FloorClamp(const Vec3& r) = 0;  // *0x145a970(&out, actor, &r, 1)
};

// vf41 0x12bf220's prologue before the base vf41 0x12eb300: with kAirDodgeAlign, turns the facing +0x144 by the
// rotation from the clip's root motion to the stick direction +0x150 (with AlignMotionJointWithTravelDirection),
// and sets riseRate so introVel.y reaches 0 by the end of the intro.
void AirDodgeAlign(AirMotionDriver& d, AirDodgeTail& t, const Mat4& xf, AirDodgeMotionCalls& c);

// vf56 0x12bf7b0 before its vf60 call: the displacement. phaseTime: 0x3673d20(drv, 0).
Vec3 AirDodgeDisplacement(AirMotionDriver& d, AirDodgeTail& t, const Vec3& dir, float dt, float phaseTime);

// vf57 0x12bf600: the facing (+0x144, or turned toward it by the hero graph); *turned = 1 when reported.
Vec3 AirDodgeFacing(const AirMotionDriver& d, const AirDodgeTail& t, const Mat4& xf, uint8_t* turned,
                    AirDodgeMotionCalls& c);

// vf41 0x12bf220 of a HeroStateAirDodgeLocal: `d` is the start of a 0x3d8-byte driver, its AirDodgeTail at +0x3a0.
// Overrides: vf22 0x12bf5c0, vf52 0x12bf5f0, vf56 0x12bf7b0, vf57 0x12bf600, vf60 0x12bf730.
void AirMotionAirDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       AirDodgeMotionCalls& calls);

// +0x605 bits.
constexpr uint8_t kAirDodgeRateIntro = 1;    // vf30 set the intro rate
constexpr uint8_t kAirDodgeRateRise = 2;     // vf30 set the rise rate
constexpr uint8_t kAirDodgeRateFall = 4;     // vf30 set the fall rate
constexpr uint8_t kAirDodgeCounter = 8;      // the dodge manager's record of the target has +0x88 bit 3
constexpr uint8_t kAirDodgeFxFired = 0x10;   // the WebFX event fired the effect at +0x4b0
constexpr uint8_t kAirDodgeFxBlocked = 0x20;  // the WebFX event does not fire it

// HeroStateAirDodge processor (ClassInfo 0xb2429f0, vtable 0x5452698, ctor 0x12beae0, 0x608 bytes; HeroStateJump
// below +0x498).
struct AirDodgeProc {
  uint64_t vtable;
  uint8_t pad8[0x1c - 0x8];
  uint32_t f1c;                 // +0x1c Component
  uint8_t pad20[0x3c0 - 0x20];
  float riseEnd;                // +0x3c0 HeroStateJump: clip time the rise ends
  float f3c4;
  float fallEnd;                // +0x3c8 HeroStateJump: clip time the fall ends, the clip's duration when <= 0
  uint8_t pad3cc[0x3dc - 0x3cc];
  float vy;                     // +0x3dc HeroStateJump vertical speed
  uint8_t pad3e0[0x430 - 0x3e0];
  Vec3 dir;                     // +0x430 HeroStateJump direction
  uint32_t type;                // +0x43c HeroStateJump jump type
  uint8_t pad440[0x458 - 0x440];
  uint64_t f458;                // +0x458 HeroStateJump lean and head-aim anims
  uint8_t pad460[0x474 - 0x460];
  uint8_t flags474;             // +0x474 HeroStateJump; bit 6 landing anim playing
  uint8_t pad475[0x498 - 0x475];
  const DodgeAirEntry* data;    // +0x498 0x10862b0([cache+0x168], request +0x91)
  uint32_t invulnerability;     // +0x4a0 component handle, 0xbdd8d0(actor, ...) +0x1c
  uint32_t entity;              // +0x4a4 the request's +0x9c (request +0xa4 bit 1), ignored by the hero's collision
  uint32_t target;              // +0x4a8 the request's +0x9c (request +0xa4 bit 2)
  uint8_t pad4ac[4];
  uint8_t fx[0x5f8 - 0x4b0];    // +0x4b0 HeroAnimWebFXFireEvent (ctor 0x2378240)
  float introEnd;               // +0x5f8 actor value 0xf7b9026f: clip time the intro ends
  float vyAtEnter;              // +0x5fc vy after HeroStateJump OnEnter
  uint32_t transition;          // +0x600 anim group transition hash, 0 none
  uint8_t ignoring;             // +0x604 the hero's collision ignores the entity
  uint8_t flags;                // +0x605 kAirDodge* above
  uint8_t pad606[2];
};
static_assert(sizeof(AirDodgeProc) == 0x608 && offsetof(AirDodgeProc, riseEnd) == 0x3c0 &&
              offsetof(AirDodgeProc, vy) == 0x3dc && offsetof(AirDodgeProc, dir) == 0x430 &&
              offsetof(AirDodgeProc, f458) == 0x458 && offsetof(AirDodgeProc, flags474) == 0x474 &&
              offsetof(AirDodgeProc, data) == 0x498 && offsetof(AirDodgeProc, target) == 0x4a8 &&
              offsetof(AirDodgeProc, introEnd) == 0x5f8 && offsetof(AirDodgeProc, flags) == 0x605);

struct AirDodgeRateCalls {
  virtual float AnimTime() = 0;             // 0x28cc750([cache+0x50], 0)
  virtual float AnimDuration() = 0;         // 0x28cc330([cache+0x50], 0)
  virtual void SetGraphSpeed(float s) = 0;  // 0x28ce590([cache+0x50], s, 0)
};
// vf30 0x12be6f0: the clip rate, set once per phase. Intro: introEnd / IntroDuration; rise (to riseEnd):
// (riseEnd - t) / TimeToPeak, 1 without one; fall: max((fallEnd - t) / TimeToFall, 0), then 1 past fallEnd.
void AirDodgeProcRate(AirDodgeProc& p, AirDodgeRateCalls& c);

struct AirDodgeProcEnterCalls : AirDodgeRateCalls {
  virtual uint32_t HandleId(const uint8_t* handle) = 0;    // 0x34d2e50
  virtual const DodgeAirEntry* DataOf(uint32_t type) = 0;  // 0x10862b0([cache+0x168], type)
  virtual bool CounterRecord(uint32_t target) = 0;         // 0x1087740([cache+0x168], target) has +0x88 bit 3
  virtual uint64_t Entity(uint32_t handle) = 0;            // 0x28a8970(&handle), 0 when gone
  // 0x12fb650(&a, &b, &basisDir, &dir, actor, &requestDir, kind, entity), the driver's FaceTarget.
  virtual void FaceTarget(Vec3& basisDir, Vec3& dir, const Vec3& requestDir, uint32_t kind, uint64_t entity) = 0;
  virtual Mat3 ActorRows() = 0;                            // rows of [[this+0x10]] (0xa019980 without a transform)
  virtual void SetTag(uint32_t var, uint32_t tag) = 0;     // 0x28ce990([cache+0x50], var, tag)
  virtual void JumpOnEnter() = 0;                          // HeroStateJump OnEnter 0x12db620(this, request)
  virtual void MacroSet(uint32_t bits) = 0;                // [cache+0xa8] vf +0x50
  virtual void ProcFlags(uint32_t flags) = 0;              // HeroState_SetProcFlags 0x119e120
  virtual float ActorValue(uint32_t hash) = 0;             // 0x3256ed0(actor, hash, 0)
  virtual void FxStart() = 0;                              // +0x4b0 vf +0x50
  virtual uint32_t Invulnerability(float time, float knockbackTime, float duration) = 0;  // 0xbdd8d0(actor, ...) +0x1c
  virtual bool HasGraph() = 0;                             // [cache+0x50] != null
  virtual void PinTag(uint32_t var) = 0;                   // as DodgeProcCalls::PinTag
  virtual bool CollisionObject() = 0;                      // 0x2be4170(actor) != null
  virtual void Ignore(uint32_t handle) = 0;                // 0x2bd6dd0(collision object, handle)
  virtual bool IsLocal() = 0;                              // vf6 0x29b9e40: 0x28a5b60(actor)
  virtual void Lock(uint64_t entity) = 0;                  // 0xf272a0([cache+0x1a8], entity, 0x80000, -1, -1, 1)
  // (u16 entity+8 & 0x7ff) << 20 | (u32 entity+0xc & 0xfffff) is the entity id below.
  virtual void Notify(uint64_t entity) = 0;                // 0xaa1c30([cache+0x300], 9, 0x443d4d0d, id)
  virtual void Track(uint64_t entity) = 0;  // 0xf698d0([cache+0x118], id, 0x37519912, &.data 0x99e8164, 0x99e8168, 0x99e816c)
  virtual uint64_t Group() = 0;                            // 0x10395c0([cache+0x110])
  virtual uint32_t GraphTag(uint32_t var) = 0;             // 0x28f3ac0([cache+0x50]+0x158, var)
  virtual void GroupSet(uint64_t group, uint32_t v) = 0;   // 0x9ce460(group, v)
  // 0x9cc870(group, hash, {0x29ba730(this), 3, 1, "Hero::HeroStateAirDodge::OnTransition"})
  virtual void GroupTransition(uint64_t group, uint32_t hash) = 0;
  virtual void Sound(uint32_t hash) = 0;                   // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this))
};
// OnEnter vf11 0x12bde20. request: the AirDodge request (+0x34 direction, +0x91 type, +0x9c handle, +0xa4 flags).
void AirDodgeProcOnEnter(AirDodgeProc& p, const uint8_t* request, AirDodgeProcEnterCalls& c);

struct AirDodgeProcExitCalls {
  virtual void JumpOnExit() = 0;                          // HeroStateJump OnExit 0x12dc930
  virtual void FxStop() = 0;                              // +0x4b0 vf +0x60
  virtual void CollisionScaleReset() = 0;                 // 0x351fd90(actor): CVCCollData +0x1bc = 1, ...
  virtual void Release(uint32_t handle) = 0;              // 0x29bd7b0(&handle); found: 0x29ba570(component, 0)
  virtual bool HasMacro() = 0;                            // [cache+0xa8] != null
  virtual void MacroClear(uint32_t bits) = 0;             // [cache+0xa8] vf +0x58
  virtual bool CollisionObject() = 0;                     // 0x2be4170(actor) != null
  virtual void Unignore(uint32_t handle) = 0;             // 0x2bd7490(collision object, handle)
  virtual bool HasRope() = 0;                             // [cache+0x2e8] != null
  virtual void ExitChannel(uint32_t a, uint32_t b) = 0;   // 0xab2650([cache+0x2e8], a, b)
  virtual bool IsLocal() = 0;                             // vf6 0x29b9e40
  virtual uint64_t Group() = 0;                           // 0x10395c0([cache+0x110])
  virtual void GroupReset(uint64_t group) = 0;            // 0x9c83b0(group)
  // 0x9c82a0(group, hash, {0x29ba730(this), 3, 0x101, "...HeroStateAirDodge::StateDeinit..."})
  virtual void GroupLeave(uint64_t group, uint32_t hash) = 0;
  virtual bool HasCache228() = 0;                         // [cache+0x228] != null
  virtual void Cache228Exit() = 0;                        // 0x10537b0([cache+0x228])
  virtual void SetGraphSpeed(float s) = 0;                // 0x28ce590([cache+0x50], s, 0)
  virtual void Sound(uint32_t hash) = 0;                  // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this))
};
// OnExit vf13 0x12be350.
void AirDodgeProcOnExit(const AirDodgeProc& p, AirDodgeProcExitCalls& c);

struct AirDodgeVf15Calls {
  virtual void JumpVf15() = 0;     // HeroStateJump vf15 0x12dc5e0(this, info)
  virtual bool JumpAction() = 0;   // *info == 0x3505f00("HeroStateJumpAction")
  virtual float AnimTime() = 0;    // 0x28cc750([cache+0x50], 0)
};
// vf15 0x12be530: entering HeroStateJumpAction during the intro restores vy.
void AirDodgeProcVf15(AirDodgeProc& p, AirDodgeVf15Calls& c);

struct AirDodgeStartCalls {
  virtual uint64_t Entity(uint32_t handle) = 0;            // 0x28a8970(&handle), 0 when gone
  virtual uint32_t DodgeManagerActive() = 0;               // [[cache+0x168]+0x1d30]
  // HeroDodgeManager_Start 0x1088d40(mgr, type, target, &dir, 1)
  virtual void DodgeStart(uint32_t type, uint32_t target, const Vec3& dir) = 0;
  virtual void DodgeChain() = 0;                           // 0x108ac10([cache+0x168])
  // 0x29b9ef0(this, {0x12bed60, ..., [.data 0xba79ee8]}): AirDodgeProcFxEvent on the WebFX event.
  virtual void ListenFx() = 0;
  virtual void Cache228(uint32_t a, uint32_t b, uint32_t id) = 0;  // 0x1053810([cache+0x228], a, b, id, 0)
};
// vf37 0x12be590. Without a target, HeroStateJump's DodgeStart 0x12de090. With one, the target's
// DodgeCounterTarget component is looked up and its +0x48 handle resolved, results unused.
void AirDodgeProcStart(const AirDodgeProc& p, AirDodgeStartCalls& c);

// 0x12bed60, the WebFX event handler vf37 registers.
template <class F>
void AirDodgeProcFxEvent(AirDodgeProc& p, F fire) {  // fire: 0x2386840(+0x4b0)
  if (p.flags & kAirDodgeFxBlocked) return;
  fire();
  p.flags |= kAirDodgeFxFired;
}

struct AirDodgeEndCalls {
  virtual void Cache300Vf11(uint32_t a, float b) = 0;  // [cache+0x300] vf +0x58(a, b)
  virtual bool HasLock() = 0;                          // [cache+0x1a8] != null
  virtual uint32_t LockedTarget() = 0;                 // *0xf27050([cache+0x1a8], &tmp, 1)
  virtual float LockTime() = 0;                        // 0xf27020([cache+0x1a8]) +0x1c
  virtual void LockSet(float t) = 0;                   // 0xf271f0([cache+0x1a8], t)
  virtual bool HasTrack() = 0;                         // [cache+0x118] != null
  virtual void TrackEnd() = 0;                         // 0xf677a0([cache+0x118])
  virtual bool HasDodgeManager() = 0;                  // [cache+0x168] != null
  virtual void DodgeContinue() = 0;                    // HeroDodgeManager_Continue 0x1089220
};
// vf38 0x12be850, then HeroStateJump's DodgeEnd 0x12de0f0: the manager continues unless the next state is
// HeroStateDodgeToWall (ClassInfo 0xb244c70).
void AirDodgeProcEnd(const AirDodgeProc& p, bool toDodgeToWall, AirDodgeEndCalls& c);

}  // namespace msm2::state
