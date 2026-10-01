// HeroStateJumpLocal::OnExit 0x12e8050 and HeroStateFallLocal::OnExit 0x12d2f60 (docs/re/swing-state-machine.md,
// "Jump and Fall driver OnExit"). The driver is the FallDriver layout; a Jump driver is its first 0x3a0 bytes.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_swing_proc.h"

namespace msm2::state {

// Next-state ClassInfo RVAs the OnExits compare against (0 = no next state).
constexpr uint32_t kClassJumpLocal = 0xb247140;
constexpr uint32_t kClassWebZipLocal = 0xb2551c0;
constexpr uint32_t kClassWingsuitGlideLocal = 0xb2600d0;
constexpr uint32_t kClassSwingLocal = 0xb24b850;
// Components the OnExits look up on the actor (Actor_FindComponent 0x29bd860 / 0x29bea20).
constexpr uint32_t kClassMoveInputLock = 0xb1f41a0;
constexpr uint32_t kClassHeroStuckFallTracker = 0xb1f2ed0;

// MoverStandard +0x2bc (moving-surface contact) fields the Fall OnExit landing event reads.
struct MoverSurface {
  uint8_t pad0[0xb4];
  Vec3 dir;            // +0xb4
  Vec3 pos;            // +0xc0
  uint8_t padcc[0x164 - 0xcc];
  uint32_t f164;       // +0x164 -> event +0x138
  uint8_t pad168[0x1a3 - 0x168];
  uint8_t active;      // +0x1a3
};
static_assert(offsetof(MoverSurface, dir) == 0xb4 && offsetof(MoverSurface, pos) == 0xc0 &&
              offsetof(MoverSurface, f164) == 0x164 && sizeof(MoverSurface) == 0x1a4);

// HeroSwingConfig fields read by 0xf2d500.
struct SwingDiveExitConfig {
  float f1028, f1038, f103c, f1040, f1044;
};

// Objects outside the driver that the OnExits write or read. Pointers are null when the slot is.
struct AirExitObjects {
  uint32_t* cacheD0;           // [cache+0xd0] +0x744 (HeroStateBaseLocal::OnExit 0x119f330)
  uint32_t* weaponD8;          // [cache+0xd8] +0x870
  uint32_t* graph48;           // [cache+0x50] hero anim graph +0x48
  uint8_t* cam1302;            // [cache+0x108] HeroCameraManager +0x1302
  TraversalTrackerExit* trk;   // [cache+0x250]
  uint8_t* tmAe0;              // [drv+0x110] HeroTransitionManager +0xae0 (dword), +0xae4 (byte)
  bool obj1b8, moverManager;   // [cache+0x1b8], [cache+0xf0] are set
  const MoverSurface* surface; // [cache+0xf8] MoverStandard +0x2bc; null without a mover
  const Mat4* actorXf;         // [actor+0]; nullptr selects the identity at 0xa019980
};

struct AirOnExitEnv {
  virtual bool NextIsA(uint32_t classInfo) = 0;      // 0x29ba530(next, classInfo)
  virtual void DeactivateComponent(uint32_t classInfo) = 0;  // component found: 0x29ba570(comp, 0)
  virtual void TrickRewardExit() = 0;                // TrickRewardManager 0xb224850 found: 0x1164280(comp)
  virtual void Obj1b8Exit() = 0;                     // 0x1156bc0([cache+0x1b8])
  virtual double Now() = 0;                          // double 0xc10e6e0
  virtual void MoverManagerExit() = 0;               // 0x350c8e0([cache+0xf0], 0.0f)
  virtual void DeactivateHandle(uint32_t handle) = 0;  // 0x29bd7b0(&handle) resolves: 0x29ba570(obj, 0)
  virtual bool MovingSurfaceRiderExit() = 0;         // MovingSurfaceRider 0xc22cdf0 found: 0x3533ce0(comp, 0), true
  virtual void WingsuitManagerExit() = 0;            // HeroWingsuitManager 0xb224720 found: 0x1162e40(comp, 0)
  // HeroTraversalCameraShaker 0xb1f6f00 found: 0xf81150(comp, next is HeroStateSwingLocal), comp +0x7c = 0.
  virtual void CameraShakerExit(bool toSwing) = 0;
  virtual void CameraPitchLimits(const uint8_t block[0x38]) = 0;  // 0x10616d0([cache+0x108], block, 1)
  virtual bool AbilityLocked(uint32_t index) = 0;    // HeroAbilityLock [cache+0x60] vf14 0x33cf2b0(index)
  virtual uint32_t Dodge1d30() = 0;                  // [cache+0x168] HeroDodgeManager +0x1d30
  virtual void DodgeContinue() = 0;                  // HeroDodgeManager_Continue 0x1089220([cache+0x168])
  // 0x2a3eea0(0xbb51c20, 0x90f87a42, 0x29ba730(drv), 0, 1, ...): event +0x138 = f164, +0x8/+0x18 |= 0x200,
  // 0x2ffd240(event+0x48, &basis), 0x2ffddb0(event+0x68, &basis.r[3]).
  virtual void LandingEvent(uint32_t f164, const Mat4& basis) = 0;
  virtual SwingDiveExitConfig DiveExitConfig() = 0;  // 0xf2d500: GetHeroSwingConfig([[trk+0x48]+0x80])
  virtual void ReleaseHandle(uint32_t handle) = 0;   // 0x29bd730: like DeactivateHandle; the caller zeroes the field
};

// 0x12e8050(drv, next): HeroStateBaseLocal::OnExit 0x119f330 inlined. next = ClassInfo RVA of the next state.
void JumpDriverOnExit(FallDriver& s, uint32_t next, const AirExitObjects& o, AirOnExitEnv& env);
// 0x12d2f60(drv, next): JumpDriverOnExit, then the Fall part.
void FallDriverOnExit(FallDriver& s, uint32_t next, const AirExitObjects& o, AirOnExitEnv& env);

}  // namespace msm2::state
