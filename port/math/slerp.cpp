// Slerp 0x3129a20, SlerpDir 0x3129880, BasisFromDirection 0x311d2f0.
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
// Inline normalize used inside these functions: max(max(|z|,|y|),|x|) > 0 ? v*(1/m)*(1/sqrt(...)) : v.
inline Vec3 norm_inline(Vec3 v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  if (!(m > 0.0f)) return v;
  float s = 1.0f / m;
  float y = s * v.y, z = s * v.z, x = s * v.x;
  float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
  return {k * x, k * y, k * z};
}
}  // namespace

Vec3 Slerp(const Vec3& a, const Vec3& b, float t) {
  float la = Len(a), lb = Len(b);
  Vec3 ua = a, ub = b;
  if (la >= F(0x38d1b717)) {
    float k = 1.0f / la;
    ua = {a.x * k, a.y * k, a.z * k};
  }
  if (lb >= F(0x38d1b717)) {
    float k = 1.0f / lb;
    ub = {b.x * k, b.y * k, b.z * k};
  }
  float c = (ua.x * ub.x + ua.y * ub.y) + ua.z * ub.z;
  c = fmin_sse(fmax_sse(c, -1.0f), 1.0f);
  Vec3 o = norm_inline({ub.x - ua.x * c, ub.y - ua.y * c, ub.z - ua.z * c});
  float th = Acos(c) * t;
  float sn = Sin(th), cs = Cos(th);
  float len = (lb - la) * t + la;
  return {(ua.x * cs + sn * o.x) * len, (ua.y * cs + sn * o.y) * len, (ua.z * cs + sn * o.z) * len};
}

Vec3 SlerpDir(const Vec3& a, const Vec3& b, float t) {
  float c = (b.x * a.x + b.y * a.y) + b.z * a.z;
  c = fmin_sse(fmax_sse(c, -1.0f), 1.0f);
  Vec3 o = norm_inline({b.x - c * a.x, b.y - c * a.y, b.z - c * a.z});
  float th = Acos(c) * t;
  float sn = Sin(th), cs = Cos(th);
  return {cs * a.x + o.x * sn, o.y * sn + cs * a.y, cs * a.z + o.z * sn};
}

Mat3 BasisFromDir(const Vec3& d, const Vec3& u) {
  Vec3 w = {d.z * u.y - d.y * u.z, u.z * d.x - d.z * u.x, d.y * u.x - u.y * d.x};
  Vec3 e = {0.0f, 0.0f, 0.0f};
  (&e.x)[SmallestAxis(d)] = 1.0f;
  Vec3 b1 = {d.z * e.y - d.y * e.z, d.x * e.z - d.z * e.x, d.y * e.x - d.x * e.y};
  Vec3 b2 = {d.y * b1.z - d.z * b1.y, d.z * b1.x - d.x * b1.z, d.x * b1.y - d.y * b1.x};
  Vec3 r2 = Norm(d);
  b1 = norm_inline(b1);
  b2 = norm_inline(b2);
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
  Mat3 m;
  m.r[0] = r0;
  m.r[1] = {r0.z * r2.y - r0.y * r2.z, r0.x * r2.z - r0.z * r2.x, r0.y * r2.x - r0.x * r2.y};
  m.r[2] = r2;
  return m;
}

}  // namespace msm2
