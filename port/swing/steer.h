// Swing velocity shaping inside the Physics loop: engage boost, steering toward the arc tangent, pivot shift
// and stick steering.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// 0x13327d0 EngageBoost(this, out, &V, &T, h): speeds V up along T toward boost_speed at the start of a swing.
// Writes boost_active (cleared when the boost ends) and boost_accel.
Vec3 Swing_EngageBoost(SwingDriver& d, SwingEnv& e, const Vec3& V, const Vec3& T, float h);

// 0x13332b0 SteerToTangent(this, out, &V, &T, &A, tilt, h): rotates V toward the arc tangent T. The original's
// tilt argument (stack, [rsp+0x30] at the call) is not read. Writes steer_timer and steer_ang_vel.
Vec3 Swing_SteerToTangent(SwingDriver& d, const Vec3& V, const Vec3& T, const Vec3& A, float h);

// 0x1335f80 PivotShift(this, out, &A, &P, &U, &N, h): simulation pivot, A moved toward the plane through P
// normal to N. Writes pivot_w, pivot_timer and, in a loop-de-loop, locked_pivot.
Vec3 Swing_PivotShift(SwingDriver& d, SwingEnv& e, const Vec3& A, const Vec3& P, const Vec3& U, const Vec3& N,
                      float h);

// 0x1331c40 Steering(this, &V, &P, h): turns V about +Y toward the stick direction. Writes V only (P is read).
// Driver writes: steer_delay, steer_enable, flick, turn_ramp, cam_turn, wall_scale, turn_ang_vel. Queries the
// camera turn once when it gets past the early returns.
void Swing_Steering(SwingDriver& d, SwingEnv& e, Vec3& V, const Vec3& P, float h);

}  // namespace msm2
