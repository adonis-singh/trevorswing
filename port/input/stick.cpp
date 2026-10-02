// StickWorldDirection 0x144e060 and its helpers (docs/re/stick.md).
#include "msm2/stick.h"

#include <cmath>

namespace msm2::stick {

namespace {

float signed_by(float r, float v) { return 0.0f <= v ? r : -r; }

// One axis of 0x348ad30's radial dead zone: |v| from [dz, outer] to [0, 1], sign kept.
float remap_axis(float v, float dz, float outer) {
  float d = outer - dz;
  float av = fabs_bits(v);
  float r;
  if (fabs_bits(d) > 0.0001f)
    r = Sat((av - dz) / d);
  else if (av >= dz)
    r = dz < av ? 1.0f : 0.5f;
  else
    r = 0.0f;
  return signed_by(r, v);
}

}  // namespace

void DeadZone(float* px, float* py, float inner, float outer, float deadzone, bool radial) {
  float x = *px, y = *py;
  if (fabs_bits(x) >= 0.99f)
    *px = signed_by(std::sqrt(fmax_sse(1.0f - y * y, 0.0f)), x);
  else if (fabs_bits(y) >= 0.99f)
    *py = signed_by(std::sqrt(fmax_sse(1.0f - x * x, 0.0f)), y);
  x = *px;
  y = *py;
  float ang = Atan2(x, y);
  float mag = fmin_sse(std::sqrt(fmax_sse(x * x + y * y, 0.0f)), 1.0f);
  if (!radial) return;
  if (!(mag >= fmax_sse(inner, 0.0001f))) {
    *px = 0.0f;
    *py = 0.0f;
    return;
  }
  float s, c;
  SinCosF(&s, &c, ang);
  float dzx = fmax_sse((1.0f - fabs_bits(c)) * inner, deadzone);
  float dzy = fmax_sse((1.0f - fabs_bits(s)) * inner, deadzone);
  *px = remap_axis(*px, dzx, outer);
  *py = remap_axis(*py, dzy, outer);
}

void ReadStick(float x, float y, float inner, float outer, float deadzone, bool radial, float* mag, float* ang) {
  DeadZone(&x, &y, inner, outer, deadzone, radial);
  *ang = Atan2(x, y);
  *mag = fmin_sse(std::sqrt(fmax_sse(y * y + x * x, 0.0f)), 1.0f);
}

float SnapAngle(float a, float power, uint32_t n, float offset) {
  const float twoPi = 6.2831855f;
  float w = twoPi / float(n);
  float h = w * 0.5f;
  float t = WrapPi((h + a) - offset);
  if (!(0.0f <= t)) t = t + twoPi;
  float i = std::floor(t / w);
  float centre = WrapPi(i * w + offset);
  float u = Sat(fabs_bits(t - (i + 0.5f) * w) / h);
  float d = a - centre;
  float k = crt_powf(u, power);
  return WrapPi(k * WrapPi(d) + centre);
}

Mat3 Orthonormalize(const Mat3& m) {
  const Vec3 &r0 = m.r[0], &r1 = m.r[1], &r2 = m.r[2];
  Vec3 a = Norm({float(sf(r1.y) * r2.z - sf(r1.z) * r2.y), float(sf(r1.z) * r2.x - sf(r1.x) * r2.z),
                 float(sf(r1.x) * r2.y - sf(r1.y) * r2.x)});
  if (!((sf(a.y) * r0.y + sf(a.x) * r0.x) + sf(a.z) * r0.z >= sf(0.0f))) a = -a;
  Vec3 b = Norm({float(sf(r1.z) * a.y - sf(r1.y) * a.z), float(sf(r1.x) * a.z - sf(r1.z) * a.x),
                 float(sf(r1.y) * a.x - sf(r1.x) * a.y)});
  if (!((sf(b.x) * r2.x + sf(b.y) * r2.y) + sf(b.z) * r2.z >= sf(0.0f))) b = -b;
  return {a, Norm(r1), b};
}

Mat3 CameraBasis(const Mat3& cam, const Vec3& u, bool realign) {
  Mat3 m = cam;
  float d = (u.y * m.r[2].y + u.x * m.r[2].x) + u.z * m.r[2].z;
  if (fabs_bits(d) > 0.98f) {
    Vec3 v = d >= 0.0f ? -m.r[1] : m.r[1];
    float p = (v.x * u.x + u.y * v.y) + u.z * v.z;
    v = Norm({v.x - u.x * p, v.y - u.y * p, v.z - u.z * p});
    return BasisFromDir(v, u);
  }
  if (fabs_bits(d) >= 0.8f && !realign) return m;
  const Vec3 r0 = m.r[0];
  Vec3 r2 = {u.z * r0.y - u.y * r0.z, u.x * r0.z - u.z * r0.x, u.y * r0.x - u.x * r0.y};
  m.r[1] = u;
  m.r[2] = r2;
  m.r[0] = {r2.z * u.y - r2.y * u.z, u.z * r2.x - r2.z * u.x, r2.y * u.x - u.y * r2.x};
  return Orthonormalize(m);
}

Vec3 StickDirection(const Mat3& basis, const Vec3& u, float ang) {
  const Vec3 &R = basis.r[0], &F = basis.r[2];
  float df = (u.x * F.x + u.y * F.y) + u.z * F.z;
  Vec3 f = Norm({F.x - u.x * df, F.y - u.y * df, F.z - u.z * df});
  float dr = (u.x * R.x + u.y * R.y) + u.z * R.z;
  Vec3 r = Norm({R.x - u.x * dr, R.y - u.y * dr, R.z - u.z * dr});
  float s, c;
  SinCos(&s, &c, ang);
  return Norm({r.x * s + f.x * c, r.y * s + f.y * c, r.z * s + f.z * c});
}

Vec3 StickWorldDirection(Source& src, const Args& a, float* mag, float* ang) {
  if (!a.noOverride && a.hashX == kMoveX && a.hashY == kMoveY) {
    Vec3 dir;
    float m, g;
    if (src.override_stick(&dir, &m, &g)) {
      if (mag) *mag = m;
      if (ang) *ang = g;
      return dir;
    }
  }
  Vec3 fallback = {0.0f, 0.0f, 1.0f};
  Vec3 row2;
  float scaleZ;
  if (src.transform(&row2, &scaleZ)) {
    float s = scaleZ > 0.0f ? 1.0f / scaleZ : 0.0f;
    fallback = s * row2;
  }
  if (!src.has_input()) return fallback;
  if (!src.has_device() || src.lock_time() >= src.lock_limit()) {
    if (mag) *mag = 0.0f;
    if (ang) *ang = 0.0f;
    return fallback;
  }
  float x = src.axis(a.hashX, a.window);
  float y = src.axis(a.hashY, a.window);
  float m, g;
  ReadStick(x, y, 0.01f, 0.99f, a.deadzone, src.radial_deadzone(), &m, &g);
  if (a.halveAction != 0 && src.action_held(a.halveAction)) m = m * 0.5f;
  if (mag) *mag = m;
  if (ang) *ang = g;
  Vec3 up = a.up ? *a.up : src.up();
  Mat3 basis = CameraBasis(src.camera(), up, a.realign);
  Vec3 dir = StickDirection(basis, up, a.snap ? SnapAngle(g, 1.05f, 4, 0.0f) : g);
  return m > 0.0001f ? dir : Vec3{0.0f, 0.0f, 0.0f};
}

}  // namespace msm2::stick
