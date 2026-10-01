// Dives. Player dive: HeroStateFallLocal (and StrafeFall) vf45 0x12d3750 with the auto-dive check vf19
// 0x12d3290. Swing-fail dive: TransitionAirDive 0x111c4e0, HeroStateAirDiveLocal OnEnter 0x12bd2e0 and
// CheckTransitions 0x12bd530. Layouts of MSM2 v1.131.0.0. docs/re/abilities/dive.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_air.h"

namespace msm2::abilities {

constexpr uint32_t kActionFallDive = 0xce39bb4c;
constexpr uint32_t kAnimAirToDive = 0x5601bf52;
constexpr uint32_t kClassHeroStateAirDive = 0xb2427f0;  // image offset of the ClassInfo

// HeroStateFallLocal (0x3c0), fields used by the dive.
struct FallDiveLocal {
  uint8_t pad0[0x24c];
  float f24c;           // +0x24c raised 3/s while falling, 5/s while diving, up to 30
  float f250;           // +0x250 same
  uint8_t pad254[0x25c - 0x254];
  float vy;             // +0x25c
  uint8_t pad260[0x354 - 0x260];
  uint32_t type;        // +0x354 jump type (0xc: player dive)
  uint32_t prevType;    // +0x358 jump type this state was entered with
  uint8_t pad35c[0x36c - 0x35c];
  uint8_t noWallRun;    // +0x36c
  uint8_t pad36d[0x3a8 - 0x36d];
  uint8_t diveEntered;  // +0x3a8
  uint8_t diving;       // +0x3a9
  uint8_t pad3aa[0x3b0 - 0x3aa];
  float procF3a4;       // +0x3b0 copy of the HeroStateFall processor's +0x3a4 (auto dive above 0.75)
  uint8_t pad3b4[0x3b6 - 0x3b4];
  uint8_t skipInput;    // +0x3b6 dive test without the input check
  uint8_t pad3b7[0x3c0 - 0x3b7];
};
static_assert(sizeof(FallDiveLocal) == 0x3c0 && offsetof(FallDiveLocal, f24c) == 0x24c &&
              offsetof(FallDiveLocal, f250) == 0x250 && offsetof(FallDiveLocal, vy) == 0x25c &&
              offsetof(FallDiveLocal, type) == 0x354 && offsetof(FallDiveLocal, prevType) == 0x358 &&
              offsetof(FallDiveLocal, noWallRun) == 0x36c && offsetof(FallDiveLocal, diveEntered) == 0x3a8 &&
              offsetof(FallDiveLocal, diving) == 0x3a9 && offsetof(FallDiveLocal, procF3a4) == 0x3b0 &&
              offsetof(FallDiveLocal, skipInput) == 0x3b6);

struct FallDiveEnv {
  virtual float ProcessorF3a4() = 0;     // 0x119f3f0(drv) +0x3a4
  virtual void ProcessorSetDive() = 0;   // 0x119f3f0(drv) +0x4d1 = 1
  virtual bool HasInput() = 0;           // HeroButtonCache component (ClassInfo 0xb21fc70) of the actor
  virtual bool Pressed(uint32_t action, float window) = 0;  // 0x1056720(input, action, window, 0, 0)
  virtual bool Held(uint32_t action, float minHold, float maxAge, bool mode) = 0;  // 0x1056430(.., mode, 0)
  virtual float HoldTime(uint32_t action) = 0;              // 0x1056290(input, action)
  virtual float TimeInState() = 0;       // 0x3673d70(drv)
  virtual float HeightAboveGround() = 0;  // [cache+0xf8] +0x6e0; 0 without a mover
  virtual void DiveEnterEffects() = 0;   // 0x12d4e10 first entry: 0xf81160(component 0xb1f6f00), 0x1136110(tm)
};

// 0x12d3290 vf19: tm7c0 = TM +0x7c0, minHeight = global 0x99c1880 (16).
bool FallCanAutoDive(const FallDiveLocal& d, uint32_t tm7c0, float minHeight, FallDiveEnv& env);

// kFallDive pressed within 0.25 s, held 0.35 s, or held 0.35 s even if consumed and for more than 0.6 s; the input
// part of 0x12d4a10 and of 0x12d3750.
bool DiveButton(FallDiveEnv& env);
// 0x12d4a10(actor): tracker +0x76d bit 1 (0xf30fc0), else DiveButton; false without a HeroButtonCache.
bool DiveInput(uint8_t trk76d, FallDiveEnv& env);

struct JumpDiveEnv : FallDiveEnv {
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(drv, 0)
};

// HeroStateJumpLocal vf19 0x12e9910 (17 classes; HeroStateFallLocal and StrafeFallLocal have 0x12d3290).
// f29c = driver +0x29c.
bool JumpCanDive(float f29c, uint32_t tm7c0, float minHeight, JumpDiveEnv& env);

// HeroStateJumpLocal vf45 0x12ed170 with vf19 = JumpCanDive: once the dive input and the dive test hold after
// 0.3 s in the state, latches driver +0x374 (the air motion's extra gravity) and, while rising faster than 0.1,
// adds max(1.5 gravity, 30) to the gravity +0x24c once; +0x374 is cleared while either is false.
void JumpDiveUpdate(uint8_t& f374, float& gravity, float vy, float f29c, uint8_t trk76d, uint32_t tm7c0,
                    float minHeight, JumpDiveEnv& env);

// 0x12d3750 vf45. trk76d = traversal tracker +0x76d (bit 1: 0xf30fc0, dive test without the input check;
// bit 2: 0xf30e80, no fall update).
void FallDiveUpdate(FallDiveLocal& d, float dt, uint8_t trk76d, uint32_t tm7c0, float minHeight, FallDiveEnv& env);

// HeroTraversalConfig SwingFailDiveData (+0x7b0).
struct SwingFailDiveData {
  uint8_t hdr[8];
  float FailTime;         // +0x08
  float MinGroundHeight;  // +0x0c
};
static_assert(sizeof(SwingFailDiveData) == 0x10);

// MoverStandard (cache+0xf8) fields read by TransitionAirDive.
struct AirDiveMover {
  uint8_t pad0[0x25c];
  float groundY;       // +0x25c
  uint8_t pad260[0x278 - 0x260];
  uint8_t hasGround;   // +0x278
  uint8_t pad279[0x6e0 - 0x279];
  float height;        // +0x6e0 height above ground
};
static_assert(offsetof(AirDiveMover, groundY) == 0x25c && offsetof(AirDiveMover, hasGround) == 0x278 &&
              offsetof(AirDiveMover, height) == 0x6e0);

inline constexpr uint32_t kTmHeroY = 0x714;     // float: y of the position at TM +0x710
inline constexpr uint32_t kTmAirDive = 0xab0;   // uint8: 2 once the air dive was entered this airtime
inline constexpr uint32_t kTmAd8 = 0xad8;       // double: no air dive before this time
inline constexpr uint32_t kTmFailTimer = 0xb54;  // float: time holding swing without an anchor

// TransitionData fields TransitionAirDive sets (0x12bd180 base, then these).
struct AirDiveRequest {
  uint32_t w0;   // +0x00 global 0xb24286c
  uint8_t b4;    // +0x04 0x34
  Vec3 vel;      // +0x24 TM +0x7a8
  uint32_t anim;  // +0x30 kAnimAirToDive
};

struct AirDiveEnv {
  virtual bool AssistMode() = 0;      // 0x1138d30(tm)
  virtual bool BlockedByVolume() = 0;  // 0x1453e60(tm+0x710): volume query at the hero position, radius 0.5
  virtual bool Ready258() = 0;        // 0x11491b0([cache+0x258])
  virtual bool Request(const AirDiveRequest& r) = 0;  // [tm+0x50] vf +0x50 (ClassInfo 0xb2427f0, &data)
};

// 0x111c4e0 HTM slot 126 TransitionAirDive. clock = double at 0xc10e6e0. Sets TM +0xab0 = 2 on success.
bool TransitionAirDive(state::TransitionManager& tm, double clock, const SwingFailDiveData& cfg,
                       const AirDiveMover& mover, uint32_t w0, AirDiveEnv& env);

// HeroStateAirDiveLocal fields (0x168).
struct AirDiveLocal {
  uint8_t pad0[0x140];
  uint32_t anim;    // +0x140
  float exitTime;   // +0x144 time in state before the fall transition
  Vec3 entryVel;    // +0x148
  Vec3 exitVel;     // +0x154
  uint8_t pad160[0x168 - 0x160];
};
static_assert(sizeof(AirDiveLocal) == 0x168 && offsetof(AirDiveLocal, exitTime) == 0x144 &&
              offsetof(AirDiveLocal, entryVel) == 0x148 && offsetof(AirDiveLocal, exitVel) == 0x154);

// 0x12bd2e0 after the base OnEnter 0x3678b70. exitTime: 0x3257000(actor, entity, 1/128) or entity +0x400 when
// negative; 0 without the entity.
void AirDiveEnter(AirDiveLocal& d, const Vec3& vel, uint32_t anim, float exitTime);

// Fall request built by 0x12bd530 (TransitionData from 0x1134e30, then these fields).
struct AirDiveFall {
  Vec3 vel;         // TM +0xb0 second argument
  uint32_t entity;  // data +0x00 and +0x10
  uint32_t type;    // data +0x58 = 0xb
  float startY;     // data +0x5c actor transform +4
  float time;       // data +0x60 TimeInState
  float f68;        // data +0x68 0xf2fcf0(actor)
};

struct AirDiveCheckEnv {
  virtual const state::HeroObj50& Hero50() = 0;  // [cache+0x50]
  virtual float Hero50Time() = 0;                // 0x28cc750([cache+0x50], 0)
  virtual uint32_t EntityId() = 0;               // 0x28b6720(0xba9da60, 0x28d2480(h50+0x70)) id, 0 without one
  virtual float StartY() = 0;                    // [0x29ba760(drv) + 4]
  virtual float TimeInState() = 0;               // 0x3673d70(drv)
  virtual float F2fcf0() = 0;                    // 0xf2fcf0(actor)
  virtual bool Fall(const AirDiveFall& f) = 0;   // TM +0xb0 TransitionFall(&vel, 1, &data)
};

// 0x12bd530.
bool AirDiveCheckTransitions(const AirDiveLocal& d, AirDiveCheckEnv& env);

}  // namespace msm2::abilities
