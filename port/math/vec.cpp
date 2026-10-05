// Engine vector/scalar helpers. Operation order follows the disassembly (docs/re/math.md); all arithmetic
// is strict (sf) so NaN sign and payload match too.
#include "msm2/math.h"
#include "sse.h"

namespace msm2 {
using namespace detail;

namespace {
sf wrap_pi(sf a) { return a - floor_ss(a * F(0x3e22f983) + 0.5f) * F(0x40c90fdb); }
}  // namespace

float WrapPi(float a) { return float(wrap_pi(a)); }

float Len(const Vec3& v) {
  sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  sf s = sf(1.0f) / m;
  sf x = s * v.x, y = s * v.y, z = s * v.z;
  sf r = sqrt_ss((y * y + x * x) + z * z) * m;
  return float(sf(0.0f) < m ? r : sf(0.0f));
}

float Len2(const Vec3& v) { return float(LenXZ_MaxXZ(v.x, v.z)); }

float Dist(const Vec3& a, const Vec3& b) { return Len(a - b); }

Vec3 Norm(const Vec3& v) {
  sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  if (!(m > 0.0f)) return v;
  sf s = sf(1.0f) / m;
  sf x = sf(v.x) * s, y = sf(v.y) * s, z = sf(v.z) * s;
  sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return V3(k * x, k * y, k * z);
}

Vec3 NormOr(const Vec3& v, const Vec3& fallback) {
  sf m = fmax_sse(fmax_sse(fabs_bits(sf(v.z)), fabs_bits(sf(v.y))), fabs_bits(sf(v.x)));
  return m > 0.0f ? Norm(v) : fallback;
}

Vec3 SetLen(const Vec3& v, float L) {
  sf x = v.x, y = v.y, z = v.z;
  sf q = (x * x + y * y) + z * z;
  if (q < F(0x26901d7d)) return {L, 0.0f, 0.0f};
  return v * float(sf(L) / sqrt_ss(q));
}

Vec3 Proj(const Vec3& v, const Vec3& d) {
  sf dx = d.x, dy = d.y, dz = d.z;
  sf q = (dx * dx + dy * dy) + dz * dz;
  sf s = fabs_bits(q) > F(0x26901d7d) ? ((sf(v.x) * dx + sf(v.y) * dy) + sf(v.z) * dz) / q : sf(0.0f);
  return d * float(s);
}

int SmallestAxis(const Vec3& v) {
  float ax = fabs_bits(v.x), ay = fabs_bits(v.y), az = fabs_bits(v.z);
  if (ax > ay) return !(az >= ay) ? 2 : 1;
  return az >= ax ? 0 : 2;
}

float Ramp(float x, float a, float b) {
  sf d = sf(b) - a;
  if (fabs_bits(d) > F(0x38d1b717)) return float(fmin_sse(fmax_sse((sf(x) - a) / d, sf(0.0f)), sf(1.0f)));
  if (!(x >= a)) return 0.0f;
  return a < x ? 1.0f : 0.5f;
}

float MoveTowards(float a, float b, float rate, float dt) {
  sf d = sf(b) - a;
  bool pos = sf(0.0f) <= d;
  sf ad = pos ? d : -d;
  sf m = fmin_sse(ad, sf(rate) * dt);
  return float((pos ? m : -m) + a);
}

float StepToward(float a, float b, float maxDelta) {
  sf d = sf(b) - a;
  bool pos = sf(0.0f) <= d;
  sf ad = pos ? d : -d;
  sf m = fmin_sse(ad, sf(maxDelta));
  return float((pos ? m : -m) + a);
}

sf FitSlope(const sf* x, const sf* y, uint32_t cap, uint32_t n, uint32_t start) {
  sf sx = 0.0f, sy = 0.0f, sxy = 0.0f, sxx = 0.0f;
  for (uint32_t k = 0, i = start; k < n; k++) {
    sy = sy + y[i];
    sx = sx + x[i];
    sxy = sxy + x[i] * y[i];
    sxx = sxx + x[i] * x[i];
    i = i + 1 < cap ? i + 1 : i + 1 - cap;
  }
  const sf nf = float(n);
  const sf den = nf * sxx - sx * sx;
  const sf slope = (nf * sxy - sy * sx) / den;
  return den == sf(0.0f) ? sf(0.0f) : slope;
}

float Approach(float cur, float tgt, float acc, float dec, float dt) {
  const float sc = 0.0f <= cur ? 1.0f : -1.0f;
  float st = tgt < 0.0f ? -1.0f : 0.0f;
  st = 0.0f < tgt ? 1.0f : st;
  const float s = st == 0.0f ? sc : st;
  const sf a = sf(cur) * s, b = sf(tgt) * s;
  const sf r = b > a ? fmin_sse(sf(acc) * dt + a, b) : fmax_sse(a - sf(dec) * dt, b);
  return float(r * s);
}

float ApproachLinear(float* v, float up, float down, float tgt, float dt) {
  const sf x = *v, t = tgt, zero = 0.0f;
  const sf d = x - t;
  if (!(fabs_bits(d) >= sf(F(0x38d1b717)))) return float(t * dt);
  const sf tUp = fmax_sse(t - x, zero) / up;
  const sf mid = (x + t) * sf(0.5f);
  const sf tDown = fmax_sse(d, zero) / down;
  const sf midDown = mid * tDown;
  sf nv;
  if (tUp > zero) {
    if (sf(dt) > tUp) {
      *v = tgt;
      return float((sf(dt) - tUp) * t + mid * tUp);
    }
    nv = sf(up) * dt + x;
  } else {
    if (sf(dt) > tDown) {
      *v = tgt;
      return float((sf(dt) - tDown) * t + midDown);
    }
    nv = x - sf(down) * dt;
  }
  *v = float(nv);
  return float((nv + x) * sf(0.5f) * dt);
}

Vec3 MoveTowardsV(const Vec3& a, const Vec3& b, float rate, float dt) {
  Vec3 d = b - a;
  sf l = Len(d);
  sf q = fmin_sse(sf(rate) * dt, l) / l;
  sf k = !(l == 0.0f) ? q : sf(0.0f);
  return V3(sf(d.x) * k + a.x, sf(d.y) * k + a.y, sf(d.z) * k + a.z);
}

Vec3 StepTowardV(const Vec3& a, const Vec3& b, float maxDelta) {
  Vec3 d = b - a;
  sf l = Len(d);
  sf q = fmin_sse(l, sf(maxDelta)) / l;
  sf k = !(l == 0.0f) ? q : sf(0.0f);
  return V3(sf(d.x) * k + a.x, sf(d.y) * k + a.y, sf(d.z) * k + a.z);
}

Vec3 SpringStepV(const Vec3& cur, const Vec3& tgt, float* vel, float c1, float c2, float maxRate, float dt) {
  Vec3 d = tgt - cur;
  sf l = Len(d);
  sf q = sf(SpringStep(0.0f, float(l), vel, c1, c2, maxRate, dt)) / l;
  sf k = !(l == 0.0f) ? q : sf(0.0f);
  return V3(k * d.x + cur.x, k * d.y + cur.y, k * d.z + cur.z);
}

float ExpDecay(float cur, float tgt, float c, float dt) {
  sf f = crt_expf(float(sf(c) * dt));
  return float((sf(1.0f) - f) * tgt + f * cur);
}

float AngleExpDecay(float cur, float tgt, float c, float dt) {
  const sf d = WrapPi(float(sf(tgt) - cur));
  const sf f = crt_expf(float(sf(c) * dt));
  return WrapPi(float(d * (sf(1.0f) - f) + cur));
}

// ucomiss followed by a lone je/jne: unordered compares as equal.
static inline bool eq_zf(float a, float b) { return !(a < b || a > b); }

float SpringStep(float cur, float tgt, float* vel, float c1, float c2, float maxRate, float dt) {
  if (!(dt > 0.0f)) return cur;
  if (eq_zf(cur, tgt) && eq_zf(0.0f, *vel)) return cur;
  sf lim = 0.0f < maxRate ? sf(dt) * maxRate : sf(F(0x7149f2ca));
  sf v = *vel;
  sf d = sf(tgt) - cur;
  sf ad = fabs_bits(d);
  sd e = crt_pow(crt_exp(double(widen(c2) * D(0x3fa111110e340f15))), double(widen(dt)));
  sf x = narrow((sd(1.0) - e) * widen(v)) + v;
  x = x * 0.5f * dt;
  sf f = crt_expf(float(sf(c1) * dt));
  sf step = x + (sf(1.0f) - f) * d;
  step = fmax_sse(step, -lim);
  step = fmin_sse(step, lim);
  step = fmax_sse(step, -ad);
  step = fmin_sse(step, ad);
  *vel = float(step / dt);
  return float(step + cur);
}

Mat3 QuatToMat(const Quat& q) {
  sf x = q.x, y = q.y, z = q.z, w = q.w;
  sf wy = w * y, xy = y * x, xz = z * x, wz = w * z, wx = w * x, ww = w * w, xx = x * x, yz = z * y, yy = y * y,
     zz = z * z;
  Mat3 m;
  m.r[0] = V3(((xx - yy) - zz) + ww, (xy + xy) + (wz + wz), (xz - wy) + (xz - wy));
  m.r[1] = V3((xy - wz) + (xy - wz), ((yy - xx) - zz) + ww, (yz + yz) + (wx + wx));
  m.r[2] = V3((xz + xz) + (wy + wy), (yz - wx) + (yz - wx), (zz - (yy + xx)) + ww);
  return m;
}

Quat AxisAngle(const Vec3& axis, float ang) {
  float s, c;
  SinCos(&s, &c, float(sf(ang) * 0.5f));
  sf l = Len(axis);
  sf k = 0.0f;
  if (l > 0.0f) k = sf(s) / l;
  return Q4(sf(axis.x) * k, sf(axis.y) * k, sf(axis.z) * k, c);
}

namespace {
Vec3 mul_rows(const Vec3& v, const Mat3& R) {
  sf x = v.x, y = v.y, z = v.z;
  return V3((x * R.r[0].x + y * R.r[1].x) + z * R.r[2].x, (x * R.r[0].y + y * R.r[1].y) + z * R.r[2].y,
            (x * R.r[0].z + y * R.r[1].z) + z * R.r[2].z);
}
}  // namespace

Vec3 Rotate(const Vec3& v, const Quat& q) { return mul_rows(v, QuatToMat(q)); }

Vec3 RotateInverse(const Vec3& v, const Quat& q) {
  Mat3 R = QuatToMat(q);
  sf x = v.x, y = v.y, z = v.z;
  return V3((x * R.r[0].x + y * R.r[0].y) + z * R.r[0].z, (x * R.r[1].x + y * R.r[1].y) + z * R.r[1].z,
            (x * R.r[2].x + y * R.r[2].y) + z * R.r[2].z);
}

float AngleProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                       float* outT) {
  sf d = wrap_pi(sf(x1) - x0);
  return float(wrap_pi(sf(ProfileStep(0.0f, float(d), vel, acc, dec, vmax, dt, vEnd, outT)) + x0));
}

float AngleSpringStep(float x0, float x1, float* vel, float c1, float c2, float maxRate, float dt) {
  sf d = wrap_pi(sf(x1) - x0);
  return float(wrap_pi(sf(SpringStep(0.0f, float(d), vel, c1, c2, maxRate, dt)) + x0));
}

Vec3 RotToward(const Vec3& from, const Vec3& to, float* angVel, float c1, float c2, float maxRate, float dt) {
  sf a = AngleBetween(from, to);
  Vec3 out = to;
  if (a > F(0x38d1b717)) {
    sf fx = from.x, fy = from.y, fz = from.z, tx = to.x, ty = to.y, tz = to.z;
    sf ax = fy * tz - fz * ty, ay = fz * tx - tz * fx, az = ty * fx - fy * tx;
    sf m = fmax_sse(fmax_sse(fabs_bits(az), fabs_bits(ay)), fabs_bits(ax));
    if (m > 0.0f) {
      sf s = sf(1.0f) / m;
      sf y = ay * s, z = az * s, x = ax * s;
      sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
      ax = k * x, ay = k * y, az = k * z;
    }
    sf na = SpringStep(0.0f, float(wrap_pi(a)), angVel, c1, c2, maxRate, dt);
    na = wrap_pi(na);
    out = Rotate(from, AxisAngle(V3(ax, ay, az), float(na)));
    sf ox = out.x, oy = out.y, oz = out.z;
    sf cy = oz * tx - tz * ox, cx = oy * tz - oz * ty, cz = ty * ox - oy * tx;
    sf side = (cy * ay + cx * ax) + cz * az;
    if (!(side >= 0.0f)) {
      *angVel = float(a / dt);
      out = to;
    }
  }
  return Norm(out);
}

namespace {
Vec3 from_yaw_pitch(sf yaw, sf pitch, sf L) {
  float sy, cy, sp, cp;
  SinCos(&sy, &cy, float(yaw));
  SinCos(&sp, &cp, float(pitch));
  return V3((L * sy) * cp, L * sp, (L * cy) * cp);
}
}  // namespace

Vec3 FromYawPitch(float yaw, float pitch, float L) { return from_yaw_pitch(yaw, pitch, L); }
Vec3 FromLenYawPitch(float L, float yaw, float pitch) { return from_yaw_pitch(yaw, pitch, L); }

float NegElev(const Vec3& v) { return float(-sf(Atan2(v.y, Len2(v)))); }

float AngleBetween(const Vec3& a, const Vec3& b) {
  sf d = (sf(a.y) * b.y + sf(a.x) * b.x) + sf(a.z) * b.z;
  return Acos(float(fmin_sse(fmax_sse(d, sf(-1.0f)), sf(1.0f))));
}

float SignedAngle(const Vec3& a, const Vec3& b) {
  const sf d = fmin_sse(fmax_sse((sf(a.y) * b.y + sf(b.x) * a.x) + sf(b.z) * a.z, sf(-1.0f)), sf(1.0f));
  const sf cy = sf(b.x) * a.z - sf(a.x) * b.z;
  return float(sf(Acos(float(d))) * (sf(0.0f) <= cy ? 1.0f : -1.0f));
}

}  // namespace msm2
