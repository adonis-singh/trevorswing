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

}  // namespace
