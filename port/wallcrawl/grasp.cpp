// Wall grasp: TransitionWallGrasp 0x112c300, the swing's 0x112c7e0, the Jump driver's vf33 0x12ea880, HTM vf161 0x1122a00, the shared
// state's batch 0x1340c30 and HeroStateWallGraspLocal CheckTransitions 0x13411d0.
#include "msm2/wallcrawl_grasp.h"

#include "util.h"

namespace msm2::wallcrawl {

using util::Abs;
using util::F;

namespace {

// 0x1340660: (z r2 + x r0) + (y r1 + r3).
Vec3 EntityPointRows(const EntityRows& m, const Vec3& p) {
  auto c = [&](float r0, float r1, float r2, float r3) {
    return float((sf(p.z) * r2 + sf(p.x) * r0) + (sf(p.y) * r1 + r3));
  };
  return {c(m.r[0].x, m.r[1].x, m.r[2].x, m.r[3].x), c(m.r[0].y, m.r[1].y, m.r[2].y, m.r[3].y),
          c(m.r[0].z, m.r[1].z, m.r[2].z, m.r[3].z)};
}

// 0x1340660, 0x13411d0: (x r0 + y r1) + z r2.
Vec3 EntityDirRows(const EntityRows& m, const Vec3& d) {
  auto c = [&](float r0, float r1, float r2) { return float((sf(d.x) * r0 + sf(d.y) * r1) + sf(d.z) * r2); };
  return {c(m.r[0].x, m.r[1].x, m.r[2].x), c(m.r[0].y, m.r[1].y, m.r[2].y), c(m.r[0].z, m.r[1].z, m.r[2].z)};
}

}  // namespace

bool TransitionWallGrasp(const GraspInput& in, float a, bool p3, float p4, uint8_t p5, GraspTransitionCalls& c) {
  if ((in.f7c0 >> 27) & 1) return false;
  const GraspContact& k = in.contact;
  if (!k.touched) return false;
  const sf one = 1.0f, zero = 0.0f;
  const sf inv = k.moveTime > 0.0f ? one / k.moveTime : zero;
  const sf vy = sf(k.move.y) * inv, vz = inv * k.move.z, vx = sf(k.move.x) * inv;

  sf hx = k.normal.x, hy = zero, hz = k.normal.z;
  const sf m = fmax_sse(fmax_sse(zero, sf(Abs(k.normal.z))), sf(Abs(k.normal.x)));
  if (m > zero) {
    const sf r = one / m;
    const sf y = r * zero, z = r * k.normal.z, x = r * k.normal.x;
    const sf q = one / SqrtSS((y * y + x * x) + z * z);
    hx = q * x, hy = q * y, hz = q * z;
  }
  if (Abs(k.normal.y) > F(0x3e99999a)) return false;
  if (!p3 && !(F(0x3d4ccccd) >= in.f7d4) &&
      (hy * in.f760.y + hx * in.f760.x) + hz * in.f760.z > zero)
    return false;

  const sf az = Abs(float(vz)), ax = Abs(float(vx));
  sf dx = vx, dz = vz;
  const sf m2 = fmax_sse(fmax_sse(az, zero), ax);
  if (m2 > zero) {
    const sf r = one / m2;
    const sf z = vz * r, x = vx * r;
    const sf q = one / SqrtSS(z * z + x * x);
    dx = q * x, dz = q * z;
  }
  if (dx * hx + hz * dz > p4) return false;

  const sf m3 = fmax_sse(ax, az);
  const sf r3 = one / m3;
  const sf z3 = vz * r3, x3 = vx * r3;
  const sf len = SqrtSS(z3 * z3 + x3 * x3) * m3;
  const sf hs = zero < m3 ? len : zero;
  const sf avy = Abs(float(vy));
  sf minH = F(0x41200000), maxV = F(0x41400000);
  if (a >= 0.0f) {
    const sf s = fmin_sse(fmax_sse(sf(a), sf(F(0x3cf5c28f))), one);
    minH = s * F(0x41200000);
    maxV = sf(F(0x41a00000)) - s * F(0x41000000);
  }
  if (!(hs >= minH)) return false;
  if (avy > maxV) return false;

  if (int8_t(in.f802) < 0) {
    c.TrackerArm();
    if (c.WallRun({float(-hx), float(-hy), float(-hz)})) return true;
  }
  if (c.LedgeGrab()) return true;
  if (!(k.flags & 0x80)) {
    if (c.Fall()) return true;
    if (!(k.flags & 1)) return false;
  }
  if (c.NoWallStick(k.entity)) return false;

  GraspRequest q{};
  q.entity = k.entity;
  q.point = c.EntityPoint(k.entity, {k.point.x, in.heroY, k.point.z});
  q.normal = c.EntityDir(k.entity, k.normal);
  q.b44 = p5;
  q.b45 = 0;
  q.b46 = in.cache1c0 ? 0 : 1;
  q.flags = k.flags;
  return c.Request(q);
}

bool TransitionSwingWallGrasp(const GraspInput& in, const Vec3& vel, const Vec3& n, GraspTransitionCalls& c) {
  if ((in.f7c0 >> 27) & 1) return false;
  const GraspContact& k = in.contact;
  if (!k.touched) return false;
  const sf one = 1.0f, zero = 0.0f;
  sf hx = n.x, hy = zero, hz = n.z;
  const sf m = fmax_sse(fmax_sse(zero, sf(Abs(n.z))), sf(Abs(n.x)));
  if (m > zero) {
    const sf r = one / m;
    const sf y = r * zero, z = r * n.z, x = r * n.x;
    const sf q = one / SqrtSS((y * y + x * x) + z * z);
    hx = q * x, hy = q * y, hz = q * z;
  }
  if (Abs(n.y) > F(0x3e99999a)) return false;
  if (!(sf(NegElev(vel)) * F(0x42652ee0) >= sf(F(0xc1a00000)))) return false;
  const Vec3 d = Norm({vel.x, 0.0f, vel.z});
  if ((hy * d.y + hx * d.x) + hz * d.z > sf(F(0xbf75c28f))) return false;
  if (c.WallRun({float(-hx), float(-hy), float(-hz)})) return true;
  if (!((k.flags >> 9) & 1)) {
    if (c.Fall()) return true;
    if (!(k.flags & 1)) return false;
  }
  GraspRequest q{};
  q.entity = k.entity;
  q.point = c.EntityPoint(k.entity, {k.point.x, in.heroY, k.point.z});
  q.normal = c.EntityDir(k.entity, n);
  q.b44 = 1;
  q.b45 = 0;
  q.b46 = in.cache1c0 ? 0 : 1;
  q.flags = k.flags;
  return c.Request(q);
}

bool TransitionDodgeWallGrasp(const GraspInput& in, float maxAngle, GraspTransitionCalls& c) {
  if ((in.f7c0 >> 27) & 1) return false;
  const GraspContact& k = in.contact;
  if (!k.touched) return false;
  const sf one = 1.0f, zero = 0.0f;
  const sf inv = zero < sf(k.moveTime) ? one / k.moveTime : zero;
  const sf vz = inv * k.move.z, vx = sf(k.move.x) * inv;
  sf hx = k.normal.x, hy = zero, hz = k.normal.z;
  const sf m = fmax_sse(fmax_sse(zero, sf(Abs(k.normal.z))), sf(Abs(k.normal.x)));
  if (m > zero) {
    const sf r = one / m;
    const sf y = r * zero, z = r * k.normal.z, x = r * k.normal.x;
    const sf q = one / SqrtSS((y * y + x * x) + z * z);
    hx = q * x, hy = q * y, hz = q * z;
  }
  if (Abs(k.normal.y) > F(0x3e99999a)) return false;
  const Vec3 d = Norm({float(vx), 0.0f, float(vz)});
  const sf nx = -hx, ny = -hy, nz = -hz;
  const sf dot = (ny * d.y + nx * d.x) + nz * d.z;
  if (!(dot >= sf(Cos(maxAngle)))) return false;
  if (int8_t(in.f802) < 0) {
    c.TrackerArm();
    if (c.WallRun({float(nx), float(ny), float(nz)})) return true;
  }
  if (!(k.flags & 1)) return false;
  GraspRequest q{};
  q.entity = k.entity;
  q.point = c.EntityPoint(k.entity, {k.point.x, in.heroY, k.point.z});
  q.normal = c.EntityDir(k.entity, k.normal);
  q.b44 = 1;
  q.b45 = 1;
  q.b46 = in.cache1c0 ? 0 : 1;
  q.flags = k.flags;
  return c.Request(q);
}

bool JumpGraspArg(uint32_t type, bool f36a, float timeInState, float* a) {
  if (type <= 2 || type == 0x33) return false;
  float x = F(0xbf800000);
  if (type == 0x12 || type == 0x3b) x = Ramp(timeInState, F(0x3dcccccd), F(0x3eb33333));
  if (f36a) return false;
  *a = x;
  return true;
}

bool HunterCrawlEnter(uint32_t u5c, float f58, GraspHunterCalls& c) {
  Vec3 p{}, n{};
  uint32_t e = 0;
  if (!c.HunterSurface(&p, &n, &e)) return false;
  return c.Enter(p, n, e, {0.0f, 0.0f, 0.0f}, u5c, f58);
}

float GraspSpeed(const Vec3& vel) {
  const sf one = 1.0f, zero = 0.0f;
  const sf m = fmax_sse(sf(Abs(vel.x)), sf(Abs(vel.z)));
  const sf r = one / m;
  const sf z = r * vel.z, x = r * vel.x;
  const sf len = SqrtSS(z * z + x * x) * m;
  return float(fmax_sse(zero < m ? len : zero, sf(F(0x41000000))));
}

void GraspBatch(GraspShared& s, const Mat4& hero, float dt, GraspBatchCalls& c) {
  s.point = EntityPointRows(s.entity, s.localPoint);
  s.normal = EntityDirRows(s.entity, s.localNormal);
  s.fwd = EntityDirRows(s.entity, s.localFwd);

  // 0x1340900 UpdateContactTest: three 0.4 m spheres 0.6 m ahead at the hands (0.15 m either side at 1.75 m) and the
  // chest (1.25 m).
  const bool h0 = c.TestHit(s.test[0]), h1 = c.TestHit(s.test[1]), h2 = c.TestHit(s.test[2]);
  s.hands = h0 && h1 && h2;
  const Vec3 dir = s.useNormal ? -s.normal : Vec3{hero.r[2].x, hero.r[2].y, hero.r[2].z};
  const sf k6 = F(0x3f19999a), k15 = F(0x3e19999a);
  const sf dX = sf(dir.x) * k6, dY = sf(dir.y) * k6, dZ = k6 * dir.z;
  const sf rX = sf(hero.r[0].x) * k15, rY = sf(hero.r[0].y) * k15, rZ = sf(hero.r[0].z) * k15;
  const sf pX = hero.r[3].x, pY = hero.r[3].y, pZ = hero.r[3].z;
  const sf top = pY + F(0x3fe00000);
  s.test[0] = c.IssueTest({float((rX + pX) + dX), float(dY + (rY + top)), float(dZ + (rZ + pZ))});
  s.test[1] = c.IssueTest({float((pX - rX) + dX), float(dY + (top - rY)), float(dZ + (pZ - rZ))});
  s.test[2] = c.IssueTest({float(dX + pX), float((pY + F(0x3fa00000)) + dY), float(pZ + dZ)});

  if (s.hands || s.keepClip) {
    if (s.clip == 0) {
      c.GraphRequest(0xc98bffd8);
      s.clip = 1;
    } else if (s.hands && s.clip == 1 && c.ClipNearEnd()) {
      c.GraphRequest(0x2773babe);
      s.clip = 2;
    }
  }

  const Vec3 pos = {hero.r[3].x, hero.r[3].y, hero.r[3].z};
  const Vec3 target = F(0x3ecccccd) * s.normal + s.point;
  c.Move(MoveTowardsV(pos, target, s.speed, dt) - pos, -s.normal, dt);
  c.Feet(float(sf(c.FeetReach()) * F(0x3f266666)) * s.normal);
  c.Push(s.normal * F(0x3f000000));
}

bool GraspCheckTransitions(const GraspLocal& d, GraspCheckCalls& c) {
  const GraspConfig& k = c.Config();
  sf fallT = k.fallDelay, hold = F(0x3dcccccd);
  const sf jumpT = k.jumpDelay, meleeT = k.meleeDelay;
  if (d.f1a4) {
    hold = fmax_sse(meleeT + F(0x3d4ccccd), sf(F(0x3dcccccd)));
    fallT = (d.flags & 0x280) == 0 ? hold : fmax_sse(sf(k.fromDodgeFallDelay), meleeT);
  }
  const Vec3 n = EntityDirRows(c.Entity(), d.normal);
  const bool hands = c.Hands();
  const sf t = c.TimeInState();
  const bool afterJump = t > jumpT, afterFall = t > fallT, afterMelee = t > meleeT, inHold = hold >= t;
  bool crawl = afterFall && !d.f1a4;
  Vec3 sd{};
  const sf stick = c.Stick(&sd);
  if (stick > F(0x3dcccccd) && !d.f1a4) {
    if ((sf(sd.y) * n.y + sf(sd.x) * n.x) + sf(sd.z) * n.z > F(0x3f333333))
      crawl = false;
    else if (t > F(0x3f266666))
      crawl = true;
  }
  if (afterJump && c.LedgeGrab()) return true;
  if (c.WallRun()) return true;
  if (afterMelee && (c.Tm1c0() || c.Tm1f8() || c.Tm170(F(0x3e4ccccd)) || c.Tm260())) return true;
  if (crawl && c.CrawlEnter()) return true;
  if (afterJump) {
    const bool r = (!d.f1a5 || (!d.f1a4 && stick >= F(0x3dcccccd))) ? c.Tm2c8(n)
                                                                       : c.Tm158(n, float(fmin_sse(t, sf(F(0x3e4ccccd)))));
    if (r) return true;
  }
  bool fall = afterFall, now = false;
  if (afterMelee && c.HasButtons()) {
    for (uint32_t b : {0x775e96e1u, 0x2221b6d3u}) {
      if (c.Pressed(b)) {
        fall = true;
        c.Consume(b);
      }
    }
    if (c.Pressed(0x5f911068)) {
      c.Consume(0x5f911068);
      now = true;
    }
  }
  if (!now && !fall && (inHold || hands)) return false;
  const sf s = hands ? F(0x40400000) : F(0xbdcccccd);
  const Vec3 v = {float(sf(n.x) * s), float(sf(n.y) * s - F(0x3c23d70a)), float(sf(n.z) * s)};
  state::FallRequest r = state::DefaultFallRequest();
  r.anim = hands ? 0xdca030dd : 0;
  return c.Fall(v, r);
}

}  // namespace msm2::wallcrawl
