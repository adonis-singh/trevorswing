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
// and the pitch of the swing arc around the target (pivot, else the locked loop pivot +0x534 after 0.1 s of
// an unfinished loop-de-loop, else world attach A). With clampDown: pivot below P gives (0, -|V.y|, 0); an
// upward result is flipped (V.y <= 0, and only if it then points along *prevDir when prevDir is given) or
// recomputed for (V.x, -V.y, V.z) without clampDown.
Vec3 Swing_TangentVel(const SwingDriver& d, const SwingEnv& e, const Vec3& V, const Vec3& P, bool clampDown,
                      const Vec3* prevDir, const Vec3* pivot);

// 0x1332c90 ModeAndDamping(this, out, &V, &dir, &A, dt): advances the swing mode (+0x698) from the arc angle
// of P0 around world attach B along dir, then returns V slowed by pull-back / past-apex damping (V unchanged
// during an unfinished loop-de-loop). The pull-back test reads the heading of d.vel (+0x598), the rest reads V.
// Writes +0x540, +0x604, +0x608, +0x674, +0x675, +0x698, +0x69c, +0x6a0, proc f2ed / f2ee, trk flags76e.
Vec3 Swing_ModeAndDamping(SwingDriver& d, SwingEnv& e, const Vec3& V, const Vec3& dir, const Vec3& A, float dt);

}  // namespace msm2
