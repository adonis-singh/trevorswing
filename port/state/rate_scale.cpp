// RateScaleToMatchIncomingSpeed 0x1248fc0 (msm2/state_rate_scale.h).
#include "msm2/state_rate_scale.h"

namespace msm2::state {

bool RateScaleToMatchIncomingSpeed(bool target, float tIn, bool location, float* rate, RateScaleEnv& e) {
  const sf t = tIn, zero = 0.0f, one = 1.0f;
  if (!target || !(t > zero)) return false;
  e.RateWindow();
  const Vec3 v = e.MoverVelocity();
  Vec3 T = e.TargetPosition();
  if (location) T = e.LocationPos();
  const Vec3 h = e.HeroPosition();
  sf dx = sf(T.x) - sf(h.x), dz = sf(T.z) - sf(h.z), dy = sf(T.y) - sf(h.y);
  sf margin = 0.5f;
  uint32_t fbb4;
  if (e.Manager(&fbb4) && fbb4 == 0) {
    const float now = e.AnimTime();
    const Vec3 r = e.AnimRootDelta(now, float(t));
    const Mat4 m = e.HeroMatrix();
    margin = 0.0f;
    const sf ry = r.y, rx = r.x, rz = r.z;
    dx = (ry * sf(m.r[1].x) + rx * sf(m.r[0].x)) + rz * sf(m.r[2].x);
    dy = (ry * sf(m.r[1].y) + rx * sf(m.r[0].y)) + rz * sf(m.r[2].y);
    dz = (ry * sf(m.r[1].z) + rx * sf(m.r[0].z)) + rz * sf(m.r[2].z);
  }
  const sf m = fmax_sse(fmax_sse(fabs_bits(dy), fabs_bits(dz)), fabs_bits(dx));
  sf dist;
  if (m > zero) {
    const sf k = one / m;
    const sf y = k * dy, z = k * dz, x = k * dx;
    const sf len = sqrt_ss((y * y + x * x) + z * z);
    const sf inv = one / len;
    dx = inv * x;
    dy = inv * y;
    dz = inv * z;
    dist = len * m;
  } else {
    dist = 0.0f;
  }
  const sf along = (dx * sf(v.x) + dy * sf(v.y)) + dz * sf(v.z);
  const sf need = fmax_sse(dist - margin, zero) / t;
  sf r = one;
  if (need > zero) r = along / need;
  *rate = float(fmin_sse(fmax_sse(r, sf(0.66f)), sf(3.0f)));
  return true;
}

}  // namespace msm2::state
