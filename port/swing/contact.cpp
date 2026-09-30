#include "contact.h"

namespace msm2 {

Vec3 Swing_ContactDamp(SwingDriver& d, SwingEnv& e, const Vec3& V, float dt) {
  Vec3 out = V;
  if (!e.mover->contact) return out;
  const Vec3 n = e.mover->contact_normal;
  Vec3 Vn = Proj(d.vel, n);
  Vec3 Vt = d.vel - Vn;
  float a = Len(Vn), b = Len(Vt);
  float an = fmax_sse(a - (a * 6.0f) * dt, 0.0f);
  float bn = fmax_sse(b - (a * 1.5f) * dt, 0.0f);
  out = SetLen(Vt, bn) + SetLen(Vn, an);
  Vec3 v = Norm(d.vel);
  float c = (n.y * v.y + n.x * v.x) + n.z * v.z;
  if (!(c >= -0.7f) && !d.impact_sent) {
    e.world->Impact(0.0f, a);
    d.impact_sent = 1;
  }
  return out;
}

}  // namespace msm2
