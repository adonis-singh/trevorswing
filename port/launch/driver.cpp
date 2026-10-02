// Point launch driver side: CheckTransitions 0x13a5ae0 exits, path block flags 0x13aa810, batch B 0x13a8b30
// with Update 0x13aa320, path clear 0x13a9b50 and vf+0xd0 0x13a8810, exit probe 0x13ab030, sounds 0x13aae70,
// fade 0x13abba0, OnExit 0x13a6ba0.
#include "msm2/launch_driver.h"

#include "msm2/launch_issue.h"

#include <cmath>
#include <cstring>

namespace msm2::launch {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

}  // namespace

void PathBlocked(ZipToPointLaunchLocal& d, ExitQueries& q) {
  bool found = false;
  if (q.PathResult(0)) {
    found = true;
    if (!(q.PathFrac0() >= 1e-4f)) d.Flags3a6 |= 0x80;
  }
  d.PathHandle[0] = 0xffff;
  if (q.PathResult(1)) found = true;
  d.PathHandle[1] = 0xffff;
  if (q.PathResult(2)) found = true;
  d.PathHandle[2] = 0xffff;
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xbf) | (!found || (d.Flags3a6 & 0x80) ? 0x40 : 0));
}

Exit CheckExits(ZipToPointLaunchLocal& d, ExitQueries& q) {
  const Vec3 zero{0.0f, 0.0f, 0.0f};
  if (q.ProcDone()) {
    if (!q.ProcE890()) return Exit::Stay;
    if (q.TmToTarget(q.ProcFfe0())) return Exit::Taken;
    return q.TmFall(zero) ? Exit::Taken : Exit::Stay;
  }
  const bool dodgeHit = q.DodgeResult();
  d.DodgeHandle = 0xffff;
  d.Flags3a6 = uint8_t((d.Flags3a6 & 0xdf) | (dodgeHit ? 0 : 0x20));
  PathBlocked(d, q);
  bool airExit = false;
  if (!q.ProcFlying()) airExit = q.ProcA0() > 0.1f && (d.Flags3a6 & 0x20) && !(d.Flags3a7 & 2);
  if (q.Window(0)) {
    const uint8_t bit = (d.Flags3a8 & 8) || q.Tm86e0() ? 8 : 0;
    d.Flags3a8 = uint8_t((d.Flags3a8 & 0xf7) | bit);
    airExit = false;
  }
  if ((d.Flags3a7 & 0x40) && q.Window(1) && q.PlantedAnim()) return Exit::Taken;
  if (!(d.Flags3a7 & 0x40) && q.Proc0fd0()) {
    if (q.Tm170(0.2f)) {
      d.Flags3a5 |= 4;
      return Exit::Taken;
    }
    if ((d.Flags3a8 & 8) && q.TmJump(1)) return Exit::Taken;
    if (q.TmLedgePerch((uint32_t(q.ProcFfc0()) << 5) + 3, d.TargetDist)) {
      d.Flags3a5 |= 1;
      return Exit::Taken;
    }
  }
  if (!(1.0f >= d.SlowTime) && q.TmFall(zero)) return Exit::Stay;
  if (airExit && q.TmJump(0)) return Exit::Taken;
  if (!(d.Flags3a6 & 0x40) || (d.TargetId != 0 && !q.TargetActive())) {
    q.TrackerFallMode0();
    if (q.TmFall(q.MoverVelocity())) return Exit::Taken;
  }
  if ((d.Flags3a7 & 0x40) || !q.Proc0500()) return Exit::Stay;
  const bool custom = q.CustomLive();
  if (!custom || !q.CustomActive()) {
    if (q.LandingLive() && q.LandingLedgePath() && q.ToLedge(d.Anim)) return Exit::Taken;
    if (!custom) return Exit::Launch;
  }
  if (!q.CustomHandspring()) return Exit::Launch;
  if (q.LandingLive() ? q.ToGround() : q.ToVault()) return Exit::Taken;
  return Exit::Launch;
}

namespace {

// Inline XZ normalize: m = max(max(|z|, 0), |x|); m > 0: v/m, then * 1/sqrt(x^2 + z^2); else unchanged.
void NormXZ(sf& x, sf& z) {
  const sf zero = 0.0f, one = 1.0f;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), zero), fabs_bits(x));
  if (!(m > zero)) return;
  const sf s = one / m, zs = s * z, xs = s * x;
  const sf r = one / sqrt_ss(xs * xs + zs * zs);
  z = r * zs, x = r * xs;
}

// Inline 3D normalize of b - a: m = max(|x|, max(|z|, |y|)); m > 0: v/m, then * 1/sqrt((x^2 + y^2) + z^2).
Vec3 DirTo(const Vec3& a, const Vec3& b) {
  const sf zero = 0.0f, one = 1.0f;
  sf x = sf(b.x) - a.x, y = sf(b.y) - a.y, z = sf(b.z) - a.z;
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  if (m > zero) {
    const sf s = one / m;
    z = z * s, y = y * s, x = s * x;
    const sf r = one / sqrt_ss((x * x + y * y) + z * z);
    z = z * r, y = y * r, x = x * r;
  }
  return {x.v, y.v, z.v};
}

}  // namespace

Vec3 AimOffset(const Vec3& d, const Vec3& s) {
  const sf zero = 0.0f, one = 1.0f;
  const sf x = d.x, z = d.z;
  const sf az = fabs_bits(z), ax = fabs_bits(x);
  const sf m = fmax_sse(az, ax);
  const sf zs = z * (one / m), xs = x * (one / m);
  const sf hl = zero < m ? sqrt_ss(zs * zs + xs * xs) * m : zero;
  if (!(hl > sf(F(0x3a83126f)))) return {0.0f, F(0x3f4ccccd), 0.0f};
  sf nx = x, nz = z;
  const sf m2 = fmax_sse(fmax_sse(az, zero), ax);
  if (m2 > zero) {
    const sf inv = one / m2;
    const sf zz = inv * z, xx = inv * x;
    const sf r = one / sqrt_ss(zz * zz + xx * xx);
    nx = r * xx, nz = r * zz;
  }
  const sf ox = -nx, oz = -nz;
  if (s.x == 0.0f && s.y == 0.0f && s.z == 0.0f) return {ox.v, F(0x3f4ccccd), oz.v};
  const sf a = s.x, sy = s.y, sz = s.z;
  const sf d1 = (sy * d.y + a * x) + sz * z;
  const sf k = fmax_sse((sf(F(0x3e4ccccd)) - fabs_bits(d1)) - fabs_bits(a * nx + sz * nz), zero);
  const sf sel = zero <= d1 ? k : -k;
  return {(a * sel + ox).v, (sy * sel + F(0x3f4ccccd)).v, (sz * sel + oz).v};
}

Vec3 WallAimOffset(const ZipToPointLaunchLocal& d, const Vec3& wall) {
  const Mat4& R = d.TargetWorld;
  const sf a = wall.x, b = wall.y, c = wall.z, h = 0.5f;
  return {(((b * R.r[1].x + a * R.r[0].x) + c * R.r[2].x) * h).v,
          (((a * R.r[0].y + b * R.r[1].y) + c * R.r[2].y) * h).v,
          (((a * R.r[0].z + b * R.r[1].z) + c * R.r[2].z) * h).v};
}

void PathClear(ZipToPointLaunchLocal& d, const Vec3& p, int i, BatchQueries& q, const Vec3* wall) {
  const sf zero = 0.0f, one = 1.0f;
  const Mat4 T = q.ProcTarget();
  const sf k = d.F334;
  const Vec3 tgt{(sf(T.r[3].x) - k * T.r[2].x).v, (sf(T.r[3].y) - k * T.r[2].y).v, (sf(T.r[3].z) - k * T.r[2].z).v};
  const Vec3 dv{tgt.x - p.x, tgt.y - p.y, tgt.z - p.z};
  const float dist = Len(dv);
  if (dist < 3.0f) return;
  const sf w = Sat((sf(d.Time) - F(0x3ecccccd)) * 2.5f);
  sf c = 0.5f;
  const sf s = sf(0.75f) - w * 0.5f;
  sf lift = (one - w) * F(0x3ecccccc);
  Vec3 side{0.0f, 0.0f, 0.0f};
  const ledge::CurveXform* x = q.TargetPath();
  if (x && (x->f5c >> 24) == 4 && (d.Flags3a6 & 4)) {
    const Vec3 tan = q.PathTangent(*x, q.PathClosestT(*x, tgt));
    sf a = (sf(tan.y) * x->m.r[1].z + sf(tan.x) * x->m.r[0].z) + sf(tan.z) * x->m.r[2].z;
    sf b = -((sf(tan.y) * x->m.r[1].x + sf(tan.x) * x->m.r[0].x) + sf(tan.z) * x->m.r[2].x);
    NormXZ(a, b);
    side = {a.v, 0.0f, b.v};
  }
  const Vec3 off = wall ? WallAimOffset(d, *wall) : AimOffset(dv, side);
  const Vec3 aim{tgt.x + off.x, tgt.y + off.y, tgt.z + off.z};
  Vec3 from{p.x, ((lift + p.y) + F(0x3f19999a)).v, p.z};
  const float h = Len2(dv);
  const sf deg = sf(Atan2(dv.y, h)) * F(0xc2652ee0);
  lift = Sat((deg - -5.0f) * F(0x3d23d70a)) * 0.25f + F(0x3dcccccd);
  if (!(deg >= zero)) {
    const sf u = Sat((deg - -45.0f) * F(0x3cea0ea1));
    const sf down = u * F(0x3e19999a) - F(0x3e19999a);
    lift = fmin_sse(-fmax_sse(sf(F(0x3e99999a)) - h, zero), down);
    c = sf(F(0x3f333333)) - u * F(0x3e4ccccc);
  }
  sf nx = sf(tgt.x) - from.x, nz = sf(tgt.z) - from.z;
  NormXZ(nx, nz);
  from = {(sf(from.x) + nx * lift).v, (zero + from.y).v, (sf(from.z) + nz * lift).v};
  const Vec3 sample = AimSample(from, aim, s.v, c.v);
  const Vec3 a = DirTo(from, sample), b = DirTo(from, aim);
  const sf wd = Sat((sf(dist) - 4.0f) * F(0x3e2aaaab));
  const sf cw = w * F(0x3f666666);
  const Vec3 dir = SlerpDir(a, b, (cw + (sf(0.75f) - cw) * (one - wd)).v);
  const sf L = fmin_sse(fmax_sse(sf(dist) - one, sf(F(0x3dcccccd))), sf(2.0f));
  const Vec3 to{(L * dir.x + from.x).v, (L * dir.y + from.y).v, (sf(from.z) + L * dir.z).v};
  d.PathHandle[i] = q.Sweep(from, to, F(0x3d4ccccd));
}

void Update(ZipToPointLaunchLocal& d, float dt, BatchQueries& q, const Vec3* wall) {
  for (auto& h : d.PathHandle) h = 0xffff;
  if (q.ProcFlying() || q.Window0() || int8_t(d.Flags3a7) < 0) return;
  const Vec3 tp = Pos(q.ProcTarget()), hp = Pos(q.Hero());
  const Vec3 to{tp.x - hp.x, tp.y - hp.y, tp.z - hp.z};
  const float len = Len(to);
  if (len < 3.0f) return;
  const float step = fmin_sse(Len(q.MoverVelocity()) * dt, len * F(0x3effdf40));
  const Vec3 s = SetLen(to, step);
  Vec3 p = hp;
  for (int i = 0; i < 3; i++) {
    PathClear(d, p, i, q, wall);
    p = {p.x + s.x, p.y + s.y, p.z + s.z};
    if (Len({p.x - tp.x, p.y - tp.y, p.z - tp.z}) < 3.0f) break;
  }
}

void BatchB(ZipToPointLaunchLocal& d, float dt, BatchQueries& q) {
  const uint8_t state = d.base[0x25];
  if ((state & 2) || !(state & 1)) return;
  float scale;
  std::memcpy(&scale, d.base + 0x18, 4);
  const float dts = dt * scale;
  const Vec3 hp = Pos(q.Hero());
  d.DodgeHandle = q.DodgeSphere({hp.x, hp.y + 1.0f, hp.z}, F(0x3f733333));
  Update(d, dts, q, nullptr);
  q.EntityMatrices(d);
  if (d.Flags3a7 & 0x10) return;
  const float range = fmax_sse(Dist(Pos(q.Hero()), Pos(q.ProcTarget())) + 12.0f, 16.0f);
  const bool start = !(d.Flags3a7 & 8);
  q.DepthOfField(start, range);
  if (start) d.Flags3a7 |= 8;
}

void ExitProbe(ZipToPointLaunchLocal& d, ProbeQueries& q) {
  const Vec3 P = Pos(q.ProcTarget());
  const float big = F(0x7149f2ca);
  d.LedgeHeight = big;
  d.F1ac = big;
  for (auto& x : d.PathDist) x = big;
  d.WallDist = big;
  if (d.F1b0) {
    Vec3 hit;
    if (q.HitPos(d.UpHandle, &hit)) d.F1ac = hit.y - P.y;
    d.UpHandle = 0xffff;
    for (int i = 0; i < 8; i++) {
      if (!(d.F1ac >= d.ProbeHeight[i])) break;
      const bool got = q.HitPos(d.ProbeHandle[i], &hit);
      d.ProbeHandle[i] = 0xffff;
      if (!got) {
        if (d.LedgeHeight == 0.0f) d.LedgeHeight = d.ProbeHeight[i];
        break;
      }
      const float dist = Len2({hit.x - P.x, 0.0f, hit.z - P.z});
      d.PathDist[i] = dist;
      d.WallDist = fmin_sse(d.WallDist, dist);
      d.LedgeHeight = 0.0f;
    }
  }
  d.UpHandle = q.Sweep({P.x, 1.0f + P.y, P.z}, {P.x, P.y + 21.0f, P.z}, F(0x3e99999a));
  for (int i = 0; i < 8; i++) {
    const float h = float(i) + 2.0f;
    const Vec3 from{P.x, h + P.y, P.z};
    const Vec3 to{16.0f * d.ExitDir.x + P.x, 16.0f * d.ExitDir.y + from.y, 16.0f * d.ExitDir.z + P.z};
    d.ProbeHandle[i] = q.Sweep(from, to, 0.25f);
    d.ProbeHeight[i] = h;
  }
  d.F1b0 = 1;
}

void UpdateSounds(ZipToPointLaunchLocal& d, DriverFx& fx) {
  if (!(d.F3a4 & 1) && std::islessgreater(d.PressTimer, F(0x7149f2ca))) {
    fx.Sound(0x44b4f26f);
    d.F3a4 |= 1;
  }
  if (!(d.F3a4 & 2) && 12.0f > d.TargetDistXZ) {
    fx.SoundParam(0x656c004b, d.F3a4 & 1);
    d.F3a4 |= 2;
  }
  if (int8_t(d.Flags3a8) < 0 && !fx.ProcFlying()) {
    fx.Sound(0x568f249b);
    d.Flags3a8 &= 0x7f;
  }
}

void UpdateFade(ZipToPointLaunchLocal& d, float dt, DriverFx& fx) {
  const float t = dt + __builtin_bit_cast(float, d.F37c[1]);
  d.F37c[1] = __builtin_bit_cast(uint32_t, t);
  fx.Fade(d.F37c[0], Sat(t * F(0x3fe8ba2e)) * 0.75f + 0.25f);
}

void OnExit(ZipToPointLaunchLocal& d, uint64_t next, ExitFx& fx) {
  fx.BaseExit();
  fx.EndDepthOfField();
  if (fx.CameraManager()) {
    fx.ResetCameraManager(d.F37c[0]);
    if (fx.CameraMode() == 8 && (d.Flags3a5 & 1)) fx.TrackerPerch();
    fx.CameraF7bfc0();
    if (d.Flags3a8 & 4) fx.CameraF7e040();
    if (d.Flags3a5 & 4) fx.CameraSet80();
    if ((d.Flags3a7 & 1) && next && next != 0x140000000ull + 0xb253ca0) {
      if (fx.CameraTarget(0) == d.F1bc) {
        fx.ReleaseCameraTarget(0);
      } else if (fx.CameraTarget(1) == d.F1bc) {
        fx.ReleaseCameraTarget(1);
      } else {
        fx.DestroyEntity(d.F1bc);
        d.F1bc = 0;
      }
      d.Flags3a7 &= 0xfe;
    }
  }
  if (d.Flags3a7 & 4) fx.HeroF144c5b0();
  fx.Obj60();
  fx.ObjA0();
  fx.ResetTracker();
  if (d.Flags3a7 & 0x20) fx.Sound(0x2649effe);
  if (d.Flags3a5 & 1) {
    fx.Sound(0x1a4205b4);
    return;
  }
  if (!(d.Flags3a5 & 2)) return;
  fx.TrackerLaunch(d.Stick, d.Power);
  fx.PerchLockDelay(fmin_sse(d.RiseTime * F(0x3ecccccd), 0.25f));
  if (std::islessgreater(d.PressTimer, F(0x7149f2ca))) fx.ConsumeJump();
  if (fx.LaunchSound(d.BoostFx)) fx.Focus(0.25f);
  if ((d.Flags3aa & 2)) {
    if (const uint8_t* cfg = fx.TraversalConfig()) {
      auto at = [cfg](int off) { return *reinterpret_cast<const float*>(cfg + off); };
      const float t = Ramp(d.Power, at(0x1f58), at(0x1f5c));
      const float a = (at(0x1f64) - at(0x1f60)) * t + at(0x1f60);
      if (a > F(0x38d1b717)) fx.RumbleA(a);
      fx.RumbleB(-((at(0x1f6c) - at(0x1f68)) * t + at(0x1f68)));
    }
  }
  if (d.BoostFx == 0) return;
  if (const uint8_t* cfg = fx.PointLaunchConfig()) {
    uint64_t shake, alt;
    std::memcpy(&shake, cfg + 0xd4, 8);
    if (d.BoostFx == 2) {
      std::memcpy(&alt, cfg + 0xec, 8);
      if (int32_t(alt >> 32) < 0) shake = alt;
    }
    fx.CameraShake(shake);
  }
}

}  // namespace msm2::launch
