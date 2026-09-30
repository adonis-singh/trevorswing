// Slerp 0x3129a20, SlerpDir 0x3129880, BasisFromDirection 0x311d2f0 and its variants 0x311dad0, 0x311e700.
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
// Inline normalize used inside these functions: max(max(|z|,|y|),|x|) > 0 ? v*(1/m)*(1/sqrt(...)) : v.
inline V3s norm_inline(V3s v) {
  sf m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  if (!(m > 0.0f)) return v;
  sf s = sf(1.0f) / m;
  sf y = s * v.y, z = s * v.z, x = s * v.x;
  sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return {k * x, k * y, k * z};
}
}  // namespace

Vec3 Slerp(const Vec3& a, const Vec3& b, float t_) {
  sf t = t_;
  sf la = Len(a), lb = Len(b);
  V3s ua = S(a), ub = S(b);
  if (la >= F(0x38d1b717)) {
    sf k = sf(1.0f) / la;
    ua = {ua.x * k, ua.y * k, ua.z * k};
  }
  if (lb >= F(0x38d1b717)) {
    sf k = sf(1.0f) / lb;
    ub = {ub.x * k, ub.y * k, ub.z * k};
  }
  sf c = (ua.x * ub.x + ua.y * ub.y) + ua.z * ub.z;
  c = fmin_sse(fmax_sse(c, sf(-1.0f)), sf(1.0f));
  V3s o = norm_inline({ub.x - ua.x * c, ub.y - ua.y * c, ub.z - ua.z * c});
  sf th = sf(Acos(float(c))) * t;
  sf sn = Sin(float(th)), cs = Cos(float(th));
  sf len = (lb - la) * t + la;
  return V3((ua.x * cs + sn * o.x) * len, (ua.y * cs + sn * o.y) * len, (ua.z * cs + sn * o.z) * len);
}

Vec3 SlerpDir(const Vec3& a_, const Vec3& b_, float t) {
  V3s a = S(a_), b = S(b_);
  sf c = (b.x * a.x + b.y * a.y) + b.z * a.z;
  c = fmin_sse(fmax_sse(c, sf(-1.0f)), sf(1.0f));
  V3s o = norm_inline({b.x - c * a.x, b.y - c * a.y, b.z - c * a.z});
  sf th = sf(Acos(float(c))) * t;
  sf sn = Sin(float(th)), cs = Cos(float(th));
  return V3(cs * a.x + o.x * sn, o.y * sn + cs * a.y, cs * a.z + o.z * sn);
}

namespace {
struct Basis {
  V3s r0, r2;
};

// Shared body of 0x311d2f0 / 0x311dad0 / 0x311e700: side vector r0 is the unit vector perpendicular to
// d closest to w, r2 = Norm(d).
Basis basis_core(const Vec3& d_, const V3s& w) {
  V3s d = S(d_);
  sf ea[3] = {0.0f, 0.0f, 0.0f};
  ea[SmallestAxis(d_)] = 1.0f;
  V3s e = {ea[0], ea[1], ea[2]};
  V3s b1 = {d.z * e.y - d.y * e.z, d.x * e.z - d.z * e.x, d.y * e.x - d.x * e.y};
  V3s b2 = {d.y * b1.z - d.z * b1.y, d.z * b1.x - d.x * b1.z, d.x * b1.y - d.y * b1.x};
  V3s r2 = S(Norm(d_));
  b1 = norm_inline(b1);
  b2 = norm_inline(b2);
  sf c = (b1.x * w.x + b1.y * w.y) + b1.z * w.z;
  sf s = (b2.y * w.y + w.x * b2.x) + b2.z * w.z;
  if (c * c + s * s > 0.0f) {
    sf m = fmax_sse(fabs_bits(s), fabs_bits(c));
    if (m > 0.0f) {
      sf inv = sf(1.0f) / m;
      sf s1 = inv * s, c1 = inv * c;
      sf k = sf(1.0f) / sqrt_ss(s1 * s1 + c1 * c1);
      c = k * c1;
      s = k * s1;
    }
  } else {
    c = 1.0f;
    s = 0.0f;
  }
  return {{b1.x * c + b2.x * s, b1.y * c + b2.y * s, b1.z * c + b2.z * s}, r2};
}

V3s up_cross_dir(const V3s& d, const V3s& u) {
  return {d.z * u.y - d.y * u.z, u.z * d.x - d.z * u.x, d.y * u.x - u.y * d.x};
}
}  // namespace

Mat3 BasisFromDir(const Vec3& d, const Vec3& u) {
  Basis b = basis_core(d, up_cross_dir(S(d), S(u)));
  V3s r0 = b.r0, r2 = b.r2;
  Mat3 m;
  m.r[0] = V3(r0);
  m.r[1] = V3(r0.z * r2.y - r0.y * r2.z, r0.x * r2.z - r0.z * r2.x, r0.y * r2.x - r0.x * r2.y);
  m.r[2] = V3(r2);
  return m;
}

Mat4 BasisFromDirPos(const Vec3& pos, const Vec3& d, const Vec3& u) {
  Mat3 b = BasisFromDir(d, u);
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return m;
}

Mat3 BasisFromDirY(const Vec3& d_, const Vec3& u_) {
  V3s d = S(d_), u = S(u_);
  V3s w = {d.y * u.z - d.z * u.y, d.z * u.x - u.z * d.x, u.y * d.x - d.y * u.x};
  Basis b = basis_core(d_, w);
  V3s r0 = b.r0, r2 = b.r2;
  Mat3 m;
  m.r[0] = V3(r0);
  m.r[1] = V3(r2);
  m.r[2] = V3(r0.y * r2.z - r0.z * r2.y, r0.z * r2.x - r0.x * r2.z, r0.x * r2.y - r0.y * r2.x);
  return m;
}

}  // namespace msm2
