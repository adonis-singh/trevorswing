// Swing loop subfunctions after the line constraint: gravity, floor lift, look-ahead, speed limit, swing floor.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// 0x1337cb0 Gravity(this, &U, arc, tilt, lineLen, h): vertical acceleration for the sub-step. h is not read.
float Swing_Gravity(const SwingDriver& d, const Vec3& U, float arc, float tilt, float lineLen);

// 0x133c4c0 FloorLift(this, &Pc, arc, h): updates +0x594 (lift_down). Reads Pc only.
void Swing_FloorLift(SwingDriver& d, const SwingEnv& e, const Vec3& Pc, float arc, float h);

// 0x1331320 LookAhead(this, &Pc, h): updates +0x55c (look_vel) and moves Pc in place.
void Swing_LookAhead(SwingDriver& d, const SwingEnv& e, Vec3& Pc, float h);

// 0x1336440 SpeedLimit(this, out, &V, &T, lenS, h): V capped by the swing speed limits.
Vec3 Swing_SpeedLimit(const SwingDriver& d, const SwingEnv& e, const Vec3& V, const Vec3& T, float lenS, float h);

// 0x13366c0 SwingFloor(this, out, &V, &P, &Pc, &piv, tilt, arc, h): new position; updates +0x580..+0x594.
// The original reads P after writing out, so out must not alias P (it does not at the Physics call site).
Vec3 Swing_SwingFloor(SwingDriver& d, const Vec3& V, const Vec3& P, const Vec3& Pc, const Vec3& piv, float tilt,
                      float arc, float h);

}  // namespace msm2
