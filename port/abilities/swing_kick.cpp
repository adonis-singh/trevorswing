#include "msm2/abilities_swing_kick.h"

namespace msm2::swingkick {

namespace {
constexpr sf kTiny = __builtin_bit_cast(float, 0x26901d7du);  // 1e-15
}

Vec3 Integrate(TweakSync& s, float dt) {
  const sf vx = s.vel.x, vy = s.vel.y, vz = s.vel.z, t = dt;
  const XZ d = NormXZ_MaxZ0X(vx, vz);
  const sf speed = MoveTowards(float(LenXZ_MaxXZ(vx, vz)), s.targetSpeed, s.accel, dt);
  const sf sq = d.x * d.x + d.z * d.z;
  const sf k = speed / sqrt_ss(sq);
  const bool tiny = sq < kTiny;
  const sf nx = tiny ? speed : d.x * k;
  const sf nz = tiny ? sf(0.0f) : k * d.z;
  const sf ny = t * s.gravity + vy;
  const sf half = 0.5f;
  const Vec3 out{float((nx + vx) * half * t), float((ny + vy) * half * t), float((nz + vz) * half * t)};
  s.vel = {float(nx), float(ny), float(nz)};
  return out;
}

Vec3 WarpPos(const launch::MotionWarp& w, const Vec3& p, float t, float dt, Engine& e) {
  launch::WarpSample smp;
  if (!e.WarpSample(w, &smp, t)) return p;
  return launch::WarpTranslate(w, smp, p, float(sf(smp.Rate) * sf(dt)));
}

Vec3 CollisionAvoidance(TweakSync& s, float dt, const Vec3& disp, Engine& e) {
  const sf zero = 0.0f, one = 1.0f, r = 0.2f;
  const Vec3 hp = e.HeroPos();
  sf dx = s.dir.x, dz = s.dir.z;
  const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), zero));
  if (m > zero) {
    const sf inv = one / m;
    const sf z1 = inv * dz, x1 = dx * inv;
    const sf k = one / sqrt_ss(x1 * x1 + z1 * z1);
    dz = k * z1;
    dx = k * x1;
  }

  const MoverMotion mv = e.Mover();
  const sf inv = sf(mv.dt) > zero ? one / sf(mv.dt) : zero;
  const sf vz = inv * sf(mv.move.z), vy = sf(mv.move.y) * inv, vx = sf(mv.move.x) * inv;
  const sf nx = mv.normal.x, ny = mv.normal.y, nz = mv.normal.z;
  const sf dot = (nx * vx + ny * vy) + nz * vz;
  const sf pz = vz - dot * nz, py = vy - dot * ny, px = vx - dot * nx;
  const sf fwd = (px * dx + zero * py) + dz * pz;

  Vec3 out = disp;
  bool found = false;
  sf minT = FloatFromBits(0x7149f2ca), maxY = FloatFromBits(0xf149f2ca), prevD = zero, prevY = zero;
  for (int i = 0; i < 4; ++i) {
    sf d = 10000.0f, y = -10000.0f;
    Vec3 hit;
    if (e.SweepHit(s.sweeps[i], &hit)) {
      const sf rz = sf(hit.z) - sf(hp.z), rx = sf(hit.x) - sf(hp.x);
      d = fmax_sse((rx * dx + rz * dz) - sf(0.35f), zero);
      y = hit.y;
    }
    if (i != 0 && d > prevD + r) {
      found = true;
      const sf t = fwd > zero ? prevD / fwd : sf(FloatFromBits(0x7149f2ca));
      minT = fmin_sse(t, minT);
      maxY = fmax_sse(prevY, maxY);
    }
    prevD = d;
    prevY = y;
  }
  if (found) {
    const sf v = minT > zero ? (maxY - sf(hp.y)) / minT : sf(8.0f);
    out.y = float(fmin_sse(fmax_sse(v, sf(3.0f)), sf(8.0f)) * sf(dt) + sf(out.y));
  }

  const float eps = 0.0001f;
  if (!(fabs_bits(disp.x) > eps || fabs_bits(disp.y) > eps || fabs_bits(disp.z) > eps)) return out;
  const sf x = disp.x, z = disp.z;
  const sf mx = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf inv2 = one / mx;
  const sf z2 = inv2 * z, x2 = inv2 * x;
  const sf len = zero < mx ? mx * sqrt_ss(x2 * x2 + z2 * z2) : zero;
  const sf L = fmax_sse(len * r, sf(3.0f));
  const sf fz = r * dz + sf(hp.z);
  const sf fy = (sf(hp.y) + sf(0.7f)) + zero * r;
  const sf fx = dx * r + sf(hp.x);
  const sf ty = fy + zero * L, tx = dx * L + fx, tz = fz + L * dz;
  for (uint32_t j = 0; j < 4; ++j) {
    const sf off = sf(float(j)) * sf(0.4f);
    s.sweeps[j] = e.IssueSweep({float(fx), float(fy + off), float(fz)}, {float(tx), float(ty + off), float(tz)},
                               float(r));
  }
  return out;
}

void Phase1(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e) {
  const sf zero = 0.0f, one = 1.0f, half = 0.5f;
  *flag = true;
  const sf rt = s.rateTime, el = e.PhaseElapsed();
  sf f = zero;
  if (fabs_bits(rt) > sf(0.0001f)) f = Sat(el / rt);
  else if (el >= zero) f = zero < el ? one : half;
  e.SetAnimRate(float((sf(s.rate1) - sf(s.rate0)) * f + sf(s.rate0)));
  e.RootMotion(disp, dir);
  s.warp.Frame = BasisFromDirPos(e.HeroPos(), s.dir, {0.0f, 1.0f, 0.0f});
  s.warp.HasFrame = 1;
  if (!(sf(e.AnimTime()) >= sf(s.endTime))) {
    const Vec3 w = WarpPos(s.warp, s.target, s.endTime, dt, e);
    const Vec3 p = e.HeroPos();
    *disp = {float(sf(w.x) - sf(p.x)), float(sf(w.y) - sf(p.y)), float(sf(w.z) - sf(p.z))};
  }
  if (s.flags & 8) {
    const sf dx = s.dir.x, dy = s.dir.y, dz = s.dir.z;
    const sf py = disp->y;
    const sf dot = fmin_sse((py * dy + dx * sf(disp->x)) + dz * sf(disp->z), zero);
    const sf sq = (dx * dx + dy * dy) + dz * dz;
    const sf k = dot / sqrt_ss(sq);
    const bool tiny = sq < kTiny;
    const sf nx = tiny ? dot : dx * k, ny = tiny ? zero : dy * k, nz = tiny ? zero : dz * k;
    const sf yc = sf(s.start.y) - sf(e.HeroPos().y) > zero ? fmin_sse(py, zero) : fmax_sse(py, zero);
    const sf end = s.endTime, st = s.startTime, t = e.AnimTime();
    const sf span = end - st;
    sf fr = zero;
    if (fabs_bits(span) > sf(0.0001f)) fr = Sat((t - st) / span);
    else if (t >= st) fr = st < t ? one : half;
    const sf w = one - fr;
    disp->x = float(sf(disp->x) - w * nx);
    disp->y = float(sf(disp->y) - (yc + ny) * w);
    disp->z = float(sf(disp->z) - w * nz);
  }
  const Vec3 m = Integrate(s, dt);
  *disp = {float(sf(disp->x) + sf(m.x)), float(sf(m.y) + sf(disp->y)), float(sf(m.z) + sf(disp->z))};
  if (s.flags & 0x40) *disp = CollisionAvoidance(s, dt, *disp, e);
}

}  // namespace msm2::swingkick
