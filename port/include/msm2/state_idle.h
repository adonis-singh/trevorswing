// HeroStateIdle: standing still, its fidgets and turns (docs/re/abilities/ground-locomotion.md).
// Processor 0xb2503d0 (0x170), vtable 0x5442e18; driver HeroStateIdleLocal 0xb2507c0 (0x180), vtable 0x5443050.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_air.h"

namespace msm2::state {

// HeroStateIdle data (0x3e, padded to 0x40): 0x1361be0 on TransitionData_InitBase 0x3674cd0.
#pragma pack(push, 1)
struct IdleData {
  uint32_t typeId;       // +0x00
  uint8_t size;          // +0x04 0x3e
  uint8_t base05[0x1e];  // +0x05 the TransitionData base (its facing: 0x3674d60); +0x1d..+0x20 not written
  Vec3 facing;           // +0x23 the facing with flags bit 4
  uint32_t anim;         // +0x2f a clip to play first (mode 3 with flags bit 3)
  int8_t stance;         // +0x33 [[0x9e9ba70]+0x20] index of the stance tag, -1: the graph's
  // +0x34: bit 0 random start and blend, 1 f169, 2 the look component's +0x1b4 bit 4, 3 +0x2f is a fidget clip,
  // 4 +0x23 is the facing, 5 f16c, 6 no leg IK, 7 mover +0x77c |= 0xa0.
  uint8_t flags;
  uint8_t f35;           // +0x35 driver +0x17c bit 3: Motion speed 1000 when the start speed is unread
  float speedScale;      // +0x36 driver +0x164, 1.0
  float f3a;             // +0x3a driver +0x16c: the look offsets ease in over (time - this) * 2
  uint8_t pad3e[2];      // +0x3e not written
};
#pragma pack(pop)
static_assert(sizeof(IdleData) == 0x40 && offsetof(IdleData, facing) == 0x23 && offsetof(IdleData, anim) == 0x2f &&
              offsetof(IdleData, flags) == 0x34 && offsetof(IdleData, speedScale) == 0x36);
IdleData MakeIdleData(uint32_t typeId);

// The classes TransitionIdle requests: HeroStateIdle, HeroStateAlertedIdle (combat stance 1 or 2) and
// HeroStateIdleChargeJump (the traversal tracker charging a jump).
constexpr uint32_t kIdleClass = 0xb2503d0, kAlertedIdleClass = 0xb24f340, kIdleChargeJumpClass = 0xb2504c0;

// HeroTransitionManager +0x68 TransitionIdle 0x1103080(tm, force, a3, a4, animFlag, anim, dir, speedScale, a9, a10,
// a11, a12, ease, a14).
struct TransitionIdleArgs {
  bool force;         // vf+0x298's third argument; skips the 0x1138320 gate
  bool a3, a4;        // data flags bits 0, 1
  bool animFlag;      // bit 3, the anim into +0x2f
  uint32_t anim;      // -1: 0xc4a88e8a
  const Vec3* dir;    // 0x1361f90: +0x23 and bit 4
  float speedScale;   // +0x36
  bool a9, a10;       // bits 2, 5
  bool a11;           // bit 7; with it bit 6 unless a14 and the goto driver is not done
  bool a12;           // bit 8
  float ease;         // +0x3a
  bool a14;
};

// TransitionIdle's callees; [cache] is TM +0x658.
struct TransitionIdleEnv {
  virtual bool TmA0(uint32_t anim) = 0;            // tm vf+0x2a0(anim) with anim 0
  virtual bool Alerted() = 0;                       // [cache+0x128] +0x68 != 0
  virtual bool TmA298(uint32_t anim, bool force) = 0;  // tm vf+0x298
  virtual bool Gate() = 0;                          // 0x1138320(tm)
  virtual float TrackerCharge() = 0;                // [cache+0x250] +0x2fc
  virtual bool InChargeJump() = 0;                  // [0xb223c48] set and ClassInfo_IsA 0x29ba530(it, 0xb2504c0)
  virtual const int32_t* CombatStance() = 0;        // [cache+0x2a8] +0x50, null without the component
  virtual bool HasGoto() = 0;                       // [cache+0x2c8]
  virtual uint8_t GotoStance() = 0;                 // 0x30bcfd0([0x9e9ba70], 0x1097d70(goto))
  virtual bool GotoDone() = 0;                      // 0x10981e0(goto)
  virtual bool Request(uint32_t cls, const IdleData& d) = 0;  // [tm+0x50] vf+0x50(cls, &d)
};
// tm7c0: TM +0x7c0; typeId: the IdleData type id, u32 global 0xb25044c.
bool TransitionIdle(const TransitionIdleArgs& a, uint32_t tm7c0, uint32_t typeId, TransitionIdleEnv& env);

// HeroTransitionManager +0x88 0x1103a90(tm, stick, dir): TransitionIdle(1, 0, 0, 1, 0xcfaf971b, dir, 1.0, 0, 0, 0, 0,
// 0.0, 0) toward dir (TM +0x68 when null) once the path is blocked: with a dir, else the stick released (stick: +0x7d4
// under 0x99c1820) or TM +0x84 bit 1. Refused by +0x7c0 bit 4, a probe hit whose directions point apart, and TM
// +0x7d3 bit 0.
struct PathBlockedEnv {
  // 0xf31740([cache+0x250], TM +0x710, &a, &b, 0, 0, 0, 0, 0, 0.7, 0), a and b the direction on the way in.
  virtual bool PathProbe(Vec3* a, Vec3* b) = 0;
  virtual bool Idle(const TransitionIdleArgs& a) = 0;  // tm vf+0x68
};
bool PathBlockedStop(const TransitionManager& tm, bool stick, const Vec3* dir, float stickMin, PathBlockedEnv& env);

struct IdleProc {
  uint8_t base[0x100];    // HeroState processor: +0x10 actor, +0xf0 HeroPointerCache
  uint32_t combat;        // +0x100 [cache+0xd0] 0x3747230 handle id, 0 without
  Vec3 facing;            // +0x104 the turn's facing
  int32_t mode;           // +0x110 0 idle loop, 1 turn to +0x104, 2 fidget, 3 the data's clip
  float fidgetTimer;      // +0x114 until the next fidget
  float timer118;         // +0x118 +0x163 once it runs out
  float clipEnd;          // +0x11c the clip's 0x3bff28c9 range, -1
  float allowIdle;        // +0x120 its 0x372bbe14 range (AllowIdleTransitionEvent), else +0x11c
  float exitEvent;        // +0x124 its 0x1f2f2bea event start, -1
  float f128;             // +0x128 its 0x4ebe743d range, -1
  float pitchRange;       // +0x12c pi/2: graph 0x9de5bef1 = LinearStep(pitch, -this, this)
  float yawRange;         // +0x130 pi: graph 0xb9381d66
  float lookPitchMax;     // +0x134 [0x99c191c] 30 deg
  float lookYawMax;       // +0x138 [0x99c1918] 65 deg
  float pitch;            // +0x13c message 3ecc7218
  float yaw;              // +0x140 message 3cb31d7d
  uint32_t anim;          // +0x144 data +0x2f
  int32_t lastFidget;     // +0x148 the last fidget variant, -1
  int32_t combatFidget;   // +0x14c the last combat fidget (0xe39ceff0) variant, -1
  uint8_t lastAlt;        // +0x150 the last fidget was the combat stance's
  uint8_t pad151[3];
  uint32_t speedTag;      // +0x154 graph 0x6341694 as last set
  uint32_t stanceTag;     // +0x158 message bed7d58d / data +0x33
  uint32_t playing;       // +0x15c the clip requested last
  uint8_t fidgets;        // +0x160 fidgets on
  uint8_t combatFidgets;  // +0x161
  uint8_t altFidgets;     // +0x162 also the combat stance's fidget set
  uint8_t timerDone;      // +0x163
  uint8_t noFidget;       // +0x164
  uint8_t played;         // +0x165
  uint8_t exitBlocked;    // +0x166 the 0x1f2f2bea event's +0x138 is 0; event 0x1361df0 likewise
  uint8_t noLegIk;        // +0x167 data bit 6
  uint8_t moverFlags;     // +0x168 data bit 7
  uint8_t f169;           // +0x169 data bit 1
  uint8_t randomStart;    // +0x16a data bit 0
  uint8_t blendOnce;      // +0x16b data bit 0: vf26 gives 0 once
  uint8_t f16c;           // +0x16c data bit 5
  uint8_t pad16d[3];
};
static_assert(offsetof(IdleProc, mode) == 0x110 && offsetof(IdleProc, pitchRange) == 0x12c &&
              offsetof(IdleProc, anim) == 0x144 && offsetof(IdleProc, speedTag) == 0x154 &&
              offsetof(IdleProc, fidgets) == 0x160 && offsetof(IdleProc, f16c) == 0x16c && sizeof(IdleProc) == 0x170);

// .data the processor reads.
struct IdleGlobals {
  float lookPitchMax;  // 0x99c191c
  float lookYawMax;    // 0x99c1918
};

// Callees of the processor; [cache] is +0xf0, the graph [cache+0x50], the combat component [cache+0xd0], the mover
// [cache+0xf8], the leg IK [cache+0x318]. Clips are 0x28ce180 handles: the instance 0x28b6720(0xba9da60, h).
struct IdleProcEnv {
  virtual void InitProcessor() = 0;            // HeroState_InitProcessor 0x119deb0
  virtual void SetProcFlags(uint32_t f) = 0;   // 0x119e120
  virtual void SubscribeEvent() = 0;           // 0x29b9ef0: handler 0x1361df0 (IdleEvent), key [0xba46078], 0x10101
  virtual void BaseOnEnter() = 0;              // State_OnEnter 0x3673ab0
  virtual void BaseOnExit() = 0;               // 0x3674a80
  virtual void IsClass() = 0;                  // 0x3673f60(proc, data, 0xb2503d0), result unused
  virtual void Hook320(bool enter) = 0;        // [cache+0x320] when set: enter 0xb9fd60, exit 0xb9fd10
  virtual Vec3 DataFacing(const IdleData& d) = 0;  // 0x3674d60: the base data's facing
  virtual bool IsFidgetClip(uint32_t anim) = 0;    // 0x3258070(actor, anim, 1)
  virtual uint32_t Random() = 0;               // Xorshift128 0x307ec20
  virtual uint32_t GlobalTag(int32_t i) = 0;   // [[0x9e9ba70]+0x20][i]
  virtual void TraversalEvent(uint32_t h) = 0;  // 0xfbb0a0([cache+0x1f0], h)
  virtual uint32_t CombatHandle() = 0;         // 0x3747230([cache+0xd0], 0): ((+8 & 0x7ff) << 20) | (+0xc & 0xfffff), 0
  virtual void Lock60Set() = 0;                // [cache+0x60] vf+0x58(1, 3) when present
  virtual bool Lock60Has(uint32_t bit) = 0;    // [cache+0x60] vf+0x70(bit), false without
  virtual void CameraTag(uint32_t h) = 0;      // [cache+0x98] +0x6c = h when present
  virtual void Clear2d8() = 0;                 // [cache+0x2d8] +0x240 = -1 when present
  virtual void MoverLimits(float a, float b, float c) = 0;  // 0x3514e50(mover, a, b, c), mover unchecked
  virtual void MoverFlags(bool set) = 0;       // mover +0x77c: set |= 0xa0 (unchecked), else &= ~0xa0 when present
  virtual void MoverHold() = 0;                // with the mover and its +0x150 0: 0x3514aa0(mover)
  virtual bool Busy2b8() = 0;                  // 0x1091290([cache+0x2b8])
  virtual bool Global9937b60() = 0;            // 0xa8e4d0(0x9937b60)
  virtual bool CombatBusy() = 0;               // [cache+0xd0] vf+0x1b0(0), unchecked
  virtual bool CombatCombo() = 0;              // h = 0x3747310(c, 0): 0x115bfa0(c, h) == 0x50bca16a && !0x37473e0(c, h)
  virtual void CombatPlayed() = 0;             // [cache+0xd0] vf+0xc8()
  virtual bool CombatAltFidget(uint32_t* anim) = 0;  // [cache+0xd0] and 0x115c120(it, 0): [[it+0x48]+0x21c]
  virtual bool Combat115b5a0() = 0;            // 0x115b5a0(c)
  virtual int32_t TraversalF50() = 0;          // the actor's 0xb1f0610 component +0x50
  virtual void CombatMode(int32_t mode) = 0;   // c +0x878 = mode, +0x880 = frame 0xc10e708
  virtual float TimeInPhase() = 0;             // State_TimeInPhase 0x3673d20(proc, 0): the graph component's 0x28cc750
  virtual int32_t FidgetIndex(uint32_t anim, int32_t cur) = 0;  // 0x3257a40(actor, anim, cur, 4)
  virtual int32_t FidgetVariants(uint32_t anim, uint8_t* on) = 0;  // 0x32574a0(actor, anim, on, 8): on[0..8)
  virtual void SetPlaying(uint32_t anim) = 0;  // 0x119e380(proc, anim)
  virtual bool AnimOverride() = 0;             // [cache+0xa8] vf+0x60(0x80000000) when present: vf25 gives 0x155b3cff
  virtual const uint8_t* IdleTimesBlock() = 0;  // vf29's config: 0x107db20() + 8, or 0x107d9d0([cache+0x80]) + 0x40 with +0x38

  // graph
  virtual bool HasGraph() = 0;
  virtual uint32_t GraphTag(uint32_t hash) = 0;              // 0x28cc260(graph, hash)
  virtual void SetGraphVar(uint32_t hash, uint32_t v) = 0;   // 0x28ce990(graph, hash, v)
  virtual void SetGraphInt(uint32_t hash, uint32_t v) = 0;   // 0x28ceaf0(graph, hash, v)
  virtual void SetGraphFloat(uint32_t hash, float v) = 0;    // 0x28cebc0(graph, hash, v)
  virtual void SetGraphRate(float rate) = 0;                 // 0x28ce590(graph, rate, 0)
  virtual void SetGraphTime(float t) = 0;                    // 0x28ce770(graph, t, 0)
  virtual void GraphRestart() = 0;                           // 0x28cb150(graph, 0)
  virtual bool GraphA0() = 0;                                // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;                                // graph +0xa8 bit 0
  virtual bool GraphNearEnd() = 0;                           // graph and 0x28cb900(graph, 0.1, 0)
  virtual int32_t GraphVar158(uint32_t hash) = 0;            // 0x28f3ac0(graph +0x158, hash)
  virtual void Graph74(uint32_t keep, uint32_t set) = 0;     // graph +0x74 = (+0x74 & keep) | set
  virtual uint32_t Layer0Class() = 0;  // Handle_Get(graph +0x70) / 0x28d2480: the instance's first word, 0 without
  virtual bool Layer0Range(float r[4]) = 0;  // that instance's +0x3d0..+0x3dc, false without
  virtual uint32_t Request(uint32_t anim, float blend) = 0;  // AnimGraph_Request 0x28c7080(graph, &h, anim, 0, blend, 0)
  virtual bool Instance(uint32_t h) = 0;                     // 0x28b6720(0xba9da60, h) != null
  virtual void InstFlag(uint32_t h, uint32_t hash) = 0;      // 0x28daca0(instance, hash, 1)
  virtual uint32_t GraphClip(uint32_t anim) = 0;             // 0x28ce180(graph, &h, anim, 0)
  virtual bool ClipValid(uint32_t h) = 0;                    // the instance and 0x28d7b40(it, 0) != 0
  virtual void ClipAngle(uint32_t h, float deg) = 0;         // 0x28db050(instance, deg, 0xb26c1350)
  virtual float ClipRange(uint32_t h, uint32_t key) = 0;     // EntityConfig_Range 0x3257000(actor, instance, key)
  // EntityConfig_FindWingsuit 0x3256dd0(actor, instance, key): its +8 start and the decoded event's +0x138.
  virtual bool ClipEvent(uint32_t h, uint32_t key, uint32_t* start, uint8_t* e138) = 0;
  virtual void ReleaseClip(uint32_t h) = 0;                  // 0x28cc150(graph, h)
  virtual bool NoBlend() = 0;                                // 0x14cea00(0xb26b150)

  // leg IK [cache+0x318]
  virtual bool HasIk() = 0;
  virtual bool IkChainOn(uint32_t chain) = 0;                // 0x325eb20(ik, chain)
  virtual void IkChainOff(uint32_t chain) = 0;               // 0x325e720(ik, chain, 0)
  virtual void IkChainSet(uint32_t chain, uint32_t locator) = 0;  // 0x325e780(ik, chain, 1, 1, 0, 0.45, 0.45, locator)
  virtual void IkPelvis(bool on) = 0;                        // on 0x3260850, off 0x32607f0
  virtual const MoverStandard& Mover() = 0;                  // [cache+0xf8], unchecked

  // the message vf15 / vf28 handle: 0x3093b20(msg +0x10, hash) and 0x35051c0(msg, index, dst, size)
  virtual bool MessageField(uint32_t hash, void* dst, uint32_t size) = 0;
  virtual void MessageBase(uint8_t snap) = 0;                // 0x3674ba0(proc, msg, snap): the mover move
  // 0x1459690(actor, yaw, pitch, yawMax, pitchMax, &yaw', &pitch'): the look clamped to the actor's limits.
  virtual void LookClamp(float yaw, float pitch, float yawMax, float pitchMax, float* outYaw, float* outPitch) = 0;
  virtual const Mat4* ActorMatrix() = 0;                     // [actor], null without (0xa019980 then)

  // the processor's own virtuals
  virtual float Vf24(const Vec3& dir) = 0;      // +0xc0 0x1360de0
  virtual uint32_t Vf25(int32_t mode) = 0;      // +0xc8 0x1360fb0
  virtual float Vf26(int32_t mode) = 0;         // +0xd0 0x1361050
  virtual void Vf27(float start) = 0;           // +0xd8 0x1361070
  virtual void Vf28() = 0;                      // +0xe0 0x13615e0 on the same message
  virtual void Vf29(float* a, float* b, float* c, float* d) = 0;  // +0xe8 0x13618f0
  // +0xf0 0x1361910: 0x115ca20(combat, 3), 0x115cb90(combat, 2), combat +0x8f0 |= 1.
  virtual void Vf30() = 0;
  virtual void Vf32() = 0;                      // +0x100 0x11e9750 (empty)
  virtual void Vf22(float dt) = 0;              // +0xb0 0x1360d40
  virtual void Vf23(const Vec3& dir) = 0;       // +0xb8 0x1360da0
};

void IdleProcReset(IdleProc& p, const IdleGlobals& g, IdleProcEnv& env);           // vf10 0x1360230
void IdleProcOnEnter(IdleProc& p, const IdleData& d, IdleProcEnv& env);            // vf11 0x1360320
void IdleProcOnExit(IdleProcEnv& env);                                             // vf13 0x1360860
void IdleProcMessage(IdleProc& p, IdleProcEnv& env);                               // vf15 0x13606e0
void IdleProcUpdate(IdleProc& p, float dt, IdleProcEnv& env);                      // vf20 0x1360910
void IdleProcLegIk(const IdleProc& p, IdleProcEnv& env);                           // vf21 0x1360a70
void IdleProcVf22(IdleProc& p, float dt, IdleProcEnv& env);                        // vf22 0x1360d40
void IdleProcVf23(const Vec3& dir, IdleProcEnv& env);                              // vf23 0x1360da0
float IdleProcFacingAngle(const Vec3& dir, IdleProcEnv& env);                      // vf24 0x1360de0
uint32_t IdleProcAnim(const IdleProc& p, int32_t mode, IdleProcEnv& env);          // vf25 0x1360fb0
inline float IdleProcBlend(IdleProc& p) {                                          // vf26 0x1361050
  if (!p.blendOnce) return 1.0f;
  p.blendOnce = 0;
  return 0.0f;
}
void IdleProcPlay(IdleProc& p, float start, IdleProcEnv& env);                     // vf27 0x1361070
void IdleProcLook(IdleProc& p, IdleProcEnv& env);                                  // vf28 0x13615e0
void IdleProcTimes(float* a, float* b, float* c, float* d, IdleProcEnv& env);      // vf29 0x13618f0
void IdleProcCombatMode(const IdleProc& p, IdleProcEnv& env);                      // vf31 0x1361950
inline void IdleEvent(IdleProc& p, uint8_t e138) { p.exitBlocked = e138 == 0; }    // 0x1361df0
bool IdleProcTurn(IdleProc& p, const Vec3& dir, IdleProcEnv& env);                 // 0x1361fd0
bool IdleProcPickFidget(IdleProc& p, IdleProcEnv& env);                            // 0x13620d0
void IdleProcTick(IdleProc& p, float dt, IdleProcEnv& env);                        // 0x13624b0

// The processor reads the driver makes (t: TimeInPhase 0x3673d20, read only in modes 1 and 3).
inline bool IdleProcClipMode(const IdleProc& p) { return p.mode == 1 || p.mode == 3; }  // 0x1361fb0
inline bool IdleProcHasF128(const IdleProc& p) { return !(sf(0.0f) > sf(p.f128)); }    // 0x1361d70
inline bool IdleProcAllowIdle(const IdleProc& p, float t) { return sf(t) >= sf(p.allowIdle); }  // 0x1361c60
inline bool IdleProcClipEnded(const IdleProc& p, float t) { return sf(t) >= sf(p.clipEnd); }    // 0x1361c20
// 0x1361ca0: the exit event (+0x124) has passed, else the earlier of +0x120 / +0x11c; *hold from [cache+0x2c0]
// +0x174 bit 1 (hold), set as well when the event is blocked.
bool IdleProcExitReady(const IdleProc& p, float t, bool* hold);

// HeroStateIdleLocal (0x180).
struct IdleDriver {
  uint8_t base[0xf0];     // HeroStateLocal: +0x10 actor, +0x110 TM, +0x128 cache
  uint64_t updateType;    // +0xf0 message type 0x3505f00(0x545f060): the Update
  uint64_t moveType;      // +0xf8 message type 0x3505f00(0x545f048): Motion / Facing / look
  uint8_t pad100[0x40];
  Vec3 facing;            // +0x140 data +0x23, turned with the mover
  Vec3 runFacing;         // +0x14c the facing vf21 hands to Run with +0x17c bit 6
  uint8_t pad158[8];
  float speed;            // +0x160 1e30 until vf19 reads the mover's speed
  float speedScale;       // +0x164 data +0x36
  float lookHold;         // +0x168 0.5 s while the camera stick moves
  float lookEase;         // +0x16c data +0x3a
  uint32_t anim;          // +0x170 data +0x2f
  uint32_t stanceTag;     // +0x174
  int32_t combatStance;   // +0x178 [cache+0x2a8] +0x50; the stance events set 1 / 0
  // +0x17c: bit 0 +0x140 is the facing, 2 look +0x1b4 bit 4 set, 3 speed 1000, 4 fidget look, 5 set by vf10,
  // 6 vf21 passes +0x14c, 7 vf19 sends +0x174 as the stance.
  uint8_t flags;
  // +0x17d: bit 0 [cache+0x1a0] 0x10f8140 on, 1 vf19 alone writes the facing, 2 charging (tracker +0x2fc), 3 was,
  // 4..7 kept.
  uint8_t flags2;
  uint8_t pad17e[2];
};
static_assert(offsetof(IdleDriver, facing) == 0x140 && offsetof(IdleDriver, speed) == 0x160 &&
              offsetof(IdleDriver, anim) == 0x170 && offsetof(IdleDriver, flags) == 0x17c &&
              sizeof(IdleDriver) == 0x180);

// Callees of the driver; [cache] is +0x128, the TM +0x110. Message writes go to the message being built
// (0x3505730 by the member index of 0x3093b20, -1 when the type has none).
struct IdleDriverEnv {
  virtual void InitDriver() = 0;                       // HeroStateLocal_InitDriver 0x119f2a0
  virtual uint64_t MessageType(uint32_t desc) = 0;     // 0x3505f00(desc)
  // 0x29b9ef0(drv, {handler, 0, ?, [key], 0, 0x10101}), key a .data address
  virtual void Subscribe(uint32_t handler, uint32_t key) = 0;
  virtual void BaseOnEnter() = 0;                      // 0x3678b70
  virtual void BaseOnExit() = 0;                       // HeroStateBaseLocal_OnExit
  virtual void Combat870(int32_t v) = 0;               // [cache+0xd8] +0x870 = v (vf13: when present)
  virtual void GraphHold(bool on) = 0;                 // [cache+0x50] +0x48 bit 1 (vf13: when present)
  virtual uint8_t* LookFlags() = 0;                    // [cache+0x118] +0x1b4, null without
  virtual void LookRefreshTarget() = 0;                // 0xf69f40([cache+0x118])
  virtual uint32_t GlobalTag(int32_t i) = 0;           // [[0x9e9ba70]+0x20][i]
  virtual void Component54Release() = 0;               // the actor's 0xb223640 component: +0x54 -= 1 when > 0

  // vf19
  virtual Vec3 GraphRoot() = 0;                        // [cache+0x50] +0x54c
  virtual Vec3 ActorScale() = 0;                       // [actor] +0x70, (1, 1, 1) 0x837c650 without
  virtual Vec3 MoverVelocity() = 0;                    // [cache+0xf8] vf+0x80(&v, 1)
  virtual uint32_t GraphTag(uint32_t hash) = 0;        // 0x28cc260([cache+0x50], hash)
  virtual bool DropEdge() = 0;                         // 0xf0c660(actor, &dist, &height, 1.0, 0.5): a drop-off ahead
  // 0x28c8f30(graph, &dir, &{facing, 100000, 0, 1e30, 0x100, 1}): the graph's facing toward dir.
  virtual bool GraphFacing(const Vec3& facing, Vec3* dir) = 0;
  virtual void MessageSet(uint32_t hash, const void* v, uint32_t size) = 0;

  // phase A 0x1364850 / phase B 0x13649f0
  virtual void MessageBegin(uint64_t type) = 0;        // a message of the type on the stack
  virtual void SendMessageA() = 0;                     // StateDriver_SendMessageA 0x3678bf0(drv, msg)
  virtual void Vf19(float dt) = 0;                     // +0x98 0x13636a0 on the message
  virtual bool Has1a0() = 0;                           // [cache+0x1a0]
  virtual bool TmCharging() = 0;                       // [drv+0x110] vf+0x6a8
  virtual void Toggle1a0(bool on) = 0;                 // on 0x10f8140([cache+0x1a0], 1), off 0x10f7600(it, 1)
  virtual bool HasTracker() = 0;                       // [cache+0x250]
  virtual float TrackerCharge() = 0;                   // [cache+0x250] +0x2fc
  virtual float CameraStickX() = 0;                    // [cache+0x108] vf+0x90
  virtual float CameraStickY() = 0;                    // [cache+0x108] vf+0x98
  virtual void LookUpdate() = 0;                       // 0xf68eb0([cache+0x118], 0)
  virtual float LookYaw() = 0;                         // [cache+0x118] vf+0x58
  virtual float LookPitch() = 0;                       // [cache+0x118] vf+0x50
  virtual float TimeInState() = 0;                     // 0x3673d70(drv)
  virtual void GraphUpdate() = 0;                      // [cache+0x50]: +0x48 |= 2, 0x28ce350(graph, 1), +0x48 &= ~2
  virtual Quat MoverTurn() = 0;                        // 0x35137d0([cache+0xf8], &q)
  virtual float TimeSinceMessage() = 0;                // StateDriver_TimeSinceMessage 0x3678de0(drv)
  virtual Vec3 MoverFacing() = 0;                      // [cache+0xf8] +0x680
  virtual const Mat4* ActorMatrix() = 0;               // [actor], null without (0xa019980 then)
  virtual void UpdateDirection(const Vec3& dir) = 0;   // 0x3536d00(msg, actor, &dir)
  virtual void UpdateTime() = 0;                       // 0x3678d40(drv, msg, 0.05), 0x3678cb0(drv, msg)
  virtual void SendUpdate() = 0;                       // 0x3678e20(drv, msg)

  // vf20..vf23. Tm(vf) is the TM's vf at that offset with its fixed arguments
  // (docs/re/abilities/ground-locomotion.md).
  virtual bool Tm(uint32_t vf) = 0;
  virtual bool Tm113b030() = 0;                        // 0x113b030(tm)
  virtual bool Tm113b8b0() = 0;                        // 0x113b8b0(tm, 0)
  virtual bool Tm113b4e0() = 0;                        // 0x113b4e0(tm, 0)
  // vf+0x70 TransitionRun 0x11030f0(mode, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0, 0, 0, 0)
  virtual bool TmRun(uint32_t mode) = 0;
  virtual bool TmRunFacing(const Vec3* facing) = 0;    // vf+0x88(0, facing)
  // vf+0x68 TransitionIdle(1, 0, 0, 1, anim, 0, 1.0, 0, 1, 0, 0, 0.0, 0)
  virtual bool TmIdle(uint32_t anim) = 0;
  virtual bool TmStrafeStand(bool alerted) = 0;        // vf+0x6f0 with 0x1134ec0's data, +0 1, +0x10 alerted
  virtual bool Alerted() = 0;                          // [cache+0x128] non-null with +0x68 != 0
  virtual int32_t CombatStance() = 0;                  // [cache+0x2a8] +0x50
  virtual bool HoldButton() = 0;                       // [cache+0x2c0] +0x174 bit 1
  virtual float ProcTimeInPhase() = 0;                 // 0x3673d20(proc, 0); vf21 reads it up to 3 times
  virtual bool Vf20() = 0;                             // +0xa0
  virtual bool Vf21() = 0;                             // +0xa8
  virtual bool Vf22() = 0;                             // +0xb0
  virtual bool Vf23() = 0;                             // +0xb8
};

void IdleDriverReset(IdleDriver& d, IdleDriverEnv& env);                              // vf10 0x1363310
void IdleDriverOnEnter(IdleDriver& d, const IdleData& data, IdleDriverEnv& env);       // vf11 0x1363450
inline bool IdleDriverCheck(IdleDriverEnv& env) { return env.Vf20() || env.Vf21(); }   // vf12 0x1363590
void IdleDriverOnExit(IdleDriver& d, IdleDriverEnv& env);                              // vf13 0x13635d0
void IdleDriverMotion(IdleDriver& d, const IdleProc& p, float dt, IdleDriverEnv& env);  // vf19 0x13636a0
bool IdleDriverTransitions(IdleDriverEnv& env);                                        // vf20 0x1363bf0
bool IdleDriverRunExit(IdleDriver& d, const IdleProc& p, IdleDriverEnv& env);          // vf21 0x1363f40
bool IdleDriverStance(IdleDriver& d, const IdleProc& p, IdleDriverEnv& env);           // vf22 0x1364060
bool IdleDriverStrafeStand(IdleDriverEnv& env);                                        // vf23 0x13642f0
void IdleDriverPhaseA(IdleDriver& d, float dt, IdleDriverEnv& env);                    // 0x1364850
void IdleDriverPhaseB(IdleDriver& d, IdleProc& p, float dt, IdleDriverEnv& env);       // 0x13649f0
// The stance events 0x1364650 (on) / 0x1364690 (off): unless 0x32582c0(event), event +0x38 == +0x170.
inline void IdleStanceEvent(IdleDriver& d, bool skip, uint32_t anim, bool on) {
  if (!skip && anim == d.anim) d.combatStance = on;
}

}  // namespace msm2::state
