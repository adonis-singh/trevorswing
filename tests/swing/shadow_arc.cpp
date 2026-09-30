// Shadows for port/swing/arc.cpp.
#include "arc.h"
#include "shadow.h"

using msm2::Vec3;

namespace {

MS void shadow_arc(const float* pivot, const float* pos, const float* vel, float* axis, float* tilt, float* arc,
                   uint8_t keepSign) {
  ts::ShadowCall s("ArcAngles", ts::physics_world().drv);
  msm2::SwingArc p = msm2::Swing_ArcAngles(s.vec(pivot), s.vec(pos), s.vec(vel), keepSign != 0);
  s.store(axis, p.axis);
  s.store(tilt, p.tilt);
  s.store(arc, p.arc);
  s.original();
  ts::original<decltype(&shadow_arc)>(0x132a410)(pivot, pos, vel, axis, tilt, arc, keepSign);
  s.cmp("axis", p.axis, axis);
  s.cmp("tilt", p.tilt, *tilt);
  s.cmp("arc", p.arc, *arc);
}
SWING_SHADOW(ArcAngles, 0x132a410, shadow_arc, {0x1334d41, 0x133229f, 0x1332da9});

}  // namespace
