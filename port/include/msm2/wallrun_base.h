// MSM2 HeroStateWallRunBaseLocal functions shared by the wall run drivers (WallRunMove, WallRunJumpLocal, ...):
// the base input vf20 0x1414470 and the base OnEnter 0x1414180. L is a driver with the base fields at the base
// offsets; C has the engine calls named as in WallRunWorld.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallrun {

// 0x1414470.
template <class L, class C>
void BaseInput(L& d, C& c) {
  (void)c.TimeInState();
  d.base_held = c.CacheActionHeld(0x74465ea1);
  float mag = d.base_stick_mag;
  Vec3 v = c.StickWorld(&mag, nullptr);
  d.base_stick_mag = mag;
  d.base_stick_dir = v;
}

// 0x1414180(this, q) with q's +0x21, wall reference +0x24, point +0x2c and normal +0x38; vf19 is the driver's
// virtual vf19 (+0x98).
template <class L, class C, class F>
void BaseOnEnter(L& d, uint8_t f21, uint64_t wall_ref, const Vec3& point, const Vec3& normal, C& c, F&& vf19) {
  // 0x3678b70 StateDriverBase::OnEnter -> 0x3673ab0 State::OnEnter.
  d.state_flags |= 4;
  d.state_e9 = f21;
  d.driver_f100 = f21;
  BaseInput(d, c);
  c.AbilityLock();
  c.CameraEnterFlags();
  d.wall_handle = c.ResolveHandle(wall_ref);
  vf19();
  c.ProbeSetWall(point, normal, {0.0f, 0.0f, 0.0f});
  c.Cache2d8Enter();
}

}  // namespace msm2::wallrun
