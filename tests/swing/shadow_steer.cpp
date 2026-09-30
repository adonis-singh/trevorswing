// Shadows for port/swing/steer.cpp.
#include "shadow.h"
#include "steer.h"

using msm2::Vec3;

namespace {

MS float* shadow_engage_boost(uint8_t* drv, float* out, const float* v, const float* t, float h) {
  ts::ShadowCall s("EngageBoost", drv);
  Vec3 p = msm2::Swing_EngageBoost(s.d, s.env, s.vec(v), s.vec(t), h);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_engage_boost)>(0x13327d0)(drv, out, v, t, h);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(EngageBoost, 0x13327d0, shadow_engage_boost, {0x1334d5f});

MS float* shadow_steer_to_tangent(uint8_t* drv, float* out, const float* v, const float* t, const float* a,
                                  float tilt, float h) {
  ts::ShadowCall s("SteerToTangent", drv);
  Vec3 p = msm2::Swing_SteerToTangent(s.d, s.vec(v), s.vec(t), s.vec(a), h);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_steer_to_tangent)>(0x13332b0)(drv, out, v, t, a, tilt, h);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(SteerToTangent, 0x13332b0, shadow_steer_to_tangent, {0x1334da2});

MS float* shadow_pivot_shift(uint8_t* drv, float* out, const float* a, const float* p, const float* u,
                             const float* n, float h) {
  ts::ShadowCall s("PivotShift", drv);
  Vec3 r = msm2::Swing_PivotShift(s.d, s.env, s.vec(a), s.vec(p), s.vec(u), s.vec(n), h);
  s.store(out, r);
  s.original();
  ts::original<decltype(&shadow_pivot_shift)>(0x1335f80)(drv, out, a, p, u, n, h);
  s.cmp("out", r, out);
  return out;
}
SWING_SHADOW(PivotShift, 0x1335f80, shadow_pivot_shift, {0x1335101});

}  // namespace
