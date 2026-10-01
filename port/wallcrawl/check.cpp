// HeroStateWallCrawlMoveLocal transitions.
#include "msm2/wallcrawl.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kIdle = F(0x3ca3d70a);  // 0.02

// 0x144eba0: |a.b| under 0.75 (0.85 for a negative dot).
bool Apart(const Vec3& a, const Vec3& b) {
  const float d = D(a.y, b.y, a.x, b.x, a.z, b.z);
  const float thr = 0.0f <= d ? F(0x3f400000) : F(0x3f59999a);
  return thr > Abs(d);
}

Vec3 Position(const MoveEnv& e) {
  if (!e.hasXform) return {-1048576.0f, -1048576.0f, -1048576.0f};
  return V(e.xform.r[3]);
}

// 0x13e86a5: inline Norm with the scale products in s*v order.
Vec3 NormSV(const Vec3& a) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(a.z)), fabs_bits(sf(a.y))), fabs_bits(sf(a.x)));
  if (!(m > 0.0f)) return a;
  const sf s = sf(1.0f) / m;
  const sf x = s * a.x, y = s * a.y, z = s * a.z;
  const sf k = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

}  // namespace

bool Upright(const Vec3& mu) { return mu.y > 0.0f && !Apart(mu, {0.0f, 1.0f, 0.0f}); }

bool CeilingContact(MoveWorld& w) {
  int32_t n = 0;
  const uint8_t* a = w.Contacts(&n);
  if (!a) return false;
  for (int32_t i = 0; i < n; ++i) {
    const uint8_t* c = a + 0x134 * i;
    Vec3 nr, p, q;
    __builtin_memcpy(&nr, c + 0x104, 12);
    __builtin_memcpy(&p, c + 0x110, 12);
    __builtin_memcpy(&q, c + 0x128, 12);
    const float dot = float(((sf(q.x) - p.x) * nr.x + (sf(q.y) - p.y) * nr.y) + (sf(q.z) - p.z) * nr.z);
    if (dot > F(0x3ba3d70a) && !(nr.y >= 0.0f)) return true;
  }
  return false;
}

bool EdgeTurn(const Mat3& m, float stickAng, float limitDeg, bool flip, const MoveEnv& e, MoveWorld& w) {
  Vec3 p, n;
  bool side;
  if (!w.EdgeRecord(&p, &n, &side)) return false;
  const Vec3 pos = Position(e);
  const float q = float((sf(n.x) * n.x + sf(n.y) * n.y) + sf(n.z) * n.z);
  const float num = float(((sf(p.y) - pos.y) * n.y + (sf(p.x) - pos.x) * n.x) + (sf(p.z) - pos.z) * n.z);
  const float k = F(0x26901d7d) < Abs(q) ? float(sf(num) / q) : 0.0f;
  const Vec3 off{float(sf(n.x) * k), float(sf(n.y) * k), float(sf(n.z) * k)};
  if (Len(off) > float(sf(F(0x3f400000)) + F(0x3ba3d70a))) return false;

  const Vec3 pu = w.PlatformUp();
  const Vec3& mu = e.moverUp;
  const float dd = D(pu.y, mu.y, pu.x, mu.x, pu.z, mu.z);
  const float thr = 0.0f <= dd ? F(0x3e800000) : F(0x3f59999a);
  Vec3 v;
  if (!(Abs(dd) >= thr)) {
    v = CameraSteer(w.CameraXform(), m, stickAng, e.mode);
  } else {
    const Vec3& r1 = m.r[1];
    const float sd = D(r1.x, pu.x, r1.y, pu.y, r1.z, pu.z);
    const float sg = 0.0f <= sd ? 1.0f : -1.0f;
    Vec3 up{float(sf(r1.x) * sg), float(sf(r1.y) * sg), float(sf(r1.z) * sg)};
    if (flip) up = r1;
    v = w.Stick({true, kIdle, 0.0f, &up, stick::kMoveX, stick::kMoveY, false, true, 0}, nullptr, nullptr);
  }
  const float dd2 = float((sf(n.x) * v.x + sf(n.y) * v.y) + sf(v.z) * n.z);
  if (!(Abs(dd2) >= Cos(float(sf(limitDeg) * F(0x3c8efa35))))) return false;
  return side ? !(dd2 >= 0.0f) : dd2 > 0.0f;
}

bool CheckTransitions(const MoveLocal& d, const MoveEnv& e, MoveWorld& w) {
  const bool locked = (e.tm7c0 >> 30 & 1) && (e.tm7c8 >> 9 & 1);
  bool zip = false, zipReady = false;
  if (!locked) {
    zip = e.tm7ff >> 6 & 1;
    zipReady = w.ActorQuery(0x1454190);
  }
  const bool b5 = e.tm7ff >> 5 & 1;
  bool animEnd = false;
  if (d.forceFace && kIdle >= d.b.stickMag) animEnd = w.AnimTime() >= d.forceEnd || w.AnimNearEnd();
  const Vec3 pu = w.PlatformUp();
  const bool ceiling = !b5 && CeilingContact(w);
  const Mat3 M = MulMat3(d.frame, Wall(d));
  const Vec3& md = d.moveDir;
  const Vec4 *w0 = &d.b.wall.r[0], *w1 = &d.b.wall.r[1], *w2 = &d.b.wall.r[2];
  const Vec3 wm{D(md.y, w1->x, w0->x, md.x, md.z, w2->x), D(md.y, w1->y, w0->y, md.x, md.z, w2->y),
                D(md.y, w1->z, w0->z, md.x, md.z, w2->z)};
  const bool unforced = !d.animForce && !d.forceFace;

  if (w.Tm5a0(ceiling, true)) {
    if (ceiling) w.PostEvent(e.actorId);
    return true;
  }
  if (e.mover460 && !(float(sf(Position(e).y) - e.mover394.y) >= 0.5f) && !w.Tm1138880() &&
      w.Tm5a0(true, false))
    return true;

  bool r;
  if (zip) {
    if (zipReady && w.TmWebZip()) return true;
    r = w.Tm450();
  } else {
    const Vec3& mu = e.moverUp;
    const float upDot = D(mu.y, pu.y, mu.x, pu.x, mu.z, pu.z);
    if (Upright(mu)) {
      if (w.Tm68(true, 0xddf8fe39)) return true;
    } else {
      if (unforced && !b5 && w.Tm5a8(wm)) return true;
      if (locked && !b5 && w.Tm5a0(true, false)) return true;
    }
    if (Upright(mu) || upDot >= F(0x3f333333)) {
      if (w.TmGroundJump() || w.TmJump()) return true;
    } else if (!b5) {
      if (w.Tm7a0(mu) || w.Tm598() || w.Tm5a0(false, false)) return true;
    }
    if (w.Tm260()) return true;
    if (unforced && w.Tm6c0()) return true;
    if (w.TmWallRun({-M.r[1].x, -M.r[1].y, -M.r[1].z})) return true;
    if (w.TargetTransition()) return true;
    r = w.TmWebZip();
  }
  if (r) return true;

  if (w.Tm4c8() || w.Tm728() || w.Tm113bab0(0x942cec71) || w.Tm280() || w.Tm570(0.0f)) return true;
  if (((d.animForce && !(kIdle >= d.b.stickMag)) || d.reversed) && w.Tm538()) return true;
  if (unforced && w.Tm560(wm)) return true;
  const bool small = kIdle > d.mag;
  if ((animEnd || small) && w.Tm530(small)) return true;
  if (EdgeTurn(M, d.b.stickAng, 25.0f, d.objFlip, e, w) && w.Tm530(true)) return true;
  return w.Tm250();
}

bool IdleCheckTransitions(IdleLocal& d, const MoveEnv& e, MoveWorld& w) {
  const bool locked = (e.tm7c0 >> 30 & 1) && (e.tm7c8 >> 9 & 1);
  const bool zip = !locked && (e.tm7ff >> 6 & 1);
  const bool zipReady = !locked && (e.tm7ff >> 7 & 1);
  const bool b5 = e.tm7ff >> 5 & 1;
  if (d.retry && e.idleGate) {
    if (w.Tm660()) return true;
    d.retry = 0;
  }
  const Vec3 pu = w.PlatformUp();
  if (w.ActionBusy() > 0) return false;
  const bool ceiling = !b5 && CeilingContact(w);
  if (w.Tm5a0(ceiling, true)) {
    if (ceiling) w.PostEvent(e.actorId);
    return true;
  }
  if (e.mover460 && !(float(sf(Position(e).y) - e.mover394.y) >= 0.5f) && !w.Tm1138880() &&
      w.Tm5a0(true, false))
    return true;

  const Vec3& mu = e.moverUp;
  bool r;
  if (zip) {
    if (zipReady && w.TmWebZip()) return true;
    r = w.Tm450();
  } else {
    const float upDot = D(mu.x, pu.x, mu.y, pu.y, mu.z, pu.z);
    const bool up = Upright(mu);
    r = false;
    if (up) {
      if (w.Tm70()) return true;
      r = w.Tm68(false, 0xffffffff);
    } else if (locked && !b5) {
      r = w.Tm5a0(true, false);
    }
    if (r) return true;
    if (up || upDot >= F(0x3f333333)) {
      r = w.TmGroundJump() || w.TmJump();
    } else if (!b5) {
      r = w.Tm7a0(mu) || w.Tm598() || w.Tm5a0(false, false);
    }
    if (r) return true;
    if (w.Tm260()) return true;
    r = w.TmWebZip();
  }
  if (r) return true;
  if (w.Tm4c8() || w.Tm728() || w.Tm113bab0(0) || w.Tm280() || w.Tm250()) return true;
  if (w.Tm570(w.TimeInState())) return true;

  Vec3 t;
  if (!(Abs(D(pu.y, mu.y, pu.x, mu.x, pu.z, mu.z)) >= F(0x3f733333)))
    t = {float(sf(mu.y) * pu.z - sf(mu.z) * pu.y), float(sf(mu.z) * pu.x - sf(mu.x) * pu.z),
         float(sf(mu.x) * pu.y - sf(mu.y) * pu.x)};
  else
    t = V(e.xform.r[0]);
  const Vec3 a{float(sf(t.y) * mu.z - sf(mu.y) * t.z), float(sf(mu.x) * t.z - sf(mu.z) * t.x),
               float(sf(mu.y) * t.x - sf(t.y) * mu.x)};
  const Mat3 B = BasisFromDirY(mu, NormSV(a));
  const Vec3 c = V(w.ViewXform().r[2]);
  const Vec3& r1 = B.r[1];
  const bool flip = D(c.x, pu.x, c.y, pu.y, c.z, pu.z) > 0.0f && !(D(c.y, r1.y, c.x, r1.x, c.z, r1.z) >= F(0xbf000000));
  if (EdgeTurn(B, d.b.stickAng, 30.0f, flip, e, w)) return false;
  return w.Tm538();
}

}  // namespace msm2::wallcrawl
