// HeroStateAnimMotion: a state that plays one clip and leaves at its ranges, and HeroStateRollLand on it
// (docs/re/abilities/landing.md). Processor vtables HeroStateAnimMotion / HeroStateRollLand, drivers
// HeroStateAnimMotionLocal / HeroStateRollLandLocal (data/re/vtables.tsv).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_jump_land.h"
#include "msm2/state_landing.h"

namespace msm2::state {

// A clip instance (EntityRegistry_Lookup 0x28b6720): its first word is its id, +0x400 its length.
using Clip = const uint8_t*;

// Processor callees; [cache] is the processor's +0xf0, the graph [cache+0x50].
struct AnimMotionProcEnv {
  virtual void BaseOnEnter() = 0;                                // State_OnEnter 0x3673ab0
  virtual void BaseOnExit() = 0;                                 // StateProcessorBase vf13 0x3674a80
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;   // 0x28ce990(graph, name, value)
  virtual void SetGraphFloat(uint32_t name, float value) = 0;    // 0x28cebc0(graph, name, value)
  virtual void GraphRequest(uint32_t anim) = 0;                  // AnimGraph_Request 0x28c7080(graph, &out, anim, 0, -1.0, 0)
  virtual void SetGraphRate(float rate) = 0;                     // 0x28ce590(graph, rate, 0)
  virtual uint8_t* Mover() = 0;                                  // [cache+0xf8]

  virtual void InitProcessor() = 0;                              // HeroState_InitProcessor 0x119deb0
  virtual void SetFlag(uint32_t bit) = 0;                        // [cache+0xa8] vf10 (+0x50), unchecked
  virtual void ClearFlag(uint32_t bit) = 0;                      // [cache+0xa8] vf11 (+0x58), when it exists
  virtual void SetProcFlags(uint32_t flags) = 0;                 // HeroState_SetProcFlags 0x119e120
  // 0x2a3eea0(0xbb51c20, 0xaf820ebb, *0x29ba730(state), 0, 0, 0, 0, 0, 1, 0.0, 0.0, 0, 0), placed by 0x36ea610 at
  // the actor's position with BasisFromDirectionY 0x311e700(mover +0x370, actor +0x20).
  virtual void LandEffect() = 0;
  virtual void GraphRestart() = 0;                               // 0x28cb150(graph, 0)
  virtual void CacheB8() = 0;                                    // [cache+0xb8] vf+0x828, when it exists
  virtual bool NextIsA(uint32_t classInfo) = 0;                  // ClassInfo_IsA 0x29ba530(next, classInfo)
  virtual bool HasGraph() = 0;                                   // [cache+0x50]
  virtual float GraphTime7a0() = 0;                              // 0x28cc7a0(graph, 0)
  virtual void SetGraphTime(float t) = 0;                        // 0x28ce770(graph, t, 0)
  virtual void Event(uint32_t hash) = 0;                         // 0x2a3eea0(0xbb51c20, hash, *0x29ba730(state), ...)
};

void AnimMotionProcOnEnter(const AnimMotionData& d, AnimMotionProcEnv& env);  // vf11 0x12c4760
void AnimMotionProcOnExit(AnimMotionProcEnv& env);                            // vf13 0x12c48a0
void RollLandProcReset(AnimMotionProcEnv& env);                               // vf10 0x12fc160
void RollLandProcOnExit(bool next, AnimMotionProcEnv& env);                   // vf13 0x12fc340

struct AnimMotionDriver {
  uint8_t local[0xf0];  // HeroStateLocal driver
  uint64_t updateTag;   // +0xf0 0x3505f00("HeroStateAnimMotionUpdate")
  uint64_t actionTag;   // +0xf8 0x3505f00("HeroStateAnimMotionAction")
  uint8_t local100[0x40];
  Vec3 f140;            // +0x140 data +0x74; its y less the actor's is the JumpLand fall
  Vec3 f14c;            // +0x14c data +0x68
  uint32_t jumpAnim;    // +0x158 the clip's 0x4e54fa8f event anim (AllowJumpTransitionEvent +0x144)
  uint32_t landAnim;    // +0x15c the JumpLand anim when set
  uint32_t anim;        // +0x160 data +0x24, or the graph's current clip
  uint32_t idleAnim;    // +0x164 the clip's 0x372bbe14 event anim (AllowIdleTransitionEvent +0x144)
  float runFrom;        // +0x168 the clip's 0x4e54fa8f range start, else its end
  float end;            // +0x16c the clip's 0x3bff28c9 range (1e30 when negative or unread)
  float idleFrom;       // +0x170 the clip's 0x372bbe14 range start, else its length
  uint8_t run6;         // +0x174 data flag 4: Run in mode 6
  uint8_t idleClip;     // +0x175 event +0x149: Idle plays this state's anim
  uint8_t idleArg;      // +0x176 event +0x148
  uint8_t run2;         // +0x177 data flag 8: Run in mode 2
  uint8_t runEvent;     // +0x178 a run event came
  uint8_t waitEnd;      // +0x179 data flag 1: nothing before the clip's end
  uint8_t noFall;       // +0x17a data flag 0x10
  uint8_t jumpLand;     // +0x17b data flag 0x80: JumpLand when the checks before it pass
  uint8_t f17c;         // +0x17c data flag 0x100: JumpLand data +0x5a
  uint8_t f17d, f17e;   // +0x17d
  uint8_t pad17f;
};
static_assert(offsetof(AnimMotionDriver, f140) == 0x140 && offsetof(AnimMotionDriver, jumpAnim) == 0x158 &&
              offsetof(AnimMotionDriver, idleFrom) == 0x170 && offsetof(AnimMotionDriver, f17c) == 0x17c &&
              sizeof(AnimMotionDriver) == 0x180);

struct RollLandDriver {
  AnimMotionDriver am;
  uint32_t eventAnim;  // +0x180 the 0x2d62526c event's anim
  uint8_t pad184[4];
  uint8_t eventJump;   // +0x188 the 0x2d62526c event came
  uint8_t events;      // +0x189 the clip has the 0x2d62526c range
  uint8_t jumpEvent;   // +0x18a a jump event set the anim
  uint8_t pad18b[5];
};
static_assert(offsetof(RollLandDriver, eventAnim) == 0x180 && offsetof(RollLandDriver, jumpEvent) == 0x18a &&
              sizeof(RollLandDriver) == 0x190);

// The fields of an AllowJumpTransitionEvent / AllowIdleTransitionEvent decoded from a clip range's payload, or the
// constructor's defaults without one.
struct ClipEventFields {
  uint32_t anim;  // +0x144
  uint8_t f148;   // +0x148
  uint8_t f149;   // +0x149
};

// Driver callees; [cache] is the driver's +0x128, the graph [cache+0x50], the TM +0x110.
struct AnimMotionEnv : LandTmEnv {
  virtual void BaseOnEnter() = 0;                    // StateDriverBase vf11 0x3678b70
  virtual uint64_t Tag(const char* name) = 0;        // 0x3505f00
  virtual uint32_t GraphClip(uint32_t anim) = 0;     // 0x28ce180(graph, &h, anim, 0)
  virtual uint32_t GraphCurrent() = 0;               // Handle_Get 0x28d2480(graph +0x70, &h, 0)
  virtual Clip Lookup(uint32_t h) = 0;               // EntityRegistry_Lookup 0x28b6720(0xba9da60, h)
  virtual void ClipSetVar(Clip c, uint32_t name, uint32_t value) = 0;  // 0x28f3b50(0x7de3e0(c), name, value)
  virtual void ReleaseClip(uint32_t h) = 0;          // 0x28cc150(graph, h)
  virtual uint8_t* Camera() = 0;                     // [cache+0x108], unchecked
  virtual uint8_t* CacheD8() = 0;                    // [cache+0xd8], unchecked
  // 0x29b9ef0 subscriptions, flags 0x10101: 0x12c5b50 (AnimMotionRunEvent) to [0xba46078], 0x12c5b20
  // (AnimMotionIdleEvent) to [0xba46060].
  virtual void Subscribe() = 0;

  virtual float ClipRange(Clip c, uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, c, key)
  // EntityConfig_FindWingsuit 0x3256dd0(actor, c, key): the range's start; its payload decoded (0x309fe10,
  // 0x30a38f0) into the event the key's handler takes. False without the range.
  virtual bool ClipEvent(Clip c, uint32_t key, float* start, ClipEventFields* ev) = 0;

  virtual float GraphTime() = 0;                     // 0x28cc750(graph, 0)
  virtual bool GraphA0() = 0;                        // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                        // graph +0xa8 bit 0
  virtual Vec3 MoverVelocity() = 0;                  // mover vf16 (+0x80)(&v, 1)
  virtual const MoverStandard& Mover() = 0;          // [cache+0xf8]
  virtual Vec3 ActorPosition() = 0;                  // Driver_ActorPosition 0x29ba760
  virtual bool RequestJumpLand(const JumpLandData& d) = 0;  // [drv+0x48] vf+0x50 (0xb246af0, &d)
  virtual bool TmB0Fall(const Vec3& vel, const FallRequest& r) = 0;  // 0x1103dc0 Fall (&vel, 0, &r)
  virtual bool Tm810() = 0;                          // TM +0x810 (0, 0, 0)
  virtual bool Lock128() = 0;                        // [cache+0x128] +0x68 != 0
  virtual bool Tm6f0(const StrafeStandData& s) = 0;  // 0x112e950 StrafeStand
  virtual bool Tm270() = 0;                          // 0x110dd50 WebYank
  virtual bool Indoors() = 0;                        // 0x11389b0(tm)
  // TM +0x2a8 TransitionGroundJump 0x110f620(type, flags, no direction, data, 0.2)
  virtual bool Tm2a8(uint8_t type, uint32_t flags, const SwingJumpData* data) = 0;

  virtual void DriverVf19(Clip c) = 0;               // driver +0x98
  virtual bool DriverVf20(bool ended, float t) = 0;  // driver +0xa0
  virtual bool DriverVf21() = 0;                     // driver +0xa8
  virtual bool DriverVf22() = 0;                     // driver +0xb0
  virtual bool DriverVf23(bool a) = 0;               // driver +0xb8

  virtual void InitDriver() = 0;                     // HeroStateLocal_InitDriver 0x119f2a0
  virtual void BaseLocalOnExit() = 0;                // HeroStateBaseLocal_OnExit 0x119f330
  virtual void CameraTag(const char* name) = 0;      // 0x1062590([cache+0x108], name)
  // 0x29b9ef0 subscriptions, flags 0x10101: 0x12fc9e0 (RollLandJumpEvent) to [0xba46048], 0x12fca00
  // (RollLandEvent) to [0xba80238] and [0xba80248].
  virtual void SubscribeRollLand() = 0;
};

void AnimMotionDriverOnEnter(AnimMotionDriver& d, const AnimMotionData& data, AnimMotionEnv& env);  // vf11 0x12c4bc0
bool AnimMotionCheckTransitions(AnimMotionDriver& d, const LandGlobals& g, AnimMotionEnv& env);    // vf12 0x12c4ee0
void AnimMotionVf19(AnimMotionDriver& d, Clip c, AnimMotionEnv& env);                              // 0x12c53a0
inline bool AnimMotionVf20(const AnimMotionDriver& d, bool ended, float t) {                       // 0x12c55f0
  return ended || sf(t) >= sf(d.runFrom);
}
bool AnimMotionVf22(const AnimMotionDriver& d, AnimMotionEnv& env);                                // 0x12c5620
bool AnimMotionVf23(const AnimMotionDriver& d, bool a, AnimMotionEnv& env);                        // 0x12c5680
void AnimMotionRunEvent(AnimMotionDriver& d, uint8_t e138, uint8_t e139);                          // 0x12c5b50
void AnimMotionIdleEvent(AnimMotionDriver& d, uint32_t e144, uint8_t e148, uint8_t e149);          // 0x12c5b20

// Per-frame message phases shared by AnimMotionLocal and RollLandLocal (ClassInfo batches 12fc8c0/12fc930).
struct AnimMotionRoot {
  Quat q;
  Vec3 t;
};
struct AnimMotionFrameEnv {
  virtual ~AnimMotionFrameEnv() = default;
  virtual bool DropEdge(float* distance) = 0;  // f0c660(actor, distance, height, 2, 11.5)
  virtual const Mat4* ActorMatrix() = 0;       // [actor], identity without
  virtual AnimMotionRoot FrameRoot() = 0;     // graph +0x538
  virtual AnimMotionRoot RootFromStart() = 0; // graph +0x5b0
  virtual bool GraphA0() = 0;
  virtual bool GraphA8() = 0;
  virtual void ClipClock(float* previous, float* phase, float* length) = 0; // current instance +3f0/+3f4/+400
  virtual void MessageBegin(uint64_t type) = 0;
  virtual void MessageSet(uint32_t hash, const void* value, uint32_t size) = 0;
  virtual void SendMessageA() = 0;             // 3678bf0
  virtual void PhaseBegin(float dt) = 0;       // 29ba030(driver, b243260, 3, dt)
  virtual float TimeInState() = 0;             // 3673d70
  virtual float TimeSinceMessage() = 0;        // 3678de0
  virtual void UpdateDirection() = 0;          // 3536d00(msg, actor, nullptr)
  virtual void UpdateTime() = 0;               // 3678d40(driver, msg, .05)
  virtual void SendUpdate() = 0;               // 3678e20
};
void AnimMotionPhaseA(const AnimMotionDriver& d, float dt, AnimMotionFrameEnv& env); // 12c5ba0
void AnimMotionPhaseB(const AnimMotionDriver& d, float dt, AnimMotionFrameEnv& env); // 12c62d0

void RollLandDriverReset(RollLandDriver& d, AnimMotionEnv& env);                                   // vf10 0x12fc530
void RollLandDriverOnEnter(RollLandDriver& d, const AnimMotionData& data, AnimMotionEnv& env);     // vf11 0x12fc560
inline void RollLandDriverOnExit(AnimMotionEnv& env) { env.BaseLocalOnExit(); }                    // vf13 0x12fc6b0
void RollLandVf19(RollLandDriver& d, Clip c, AnimMotionEnv& env);                                  // 0x12fc6c0
inline bool RollLandVf20(const RollLandDriver& d, bool ended, float t) {                           // 0x12fc710
  return d.eventJump || AnimMotionVf20(d.am, ended, t);
}
inline bool RollLandVf21(AnimMotionEnv& env) { return env.Tm270(); }                               // 0x12fc740
bool RollLandVf22(const RollLandDriver& d, AnimMotionEnv& env);                                    // 0x12fc780
inline bool RollLandVf23(bool a, AnimMotionEnv& env) { return env.Tm68(a, 0, 0xffffffffu); }           // 0x12fc810
void RollLandJumpEvent(RollLandDriver& d, uint32_t e144);                                          // 0x12fc9e0
// 0x12fca00: an event of `type` (its vf1, read only while `events`) with its +0x144 and +0x138.
void RollLandEvent(RollLandDriver& d, uint32_t type, uint32_t e144, uint8_t e138);

}  // namespace msm2::state
