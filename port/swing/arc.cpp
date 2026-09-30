#include "arc.h"

#include "../math/sse.h"

namespace msm2 {

using detail::sqrt_ss;

namespace {

// 0x311d2f0 BasisFromDirection(out, dir, up). Local copy: msm2::BasisFromDir sets the unit axis with
// (&e.x)[i] = 1, which clang drops for i = 1, 2 (out-of-bounds member access), giving r0 = r1 = 0.
Mat3 BasisFromDir311d2f0(const Vec3& d, const Vec3& u) {
  Vec3 w = {d.z * u.y - d.y * u.z, u.z * d.x - d.z * u.x, d.y * u.x - u.y * d.x};
  float e[3] = {0.0f, 0.0f, 0.0f};
  e[SmallestAxis(d)] = 1.0f;
  Vec3 b1 = {d.z * e[1] - d.y * e[2], d.x * e[2] - d.z * e[0], d.y * e[0] - d.x * e[1]};
  Vec3 b2 = {d.y * b1.z - d.z * b1.y, d.z * b1.x - d.x * b1.z, d.x * b1.y - d.y * b1.x};
  Vec3 r2 = Norm(d);
  b1 = Norm(b1);
  b2 = Norm(b2);
  float c = (b1.x * w.x + b1.y * w.y) + b1.z * w.z;
  float s = (b2.y * w.y + w.x * b2.x) + b2.z * w.z;
  if (c * c + s * s > 0.0f) {
    float m = fmax_sse(fabs_bits(s), fabs_bits(c));
    if (m > 0.0f) {
      float inv = 1.0f / m;
      float s1 = inv * s, c1 = inv * c;
      float k = 1.0f / sqrt_ss(s1 * s1 + c1 * c1);
      c = k * c1;
      s = k * s1;
    }
  } else {
    c = 1.0f;
    s = 0.0f;
  }
  Vec3 r0 = {b1.x * c + b2.x * s, b1.y * c + b2.y * s, b1.z * c + b2.z * s};
  return {{r0, {r0.z * r2.y - r0.y * r2.z, r0.x * r2.z - r0.z * r2.x, r0.y * r2.x - r0.x * r2.y}, r2}};
}

}  // namespace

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
  Mat3 F = BasisFromDir311d2f0(h, u);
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
