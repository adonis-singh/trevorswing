// Swing arc angles: where the hero is on the swing arc around a pivot.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

struct SwingArc {
  Vec3 axis;   // unit normal of the swing plane
  float tilt;  // degrees; 0 = vertical swing plane
  float arc;   // degrees; 0 = level behind the pivot, 90 = bottom, 180 = level in front
};

// 0x132a410 ArcAngles(pivot, pos, vel, outAxis, outTilt, outArc, keepSign): tilt = NegElev(axis)*57.295776,
// made non-negative unless keepSign.
SwingArc Swing_ArcAngles(const Vec3& pivot, const Vec3& pos, const Vec3& vel, bool keepSign);

}  // namespace msm2
