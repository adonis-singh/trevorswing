// Point launch UpdateMotion 0x13ab400. Operation order follows the disassembly of 0x13ab400 and 0x13a0630
// (docs/re/pointlaunch.md section 2).
#include "msm2/launch_motion.h"
#include "tse/simd.h"

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline float sqrt_ss(float x) { return simd::cvtss_f32(simd::sqrt_ss(simd::set_ss(x))); }
inline bool ueq(float a, float b) { return !(a < b || a > b); }
inline float fneg_bits(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }

}  // namespace

void SetExitDir(ZipToPointLaunch& p, const Vec3& dir) {
  p.ExitDir = dir;
  const float(*M)[4] = p.TargetLocal;
  float x = p.ExitDir.x, y = p.ExitDir.y, z = p.ExitDir.z;
  float oy = (x * M[0][1] + y * M[1][1]) + z * M[2][1];
  float oz = (x * M[0][2] + y * M[1][2]) + z * M[2][2];
  float ox = (y * M[1][0] + x * M[0][0]) + z * M[2][0];
  p.ExitDirLocal = {ox, oy, oz};
}

bool UpdateExitDir(ZipToPointLaunchLocal& d, ZipToPointLaunch& p, const MotionInputs& in) {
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

  const bool stick = WindowPhase(p) && !(d.Flags3a7 & 0x40);
  if (!stick) {
    d.ExitDir = d.BaseExitDir;
  } else {
    d.Stick = in.StickMag;
    if (!(F(0x3d4ccccd) >= d.Stick)) {
      const Vec3 up{0.0f, 1.0f, 0.0f};
      Mat3 B = BasisFromDir(d.BaseExitDir, up);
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
  return stick;
}

MotionTm UpdateMotion(ZipToPointLaunchLocal& d, ZipToPointLaunch& p, const MotionInputs& in, MotionWorld& w) {
  if (UpdateExitDir(d, p, in)) ExitProbe(d, w);
  MotionTm tm;
  const float k1e30 = F(0x7149f2ca);
  const bool unpressed = ueq(d.PressTimer, k1e30);
  if (!unpressed || (d.Flags3a5 & 0x10)) p.F509 = 1;
  tm.A56 = unpressed && !(d.Flags3a5 & 0x20) && !IntroGroup(p);
  if (d.F37c[0] == 0) {
    if (!IntroGroup(p) && d.F384 == 0 && (d.Flags3a8 & 0x10) && (!(d.Flags3a8 & 0x20) || !WindowPhase(p))) {
      d.F37c[0] = w.FlightShake();
      UpdateFade(d, 0.0f, w);
    }
  } else if ((d.Flags3a8 & 0x20) && WindowPhase(p)) {
    w.ReleaseShake(d.F37c[0]);
    d.F37c[0] = 0;
  } else {
    UpdateFade(d, in.Dt, w);
  }
  if (!WindowPhase(p) && !IntroGroup(p)) {
    const Vec3 v = w.MoverVelocity();
    const float slow = Len(v) >= 0.1f ? 0.0f : in.Dt + d.SlowTime;
    d.Time = in.Dt + d.Time;
    d.SlowTime = slow;
  }
  tm.F9c = fmax_sse(F(0x3e4ccccd), fmin_sse(w.TimeInState(), F(0x3ecccccd)));
  UpdateSounds(d, w);
  return tm;
}

}  // namespace msm2::launch
