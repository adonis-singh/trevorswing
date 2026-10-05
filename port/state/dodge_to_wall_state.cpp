// HeroStateDodgeToWall and HeroStateDodgeToWallLocal (msm2/state_dodge_to_wall.h).
#include "msm2/state_dodge_to_wall.h"

namespace msm2::state {

namespace {

constexpr uint32_t kClip = 0xe3458129;
constexpr uint32_t kWarpStart = 0x3425fd39, kWarpEnd = 0xa2db0e32, kHoldEvent = 0x3bff28c9;
constexpr float kRateMin = 0.7f, kRateMax = 1.15f;   // .rdata 0x52f7df4, 0x538dba0
constexpr float kRateDist = 0.2857143f;              // .rdata 0x541d090 (0x3e924925)
constexpr float kMinTime = 0.4f;                     // .data 0x99e7ab4 (the driver's TM +0x9c)
constexpr float kOneE30 = 1e30f;                     // 0x7149f2ca

sf Abs(sf a) { return fabs_bits(a); }

// The entity's frame M as 0x12cfd10 / 0x12d02a0 take it: the bone times the object when the joint is set and the
// object is live and posed; else, for joint < 0, the object's transform (the identity without one).
const Mat4& Identity() {
  static const Mat4 m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  return m;
}

// World from local: ((x*m0 + y*m1) + z*m2) (+ m3 for a point), each product vector component first.
Vec3 Dir(const Vec3& v, const Mat4& m) {
  return {float((sf(v.x) * sf(m.r[0].x) + sf(v.y) * sf(m.r[1].x)) + sf(v.z) * sf(m.r[2].x)),
          float((sf(v.x) * sf(m.r[0].y) + sf(v.y) * sf(m.r[1].y)) + sf(v.z) * sf(m.r[2].y)),
          float((sf(v.x) * sf(m.r[0].z) + sf(v.y) * sf(m.r[1].z)) + sf(v.z) * sf(m.r[2].z))};
}
Vec3 Point(const Vec3& v, const Mat4& m) {
  const Vec3 d = Dir(v, m);
  return {float(sf(d.x) + sf(m.r[3].x)), float(sf(d.y) + sf(m.r[3].y)), float(sf(d.z) + sf(m.r[3].z))};
}

// pos + 0.3 normal (0x12d0012, 0x12d0690).
void Target(DodgeToWallProc& p) {
  p.target = {float(sf(0.3f) * sf(p.normal.x) + sf(p.pos.x)), float(sf(0.3f) * sf(p.normal.y) + sf(p.pos.y)),
              float(sf(0.3f) * sf(p.normal.z) + sf(p.pos.z))};
}

// 0x12cfd10: the wall point and normal in the entity's frame (through the inverse of its frame).
void LocalFrame(DodgeToWallProc& p, DodgeToWallProcCalls& c) {
  if (!c.EntityFound(p.entity)) {
    p.localNormal = p.normal;
    p.localPos = p.pos;
    Target(p);
    return;
  }
  Mat4 m;
  if (p.joint >= 0 && c.EntityLive() && c.EntityJoint(p.joint)) {
    m = Mul(c.EntityBone(p.joint), *c.EntityXform());
  } else {
    p.joint = -1;
    const Mat4* x = c.EntityXform();
    m = x ? *x : Identity();
  }
  const Mat4 I = Inverse(m);
  const sf nx(p.normal.x), ny(p.normal.y), nz(p.normal.z);
  p.localNormal = {float((nx * sf(I.r[0].x) + ny * sf(I.r[1].x)) + nz * sf(I.r[2].x)),
                   float((nx * sf(I.r[0].y) + ny * sf(I.r[1].y)) + nz * sf(I.r[2].y)),
                   float((nx * sf(I.r[0].z) + ny * sf(I.r[1].z)) + nz * sf(I.r[2].z))};
  const sf dx = sf(p.pos.x) - sf(m.r[3].x), dy = sf(p.pos.y) - sf(m.r[3].y), dz = sf(p.pos.z) - sf(m.r[3].z);
  p.localPos = {float((dy * sf(I.r[1].x) + dx * sf(I.r[0].x)) + dz * sf(I.r[2].x)),
                float((dy * sf(I.r[1].y) + dx * sf(I.r[0].y)) + dz * sf(I.r[2].y)),
                float((dy * sf(I.r[1].z) + dx * sf(I.r[0].z)) + dz * sf(I.r[2].z))};
  Target(p);
}

// 0x12d0080: the clip rate that brings the hero to the target as the warp window ends, once (bit 1), and 1 again
// past the window.
void Rate(DodgeToWallProc& p, DodgeToWallProcCalls& c) {
  if (p.flags & 1) return;
  const sf t(c.LayerTime());
  if (!(t >= sf(p.t0)) || (p.flags & 2)) {
    if (t >= sf(p.t1) && (p.flags & 2)) c.SetRate(1.0f);
    return;
  }
  const Vec3 a = c.ActorPosition();
  const sf z = sf(p.target.z) - sf(a.z), x = sf(p.target.x) - sf(a.x), y = sf(p.target.y) - sf(a.y);
  const sf m = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
  const sf s = sf(1.0f) / m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  const sf l = SqrtSS((ys * ys + xs * xs) + zs * zs) * m;
  const sf dist = sf(0.0f) < m ? l : sf(0.0f);
  const sf rem = sf(p.t1) - t;
  // With the warp and a speed toward the target: the rate that ends the window as the hero arrives.
  const bool timed = (p.flags & 8) && sf(p.speed) > sf(0.0f);
  const sf q = timed ? dist / sf(p.speed) : sf(0.0f);
  sf rate(1.0f);
  if (timed && q >= sf(0.0f)) {
    rate = rem / q;
  } else {
    c.RemainingRoot();
    const sf k = fmin_sse(fmax_sse(dist * sf(kRateDist), sf(0.0f)), sf(1.0f)) * sf(5.5f) + sf(1.0f);
    if (rem > sf(0.0f)) {
      const sf v = dist / rem;
      if (v > sf(0.0f)) rate = k / v;
    }
  }
  c.SetRate(float(fmin_sse(fmax_sse(rate, sf(kRateMin)), sf(kRateMax))));
  p.flags |= 2;
}

}  // namespace

void DodgeToWallProcOnEnter(DodgeToWallProc& p, const DodgeToWallData& r, DodgeToWallProcCalls& c) {
  c.StateOnEnter();
  p.pos = r.pos;
  p.normal = r.normal;
  p.joint = r.material;
  p.entity = c.HandleLive(r.handle) ? c.HandleId(r.handle) : r.id;
  p.speed = 0.0f;
  const uint8_t f = p.flags;
  p.flags = uint8_t((((uint8_t(r.f50 << 2) ^ f) & 4) ^ f) & 0xfc & 0xe7);
  c.MacroSet(0x20000);
  LocalFrame(p, c);

  // The flat direction to the wall point.
  const Vec3 a = c.ActorPosition();
  const sf dx = sf(p.pos.x) - sf(a.x), dy = sf(p.pos.y) - sf(a.y), dz = sf(p.pos.z) - sf(a.z);
  const sf adz = Abs(dz), adx = Abs(dx);
  const sf m = fmax_sse(fmax_sse(adz, sf(0.0f)), adx);
  Vec3 dir{float(dx), 0.0f, float(dz)};
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m;
    const sf zs = dz * s, xs = dx * s;
    const sf k = sf(1.0f) / SqrtSS(zs * zs + xs * xs);
    dir = {float(k * xs), 0.0f, float(k * zs)};
  }
  c.DirectionTag(dir);
  c.Stance(r.stance);
  c.RequestClip(kClip);
  p.t0 = float(fmax_sse(sf(c.ActorValue(kWarpStart)), sf(0.0f)));
  p.t1 = c.ActorValue(kWarpEnd);
  if (!(sf(p.t1) >= sf(0.0f))) p.t1 = c.ClipDuration();

  // The mover's speed toward the target.
  const Vec3 a2 = c.ActorPosition();
  const sf x = sf(p.target.x) - sf(a2.x), z = sf(p.target.z) - sf(a2.z), y = sf(p.target.y) - sf(a2.y);
  const sf mu = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
  sf ux(0.0f), uy(0.0f), uz(0.0f);
  if (mu > sf(0.0f)) {
    const sf s = sf(1.0f) / mu;
    const sf ys = s * y, zs = s * z, xs = s * x;
    const sf k = sf(1.0f) / SqrtSS((ys * ys + xs * xs) + zs * zs);
    ux = k * xs, uy = k * ys, uz = k * zs;
  }
  Vec3 v;
  const sf len(c.MoverVelocity(&v));
  p.speed = float(((uy * sf(v.y) + ux * sf(v.x)) + uz * sf(v.z)) * len);
  const bool warp = (p.flags & 4) || sf(p.speed) > sf(4.0f);
  p.flags = uint8_t((p.flags & 0xf7) | (warp ? 8 : 0));
  if (warp) {
    // Start the clip where its root motion from there to t1 covers the distance to the wall point.
    const launch::RootDelta rd = c.RootDelta(p.t0, p.t1);
    const sf rx(rd.t.x), ry(rd.t.y), rz(rd.t.z);
    const sf mr = fmax_sse(fmax_sse(Abs(rz), Abs(ry)), Abs(rx));
    const sf sr = sf(1.0f) / mr;
    const sf rxs = sr * rx, rys = sr * ry, rzs = sr * rz;
    const sf rl = SqrtSS((rys * rys + rxs * rxs) + rzs * rzs) * mr;
    const sf root = sf(0.0f) < mr ? rl : sf(0.0f);
    const sf md = fmax_sse(fmax_sse(Abs(dy), adz), adx);
    const sf sd = sf(1.0f) / md;
    const sf dxs = sd * dx, dys = sd * dy, dzs = sd * dz;
    sf ratio(1.0f);
    if (root > sf(0.0f)) {
      const sf dl = SqrtSS((dys * dys + dxs * dxs) + dzs * dzs) * md;
      ratio = (sf(0.0f) < md ? dl : sf(0.0f)) / root;
    }
    const sf k = fmin_sse(fmax_sse(ratio, sf(0.0f)), sf(1.0f));
    c.SetClipTime(float((sf(1.0f) - k) * (sf(p.t1) - sf(p.t0)) + sf(p.t0)));
  }
  c.MoverFlagsSet();
  c.MoverLimits(-8.0f, -15.0f, FloatFromBits(0x41490fdb));
  c.DodgeClearCooldown();
  if (!(p.flags & 4)) c.DodgeStart(0x13, dir);
  c.BodySize();
  p.line = c.WebLine(p.pos);
  Rate(p, c);
}

void DodgeToWallProcOnExit(DodgeToWallProc& p, DodgeToWallProcCalls& c) {
  c.BaseOnExit();
  if (c.HasMacro()) c.MacroClear(0x20000);
  if (c.HasDodgeManager()) c.DodgeContinue();
  if (c.HasTargetTracker()) c.TargetTrackerClear();
  c.BodySizeClear();
  c.MoverFlagsClear();
  if (c.ZBias() != 0) c.ZBiasClear();
  c.Release(p.line);
  p.line = 0;
}

void DodgeToWallProcFollow(DodgeToWallProc& p, DodgeToWallProcCalls& c) {
  if (c.EntityFound(p.entity)) {
    if (p.joint < 0) {
      const Mat4* x = c.EntityXform();
      const Mat4& m = x ? *x : Identity();
      p.normal = Dir(p.localNormal, m);
      p.pos = Point(p.localPos, m);
    } else if (c.EntityLive() && c.EntityJoint(p.joint)) {
      const Mat4 m = Mul(c.EntityBone(p.joint), *c.EntityXform());
      p.normal = Dir(p.localNormal, m);
      p.pos = Point(p.localPos, m);
    }
  }
  Target(p);
}

void DodgeToWallProcMotion(DodgeToWallProc& p, DodgeToWallProcCalls& c) {
  const Mat4 A = c.ActorXform();
  // Face the wall: the flattened normal, negated.
  sf fx(p.normal.x), fz(p.normal.z);
  const sf mf = fmax_sse(fmax_sse(Abs(fz), sf(0.0f)), Abs(fx));
  if (mf > sf(0.0f)) {
    const sf s = sf(1.0f) / mf;
    const sf zs = s * fz, xs = s * fx;
    const sf k = sf(1.0f) / SqrtSS(zs * zs + xs * xs);
    fz = k * zs, fx = k * xs;
  }
  const Vec3 facing0{float(-fx), -0.0f, float(-fz)};
  Vec3 disp{0.0f, 0.0f, 0.0f}, facing = facing0;
  bool turn = true;
  const Vec3 pos{A.r[3].x, A.r[3].y, A.r[3].z};
  Vec3 err;
  if (!(p.flags & 1)) {
    Rate(p, c);
    anim::WarpRequest q{};
    q.pos = p.target;
    q.dir = facing0;
    q.from = {kOneE30, kOneE30, kOneE30};
    q.forward = {kOneE30, kOneE30, kOneE30};
    q.hRate = q.vRate = 5.0f;
    q.maxSpeed = q.maxTurn = 100000.0f;
    q.t0 = p.t0;
    q.t1 = p.t1;
    q.flip = ((sf(facing0.y) * sf(A.r[2].y) + sf(facing0.x) * sf(A.r[2].x)) + sf(facing0.z) * sf(A.r[2].z)) > sf(0.0f);
    q.keepDir = 0;
    q.afterWindow = 0;
    q.scaled = 1;
    if (!c.Warp(q, &disp, &facing)) {
      facing = facing0;
      turn = false;
    }
    err = disp;
    if (!c.ClipPlaying()) {
      p.flags |= 1;
    } else if (sf(c.LayerTime()) > sf(p.t1)) {
      err = {float(sf(p.target.x) - sf(pos.x)), float(sf(p.target.y) - sf(pos.y)), float(sf(p.target.z) - sf(pos.z))};
    }
  } else {
    err = {float(sf(p.target.x) - sf(pos.x)), float(sf(p.target.y) - sf(pos.y)), float(sf(p.target.z) - sf(pos.z))};
  }
  // Keep the step's part along the flat direction to the target between 0 and the distance there.
  const sf dz = sf(p.target.z) - sf(pos.z), dx = sf(p.target.x) - sf(pos.x);
  sf ux, uy(0.0f), uz, dist(0.0f);
  if (Abs(dx) > sf(0.0001f) || Abs(dz) > sf(0.0001f)) {
    const sf m = fmax_sse(fmax_sse(Abs(dz), sf(0.0f)), Abs(dx));
    ux = dx, uz = dz;
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      const sf xs = dx * s, zs = dz * s;
      const sf l = SqrtSS(zs * zs + xs * xs);
      const sf k = sf(1.0f) / l;
      ux = xs * k, uz = zs * k;
      dist = l * m;
    }
  } else {
    ux = A.r[2].x, uy = A.r[2].y, uz = A.r[2].z;
  }
  const sf ex(err.x), ey(err.y), ez(err.z);
  const sf proj = (uy * ey + ux * ex) + uz * ez;
  const sf cl = fmin_sse(fmax_sse(proj, sf(0.0f)), dist);
  disp = {float((ex - ux * proj) + ux * cl), float((ey - uy * proj) + uy * cl), float((ez - uz * proj) + uz * cl)};
  if (!(p.flags & 0x10) && !(dist >= sf(0.5f))) {
    p.flags |= 0x10;
    c.Near();
  }
  c.Move(disp, facing, turn);
  c.Feet({float(sf(0.2f) * sf(p.normal.x)), float(sf(0.2f) * sf(p.normal.y)), float(sf(0.2f) * sf(p.normal.z))});
  c.Push({float(sf(0.5f) * sf(p.normal.x)), float(sf(0.5f) * sf(p.normal.y)), float(sf(0.5f) * sf(p.normal.z))});
}

uint32_t CombatLocation(CombatLocationCalls& c) {
  if (c.Macro(0x100000)) {
    const uint8_t* b = c.BeamIdle();
    return b && (b[0x1a8] & 8) ? 0xcebd9429 : 0xa037459e;
  }
  if (c.Macro(0x1c000) || c.WallGrasp()) return 0x2500434;
  if (c.Macro(0x80000)) return 0xcebd9429;
  return sf(0.0f) >= sf(c.MoverF6dc()) ? 0x17ea5606 : 0x28320e0e;
}

void DodgeToWallOnEnter(DodgeToWallDriver& d, const DodgeToWallData& r, DodgeToWallDriverCalls& c) {
  c.BaseOnEnter();
  d.holdRead = 0;
  d.start = -1.0;
  d.holdEvent = kOneE30;
  d.normal = r.normal;
  d.entity = c.HandleLive(r.handle) ? c.HandleId(r.handle) : r.id;
  c.TmMinTime(kMinTime);
  c.CameraModes();
  c.CameraReset();
  c.LookAway({float(-sf(d.normal.x)), float(-sf(d.normal.y)), float(-sf(d.normal.z))});
  c.CollisionScale(FloatFromBits(0x3f8147ae));
}

void DodgeToWallOnExit(DodgeToWallDriverCalls& c) {
  c.BaseOnExit();
  c.CollisionScaleReset();
  if (c.HasCache288()) c.Cache288Exit();
  if (c.HasCache138()) c.Cache138Normal({0.0f, 0.0f, 0.0f});
  if (c.HasCache1e8()) c.Cache1e8Exit();
  if (c.HasDodgeManager()) c.DodgeWallNormalClear();
  if (c.HasCache110()) c.Cache110Exit();
}

void DodgeToWallUpdate(DodgeToWallDriver& d, DodgeToWallDriverCalls& c) {
  if (!d.holdRead) {
    d.holdEvent = c.ActorValue(kHoldEvent);
    d.holdRead = 1;
  }
  if (sd(0.0) > sd(d.start)) {
    if ((c.ProcFlags() & 1) || (!(sf(0.0f) > sf(d.holdEvent)) && sf(c.TimeInPhase()) > sf(d.holdEvent)))
      d.start = c.Clock();
  }
  const Vec3 n = c.ProcNormal();
  const sf nx(n.x), nz(n.z), zero(0.0f);
  const sf m = fmax_sse(fmax_sse(Abs(zero), Abs(nz)), Abs(nx));
  Vec3 out;
  if (m > sf(0.0f)) {
    const sf s = sf(1.0f) / m;
    const sf xs = s * nx, ys = s * zero, zs = s * nz;
    const sf k = sf(1.0f) / SqrtSS((ys * ys + xs * xs) + zs * zs);
    out = {float(k * xs), float(k * ys), float(k * zs)};
  } else {
    out = c.ActorForward();
  }
  d.normal = out;
  const Vec3 neg{float(-sf(out.x)), float(-sf(out.y)), float(-sf(out.z))};
  c.Cache288Normal(neg);
  c.Cache138Normal(out);
  c.Cache1e8Normal(out);
  c.DodgeWallNormal(out);
  c.LookAway(neg);
}

bool DodgeToWallCheck(const DodgeToWallDriver& d, DodgeToWallDriverCalls& c) {
  if (sd(0.0) > sd(d.start)) return false;
  if (c.LedgeGrab() || c.WallRun() || c.Tm1c0() || c.Parry() || c.Tm1f8() || c.Melee(0.2f) || c.Tm260()) return true;
  if (c.Tm688(sf(0.5f) > sf(c.MoverHeight()) ? 0 : 2)) return true;
  if (c.Roll() || c.WallJump(d.normal)) return true;
  const sf maxT(c.MaxTimeOnWall());
  const bool gone = d.entity != 0 && !c.EntityFound(d.entity);
  const sf t = narrow(sd(c.Clock()) - sd(d.start));
  if (t > maxT || (t > sf(0.0f) && gone))
    return c.Fall({float(sf(3.0f) * sf(d.normal.x)), float(sf(3.0f) * sf(d.normal.y) - sf(0.01f)),
                   float(sf(3.0f) * sf(d.normal.z))});
  return false;
}

}  // namespace msm2::state
