// Swing velocity shaping at the start of Physics and the arc tangent used throughout it.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// 0x13317e0 ContactDamp(this, out, &V, dt). Without a mover contact returns V. With contact the result is
// computed from d.vel (+0x598), not from V: the normal part of d.vel decays by 6/s, the tangential part by
// 1.5*|normal part|. Moving into the contact normal (dot < -0.7) posts Impact(0, |normal part|) once per
// swing (sets d.impact_sent).
Vec3 Swing_ContactDamp(SwingDriver& d, SwingEnv& e, const Vec3& V, float dt);

}  // namespace msm2
