// Per-frame code of the airborne hero drivers: HeroStateJumpLocal_Motion 0x12f0380 and _Update 0x12f08d0
// (shared by HeroStateJumpLocal, HeroStateFallLocal, HeroStateSwingJumpLocal, ...), the entity config load
// vf39 0x12eac20, and the HeroStateFallLocal batch A body 0x12d4640 with vf71 0x12d39a0 and 0x12d50a0.
// Layouts of MSM2 v1.131.0.0; only the fields this code reads or writes are named. Order, formulas and
// conditions: docs/re/swing-state-machine.md ("Fall driver per-frame").
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state.h"

namespace msm2::state {

// HeroStateJumpLocal (0x3a0) and HeroStateFallLocal (0x3c0, fields from +0x3a0).
struct AirDriver {
  uint64_t vtable;
  uint8_t pad8[0x18 - 0x8];
  float dtScale;      // +0x18 batch dt multiplier
  uint8_t pad1c[0x25 - 0x1c];
  uint8_t stateFlags;  // +0x25 batch updates run the instance when (flags & 3) == 1
  uint8_t pad26[0xe0 - 0x26];
  double enterTime;   // +0xe0 State: actor time at OnEnter
  uint8_t pade8[0x108 - 0xe8];
  float messageTime;  // +0x108 StateDriver: game time of the last update message (-1 = none)
  uint8_t pad10c[0x144 - 0x10c];
  Vec3 v144, v150, v15c;  // +0x144 rotated by the platform yaw in Update
  Vec3 p168;              // +0x168 moved with the platform in Update (0x3533c10)
  Vec3 v174, v180, v18c, v198, v1a4, v1b0;  // +0x174 rotated by the platform yaw
  uint8_t pad1bc[4];
  Vec3 p1c0;              // +0x1c0 moved with the platform
  uint8_t pad1cc[0x24c - 0x1cc];
  float gravity;      // +0x24c
  float f250;         // +0x250
  uint8_t pad254[4];
  float f258;         // +0x258 update message 0x3797ecbe
  float vy;           // +0x25c vertical velocity
  uint8_t pad260[0x268 - 0x260];
  // +0x268..+0x2e0: entity config (vf39), keyed by the config hash that fills each field.
  float f268;         // +0x268 0x4ca735f3 (entity +0x400 * 0.5 when negative)
  uint8_t pad26c[4];
  float f270;         // +0x270 0x3bff28c9
  float f274;         // +0x274 0xbbdfd32d
  float f278;         // +0x278 0x85074850
  uint8_t pad27c[0x284 - 0x27c];
  float f284;         // +0x284 counts down by dt in Motion
  uint8_t pad288[0x291 - 0x288];
  uint8_t f291;       // +0x291 0xf310d0(tracker, 0)
  uint8_t pad292[2];
  float f294;         // +0x294 0xa47f1d9e
  float f298;         // +0x298 0xbdcdbce5
  float f29c;         // +0x29c min(0x71677b99, +0x298) when the config value is >= 0
  float f2a0;         // +0x2a0 0xae16face
  float f2a4;         // +0x2a4 0x6d366ecc
  float f2a8;         // +0x2a8 wingsuit config +8 (-1 without)
  uint32_t f2ac;      // +0x2ac JumpToWingsuitEvent +0x138
  uint32_t f2b0;      // +0x2b0 JumpToWingsuitEvent +0x14c
  uint32_t reswing[8];   // +0x2b4 HeroReswingEvent +0x144 + 0x10*i
  uint8_t reswingB[3];   // +0x2d4 HeroReswingEvent +0x1b8..+0x1ba
  uint8_t pad2d7;
  float f2d8;         // +0x2d8 1e30, or +0x268 * 0.9 when config 0x9bae7439 < 0
  uint32_t f2dc;      // +0x2dc entity id
  uint8_t f2e0;       // +0x2e0 0.05 > reswing config +8
  uint8_t pad2e1[0x354 - 0x2e1];
  uint32_t type;      // +0x354 jump type
  uint8_t pad358[0x35c - 0x358];
  uint32_t entityId;  // +0x35c entity the config was loaded for
  uint8_t cfgLoaded;  // +0x360 vf39 ran for entityId
  uint8_t f361;       // +0x361 !+0x362 and time in phase < processor +0x3cc
  uint8_t f362;       // +0x362
  uint8_t pad363[0x390 - 0x363];
  float f390;         // +0x390 update message 0x71e819a6
  uint8_t f394;       // +0x394 update message 0xf3a88cc7
  uint8_t pad395[0x3a0 - 0x395];
  // HeroStateFallLocal.
  float diveTime;     // +0x3a0 time since the dive started (0 when not diving)
  float f3a4;         // +0x3a4 time diving or in tracker mode 2/4
  uint8_t diveEntered;  // +0x3a8
  uint8_t pad3a9[0x3b4 - 0x3a9];
  uint8_t f3b4;       // +0x3b4 cleared with +0x360 when processor +0x450 == +0x4b4
  uint8_t f3b5;       // +0x3b5 no camera flag +0x1261
  uint8_t pad3b6[0x3b9 - 0x3b6];
  uint8_t pitchSet;   // +0x3b9 camera pitch limits sent
  uint8_t pad3ba[0x3c0 - 0x3ba];
};
static_assert(sizeof(AirDriver) == 0x3c0 && offsetof(AirDriver, stateFlags) == 0x25 && offsetof(AirDriver, messageTime) == 0x108 &&
              offsetof(AirDriver, v144) == 0x144 && offsetof(AirDriver, p168) == 0x168 && offsetof(AirDriver, v174) == 0x174 &&
              offsetof(AirDriver, v1b0) == 0x1b0 && offsetof(AirDriver, p1c0) == 0x1c0 && offsetof(AirDriver, gravity) == 0x24c &&
              offsetof(AirDriver, f258) == 0x258 && offsetof(AirDriver, vy) == 0x25c && offsetof(AirDriver, f268) == 0x268 &&
              offsetof(AirDriver, f278) == 0x278 && offsetof(AirDriver, f284) == 0x284 && offsetof(AirDriver, f291) == 0x291 &&
              offsetof(AirDriver, f294) == 0x294 && offsetof(AirDriver, f2a8) == 0x2a8 && offsetof(AirDriver, reswing) == 0x2b4 &&
              offsetof(AirDriver, reswingB) == 0x2d4 && offsetof(AirDriver, f2d8) == 0x2d8 && offsetof(AirDriver, f2e0) == 0x2e0 &&
              offsetof(AirDriver, type) == 0x354 && offsetof(AirDriver, entityId) == 0x35c && offsetof(AirDriver, f362) == 0x362 &&
              offsetof(AirDriver, f390) == 0x390 && offsetof(AirDriver, diveTime) == 0x3a0 && offsetof(AirDriver, diveEntered) == 0x3a8 &&
              offsetof(AirDriver, f3b4) == 0x3b4 && offsetof(AirDriver, pitchSet) == 0x3b9);

// HeroStateFall processor (0x4e8; HeroStateJump processors share the fields below +0x3d0).
struct FallProcessor {
  uint64_t vtable;
  uint8_t pad8[0x3a4 - 0x8];
  float f3a4, f3a8;   // +0x3a4 vf28 0x12dce10 inputs
  uint8_t pad3ac[0x3cc - 0x3ac];
  float f3cc;         // +0x3cc Motion: time-in-phase limit for driver +0x361
  uint8_t pad3d0[0x450 - 0x3d0];
  uint32_t f450;      // +0x450
  uint8_t pad454[0x4b4 - 0x454];
  uint32_t f4b4;      // +0x4b4 == +0x450 (nonzero): driver +0x360/+0x3b4 cleared
  uint8_t pad4b8[0x4d6 - 0x4b8];
  uint8_t f4d6;       // +0x4d6 set while the driver is diving
  uint8_t pad4d7[2];
  uint8_t f4d9;       // +0x4d9 blocks the fall action (vf71)
  uint8_t pad4da[0x4e8 - 0x4da];
};
static_assert(sizeof(FallProcessor) == 0x4e8 && offsetof(FallProcessor, f3cc) == 0x3cc && offsetof(FallProcessor, f450) == 0x450 &&
              offsetof(FallProcessor, f4b4) == 0x4b4 && offsetof(FallProcessor, f4d6) == 0x4d6 && offsetof(FallProcessor, f4d9) == 0x4d9);

// Entity from 0x28b6720(registry 0xba9da60, 0x28d2480([cache+0x50]+0x70, 0)).
struct FallEntity {
  uint32_t id;     // +0x00
  uint8_t pad4[0x3f4 - 0x4];
  float f3f4;      // +0x3f4
  uint8_t pad3f8[0x400 - 0x3f8];
  float f400;      // +0x400
  float f404;      // +0x404
};
static_assert(offsetof(FallEntity, f3f4) == 0x3f4 && offsetof(FallEntity, f404) == 0x404 && sizeof(FallEntity) == 0x408);

// Actor transform object ([actor]): world matrix, and a flag byte at +0x5f that hides it.
struct ActorTransform {
  Mat4 m;
  uint8_t pad40[0x5f - 0x40];
  uint8_t hidden;  // +0x5f
};
static_assert(sizeof(ActorTransform) == 0x60);

// MoverStandard (HeroPointerCache+0xf8) fields Motion reads after vf41.
struct MotionMover {
  float f70, f74, f78;  // +0x70 - +0x78: foot lift threshold
  float f448;           // +0x448 height above ground
};

// HeroSwingConfig +0xf40..+0xf87: fall momentum (tracker 0xf2d8d0) curves, normal (first) and dive.
struct FallMomentumCurve {
  float timeLo, timeHi;  // +0x00 (0xf40 / 0xf68): time weight ramp
  float speedLo, speedHi;  // +0x08 (0xf48 / 0xf70): |vy| weight ramp
  float a0, a1;          // +0x10 (0xf50 / 0xf78) first argument at |vy| weight 0 and 1
  float b0, b1;          // +0x18 (0xf58 / 0xf80) second argument
};
struct FallMomentumConfig {
  FallMomentumCurve normal;  // HeroSwingConfig +0xf40
  uint8_t pad20[8];
  FallMomentumCurve dive;    // +0xf68
};
static_assert(sizeof(FallMomentumConfig) == 0x48 && offsetof(FallMomentumConfig, dive) == 0x28);

// HeroTraversalConfig +0x1f78: dive focus / ability meter rates.
struct FallDiveConfig {
  float minDiveTime;  // +0x1f78 rates apply once the dive time exceeds this
  float focusRate;    // +0x1f7c HeroSpiderAssaultManager gain per second (> 0.0001)
  float slottedRate;  // +0x1f80 HeroSlottedAbilityManager drain per second
};

// ---- HeroStateJumpLocal_Motion 0x12f0380 (+ vf39 0x12eac20) -----------------------------------------

struct JumpMotionEnv {
  virtual const FallProcessor& Processor() = 0;  // 0x119f3f0(drv)
  virtual float TimeInPhase() = 0;               // 0x3673d20(drv, 0)
  // vf39: [cache+0x50] present; the entity (0x28b6720 on [cache+0x50]+0x70) or null.
  virtual bool HasHero50() = 0;
  virtual const FallEntity* Entity() = 0;
  virtual bool EntityFlag() = 0;                 // 0x28cb8c0([cache+0x50], 0): entity +4 bit 2
  virtual void ConfigBegin(const FallEntity& e) = 0;  // 0x3256630(&ctx, actor, e, 0.0f, 1e30f)
  virtual float Config(uint32_t hash) = 0;       // 0x3256e90(&ctx, hash)
  // 0x3256da0(&ctx, 0xf1342eac) -> config, its +8 float; then the HeroReswingEvent loaded from it
  // (fields +0x140..+0x1bf).
  virtual bool ReswingConfig(float* f8) = 0;
  virtual const uint8_t* ReswingEvent() = 0;
  // 0x3256dd0(actor, e, 0x793a8e68) -> config, its +8 word; JumpToWingsuitEvent fields +0x130..+0x14f.
  virtual bool WingConfig(uint32_t* w8) = 0;
  virtual const uint8_t* WingEvent() = 0;
  virtual void Vf41(float dt) = 0;               // driver +0x148 air motion
  virtual void FallingFlag(bool falling) = 0;    // 0xf26ad0 (falling) / 0xf26a90 on component 0xb1f2ed0
  virtual const MotionMover& Mover() = 0;
  virtual const ActorTransform& Transform() = 0;  // [actor]
  virtual Mat4 Joint(uint32_t hash) = 0;         // 0x2b15fe0(transform object, &out, hash)
  virtual void LiftFeet(const Vec3& v) = 0;      // 0x350d190([cache+0xf0], &v, 1, 2.0f, 1, 0)
  virtual void Vf45(float dt) = 0;               // driver +0x168 (Fall: 0x12d3750 dive input)
  virtual bool HasTracker() = 0;                 // [cache+0x250]
  virtual bool TrackerF310d0() = 0;              // 0xf310d0(tracker, 0)
  virtual float TimeInState() = 0;               // 0x3673d70(drv)
  virtual float TrackerF308e0() = 0;             // 0xf308e0(tracker)
  virtual float EntityRange(const FallEntity& e) = 0;  // 0x3257000(actor, e, 0xc9305508)
  virtual bool StateMachineBusy() = 0;           // [tm+0x50]+0xe38
  // The driver's vf39, Motion's first call: HeroStateJumpLocal_LoadEntityConfig 0x12eac20 (JumpLocalLoadEntityConfig)
  // unless the class overrides it (HeroStateMeleeAirLocal 0x1244e60).
  virtual void Vf39(AirDriver& d);
};

// Global float 0xb24710c: Motion adds dt every frame (also read by 0x12effa0 and the swing landing lead).
// frameValue: 0xc10e708, stored into TM +0xa3c / +0xa28 (0x1139b90 / 0x1139bb0).
void JumpLocalMotion(AirDriver& d, float dt, TransitionManager& tm, uint32_t frameValue, float& airTime, JumpMotionEnv& env);
// 0x12eac20 vf39 (Motion's first driver call).
void JumpLocalLoadEntityConfig(AirDriver& d, JumpMotionEnv& env);

// ---- HeroStateJumpLocal_Update 0x12f08d0 -------------------------------------------------------------

struct JumpUpdateEnv {
  virtual void Vf42(float dt) = 0;          // driver +0x150
  virtual Quat PlatformYaw() = 0;           // 0x3534300(0x35139d0(mover))
  virtual Vec3 PlatformPoint(const Vec3& p) = 0;  // 0x3533c10(0x35139d0(mover), &out, &p)
  virtual float TimeInState() = 0;          // 0x3673d70(drv)
  virtual const Mat4& Transform() = 0;      // [actor] (0xa019980 when null)
  virtual float AimYaw() = 0;               // [cache+0x118] vf11 (AimAngleGeneratorLocal +0x17c)
  virtual float AimPitch() = 0;             // [cache+0x118] vf10 (+0x180)
  // Update message ([drv+0xf0] type, 0x3536d00 + 0x3678d40 header): one field per call in this order,
  // then 0x3678e20(drv, &msg).
  virtual void MessageField(uint32_t hash, const void* v, uint32_t size) = 0;  // 0x3505730
  virtual void SendMessage() = 0;
};

// now = game time 0xc10e6e0.
void JumpLocalUpdate(AirDriver& d, float dt, double now, JumpUpdateEnv& env);

// ---- HeroStateFallLocal batch A 0x12d4640 (per instance), vf71 0x12d39a0, 0x12d50a0 -------------------

struct FallFrameEnv {
  virtual void Motion(float dt) = 0;             // 0x12f0380 (JumpLocalMotion)
  virtual FallProcessor& Processor() = 0;        // 0x119f3f0(drv)
  virtual float TimeInState() = 0;               // 0x3673d70(drv)
  virtual bool HasHero50() = 0;                  // [cache+0x50]
  virtual const FallEntity* Entity() = 0;        // 0x28b6720 on [cache+0x50]+0x70
  virtual int TrackerMode() = 0;                 // 0xf2fcd0(tracker)
  // vf71 fall action.
  virtual bool AbilityLocked(uint32_t id) = 0;   // [cache+0x60] HeroAbilityLock vf14 (id)
  virtual uint32_t DodgeCount() = 0;             // [cache+0x168]+0x1d30
  virtual void DodgeContinue() = 0;              // 0x1089220([cache+0x168])
  virtual bool ButtonPressed(uint32_t id, float window) = 0;  // 0x1056720([cache+0x68], id, window, 0, 0)
  virtual void ButtonConsume(uint32_t id) = 0;   // 0x1056b90([cache+0x68], id, 0.0f, 0)
  virtual float Axis(uint32_t id, float deadzone) = 0;  // 0x348aad0([cache+0xa0]+0x50, id, deadzone)
  virtual Mat3 CameraBasis() = 0;                // [cache+0x108] vf15 (called once per axis)
  virtual void Dodge(const Vec3& dir) = 0;       // 0x1088d40([cache+0x168], 9, 0, &dir, 1)
  virtual void SendFallAction(const Vec3& dir) = 0;  // 'HeroStateFallAction' 0xdb8be1ed = dir, 0x3678bf0
  // 0x12d50a0.
  virtual const FallMomentumConfig& MomentumConfig() = 0;  // GetHeroSwingConfig +0xf40
  virtual void TrackerMomentum(float a, float b, float c) = 0;  // 0xf2d8d0(tracker, a, b, c)
  virtual const FallDiveConfig& DiveConfig() = 0;          // GetHeroTraversalConfig +0x1f78
  virtual bool HasFocus() = 0;                   // [cache+0x188]
  virtual void Focus(float amount) = 0;          // 0x10f1ed0([cache+0x188], amount, 10, "Dive")
  virtual bool HasSlotted() = 0;                 // [cache+0x180]
  virtual void Slotted(float amount) = 0;        // 0x10ece70([cache+0x180], amount, 10, "Dive")
  virtual void CameraPitchLimits(const uint8_t block[0x38]) = 0;  // 0x10616d0([cache+0x108], block, 1)
  virtual float ProcessorVf28() = 0;             // processor vtable +0xe0 (Fall: FallProcessorVf28)
};

// Batches A (0x12d4640) and B (0x12d48a0, body JumpLocalUpdate) run an instance when BatchRuns, with
// BatchDt as its dt.
inline bool BatchRuns(const AirDriver& d) { return !(d.stateFlags & 2) && (d.stateFlags & 1); }
inline float BatchDt(const AirDriver& d, float batchDt) { return float(sf(batchDt) * sf(d.dtScale)); }
// One batch A instance. airTime is the global 0xb24710c (Motion advances it). camFlag is
// HeroCameraManager ([cache+0x108]) +0x1261.
void FallFrameA(AirDriver& d, float dt, const float& airTime, uint8_t& camFlag, FallFrameEnv& env);
// 0x12d39a0 HeroStateFallLocal vf71 (batch A, after Motion).
void FallAction(FallFrameEnv& env);
// 0x12d50a0: dive time, tracker momentum and dive meters.
void FallDiveMomentum(AirDriver& d, float dt, float airTime, FallFrameEnv& env);
// 0x12d28d0(proc).
inline bool FallProcessorMatch(const FallProcessor& p) { return p.f450 != 0 && p.f450 == p.f4b4; }
// 0x12dce10 HeroStateJump processor vf28.
inline float FallProcessorVf28(const FallProcessor& p) { return p.f3a8 > 0.0f ? fmin_sse(p.f3a8, p.f3a4) : p.f3a4; }

}  // namespace msm2::state
