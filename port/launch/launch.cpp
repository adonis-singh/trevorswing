// Point launch velocity. Operation order follows the disassembly of 0x13a5ae0 and 0x13a9170
// (docs/re/pointlaunch.md section 3).
#include "msm2/launch.h"
#include "tse/simd.h"

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline float sqrt_ss(float x) { return simd::cvtss_f32(simd::sqrt_ss(simd::set_ss(x))); }

// (hi - lo) * t + lo, the per-field lerp of the exit data.
inline float Lerp(float lo, float hi, float t) { return (hi - lo) * t + lo; }

// Inline robust XZ length with the argument order m = max(max(|z|, 0), |x|) (0x13a6591).
inline float LenXZ0(float x, float z) {
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  float s = 1.0f / m;
  float xs = s * x, zs = s * z;
  float r = sqrt_ss(zs * zs + xs * xs) * m;
  return 0.0f < m ? r : 0.0f;
}

// Inline robust XZ length m = max(|z|, |x|), sum z'^2 + x'^2 (0x13a9211, 0x13a6adb).
inline float LenZX(float x, float z) {
  float m = fmax_sse(fabs_bits(z), fabs_bits(x));
  float s = 1.0f / m;
  float xs = s * x, zs = s * z;
  float r = sqrt_ss(zs * zs + xs * xs) * m;
  return 0.0f < m ? r : 0.0f;
}

// vucomiss + je: taken when equal or unordered.
inline bool ueq(float a, float b) { return !(a < b || a > b); }

const float k1e30 = F(0x7149f2ca);

}  // namespace

void ObstacleAdjust(const ZipToPointLaunchLocal& d, bool enabled, uint32_t* anim, Vec3* vel, float* g) {
  if (!enabled) return;
  if (ueq(0.0f, d.LedgeHeight)) {
    // Wall ahead, no ledge (0x13a920c).
    float m = fmax_sse(fabs_bits(vel->x), fabs_bits(vel->z));
    float sm = 1.0f / m;
    float zs = sm * vel->z, xs = sm * vel->x;
    float hs0 = sqrt_ss(zs * zs + xs * xs) * m;
    float hs = 0.0f < m ? hs0 : 0.0f;
    float tWall = d.WallDist / hs;
    float tPeak = vel->y / *g;
    float halfG = *g * 0.5f;
    float lim = tPeak * F(0x3f19999a);
    float apex = vel->y * tPeak - tPeak * tPeak * halfG;
    if (!(tWall >= lim) && *anim == 0xd1f08899u) {
      tPeak = tPeak * F(0x3f59999a);
      float inv = 1.0f / tPeak;
      *anim = 0xf5f636ffu;
      float h2 = apex * F(0x3f6ccccd);
      vel->y = (h2 + h2) * inv;
      *g = inv * vel->y;
    }
    float s = fmin_sse(F(0x3f8e38e4) / tPeak * tWall, 1.0f);
    vel->x = s * vel->x;
    vel->z = s * vel->z;
    return;
  }
  // Ledge ahead (0x13a9300): walk the path distances until the arc clears.
  for (int i = 0; i < 8; i++) {
    float dist = d.PathDist[i];
    if (ueq(dist, k1e30)) break;
    float g0 = *g;
    float vx = vel->x, vz = vel->z, vy = vel->y;
    float ax = fabs_bits(vz), az = fabs_bits(vx);
    float m = fmax_sse(ax, az);
    float sm = 1.0f / m;
    float zs = vz * sm, xs = vx * sm;
    float hs0 = sqrt_ss(zs * zs + xs * xs) * m;
    float hs = 0.0f < m ? hs0 : 0.0f;
    float t = dist / hs;
    float h = d.LedgeHeight + 1.25f;
    float halfG = g0 * 0.5f;
    float arc = vy * t - halfG * t * t;
    float tPeak = vy / g0;
    if (arc > h - F(0x3dcccccd)) break;
    if (t > tPeak) break;
    float s = Sat(Sat(t / tPeak) * F(0x3fc1f07c));
    float newHs = (s * F(0x3f7851ec) + F(0x3cf5c28f)) * hs;
    float t2 = dist / newHs;
    float vyNew = fmin_sse(fmax_sse((halfG * t2 * t2 + h) / t2, vy), 50.0f);
    float mm = fmax_sse(fmax_sse(ax, 0.0f), az);
    if (mm > 0.0f) {
      float k = 1.0f / mm;
      float zk = k * vz, xk = k * vx;
      float inv = 1.0f / sqrt_ss(zk * zk + xk * xk);
      vz = inv * zk;
      vx = inv * xk;
    }
    vel->x = vx * newHs;
    vel->z = vz * newHs;
    vel->y = vyNew;
    if (NegElev(*vel) * F(0xc2652ee0) > 55.0f && *anim == 0xd1f08899u) *anim = 0xf5f636ffu;
  }
}

LaunchOut LaunchVelocity(ZipToPointLaunchLocal& d, const LaunchInputs& in) {
  const HeroPointLaunchConfig& P = *in.P;
  const PointLaunchExitData* lo;
  const PointLaunchExitData* hi;
  float t = d.Stick;
  float bumpBase = 0.0f, bumpInput = 0.0f, bumpCap = 0.0f;
  bool allowBoost = false;
  if (in.Custom) {
    lo = hi = in.Custom;
  } else {
    const PointLaunchExitDataSet& S = *in.Set;
    allowBoost = in.BoostPerk && S.AllowBoost;
    if (S.MomentumCount != 0) {
      const PointLaunchMomentumExitBoostData* a = &in.Momentum[0];
      const PointLaunchMomentumExitBoostData* b = a;
      float m = in.TrackerMomentum;
      if (m > b->Momentum) {
        for (uint32_t i = 1; i < S.MomentumCount; i++) {
          a = b;
          b = &in.Momentum[i];
          if (!(m > b->Momentum)) break;
        }
      }
      float mt = Ramp(m, a->Momentum, b->Momentum);
      float s = fmax_sse(d.Stick, 0.0f);
      bumpBase = Lerp(a->BaseBoostBump, b->BaseBoostBump, mt) * s;
      bumpInput = Lerp(a->InputBoostBump, b->InputBoostBump, mt) * s;
      bumpCap = Lerp(a->CapBump, b->CapBump, mt) * s;
    }
    if (in.SpeedPerk) {
      float s = fmax_sse(d.Stick, 0.0f);
      bumpBase = s * in.SpeedPerk->BaseSpeedBump + bumpBase;
      bumpInput = s * in.SpeedPerk->InputSpeedBump + bumpInput;
      bumpCap = s * in.SpeedPerk->CapBump + bumpCap;
    }
    if (!S.AllowAnalog) {
      lo = hi = &S.ExitDataFull;
    } else {
      lo = &S.ExitDataZero;
      if (d.Stick >= 0.0f) {
        hi = &S.ExitDataFull;
      } else {
        hi = &S.ExitDataBack;
        t = fabs_bits(d.Stick);
      }
    }
  }

  // Pitch of the zip: full speed carry when flat, none when vertical.
  float pitchDeg = fabs_bits(NegElev(d.DirToTarget) * F(0x42652ee0));
  float pitchT = Ramp(pitchDeg, P.SpeedCarryPitch, 90.0f);

  float inSpeed = LenXZ0(d.EntryVel.x, d.EntryVel.z);
  float carry = 0.0f;
  if (inSpeed > F(0x3c23d70a)) {
    Vec3 n = Norm({d.EntryVel.x, 0.0f, d.EntryVel.z});
    float dot = (n.y * d.BaseExitDir.y + n.x * d.BaseExitDir.x) + n.z * d.BaseExitDir.z;
    if (dot > -0.5f) {
      float k = (Ramp(fmax_sse(dot, 0.0f), 0.0f, F(0x3f333333)) * 0.25f + 0.75f) * inSpeed;
      carry = k * crt_cosf(pitchT * F(0x3fc90fdb));
    }
  }

  float minE = Lerp(lo->ExitSpeedMin, hi->ExitSpeedMin, t);
  float maxE = fmax_sse(Lerp(lo->ExitSpeedMax, hi->ExitSpeedMax, t) + bumpCap, carry);
  float tIn = Ramp(inSpeed, Lerp(lo->InSpeedMin, hi->InSpeedMin, t), Lerp(lo->InSpeedMax, hi->InSpeedMax, t));
  float bb = Lerp(lo->BaseBoost, hi->BaseBoost, t);
  float bbMax = Lerp(lo->BaseBoostMax, hi->BaseBoostMax, t);
  float base = (bbMax - bb) * tIn + bb + bumpBase;
  float room = fmax_sse(Lerp(lo->BaseBoostCap, hi->BaseBoostCap, t) + bumpCap - carry, 0.0f);
  float speed = fmin_sse(fmax_sse(fmin_sse(base, room) + carry, minE), maxE);
  float ttp = Lerp(lo->TimeToPeak, hi->TimeToPeak, t);
  float height = Lerp(lo->JumpHeight, hi->JumpHeight, t);

  if (!ueq(d.PressTimer, k1e30) && !(d.Flags3a9 & 1) && allowBoost) {
    d.Power = 0.0f;
    d.Power = 1.0f - Ramp(d.PressTimer, P.BoostWindowMin, P.BoostWindowMax);
    float power = fmax_sse(P.BoostMinApply, d.Power);
    d.Power = power;
    float ib = (Lerp(lo->InputBoost, hi->InputBoost, t) + bumpInput) * power;
    float ibM = (Lerp(lo->InputBoostMax, hi->InputBoostMax, t) + bumpInput) * power;
    float ibT = (ibM - ib) * tIn + ib;
    float add = fmin_sse(fmax_sse((Lerp(lo->InputBoostCap, hi->InputBoostCap, t) + bumpCap) * power - speed, 0.0f), ibT);
    float ratio = ibT >= F(0x38d1b717) ? add / ibT : 1.0f;
    d.BoostFx = (power >= P.BoostMaxFXPerc) + 1u;
    ttp = ttp + Lerp(lo->TimeToPeakBonus, hi->TimeToPeakBonus, t) * power * ratio;
    uint8_t focus = power >= P.BoostFocusPerc ? 2 : 0;
    speed = fmin_sse(fmax_sse(add + speed, minE), maxE);
    d.Flags3aa = (d.Flags3aa & 0xfd) | focus;
    height = height + Lerp(lo->JumpHeightBonus, hi->JumpHeightBonus, t) * power * ratio;
  }

  if (d.Flags3a5 & 0x40) {
    float s = Sat((d.SpeedSample - 8.0f) * 0.0625f);
    speed = s * 8.0f + 12.0f;
    ttp = s * F(0x3dcccccc) + F(0x3ecccccd);
    height = s + 3.5f;
    d.BoostFx = 1;
  }

  float invT = 1.0f / ttp;
  float vUp = (height + height) * invT;
  LaunchOut o;
  o.Speed = speed;
  o.TimeToPeak = ttp;
  o.Blend = t;
  o.FallGravity = P.GravityFall;
  float g = invT * vUp;
  Vec3 dir = d.ExitDir;
  float l2 = (dir.x * dir.x + dir.y * dir.y) + dir.z * dir.z;
  float k = speed / sqrt_ss(l2);
  bool tiny = l2 < F(0x26901d7d);
  Vec3 vel{tiny ? speed : dir.x * k, vUp, tiny ? 0.0f : dir.z * k};
  uint32_t anim = d.Anim;
  o.PreVel = vel;
  o.PreGravity = g;
  ObstacleAdjust(d, in.ObstacleEnabled && !in.ObstacleHandleLive && !(d.Flags3a9 & 1), &anim, &vel, &g);
  d.RiseTime = vel.y / g;
  o.Vel = vel;
  o.RiseGravity = g;
  o.Anim = anim;
  o.Facing = Norm({vel.x, 0.0f, vel.z});
  o.HorzSpeed = LenZX(vel.x, vel.z);
  o.FlagF4 = (int8_t)d.Flags3a9 < 0;
  return o;
}

}  // namespace msm2::launch
