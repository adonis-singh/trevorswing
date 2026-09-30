// Quaternion, matrix and axis-angle helpers used by traversal code (see docs/re/math.md).
#include <cstring>

#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
inline Vec3 neg(Vec3 v) { return {fneg_bits(v.x), fneg_bits(v.y), fneg_bits(v.z)}; }
}  // namespace

Vec3 FromYawNegPitch(float yaw, float pitch, float L) {
  float sy, cy, sp, cp;
  SinCos(&sy, &cy, yaw);
  SinCos(&sp, &cp, fneg_bits(pitch));
  return {(L * sy) * cp, L * sp, (L * cy) * cp};
}

Vec3 RotateAxisAngle(const Vec3& v, const Vec3& axis, float ang) {
  Vec3 n = Norm(axis);
  float s, c;
  SinCos(&s, &c, ang);
  float k = ((v.x * n.x + v.y * n.y) + v.z * n.z) * (1.0f - c);
  return {((v.z * n.y - v.y * n.z) * s + c * v.x) + n.x * k, ((v.x * n.z - v.z * n.x) * s + c * v.y) + k * n.y,
          ((v.y * n.x - v.x * n.y) * s + c * v.z) + n.z * k};
}

Mat3 AxisAngleToMat(const Vec3& axis, float ang) {
  Vec3 n = Norm(axis);
  float s, c;
  SinCos(&s, &c, ang);
  float oc = 1.0f - c;
  float xs = n.x * s, ys = n.y * s, zs = n.z * s;
  float xy = (n.y * n.x) * oc, xz = (n.z * n.x) * oc, yz = (n.z * n.y) * oc;
  Mat3 m;
  m.r[0] = {(oc * n.x) * n.x + c, xy + zs, xz - ys};
  m.r[1] = {xy - zs, (oc * n.y) * n.y + c, yz + xs};
  m.r[2] = {xz + ys, yz - xs, (oc * n.z) * n.z + c};
  return m;
}

Vec3 ExpLerpV(const Vec3& a, const Vec3& b, float c, float dt) {
  float f = 1.0f - crt_expf(c * dt);
  return {(b.x - a.x) * f + a.x, (b.y - a.y) * f + a.y, (b.z - a.z) * f + a.z};
}

float AngleBetweenUnnorm(const Vec3& a, const Vec3& b) {
  float p = Len(a) * Len(b);
  if (!(p > F(0x26901d7d))) return 0.0f;
  float d = ((a.y * b.y + b.x * a.x) + a.z * b.z) / p;
  return Acos(fmin_sse(fmax_sse(d, -1.0f), 1.0f));
}

Mat4 QuatToMat4(const Quat& q) {
  Mat3 r = QuatToMat(q);
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, 0.0f};
  m.r[3] = {0.0f, 0.0f, 0.0f, 1.0f};
  return m;
}

Quat MatToQuat(const Vec3& r0, const Vec3& r1, const Vec3& r2) {
  float m00 = r0.x, m01 = r0.y, m02 = r0.z, m10 = r1.x, m11 = r1.y, m12 = r1.z, m20 = r2.x, m21 = r2.y,
        m22 = r2.z;
  float t;
  Quat q;
  if (m22 >= 0.0f) {
    if (m00 >= fneg_bits(m11)) {
      t = (m11 + m22) + (m00 + 1.0f);
      q = {m12 - m21, m20 - m02, m01 - m10, t};
    } else {
      t = ((1.0f - m00) - m11) + m22;
      q = {m20 + m02, m21 + m12, t, m01 - m10};
    }
  } else if (m00 > m11) {
    t = ((m00 + 1.0f) - m11) - m22;
    q = {t, m10 + m01, m20 + m02, m12 - m21};
  } else {
    t = ((1.0f - m00) + m11) - m22;
    q = {m10 + m01, t, m21 + m12, m20 - m02};
  }
  float k = 0.5f / sqrt_ss(fmax_sse(t, 0.0f));
  return {q.x * k, q.y * k, q.z * k, q.w * k};
}

Quat QuatSlerp(const Quat& a, const Quat& b0, float t) {
  Quat b = b0;
  float d = (b.w * a.w + b.z * a.z) + (b.x * a.x + b.y * a.y);
  if (!(d >= 0.0f)) {
    d = fneg_bits(d);
    b = {fneg_bits(b.x), fneg_bits(b.y), fneg_bits(b.z), fneg_bits(b.w)};
  }
  if (d > F(0x3f7ff972))
    return {(b.x - a.x) * t + a.x, (b.y - a.y) * t + a.y, (b.z - a.z) * t + a.z, (b.w - a.w) * t + a.w};
  float th = Acos(d);
  float inv = 1.0f / Sin(th);
  float wa = Sin((1.0f - t) * th) * inv;
  float wb = Sin(th * t) * inv;
  return {wa * a.x + b.x * wb, wa * a.y + b.y * wb, wa * a.z + b.z * wb, wa * a.w + b.w * wb};
}

Mat3 MatSlerp(const Mat3& a, const Mat3& b, float t) {
  Quat qa = MatToQuat(a.r[0], a.r[1], a.r[2]);
  Quat qb = MatToQuat(b.r[0], b.r[1], b.r[2]);
  return QuatToMat(QuatSlerp(qa, qb, Sat(t)));
}

Quat QuatNormalize(const Quat& q) {
  float m = fmax_sse(fmax_sse(fmax_sse(fabs_bits(q.z), fabs_bits(q.w)), fabs_bits(q.y)), fabs_bits(q.x));
  if (!(m > 0.0f)) return {0.0f, 0.0f, 0.0f, 1.0f};
  float z = q.z / m, x = q.x / m, y = q.y / m, w = q.w / m;
  float n = sqrt_ss(fmax_sse((w * w + z * z) + (y * y + x * x), 0.0f));
  return {x / n, y / n, z / n, w / n};
}

Quat QuatFromTo(const Vec3& a, const Vec3& b) {
  float d = (b.x * a.x + b.y * a.y) + (b.z * a.z + 1.0f);
  Quat q;
  if (d >= F(0x358637bd))
    q = {b.z * a.y - a.z * b.y, a.z * b.x - b.z * a.x, b.y * a.x - a.y * b.x, d};
  else if (fabs_bits(a.x) > fabs_bits(a.y))
    q = {fneg_bits(a.z), 0.0f, a.x, 0.0f};
  else
    q = {0.0f, fneg_bits(a.z), a.y, 0.0f};
  return QuatNormalize(q);
}

void QuatToAxisAngle(const Quat& q, Vec3* axis, float* angle) {
  float m = fmax_sse(fmax_sse(fabs_bits(q.y), fabs_bits(q.z)), fabs_bits(q.x));
  float inv = 1.0f / m;
  float x = q.x * inv, y = inv * q.y, z = inv * q.z;
  float l = sqrt_ss((x * x + y * y) + z * z) * m;
  l = 0.0f < m ? l : 0.0f;
  float s = l * (0.0f <= q.w ? 1.0f : -1.0f);
  if (fabs_bits(s) >= F(0x38d1b717))
    *axis = {q.x / s, q.y / s, q.z / s};
  else
    *axis = {0.0f, 1.0f, 0.0f};
  float h = Asin(fabs_bits(s));
  *angle = h + h;
}

Mat4 Mul(const Mat4& a, const Mat4& b) {
  Mat4 o;
  for (int i = 0; i < 4; ++i) {
    const Vec4& r = a.r[i];
    const Vec4 *b0 = &b.r[0], *b1 = &b.r[1], *b2 = &b.r[2], *b3 = &b.r[3];
    o.r[i] = {(r.w * b3->x + r.y * b1->x) + (r.z * b2->x + r.x * b0->x),
              (r.w * b3->y + r.y * b1->y) + (r.z * b2->y + r.x * b0->y),
              (r.w * b3->z + r.y * b1->z) + (r.z * b2->z + r.x * b0->z),
              (r.w * b3->w + r.y * b1->w) + (r.z * b2->w + r.x * b0->w)};
  }
  return o;
}

Mat4 Inverse(const Mat4& M) {
  float m[16];
  std::memcpy(m, &M, sizeof m);
  auto P = [m](int a, int b, int c) { return (m[a] * m[b]) * m[c]; };
  float inv[16];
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
  float det = (inv[0] * m[0] + inv[4] * m[1]) + (inv[12] * m[3] + inv[8] * m[2]);
  float out[16];
  if (det == 0.0f || det != det) {
    for (int i = 0; i < 16; ++i) out[i] = 0.0f;
  } else {
    float k = 1.0f / det;
    for (int i = 0; i < 16; ++i) out[i] = k * inv[i];
  }
  Mat4 o;
  std::memcpy(&o, out, sizeof o);
  return o;
}

Mat3 Inverse(const Mat3& M) {
  float m[9];
  std::memcpy(m, &M, sizeof m);
  float det = (((((m[4] * m[0]) * m[8] + (m[5] * m[1]) * m[6]) + (m[3] * m[2]) * m[7]) - (m[5] * m[0]) * m[7]) -
               (m[3] * m[1]) * m[8]) -
              (m[4] * m[2]) * m[6];
  float out[9] = {};
  Mat3 o;
  if (det == 0.0f || det != det) {
    std::memcpy(&o, out, sizeof o);
    return o;
  }
  float k = 1.0f / det;
  out[0] = (m[8] * m[4] - m[7] * m[5]) * k;
  out[1] = (m[7] * m[2] - m[8] * m[1]) * k;
  out[2] = (m[5] * m[1] - m[4] * m[2]) * k;
  out[3] = (m[6] * m[5] - m[8] * m[3]) * k;
  out[4] = (m[8] * m[0] - m[6] * m[2]) * k;
  out[5] = (m[3] * m[2] - m[5] * m[0]) * k;
  out[6] = (m[7] * m[3] - m[6] * m[4]) * k;
  out[7] = (m[6] * m[1] - m[7] * m[0]) * k;
  out[8] = (m[4] * m[0] - m[3] * m[1]) * k;
  std::memcpy(&o, out, sizeof o);
  return o;
}

Mat4 InverseAffine(const Mat4& m) {
  Mat3 r;
  for (int i = 0; i < 3; ++i) r.r[i] = {m.r[i].x, m.r[i].y, m.r[i].z};
  Mat3 v = Inverse(r);
  Vec3 t = neg({m.r[3].x, m.r[3].y, m.r[3].z});
  Mat4 o;
  for (int i = 0; i < 3; ++i) o.r[i] = {v.r[i].x, v.r[i].y, v.r[i].z, 0.0f};
  o.r[3] = {(t.y * v.r[1].x + t.x * v.r[0].x) + t.z * v.r[2].x, (t.y * v.r[1].y + t.x * v.r[0].y) + t.z * v.r[2].y,
            (t.y * v.r[1].z + t.x * v.r[0].z) + t.z * v.r[2].z, 1.0f};
  return o;
}

Mat4 InverseRigid(const Mat4& m) {
  Vec3 t = neg({m.r[3].x, m.r[3].y, m.r[3].z});
  Mat4 o;
  o.r[0] = {m.r[0].x, m.r[1].x, m.r[2].x, 0.0f};
  o.r[1] = {m.r[0].y, m.r[1].y, m.r[2].y, 0.0f};
  o.r[2] = {m.r[0].z, m.r[1].z, m.r[2].z, 0.0f};
  o.r[3] = {(t.y * m.r[0].y + t.x * m.r[0].x) + t.z * m.r[0].z, (t.x * m.r[1].x + t.y * m.r[1].y) + t.z * m.r[1].z,
            (t.x * m.r[2].x + t.y * m.r[2].y) + t.z * m.r[2].z, 1.0f};
  return o;
}

}  // namespace msm2
