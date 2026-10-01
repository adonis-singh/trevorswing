// Point launch processor zip flight: ZipSpeedSetup 0x139f910 and the per-frame flight 0x13a4b10.
// Operation order follows the disassembly (docs/re/pointlaunch.md section 5).
#include "msm2/launch.h"
#include "tse/simd.h"

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline float sqrt_ss(float x) { return simd::cvtss_f32(simd::sqrt_ss(simd::set_ss(x))); }
inline bool ueq(float a, float b) { return !(a < b || a > b); }
inline float fneg_bits(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }
inline float Lerp(float lo, float hi, float t) { return (hi - lo) * t + lo; }

// Normalized (dx, dy, dz) and its length, both with m = max(|dx|, max(|dz|, |dy|)) and the sum
// (y'^2 + x'^2) + z'^2 (0x139fae1, 0x13a4d65). Unnormalized when m <= 0.
struct DirDist {
  Vec3 dir;
  float dist;
};
DirDist dir_dist(float dx, float dy, float dz) {
  float m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  DirDist r{{dx, dy, dz}, 0.0f};
  if (m > 0.0f) {
    float s = 1.0f / m;
    float ys = s * dy, xs = dx * s, zs = dz * s;
    float k = 1.0f / sqrt_ss((ys * ys + xs * xs) + zs * zs);
    r.dir = {k * xs, k * ys, k * zs};
  }
  float s = 1.0f / m;
  float x2 = dx * s, y2 = dy * s, z2 = dz * s;
  float len = sqrt_ss((y2 * y2 + x2 * x2) + z2 * z2) * m;
  r.dist = 0.0f < m ? len : 0.0f;
  return r;
}

}  // namespace

void ZipSpeedSetup(ZipToPointLaunch& p, const HeroPointLaunchConfig& P, const Vec3& h, float intercept) {
  DirDist dd = dir_dist(p.Target[3][0] - h.x, p.Target[3][1] - h.y, p.Target[3][2] - h.z);
  float dist = dd.dist;
  float t = Ramp(dist, P.YankRangeNear, P.YankRangeFar);
  float bonus = Lerp(P.YankBonusNear, P.YankBonusFar, t);
  float capL = Lerp(P.YankBonusCapNear, P.YankBonusCapFar, t);
  float minL = Lerp(P.YankSpeedMinNear, P.YankSpeedMinFar, t);
  float sc = Sat((dist - 4.0f) * 0.125f);
  float ay = fabs_bits(dd.dir.y);
  float vs = (1.0f - sc * ay) * (1.0f - P.YankSpeedVertScale) + P.YankSpeedVertScale;
  float cap = capL * vs;
  float minS = minL * vs;
  float ix = p.EntryVel.x, iz = p.EntryVel.z;
  float m = fmax_sse(fabs_bits(ix), fabs_bits(iz));
  float s = 1.0f / m;
  float zs = s * iz, xs = s * ix;
  float r = sqrt_ss(zs * zs + xs * xs) * m;
  float in = 0.0f < m ? r : 0.0f;
  float sp = in;
  if (!(in >= cap)) sp = fmin_sse(vs * bonus + in, cap);
  p.Speed = fmax_sse(sp, minS);
  float dtp = Ramp(p.Speed, P.YankDragInMin, P.YankDragInMax);
  if (!(dtp >= F(0x38d1b717))) {
    p.Drag = 0.0f;
    p.SpeedFloor = 0.0f;
  } else {
    p.Drag = Lerp(P.YankDragMin, P.YankDragMax, dtp) * (1.0f - ay);
    p.SpeedFloor = P.YankDragInMin;
  }
  p.Intercept = intercept;
  if (!(intercept >= 0.0f)) p.Intercept = fneg_bits(fmin_sse(fabs_bits(intercept), 0.5f * p.Drag));
}

void ZipSpeedSetupAlt(ZipToPointLaunch& p, const Vec3& h, const Vec3& v) {
  float dx = p.Target[3][0] - h.x, dy = p.Target[3][1] - h.y, dz = p.Target[3][2] - h.z;
  float ax = fabs_bits(dx), ay = fabs_bits(dy), az = fabs_bits(dz);
  float m = fmax_sse(fmax_sse(ay, az), ax);
  float s = 1.0f / m;
  float ys = s * dy, zs = s * dz, xs = s * dx;
  float len = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
  float dist = 0.0f < m ? len : 0.0f;
  float fx = dx, fz = dz;
  float mxz = fmax_sse(fmax_sse(az, 0.0f), ax);
  if (mxz > 0.0f) {
    float i = 1.0f / mxz;
    float zz = i * dz, xx = i * dx;
    float k = 1.0f / sqrt_ss(zz * zz + xx * xx);
    fx = k * xx, fz = k * zz;
  }
  float proj = fz * v.z + fx * v.x;
  p.Speed = dist / p.ZipTime;
  float m2 = fmax_sse(az, ax);
  float i2 = 1.0f / m2;
  float x2 = i2 * dx, z2 = i2 * dz;
  float hl = sqrt_ss(z2 * z2 + x2 * x2) * m2;
  float a = fabs_bits(Atan2(dy, 0.0f < m2 ? hl : 0.0f) * F(0xc2652ee0)) * F(0x3cb60b61);
  a = fmin_sse(fmax_sse(a, 0.0f), 1.0f);
  float speed = fmax_sse((proj * F(0x3faa3d71) - proj) * a + proj, p.Speed);
  float l2 = (dx * dx + dy * dy) + dz * dz;
  float k = speed / sqrt_ss(l2);
  bool tiny = l2 < F(0x26901d7d);
  p.Speed = speed;
  p.EntryVel = {tiny ? speed : k * dx, tiny ? 0.0f : k * dy, tiny ? 0.0f : k * dz};
}

FlightStep FlightUpdate(ZipToPointLaunch& p, const float (&H)[4][4], float dt) {
  p.Speed = fmax_sse(p.Speed - dt * p.Drag, p.SpeedFloor);
  const float(*T)[4] = p.Target;
  float tx = T[3][0], ty = T[3][1], tz = T[3][2];
  const float hx = H[3][0], hy = H[3][1], hz = H[3][2];
  if (p.UseTargetForward) {
    const Vec3 o = p.LocalOffset;
    float sc = fmin_sse(fmax_sse(((ty - hy) - 2.0f) * F(0x3e2aaaab), 0.0f), 1.0f);
    float wx = (o.x * T[0][0] + o.y * T[1][0]) + o.z * T[2][0];
    float wy = (o.x * T[0][1] + o.y * T[1][1]) + o.z * T[2][1];
    float wz = (o.x * T[0][2] + o.y * T[1][2]) + o.z * T[2][2];
    tx = wx * sc + tx;
    ty = ty + wy * sc;
    tz = tz + wz * sc;
  }
  DirDist dd = dir_dist(tx - hx, ty - hy, tz - hz);
  float step = fmin_sse(((p.Intercept + p.Speed) - p.TargetSlow) * dt, dd.dist);
  FlightStep out;
  out.Disp = {dd.dir.x * step, dd.dir.y * step, dd.dir.z * step};

  Vec3 f = p.FaceTargetForward ? Vec3{T[2][0], T[2][1], T[2][2]} : Vec3{tx - hx, ty - hy, tz - hz};
  float m = fmax_sse(fabs_bits(f.z), fabs_bits(f.x));
  float s = 1.0f / m;
  float zs = f.z * s, xs = f.x * s;
  float r = sqrt_ss(zs * zs + xs * xs) * m;
  float hs = 0.0f < m ? r : 0.0f;
  if (hs >= 0.01f && dd.dist >= 2.0f)
    out.Facing = Norm({f.x, 0.0f, f.z});
  else
    out.Facing = {H[2][0], H[2][1], H[2][2]};
  if (p.Phase == p.PhasePlanted || p.Phase == p.PhaseWindow) {
    if (!(ueq(0.0f, p.ExitDir.x) && ueq(0.0f, p.ExitDir.y) && ueq(0.0f, p.ExitDir.z))) out.Facing = p.ExitDir;
  }
  if (!(ueq(0.0f, p.ForcedFacing.x) && ueq(0.0f, p.ForcedFacing.y) && ueq(0.0f, p.ForcedFacing.z)))
    out.Facing = {T[2][0], T[2][1], T[2][2]};
  return out;
}

}  // namespace msm2::launch
