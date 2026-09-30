// Shadows for port/swing/common.cpp.
#include "common.h"
#include "shadow.h"

using msm2::Vec3;

namespace {

MS float* shadow_attach_a(uint8_t* drv, float* out) {
  ts::ShadowCall s("WorldAttachA", drv);
  Vec3 p = msm2::Swing_WorldAttachA(s.d);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_attach_a)>(0x1339490)(drv, out);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(WorldAttachA, 0x1339490, shadow_attach_a, {0x13346d3});

MS float* shadow_attach_b(uint8_t* drv, float* out) {
  ts::ShadowCall s("WorldAttachB", drv);
  Vec3 p = msm2::Swing_WorldAttachB(s.d);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_attach_b)>(0x1339540)(drv, out);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(WorldAttachB, 0x1339540, shadow_attach_b, {0x13346df});

MS float* shadow_drag(uint8_t* drv, float* out, const float* v, float h) {
  ts::ShadowCall s("Drag", drv);
  Vec3 p = msm2::Swing_Drag(s.d, s.vec(v), h);
  s.store(out, p);
  s.original();
  ts::original<decltype(&shadow_drag)>(0x1332a60)(drv, out, v, h);
  s.cmp("out", p, out);
  return out;
}
SWING_SHADOW(Drag, 0x1332a60, shadow_drag, {0x1334dcc});

}  // namespace
