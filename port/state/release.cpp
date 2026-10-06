// Swing release: ComputeRelease 0x1338830 and its helpers. Operation order from the disassembly
// (docs/re/swing-release.md).

#include "msm2/state.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
float Neg(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }

// 0xf2ec10: dst.f = (b.f - a.f) * t + a.f for the nine fields +0x08..+0x28.
void BlendParams(const SwingReleaseParamSet& a, const SwingReleaseParamSet& b, SwingReleaseParamSet& d, float t) {
  auto f = [t](float x, float y) { return (y - x) * t + x; };
  d.ExitAngle = f(a.ExitAngle, b.ExitAngle);
  d.FullAngleWidth = f(a.FullAngleWidth, b.FullAngleWidth);
  d.SwingSpeedMin = f(a.SwingSpeedMin, b.SwingSpeedMin);
  d.SwingSpeedMax = f(a.SwingSpeedMax, b.SwingSpeedMax);
  d.JumpBoostMin = f(a.JumpBoostMin, b.JumpBoostMin);
  d.JumpBoostMax = f(a.JumpBoostMax, b.JumpBoostMax);
  d.JumpBoostCap = f(a.JumpBoostCap, b.JumpBoostCap);
  d.VertFloorRelease = f(a.VertFloorRelease, b.VertFloorRelease);
  d.VertFloorJump = f(a.VertFloorJump, b.VertFloorJump);
}

// 0x1f92b80: copies the nine fields +0x08..+0x28.
void CopyParams(SwingReleaseParamSet& d, const SwingReleaseParamSet& s) {
  d.ExitAngle = s.ExitAngle;
  d.FullAngleWidth = s.FullAngleWidth;
  d.SwingSpeedMin = s.SwingSpeedMin;
  d.SwingSpeedMax = s.SwingSpeedMax;
  d.JumpBoostMin = s.JumpBoostMin;
  d.JumpBoostMax = s.JumpBoostMax;
  d.JumpBoostCap = s.JumpBoostCap;
  d.VertFloorRelease = s.VertFloorRelease;
  d.VertFloorJump = s.VertFloorJump;
}

float Lerp(float a, float b, float t) { return (b - a) * t + a; }

}  // namespace

double ActorTime(const ActorClock& c, double gameTime) { return (gameTime - c.base) * (double)c.scale + c.offset; }

float TimeInState(const ActorClock& c, double gameTime, double enterTime) {
  return (float)(ActorTime(c, gameTime) - enterTime);
}

Vec3 MoverVelocity(const MoverStandard& m, bool excludePlatform) {
  float inv = 0.0f < m.dt ? 1.0f / m.dt : 0.0f;
  Vec3 d = m.pos - m.prevPos;
  if (excludePlatform) d = d - m.platDisp;
  return {d.x * inv, d.y * inv, d.z * inv};
}

Vec3 MoverPlanarVelocity(const MoverStandard& m) {
  const Vec3 v = MoverVelocity(m, true);
  const Vec3& n = m.normal;
  const float dot = (v.x * n.x + v.y * n.y) + v.z * n.z;
  return {v.x - dot * n.x, v.y - dot * n.y, v.z - dot * n.z};
}

Vec3 MoverUpVelocity(const MoverStandard& m) { return Proj(MoverVelocity(m, true), m.up); }

float EvalRedirect(float x, const SwingJumpRedirectZone* zones, uint32_t count) {
  for (uint32_t i = 0; i < count; i++) {
    const SwingJumpRedirectZone& z = zones[i];
    if (!(x >= z.LineAngleStart)) continue;  // jb
    if (x > z.LineAngleEnd) continue;         // jbe taken when <= or unordered
    float d = z.LineAngleEnd - z.LineAngleStart;
    float t = fabs_bits(d) > F(0x38d1b717) ? fmin_sse(fmax_sse((x - z.LineAngleStart) / d, 0.0f), 1.0f)
                                            : (z.LineAngleStart < x ? 1.0f : 0.5f);
    return crt_powf(t, z.ExitBias) * (z.ExitAngleEnd - z.ExitAngleStart) + z.ExitAngleStart;
  }
  return x;
}

Release ComputeRelease(SwingLocal& s, const HeroSwingConfig& tun, const SwingReleaseParameters& trk,
                       const ReleaseWorld& w, bool autoRelease, bool lineBroken, bool requested) {
  Vec3 v = w.moverVel;
  float angle = NegElev(s.arcDir) * F(0xc2652ee0);  // -57.29578
  float speed = Len(v);
  Release r{v, 0.0f, 0.0f};
  Vec3& out = r.vel;
  s.releaseAngle = angle;

  if (autoRelease && w.redirectEnabled) {
    float a90 = angle + 90.0f;
    float c0 = EvalRedirect(a90, w.zonesSlow, tun.RedirectZonesSlowCount);
    float c1 = EvalRedirect(a90, w.zonesFast, tun.RedirectZonesFastCount);
    float k = crt_powf(Ramp(speed, tun.RedirectSpeedSlow, tun.RedirectSpeedFast), tun.RedirectSpeedBias);
    float target = (c1 - c0) * k + c0;
    float rot = target - a90;
    float nx = out.x, nz = out.z;
    float m = fmax_sse(fabs_bits(out.x), fmax_sse(fabs_bits(out.z), fabs_bits(out.y)));
    if (m > 0.0f) {
      float i = 1.0f / m;
      float z = out.z * i, y = out.y * i, x = out.x * i;
      float q = 1.0f / simd::sqrt_ss((x * x + y * y) + z * z);
      nz = q * z;
      nx = q * x;
    }
    Quat qr = AxisAngle({nz, 0.0f, Neg(nx)}, rot * F(0xbc8efa35));  // -0.017453292
    out = Rotate(out, qr);
    angle = target - 90.0f;
    s.releaseAngle = angle;
  }

  bool belowFinal = !(angle >= tun.ReleaseAngleLowFinal);  // setb
  bool notSteep = !(angle >= tun.ReleaseAngleLowStart);    // setb
  float lockout = trk.JumpLockoutTime;
  bool weak;
  if (w.timeInState >= lockout)
    weak = notSteep && !autoRelease;
  else
    weak = notSteep;
  if (weak || lineBroken) {
    float drvVy = s.vel.y;
    if (!(drvVy >= out.y)) out.y = (drvVy - out.y) * 0.25f + out.y;
    r.gravity = 24.0f;
    r.jumpGravity = w.heroGravity;
    s.releaseBlendOut = 0.5f;
    s.releaseBlendIn = F(0x3ea8f5c3);  // 0.33
    return r;
  }

  SwingReleaseParamSet p{};
  if (notSteep) {
    CopyParams(p, trk.ParamsFall);
    float hs = Len2(out);
    float minH = tun.JumpFromFallHorzMin;
    if (hs > minH) {
      float lim = fmax_sse(minH, hs * tun.JumpFromFallHorzDamp);
      float ratio = lim / hs;
      float wgt = fmin_sse(fmax_sse((fabs_bits(angle) - 20.0f) * F(0x3cea0ea1), 0.0f), 1.0f);  // 0.028571429
      float k = (ratio - 1.0f) * wgt + 1.0f;
      out.x = out.x * k;
      out.z = out.z * k;
    }
  } else {
    float lowEnd = trk.ParamsLow.FullAngleWidth + trk.ParamsLow.ExitAngle;
    float midStart = trk.ParamsMid.ExitAngle - trk.ParamsMid.FullAngleWidth;
    float midEnd = trk.ParamsMid.ExitAngle + trk.ParamsMid.FullAngleWidth;
    float highStart = trk.ParamsHigh.ExitAngle - trk.ParamsHigh.FullAngleWidth;
    if (!(angle >= lowEnd)) {
      CopyParams(p, trk.ParamsLow);
    } else if (angle > highStart) {
      CopyParams(p, trk.ParamsHigh);
      s.releaseHigh = 1;
    } else if (!(angle >= midEnd)) {
      BlendParams(trk.ParamsLow, trk.ParamsMid, p, Ramp(angle, lowEnd, midStart));
    } else {
      BlendParams(trk.ParamsMid, trk.ParamsHigh, p, Ramp(angle, midEnd, highStart));
    }
  }

  if (autoRelease) {
    float t = Ramp(speed, p.SwingSpeedMin, p.SwingSpeedMax);
    float boost = (p.JumpBoostMax - p.JumpBoostMin) * t + p.JumpBoostMin;
    float bonus = (s.releaseHigh && s.highBonus) ? 6.0f : 0.0f;
    float room = fmax_sse(p.JumpBoostCap - out.y, 0.0f);
    out.y = fmin_sse(bonus + boost, room) + out.y;
  }

  float y = out.y;
  float floor;
  if (y > 0.0f && !requested) {
    float x0 = out.x, z0 = out.z;
    float hs = Len2(out);
    Vec3 d = Norm(out);
    float room = fmax_sse((1.0f + s.releaseHorzBonus) - hs, 0.0f);
    float k = fmax_sse(fmin_sse(d.y * trk.ReleaseBoostXZ, room), trk.ReleaseBoostAltMin - hs);
    Vec3 h = Norm({x0, 0.0f, z0});
    out.x = k * h.x + x0;
    y = y + k * h.y;
    out.y = y;
    out.z = z0 + k * h.z;
    if (autoRelease) {
      float f = 1.0f;
      if (!(angle >= trk.JumpBoostPitchLowMax))
        f = Ramp(angle, trk.JumpBoostPitchLowMin, trk.JumpBoostPitchLowMax);
      else if (angle > trk.JumpBoostPitchHighMin)
        f = 1.0f - Ramp(angle, trk.JumpBoostPitchHighMin, trk.JumpBoostPitchHighMax);
      float b = f * trk.JumpBoostXZ;
      if (w.jumpBoostPerk) b = b * *w.jumpBoostPerk;
      float x1 = out.x, z1 = out.z;
      Vec3 h2 = Norm({x1, 0.0f, z1});
      out.x = b * h2.x + x1;
      y = b * h2.y + out.y;
      out.y = y;
      out.z = z1 + b * h2.z;
      floor = p.VertFloorJump;
    } else {
      floor = p.VertFloorRelease;
    }
  } else {
    floor = autoRelease ? p.VertFloorJump : p.VertFloorRelease;
  }
  out.y = fmax_sse(floor, y);

  r.jumpGravity = w.heroGravity;
  const SwingReleaseGravityPoint &lo = trk.LowData, &mid = trk.MidData, &hi = trk.HighData;
  float g;
  if (angle >= mid.ExitAngle) {
    float a = Ramp(angle, mid.ExitAngle, hi.ExitAngle);
    float s1 = Ramp(speed, mid.SpeedSlow, mid.SpeedFast);
    float s2 = Ramp(speed, hi.SpeedSlow, hi.SpeedFast);
    float gl, gh;
    if (autoRelease) {
      gl = Lerp(mid.JumpGravitySlow, mid.JumpGravityFast, s1);
      gh = Lerp(hi.JumpGravitySlow, hi.JumpGravityFast, s2);
    } else {
      gl = Lerp(mid.ReleaseGravitySlow, mid.ReleaseGravityFast, s1);
      gh = Lerp(hi.ReleaseGravitySlow, hi.ReleaseGravityFast, s2);
    }
    g = (gh - gl) * a + gl;
  } else {
    float a = Ramp(angle, lo.ExitAngle, mid.ExitAngle);
    float sp = Ramp(speed, lo.SpeedSlow, lo.SpeedFast);
    float gl, gh;
    if (autoRelease) {
      gl = Lerp(lo.JumpGravitySlow, lo.JumpGravityFast, sp);
      gh = Lerp(mid.JumpGravitySlow, mid.JumpGravityFast, sp);
    } else {
      gl = Lerp(lo.ReleaseGravitySlow, lo.ReleaseGravityFast, sp);
      gh = Lerp(mid.ReleaseGravitySlow, mid.ReleaseGravityFast, sp);
    }
    g = (gh - gl) * a + gl;
  }
  r.gravity = g;

  const float eps = F(0x38d1b717);  // 0.0001
  const float none = F(0x7149f2ca);  // 1e30
  if (s.apexCap < none || s.apexCap > none) {  // vucomiss/je: equal or unordered means no cap
    float vy = out.y;
    float T = vy / g;
    float H = vy * T - (T * T) * (g * 0.5f);
    float py = w.position.y;
    if (py + H > s.apexCap) {
      float vy2 = vy * ((s.apexCap - py) / H);
      out.y = vy2;
      g = vy2 / T;
      r.gravity = g;
    }
  } else if (s.apexBonus > eps) {
    float t = Ramp(angle, 0.0f, 30.0f);
    float vy = out.y;
    float T = vy / g;
    float H = vy * T - (T * T) * (g * 0.5f);
    float vy2 = vy * ((t * s.apexBonus + H) / H);
    out.y = vy2;
    g = vy2 / T;
    r.gravity = g;
  }

  float b = fmin_sse(fmax_sse(fmax_sse(out.y / g, F(0x3dcccccd)) * 1.25f, F(0x3dcccccd)), 2.0f);
  float in = (belowFinal || !autoRelease) ? F(0x3eb33333) : fmin_sse(b, F(0x3faccccd));  // 0.35, 1.35
  s.releaseBlendIn = in;
  s.releaseBlendOut = fmax_sse(b, in + eps);
  return r;
}

}  // namespace msm2::state
