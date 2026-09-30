// Swing corner driver HeroStateSwingCornerLocal (docs/re/abilities/swing-corner.md).
#include "msm2/abilities_swing_corner.h"

#include "../math/sse.h"

namespace msm2::abilities {
namespace {

using detail::F;
using detail::V3;

// (x, z) length with max(max(|z|, 0), |x|) as the scale.
sf LenXZ0(sf x, sf z) {
  sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  sf s = sf(1.0f) / m;
  sf a = s * z, b = s * x;
  sf r = sqrt_ss(a * a + b * b) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

// (x, z) length with max(|a|, |b|) as the scale, operands in the site's order.
sf LenXZ(sf x, sf z, bool zFirst) {
  sf m = zFirst ? fmax_sse(fabs_bits(z), fabs_bits(x)) : fmax_sse(fabs_bits(x), fabs_bits(z));
  sf s = sf(1.0f) / m;
  sf a = s * z, b = s * x;
  sf r = sqrt_ss(a * a + b * b) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

// Horizontal unit vector of (x, z); unchanged when both are zero.
void NormXZ0(sf x, sf z, sf* ox, sf* oz) {
  sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) {
    *ox = x, *oz = z;
    return;
  }
  sf s = sf(1.0f) / m;
  sf a = s * z, b = s * x;
  sf k = sf(1.0f) / sqrt_ss(a * a + b * b);
  *ox = k * b, *oz = k * a;
}

}  // namespace

Mat4 WorldMatrix(const EntityTransform& t) {
  auto inv = [](float s) { return s > 0.0f ? float(sf(1.0f) / s) : 0.0f; };
  const float k[3] = {inv(t.scale.x), inv(t.scale.y), inv(t.scale.z)};
  Mat4 m = t.m;
  for (int i = 0; i < 3; i++) {
    m.r[i].x = float(sf(k[i]) * t.m.r[i].x);
    m.r[i].y = float(sf(k[i]) * t.m.r[i].y);
    m.r[i].z = float(sf(k[i]) * t.m.r[i].z);
  }
  return m;
}

Vec3 JumpDataDirection(const Vec3& dir, const Vec3& up) {
  sf x = dir.x, y = dir.y, z = dir.z;
  sf dot = (x * up.x + y * up.y) + z * up.z;
  Vec3 p = V3(x - dot * up.x, y - dot * up.y, z - dot * up.z);
  sf e = F(0x3c23d70a);
  if (fabs_bits(sf(p.x)) > e || fabs_bits(sf(p.y)) > e || fabs_bits(sf(p.z)) > e) return Norm(p);
  return p;
}

void SwingCornerTargetSpeed(SwingCornerLocal& d, const SwingCornerFrame& f, SwingCornerEnv& env) {
  sf hs = Len2(d.vel);
  sf k = Sat((sf(d.radius) - sf(8.0f)) * sf(F(0x3d924925)));
  sf thr = k * sf(8.0f) + sf(16.0f);
  sf fast = (k + sf(1.0f)) * sf(30.0f);
  sf spd, acc;
  if (hs >= thr) {
    acc = Sat(((hs - fast) - sf(8.0f)) * sf(F(0x3daaaaab))) * sf(20.0f) + sf(10.0f);
    spd = fmin_sse(fast, hs);
  } else {
    acc = 10.0f;
    spd = thr;
  }
  d.targetSpeed = float(spd);
  d.accel = float(acc);
  d.floorY = float(fmin_sse(sf(d.pivot.y) - sf(2.0f), sf(f.heroPos.y) - sf(2.0f)));
  float y;
  if (env.CornerFloor(d.corner, &y)) d.floorY = float(fmax_sse(sf(y), sf(d.floorY)));
  d.vyDecel = float(fabs_bits(sf(d.vel.y)) * sf(F(0x4036db6e)));
  d.vyAccel = 10.0f;
}

void SwingCornerSpeed(SwingCornerLocal& d, const SwingCornerConfig& cfg, const SwingCornerFrame& f, float dt,
                      SwingCornerEnv& env) {
  if (!(f.t > cfg.AccelDelayTime) || !d.boost) return;
  sf hs = Len2(d.vel);
  if (f.t > cfg.DecelDelayTime) {
    d.targetSpeed = float(fmax_sse(fmin_sse(sf(cfg.DecelFloor), hs), sf(10.0f)));
    d.accel = cfg.DecelSpeed;
    return;
  }
  sf dz = sf(d.pivot.z) - f.heroPos.z, dx = sf(d.pivot.x) - f.heroPos.x;
  sf dist = LenXZ(dx, dz, true);
  sf r = Ramp(float(dist), cfg.BoostLineLengthShort, cfg.BoostLineLengthLong);
  sf boost = sqrt_ss(r) * (sf(cfg.BoostMaxLongLine) - cfg.BoostMaxShortLine) + cfg.BoostMaxShortLine;
  d.targetSpeed = float(fmax_sse(boost, hs));
  d.accel = cfg.BoostAccel;
  sf g = Ramp(f.t, cfg.BuildTimeMin, cfg.BuildTimeMax);
  sf decay = (sf(cfg.DecayDelayMax) - cfg.DecayDelayMin) * g + cfg.DecayDelayMin;
  sf cap = (sf(cfg.MomentumCapMax) - cfg.MomentumCapMin) * g + cfg.MomentumCapMin;
  env.AeroMomentum(float(sf(dt) * cfg.AeroBuildSpeed), cfg.AeroBuildCap, float(decay));
  env.Momentum(float(sf(dt) * cfg.MomentumBuildSpeed), float(cap), float(decay));
}

void SwingCornerMotion(SwingCornerLocal& d, const SwingCornerFrame& f, float dtf, SwingCornerEnv& env) {
  const sf dt = dtf, zero = 0.0f, one = 1.0f;
  sf vy = d.vel.y;
  Vec3 hv = SetLen({d.vel.x, 0.0f, d.vel.z}, MoveTowards(float(LenXZ0(d.vel.x, d.vel.z)), d.targetSpeed, d.accel, dtf));
  const Vec3 P = f.heroPos;

  // Height: approach the floor (or keep the vertical speed while moving away from it).
  sf toFloor = sf(d.floorY) - P.y;
  sf sv = zero <= vy ? one : sf(-1.0f);
  sf sfl = zero <= toFloor ? one : sf(-1.0f);
  sf dy;
  if (!(sfl < sv || sfl > sv)) {
    sf af = fabs_bits(toFloor);
    sf a = fmin_sse(fmax_sse(af, zero), one);
    if (a > sf(F(0x3f7d70a4))) vy = vy + (dt * d.vyAccel) * sv;
    sf step = (vy * dt) * a;
    sf m = fmin_sse(fabs_bits(step), af);
    dy = zero <= step ? m : -m;
  } else {
    vy = MoveTowards(float(vy), 0.0f, d.vyDecel, dtf);
    dy = vy * dt;
  }
  sf newY = sf(P.y) + dy;
  if (f.moverGrounded) newY = fmax_sse(fmin_sse(sf(f.moverGroundY) + sf(1.5f), sf(P.y)), newY);

  // Radial direction and radius around the pivot.
  sf rx = sf(P.x) - d.pivot.x, rz = sf(P.z) - d.pivot.z;
  sf nx, nz;
  NormXZ0(rx, rz, &nx, &nz);
  sf rr = LenXZ0(rx, rz);
  Vec3 R{float(rx), 0.0f, float(rz)};
  if (f.t > 2.0f) {
    sf rr2 = MoveTowards(float(rr), float(fmin_sse(sf(d.radius), sf(8.0f))), F(0x3f266666), dtf);
    R = SetLen(R, float(rr2));
    d.radius = float(fmin_sse(sf(d.radius), rr2));
    rr = rr2;
  }

  // Straight step and the rotation of the tangential velocity around the pivot.
  sf ax = sf(hv.x) * dt + P.x, az = sf(hv.z) * dt + P.z;
  sf dot = sf(hv.z) * nz + sf(hv.x) * nx;
  Vec3 T{float(sf(hv.x) - dot * nx), hv.y, float(sf(hv.z) - dot * nz)};
  Vec3 Tn = Norm(T);
  sf tlen = Len(T);
  Vec3 axis = V3(-(sf(Tn.y) * nz), nz * Tn.x - nx * Tn.z, nx * Tn.y);
  Quat q = AxisAngle(axis, float(tlen * (dt / rr)));
  Vec3 T2 = Rotate(T, q);
  Vec3 R2 = Rotate(R, q);
  sf bx = sf(R2.x) + d.pivot.x, bz = sf(R2.z) + d.pivot.z;

  sf w = one;
  if (!(nz * hv.z + nx * hv.x >= zero)) w = fmin_sse(fmax_sse(sf(f.t) * sf(5.0f), zero), one);
  sf r = d.radius;
  sf lo = fmax_sse(r - fmin_sse(fmax_sse(r * sf(F(0x3eb33333)), sf(4.0f)), sf(10.0f)), zero);
  sf blend = Ramp(float(rr), float(lo), float(r));
  sf k = blend * w;
  Vec3 pos = V3((bx - ax) * k + ax, newY, (bz - az) * k + az);

  Vec3 v = Slerp(hv, T2, float(blend));
  d.vel = {v.x, float(vy), v.z};
  sf fx, fz;
  NormXZ0(d.vel.x, d.vel.z, &fx, &fz);
  d.facing = V3(fx, zero, fz);
  env.MoverSet(pos, d.facing);
}

void SwingCornerUpdate(SwingCornerLocal& d, const SwingCornerConfig& cfg, const SwingCornerFrame& f, float dt,
                       SwingCornerEnv& env) {
  SwingCornerSpeed(d, cfg, f, dt, env);
  if (d.phase == 0) {
    d.collision = env.CollisionHandle();
    env.PathStart(d.pivot, d.vel, 10.0f);
    d.phase = 1;
  } else if (d.phase == 1) {
    env.PathResults();
    sf rad = env.PathRadius(0.0f);
    d.radius = float(rad + sf(1.0f));
    sf slack = Len2(d.vel) * sf(F(0x3ec391d1)) - rad;
    if (slack > sf(0.0f)) d.radius = env.PathRadius(float(slack));
    SwingCornerTargetSpeed(d, f, env);
    d.phase = 2;
  } else if (d.phase == 2) {
    env.ArcPoll();
    d.arcDist = env.ArcDistance();
    env.ArcIssue(d.pivot, d.vel);
  }
  SwingCornerMotion(d, f, dt, env);
  env.Effect(dt);
  env.Anim(dt);
  if (d.sound == 0 && f.t > d.soundDelay) env.StartSound();
  env.SlowTimescale(dt);
  d.swingAllowed = d.swingAllowed || !((f.tm802 >> 5) & 1);
}

void SwingCornerEnter(SwingCornerLocal& d, const SwingCornerTD& td, const Mat4& M, const SwingCornerFrame& f,
                      SwingCornerEnterEnv& enter, SwingCornerEnv& env) {
  enter.BaseEnter();
  d.pivot = td.pivot;
  d.td38 = td.f38;
  uint32_t h;
  uint8_t allow;
  if (enter.Markup(td.target, &h, &allow)) {
    d.boost = allow;
    d.corner = h;
  } else {
    d.boost = 1;
    d.corner = 0;
  }
  d.vel = enter.MoverVelocity();
  d.effect = 0;
  d.facing = {0.0f, 0.0f, 1.0f};
  d.anim = 0;
  d.soundDelay = 0.25f;
  d.sound = 0;
  d.swingAllowed = 0;
  d.arcDist = F(0x7149f2ca);
  d.slowTime = 0;
  const Vec4& t = M.r[3];
  const Vec4& right = M.r[0];
  sf dx = sf(d.pivot.x) - t.x;
  sf side = ((sf(d.pivot.y) - t.y) * right.y + dx * right.x) + (sf(d.pivot.z) - t.z) * right.z;
  d.pivotRight = side > sf(0.0f);
  d.phase = 0;
  d.radius = float(fmax_sse(sf(Len({float(dx), float(sf(d.pivot.y) - t.y), float(sf(d.pivot.z) - t.z)})), sf(10.0f)));
  enter.TrackerFlag();
  SwingCornerTargetSpeed(d, f, env);
  enter.Register();
}

bool SwingCornerCheckTransitions(const SwingCornerLocal& d, const SwingCornerConfig& cfg, float t,
                                 SwingCornerCheckEnv& env) {
  if (env.WallRun()) return true;
  if (d.swingAllowed && env.Swing()) return true;
  if (!(t >= F(0x3de147ae)) && env.Jump()) return true;
  bool held = env.RollHeld();
  sf hs = Len2(d.vel);
  bool slow = t > 10.0f && !(hs >= sf(0.25f) + d.targetSpeed);
  bool blocked = t > 0.25f && sf(50.0f) > sf(d.arcDist);
  if (held && !blocked && !slow) return false;

  sf w = d.boost ? sf(Ramp(t, cfg.ExitBoostTimeMin, cfg.ExitBoostTimeMax)) : sf(0.0f);
  sf capB = (sf(cfg.ExitBoostCapMax) - cfg.ExitBoostCapMin) * w + cfg.ExitBoostCapMin;
  sf room = fmax_sse(capB - hs, sf(0.0f));
  sf boost = (sf(cfg.ExitBoostMax) - cfg.ExitBoostMin) * w + cfg.ExitBoostMin;
  sf sp = fmax_sse(fmin_sse(room, boost) + hs, sf(cfg.ExitSpeedFloor));
  sf k = Ramp(float(sp), cfg.ExitSpeedMin, cfg.ExitSpeedMax);
  sf peak = (sf(cfg.TimeToPeakMax) - cfg.TimeToPeakMin) * k + cfg.TimeToPeakMin;
  sf inv = sf(1.0f) / peak;
  sf h2 = ((sf(cfg.HeightMax) - cfg.HeightMin) * (k + k) + cfg.HeightMin) + cfg.HeightMin;
  SwingCornerExit e;
  sf vy = h2 * inv;
  e.vy = float(vy);
  e.gravity = float(inv * vy);
  e.hspeed = float(sp);
  e.jumpGravity = env.HeroGravity();
  sf dx, dz;
  NormXZ0(d.vel.x, d.vel.z, &dx, &dz);
  e.dir = JumpDataDirection(V3(dx, sf(0.0f), dz), {0.0f, 1.0f, 0.0f});
  return env.RequestJump(e);
}

namespace {
// 0x3129720: v times the transpose of QuatToMat(q), i.e. the inverse rotation of 0x31297d0.
Vec3 RotateInv(const Vec3& v, const Quat& q) {
  const Mat3 m = QuatToMat(q);
  const sf x(v.x), y(v.y), z(v.z);
  Vec3 o;
  float* out = &o.x;
  for (int i = 0; i < 3; i++)
    out[i] = float(x * sf(m.r[i].x) + y * sf(m.r[i].y) + z * sf(m.r[i].z));
  return o;
}
}  // namespace

bool TransitionSwingCorner(const SwingCornerTmView& tm, uint32_t flags, uint32_t arg, bool assist,
                           SwingCornerEntryEnv& env) {
  if (tm.fb1c || (tm.f7d0 >> 8 & 1)) return false;
  if (!env.Perk()) return false;
  const bool pressed = env.RollPressed();
  const bool gate = assist || (tm.f802 >> 5 & 1);
  if (!pressed || !gate || !(tm.f802 & 8) || (tm.f7ff & 4)) return false;
  bool roll;
  if (flags & 2)
    roll = env.RollHeld(F(0x3e4ccccd));
  else if (flags & 1)
    roll = env.RollHeld(F(0x3d4ccccd));
  else
    roll = env.RollPressed();
  if (!roll) return false;
  if (0.5f > tm.f7d4) return false;

  const sf limit = (tm.f7d0 >> 12 & 1) ? sf(25.0f) : sf(15.0f);
  const sf vx(tm.vel.x), vy(tm.vel.y), vz(tm.vel.z);
  const sf m = fmax_sse(fabs_bits(vx), fabs_bits(vz));
  const sf s = sf(1.0f) / m;
  const sf a = s * vz, b = s * vx;
  const sf h = sf(0.0f) < m ? sqrt_ss(b * b + a * a) * m : sf(0.0f);
  if (!(h >= sf(12.0f))) return false;
  if (!(vy >= sf(-25.0f))) return false;
  if (vy > limit) return false;

  const Vec3 dir = Norm({tm.vel.x, 0.0f, tm.vel.z});
  const sf dot = sf(dir.x) * sf(tm.stick.x) + sf(dir.y) * sf(tm.stick.y) + sf(dir.z) * sf(tm.stick.z);
  if (fabs_bits(dot) > F(0x3f333333)) return false;

  bool enabled;
  if (env.Targeting(&enabled)) {
    if (!enabled) return false;
    Vec3 p;
    uint64_t entity;
    if (env.TargetingTarget(&p, &entity)) return env.Request(p, entity, arg);
  }

  const Vec3 side{dir.z, 0.0f, float(-sf(dir.x))};
  const Vec3 n = Norm({tm.camX, 0.0f, tm.camZ});
  const Vec3 camSide{n.z, 0.0f, float(-sf(n.x))};
  const sf c = sf(n.x) * sf(dir.x) + sf(dir.y) * sf(n.y) + sf(n.z) * sf(dir.z);
  const Vec3 r = SlerpDir(side, camSide, Ramp(float(c), 0.5f, F(0x3f4ccccd)));
  const sf toward = sf(side.y) * sf(tm.stick.y) + sf(side.x) * sf(tm.stick.x) + sf(side.z) * sf(tm.stick.z);
  const bool pos = toward > sf(0.0f);
  Vec3 ray{float(sf(20.0f) * sf(r.x)), float(sf(20.0f) * sf(r.y)), float(sf(20.0f) * sf(r.z))};
  if (!pos) ray = {float(-sf(ray.x)), float(-sf(ray.y)), float(-sf(ray.z))};

  env.BeginCasts();
  const Quat q = AxisAngle({0.0f, 1.0f, 0.0f}, pos ? F(0x3e32b8c2) : F(0xbe32b8c2));
  ray = RotateInv(ray, q);
  const Vec3 o{tm.pos.x, float(sf(1.0f) + sf(tm.pos.y)), tm.pos.z};
  bool found = false;
  Vec3 pivot{};
  for (int i = 0; i < 5; i++) {
    const Vec3 end{float(sf(o.x) + sf(ray.x)), float(sf(o.y) + sf(ray.y)), float(sf(o.z) + sf(ray.z))};
    Vec3 hit;
    if (env.Cast(o, end, &hit)) {
      const sf dx = sf(o.x) - sf(hit.x), dy = sf(o.y) - sf(hit.y), dz = sf(o.z) - sf(hit.z);
      const sf dm = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
      const sf ds = sf(1.0f) / dm;
      const sf sx = ds * dx, sy = ds * dy, sz = ds * dz;
      const sf dist = sf(0.0f) < dm ? sqrt_ss(sx * sx + sy * sy + sz * sz) * dm : sf(0.0f);
      if (dist > sf(4.0f)) {
        found = true;
        pivot = hit;
        break;
      }
    }
    ray = Rotate(ray, q);
  }
  env.EndCasts();
  if (!found) return false;
  return env.Request(pivot, 0, arg);
}

}  // namespace msm2::abilities
