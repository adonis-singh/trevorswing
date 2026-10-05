// HeroTransitionManager's free-run launch off the ground. Run vf28 0x1304730, Strafe 0x1320610, JumpLand vf12
// 0x12e61d0 and 0x1204be0 call vf102 0x1114d00 every frame. With the stick held and the free-run button down (TM
// +0x802 bit 6) vf98 0x1113b30 tries the free-run mount, a dive-off ground jump when the kept target is over a
// drop, then TransitionJumpDownFromLedge vf100 0x1113f00. That one probes the ground ahead and, over a drop, requests
// HeroStateParkourPivotToDismountJump (0xb247bb0), a type-2 ground jump (drops over 5 m) or HeroStateJumpDismount
// (0xb2462b0).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/freerun.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_ground_jump.h"

namespace msm2::state {

// HeroJumpDownFromLedgeParams (0x1c bytes).
struct JumpDownParams {
  uint32_t f00;    // +0x00 not read
  Vec3 dir;        // +0x04
  uint32_t anim;   // +0x10 0: picked from the locomotion state
  float dist;      // +0x14 probe distance ahead
  uint8_t mount;   // +0x18 try the free-run mount (+0x348) and the wall run entry (+0x328) first
  uint8_t force;   // +0x19 no clearance or drop gate
  uint8_t run;     // +0x1a counts as the free-run button
  uint8_t pad1b;
};
static_assert(offsetof(JumpDownParams, anim) == 0x10 && offsetof(JumpDownParams, mount) == 0x18 &&
              sizeof(JumpDownParams) == 0x1c);

// The HeroStateParkourPivotToDismountJump request (0x12f6650 on 0x119e0f0 on 0x3674cd0).
struct PivotDismountRequest {
  uint32_t typeId;       // +0x00 global 0xb247c2c
  uint8_t size;          // +0x04 0x40
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 and +0x23 not written
  Vec3 dir;              // +0x24
  float pivot;           // +0x30 2 LinearStep(turn, -pi, pi) - 1
  float dist;            // +0x34 the params' distance, -1 when TM +0x7d0 bits 19/20 and the near probe is over 1 m
  uint32_t anim;         // +0x38
  uint8_t run;           // +0x3c params +0x1a
  uint8_t variant;       // +0x3d the random anim pair was picked
  uint8_t mount;         // +0x3e params +0x18
  uint8_t pad3f;
};
static_assert(offsetof(PivotDismountRequest, dir) == 0x24 && offsetof(PivotDismountRequest, anim) == 0x38 &&
              sizeof(PivotDismountRequest) == 0x40);

// Fields of the hero's other objects these functions read directly.
struct JumpDownWorld {
  bool cache78;          // HeroPointerCache +0x78 non-null
  bool cache288;         // HeroPointerCache +0x288 non-null
  bool cache240;         // HeroPointerCache +0x240 (HeroFreeRunTargeting) non-null
  int32_t lock128;       // [HeroPointerCache+0x128] +0x68, non-zero: no launch
  float dropoffReach;    // [HeroPointerCache+0xe8] +0x48c
  float stickMin;        // global 0x99c181c
  double now;            // global 0xc10e6e0
  uint32_t dismountTypeId;  // global 0xb24632c
  uint32_t pivotTypeId;     // global 0xb247c2c
};

struct JumpDownEnv : SwingJumpFillEnv {
  virtual int32_t CombatMode() = 0;              // 0x1069280([HeroPointerCache+0x78])
  virtual float Clearance(const Vec3& dir) = 0;  // 0xf5f1a0([HeroPointerCache+0x288], &dir)
  // Sphere sweep 0x2c00950 radius 0.2 on world [0x9f57530] (query 0x2bcdee0(q, 8) without the hero actor, filter
  // 0x542fd40): the first hit's y (0x2bf1a40).
  virtual bool DownSweep(const Vec3& from, const Vec3& to, float* hitY) = 0;
  virtual bool NearDropoff() = 0;                // 0xf0c150(5, 5, actor)
  virtual bool ActionPressed() = 0;              // 0x1056430([tm+0x60], 0x83646ce7, 0.2, -1, 0, 0)
  virtual bool Setting59() = 0;                  // 0x3603cd0(0xb6c9270, 0x59) == 1
  // [HeroPointerCache+0x50] graph +0x70 state (Handle_Get 0x28d2480, EntityRegistry_Lookup 0x28b6720 on
  // 0xba9da60): its hash, 0 without one.
  virtual uint32_t LocomotionState() = 0;
  virtual uint32_t Random() = 0;                 // Xorshift128 0x307ec20
  virtual bool Mount(bool b, bool c) = 0;        // tm vf+0x348 0x1114e70(tm, 0, 0, 0, b, null, c)
  virtual bool WallRunEntry(const Vec3& dir, uint32_t state) = 0;  // tm vf+0x328 0x1114ba0(tm, &dir, state)
  virtual Vec3 DropoffHighest() = 0;             // Dropoff_HighestPoint 0xf0bb50([HeroPointerCache+0xe8], &p, 20, 8)
  virtual bool GroundJump(const SwingJumpData& d) = 0;  // tm vf+0x2a8 TransitionGroundJump(tm, 2, 1, null, &d, 0.2)
  virtual Vec3 MoverVelocity() = 0;              // [HeroPointerCache+0xf8] vf+0x80(&v, 0)
  virtual bool RequestPivot(const PivotDismountRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb247bb0, &r)
  virtual bool RequestDismount(const FallData& j) = 0;           // [tm+0x50] vf+0x50(0xb2462b0, &j), 0xa4 bytes
  virtual bool InputHeld() = 0;                  // [tm+0x50] byte +0xe38
};

// TransitionJumpDownFromLedge, TM vf100 0x1113f00. Writes TM +0xa98 only.
bool TransitionJumpDownFromLedge(TransitionManager& tm, const JumpDownParams& p, const JumpDownWorld& w,
                                 JumpDownEnv& env);

struct FreeRunLaunchEnv : JumpDownEnv {
  // 0x10a11c0([HeroPointerCache+0x240]): the kept fit (+0x5c24) when its +0x41 is set, else null.
  virtual const freerun::FitTarget* LaunchTarget() = 0;
  virtual float TargetReach() = 0;               // 0x10a1130([HeroPointerCache+0x240])
  virtual bool FreeRun(bool a) = 0;              // tm vf+0x308 TransitionFreeRun 0x1112f90(tm, a, null, 2pi, 0, 0)
};

// TM vf98 0x1113b30(tm, b, unused, reach, dir): dir null means the stick (TM +0x760).
bool TransitionFreeRunLaunch(TransitionManager& tm, bool b, bool reach, const Vec3* dir, const JumpDownWorld& w,
                             FreeRunLaunchEnv& env);

// TM vf102 0x1114d00(tm, a). Writes TM +0xad8 after a launch.
bool TransitionGroundFreeRun(TransitionManager& tm, bool a, const JumpDownWorld& w, FreeRunLaunchEnv& env);

// The TM calls of vf99 / vf104.
struct LedgeExitEnv {
  virtual bool JumpDown(const JumpDownParams& p) = 0;  // tm vf+0x320 TransitionJumpDownFromLedge 0x1113f00
  virtual bool FreeRunLaunch() = 0;                    // tm vf+0x348 0x1114e70(tm, 0, 0, 0, 0, ledge, 0)
};

// The gate vf99 and vf104 share: the stick magnitude TM +0x7d4 not under stickMin (global 0x99c181c; NaN passes) and
// TM +0xaa0 (the free-run hold time the HTM input update 0x113d250 keeps) not under 0.25, or 0.4 with TM +0xa9d set
// (NaN passes).
// TM vf99 0x1113e10(tm): through the gate, without TM +0x7c4 bits 4 and 8 and with the tracker's jump charge
// ([[tm+0x658]+0x250] +0x2fc) at most 0.05 (NaN fails), TransitionJumpDownFromLedge along the TM stick (+0x760) with
// distance 0.66, anim 0 and no mount, force or run (+0x1b not written).
bool TransitionJumpDownStick(const TransitionManager& tm, float stickMin, float charge, LedgeExitEnv& env);
// TM vf104 0x1114df0(tm, ledge): through the gate, the free-run launch 0x1114e70(tm, 0, 0, 0, 0, ledge, 0).
bool TransitionFreeRunLaunchHeld(const TransitionManager& tm, float stickMin, LedgeExitEnv& env);

}  // namespace msm2::state
