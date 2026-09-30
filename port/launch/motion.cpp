// Point launch UpdateMotion exit direction. Operation order follows the disassembly of 0x13ab400 and
// 0x13a0630 (docs/re/pointlaunch.md section 2).
#include <immintrin.h>

#include "msm2/launch.h"

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
inline bool ueq(float a, float b) { return !(a < b || a > b); }
inline float fneg_bits(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }

Vec3 norm_inline(Vec3 v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
  if (!(m > 0.0f)) return v;
  float s = 1.0f / m;
  float y = s * v.y, z = s * v.z, x = s * v.x;
  float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
  return {k * x, k * y, k * z};
}

// 0x311d2f0 BasisFromDirection. Local copy: msm2::BasisFromDir sets the unit axis with (&e.x)[i] = 1,
// which clang drops for i = 1, 2 (out-of-bounds member access), giving r0 = r1 = 0.
Mat3 BasisFromDir311d2f0(const Vec3& d, const Vec3& u) {
  Vec3 w = {d.z * u.y - d.y * u.z, u.z * d.x - d.z * u.x, d.y * u.x - u.y * d.x};
  float e[3] = {0.0f, 0.0f, 0.0f};
  e[SmallestAxis(d)] = 1.0f;
  Vec3 b1 = {d.z * e[1] - d.y * e[2], d.x * e[2] - d.z * e[0], d.y * e[0] - d.x * e[1]};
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
  return {{r0, {r0.z * r2.y - r0.y * r2.z, r0.x * r2.z - r0.z * r2.x, r0.y * r2.x - r0.x * r2.y}, r2}};
}

}  // namespace

void SetExitDir(ZipToPointLaunch& p, const Vec3& dir) {
  p.ExitDir = dir;
  const float(*M)[4] = p.WorldToLocal;
  float x = p.ExitDir.x, y = p.ExitDir.y, z = p.ExitDir.z;
  float oy = (x * M[0][1] + y * M[1][1]) + z * M[2][1];
  float oz = (x * M[0][2] + y * M[1][2]) + z * M[2][2];
  float ox = (y * M[1][0] + x * M[0][0]) + z * M[2][0];
  p.ExitDirLocal = {ox, oy, oz};
}

void UpdateExitDir(ZipToPointLaunchLocal& d, ZipToPointLaunch& p, const MotionInputs& in) {
  const float tx = p.Target[3][0], ty = p.Target[3][1], tz = p.Target[3][2];
  const Vec3 fwd{p.Target[2][0], p.Target[2][1], p.Target[2][2]};
  const Vec3 h = in.HeroPos;
  float dx = tx - h.x, dz = tz - h.z;
  float adx = fabs_bits(dx), adz = fabs_bits(dz);
  float m = fmax_sse(adx, adz);
  float s = 1.0f / m;
  float zs = dz * s, xs = dx * s;
  float r = sqrt_ss(zs * zs + xs * xs) * m;
  float dist = 0.0f < m ? r : 0.0f;
  d.TargetDistXZ = dist;

  if (ueq(0.0f, d.DirToTarget.x) && ueq(0.0f, d.DirToTarget.y) && ueq(0.0f, d.DirToTarget.z)) {
    float dy = ty - h.y;
    float m3 = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
    float ox = dx, oy = dy, oz = dz;
    if (m3 > 0.0f) {
      float k = 1.0f / m3;
      float ys = dy * k, zk = dz * k, xk = dx * k;
      float inv = 1.0f / sqrt_ss((ys * ys + xk * xk) + zk * zk);
      ox = inv * xk;
      oy = inv * ys;
      oz = inv * zk;
    }
    d.DirToTarget = {ox, oy, oz};
  }

  bool fromTarget = (d.Flags3aa & 1) != 0;
  bool recompute = fromTarget;
  if (!fromTarget) {
    bool zero = ueq(0.0f, d.BaseExitDir.x) && ueq(0.0f, d.BaseExitDir.y) && ueq(0.0f, d.BaseExitDir.z);
    recompute = zero || dist > 3.0f;
    fromTarget = recompute && p.UseTargetForward != 0;
  }
  if (fromTarget) {
    d.BaseExitDir = fwd;
  } else if (recompute) {
    float bz = tz - h.z, by = ty - h.y, bx = tx - h.x;
    d.BaseExitDir = {bx, by, bz};
    float mb = fmax_sse(fmax_sse(fabs_bits(bz), 0.0f), fabs_bits(d.BaseExitDir.x));
    float ox = d.BaseExitDir.x, oz = bz;
    if (mb > 0.0f) {
      float k = 1.0f / mb;
      float xk = k * ox, zk = bz * k;
      float inv = 1.0f / sqrt_ss(zk * zk + xk * xk);
      ox = inv * xk;
      oz = inv * zk;
    }
    d.BaseExitDir = {ox, 0.0f, oz};
  }

  if (!in.Window || (d.Flags3a7 & 0x40)) {
    d.ExitDir = d.BaseExitDir;
  } else {
    d.Stick = in.StickMag;
    if (!(F(0x3d4ccccd) >= d.Stick)) {
      const Vec3 up{0.0f, 1.0f, 0.0f};
      Mat3 B = BasisFromDir311d2f0(d.BaseExitDir, up);
      const Vec3& v = in.StickDir;
      float dot0 = (v.y * B.r[0].y + v.x * B.r[0].x) + v.z * B.r[0].z;
      float dot2 = (v.y * B.r[2].y + v.x * B.r[2].x) + v.z * B.r[2].z;
      float ang = Atan2(dot0, dot2) * F(0x42652ee0);
      float a = fabs_bits(ang);
      if (!(a >= d.MaxExitAngle)) {
        d.ExitDir = v;
      } else if (!(a >= 120.0f)) {
        float rad = d.MaxExitAngle * F(0x3c8efa35);
        float turn = 0.0f <= ang ? rad : fneg_bits(rad);
        d.ExitDir = Rotate(d.BaseExitDir, AxisAngle(up, turn));
      } else {
        d.Stick = fneg_bits(d.Stick);
      }
    }
    SetExitDir(p, d.ExitDir);
  }

  const float k1e30 = F(0x7149f2ca);
  if (ueq(d.PressTimer, k1e30)) {
    if (!(d.Flags3a5 & 0x20) && in.Pressed) d.PressTimer = 0.0f;
  } else {
    d.PressTimer = d.PressTimer + in.Dt;
  }
}

}  // namespace msm2::launch
