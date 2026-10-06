// HeroStateRoll, the ground dodge roll: processor HeroStateRoll (ClassInfo 0xb248220, vtable 0x5458238, ctor
// 0x12fb3b0, 0x510 bytes) and driver HeroStateRollLocal (ClassInfo 0xb248520, vtable 0x5458570, ctor 0x12fd890,
// 0x1e0 bytes). Requested by TM vf25 TransitionRoll 0x11048d0 (state_transition_jump.h) with a RollRequest; the type
// is HeroDodgeManager's roll type 0x10865b0 and picks the HeroDodgeGround entry 0x1086f00.
//   processor: vf10 0x12fa420, OnEnter vf11 0x12fa4d0, OnExit vf13 0x12fad30, vf15 0x12fac50 (the motion message),
//              batch ClassInfo +0x00 0x12fafc0 (the recovery clip), batch +0x18 0x12fb0f0 -> motion 0x12fbdc0 (the
//              clip rate from the landing predictor, the foot IK chains), the WebFX event 0x12fb9f0 and the target's
//              hit reaction 0x12fb420. vf20 0x12faf10 is empty.
//   driver:    OnEnter vf11 0x12fcac0, CheckTransitions vf12 0x12fcf70, OnExit vf13 0x12fd3e0, batch ClassInfo +0x00
//              0x12fd5a0 -> motion 0x12fe000 (with the clip config 0x12fdb30 and the transition window 0x12fd8f0),
//              batch +0x18 0x12fd610 (the action message), the update message 0x12fde60. vf19 0x12fd550 is empty.
// The clip (entry AnimName) plays with its root motion's horizontal speed along the request direction, scaled so the
// travel covers TranslationDistance; it leaves through the transition window the entry's breakout times open,
// measured from the travel's end (actor value 0xa2db0e32, else TravelTime).
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "msm2/landing_predictor.h"
#include "msm2/math.h"
#include "msm2/mover.h"
#include "msm2/transition_window.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// A DDL name record (pointer, length, hash): its hash.
inline uint32_t NameRecordHash(const uint8_t* record) {
  uint32_t h;
  std::memcpy(&h, record + 12, 4);
  return h;
}

// HeroDodgeGround (class hash 0x845c89d9, vtable 0x57da328, 0x88 bytes; reflection names). HeroDodgeConfig +0x138
// DodgeGround, +0x1c0 DodgeCounterStrafe, +0x248 DodgeCounterAway, +0x2d0 / +0x358 / +0x3e0 the HeroVenom three,
// +0x468 DodgeGroundRageMode, +0x4f0 DodgeGroundHeroMJ.
struct DodgeGroundEntry {
  void* vtable;
  uint8_t isEnabled;                 // +0x08
  uint8_t pad09[3];
  float animStartTime;               // +0x0c the clip starts there (0x28ce660) when > 0
  float invulnerableTime;            // +0x10 (reflected "InvulnerabeTime")
  float knockbackImmuneTime;         // +0x14
  uint8_t noInputGoesBackward;       // +0x18 the default direction is -facing
  uint8_t waitForDodgeRecovery;      // +0x19 the recovery clip and the exits wait for the clip's 0xad0aa0d9 range
  uint8_t pad1a[6];
  float translationDistance;         // +0x20 > 0: the travel covers this (the root motion scaled)
  float travelTime;                  // +0x24 the travel's end when the clip has no actor value 0xa2db0e32
  float stopDodgeTime;               // +0x28 from the travel's end: the dodge manager continues
  float offensiveBreakoutTime;       // +0x2c from the travel's end: window kinds 1, 4, 5 (6 in mode B)
  float defensiveBreakoutTime;       // +0x30 window kinds 0, 6 (not in mode B)
  float parryBreakoutTime;           // +0x34 window kind 6
  float defaultBreakoutTime;         // +0x38 every other kind
  float forceRotateToTargetEndTime;  // +0x3c > 0 with a target: the facing request's end
  uint8_t animName[0x10];            // +0x40 (hash +0x4c; 0: 0xbd65b0dd)
  uint8_t recoveryAnimName[0x10];    // +0x50 (hash +0x5c)
  uint8_t overrideTimeScaleValues;   // +0x60
  uint8_t pad61[7];
  uint8_t dodgeTimeScale[0x10];      // +0x68 DDL object reference (0x1f223b0), not modelled
  uint8_t canCrouchDodge;            // +0x78 0: OnEnter restarts the graph with 0x6341694 = 0x4796a3f6
  uint8_t pad79[7];
  void* allocator;                   // +0x80 DDL vf9
};
static_assert(offsetof(DodgeGroundEntry, translationDistance) == 0x20 &&
              offsetof(DodgeGroundEntry, forceRotateToTargetEndTime) == 0x3c &&
              offsetof(DodgeGroundEntry, recoveryAnimName) == 0x50 &&
              offsetof(DodgeGroundEntry, canCrouchDodge) == 0x78 &&
              sizeof(DodgeGroundEntry) == 0x88);

// 0x1086f00's offset of a roll type's entry in HeroDodgeConfig: 1 +0x138, 2 +0x1c0, 3 +0x248, 4 +0x2d0, 5 +0x358,
// 6 +0x3e0, 7 +0x4f0, 0x16 +0x468; 0 for the others (the game returns null and the callers read through it).
uint32_t DodgeGroundOffset(int32_t type);

// 0x12fb600: the roll kind of a roll type: 2, 5, 6, 0xb -> 3; 3, 0xa -> 2; else 1 (the jump tables 0x12fb624 and
// OnEnter's 0x12fac24 are the same).
uint8_t RollKind(int32_t type);

// HeroDodgeConfig +0x58 CounterDodgeAwayMaxDist, +0x5c CounterDodgeAwayTestDist, +0x60 CounterDodgeAwayMaxAngle
// (degrees; defaults vf10 0x1f1e2f0: 3, 1, 60).
struct DodgeCounterAway {
  float maxDist, testDist, maxAngle;
};

// 0x10865b0's callees; the manager's cache is [mgr+0x48].
struct RollTypeEnv {
  virtual bool HasHeroMode() = 0;               // [cache+0x78] != null (the combat selector)
  virtual uint32_t HeroModeId() = 0;            // 0x1069260([cache+0x78]): 0x3634a525 is HeroVenom
  virtual int32_t HeroModeKind() = 0;           // 0x1069280([cache+0x78]): 4 is HeroMJ
  virtual bool RageMode() = 0;                  // [cache+0x220] != null and its +0x90 bit 0
  virtual Vec3 ActorPosition() = 0;             // Driver_ActorPosition 0x29ba760(mgr)
  virtual Vec3 EntityPos(const void* entity) = 0;  // 0x378800(entity): its transform's row 3
  virtual const DodgeCounterAway& CounterAway() = 0;  // 0x107db10([cache+0x80]) +0x58
};
// HeroDodgeManager 0x10865b0(mgr, target, &stick): the roll type. Without a target: HeroVenom 4, HeroMJ 7, rage 0x16,
// else 1. With one: counter strafe 2 (HeroVenom 5) when the target is farther than CounterDodgeAwayMaxDist or, seen
// from the hero moved CounterDodgeAwayTestDist along the stick, more than CounterDodgeAwayMaxAngle off the stick
// (acosf of the clamped -dot, degrees); else counter away 3 (HeroVenom 6). stick: TM +0x760, or 0 below the stick
// minimum.
int32_t RollType(const void* target, const Vec3& stick, RollTypeEnv& env);

// The HeroStateRoll request (0x12fb200 on 0x119e0f0 on TransitionData_InitBase 0x3674cd0, 0x30 bytes).
struct RollRequest {
  uint32_t typeId;       // +0x00 global 0xb22e03c
  uint8_t size;          // +0x04 0x30
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero (+0x11 the platform handle, +0x19 its id), except
                         // +0x1d..+0x20 and +0x23 not written
  uint32_t target;       // +0x24 the target's id ((u16 +8 & 0x7ff) << 20 | (u32 +0xc & 0xfffff)) when the
                         // targeting handle has bit 33, else 0
  int32_t type;          // +0x28 RollType (0x12fb200: 1)
  uint8_t yaw;           // +0x2c the direction's packed yaw (0x3505fa0) in the platform's frame (0x3535ac0)
  uint8_t flags;         // +0x2d bit 0: TransitionRoll flag bit 6 (the driver's drop edges do not stop the roll)
  uint8_t pad2e[2];
};
static_assert(offsetof(RollRequest, target) == 0x24 && offsetof(RollRequest, yaw) == 0x2c &&
              sizeof(RollRequest) == 0x30);

// ---- processor ------------------------------------------------------------------------------------------

// +0x50c bits.
constexpr uint8_t kRollRecovered = 1;   // the recovery clip is requested, or none is wanted
constexpr uint8_t kRollFeet = 2;        // the foot IK chains are on
constexpr uint8_t kRollSlowed = 4;      // the landing predictor slowed the clip; the driver moves at the mover's speed
constexpr uint8_t kRollRightHand = 8;   // the clip's WebFX event fires from the right hand
constexpr uint8_t kRollCounter = 0x10;  // the dodge manager's record of the target has +0x88 bit 3
constexpr uint8_t kRollFxPending = 0x20;  // the WebFX event came; the motion runs the hit reaction
constexpr uint8_t kRollReacted = 0x40;  // the hit reaction ran

struct RollProc {
  uint8_t state[0x100];        // HeroState processor (+0x10 actor, +0xf0 HeroPointerCache)
  uint32_t target;             // +0x100 request +0x24
  uint32_t invulnerability;    // +0x104 0xbdd8d0(actor, ...) +0x1c, released by OnExit
  int32_t type;                // +0x108 request +0x28
  uint8_t kind;                // +0x10c RollKind(type)
  uint8_t pad10d[3];
  predict::TrajectoryResult landing;  // +0x110 the landing predictor (0x1455380), reset by vf10
  uint8_t fx[0x148];           // +0x3b8 HeroAnimWebFXFireEvent (ctor 0x2378240): +0x4f0 FireFromRightHand, +0x4f4
                               // its +0x13c, both read by the hit reaction
  uint32_t transition;         // +0x500 the camera group's transition hash (vf10 0xb422327a)
  float travelEnd;             // +0x504 actor value 0xa2db0e32, else the entry's TravelTime
  float stopEnd;               // +0x508 actor value 0x85074850, else travelEnd
  uint8_t flags;               // +0x50c kRoll*
  uint8_t pad50d[3];
};
static_assert(offsetof(RollProc, landing) == 0x110 && offsetof(RollProc, fx) == 0x3b8 &&
              offsetof(RollProc, transition) == 0x500 && offsetof(RollProc, flags) == 0x50c &&
              sizeof(RollProc) == 0x510);

struct RollProcCalls {
  // vf10
  virtual void InitProcessor() = 0;                 // HeroState_InitProcessor 0x119deb0
  virtual void MacroSet(uint32_t bits) = 0;         // [cache+0xa8] vf+0x50, unchecked
  virtual void ProcFlags(uint32_t flags) = 0;       // HeroState_SetProcFlags 0x119e120
  virtual void ActorFlagSet() = 0;                  // 0xf19fa0(actor, 1)
  virtual void MoverRollSet() = 0;                  // [cache+0xf8] +0x77c |= 0x80000, unchecked
  virtual void FxStart() = 0;                       // +0x3b8 vf+0x50
  // OnEnter
  virtual void StateOnEnter() = 0;                  // State_OnEnter 0x3673ab0(this, request)
  virtual const DodgeGroundEntry& GroundEntry(int32_t type) = 0;  // 0x1086f00([cache+0x168], type)
  virtual void GraphRestart() = 0;                  // 0x28cb150([cache+0x50], 0)
  // 0x28ce990([cache+0x50], name, value); also kDirection's tag (0x119ed90 / 0x119e950, cos 45 deg, the basis)
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;
  virtual const mover::MoverStandard& Mover() = 0;  // [cache+0xf8]
  virtual bool HandleLive(const uint8_t* handle) = 0;  // 0x34d2c40(&request +0x11)
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // *0x34d2e50(&request +0x11, &tmp)
  virtual Vec3 DirToWorld(const Vec3& dir, uint32_t entity) = 0;  // 0x35365e0(&out, &dir, &entity)
  // 0x2a3eea0(0xbb51c20, 0xaf820ebb, *0x29ba730(this), 0, 0, 0, 0, 0, 1, 0.0, 0.0, 0, 0), placed by 0x36ea610 at
  // 0x378800(actor) with the basis.
  virtual void RollEffect(const Mat3& basis) = 0;
  virtual bool HasCacheB8() = 0;                    // [cache+0xb8] != null
  virtual void CacheB8() = 0;                       // [cache+0xb8] vf+0x828
  virtual const void* Entity(uint32_t id) = 0;      // 0x28a8970(&id), null when gone
  virtual Vec3 Forward() = 0;                       // [[this+0x10]] row 2 (0xa019980 without a transform)
  virtual Vec3 Position() = 0;                      // 0x378800([this+0x10]): row 3
  virtual Vec3 EntityPos(const void* entity) = 0;   // 0x378800(entity)
  virtual uint32_t GraphRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1, 0)
  virtual float ActorValue(uint32_t hash) = 0;      // 0x3256ed0(actor, hash, 0)
  virtual void SetRate(float rate) = 0;             // 0x28ce590([cache+0x50], rate, 0)
  virtual void ClipStarted(uint32_t h) = 0;         // 0x3b5fd0(actor, EntityRegistry_Lookup 0x28b6720(0xba9da60, h))
  virtual void SetClipTime(float t) = 0;            // 0x28ce660([cache+0x50], t, 0)
  virtual uint64_t Group() = 0;                     // 0x10395c0([cache+0x110]) (called twice, the second kept)
  virtual uint32_t GraphTag(uint32_t var) = 0;      // 0x28f3ac0([cache+0x50]+0x158, var)
  virtual void GroupSet(uint64_t group, uint32_t v) = 0;  // 0x9ce460(group, v)
  // 0x9cc870(group, hash, {0x29ba730(this), 4, 1, "Hero::HeroStateRoll::OnTransition"})
  virtual void GroupTransition(uint64_t group, uint32_t hash) = 0;
  virtual bool CounterRecord(uint32_t target) = 0;  // 0x1087740([cache+0x168], target) has +0x88 bit 3
  // HeroDodgeManager_Start 0x1088d40([cache+0x168], type, target, &dir, 1)
  virtual void DodgeStart(int32_t type, uint32_t target, const Vec3& dir) = 0;
  virtual void BlockComponent() = 0;                // the actor's 0xb21c650 component: 0x1013280(it) when found
  virtual void MoverLimits(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50([cache+0xf8], a, b, c)
  virtual uint32_t Invulnerability(float time, float knockbackTime, float duration) = 0;  // 0xbdd8d0(actor, ...) +0x1c
  // The current clip's (Handle_Get [cache+0x50]+0x70) EntityConfig_FindWingsuit 0x3256dd0(actor, clip, 0xfa7a879d):
  // false without the range; else its payload decoded into a HeroAnimWebFXFireEvent (0x2378240, 0x309fe10,
  // 0x30a38f0; the constructor's defaults without one): *rightHand = its +0x138.
  virtual bool ClipFx(uint8_t* rightHand) = 0;
  virtual void MoverManagerF30() = 0;               // [cache+0xf0] +0xf30 = 1, unchecked
  virtual bool HasCacheD0() = 0;                    // [cache+0xd0] != null
  virtual void CacheD0() = 0;                       // 0x115b370([cache+0xd0])
  // 0x29b9ef0(this, {0x12fb9f0, 0, 0x10101, [.data 0xba79ee8]}): RollProcFxEvent on the WebFX event.
  virtual void ListenFx() = 0;
  // OnExit
  virtual void BaseOnExit() = 0;                    // StateProcessorBase vf13 0x3674a80
  virtual void FxStop() = 0;                        // +0x3b8 vf+0x60
  virtual bool HasGraph() = 0;                      // [cache+0x50] != null
  virtual void ActorFlagClear() = 0;                // 0xf19ea0(actor, 1)
  virtual bool HasMacro() = 0;                      // [cache+0xa8] != null
  virtual void MacroClear(uint32_t bits) = 0;       // [cache+0xa8] vf+0x58
  virtual bool HasMover() = 0;                      // [cache+0xf8] != null
  virtual void MoverRollClear() = 0;                // [cache+0xf8] +0x77c &= ~0x80000
  virtual void CollisionScaleClear() = 0;           // 0x351fc80(actor, 1)
  virtual void CollisionScaleReset() = 0;           // 0x351fd90(actor)
  virtual void Release(uint32_t handle) = 0;        // 0x29bd7b0(&handle); found: 0x29ba570(component, 0)
  virtual bool HasDodgeManager() = 0;               // [cache+0x168] != null
  virtual void DodgeContinue() = 0;                 // HeroDodgeManager_Continue 0x1089220
  virtual bool HasIk() = 0;                         // [cache+0x318] != null
  virtual void IkPelvis(bool on) = 0;               // on 0x3260850(ik), off 0x32607f0(ik)
  virtual void IkChainOff(uint32_t chain) = 0;      // 0x325e720(ik, chain, 0)
  virtual void IkChainSet(uint32_t chain) = 0;      // 0x325e780(ik, chain, 1, 1, 0, 0.45, 0.45, 0)
  virtual void GroupReset(uint64_t group) = 0;      // 0x9c83b0(group)
  // 0x9c82a0(group, hash, {0x29ba730(this), 4, 0x101, "...HeroStateRoll::StateDeinit..."})
  virtual void GroupLeave(uint64_t group, uint32_t hash) = 0;
  virtual void Event(uint32_t hash) = 0;            // 0x2a3eea0(0xbb51c20, hash, *0x29ba730(this), 0, ...)
  // vf15: 0x3093b20(msg def +0x10, hash) and 0x35051c0(msg, index, dst, size): false when missing or unread.
  virtual bool MessageField(uint32_t hash, void* dst, uint32_t size) = 0;
  virtual void MessageBase(bool turn) = 0;          // 0x3674ba0(this, msg, turn)
  virtual void HeroMessage() = 0;                   // 0x119e3d0(this, msg)
  // recovery (batch +0x00)
  virtual bool NearEnd(float window) = 0;           // 0x28cb900([cache+0x50], window, 0)
  // motion
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual Vec3 MoverVelocity() = 0;                 // [cache+0xf8] vf+0x80(&v, 1)
  // 0x1455380(actor, &+0x110, &pos, &vel, accel, 1e30, 0.3, null, 0, 1) (predict::PredictTrajectory).
  virtual void Predict(predict::TrajectoryResult& r, const Vec3& pos, const Vec3& vel, float accel) = 0;
  virtual uint32_t GraphVar(uint32_t name) = 0;     // 0x28cc260([cache+0x50], name)
  virtual float TimeInPhase() = 0;                  // State_TimeInPhase 0x3673d20(this, 0)
  // hit reaction 0x12fb420
  // The entity's DodgeCounterTarget component (0xae889d0, 0x29bd860 / 0x29bea20 by its +0x88): the entity of its
  // +0x48 (0x28a8970), null without either.
  virtual const void* CounterOwner(const void* entity) = 0;
  virtual bool CounterHit(const void* entity) = 0;  // the actor's 0xb6b1be0 component found and 0x1578500(it, entity)
  // The entity's 0xb2173d0 component found and its +0x108 or +0x10c with bit 14.
  virtual bool Staggered(const void* entity) = 0;
  // [cache+0xd8] != null, w = 0x115c120(it, 0) != null and ClassInfo_IsA(w vf+0x48(), 0xba19e50): w, else null.
  virtual void* Melee() = 0;
  // w vf+0x410(1, entity, 0, 0), then w vf+0xc0(rightHand)
  virtual void MeleeHit(void* melee, const void* entity, uint8_t rightHand) = 0;
  // 0x18877a0(w, rightHand, entity, f4f4, kind)
  virtual void MeleeReact(void* melee, uint8_t rightHand, const void* entity, uint32_t f4f4, uint32_t kind) = 0;
};

void RollProcReset(RollProc& p, RollProcCalls& c);                              // vf10 0x12fa420
void RollProcOnEnter(RollProc& p, const RollRequest& r, RollProcCalls& c);     // vf11 0x12fa4d0
void RollProcOnExit(const RollProc& p, RollProcCalls& c);                      // vf13 0x12fad30
void RollProcMessage(RollProcCalls& c);                                         // vf15 0x12fac50
// Batch ClassInfo +0x00 0x12fafc0's body: until kRollRecovered, with WaitForDodgeRecovery and a recovery clip, the
// recovery clip is requested once the clip is within 0.05 of its end.
void RollProcRecovery(RollProc& p, RollProcCalls& c);
// 0x12fbdc0 (batch ClassInfo +0x18 0x12fb0f0 with dt times +0x18; its dt unused).
void RollProcMotion(RollProc& p, RollProcCalls& c);
// 0x12fb420: the target's hit reaction, once.
void RollProcTargetReaction(RollProc& p, RollProcCalls& c);
// 0x12fb9f0, the WebFX event handler OnEnter registers. fire: 0x2386840(+0x3b8, event).
template <class F>
void RollProcFxEvent(RollProc& p, F fire) {
  if (p.flags & kRollReacted) return;
  fire();
  p.flags |= kRollFxPending;
}

// ---- driver ---------------------------------------------------------------------------------------------

// +0x1dc bits.
constexpr uint8_t kRollClipRead = 1;      // 0x12fdb30 read the clip's config
constexpr uint8_t kRollWindowSet = 2;     // 0x12fd8f0 set the transition window
constexpr uint8_t kRollBasisFirst = 4;    // kind 1: the first motion message faces the basis (+0x198) with a turn
constexpr uint8_t kRollWait = 8;          // WaitForDodgeRecovery: no exits before +0x1c4
constexpr uint8_t kRollWaitClip = 0x10;   // WaitForDodgeRecovery with a recovery clip: +0x1c4 is -1
constexpr uint8_t kRollDropEdge = 0x20;   // 0xf0c660 found a drop ahead
constexpr uint8_t kRollLate = 0x40;       // 0.6 s in the state (or OnExit with a camera)
constexpr uint8_t kRollUphill = 0x80;     // standing (mover +0x45c 1) with the direction 0.2 into the ground: no move
// +0x1dd bits.
constexpr uint8_t kRollUpdateSent = 1;    // the update message 0x12fde60 went out from the action batch
constexpr uint8_t kRollJumpTried = 2;     // the ground jump was tried; no more jump transitions
constexpr uint8_t kRollOverEdges = 4;     // request +0x2d bit 0: drop edges do not stop the roll
constexpr uint8_t kRollContinue = 8;      // the dodge manager continues at the stop time

struct RollDriver {
  uint8_t local[0xf0];     // StateDriverLocal (+0x10 actor, +0x48 the processor's state, +0x110 TM, +0x128 cache)
  uint64_t updateTag;      // +0xf0 0x3505f00("HeroStateRollUpdate")
  uint64_t actionTag;      // +0xf8 0x3505f00("HeroStateRollAction")
  uint8_t local100[0x40];
  uint32_t target;         // +0x140 request +0x24
  uint32_t targetId;       // +0x144 the target's id (its DodgeCounterTarget's entity when it has one)
  TransitionWindow window; // +0x148
  int32_t type;            // +0x178 request +0x28
  uint8_t kind;            // +0x17c RollKind(type)
  uint8_t pad17d[3];
  Vec3 dir;                // +0x180 the request direction, world; turned with the mover's platform each frame
  Vec3 facing;             // +0x18c FaceTarget's facing
  Vec3 basis;              // +0x198 FaceTarget's basis
  float faceRate;          // +0x1a4 clip config 0x7452c742: the facing request's +0x10
  float faceEnd;           // +0x1a8 clip config 0x654cd1bc (1e30 when negative), ForceRotateToTargetEndTime with a
                           // target outside kind 1, at most travelEnd: the facing request's end
  float scaleFrom;         // +0x1ac max(clip config 0x3425fd39, 0)
  float scaleTo;           // +0x1b0 travelEnd (1e30 when negative)
  uint8_t pad1b4[8];
  float distance;          // +0x1bc the entry's TranslationDistance when > 0, else -1
  float scale;             // +0x1c0 the root motion's scale inside [scaleFrom, scaleTo]
  float waitEnd;           // +0x1c4 the clip range 0xad0aa0d9 (its length when negative); -1 with kRollWaitClip
  float fx;                // +0x1c8 clip config 0xfa7a879d (unread)
  float clipTime;          // +0x1cc the time added to the graph's once the clip ended
  float end;               // +0x1d0 travelEnd + max(defensive, default, offensive breakout)
  float fallFrom;          // +0x1d4 actor value 0xa47f1d9e, else stopEnd - 0.1
  float stopTime;          // +0x1d8 travelEnd + StopDodgeTime
  uint8_t flags;           // +0x1dc kRoll*
  uint8_t flags2;          // +0x1dd kRoll*
  uint8_t pad1de[2];
};
static_assert(offsetof(RollDriver, target) == 0x140 && offsetof(RollDriver, window) == 0x148 &&
              offsetof(RollDriver, type) == 0x178 && offsetof(RollDriver, dir) == 0x180 &&
              offsetof(RollDriver, faceRate) == 0x1a4 && offsetof(RollDriver, distance) == 0x1bc &&
              offsetof(RollDriver, stopTime) == 0x1d8 && offsetof(RollDriver, flags) == 0x1dc &&
              sizeof(RollDriver) == 0x1e0);

struct RollDriverCalls {
  // OnEnter
  virtual void BaseOnEnter() = 0;                   // StateDriverBase vf11 0x3678b70(this, request)
  virtual bool HandleLive(const uint8_t* handle) = 0;  // 0x34d2c40(&request +0x11)
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // *0x34d2e50(&request +0x11, &tmp)
  virtual Vec3 DirToWorld(const Vec3& dir, uint32_t entity) = 0;  // 0x35365e0(&out, &dir, &entity)
  virtual bool ModeB() = 0;                         // 0x108ac00: [0xb220430] == 3 (inside 0x1456a40 / 0x1456ab0)
  virtual const DodgeGroundEntry& GroundEntry(int32_t type) = 0;  // 0x1086f00([cache+0x168], type)
  virtual const void* Entity(uint32_t id) = 0;      // 0x28a8970(&id), null when gone
  virtual Vec3 Forward() = 0;                       // [[this+0x10]] row 2 (0xa019980 without a transform)
  virtual Vec3 Position() = 0;                      // 0x378800([this+0x10]): row 3
  virtual Vec3 EntityPos(const void* entity) = 0;   // 0x378800(entity)
  virtual uint64_t Tag(const char* name) = 0;       // 0x3505f00
  virtual void CameraModes() = 0;                   // [cache+0x108] +0x80 = 1, +0x84 = 2, unchecked
  virtual bool HasInterpolator() = 0;               // [cache+0xe8] != null
  virtual void InterpolatorDir(const Vec3& dir) = 0;  // [cache+0xe8] +0x490 = dir, +0x49c = 1
  virtual void Cache1e8Enter() = 0;                 // 0xfb7150([cache+0x1e8]), unchecked
  virtual Vec3 ActorPosition() = 0;                 // Driver_ActorPosition 0x29ba760
  virtual void Cache1e8Position(const Vec3& p) = 0;  // 0xfb71a0([cache+0x1e8], &p)
  virtual void Cache208Enter() = 0;                 // 0xfc6630([cache+0x208], 1, 0, 0), unchecked
  virtual const void* CounterOwner(const void* entity) = 0;  // as RollProcCalls
  virtual void Lock(const void* entity) = 0;        // 0xf272a0([cache+0x1a8], entity, 0x80000, -1, -1, 9)
  // 0xf698d0([cache+0x118], id, 0x37519912, &.data 0x99e8164, 0x99e8168, 0x99e816c)
  virtual void Track(uint32_t id) = 0;
  virtual void Notify(uint32_t id) = 0;             // 0xaa1c30([cache+0x300], 9, 0x443d4d0d, id)
  virtual void DodgeHint(const Vec3& dir) = 0;      // 0x108a800([cache+0x168], &dir): manager +0x1d3c, unchecked
  // CheckTransitions (TM = [this+0x110])
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual bool GraphA0() = 0;                       // [cache+0x50] +0xa0 bit 0
  virtual bool GraphA8() = 0;                       // [cache+0x50] +0xa8 bit 0
  virtual const mover::MoverStandard& Mover() = 0;  // [cache+0xf8]
  virtual const RollProc& Proc() = 0;               // the HeroStateRoll processor (0x3674340([this+0x48]), or the
                                                    // actor's 0xb248220 component), unchecked
  virtual float GraphRate() = 0;                    // 0x28cc700([cache+0x50], 0)
  virtual bool Tm660() = 0;                         // 0x1138830(tm): 0x29bd7b0(tm +0x660) and 0xf0ded0(it) != null
  virtual bool TmVf15() = 0;                        // TM vf+0x78()
  virtual bool Parry() = 0;                         // TM vf+0xf8(0)
  virtual bool Roll(uint32_t flags) = 0;            // TM vf+0xc8(0.2, null, flags) TransitionRoll
  virtual float TimeInState() = 0;                  // State_TimeInState 0x3673d70(this)
  virtual bool JumpPressed(float window) = 0;       // 0x1056720([cache+0x68], 0xd69724b0, window, 0, 0)
  // TM vf+0xe0 TransitionJump(0.2, &dir, 0, 1, null, null, -1, -1)
  virtual bool Jump(const Vec3& dir) = 0;
  virtual void JumpConsume() = 0;                   // 0x1056b90([cache+0x68], 0xd69724b0, 0.0, 0, 0)
  virtual bool GroundJump() = 0;                    // TM vf+0x2a8(0, 0x22, null, null, 0.2) TransitionGroundJump
  virtual bool HasGraph() = 0;                      // [cache+0x50] != null
  virtual bool HasCombat() = 0;                     // [cache+0xd8] != null
  virtual bool Q115dfb0() = 0;                      // 0x115dfb0([cache+0xd8])
  virtual bool Q115c720() = 0;                      // 0x115c720([cache+0xd8])
  virtual bool Q115dd50() = 0;                      // 0x115dd50([cache+0xd8])
  virtual bool Alerted() = 0;                       // [cache+0x128] +0x68 != 0, false without
  virtual bool StrafeStand(bool alerted) = 0;       // TM vf+0x6f0 with 0x1134ec0's data and +0x10 = alerted
  // 0x11a0de0(this, &w, allow, &q): mover +0x6dc < 0 ? 0x119fb80 : 0x11a0420.
  virtual bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest& q) = 0;
  // OnExit
  virtual void BaseLocalOnExit() = 0;               // HeroStateBaseLocal_OnExit 0x119f330
  virtual bool HasCamera() = 0;                     // [cache+0x108] != null
  virtual void CameraRelease() = 0;                 // 0x1060870([cache+0x108], 1, 0, 0)
  virtual bool HasCache1e8() = 0;                   // [cache+0x1e8] != null
  virtual void Cache1e8Exit() = 0;                  // 0xfb6360, 0xfb6380([cache+0x1e8])
  virtual bool HasCache208() = 0;                   // [cache+0x208] != null
  virtual void Cache208Exit() = 0;                  // 0xfc5da0([cache+0x208])
  virtual bool HasTrack() = 0;                      // [cache+0x118] != null
  virtual void TrackEnd() = 0;                      // 0xf677a0([cache+0x118])
  virtual bool HasDodgeManager() = 0;               // [cache+0x168] != null
  virtual void DodgeHintClear() = 0;                // 0x1085cb0([cache+0x168])
  virtual bool HasLock() = 0;                       // [cache+0x1a8] != null
  virtual uint32_t LockedTarget() = 0;              // *0xf27050([cache+0x1a8], &tmp, 1)
  virtual float LockTime() = 0;                     // 0xf27020([cache+0x1a8]) +0x1c
  virtual void LockSet(float t) = 0;                // 0xf271f0([cache+0x1a8], t)
  virtual void LockClear(uint32_t flags) = 0;       // 0xf26f00([cache+0x1a8], flags)
  virtual void GraphStop() = 0;                     // 0x28ce590([cache+0x50], 0.0, 0)
  virtual void Cache300(uint32_t a, float b) = 0;   // [cache+0x300] vf+0x58(a, b), unchecked
  // motion
  virtual void TmMinTime(float t) = 0;              // 0x113a470(tm, t): tm +0x9c = max([0x99e7aac], t)
  virtual uint32_t ClipHandle() = 0;                // Handle_Get 0x28d2480([cache+0x50]+0x70, &h, 0)
  virtual const uint8_t* Lookup(uint32_t h) = 0;    // EntityRegistry_Lookup 0x28b6720(0xba9da60, h); +0x400 its length
  virtual void ConfigBegin(const uint8_t* clip) = 0;  // EntityConfig_Begin 0x3256630(&cfg, actor, clip, 0, 1e30)
  virtual float ConfigFloat(uint32_t key) = 0;      // EntityConfig_Float 0x3256e90(&cfg, key)
  virtual Vec3 RootDelta(float t0, float t1) = 0;   // 0x28cbd60([cache+0x50], &out, t0, t1): out +0x14
  virtual Vec3 RootTotal() = 0;                     // 0x28cbcf0([cache+0x50], &out): out +0x14
  virtual float ActorValue(uint32_t hash) = 0;      // 0x3256ed0(actor, hash, 0)
  virtual float ClipRange(const uint8_t* clip, uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, clip, key)
  virtual void DodgeContinue() = 0;                 // HeroDodgeManager_Continue 0x1089220([cache+0x168])
  virtual float DebugValue(uint32_t key) = 0;       // 0x2daf300(.data 0x9f97420, key)
  virtual Quat MoverTurn() = 0;                     // 0x35137d0([cache+0xf8], &q)
  virtual void TrackFacing(Vec3* dir, Vec3* facing) = 0;  // 0xf31e30(actor, dir, facing, 1, 0, 0, 0, 0.7, 0)
  virtual Vec3 FrameRootMove() = 0;                 // [cache+0x50] +0x54c (+0x538 +0x14)
  virtual const Mat4* ActorMatrix() = 0;            // [actor], null without (0xa019980 then)
  virtual void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], ...)
  virtual void DropoffDirection(const Vec3& disp) = 0;  // 0xf0cb50(actor, &disp)
  virtual bool DropEdge() = 0;                      // 0xf0c660(actor, &dist, &height, 1.0, 4.0)
  virtual void MessageBegin(uint64_t type) = 0;     // 0x3133b60(&msg, 0, 0x20), msg type
  // 0x3505730(&msg, the 0x3093b20 index of hash, v, size)
  virtual void MessageSet(uint32_t hash, const void* v, uint32_t size) = 0;
  virtual void SendMessageA() = 0;                  // StateDriver_SendMessageA 0x3678bf0(this, &msg)
  virtual void UpdateDirection() = 0;               // 0x3536d00(&msg, actor, null)
  virtual float TimeSinceMessage() = 0;             // StateDriver_TimeSinceMessage 0x3678de0
  virtual void SendUpdate() = 0;                    // 0x3678e20(this, &msg)
  // action batch
  virtual void AimUpdate() = 0;                     // 0xf68eb0([cache+0x118], 0)
  virtual float AimYaw() = 0;                       // [cache+0x118] vf+0x58()
  virtual float AimPitch() = 0;                     // [cache+0x118] vf+0x50()
  virtual bool HasCache348() = 0;                   // [cache+0x348] != null
  virtual bool TransitionLocked() = 0;              // 0x1138750([cache+0xb8])
  virtual bool WeaponActive() = 0;                  // 0x115c6e0([cache+0xd0])
  // 0xf8ddb0([cache+0x348], &s) with s (0xf8cfb0) +4 alerted, +5 TransitionLocked, +6 WeaponActive
  virtual void Cache348(bool alerted, bool locked, bool weapon) = 0;
  virtual bool AlertedUnchecked() = 0;              // [[cache+0x128]+0x68] != 0, unchecked
};

void RollOnEnter(RollDriver& d, const RollRequest& r, RollDriverCalls& c);    // vf11 0x12fcac0
bool RollCheckTransitions(RollDriver& d, RollDriverCalls& c);                 // vf12 0x12fcf70
// vf13 0x12fd3e0. toFall: the next state is HeroStateFall (ClassInfo 0xb244ea0).
void RollOnExit(RollDriver& d, bool toFall, RollDriverCalls& c);
void RollClipConfig(RollDriver& d, RollDriverCalls& c);                       // 0x12fdb30
void RollWindow(RollDriver& d, RollDriverCalls& c);                           // 0x12fd8f0
void RollMotion(RollDriver& d, float dt, RollDriverCalls& c);                 // 0x12fe000 (batch +0x00 0x12fd5a0)
void RollAction(RollDriver& d, RollDriverCalls& c);                           // batch ClassInfo +0x18 0x12fd610's body
void RollUpdateMessage(RollDriver& d, RollDriverCalls& c);                    // 0x12fde60

}  // namespace msm2::state
