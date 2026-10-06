// HeroStateHitReact, the hero's hit reaction on the ground: processor HeroStateHitReact (ClassInfo 0xb231600, vtable
// 0x543f0e8, 0x148 bytes) and driver HeroStateHitReactLocal (ClassInfo 0xb231a00, vtable 0x543f278, 0x1a0 bytes), entered
// with TransitionHitReact's HitReactRequest (msm2/state_hit_react.h). The reaction's class plays with its kDirection
// and Direction (hit from the front) graph variables; its root motion moves the hero along the hit's direction (the
// motion message), scaled by the HeroReactConfig level data's DistanceScale until the clip's 0xa2db0e32 actor value;
// it leaves at the clip's transition window or end: React_Knockdown to HeroStateReactRecover (React_Recover), the
// others to Idle. RE notes: docs/re/hit-react.md.
//   processor: vf10 0x11c7a00, OnEnter vf11 0x11c7a90, OnExit vf13 0x11c7e40, vf15 0x11c7db0 (the phase sync, then
//              HeroStateBase vf15 0x119dfd0's motion), vf20 0x11c7fe0 (the level data), vf21 0x11c8050, vf22 0x11c8080
//              (the phases: 0 waits for a ReactTag, 1 plays the clip, 2 the death ragdoll), batch +0x00 0x11c8780.
//   driver:    vf10 0x11c9600, OnEnter vf11 0x11c9650, CheckTransitions vf12 0x11c9910, OnExit vf13 0x11c9890,
//              vf19 0x11c9c20 (HeroHealth's hit-react immunities 2 and 3 for the clip's 0xaeb43c1f time), vf20 0x11c9d10
//              (the motion), batch +0x00 0x11ca560 -> 0x11ca890 (the action message), batch +0x18 0x11ca5d0 (the update
//              message).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/abilities_air_tricks.h"
#include "msm2/math.h"
#include "msm2/state_hit_react.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// ---- processor ----------------------------------------------------------------------------------------------

// +0x141 bits.
constexpr uint8_t kHitReactMacro = 1;     // request flags bit 0
constexpr uint8_t kHitReactLock = 2;      // the EnviroInteract attacker's lock (0x2bd6dd0) is held
constexpr uint8_t kHitReactDying = 4;     // the death ragdoll is due at +0x128
constexpr uint8_t kHitReactRagdoll = 8;   // phase 2 sent its ragdoll event
constexpr uint8_t kHitReactNoClip = 0x10;  // the clip did not resolve

struct HitReactProc {
  uint8_t state[0x100];  // HeroState processor (+0x10 actor, +0xf0 HeroPointerCache)
  // +0x100 0 waits for a ReactTag, 1 plays the clip, 2 the death ragdoll; its flags bit 0 is the change the phase
  // handler consumes, vf10 sets bit 3 (the time is the actor's clock) and its handle (+0x108) *0x29ba730(this).
  abilities::TrickStateValue phase;
  Vec3 dir;              // +0x10c request +0x3f
  int32_t level;         // +0x118 request +0x4e
  uint32_t attacker;     // +0x11c the attacker's id (0x34d2e50 of request +0x23)
  uint32_t anim;         // +0x120 request +0x37
  float rateEnd;         // +0x124 actor value 0xa2db0e32 (1e30 when negative): the clip rate returns to 1 there
  float deathTime;       // +0x128 actor value 0x8b8bf08f (-1)
  float ragdollSpeed;    // +0x12c 0.001: phase 2 ragdolls below this root speed
  uint32_t dirTag;       // +0x130 request +0x3b
  uint32_t deathAnim;    // +0x134 0
  uint32_t deathClip;    // +0x138 0x80000001
  uint32_t headClip;     // +0x13c 0x80000001
  int8_t condition;      // +0x140 request +0x4b (-1: none)
  uint8_t flags;         // +0x141 kHitReact*
  uint8_t pad142[6];
};
static_assert(offsetof(HitReactProc, phase) == 0x100 &&
              offsetof(HitReactProc, level) == 0x118 && offsetof(HitReactProc, rateEnd) == 0x124 &&
              offsetof(HitReactProc, dirTag) == 0x130 && offsetof(HitReactProc, condition) == 0x140 &&
              sizeof(HitReactProc) == 0x148);

struct HitReactProcEnv {
  // vf10
  virtual void InitProcessor() = 0;                 // HeroState_InitProcessor 0x119deb0
  virtual void ProcFlags(uint32_t flags) = 0;       // HeroState_SetProcFlags 0x119e120
  virtual uint32_t StateId() = 0;                   // *0x29ba730(this)
  // OnEnter
  virtual void StateOnEnter() = 0;                  // State_OnEnter 0x3673ab0(this, request)
  virtual void GraphRestart() = 0;                  // 0x28cb150([cache+0x50], 0)
  virtual uint32_t ElevationValue(int8_t index) = 0;  // [[0x9e9ba70] +0x20][index]
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;  // 0x28ce990([cache+0x50], name, value)
  virtual void ActorFlag11() = 0;                   // 0xf12750(actor, 0x11, 1.0, -1.0)
  virtual bool HasCondition() = 0;                  // the actor's Condition (0xc21e5a0) component
  virtual void ConditionApply(int8_t index) = 0;    // 0x346f500(it, index, 0, 1e6)
  virtual void Lock60Hold() = 0;                    // [cache+0x60] vf+0x58(1, 3)
  virtual void CombatKnockdown() = 0;               // [cache+0xd0] vf+0xc8 (level 5)
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // *0x34d2e50(&handle, &tmp)
  virtual bool EnviroLock(uint32_t attacker) = 0;   // 0x2be4170(actor) found: 0x2bd6dd0(it, attacker)
  virtual void MoverFlag20() = 0;                   // [cache+0xf8] +0x77c |= 0x20 when the mover exists
  virtual void MacroSet(uint32_t bits) = 0;         // [cache+0xa8] vf+0x50
  // 0x103bb90([cache+0x110], 0x34d2d20(&attacker), *0x29ba730(this), the graph's current clip id, 0, 1, 0, 0) when
  // the graph, the camera group and the clip exist.
  virtual void CameraGroupEnter(const uint8_t* attacker) = 0;
  virtual void StartedEvent(int32_t level) = 0;     // 0x2a3eea0(0xbb51c20, 0xe7481ee0, id, ...) +0x138 = level
  // OnExit
  virtual void BaseOnExit() = 0;                    // StateProcessorBase vf13 0x3674a80
  virtual void ConditionRemove(int8_t index) = 0;   // 0x346f230(the Condition component, index) when found
  virtual void EnviroUnlock(uint32_t attacker) = 0;  // 0x2be4170(actor) found: 0x2bd7490(it, attacker)
  virtual void ActorFlag11Clear() = 0;              // 0xf12870(actor)
  virtual void Actor347b610() = 0;                  // 0x347b610(actor)
  virtual void MacroClear(uint32_t bits) = 0;       // [cache+0xa8] vf+0x58 when it exists
  virtual void CameraGroupLeave() = 0;              // 0x103c310([cache+0x110], 1, 0, -1.0) when it exists
  virtual void ReleaseClip(uint32_t handle) = 0;    // 0x28cadb0([cache+0x50], handle, 1.0, 0)
  virtual void ReleaseHeadClip(uint32_t handle) = 0;  // the HeadManager's animator: 0x28d1a20 / 0x28caf40
  // vf15
  virtual bool MessageIsAction() = 0;               // [msg] == 0x3505f00("HeroStateHitReactAction")
  // 0x3093b20(msg def +0x10, hash) and 0x35051c0(msg, index, dst, size): false when missing or unread.
  virtual bool MessageField(uint32_t hash, void* dst, uint32_t size) = 0;
  virtual bool MessageDirty(uint32_t hash) = 0;     // 0x3093b20 found and the message's +0x410 + index byte set
  virtual void MessageBase(uint8_t turn) = 0;       // 0x3674ba0(this, msg, turn)
  virtual void HeroMessage() = 0;                   // 0x119e3d0(this, msg)
  // vf20 / vf22
  virtual const HeroReactConfig* ReactConfig() = 0;  // 0x107df20 of the actor's HeroConfigManager (0xb220220)
  virtual bool ReactTagWaits() = 0;                 // the actor's ReactTag: +0x5d clear and its +0x48 entity resolves
  virtual float TimeInState() = 0;                  // State_TimeInState 0x3673d70
  virtual float StateClockNow() = 0;                // 0x3676910's time: the actor's clock (phase flags bit 3)
  virtual uint32_t DirectionVar() = 0;              // 0x307b620("Direction", 0xedb88320)
  virtual void SetGraphInt(uint32_t name, int32_t value) = 0;  // 0x28ceaf0([cache+0x50], name, value)
  virtual uint32_t GraphRequest(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, 0, -1.0, 0)
  virtual bool ClipLive(uint32_t handle) = 0;       // EntityRegistry_Lookup 0x28b6720(0xba9da60, h) != null
  virtual void SetGraphRate(float rate) = 0;        // 0x28ce590([cache+0x50], rate, 0)
  virtual float ActorValue(uint32_t hash) = 0;      // 0x3256ed0(actor, hash, 0)
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  // batch
  virtual void Clock(float dt) = 0;                 // 0x29ba030(this, 0xb231600, 0, dt * +0x18)
  virtual bool MoverF150() = 0;                     // [cache+0xf8] +0x150
  virtual void MoverStop() = 0;                     // 0x3514aa0([cache+0xf8])
};

void HitReactProcReset(HitReactProc& p, HitReactProcEnv& env);                              // vf10 0x11c7a00
void HitReactProcOnEnter(HitReactProc& p, const HitReactRequest& r, HitReactProcEnv& env);   // vf11 0x11c7a90
void HitReactProcOnExit(const HitReactProc& p, HitReactProcEnv& env);                       // vf13 0x11c7e40
void HitReactProcMessage(HitReactProc& p, HitReactProcEnv& env);                            // vf15 0x11c7db0
const HeroReactLevelData* HitReactProcLevelData(const HitReactProc& p, HitReactProcEnv& env);  // vf20 0x11c7fe0
void HitReactProcPhase(HitReactProc& p, HitReactProcEnv& env);                              // vf22 0x11c8080
void HitReactProcBatch(HitReactProc& p, float dt, HitReactProcEnv& env);                    // 0x11c8780's body

// ---- driver -------------------------------------------------------------------------------------------------

struct HitReactDriver {
  uint8_t local[0xf0];      // StateDriverLocal (+0x10 actor, +0x48 the processor's state, +0x110 TM, +0x128 cache)
  uint64_t updateTag;       // +0xf0
  uint64_t actionTag;       // +0xf8
  uint8_t local100[0x40];
  TransitionWindow window;  // +0x140 (vf10 0x1456b20(1e30); the batch resets it from the clip, 0x14563e0)
  Vec3 dir;                 // +0x170 request +0x3f off the actor's up, normalised; the batch turns it with the platform
  Vec3 facing;              // +0x17c request +0x2b, then the facing the motion turns to (platform-turned)
  int32_t level;            // +0x188 request +0x4e
  uint32_t anim;            // +0x18c request +0x37
  uint8_t macro;            // +0x190 request +0x4d bit 0
  uint8_t knockdown;        // +0x191 anim == React_Knockdown
  uint8_t facingRequest;    // +0x192 the facing turns by the graph's facing request (more than [0x99e7e08] deg)
  uint8_t dropCheck;        // +0x193 !(request +0x4d bit 2) and on the ground: drop edges stop the motion
  uint8_t immunitySet;      // +0x194 vf19 ran
  uint8_t immune;           // +0x195 HeroHealth's immunities 2 and 3 are held
  uint8_t airborne;         // +0x196 mover +0x6dc < 0 at the enter
  uint8_t pad197;
  float immuneEnd;          // +0x198 actor value 0xaeb43c1f (1e30 for a knockdown)
};
static_assert(offsetof(HitReactDriver, window) == 0x140 && offsetof(HitReactDriver, dir) == 0x170 &&
              offsetof(HitReactDriver, facing) == 0x17c && offsetof(HitReactDriver, level) == 0x188 &&
              offsetof(HitReactDriver, macro) == 0x190 && offsetof(HitReactDriver, airborne) == 0x196 &&
              offsetof(HitReactDriver, immuneEnd) == 0x198 && sizeof(HitReactDriver) == 0x1a0);

// The graph's root motion record (+0x538): +0x04 the frame's rotation, +0x14 its move.
struct GraphRootMotion {
  Quat rot;
  Vec3 move;
};
// 0x28ccad0(graph, &out): +0x04 a rotation, +0x14 a direction (the clip's facing).
struct GraphFacing {
  Quat rot;
  Vec3 dir;
};
// 0x28c8f30's facing request (the motion's +0x192 turn).
struct GraphFacingRequest {
  Vec3 dir;
  float rate;   // 100000
  float f10;    // 0
  float f14;    // 1e30
  uint16_t f18; // 0x100
  uint8_t f1a;  // 1
};

struct HitReactDriverEnv {
  // vf10 / OnEnter
  virtual void InitDriver() = 0;                    // HeroStateLocal_InitDriver 0x119f2a0
  virtual void BaseOnEnter() = 0;                   // StateDriverBase vf11 0x3678b70(this, request)
  virtual const Mat4& Transform() = 0;              // [actor], the identity 0xa019980 without
  virtual float MoverGroundGap() = 0;               // [cache+0xf8] +0x6dc
  virtual void Combat744() = 0;                     // [cache+0xd8] +0x744 |= 0x44
  virtual void Consume(uint32_t action) = 0;        // HeroButtonCache_Consume 0x1056b90([cache+0x68], action, 0, 0, 0)
  virtual void DodgeReset() = 0;                    // 0x108a5f0([cache+0x168])
  // CheckTransitions
  virtual const HitReactProc& Proc() = 0;           // 0x3674340(drv +0x48)
  virtual bool GraphA0() = 0;                       // [cache+0x50] +0xa0 bit 0
  virtual bool GraphA8() = 0;                       // [cache+0x50] +0xa8 bit 0
  virtual bool Death() = 0;                         // TM +0x6f8 0x112eb90(0x85a6f299, 0)
  virtual bool Swim() = 0;                          // TM +0x700 0x112ede0(0x7855324c, 0, 0)
  virtual Vec3 MoverVelocity() = 0;                 // [cache+0xf8] vf+0x80(&v, 1)
  virtual bool Fall(const Vec3& vel) = 0;           // TM +0xb0 0x1103dc0(&vel, 0, 0)
  virtual bool TmB8() = 0;                          // TM +0xb8 0x1104390()
  virtual float DefaultWindow() = 0;                // .data 0x99e7ab4
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual bool Alerted() = 0;                       // [cache+0x128] +0x68 != 0, false without
  virtual bool StrafeStand(bool alerted) = 0;       // TM +0x6f0 with 0x1134ec0's data, +0x10 alerted
  virtual bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest& q) = 0;  // 0x11a0420
  virtual const HeroReactLevelData* ProcLevelData() = 0;  // the processor's vf20 0x11c7fe0
  virtual bool RequestRecover(uint32_t anim) = 0;   // HeroState_RequestTransition 0x119fac0(0xb231c00, 0x11cb0f0's data)
  virtual bool Idle() = 0;                          // TM +0x68 TransitionIdle(1, 0, 0, 0, -1, 0, 1.0, 0, ...)
  // OnExit / vf19
  virtual bool HasHealth() = 0;                     // [cache+0x90]
  virtual void Immunity(uint32_t bit, bool on) = 0;  // 0xee6940 / 0xee5d60(health, bit)
  virtual void BaseLocalOnExit() = 0;               // HeroStateBaseLocal_OnExit 0x119f330
  virtual float ActorValue(uint32_t hash) = 0;      // 0x3256ed0(actor, hash, 0)
  // motion
  virtual GraphRootMotion RootMotion() = 0;         // [cache+0x50] +0x538
  virtual GraphFacing ClipFacing() = 0;             // 0x28ccad0([cache+0x50], &out)
  virtual float FacingTurnLimit() = 0;              // .data 0x99e7e08 (degrees)
  virtual Vec3 FacingRequest(const GraphFacingRequest& q) = 0;  // 0x28c8f30([cache+0x50], &out, &q)
  virtual void TrackFacing(Vec3* vel, Vec3* facing) = 0;  // 0xf31e30(actor, vel, facing, 0, 0, 0, 0, 0.7, 0)
  virtual void DropoffDirection(const Vec3& v) = 0;  // 0xf0cb50(actor, &v)
  // 0xf0c660(actor, &mag, &out, .data 0x99e7e04, .data 0x99e7e00): a drop ahead.
  virtual bool DropEdge() = 0;
  // batch
  virtual void Clock(int32_t kind, float dt) = 0;   // 0x29ba030(this, 0xb231a00, kind, dt): 0 action, 3 update batch
  virtual Vec3 RiderDir(const Vec3& v) = 0;         // 0x3533ae0(MovingSurfaceRider, &out, actor position, &v)
  virtual void DropoffOverride(const Vec3& dir) = 0;  // [cache+0xe8] +0x490 = dir, +0x49c = 1, when it exists
  virtual void WindowReset() = 0;                   // 0x14563e0(actor, drv +0x140, 0)
  // The action message (drv +0xf8): fields 0xcb86ef8f vel, 0xb37847ee facing, 0x7a248ff0 turn; StateDriver_SendMessageA.
  virtual void SendAction(const Vec3& vel, const Vec3& facing, uint8_t turn) = 0;
  virtual void Combat348() = 0;                     // [cache+0x348] 0xf8ddb0 with the aim / TM / weapon bits, when it exists
  virtual float TimeInState() = 0;                  // State_TimeInState 0x3673d70
  virtual float TimeSinceMessage() = 0;             // StateDriver_TimeSinceMessage 0x3678de0
  virtual void SendUpdate() = 0;                    // 0x3536d00 / 0x3678d40(0.05) / 0x3678e20: the update message
};

void HitReactDriverReset(HitReactDriver& d, HitReactDriverEnv& env);                              // vf10 0x11c9600
void HitReactDriverOnEnter(HitReactDriver& d, const HitReactRequest& r, HitReactDriverEnv& env);   // vf11 0x11c9650
bool HitReactCheckTransitions(HitReactDriver& d, HitReactDriverEnv& env);                         // vf12 0x11c9910
void HitReactDriverOnExit(const HitReactDriver& d, HitReactDriverEnv& env);                       // vf13 0x11c9890
void HitReactDriverImmunity(HitReactDriver& d, HitReactDriverEnv& env);                           // vf19 0x11c9c20
// vf20 0x11c9d10: the frame's velocity, facing and turn flag.
void HitReactMotion(HitReactDriver& d, Vec3* vel, Vec3* facing, uint8_t* turn, HitReactDriverEnv& env);
void HitReactDriverAction(HitReactDriver& d, float dt, HitReactDriverEnv& env);                   // 0x11ca890
void HitReactDriverUpdate(HitReactDriver& d, float dt, HitReactDriverEnv& env);                   // 0x11ca5d0's body

}  // namespace msm2::state
