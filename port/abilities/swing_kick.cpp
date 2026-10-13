#include "msm2/abilities_swing_kick.h"

#include <cstring>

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

void UpdateTarget(TweakSync& s, Engine& e) {
  const sf zero = 0.0f, one = 1.0f;
  const int8_t phase = int8_t(s.phase);
  if (s.mode == 0) {
    const Vec4 t = e.RootLocator().r[3];
    s.target = {t.x, t.y, t.z};
    return;
  }
  const sf hx = s.heading.x, hy = s.heading.y, hz = s.heading.z;
  if (s.mode == 2) {
    const sf end = fmax_sse(sf(e.AnimTime()), sf(s.endTime));
    const Vec3 a = e.AnimRootDelta(e.AnimTime(), float(end));
    const Vec3 b = e.RootPoseT();
    const sf bx = b.x, bz = b.z, ax = a.x, az = a.z;
    const sf mb = fmax_sse(fabs_bits(bx), fabs_bits(bz));
    const sf ib = one / mb;
    const sf bz1 = ib * bz, bx1 = ib * bx;
    const sf ma = fmax_sse(fabs_bits(ax), fabs_bits(az));
    const sf ia = one / ma;
    const sf az1 = ia * az, ax1 = ia * ax;
    const sf la = zero < ma ? sqrt_ss(az1 * az1 + ax1 * ax1) * ma : zero;
    const sf lb = zero < mb ? sqrt_ss(bz1 * bz1 + bx1 * bx1) * mb : zero;
    const sf len = la + lb;
    const sf sq = (hx * hx + hy * hy) + hz * hz;
    const sf y = sf(a.y) + sf(b.y);
    const sf k = len / sqrt_ss(sq);
    const Vec3 p = e.HeroPos();
    const bool tiny = sq < kTiny;
    const sf z = tiny ? zero : hz * k, x = tiny ? len : hx * k;
    const sf sc = s.scale;
    s.target = {float(x * sc + sf(p.x)), float(y + sf(p.y)), float(z * sc + sf(p.z))};
    return;
  }
  if (s.mode != 1) return;
  const sf t = e.AnimTime();
  if (phase < 1) {
    const Vec3 b = e.AnimRootDelta(float(t), s.endTime);
    const sf bx = b.x, bz = b.z;
    const sf m = fmax_sse(fabs_bits(bx), fabs_bits(bz));
    const sf i = one / m;
    const sf z1 = i * bz, x1 = i * bx;
    const sf len = zero < m ? sqrt_ss(z1 * z1 + x1 * x1) * m : zero;
    const sf sq = (hx * hx + hy * hy) + hz * hz;
    const sf k = len / sqrt_ss(sq);
    const bool tiny = sq < kTiny;
    const sf vx = tiny ? len : hx * k, vz = tiny ? zero : hz * k, vy = b.y;
    const sf rem = fmax_sse(sf(s.endTime) - sf(e.AnimTime()), zero);
    Vec3 vel{0.0f, 0.0f, 0.0f};
    if (rem > sf(0.0001f)) {
      const sf inv = one / rem;
      vel = {float(inv * vx), float(inv * vy), float(inv * vz)};
    }
    const Vec3 hp = e.HeroPos();
    e.Trajectory(s, {hp.x, float(sf(0.3f) + sf(hp.y)), hp.z}, vel);
    s.flags2 |= 8;
    if (s.probeHit) {
      s.target = s.probePos;
      return;
    }
  } else if (s.probeHit) {
    return;
  }
  Vec3 mt;
  if (e.MoverTarget(&mt)) s.target = mt;
}

namespace {

// 0x125a920
void ApproachPoint(TweakSync& s) {
  const sf zero = 0.0f, one = 1.0f;
  const sf ox = s.offset.x, oy = s.offset.y, oz = s.offset.z;
  const sf m = fmax_sse(fabs_bits(ox), fabs_bits(oz));
  const sf i = one / m;
  const sf z1 = oz * i, x1 = ox * i;
  const sf len = zero < m ? sqrt_ss(z1 * z1 + x1 * x1) * m : zero;
  s.approach = {float(sf(s.start.x) - len * sf(s.dir.x)), float(sf(s.start.y) - (len * sf(s.dir.y) + oy)),
                float(sf(s.start.z) - len * sf(s.dir.z))};
}

}  // namespace

void Phase0(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e) {
  const sf zero = 0.0f;
  ApproachPoint(s);
  *flag = true;
  *disp = Integrate(s, dt);
  if (s.f594 == 1) {
    const Vec3 hp = e.HeroPos();
    const Vec3 d{float(sf(s.approach.x) - sf(hp.x)), float(sf(s.approach.y) - sf(hp.y)),
                 float(sf(s.approach.z) - sf(hp.z))};
    const sf old = s.f59c;
    const sf rate = fmin_sse(sf(dt) * sf(s.f598) + old, sf(s.f5a0));
    const Vec3 m = MoveTowardsV({0.0f, 0.0f, 0.0f}, d, float((old + rate) * sf(0.5f)), dt);
    s.f59c = float(rate);
    *disp = {float(sf(m.x) + sf(disp->x)), float(sf(m.y) + sf(disp->y)), float(sf(m.z) + sf(disp->z))};
  } else if (s.f594 == 0) {
    const Mat4 b = BasisFromDirPos(e.HeroPos(), s.dir, {0.0f, 1.0f, 0.0f});
    const Vec3 t = e.RootPoseT();
    const sf tx = t.x, ty = t.y, tz = t.z;
    disp->x = float((sf(b.r[2].x) * tz + tx * sf(b.r[0].x)) + (ty * sf(b.r[1].x) + sf(disp->x)));
    disp->y = float((sf(b.r[2].y) * tz + tx * sf(b.r[0].y)) + (ty * sf(b.r[1].y) + sf(disp->y)));
    disp->z = float((sf(b.r[2].z) * tz + tx * sf(b.r[0].z)) + (ty * sf(b.r[1].z) + sf(disp->z)));
  }
  Vec3 fwd = s.heading;
  if (e.HasTargetObject()) {
    const Vec4 f = e.RootLocator().r[2];
    fwd = {f.x, f.y, f.z};
  }
  const Vec3 hf = e.HeroForward();
  TurnRequest q{};
  q.dir = fwd;
  q.f0c = 100000.0f;
  q.f10 = 0.0f;
  q.time = s.startTime;
  q.ahead = (sf(fwd.y) * sf(hf.y) + sf(fwd.x) * sf(hf.x)) + sf(fwd.z) * sf(hf.z) > zero;
  q.f19 = 1;
  q.f1a = 1;
  *flag = e.AnimTurn(q, dir);
  if (s.flags & 0x40) *disp = CollisionAvoidance(s, dt, *disp, e);
}

Mat4 KickFrame(TweakSync& s, Engine& e) {
  const sf zero = 0.0f, one = 1.0f;
  Vec3 lp;
  if (e.KickLocator(&lp)) s.locator = lp;
  Vec3 fwd, pos;
  if (e.HasTargetObject()) {
    const Vec3 hp = e.HeroPos();
    const Vec3 tp = e.TargetObjectPos();
    const sf dz = sf(tp.z) - sf(hp.z), dx = sf(tp.x) - sf(hp.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
    if (m > zero) {
      const sf i = one / m;
      const sf x1 = dx * i, z1 = dz * i;
      const sf k = one / sqrt_ss(x1 * x1 + z1 * z1);
      fwd = {float(x1 * k), 0.0f, float(k * z1)};
    } else {
      fwd = e.HeroForward();
    }
    if ((s.flags2 & 1) && e.TargetSpaceEntry()) {
      const sf reach = LenXZ_MaxXZ(s.locator.x, s.locator.z);
      Vec3 d;
      if (e.TargetSpace(float(reach), 0.7f, &d) || e.TargetSpace(1.0f, 0.42f, &d) || e.TargetSpace(0.8f, -1.0f, &d))
        fwd = {-d.x, -d.y, -d.z};
    }
    pos = e.TargetObjectPos();
  } else {
    fwd = s.heading;
    const sf len = LenXZ_MaxXZ(s.locator.x, s.locator.z);
    const sf y = s.locator.y;
    const Mat3 b = BasisFromDir(s.heading, {0.0f, 1.0f, 0.0f});
    pos = {float((y * sf(b.r[1].x) + len * sf(b.r[2].x)) + sf(s.target.x)),
           float((y * sf(b.r[1].y) + len * sf(b.r[2].y)) + sf(s.target.y)),
           float((y * sf(b.r[1].z) + len * sf(b.r[2].z)) + sf(s.target.z))};
  }
  return BasisFromDirPos(pos, {-fwd.x, -fwd.y, -fwd.z}, {0.0f, 1.0f, 0.0f});
}

void AlignFrame(TweakSync& s, bool flip, Engine& e) {
  if (int8_t(s.f455) < 0 && (s.flags & 2)) return;
  s.flags |= 2;
  Mat4 m = KickFrame(s, e);
  s.start = {m.r[3].x, m.r[3].y, m.r[3].z};
  if (flip)
    s.dir = {-m.r[2].x, -m.r[2].y, -m.r[2].z};
  else
    m = BasisFromDirPos(s.start, {-s.dir.x, -s.dir.y, -s.dir.z}, {m.r[1].x, m.r[1].y, m.r[1].z});
  e.SetRootFrame(m);
}

void WarpSetup(TweakSync& s, Engine& e) {
  const sf zero = 0.0f, one = 1.0f, eps = FloatFromBits(0x38d1b717), window = FloatFromBits(0x3d872b02);
  AlignFrame(s, true, e);
  UpdateTarget(s, e);
  const Vec3 hp = e.HeroPos();
  const sf dist = Len({float(sf(s.target.x) - sf(hp.x)), float(sf(s.target.y) - sf(hp.y)),
                       float(sf(s.target.z) - sf(hp.z))});
  e.InitWarp(s.warp);
  s.warp.Window[0] = float(fmax_sse(sf(s.startTime), zero));
  s.warp.Window[1] = float(fmax_sse(sf(s.endTime), zero));
  s.warp.KeepSign = 0;
  s.dist = float(dist);
  s.rate0 = 1.0f;
  s.rate1 = 1.0f;
  const bool flag11 = e.MoveFlag11();
  const RateBand* bands = nullptr;
  uint32_t count = 0;
  if (!(flag11 && s.mode == 2)) bands = e.RateBands(&count);
  for (float& a : s.warp.AxisMin) a = 10000.0f;
  const RateBand* band = nullptr;
  for (uint32_t i = 0; i < count; ++i) {
    const RateBand& b = bands[i];
    if (!(dist >= sf(b.minDist))) {
      if (!band || dist > sf(b.maxDist)) band = &b;
    } else if (dist > sf(b.maxDist)) {
      band = &b;
    } else {
      band = &b;
      break;
    }
  }
  const sf span = fmax_sse(sf(s.endTime) - sf(s.startTime), zero);
  sf avg = one;
  if (band && !e.RateLocked()) {
    e.AnimTime();
    const Vec3 travel = e.AnimRootDelta(s.startTime, s.endTime);
    const Vec3 first = e.AnimRootDelta(s.startTime, float(sf(s.startTime) + window));
    e.AnimRootDelta(float(sf(s.endTime) - window), s.endTime);
    const sf l1 = Len(travel);
    const sf k = Ramp(float(dist), band->minDist, band->maxDist);
    const sf ratio = l1 > eps ? dist / l1 : one;
    const Vec3 v = e.MoverVelocity();
    const sf along = (sf(s.dir.x) * sf(v.x) + sf(s.dir.y) * sf(v.y)) + sf(s.dir.z) * sf(v.z);
    const Vec3 p = along > zero ? Vec3{float(along * sf(s.dir.x)), float(along * sf(s.dir.y)), float(along * sf(s.dir.z))}
                                : Vec3{0.0f, 0.0f, 0.0f};
    const sf v0 = sf(Len(first)) * sf(FloatFromBits(0x41726c9b)) * ratio;
    const sf time = (sf(band->maxTime) - sf(band->minTime)) * k + sf(band->minTime);
    const sf need = span / time;
    const sf speed = v0 > eps ? sf(Len(p)) / v0 : one;
    sf cap = band->maxRate;
    if (!band->fixedRate) cap = fmin_sse(cap, need);
    const sf r0 = fmax_sse(cap, speed);
    const sf r1 = fmax_sse((need + need) - r0, zero);
    avg = (r1 + r0) * sf(0.5f);
    s.rate0 = float(r0);
    s.rate1 = float(r1);
    s.rateTime = float(time);
    e.SetAnimRate(float(r0));
  }
  sf accel = zero;
  if (s.flags2 & 2) {
    const Vec3 v = e.MoverVelocity();
    s.vel = {v.x, 0.0f, v.z};
    const sf t = span / avg;
    s.targetSpeed = 0.0f;
    const sf x = s.vel.x, z = s.vel.z;
    const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
    const sf i = one / m;
    const sf x1 = x * i, z1 = z * i;
    if (t > zero) accel = fabs_bits(zero < m ? sqrt_ss(x1 * x1 + z1 * z1) * m : zero) / t;
  } else {
    s.vel = {0.0f, 0.0f, 0.0f};
    s.targetSpeed = 0.0f;
  }
  s.accel = float(accel);
  s.gravity = 0.0f;
  e.ReleaseRateWindow();
  if (s.flags & 0x20) {
    e.DeliverDamage();
    s.flags &= ~0x20;
  }
  e.SetPhase(s, 1);
}

void WindupSetup(TweakSync& s, Engine& e) {
  const sf zero = 0.0f, one = 1.0f;
  AlignFrame(s, true, e);
  ApproachPoint(s);
  UpdateTarget(s, e);
  const bool flag11 = e.MoveFlag11();
  s.vel = e.MoverVelocity();
  const sf speed = LenXZ_MaxXZ(s.vel.x, s.vel.z);
  s.targetSpeed = 0.0f;
  if (flag11) {
    s.targetSpeed = float(speed * sf(0.75f));
    if (e.AnimTag(0x7e41973b) == 0xbe49abbe) {
      s.f594 = 0;
      const sf k = e.WindupDamp();
      s.vel = {float(k * sf(s.vel.x)), float(k * sf(s.vel.y)), float(k * sf(s.vel.z))};
    } else {
      s.f594 = s.mode != 2;
    }
    s.f59c = 2.0f;
    s.f598 = 15.0f;
    s.f5a0 = 10.0f;
    const Vec3 hp = e.HeroPos();
    const sf dz = sf(s.approach.z) - sf(hp.z), dx = sf(s.approach.x) - sf(hp.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
    sf nx = zero, nz = zero;
    if (m > zero) {
      const sf i = one / m;
      const sf x1 = i * dx, z1 = i * dz;
      const sf k = one / sqrt_ss(z1 * z1 + x1 * x1);
      nx = k * x1;
      nz = k * z1;
    }
    const sf toward = nz * sf(s.vel.z) + nx * sf(s.vel.x);
    if (toward > zero) s.f59c = float(fmax_sse(sf(2.0f) - toward, zero));
  }
  s.gravity = 0.0f;
  s.vel.y = 0.0f;
  const sf start = s.startTime;
  s.accel = start > zero ? float(fabs_bits(speed - sf(s.targetSpeed)) / start) : 0.0f;
  e.SetPhase(s, 0);
}

void MeleeBaseBegin(TweakSync& s, Engine& e) {
  const bool actor = e.HasTargetObject();
  if (e.MeleeStart(s.move, uint32_t(s.f456 & 2) * 2) && (s.f454 & 4)) e.DodgeStart(s.object, s.heading);
  if (s.f454 & 8) {
    sf d = 0.0f;
    if (actor) {
      const sf zero = 0.0f, one = 1.0f;
      const Vec3 p = e.LocationPos(s.location);
      const Vec3 h = e.HeroPos();
      const sf dx = sf(p.x) - sf(h.x), dy = sf(p.y) - sf(h.y), dz = sf(p.z) - sf(h.z);
      const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
      const sf i = one / m;
      const sf x1 = i * dx, y1 = i * dy, z1 = i * dz;
      const sf sq = (y1 * y1 + x1 * x1) + z1 * z1;
      d = zero < m ? sqrt_ss(sq) * m : zero;
    }
    e.SetTargetDistance(float(d));
  }
  if (actor) e.CombatTarget();
}

void Begin(TweakSync& s, Engine& e) {
  MeleeBaseBegin(s, e);
  if (s.mode == 0) {
    const Vec4 t = e.RootLocator().r[3];
    s.target = {t.x, t.y, t.z};
  } else if (s.mode == 1 || s.mode == 2) {
    const float now = e.AnimTime();
    const Vec3 r = e.AnimRootDelta(now, s.endTime);
    const Vec3 h = SetLen(s.heading, float(LenXZ_MaxXZ(r.x, r.z)));
    const Vec3 hp = e.HeroPos();
    s.target = {float(sf(h.x) * sf(s.scale) + sf(hp.x)), float(sf(r.y) + sf(hp.y)),
                float(sf(h.z) * sf(s.scale) + sf(hp.z))};
  }
  if (sf(0.0f) >= sf(s.startTime))
    WarpSetup(s, e);
  else
    WindupSetup(s, e);
  if (s.hunter == 1) {
    if (e.HasTargetObject())
      e.HuntTarget(s.object);
    else
      e.HuntPoint(s.start);
  }
}

void Phase2(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e) {
  const sf zero = 0.0f, one = 1.0f;
  *flag = true;
  // One lookup: the f56c 2 ground branch below reuses the component pointer of this one.
  const bool held = e.RateWindowHeld();
  if (!held) {
    const float cur = e.AnimRate();
    e.SetAnimRate((s.flags & 0x10) ? 1.0f : MoveTowards(cur, 1.0f, 8.0f, dt));
  }
  e.RootMotion(disp, dir);
  disp->x = float(sf(disp->x) * sf(s.scale));
  disp->z = float(sf(s.scale) * sf(disp->z));
  if ((s.flags2 & 4) && e.HasTargetObject()) {
    const Vec3 hp = e.HeroPos();
    const Vec3 tp = e.TargetObjectPos();
    sf dz = sf(tp.z) - sf(hp.z), dx = sf(tp.x) - sf(hp.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
    sf dist = zero;
    if (m > zero) {
      const sf i = one / m;
      const sf z1 = dz * i, x1 = dx * i;
      const sf l = sqrt_ss(z1 * z1 + x1 * x1);
      const sf k = one / l;
      dx = x1 * k;
      dz = z1 * k;
      dist = l * m;
    }
    const sf x = disp->x, y = disp->y, z = disp->z;
    const sf ahead = (y * zero + x * dx) + z * dz;
    const sf room = dist - fmin_sse(dist, sf(0.5f));
    if (ahead > room) {
      const sf over = ahead - room;
      *disp = {float(x - dx * over), float(y - zero * over), float(z - dz * over)};
    }
  }
  if (s.f56c == 2 && !(zero > sf(e.Mover().f6dc))) {
    if (!held) e.SetAnimRate(1.0f);
  } else if (s.object == 0) {
    float dy = 0.0f;
    if (e.VerticalOffset(&dy)) disp->y = float(sf(dy) + sf(disp->y));
    Vec3 c;
    if (e.CeilingCushion(dt, *disp, &c)) *disp = c;
  }
  const sf rate = e.AnimRate();
  // vucomiss + jne: a NaN rate counts as 1.
  if (!(rate < one) && !(rate > one)) e.HoldRateWindow();
  if (s.flags & 0x40) *disp = CollisionAvoidance(s, dt, *disp, e);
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

namespace {

void MeleeEnd(TweakSync& s, Engine& e) {
  e.MeleeEnd();
  if (s.flags & 1) {
    s.flags &= 0xfe;
    e.MeleeFlagEnd();
  }
}

float VyLimit(sf lim, float vy) { return float(fmin_sse(fmax_sse(-lim, sf(vy)), lim)); }

}  // namespace

void EndWarp(TweakSync& s, Engine& e) {
  MeleeEnd(s, e);
  e.StateExit();
  e.ClearMoverFlags(0xffffff5f);
  s.f454 &= 0xdf;
  s.flags &= 0xbf;
  const sf t1 = e.AnimTime();
  const sf t0 = e.AnimTime();
  const Vec3 r = e.AnimRootDelta(float(t0 - sf(FloatFromBits(0x3d872b02))), float(t1));
  const sf lim = fabs_bits(sf(r.y) * sf(FloatFromBits(0x41726c9b)));
  e.SetMoverVyLimit(VyLimit(lim, e.MeleeVelocity(FloatFromBits(0x3d872b02)).y));
  e.ResetRootState(true);
  e.SetPhase(s, 2);
}

void EndWarpAir(TweakSync& s, Engine& e) {
  if (!(sf(0.0f) > sf(e.Mover().f6dc))) {
    s.f56c = 2;
    EndWarp(s, e);
    return;
  }
  MeleeEnd(s, e);
  e.StateExit();
  s.flags &= 0xbf;
  const sf t1 = sf(e.AnimTime()) + sf(FloatFromBits(0x3d072b02));
  const sf t0 = e.AnimTime();
  const Vec3 r = e.AnimRootDelta(float(t0), float(t1));
  const sf lim = fabs_bits(sf(r.y) * sf(FloatFromBits(0x41f26c9b)));
  e.SetMoverVyLimit(VyLimit(lim, e.MoverVelocity().y));
  e.AirClip();
  e.SetPhase(s, 4);
}

void Step(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e) {
  // vcomiss + jb: an unordered time does not advance the phase.
  if (int8_t(s.phase) == 0) {
    if (sf(e.AnimTime()) >= sf(s.startTime)) WarpSetup(s, e);
  } else if (int8_t(s.phase) == 1) {
    if (s.flags & 4) {
      if (s.f56c == 2) {
        EndWarp(s, e);
      } else if (s.f56c == 4) {
        EndWarpAir(s, e);
      } else {
        e.MeleeEnd();
        if (s.object == 0) e.VerticalRelease();
        e.ResetRootState(false);
        if (s.flags & 1) {
          s.flags &= 0xfe;
          e.MeleeFlagEnd();
        }
        e.SetPhase(s, 3);
      }
    }
    if (!(s.flags & 4) && sf(e.AnimTime()) >= sf(s.endTime)) s.flags |= 4;
  }
  switch (int8_t(s.phase)) {
    case 0:
      UpdateTarget(s, e);
      Phase0(s, disp, dir, flag, dt, e);
      break;
    case 1:
      UpdateTarget(s, e);
      Phase1(s, disp, dir, flag, dt, e);
      break;
    case 4:
      if (!(sf(0.0f) > sf(e.Mover().f6dc))) {
        e.ClearMoverFlags(0xfff7ff5f);
        s.f454 &= 0xdf;
        e.LandClip();
        e.SetPhase(s, 2);
      }
      [[fallthrough]];
    case 2:
    case 3:
      Phase2(s, disp, dir, flag, dt, e);
      break;
  }
}

void Exit(TweakSync& s, Engine& e) {
  e.BaseExit();
  e.ExitAnim();
  e.MeleeEnd();
  e.ReleaseCushion();
  if (s.flags & 1) {
    s.flags &= 0xfe;
    e.MeleeFlagEnd();
  }
  e.ExitChannel(7, 0);
  e.ExitChannel(7, 1);
  e.AttackEnd();
  e.HuntReset();
  e.ExitNotify(s.exitId);
  e.ClearTargetingFlag();
  e.VerticalReset();
  e.ReleaseRootComp(s.rootComp);
  s.rootComp = 0;
}

// 0x125af80
void WebPoint(TweakSync& s, Engine& e) {
  if (!e.WebLineManager()) return;
  if (s.hunter == 0) {
    const sf zero = 0.0f, one = 1.0f;
    const Vec4 j = e.RootJoint().r[3];
    const Vec3 a = e.HeroPos();
    const sf tz = s.target.z, tx = s.target.x;
    const sf dz = tz - sf(a.z), dx = tx - sf(a.x);
    const sf md = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
    sf fx = s.heading.x, fy = s.heading.y, fz = s.heading.z;
    if (md > zero) {
      const sf inv = one / md;
      const sf sx = dx * inv, sz = dz * inv;
      const sf k = one / sqrt_ss(sz * sz + sx * sx);
      fx = k * sx;
      fz = k * sz;
      fy = zero;
    }
    const sf lx = j.x, lz = j.z;
    const sf ml = fmax_sse(fabs_bits(lx), fabs_bits(lz));
    const sf il = one / ml;
    const sf zl = lz * il, xl = il * lx;
    const sf r = sqrt_ss(zl * zl + xl * xl) * ml;
    const sf len = zero < ml ? r : zero;
    const sf sq = (fy * fy + fx * fx) + fz * fz;
    const sf k = len / sqrt_ss(sq);
    const bool tiny = sq < kTiny;
    const sf y = tiny ? zero : fy * k, z = tiny ? zero : fz * k, x = tiny ? len : fx * k;
    s.webPoint = {float(x + tx), float(y + sf(s.target.y)), float(z + tz)};
    if (!e.HasTargetObject()) e.WebLineSetPoint(s.webPoint, -1);
    return;
  }
  if (s.hunter != 1) return;
  Vec3 r;
  if (e.HuntResult(&r)) {
    s.webPoint = r;
    s.hunter = 2;
    e.HuntReset();
  } else {
    if (!e.HasTargetObject()) e.HuntPoint(s.start);
    s.webPoint = {s.start.x, float(sf(s.start.y) + sf(50.0f)), s.start.z};
  }
  e.WebLineSetPoint(s.webPoint, -1);
}


// ---- the kick's start from its move -------------------------------------------------------------------------

namespace {

template <class T>
void Put(TweakSync& s, size_t off, T v) {
  std::memcpy(reinterpret_cast<uint8_t*>(&s) + off, &v, sizeof v);
}

// HeroStateMeleeBase vf10 0x1247060.
void BaseReset(TweakSync& s, EnterEngine& e) {
  e.InitProcessor();
  state::TransitionWindowInit(s.window, FloatFromBits(0x7149f2ca));
  Vec3 row2;
  float scale;
  if (e.HeroEntity(&row2, &scale)) {
    sf k = 0.0f;
    if (sf(scale) > sf(0.0f)) k = sf(1.0f) / sf(scale);
    s.heading = {float(k * sf(row2.x)), float(k * sf(row2.y)), float(k * sf(row2.z))};
  } else {
    s.heading = {0.0f, 0.0f, 1.0f};
  }
  s.f456 &= 0xf8;
  s.window438 = -1.0f;
  s.animClass = 0;
  s.f154 = 0;
  s.subLocation = 0;
  s.stance = 0;
  s.window43c = s.window434 = s.window440 = s.window444 = s.window448 = s.window430 = s.rateCap = s.f450 = -1.0f;
  s.f454 = 0x08;
  s.f455 = 0x0a;
  ProbeReset(s);
}

// HeroStateMeleeBase vf21 0x1247760.
void BaseVf21(TweakSync& s, EnterEngine& e) {
  const state::WamMove& m = e.Move();
  s.animClass = e.Anim().animClass;
  s.f454 = uint8_t((s.f454 & 0xfb) | (m.kind == 5 ? 4 : 0));
  if (const MeleeStateType* t = e.StateType()) {
    s.f454 = uint8_t((s.f454 & ~2) | (t->f29 & 1) << 1);
    s.f454 = uint8_t((s.f454 & ~0x10) | (t->f2a & 1) << 4);
    s.rateCap = t->rateCap;
    if (t->f28) s.f454 |= 0x20;
    if (t->f2d) s.f454 |= 1;
    if (t->f2e) s.f455 |= 0x20;
  }
  if (e.PrevStateIs())
    s.f454 &= 0xf7;
  else
    s.f454 = uint8_t((s.f454 & 0xf7) | 8);
}

// HeroStateMeleeTweakSync vf21 0x12565b0.
void Vf21(TweakSync& s, EnterEngine& e) {
  BaseVf21(s, e);
  const bool actor = e.HasTargetObject();
  if (actor) {
    const sf zero = 0.0f, one = 1.0f;
    const Vec3 h = e.HeroPos();
    const Vec3 t = e.TargetObjectPos();
    const sf dz = sf(t.z) - sf(h.z), dx = sf(t.x) - sf(h.x);
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
    if (m > zero) {
      const sf i = one / m;
      const sf x1 = i * dx, z1 = i * dz;
      const sf k = one / sqrt_ss(z1 * z1 + x1 * x1);
      s.dir = {float(k * x1), 0.0f, float(k * z1)};
    } else {
      s.dir = s.heading;
    }
  }
  const uint32_t f = e.Move().fd0;
  const int32_t aimMode = actor ? 0 : 2;
  if (f >> 11 & 1) {
    s.hunter = 1;
    s.exitId = 0x20;
    s.f56c = 3;
    s.flags |= 0x68;
    s.mode = aimMode;
    if (actor) {
      const uint32_t key = e.TargetKey();
      e.TargetNotify(key, 0x35, e.ClockId());
      e.TargetMeleeStart(s.self, s.move);
    }
    e.ArmDodgeToWall();
    e.VerticalAcquire(s.move, s.self);
  } else if (f >> 6 & 1) {
    s.flags |= 0x80;
    s.mode = aimMode;
  } else if (f >> 8 & 1) {
    s.f454 |= 1;
    s.flags |= 0x88;
    s.mode = aimMode;
  } else if (f >> 7 & 1) {
    s.flags |= 8;
    s.f454 |= 1;
    s.flags2 |= 1;
    s.mode = aimMode;
  } else if (f >> 1 & 1) {
    s.f454 |= 1;
    s.mode = !actor;
    s.flags |= 0x28;
    if (actor) e.TargetNotify(s.object, 0x36, e.ClockId());
  } else {
    s.mode = !actor;
  }
  if (s.f56c == 2) {
    const TweakSyncType* t = e.TweakType();
    if (t && t->airEnd) s.f56c = 4;
  }
  e.EnterNotify(s.exitId);
}

// HeroStateMeleeBase vf11 0x1247170.
void BaseEnter(TweakSync& s, const state::MeleeData& d, const EnterGlobals& g, EnterEngine& e) {
  s.stateFlags |= 4;
  s.enterKind = d.base[0x21];
  s.move = d.move;
  s.f154 = d.f33;
  s.subLocation = d.subLocation;
  s.stance = d.stance;
  const state::WamMove& m = e.Move();
  s.targetCount = m.count < 2 ? m.count : 2;
  for (int32_t i = 0; i < s.targetCount; ++i) s.targets[i] = int32_t(m.targets[i]);
  s.object = s.targetCount >= 1 ? uint32_t(s.targets[0]) : 0u;
  const sf small = FloatFromBits(0x3c23d70a);
  if (fabs_bits(sf(d.dir.x)) > small || fabs_bits(sf(d.dir.y)) > small || fabs_bits(sf(d.dir.z)) > small) {
    s.heading = d.dir;
  } else {
    Vec3 row2;
    float scale;
    if (e.HeroEntity(&row2, &scale)) {
      sf k = 0.0f;
      if (sf(scale) > sf(0.0f)) k = sf(1.0f) / sf(scale);
      s.heading = {float(k * sf(row2.x)), float(k * sf(row2.y)), float(k * sf(row2.z))};
    } else {
      s.heading = {0.0f, 0.0f, 1.0f};
    }
  }
  if (s.object == 0) {
    s.subLocation = 0;
  } else if (e.HasTargetObject()) {
    uint32_t id = 0;
    const bool entity = e.TargetEntity(&id);
    if (s.subLocation != 0)
      e.LocationJoint(s.location, s.subLocation);
    else
      LocationInit(s.location, entity, id, g.localFrame);
  }
  Vf21(s, e);
  e.AddEventHandler(0x1248d78, 0xc26b838, 0x10101);
  e.AddEventHandler(0x1248d84, 0xba86f28, 0);
  e.AddEventHandler(0x1248f10, 0xba79ee8, 0x10101);
  e.AddEventHandler(0x1248d90, 0xba79d98, 0x10101);
  e.AddEventHandler(0x1248d9c, 0xba79db0, 0x10101);
}

// vf22 0x1256940 with HeroStateMeleeBase vf22 0x12478b0.
void Vf22(TweakSync& s, const EnterGlobals& g, EnterEngine& e) {
  s.f454 |= 0x20;
  e.MoverSetF5c8(g.moverF5c8[0], g.moverF5c8[1], float(sf(g.moverF5c8[2]) * sf(FloatFromBits(0x3c8efa35))));
  if (s.f454 & 2) {
    const Vec3 v = e.MoverVelocity();
    if (!(sf(v.y) >= sf(0.0f))) {
      e.SetMoverFlags(0x20000);
      e.SetMoverVyLimit(v.y);
    }
  }
  e.SetMoverFlags((s.f454 & 0x20) ? 0x200a0u : 0x80000u);
  e.SetMoverFlags(0x80000);
  if (e.Move().fd0 >> 11 & 1) {
    e.MeleeConfig();
    s.flags |= 1;
  }
  e.MeleeActive();
}

// vf23 0x12569d0 with HeroStateMeleeBase vf23 0x1247960.
void Vf23(TweakSync& s, EnterEngine& e) {
  if (s.f454 & 0x80) return;
  const state::WamMove& mv = e.Move();
  const MeleeStateType* t = e.StateType();
  int32_t mode = t ? t->lockMode : 0;
  const sf r = (s.f454 & 1) ? sf(100.0f) : sf(FloatFromBits(0x3f8147ae));
  if (s.targetCount > 0 && s.targets[0] != 0) {
    sf v = r;
    const bool synced = e.Action().synced != 0;
    bool lock = true, flags = true;
    if (mode == 0) {
      if (synced) mode = 1;
      if (mv.fd0 & 1) v = fmax_sse(r, sf(1.5f));
      if (mode == 0) lock = false;
    }
    if (lock) {
      if (mode == 2) {
        v = 100.0f;
      } else if (mode == 3) {
        lock = flags = false;
      } else if (mode != 1) {
        lock = false;
      }
    }
    if (lock)
      for (int32_t i = 0; i < s.targetCount; ++i) {
        e.TargetLock(uint32_t(s.targets[i]), synced);
        if (synced) s.f455 |= 1;
      }
    if (flags) {
      e.ActorFlags(0x80);
      e.ActorRange(float(v));
    }
  }
  s.f454 |= 0x80;
  e.ActorFlags(0x80);
  e.ActorRange(100.0f);
}

// vf24 0x1256a20 with HeroStateMeleeBase vf24 0x1247b30.
void Vf24(TweakSync& s, const EnterGlobals& g, EnterEngine& e) {
  const sf zero = 0.0f, one = 1.0f;
  e.AnimEnter();
  if (s.stance != 0) e.UserRequest(s.stance);
  e.UserTarget(s.object, s.heading, s.move, s.stance == 0);
  if (e.Move().fd0 >> 11 & 1) {
    uint32_t tag = 0x3b482ae0;
    const sf th = e.Action().approachTime;
    if (th > zero && e.HasTargetObject()) {
      const Vec3 h = e.HeroPos();
      const Vec3 t = e.TargetObjectPos();
      sf dz = sf(t.z) - sf(h.z), dx = sf(t.x) - sf(h.x);
      const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
      bool far = false;
      if (m > zero) {
        const sf i = one / m;
        const sf z1 = i * dz, x1 = i * dx;
        const sf l = sqrt_ss(z1 * z1 + x1 * x1);
        const sf k = one / l;
        far = l * m > th;
        dx = x1 * k;
        dz = z1 * k;
      }
      if (!far) {
        Vec3 p;
        const sf time = e.MeleePredict(g.predictTime, &p);
        const sf px = p.x, pz = p.z;
        const sf mp = fmax_sse(fabs_bits(px), fabs_bits(pz));
        const sf ip = one / mp;
        const sf z2 = pz * ip, x2 = px * ip;
        const sf l2 = sqrt_ss(z2 * z2 + x2 * x2);
        const sf len = zero < mp ? l2 * mp : zero;
        if (!(len * time > sf(g.predictReach))) {
          const sf along = (zero * sf(p.y) + px * dx) + pz * dz;
          if (sf(g.predictClose) >= along * time) tag = 0xbe49abbe;
        }
      }
    }
    e.SetAnimTag(0x7e41973b, tag);
  }
  e.SetAnimFloat(0xf8d44865, 0.5f);
  e.SetAnimFloat(0x3ecc7218, 0.5f);
  if ((s.flags & 0x80) && e.HasTargetObject()) {
    const Vec3 h = e.HeroPos();
    const Vec3 t = e.TargetObjectPos();
    const sf dy = sf(t.y) - sf(h.y), dx = sf(t.x) - sf(h.x), dz = sf(t.z) - sf(h.z);
    const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
    const sf i = one / m;
    const sf x1 = i * dx, z1 = i * dz;
    const sf l = sqrt_ss(z1 * z1 + x1 * x1);
    const sf len = zero < m ? l * m : zero;
    const sf a = Atan2(float(dy), float(len));
    e.SetAnimFloat(0x3ecc7218, Ramp(float(a * sf(FloatFromBits(0xc2652ee0))), -45.0f, 45.0f));
  }
  if (s.f56c == 4) e.UserRequest(0x28320e0e);
}

// vf25 0x1256dc0 with HeroStateMeleeBase vf25 0x1247bd0 and its tail 0x1259530.
void Vf25(TweakSync& s, EnterEngine& e) {
  const sf zero = 0.0f, one = 1.0f;
  if (s.f154 & 1) e.SetAnimRate(0.0f);
  e.Move();
  const int32_t res = e.AnimRequest(s.animClass, s.f450);
  if (res == 0 || res < 0) e.AnimRequestFailed(res);
  if (sf(s.rateCap) > zero) e.AnimRateCap(s.rateCap);
  if (s.mode == 2) {
    const Vec3 total = e.ClipRootTotal();
    const TweakSyncType* t = e.TweakType();
    if (t && !e.HasTargetObject() && sf(t->distance) > zero) {
      const sf x = total.x, z = total.z;
      const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
      const sf i = one / m;
      const sf z1 = i * z, x1 = i * x;
      const sf l = sqrt_ss(z1 * z1 + x1 * x1);
      const sf len = zero < m ? l * m : zero;
      s.scale = len > sf(FloatFromBits(0x38d1b717)) ? float(sf(t->distance) / len) : 1.0f;
    }
  }
  e.RootCompRemove();
  e.Move();
  const bool actor = e.HasTargetObject();
  RootCompDesc d{};
  d.animClass = e.Anim().animClass;
  d.f2c = 1;
  d.hasTarget = actor;
  d.target = s.object;
  d.anim = e.Anim().f24;
  d.subLocation = s.subLocation;
  d.f20 = 3;
  d.f24 = 5;
  d.f48 = e.Action().synced ? 1 : 3;
  s.rootComp = e.RootCompAdd(d);
  e.RootCompAction(e.Action().f34);
  e.UserRootComp();
  Mat4 f = KickFrame(s, e);
  const Vec3 p = actor ? e.TargetObjectPos() : e.HeroPos();
  f.r[3] = {p.x, p.y, p.z, 1.0f};
  e.SetRootFrame(f);
  e.RootCompClock(e.ClockId());
}

// vf26 0x1256f30 with HeroStateMeleeBase vf26 0x1247cd0.
void Vf26(TweakSync& s, EnterEngine& e) {
  const sf zero = 0.0f;
  e.FillWindow(s.window);
  float a = e.ConfigFloat(0x5c8c0ec0);
  s.window430 = a;
  if (!(sf(a) >= zero)) a = e.ConfigFloat(0x949cd751);
  s.window430 = a;
  s.window434 = s.window.start[2];
  float b = e.ConfigFloat(0x581166e2);
  if (!(sf(b) >= zero)) b = s.window430;
  s.window438 = b;
  s.window440 = s.window.start[3];
  const float c = e.ConfigFloat(0x85074850);
  s.window43c = s.window.start[1];
  s.window444 = c;
  if (s.f455 & 0x10) {
    float v = s.window430;
    if (!(sf(v) >= zero)) v = s.window.start[3];
    s.window448 = v;
  }
  const float d = e.ConfigFloat(0x6552220d);
  s.f456 = uint8_t((s.f456 & 0xfe) | (sf(d) >= zero ? 1 : 0));
  e.RootCompWindow(&s.startTime, &s.endTime);
  s.window440 = -1.0f;
  s.window444 = -1.0f;
  Vec3 o;
  if (e.ClipOffset(s.startTime, &o)) s.offset = o;
}

}  // namespace

void ProbeReset(TweakSync& s) {
  constexpr size_t b = 0x188;
  std::memset(s.probe, 0, sizeof s.probe);
  Put<float>(s, b + 0x24c, 0.0f);
  Put<uint32_t>(s, b + 0x250, 0xc47a0000u);
  Put<float>(s, b + 0x254, 0.0f);
  Put<uint64_t>(s, b + 0x258, uint64_t(0xc47a0000u) << 32);
  Put<uint64_t>(s, b + 0x260, 0);
  Put<float>(s, b + 0x268, 1.0f);
  Put<uint64_t>(s, b + 0x26c, 0);
  Put<float>(s, b + 0x274, 0.0f);
  Put<uint32_t>(s, b + 0x278, 0x3e400000u);
  Put<uint32_t>(s, b + 0x27c, 0xf149f2cau);
  for (size_t o : {0x280, 0x288, 0x290, 0x298, 0x29c, 0x2a0}) Put<uint32_t>(s, b + o, 0x447a0000u);
  for (size_t o : {0x284, 0x28c, 0x294}) Put<uint32_t>(s, b + o, 0x7149f2cau);
  s.probeHit = 0;
}

void Reset(TweakSync& s, EnterEngine& e) {
  BaseReset(s, e);
  const uint32_t clock = e.ClockId();
  s.timeFlags = uint8_t((s.timeFlags & 0xf9) | 8);
  s.timeSource = clock;
  ProbeReset(s);
  s.dir = {0.0f, 0.0f, 0.0f};
  s.webPoint = {0.0f, 0.0f, 0.0f};
  s.offset = {0.0f, 0.0f, 0.0f};
  s.start = e.ActorPosition();
  s.target = s.start;
  s.rate1 = 1.0f;
  s.rateTime = 0.0f;
  s.rate0 = 1.0f;
  s.flags2 = uint8_t((s.flags2 & 0xf2) | 2);
  s.dist = 0.0f;
  s.scale = 1.0f;
  std::memset(s.pad5bc, 0, sizeof s.pad5bc);
  s.flags = 0;
  s.f594 = 0;
  s.f598 = s.f59c = s.f5a0 = s.targetSpeed = 0.0f;
  s.locator = {0.0f, 0.0f, 0.5f};
  s.exitId = 0;
  s.hunter = 0;
  s.mode = 0;
  s.f56c = 2;
  s.f454 = uint8_t((s.f454 & 0x5e) | 0x20);
}

void LocationInit(TargetLocation& l, bool entity, uint32_t id, const Mat4& m) {
  if (!entity) {
    l.flags = 0;
    l.handle = 0;
    l.jointIdx = 0xffff;
    l.joint = 0;
    return;
  }
  l.flags |= 1;
  l.handle = id;
  l.jointIdx = 0xffff;
  l.joint = 0;
  l.rot = MatToQuat({m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z});
  l.flags |= 4;
  l.pos = {m.r[3].x, m.r[3].y, m.r[3].z};
}

void Enter(TweakSync& s, const state::MeleeData& d, const EnterGlobals& g, EnterEngine& e) {
  BaseEnter(s, d, g, e);
  e.CushionerEnsure();
  e.AddEventHandler(0x1258280, 0xc26b838, 0x10101);
  e.AddEventHandler(0x12581d0, 0xc26b850, 0x10101);
  // vf29 0x1248060.
  Vf22(s, g, e);
  Vf23(s, e);
  Vf24(s, g, e);
  Vf25(s, e);
  e.ConfigBegin();
  Vf26(s, e);
  Begin(s, e);
  // vf28 0x1247ff0.
  if ((s.f454 & 0x10) && sf(s.window438) > sf(0.0f)) e.TargetHold(s.window438);
}

const TargetSpaceSlot* TargetSpaceFind(const TargetSpaceSlot (&slots)[16], uint32_t handle) {
  for (const TargetSpaceSlot& t : slots)
    if ((t.flags & 1) && t.handle == handle) return t.valid ? &t : nullptr;
  return nullptr;
}

bool TargetSpaceQuery(const TargetSpaceSlot& slot, bool resolved, const Vec3& hero, const Vec3& tpos, float reach,
                      float minDot, Vec3* dir) {
  if (!resolved) return false;
  const sf zero = 0.0f, one = 1.0f;
  sf dz = sf(hero.z) - sf(tpos.z), dx = sf(hero.x) - sf(tpos.x);
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), zero), fabs_bits(dx));
  if (m > zero) {
    const sf i = one / m;
    const sf z1 = i * dz, x1 = i * dx;
    const sf k = one / sqrt_ss(z1 * z1 + x1 * x1);
    dx = k * x1;
    dz = k * z1;
  }
  const sf none = FloatFromBits(0xf149f2ca);
  sf best = none;
  Vec3 out{};
  for (uint32_t i = 0; i < 21; ++i) {
    float sn, cs;
    SinCos(&sn, &cs, float(sf(float(i)) * sf(slot.step)));
    const sf c = cs, sv = sn, bx = slot.base.x, bz = slot.base.z;
    const Vec3 r{float(bx * c + bz * sv), slot.base.y, float(bz * c - bx * sv)};
    const sf d = sf(r.z) * dz + dx * sf(r.x);
    // comiss: jb skips below minDot or unordered, jae skips a free distance reach covers (ordered).
    if (d >= sf(minDot) && !(sf(reach) >= sf(slot.free[i])) && d > best) {
      best = d;
      out = r;
    }
  }
  if (!(best > none)) return false;
  *dir = out;
  return true;
}

}  // namespace msm2::swingkick
