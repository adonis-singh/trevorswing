#include "arc.h"

#include "../math/sse.h"

namespace msm2 {

using detail::sqrt_ss;

SwingArc Swing_ArcAngles(const Vec3& pivot, const Vec3& pos, const Vec3& vel, bool keepSign) {
  SwingArc r;
  Vec3 d = Norm(pivot - pos);
  float dv = (d.x * vel.x + d.y * vel.y) + d.z * vel.z;
  Vec3 vt = {vel.x - d.x * dv, vel.y - d.y * dv, vel.z - d.z * dv};
  Vec3 ax = Norm({vt.y * d.z - vt.z * d.y, vt.z * d.x - vt.x * d.z, vt.x * d.y - vt.y * d.x});
  r.axis = ax;
  float tilt = NegElev(ax) * 57.295776f;
  r.tilt = keepSign ? tilt : fabs_bits(tilt);

  float hx = ax.z, hz = -ax.x;
  float m = fmax_sse(fmax_sse(fabs_bits(hz), 0.0f), fabs_bits(hx));
  if (m > 0.0f) {
    float s = 1.0f / m;
    float a = s * hz, b = s * hx;
    float k = 1.0f / sqrt_ss(a * a + b * b);
    hx = k * b, hz = k * a;
  }
  Vec3 h = {hx, 0.0f, hz};
  Vec3 u = Norm({hz * ax.y, hx * ax.z - hz * ax.x, -(hx * ax.y)});
  Mat3 F = BasisFromDir(h, u);
  const Vec3 &r0 = F.r[0], &r1 = F.r[1], &r2 = F.r[2];

  Vec3 nd = -d;
  float dr = (r0.y * nd.y + r0.x * nd.x) + nd.z * r0.z;
  Vec3 n = Norm({nd.x - r0.x * dr, nd.y - r0.y * dr, nd.z - dr * r0.z});
  Vec3 loc = {(n.x * r0.x + r0.y * n.y) + n.z * r0.z, (n.x * r1.x + n.y * r1.y) + n.z * r1.z,
              (n.x * r2.x + n.y * r2.y) + n.z * r2.z};
  float arc = AngleBetween(loc, {0.0f, 0.0f, -1.0f}) * 57.295776f;
  if (loc.y > 0.0f) arc = loc.z > 0.0f ? 360.0f - arc : -arc;
  r.arc = arc;
  return r;
}

}  // namespace msm2
