// The air drivers' landing (vf28 +0xe0): HeroStateFallLocal 0x12d3d70 with its landed step 0x12d4b40, and
// HeroStateJumpLocal 0x12ea100 (Jump, SwingJump, JumpOverLedge, ...). They request HeroStateRollLand (ClassInfo
// 0xb248310), HeroStateJumpLand (0xb246af0, the run landing) or HeroStateJumpLandIdle (0xb250bc0). RE:
// docs/re/abilities/landing.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/camera.h"
#include "msm2/state_air.h"
#include "msm2/state_fall_proc.h"
#include "msm2/state_idle.h"

namespace msm2::state {

// HeroStateFallLocal +0x3a0..+0x3bf, the fields the landing reads and writes.
struct FallLocalTail {
  float diveTime;       // +0x3a0 time since the dive started
  uint8_t pad3a4[4];
  uint8_t diveEntered;  // +0x3a8
  uint8_t pad3a9[3];
  uint32_t landAnim;    // +0x3ac landing anim; 0x1fc77309 once the processor's +0x450 is 0xaeed5231
  uint8_t pad3b0[7];
  uint8_t hardLand;     // +0x3b7 the landing is a hard one (written here, read by the swing exit)
  uint8_t landAnimSet;  // +0x3b8 +0x3ac was 0x1fc77309 when the landing started
  uint8_t pad3b9;
  uint8_t camLand;      // +0x3ba the landed step notifies the camera
  uint8_t faceVelocity;  // +0x3bb JumpLandIdle turns the hero to the driver's +0x144 velocity first
  uint8_t pad3bc[4];
};
static_assert(sizeof(FallLocalTail) == 0x20 && offsetof(FallLocalTail, landAnim) == 0xc &&
              offsetof(FallLocalTail, hardLand) == 0x17 && offsetof(FallLocalTail, faceVelocity) == 0x1b);

// .data and .bss globals the landings read.
struct LandGlobals {
  // Transition data type ids (filled at registration): HeroStateJumpLand 0xb246b6c, HeroStateJumpLandIdle 0xb250c3c,
  // HeroStateRollLand 0xb2431dc.
  uint32_t jumpLand, jumpLandIdle, rollLand;
  float stickMin;  // 0x99c181c (0.04): the run landing needs at least this stick magnitude
};

// The actor's transform object [actor]: world matrix, local bounds sphere and scale.
struct ActorTransformBounds {
  Mat4 m;
  Vec3 centre;   // +0x40
  float radius;  // +0x4c
  uint8_t pad50[0x70 - 0x50];
  Vec3 scale;    // +0x70
};
static_assert(offsetof(ActorTransformBounds, centre) == 0x40 && offsetof(ActorTransformBounds, scale) == 0x70);

// HeroStateAnimMotion data (0x84, HeroStateRollLand's): 0x12c4920 on TransitionData_InitBase 0x3674cd0.
struct AnimMotionData {
  uint32_t typeId;       // +0x00
  uint8_t size;          // +0x04 0x84
  uint8_t base05[0x1f];  // +0x05 zero; +0x1d..+0x20 and +0x23 not written
  uint32_t anim;         // +0x24 requested at the processor's enter; 0: the graph's current clip
  uint32_t varName[4];   // +0x28 graph variables, up to the first 0 name
  uint32_t varValue[4];  // +0x38
  float floatValue[4];   // +0x48 graph float variables, up to the first 0 name
  uint32_t floatName[4]; // +0x58
  Vec3 f68;              // +0x68 (0, 0, 1) from the constructor; driver +0x14c
  Vec3 f74;              // +0x74 driver +0x140
  // +0x80: bit 0 wait for the clip's end, 1 mover flags and camera mode 1, 2 Run mode 6, 3 Run mode 2, 4 no Fall,
  // 5 graph rate 1 without an anim, 6 camera mode 2, 7 JumpLand, 8 JumpLand +0x5a.
  uint16_t flags;
  uint8_t pad82[2];      // +0x82 not written
};
static_assert(sizeof(AnimMotionData) == 0x84 && offsetof(AnimMotionData, anim) == 0x24 &&
              offsetof(AnimMotionData, floatName) == 0x58 && offsetof(AnimMotionData, flags) == 0x80);
AnimMotionData MakeAnimMotionData(uint32_t typeId);

// HeroStateJumpLand data (0x5c): 0x12e5f60 on the HeroStateRun data 0x1301d00 on TransitionData_InitBase.
struct JumpLandData {
  uint32_t typeId;       // +0x00
  uint8_t size;          // +0x04 0x5c
  uint8_t run05[0x43];   // +0x05 the Run data (MakeJumpLandData); +0x1d..+0x20 and +0x3b..+0x3e not written
  uint32_t anim;         // +0x48
  float fallDist;        // +0x4c
  float vy;              // +0x50 driver +0x25c
  float speed;           // +0x54 planar mover speed
  uint8_t type;          // +0x58 jump type
  uint8_t f59;           // +0x59
  uint8_t f5a;           // +0x5a 0
  uint8_t pad5b;         // +0x5b not written
};
static_assert(sizeof(JumpLandData) == 0x5c && offsetof(JumpLandData, anim) == 0x48 && offsetof(JumpLandData, type) == 0x58);
JumpLandData MakeJumpLandData(uint32_t typeId);
// The Run data's +0x45 byte, which the landings set to TM +0x800 bit 0 plus 1.
inline uint8_t& JumpLandF45(JumpLandData& d) { return d.run05[0x45 - 5]; }

// HeroStateJumpLandIdle data (0x54): 0x1365e90 on the HeroStateIdle data 0x1361be0 on TransitionData_InitBase.
struct JumpLandIdleData {
  IdleData idle;         // +0x00 size 0x54; +0x33 the landings set to TM +0x800 bit 0 plus 1
  float vy;              // +0x40 driver +0x25c
  float fallDist;        // +0x44
  uint32_t anim;         // +0x48
  uint8_t type;          // +0x4c jump type
  uint8_t f4d, f4e, f4f;  // +0x4d
  uint8_t f50, f51;      // +0x50
  uint8_t pad52[2];      // +0x52 not written
};
static_assert(sizeof(JumpLandIdleData) == 0x54 && offsetof(JumpLandIdleData, vy) == 0x40 &&
              offsetof(JumpLandIdleData, type) == 0x4c && offsetof(JumpLandIdleData, f51) == 0x51);
JumpLandIdleData MakeJumpLandIdleData(uint32_t typeId);

struct LandingEnv {
  // [actor] (the drivers use the identity 0xa019980 and the height -1048576 without one).
  virtual const ActorTransformBounds* Transform() = 0;
  // StickWorldDirection 0x144e060(dir, actor, &mag, 0, 1, 0.02f, g 0x99c1824, 0, 0x4453c00, 0x73420c96, 0, 1, 0).
  virtual void Stick(Vec3* dir, float* mag) = 0;
  virtual int32_t TrackerMode() = 0;      // 0xf2fcd0([cache+0x250])
  virtual float TimeInState() = 0;        // 0x3673d70(drv)
  virtual float DiveHardLandTime() = 0;   // GetHeroTraversalConfig([cache+0x80]) +0x1ce0
  virtual bool HasCache1c0() = 0;         // 0x144c070(cache): [cache+0x1c0] set
  // 0x144c000([cache+0x80], &h, null): a fall longer than h skips the run landing.
  virtual float RunLandMaxFall() = 0;
  virtual const MoverStandard& Mover() = 0;  // [cache+0xf8]
  virtual uint32_t TmF7c0() = 0;          // [drv+0x110] +0x7c0
  virtual uint8_t TmF800() = 0;           // 0x1138820(tm): +0x800 & 1
  virtual bool Tm1138750() = 0;           // 0x1138750(tm): [cache+0xd8]+0x8e0 in the state 0xb263990
  virtual const int32_t* Lock128F68() = 0;  // [cache+0x128] +0x68, null without the object
  virtual bool RequestRollLand(const AnimMotionData& d) = 0;          // 0x119fac0(drv, 0xb248310, &d)
  virtual bool RequestJumpLand(const JumpLandData& d) = 0;          // 0x119fac0 / [drv+0x48] vf+0x50 (0xb246af0)
  virtual bool RequestJumpLandIdle(const JumpLandIdleData& d) = 0;  // 0x119fac0 / [drv+0x48] vf+0x50 (0xb250bc0)
  virtual void SetTransform(const Mat4& m) = 0;  // 0x2cf66b0([actor], &m, [actor]+0x70)
  // 0x29ba730 + 0x2a3eea0(0xbb51c20, 0x168483f6, handle, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0).
  virtual void LandAnimEvent() = 0;

  // HeroStateJumpLocal 0x12ea100 only.
  virtual bool PerchLanding() = 0;        // [drv+0x110] vf+0x6d0 (1): HTM vf218 0x112e110
  virtual bool ProcessorVf27() = 0;       // [0x119f3f0(drv)] vf+0xd8
  // A field of the current clip's HeroParkourTransitionEvent (0x3256dd0(actor, the clip at [cache+0x50]+0x70,
  // 0x91a6e23c), parsed by 0x30a38f0 when the config's first word has bit 0; 0 without): +0x144 for the run
  // landing, +0x154 for the idle one.
  virtual uint32_t ParkourClip(uint32_t field) = 0;

  // The landed step 0x12d4b40.
  virtual bool HasTracker() = 0;          // [cache+0x250]
  // Dive landing (+0x3a8, tracker mode 2 or 4): 0x3409f30(0xa053210, &sphere, 7.0f, &query) with the query on the
  // actor, then the event's +0x138 actor handle, +0x13c 7, +0x150 3, +0x154 100.0f, +0x164 1.0f, +0x144 1.0f, +0x1cc
  // 0xa7edbfbf, flags +0x8 / +0x18 |= 0x8119600.
  virtual void DiveImpact(const Vec4& sphere) = 0;
  virtual bool TrackerPredicting() = 0;   // 0xf30f70(trk)
  virtual void TrackerPredictReset() = 0;  // 0xf2f010(trk, 1e30f, 1e30f)
  virtual void CameraLand() = 0;          // 0x1062590([cache+0x108], 0x5455048)
  virtual void LandedEvent() = 0;  // 0x29ba730 + 0x2a3eea0(0xbb51c20, 0xb47a06a, handle, ...) + driver vf37 (+0x128)
  virtual void FallDistanceStat(float dist) = 0;  // 0x2d38870(stats component, id 'Fall_Distance_On_Land', dist, ...)
};

// HeroCameraManager 0x1062590(cm, name), the camera leveling after a landing (FallLanded's CameraLand, RollLand's
// CameraTag): the TargetSettle description it gives 0x105fce0 for override slot 0, from the vf16 (vtable +0x80)
// matrix: the flattened camera forward, rates scaled by the forward's pitch. The debug name (+0x38) is left 0;
// 0x105fa00 does not keep it.
camera::CameraSettleDesc LandCameraSettle(const Mat4& camera);

// HeroStateFallLocal vf28 0x12d3d70. True when a landing state accepted (after the landed step).
bool FallLanding(JumpLocal& d, FallLocalTail& t, const FallProc& p, const LandGlobals& g, LandingEnv& env);
// 0x12d4b40, after FallLanding's accepted request.
void FallLanded(JumpLocal& d, const FallLocalTail& t, LandingEnv& env);
// HeroStateJumpLocal vf28 0x12ea100.
bool JumpLanding(const JumpLocal& d, const LandGlobals& g, LandingEnv& env);

}  // namespace msm2::state
