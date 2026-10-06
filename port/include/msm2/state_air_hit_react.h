// HeroStateAirHitReact, the hero's hit reaction in the air: a HeroStateJump of jump type 0xe that
// TransitionHitReact 0x1115bc0 requests (msm2/state_hit_react.h AirHitReactRequestBase). The processor
// HeroStateAirHitReact (ClassInfo 0xb242c00, 0x4a0 bytes, HeroStateJump below +0x498) plays the reaction class with
// its kDirection and Direction variables; the driver HeroStateAirHitReactLocal (vtable 0x5452cf8, 0x408 bytes, the
// HeroStateJumpLocal record below +0x3a0) flies the hero along the hit (vf56 with its own direction, vf57 turning the
// facing by the clip's root rotation), leaves early for the dodge (B within 0.1 s, the counter breakout time), the
// wall flop (TM vf208) or the dodge roll once the breakout time passed, and lands into HeroStateReactRecover (the
// request's landing class) or JumpLandIdle. RE notes: docs/re/hit-react.md.
//   processor: OnEnter vf11 0x12c0630, OnExit vf13 0x12c09e0, vf22 0x12c0c00, vf24 0x12c0c30, vf31 0x12c0d00 (empty),
//              vf32 0x12c0af0; batches and the rest HeroStateJump's.
//   driver:    OnEnter vf11 0x12c0fb0, vf12 0x12c1cf0, OnExit vf13 0x12c13f0, vf25 0x12c18b0, vf27 0x12c18f0,
//              vf28 0x12c1990, vf56 0x12c1440, vf57 0x12c14a0, vf58 0x12c1e40; batches HeroStateJumpLocal's (Motion
//              0x12f0380, Update 0x12f08d0).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_hit_react.h"
#include "msm2/state_landing.h"
#include "msm2/state_react_recover.h"

namespace msm2::state {

// ---- driver -----------------------------------------------------------------------------------------------

// The driver after its HeroStateJumpLocal record (+0x3a0). Set by OnEnter 0x12c0fb0.
struct AirHitReactTail {
  uint32_t config;     // +0x3a0 [[cache+0x80]+0x1c]: the HeroConfigManager's component id (vf12 / vf25 look it up)
  float c6;            // +0x3a4 request +0xc6 (custom data 0xcf9b0169): TM vf208's argument
  uint32_t handle;     // +0x3a8 id of request +0xca (0x34d2e50): TM vf208's argument
  Vec3 dir;            // +0x3ac the flight direction vf56 takes: `flat`, or the driver's +0x150 normalised
  Vec3 facing;         // +0x3b8 request +0x9c, else `flat`; vf57 turns it
  Vec3 hitDir;         // +0x3c4 UnitVectorUnpack(request +0xc0)
  Vec3 flat;           // +0x3d0 hitDir's x, z normalised, else the actor's forward
  Vec3 f3dc;           // +0x3dc request +0xa8 (the knockdown target's direction)
  uint32_t recover;    // +0x3e8 request +0xb4: the landing class (0: HeroStateJumpLocal's landings)
  uint8_t knockdown;   // +0x3ec request +0xc2 bit 1
  uint8_t knockback;   // +0x3ed request +0xc2 bit 4
  uint8_t keepFacing;  // +0x3ee request +0xc2 bit 2: the recovery keeps the facing and the velocity
  uint8_t useF3dc;     // +0x3ef request +0xc2 bit 7: the recovery faces f3dc
  uint8_t f3f0;        // +0x3f0 request +0xc3 bit 0 (flags bit 8): vf28 sends the landing damage 0x12c2020
  uint8_t pad3f1[3];
  float dodgeTimer;    // +0x3f4 -1; 0.1 when B is pressed, counted down by the input clock while TM vf26 is tried
  int32_t level;       // +0x3f8 request +0xc5
  float breakout;      // +0x3fc the level's DefaultAirReactBreakoutTime: vf25 holds the state until then
  float counter;       // +0x400 the level's DefaultAirReactCounterBreakoutTime, `breakout` when negative
  uint8_t pad404[4];
};
static_assert(sizeof(AirHitReactTail) == 0x408 - 0x3a0 && offsetof(AirHitReactTail, dir) == 0x3ac - 0x3a0 &&
              offsetof(AirHitReactTail, flat) == 0x3d0 - 0x3a0 && offsetof(AirHitReactTail, recover) == 0x3e8 - 0x3a0 &&
              offsetof(AirHitReactTail, dodgeTimer) == 0x3f4 - 0x3a0 && offsetof(AirHitReactTail, counter) == 0x400 - 0x3a0);

// The request bytes the reaction reads (AirHitReactBytes, msm2/state_hit_react.h kAhr*): +0x9c facing, +0xa8 f3dc,
// +0xb4 landing class, +0xb8 kDirection tag, +0xbc combat location, +0xc0 packed direction, +0xc2 flags (u16),
// +0xc4 Direction, +0xc5 level, +0xc6 custom value, +0xca handle.

struct AirHitReactEnterCalls {
  virtual void JumpOnEnter() = 0;                      // HeroStateJumpLocal OnEnter 0x12e82d0(this, request)
  virtual const Mat4& Transform() = 0;                 // [actor], the identity 0xa019980 without
  virtual uint32_t ConfigId() = 0;                     // [[cache+0x80]+0x1c]
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  // [cache+0x258] +0x14ec0 = the 0x20 bytes, +0x1503e = 1, +0x14ee0 = (-1.0, *(u32*)(bytes + 0x24)); bytes +0x24 is a
  // stack byte 0 and three bytes the caller never wrote (the host's are 0).
  virtual void TargetingArm(const uint8_t* bytes) = 0;
  virtual void CameraGroup() = 0;                      // 0x10391f0([cache+0x110])
  virtual const HeroReactConfig& ReactConfig() = 0;    // 0x107df20([cache+0x80])
  virtual void DodgeReset() = 0;                       // 0x108a5f0([cache+0x168])
  // 0x29b9ef0(this, {0x12c2100 ...}) with request +0xc2 bit 9: the landing damage listener.
  virtual void ListenDamage() = 0;
};
// OnEnter vf11 0x12c0fb0 on the driver `d` (its +0x150 the stick direction JumpOnEnter left) and its tail.
void AirHitReactOnEnter(AirMotionDriver& d, AirHitReactTail& t, const uint8_t* request, AirHitReactEnterCalls& c);

struct AirHitReactCheckCalls {
  virtual bool TmB8() = 0;                             // TM vf23 +0xb8 0x1104390 (the queued dodge roll)
  virtual bool DodgePressed() = 0;                     // HeroButtonCache_Pressed([tm+0x60], 0x5f911068, 0.0, 0, 0)
  virtual bool TmVf26() = 0;                           // TM +0xd0 TransitionDodgeToWall 0x11050c0
  virtual float InputDt() = 0;                         // (float) f64 0xc10e700
  virtual bool WallFlop(uint32_t handle, float c6) = 0;  // TM vf208 +0x680 0x112cdc0
  virtual void ConfigLookup(uint32_t id) = 0;          // 0x29bd7b0(&id) then 0x107df20: results unused
  virtual float TimeInState() = 0;                     // State_TimeInState 0x3673d70
  virtual bool Roll(float window, uint32_t flags) = 0;  // TM +0xc8 0x11048d0(window, 0, flags)
};
// vf12 0x12c1cf0 before its tail call of JumpLocal_CheckTransitions 0x12e8950: true when it left.
bool AirHitReactCheck(AirHitReactTail& t, AirHitReactCheckCalls& c);

struct AirHitReactExitCalls {
  virtual void JumpOnExit() = 0;                       // HeroStateJumpLocal OnExit 0x12e8050(this, next)
  virtual void TargetingClear() = 0;                   // [cache+0x258] +0x1503e = 0 when set
  virtual void CameraGroupLeave() = 0;                 // 0x10391c0([cache+0x110]) when set
};
void AirHitReactOnExit(AirHitReactExitCalls& c);       // OnExit vf13 0x12c13f0

// vf25 0x12c18b0 (after a config lookup whose result it ignores): time in state <= the breakout time (or unordered).
bool AirHitReactVf25(const AirHitReactTail& t, float timeInState);

struct AirHitReactVf27Calls {
  virtual bool LandingAnim() = 0;                      // processor +0x474 bit 6 (0x119f3f0)
  virtual bool Vf25() = 0;                             // the driver's vf25 (AirHitReactVf25)
  virtual const HeroObj50& Graph() = 0;                // [cache+0x50]
  virtual bool Dive() = 0;                             // the driver's vf19 0x12e9910 (JumpLocalDive)
  virtual bool JumpVf27() = 0;                         // HeroStateJumpLocal vf27 0x12e9f30
};
// vf27 0x12c18f0. A knockback with a landing class waits out vf25 and the graph's layer 0; from level 5 a dive sets
// +0x374.
bool AirHitReactVf27(JumpLocal& d, const AirHitReactTail& t, AirHitReactVf27Calls& c);

struct AirHitReactVf28Calls {
  virtual const MoverStandard& Mover() = 0;            // [cache+0xf8]
  virtual const Mat4* Transform() = 0;                 // [actor], null without (vf28 then reads .data 0xac3cc64)
  virtual uint32_t JumpLandIdleTypeId() = 0;           // 0x1365e90's type id (global 0xb250bc0's)
  virtual bool RequestJumpLandIdle(const JumpLandIdleData& d) = 0;  // [drv+0x48] vf+0x50(0xb250bc0, &d)
  virtual uint32_t ReactRecoverTypeId() = 0;           // 0x11cb0f0's type id
  virtual bool RequestReactRecover(const ReactRecoverRequest& r) = 0;  // [drv+0x48] vf+0x50(0xb231c00, &r)
  // 0x12c2020(this, &mover +0x160, &mover +0x16c): the landing damage when c6 > 0 (none from the host's packets).
  virtual void LandingDamage(const Vec3& pos, const Vec3& normal) = 0;
  virtual bool JumpLanding() = 0;                      // HeroStateJumpLocal vf28 0x12ea100
};
// vf28 0x12c1990: with a landing class, JumpLandIdle (no knockdown or knockback) or HeroStateReactRecover with the
// mover's velocity off the ground normal; without one, HeroStateJumpLocal's landing.
bool AirHitReactVf28(const JumpLocal& d, const AirHitReactTail& t, AirHitReactVf28Calls& c);

// vf57 0x12c14a0: the facing. On the first frame (time in state 0) `facing` becomes the actor's forward turned by
// the rotation from the clip's root direction (graph record, in the actor frame) to `flat`; every frame it turns by
// the graph's frame root rotation.
struct AirHitReactVf57Calls {
  virtual float TimeInState() = 0;                     // State_TimeInState 0x3673d70
  virtual GraphRootMotion ClipFacing() = 0;            // 0x28ccad0([cache+0x50], &out): +0x14 the root direction
  virtual const Mat4& Transform() = 0;                 // [actor], the identity 0xa019980 without
  virtual Quat FrameRoot() = 0;                        // [cache+0x50] +0x53c
};
Vec3 AirHitReactVf57(AirHitReactTail& t, AirHitReactVf57Calls& c);

// vf58 0x12c1e40: the facing of +0x144 is kept while the initial air velocity direction +0x198 is non-zero.
bool AirHitReactVf58(const AirMotionDriver& d);

// vf41 0x12eb300 of a HeroStateAirHitReactLocal (port/state/air_motion.cpp): the base air motion with vf56 0x12c1440
// (the base displacement along +0x3ac at magnitude 1), vf57 (AirHitReactVf57) and vf58 (AirHitReactVf58).
void AirMotionHitReact(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       AirHitReactVf57Calls& calls);

// ---- processor --------------------------------------------------------------------------------------------

struct AirHitReactProcTail {   // processor +0x498
  int32_t level;               // +0x498 request +0xc5
  uint8_t knockdown;           // +0x49c request +0xc2 bit 1
  uint8_t knockback;           // +0x49d request +0xc2 bit 4: vf24 holds the rate floor at 1 near the clip's end
  uint8_t f49e;                // +0x49e 0
  uint8_t pad49f;
};
static_assert(sizeof(AirHitReactProcTail) == 0x4a0 - 0x498);

struct AirHitReactProcEnterCalls {
  virtual void GraphRestart() = 0;                     // 0x28cb150([cache+0x50], 0)
  virtual void ActorFlag11() = 0;                      // 0xf12750(actor, 0x11, 1.0, -1.0) (request +0xc2 bit 3)
  // 0xf13f40(the actor's component 0xb1f1400 or null, 1.0, 3.5, 0.5, 2.0, 0) (request +0xc2 bits 3 and 5).
  virtual void KnockdownComponent() = 0;
  virtual void SetGraphInt(uint32_t name, int32_t value) = 0;  // 0x28ceaf0([cache+0x50], name, value)
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;  // 0x28ce990([cache+0x50], name, value)
  virtual void CombatLocation(uint32_t value) = 0;     // 0xfbb0a0([cache+0x1f0], value) (request +0xbc non-zero)
  virtual void MacroSet(uint32_t bits) = 0;            // [cache+0xa8] vf+0x50
  virtual void JumpOnEnter() = 0;                      // HeroStateJump OnEnter 0x12db620(this, request)
  // 0x103bb90([cache+0x110], ...) with the graph's current clip, when the camera group and the clip exist.
  virtual void CameraGroupEnter(const uint8_t* handle) = 0;
  virtual void Targeting2c8(bool on) = 0;              // 0x1098330([cache+0x2c8], on) when it exists
  virtual void StartedEvent(int32_t level) = 0;        // 0x2a3eea0(0xbb51c20, 0xe7481ee0, id, ...) +0x138 = level
  virtual void BodySize() = 0;                         // 0x10bb290([cache+0xf0], 0x107c610([cache+0x80], 7))
  virtual void Listen() = 0;                           // 0x29b9ef0(this, {0x12c0f50 (an empty handler) ...})
};
// OnEnter vf11 0x12c0630. directionVar: 0x307b620("Direction", 0xedb88320) (.data 0xb242cf4).
void AirHitReactProcOnEnter(AirHitReactProcTail& p, const uint8_t* request, uint32_t directionVar,
                            AirHitReactProcEnterCalls& c);

struct AirHitReactProcExitCalls {
  virtual void JumpOnExit() = 0;                       // HeroStateJump OnExit 0x12dc930(this, next, data)
  virtual void ActorFlag11Clear() = 0;                 // 0xf12870(actor)
  virtual bool NextIsRecover() = 0;                    // next != null and ClassInfo_IsA(next, 0xb231c00)
  virtual bool CurrentClip(uint32_t* id) = 0;          // the graph's +0x70 clip (0x28d2480, 0x28b6720): its id
  virtual void CameraGroupLeave() = 0;                 // 0x103c310([cache+0x110], 1, 0, -1.0) when it exists
  virtual void Targeting2c8(bool on) = 0;              // 0x1098330([cache+0x2c8], on) when it exists
  virtual void Actor9d8840() = 0;                      // 0x9d8840(actor)
  virtual void MacroClear(uint32_t bits) = 0;          // [cache+0xa8] vf+0x58 when it exists
  virtual void BodySizeClear() = 0;                    // 0x10ba890([cache+0xf0]) when it exists
};
// OnExit vf13 0x12c09e0. nextAnim: the next state's request +0x24 (the recovery's class) when there is one.
void AirHitReactProcOnExit(const uint8_t* nextRequest, AirHitReactProcExitCalls& c);

// vf22 0x12c0c00: 0.333 above level 3, else 0.8.
float AirHitReactProcVf22(const AirHitReactProcTail& p);

struct AirHitReactProcVf24Calls {
  virtual float TimeInState() = 0;                     // State_TimeInState 0x3673d70
  virtual float GraphPhase() = 0;                      // 0x28cc7a0([cache+0x50], 0)
  virtual float GraphDuration() = 0;                   // 0x28cc330([cache+0x50], 0)
};
// vf24 0x12c0c30: 1 for a knockback whose clip ends within (1 - time in state); else 0.05 above level 3, else 0.4.
float AirHitReactProcVf24(const AirHitReactProcTail& p, AirHitReactProcVf24Calls& c);

struct AirHitReactProcVf32Calls {
  // 0x3093b20(msg def +0x10, hash) and 0x35051c0(msg, index, dst, 4): false when missing or unread.
  virtual bool MessageField(uint32_t hash, float* dst) = 0;
  virtual void SetGraphFloat(uint32_t name, float v) = 0;  // 0x28cebc0([cache+0x50], name, v)
};
// vf32 0x12c0af0: the aim message's yaw and pitch as the graph's 0xb9381d66 and 0x9de5bef1 (0..1).
void AirHitReactProcVf32(AirHitReactProcVf32Calls& c);

}  // namespace msm2::state
