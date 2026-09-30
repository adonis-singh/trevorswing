// Shadows for port/swing/contact.cpp.
#include "contact.h"
#include "shadow.h"

using msm2::Vec3;

namespace {

MS float* shadow_contact_damp(uint8_t* drv, float* out, const float* v, float dt) {
  ts::ShadowCall s("ContactDamp", drv);
  Vec3 p = msm2::Swing_ContactDamp(s.d, s.env, s.vec(v), dt);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_contact_damp)>(0x13317e0)(drv, out, v, dt);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(ContactDamp, 0x13317e0, shadow_contact_damp, {0x13346f3});

MS float* shadow_tangent_vel(uint8_t* drv, float* out, const float* v, const float* p, uint8_t clampDown,
                             const float* prevDir, const float* pivot) {
  ts::ShadowCall s("TangentVel", drv);
  Vec3 r = msm2::Swing_TangentVel(s.d, s.env, s.vec(v), s.vec(p), clampDown != 0,
                                  s.arg(reinterpret_cast<const Vec3*>(prevDir)),
                                  s.arg(reinterpret_cast<const Vec3*>(pivot)));
  s.store(out, r);
  s.original();
  ts::original<decltype(&shadow_tangent_vel)>(0x13374e0)(drv, out, v, p, clampDown, prevDir, pivot);
  s.cmp("out", r, out);
  return out;
}
SWING_SHADOW(TangentVel, 0x13374e0, shadow_tangent_vel, {0x1334914, 0x1334e26, 0x1334ebe, 0x1335ac1});

MS float* shadow_mode_damping(uint8_t* drv, float* out, const float* v, const float* dir, const float* a, float dt) {
  ts::ShadowCall s("ModeAndDamping", drv);
  Vec3 r = msm2::Swing_ModeAndDamping(s.d, s.env, s.vec(v), s.vec(dir), s.vec(a), dt);
  s.store(out, r);
  s.original();
  ts::original<decltype(&shadow_mode_damping)>(0x1332c90)(drv, out, v, dir, a, dt);
  s.cmp("out", r, out);
  return out;
}
SWING_SHADOW(ModeAndDamping, 0x1332c90, shadow_mode_damping, {0x1334729});

}  // namespace
