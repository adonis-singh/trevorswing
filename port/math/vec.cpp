// Engine vector/scalar helpers. Operation order follows the disassembly (docs/re/math.md).
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

float WrapPi(float a) { return a - floor_ss(a * F(0x3e22f983) + 0.5f) * F(0x40c90fdb); }

float Len(const Vec3& v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  float s = 1.0f / m;
  float x = s * v.x, y = s * v.y, z = s * v.z;
  float r = sqrt_ss((y * y + x * x) + z * z) * m;
  return 0.0f < m ? r : 0.0f;
}

float Len2(const Vec3& v) {
  float m = fmax_sse(fabs_bits(v.x), fabs_bits(v.z));
  float s = 1.0f / m;
  float z = s * v.z, x = s * v.x;
  float r = sqrt_ss(z * z + x * x) * m;
  return 0.0f < m ? r : 0.0f;
}

float Dist(const Vec3& a, const Vec3& b) { return Len(a - b); }

Vec3 Norm(const Vec3& v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  if (!(m > 0.0f)) return v;
  float s = 1.0f / m;
  float x = v.x * s, y = v.y * s, z = v.z * s;
  float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
  return {k * x, k * y, k * z};
}

Vec3 SetLen(const Vec3& v, float L) {
  float q = (v.x * v.x + v.y * v.y) + v.z * v.z;
  if (q < F(0x26901d7d)) return {L, 0.0f, 0.0f};
  return v * (L / sqrt_ss(q));
}

Vec3 Proj(const Vec3& v, const Vec3& d) {
  float q = (d.x * d.x + d.y * d.y) + d.z * d.z;
  float s = fabs_bits(q) > F(0x26901d7d) ? ((v.x * d.x + v.y * d.y) + v.z * d.z) / q : 0.0f;
  return d * s;
}

int SmallestAxis(const Vec3& v) {
  float ax = fabs_bits(v.x), ay = fabs_bits(v.y), az = fabs_bits(v.z);
  if (ax > ay) return !(az >= ay) ? 2 : 1;
  return az >= ax ? 0 : 2;
}

float Ramp(float x, float a, float b) {
  float d = b - a;
  if (fabs_bits(d) > F(0x38d1b717)) return fmin_sse(fmax_sse((x - a) / d, 0.0f), 1.0f);
  if (!(x >= a)) return 0.0f;
  return a < x ? 1.0f : 0.5f;
}

float MoveTowards(float a, float b, float rate, float dt) {
  float d = b - a;
  bool pos = 0.0f <= d;
  float ad = pos ? d : fneg_bits(d);
  float m = fmin_sse(ad, rate * dt);
  return (pos ? m : fneg_bits(m)) + a;
}

Vec3 MoveTowardsV(const Vec3& a, const Vec3& b, float rate, float dt) {
  Vec3 d = b - a;
  float l = Len(d);
  float q = fmin_sse(rate * dt, l) / l;
  float k = !(l == 0.0f) ? q : 0.0f;
  return {d.x * k + a.x, d.y * k + a.y, d.z * k + a.z};
}

float ExpDecay(float cur, float tgt, float c, float dt) {
  float f = crt_expf(c * dt);
  return (1.0f - f) * tgt + f * cur;
}

// ucomiss followed by a lone je/jne: unordered compares as equal.
static inline bool eq_zf(float a, float b) { return !(a < b || a > b); }

float SpringStep(float cur, float tgt, float* vel, float c1, float c2, float maxRate, float dt) {
  if (!(dt > 0.0f)) return cur;
  if (eq_zf(cur, tgt) && eq_zf(0.0f, *vel)) return cur;
  float lim = 0.0f < maxRate ? dt * maxRate : F(0x7149f2ca);
  float v = *vel;
  float d = tgt - cur;
  float ad = fabs_bits(d);
  double e = crt_pow(crt_exp((double)c2 * D(0x3fa111110e340f15)), (double)dt);
  float x = (float)((1.0 - e) * (double)v) + v;
  x = x * 0.5f * dt;
  float f = crt_expf(c1 * dt);
  float step = x + (1.0f - f) * d;
  step = fmax_sse(step, fneg_bits(lim));
  step = fmin_sse(step, lim);
  step = fmax_sse(step, fneg_bits(ad));
  step = fmin_sse(step, ad);
  *vel = step / dt;
  return step + cur;
}

Mat3 QuatToMat(const Quat& q) {
  float x = q.x, y = q.y, z = q.z, w = q.w;
  float wy = w * y, xy = y * x, xz = z * x, wz = w * z, wx = w * x, ww = w * w, xx = x * x, yz = z * y,
        yy = y * y, zz = z * z;
  Mat3 m;
  m.r[0].x = ((xx - yy) - zz) + ww;
  m.r[0].y = (xy + xy) + (wz + wz);
  m.r[0].z = (xz - wy) + (xz - wy);
  m.r[1].x = (xy - wz) + (xy - wz);
  m.r[1].y = ((yy - xx) - zz) + ww;
  m.r[1].z = (yz + yz) + (wx + wx);
  m.r[2].x = (xz + xz) + (wy + wy);
  m.r[2].y = (yz - wx) + (yz - wx);
  m.r[2].z = (zz - (yy + xx)) + ww;
  return m;
}

Quat AxisAngle(const Vec3& axis, float ang) {
  float s, c;
  SinCos(&s, &c, ang * 0.5f);
  float l = Len(axis);
  float k = 0.0f;
  if (l > 0.0f) k = s / l;
  return {axis.x * k, axis.y * k, axis.z * k, c};
}

Vec3 Rotate(const Vec3& v, const Quat& q) {
  Mat3 R = QuatToMat(q);
  return {(v.x * R.r[0].x + v.y * R.r[1].x) + v.z * R.r[2].x, (v.x * R.r[0].y + v.y * R.r[1].y) + v.z * R.r[2].y,
          (v.x * R.r[0].z + v.y * R.r[1].z) + v.z * R.r[2].z};
}

Vec3 RotToward(const Vec3& from, const Vec3& to, float* angVel, float c1, float c2, float maxRate, float dt) {
  float a = AngleBetween(from, to);
  Vec3 out = to;
  if (a > F(0x38d1b717)) {
    const Vec3 &f = from, &t = to;
    Vec3 ax = {f.y * t.z - f.z * t.y, f.z * t.x - t.z * f.x, t.y * f.x - f.y * t.x};
    float m = fmax_sse(fmax_sse(fabs_bits(ax.z), fabs_bits(ax.y)), fabs_bits(ax.x));
    if (m > 0.0f) {
      float s = 1.0f / m;
      float y = ax.y * s, z = ax.z * s, x = ax.x * s;
      float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
      ax = {k * x, k * y, k * z};
    }
    float wrapped = a - floor_ss(a * F(0x3e22f983) + 0.5f) * F(0x40c90fdb);
    float na = SpringStep(0.0f, wrapped, angVel, c1, c2, maxRate, dt);
    na = na - floor_ss(na * F(0x3e22f983) + 0.5f) * F(0x40c90fdb);
    out = Rotate(from, AxisAngle(ax, na));
    const Vec3& o = out;
    float cy = o.z * t.x - t.z * o.x, cx = o.y * t.z - o.z * t.y, cz = t.y * o.x - o.y * t.x;
    float side = (cy * ax.y + cx * ax.x) + cz * ax.z;
    if (!(side >= 0.0f)) {
      *angVel = a / dt;
      out = to;
    }
  }
  return Norm(out);
}

Vec3 FromYawPitch(float yaw, float pitch, float L) {
  float sy, cy, sp, cp;
  SinCos(&sy, &cy, yaw);
  SinCos(&sp, &cp, pitch);
  return {(L * sy) * cp, L * sp, (L * cy) * cp};
}

Vec3 FromLenYawPitch(float L, float yaw, float pitch) {
  float sy, cy, sp, cp;
  SinCos(&sy, &cy, yaw);
  SinCos(&sp, &cp, pitch);
  return {(L * sy) * cp, L * sp, (L * cy) * cp};
}

float NegElev(const Vec3& v) { return fneg_bits(Atan2(v.y, Len2(v))); }

float AngleBetween(const Vec3& a, const Vec3& b) {
  float d = (a.y * b.y + a.x * b.x) + a.z * b.z;
  return Acos(fmin_sse(fmax_sse(d, -1.0f), 1.0f));
}

}  // namespace msm2
