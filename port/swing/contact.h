// Swing velocity shaping at the start of Physics and the arc tangent used throughout it.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// 0x13317e0 ContactDamp(this, out, &V, dt). Without a mover contact returns V. With contact the result is
// computed from d.vel (+0x598), not from V: the normal part of d.vel decays by 6/s, the tangential part by
// 1.5*|normal part|. Moving into the contact normal (dot < -0.7) posts Impact(0, |normal part|) once per
// swing (sets d.impact_sent).
Vec3 Swing_ContactDamp(SwingDriver& d, SwingEnv& e, const Vec3& V, float dt);

// 0x13374e0 TangentVel(this, out, &V, &P, clampDown, prevDir, pivot): velocity with the heading and speed of V
// and the pitch of the swing arc around the target (pivot, else the locked pole pivot +0x534 after 0.1 s of
// an unfinished pole swing, else world attach A). With clampDown: pivot below P gives (0, -|V.y|, 0); an
// upward result is flipped (V.y <= 0, and only if it then points along *prevDir when prevDir is given) or
// recomputed for (V.x, -V.y, V.z) without clampDown.
Vec3 Swing_TangentVel(const SwingDriver& d, const SwingEnv& e, const Vec3& V, const Vec3& P, bool clampDown,
                      const Vec3* prevDir, const Vec3* pivot);

}  // namespace msm2
