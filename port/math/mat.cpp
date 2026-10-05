// Quaternion, matrix and axis-angle helpers used by traversal code (see docs/re/math.md).
#include <cstring>

#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

Vec3 FromYawNegPitch(float yaw, float pitch, float L_) {
  float sy, cy, sp, cp;
  SinCos(&sy, &cy, yaw);
  SinCos(&sp, &cp, float(-sf(pitch)));
  sf L = L_;
  return V3((L * sy) * cp, L * sp, (L * cy) * cp);
}

Vec3 RotateAxisAngle(const Vec3& v_, const Vec3& axis, float ang) {
  V3s n = S(Norm(axis)), v = S(v_);
  float s_, c_;
  SinCos(&s_, &c_, ang);
  sf s = s_, c = c_;
  sf k = ((v.x * n.x + v.y * n.y) + v.z * n.z) * (sf(1.0f) - c);
  return V3(((v.z * n.y - v.y * n.z) * s + c * v.x) + n.x * k, ((v.x * n.z - v.z * n.x) * s + c * v.y) + k * n.y,
            ((v.y * n.x - v.x * n.y) * s + c * v.z) + n.z * k);
}

Mat3 AxisAngleToMat(const Vec3& axis, float ang) {
  V3s n = S(Norm(axis));
  float s_, c_;
  SinCos(&s_, &c_, ang);
  sf s = s_, c = c_;
  sf oc = sf(1.0f) - c;
  sf xs = n.x * s, ys = n.y * s, zs = n.z * s;
  sf xy = (n.y * n.x) * oc, xz = (n.z * n.x) * oc, yz = (n.z * n.y) * oc;
  Mat3 m;
  m.r[0] = V3((oc * n.x) * n.x + c, xy + zs, xz - ys);
  m.r[1] = V3(xy - zs, (oc * n.y) * n.y + c, yz + xs);
  m.r[2] = V3(xz + ys, yz - xs, (oc * n.z) * n.z + c);
  return m;
}

Mat3 RotationFromTo(const Vec3& f, const Vec3& t) {
  const sf d = fmin_sse(fmax_sse((sf(f.x) * t.x + sf(f.y) * t.y) + sf(f.z) * t.z, sf(-1.0f)), sf(1.0f));
  const float angle = Acos(float(d));
  if (!(angle >= F(0x38d1b717))) return Mat3{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};  // 1e-4
  const Vec3 axis = V3(sf(t.z) * f.y - sf(t.y) * f.z, sf(t.x) * f.z - sf(t.z) * f.x, sf(t.y) * f.x - sf(t.x) * f.y);
  return AxisAngleToMat(axis, angle);
}

Vec3 ExpLerpV(const Vec3& a_, const Vec3& b_, float c, float dt) {
  V3s a = S(a_), b = S(b_);
  sf f = sf(1.0f) - crt_expf(float(sf(c) * dt));
  return V3((b.x - a.x) * f + a.x, (b.y - a.y) * f + a.y, (b.z - a.z) * f + a.z);
}

float AngleBetweenUnnorm(const Vec3& a_, const Vec3& b_) {
  V3s a = S(a_), b = S(b_);
  sf p = sf(Len(a_)) * Len(b_);
  if (!(p > F(0x26901d7d))) return 0.0f;
  sf d = ((a.y * b.y + b.x * a.x) + a.z * b.z) / p;
  return Acos(float(fmin_sse(fmax_sse(d, sf(-1.0f)), sf(1.0f))));
}

float AngleBetweenXZ(const Vec3& a_, const Vec3& b_) {
  V3s a = S(a_), b = S(b_);
  sf p = LenXZ_MaxXZ(a.x, a.z) * LenXZ_MaxXZ(b.x, b.z);
  if (!(p > F(0x26901d7d))) return 0.0f;
  sf d = (b.x * a.x + b.z * a.z) / p;
  return Acos(float(fmin_sse(fmax_sse(d, sf(-1.0f)), sf(1.0f))));
}

// Same products as QuatToMat; r[1].z and r[2].x add the doubled terms in the other order.
Mat4 QuatToMat4(const Quat& q) {
  sf x = q.x, y = q.y, z = q.z, w = q.w;
  sf wy = w * y, xy = y * x, wz = w * z, ww = w * w, wx = w * x, xz = z * x, xx = x * x, yz = z * y, yy = y * y,
     zz = z * z;
  Mat4 m;
  m.r[0] = W4(((xx - yy) - zz) + ww, (xy + xy) + (wz + wz), (xz - wy) + (xz - wy), 0.0f);
  m.r[1] = W4((xy - wz) + (xy - wz), ((yy - xx) - zz) + ww, (wx + wx) + (yz + yz), 0.0f);
  m.r[2] = W4((wy + wy) + (xz + xz), (yz - wx) + (yz - wx), (zz - (yy + xx)) + ww, 0.0f);
  m.r[3] = {0.0f, 0.0f, 0.0f, 1.0f};
  return m;
}

Quat MatToQuat(const Vec3& r0, const Vec3& r1, const Vec3& r2) {
  sf m00 = r0.x, m01 = r0.y, m02 = r0.z, m10 = r1.x, m11 = r1.y, m12 = r1.z, m20 = r2.x, m21 = r2.y, m22 = r2.z;
  sf t;
  V4s q;
  if (m22 >= 0.0f) {
    if (m00 >= -m11) {
      t = (m11 + m22) + (m00 + 1.0f);
      q = {m12 - m21, m20 - m02, m01 - m10, t};
    } else {
      t = ((sf(1.0f) - m00) - m11) + m22;
      q = {m20 + m02, m21 + m12, t, m01 - m10};
    }
  } else if (m00 > m11) {
    t = ((m00 + 1.0f) - m11) - m22;
    q = {t, m10 + m01, m20 + m02, m12 - m21};
  } else {
    t = ((sf(1.0f) - m00) + m11) - m22;
    q = {m10 + m01, t, m21 + m12, m20 - m02};
  }
  sf k = sf(0.5f) / sqrt_ss(fmax_sse(t, sf(0.0f)));
  return Q4(q.x * k, q.y * k, q.z * k, q.w * k);
}

Quat QuatSlerp(const Quat& a_, const Quat& b0, float t_) {
  V4s a = S(a_), b = S(b0);
  sf t = t_;
  sf d = (b.w * a.w + b.z * a.z) + (b.x * a.x + b.y * a.y);
  if (!(d >= 0.0f)) {
    d = -d;
    b = {-b.x, -b.y, -b.z, -b.w};
  }
  if (d > F(0x3f7ff972))
    return Q4((b.x - a.x) * t + a.x, (b.y - a.y) * t + a.y, (b.z - a.z) * t + a.z, (b.w - a.w) * t + a.w);
  sf th = Acos(float(d));
  sf inv = sf(1.0f) / Sin(float(th));
  sf wa = sf(Sin(float((sf(1.0f) - t) * th))) * inv;
  sf wb = sf(Sin(float(th * t))) * inv;
  return Q4(wa * a.x + b.x * wb, wa * a.y + b.y * wb, wa * a.z + b.z * wb, wa * a.w + b.w * wb);
}

Mat3 MatSlerp(const Mat3& a, const Mat3& b, float t) {
  Quat qa = MatToQuat(a.r[0], a.r[1], a.r[2]);
  Quat qb = MatToQuat(b.r[0], b.r[1], b.r[2]);
  return QuatToMat(QuatSlerp(qa, qb, Sat(t)));
}

Quat QuatNormalize(const Quat& q_) {
  V4s q = S(q_);
  sf m = fmax_sse(fmax_sse(fmax_sse(fabs_bits(q.z), fabs_bits(q.w)), fabs_bits(q.y)), fabs_bits(q.x));
  if (!(m > 0.0f)) return {0.0f, 0.0f, 0.0f, 1.0f};
  sf z = q.z / m, x = q.x / m, y = q.y / m, w = q.w / m;
  sf n = sqrt_ss(fmax_sse((w * w + z * z) + (y * y + x * x), sf(0.0f)));
  return Q4(x / n, y / n, z / n, w / n);
}

Vec4 Normalize4(const Vec4& v) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.w)), fabs_bits(sf(v.z))), fmax_sse(fabs_bits(sf(v.y)), fabs_bits(sf(v.x))));
  if (!(m > 0.0f)) return v;
  const sf s = sf(1.0f) / m;
  const sf x = sf(v.x) * s, y = sf(v.y) * s, z = sf(v.z) * s, w = sf(v.w) * s;
  const sf k = sf(1.0f) / sqrt_ss((w * w + z * z) + (y * y + x * x));
  return {float(x * k), float(y * k), float(z * k), float(w * k)};
}

Quat QuatFromTo(const Vec3& a_, const Vec3& b_) {
  V3s a = S(a_), b = S(b_);
  sf d = (b.x * a.x + b.y * a.y) + (b.z * a.z + 1.0f);
  Quat q;
  if (d >= F(0x358637bd))
    q = Q4(b.z * a.y - a.z * b.y, a.z * b.x - b.z * a.x, b.y * a.x - a.y * b.x, d);
  else if (fabs_bits(a.x) > fabs_bits(a.y))
    q = Q4(-a.z, 0.0f, a.x, 0.0f);
  else
    q = Q4(0.0f, -a.z, a.y, 0.0f);
  return QuatNormalize(q);
}

void QuatToAxisAngle(const Quat& q_, Vec3* axis, float* angle) {
  V4s q = S(q_);
  sf m = fmax_sse(fmax_sse(fabs_bits(q.y), fabs_bits(q.z)), fabs_bits(q.x));
  sf inv = sf(1.0f) / m;
  sf x = q.x * inv, y = inv * q.y, z = inv * q.z;
  sf l = sqrt_ss((x * x + y * y) + z * z) * m;
  l = sf(0.0f) < m ? l : sf(0.0f);
  sf s = l * (sf(0.0f) <= q.w ? sf(1.0f) : sf(-1.0f));
  if (fabs_bits(s) >= F(0x38d1b717))
    *axis = V3(q.x / s, q.y / s, q.z / s);
  else
    *axis = {0.0f, 1.0f, 0.0f};
  sf h = Asin(float(fabs_bits(s)));
  *angle = float(h + h);
}

Mat4 Mul(const Mat4& a, const Mat4& b) {
  V4s b0 = S(b.r[0]), b1 = S(b.r[1]), b2 = S(b.r[2]), b3 = S(b.r[3]);
  Mat4 o;
  for (int i = 0; i < 4; ++i) {
    V4s r = S(a.r[i]);
    o.r[i] = W4((r.w * b3.x + r.y * b1.x) + (r.z * b2.x + r.x * b0.x), (r.w * b3.y + r.y * b1.y) + (r.z * b2.y + r.x * b0.y),
                (r.w * b3.z + r.y * b1.z) + (r.z * b2.z + r.x * b0.z), (r.w * b3.w + r.y * b1.w) + (r.z * b2.w + r.x * b0.w));
  }
  return o;
}

Mat4 Inverse(const Mat4& M) {
  float mf[16];
  std::memcpy(mf, &M, sizeof mf);
  sf m[16];
  for (int i = 0; i < 16; ++i) m[i] = mf[i];
  auto P = [&m](int a, int b, int c) { return (m[a] * m[b]) * m[c]; };
  sf inv[16];
  inv[0] = ((((P(5, 10, 15) - P(5, 11, 14)) - P(9, 6, 15)) + P(9, 7, 14)) + P(13, 6, 11)) - P(13, 7, 10);
  inv[4] = ((((P(4, 11, 14) - P(4, 10, 15)) + P(8, 6, 15)) - P(8, 7, 14)) - P(12, 6, 11)) + P(12, 7, 10);
  inv[8] = ((((P(4, 9, 15) - P(4, 11, 13)) - P(8, 5, 15)) + P(8, 7, 13)) + P(12, 5, 11)) - P(12, 7, 9);
  inv[12] = ((((P(4, 10, 13) - P(4, 9, 14)) + P(8, 5, 14)) - P(8, 6, 13)) - P(12, 5, 10)) + P(12, 6, 9);
  inv[1] = ((((P(1, 11, 14) - P(1, 10, 15)) + P(9, 2, 15)) - P(9, 3, 14)) - P(13, 2, 11)) + P(13, 3, 10);
  inv[5] = ((((P(0, 10, 15) - P(0, 11, 14)) - P(8, 2, 15)) + P(8, 3, 14)) + P(12, 2, 11)) - P(12, 3, 10);
  inv[9] = ((((P(0, 11, 13) - P(0, 9, 15)) + P(8, 1, 15)) - P(8, 3, 13)) - P(12, 1, 11)) + P(12, 3, 9);
  inv[13] = ((((P(0, 9, 14) - P(0, 10, 13)) - P(8, 1, 14)) + P(8, 2, 13)) + P(12, 1, 10)) - P(12, 2, 9);
  inv[2] = ((((P(1, 6, 15) - P(1, 7, 14)) - P(5, 2, 15)) + P(5, 3, 14)) + P(13, 2, 7)) - P(13, 3, 6);
  inv[6] = ((((P(0, 7, 14) - P(0, 6, 15)) + P(4, 2, 15)) - P(4, 3, 14)) - P(12, 2, 7)) + P(12, 3, 6);
  inv[10] = ((((P(0, 5, 15) - P(0, 7, 13)) - P(4, 1, 15)) + P(4, 3, 13)) + P(12, 1, 7)) - P(12, 3, 5);
  inv[14] = ((((P(0, 6, 13) - P(0, 5, 14)) + P(4, 1, 14)) - P(4, 2, 13)) - P(12, 1, 6)) + P(12, 2, 5);
  inv[3] = ((((P(1, 7, 10) - P(1, 6, 11)) + P(5, 2, 11)) - P(5, 3, 10)) - P(9, 2, 7)) + P(9, 3, 6);
  inv[7] = ((((P(0, 6, 11) - P(0, 7, 10)) - P(4, 2, 11)) + P(4, 3, 10)) + P(8, 2, 7)) - P(8, 3, 6);
  inv[11] = ((((P(0, 7, 9) - P(0, 5, 11)) + P(4, 1, 11)) - P(4, 3, 9)) - P(8, 1, 7)) + P(8, 3, 5);
  inv[15] = ((((P(0, 5, 10) - P(0, 6, 9)) - P(4, 1, 10)) + P(4, 2, 9)) + P(8, 1, 6)) - P(8, 2, 5);
  sf det = (inv[0] * m[0] + inv[4] * m[1]) + (inv[12] * m[3] + inv[8] * m[2]);
  float out[16];
  if (det == 0.0f || det != det) {
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
  } else {
    sf k = sf(1.0f) / det;
    for (int i = 0; i < 16; ++i) out[i] = float(k * inv[i]);
  }
  Mat4 o;
  std::memcpy(&o, out, sizeof o);
  return o;
}

Mat3 Inverse(const Mat3& M) {
  float mf[9];
  std::memcpy(mf, &M, sizeof mf);
  sf m[9];
  for (int i = 0; i < 9; ++i) m[i] = mf[i];
  sf det = (((((m[4] * m[0]) * m[8] + (m[5] * m[1]) * m[6]) + (m[3] * m[2]) * m[7]) - (m[5] * m[0]) * m[7]) -
            (m[3] * m[1]) * m[8]) -
           (m[4] * m[2]) * m[6];
  float out[9] = {};
  Mat3 o;
  if (det == 0.0f || det != det) {
    std::memcpy(&o, out, sizeof o);
    return o;
  }
  sf k = sf(1.0f) / det;
  out[0] = float((m[8] * m[4] - m[7] * m[5]) * k);
  out[1] = float((m[7] * m[2] - m[8] * m[1]) * k);
  out[2] = float((m[5] * m[1] - m[4] * m[2]) * k);
  out[3] = float((m[6] * m[5] - m[8] * m[3]) * k);
  out[4] = float((m[8] * m[0] - m[6] * m[2]) * k);
  out[5] = float((m[3] * m[2] - m[5] * m[0]) * k);
  out[6] = float((m[7] * m[3] - m[6] * m[4]) * k);
  out[7] = float((m[6] * m[1] - m[7] * m[0]) * k);
  out[8] = float((m[4] * m[0] - m[3] * m[1]) * k);
  std::memcpy(&o, out, sizeof o);
  return o;
}

Mat4 InverseAffine(const Mat4& m) {
  Mat3 r;
  for (int i = 0; i < 3; ++i) r.r[i] = {m.r[i].x, m.r[i].y, m.r[i].z};
  Mat3 vm = Inverse(r);
  V3s v0 = S(vm.r[0]), v1 = S(vm.r[1]), v2 = S(vm.r[2]);
  sf tx = -sf(m.r[3].x), ty = -sf(m.r[3].y), tz = -sf(m.r[3].z);
  Mat4 o;
  for (int i = 0; i < 3; ++i) o.r[i] = {vm.r[i].x, vm.r[i].y, vm.r[i].z, 0.0f};
  o.r[3] = W4((ty * v1.x + tx * v0.x) + tz * v2.x, (ty * v1.y + tx * v0.y) + tz * v2.y, (ty * v1.z + tx * v0.z) + tz * v2.z,
              1.0f);
  return o;
}

Mat4 InverseRigid(const Mat4& m) {
  V4s r0 = S(m.r[0]), r1 = S(m.r[1]), r2 = S(m.r[2]);
  sf tx = -sf(m.r[3].x), ty = -sf(m.r[3].y), tz = -sf(m.r[3].z);
  Mat4 o;
  o.r[0] = {m.r[0].x, m.r[1].x, m.r[2].x, 0.0f};
  o.r[1] = {m.r[0].y, m.r[1].y, m.r[2].y, 0.0f};
  o.r[2] = {m.r[0].z, m.r[1].z, m.r[2].z, 0.0f};
  o.r[3] = W4((ty * r0.y + tx * r0.x) + tz * r0.z, (tx * r1.x + ty * r1.y) + tz * r1.z, (tx * r2.x + ty * r2.y) + tz * r2.z,
              1.0f);
  return o;
}

}  // namespace msm2
