// HeroStateSwingLocal::OnEnter 0x132f260: swing driver initialisation from the HeroStateSwing transition
// data (docs/re/swing-state-machine.md).
#pragma once
#include "msm2/state.h"

namespace msm2::state {

// HeroStateSwing transition data (constructor 0x13296d0, 0x84 bytes) as OnEnter reads it.
struct SwingEnterData {
  uint8_t pad0[0x21];
  uint8_t f21;           // +0x21 State::OnEnter: copied to driver +0xe9 and +0x100
  uint8_t pad22[2];
  uint8_t target[8];     // +0x24 attach entity reference (0x132c1a0), resolved by 0x34d2e50 to a handle
  Vec3 localP;           // +0x2c attach point in the entity's space (-> driver +0x4f8, +0x528)
  Vec3 localA;           // +0x38 (-> driver +0x504)
  SwingStartData start;  // +0x44 TransitionSwing request block
};
static_assert(sizeof(SwingEnterData) == 0x84 && offsetof(SwingEnterData, localP) == 0x2c &&
              offsetof(SwingEnterData, start) == 0x44);

// SwingStartData.flags bits read by OnEnter. TransitionSwing sets 2, 0x40, 0x100 and 0x200; 1, 4 and 8 come
// from other requesters.
enum SwingEnterFlag : uint16_t {
  kEnterStickAngle = 0x1,    // driver +0x684 = start.f68
  kEnterVel = 0x2,           // velocity = start.dir (TransitionSwing: request direction)
  kEnterBlend = 0x4,         // driver +0x5f8 = start.f78
  kEnterUpswing = 0x8,       // mode 1 when the velocity points up
  kEnterDive = 0x40,         // driver +0x72b (TransitionSwing: dive request)
  kEnterCurStick = 0x100,    // driver +0x684 = stick angle +0x464; driver +0x72c (TransitionSwing: 0xf310d0(trk))
  kEnterDivePerk = 0x200,    // driver +0x674 (TransitionSwing: dive with the perk, dir = dive direction)
};

// HeroTraversalTracker +0x480 SwingMotionSpeedParams (driver +0x3a0).
struct SwingMotionSpeedParams {
  uint8_t hdr[8];
  float TerminalVelocityPureMax;
  float TermVelFallSpeedMin, TermVelFallSpeedMax;  // +0x0c
  float TermVelFallBonusMin, TermVelFallBonusMax;  // +0x14
  float SpeedBoostTarget, SpeedBoostAccel, SpeedBoostAccelAccel;  // +0x1c
};
static_assert(sizeof(SwingMotionSpeedParams) == 0x28 && offsetof(SwingMotionSpeedParams, SpeedBoostAccelAccel) == 0x24);

// HeroTraversalTracker +0x708 SwingDragItem (driver +0x3a8), fields up to MaxSpeed.
struct SwingDragItem {
  uint8_t hdr[8];
  float MomentumValue, CoefFull, CoefZero, CoefBack, UpCoefFull, UpCoefZero, UpCoefBack, FallGravity;
  float MaxSpeed;  // +0x28
};
static_assert(sizeof(SwingDragItem) == 0x2c && offsetof(SwingDragItem, MaxSpeed) == 0x28);

// What InitVelocity 0x13371b0 reads from other objects.
struct SwingInitVelEnv {
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] MoverStandard vf16 0x350f0e0(excludePlatform = 1)
  // 0xf489c0(SwingPointHunter [cache+0x280], &vel): vel = hunter +0xfa78 when hunter +0xfa84 is set.
  virtual void HunterVelOverride(Vec3* vel) = 0;
  virtual float HunterCamTurnBlend() = 0;  // SwingPointHunter +0xfb84
};

// 0x13371b0: driver +0x598 velocity, +0x5f8 entry blend (0 = blend the mover velocity in, 1 = none) and
// +0x729 (stick reversed against the travel direction) from the hero's velocity at entry, the camera
// forward (+0x414 row 2), the stick (+0x454, +0x460) and the hunter's camera-turn blend.
void SwingInitVelocity(SwingLocal& s, SwingInitVelEnv& env);

struct SwingEnterEnv : SwingInitVelEnv {
  virtual uint32_t AttachHandle(const uint8_t target[8]) = 0;  // 0x34d2e50(&data+0x24): 0 when unresolved
  virtual void AttachTransform() = 0;             // 0x1339720(drv): attachM, attachT from the attach object
  virtual Vec3 Position() = 0;                    // 0x29ba760(drv): actor transform translation
  virtual float Dt() = 0;                         // 0x29ba820(drv): (float)frame dt 0xc10e6e8 * drv+0x18
  virtual const Mat4& Transform() = 0;            // [actor+0] world transform (default 0xa019980 without one)
  virtual void SetStateValue(uint8_t* sv, uint8_t v) = 0;  // 0x3676910(sv, v): value, previous, flags, time
  virtual void UpdateInputAndConfig() = 0;        // port-swing 0x1333910(drv, 0.0f)
  // port-swing Swing_TangentVel 0x13374e0(drv, &out, &vel, &pos, 1, nullptr, nullptr).
  virtual Vec3 TangentVel(const Vec3& vel, const Vec3& pos) = 0;
  virtual uint64_t MessageType(const char* name) = 0;  // 0x3505f00(name)
  virtual void ColliderInit() = 0;                // 0x1466c90(drv+0x140, drv)
  // 0xf2ed10(trk, HeroSwingConfig +0xeb8, +0xebc, 0.5f, 1) (tracker::MomentumPenalty, then MomentumUpdate at dt 0),
  // called when driver +0x729 is set.
  virtual void TrackerEntryPenalty() = 0;
  virtual void TrackerSwingEnter() = 0;           // 0xf32690(trk); trk+0x76e |= 0x10
  virtual const SwingMotionSpeedParams& SpeedParams() = 0;  // *(drv+0x3a0) (set by UpdateInputAndConfig)
  virtual const SwingDragItem& DragItem() = 0;               // *(drv+0x3a8)
  // 0x348a6b0([[cache+0xa0]+0x50], 0x4453c00, 0x73420c96, &mag, angle): stick magnitude; writes the angle.
  virtual float StickPolar(float* angle) = 0;
  virtual void MacroState() = 0;                  // [cache+0xa8] HeroMacroState vf+0x50 0xf1b350(0x1000)
  virtual uint32_t TmF7d0() = 0;                  // [drv+0x110] HeroTransitionManager +0x7d0
  virtual void CacheD0Flag() = 0;                 // [cache+0xd0]+0x744 |= 1
  virtual void CameraEnter() = 0;                 // 0x105ea30([cache+0x108] HeroCameraManager)
  virtual void Cache2d8Mode() = 0;                // [cache+0x2d8]+0x240 = 2
  virtual uint32_t ComponentF1c() = 0;            // actor component ClassInfo 0xb2621c0 +0x1c (0 without)
  virtual uint32_t ActorHandle() = 0;             // 0x29ba730(drv)
  // 0x2a3eea0(0x14bb51c20, 0x4bda4014, handle, 0, 0, 0, 0, 0, 1, 0.0f, 0.0f, 0, 0).
  virtual void EnterEvent(uint32_t handle) = 0;
  // 0x29b9ef0(drv, handler): i = 0: 0x1413395f0 on [0x14ba802d8], i = 1: 0x1413396d0 on [0x14c2750c8]
  // (both flags 0x10101), i = 2: 0x1413396e0 on [0x14ba80678] (flags 0).
  virtual void Subscribe(int i) = 0;
};

// 0x132f260. d is the HeroStateSwing transition data.
void SwingOnEnter(SwingLocal& s, const SwingEnterData& d, SwingEnterEnv& env);

}  // namespace msm2::state
