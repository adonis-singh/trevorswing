// HeroStateWallCrawlMoveLocal move batch 0x13ee5e0: vf28 0x13ec700 (with 0x13e7c20, 0x13ee820), vf29 0x13ec820
// (with 0x13ed940, 0x3113e30) and the frame message.
#include "base.h"

namespace msm2::wallcrawl {
namespace {

using namespace util;

constexpr float kIdle = 0.02f;  // .data 0x99c1820

// 0x13e7c20(actor): phase of the crawl clip on layer 0 or 0x17: 0.5, 0.25 or 0.75 when its parameters and
// fields allow, else 0.
float ClipPhase(MoveWorld& w) {
  uint32_t h;
  Vec3 f;
  if (!w.PhaseClip(&h, &f)) return 0.0f;
  float a = 0.0f, b = 0.5f;
  if (h == 0x428afc8e) {
    w.ClipParam(0xf8d44865, &a);
    w.ClipParam(0xa1eeb2b6, &b);
  }
  if (Abs(a) > 1.0f || Abs(0.5f - b) > F(0x3dcccccd) || 0.0f > f.x || f.z >= 0.5f) return 0.0f;
  if (!(f.z > -0.5f)) return 0.5f;
  return f.y <= f.z ? 0.75f : 0.25f;
}

// 0x13ee820: root motion of layer 0 from now to endPhase, in world space; object +0x118 aims at it, at its own
// position, or stops (mode 1) by where the actor stands between them.
void AimEnd(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  float phase, len;
  if (!w.Layer0(&phase, &len)) return;
  const Mat4& M = e.xform;
  const float t = fmax_sse(float(sf(len) * phase - dt), 0.0f);
  Quat q0, q1;
  Vec3 t0, t1;
  w.Root(0.0f, t, &q0, &t0);
  w.Root(t, d.endPhase, &q1, &t1);
  const sf nx = -sf(q0.x), ny = -sf(q0.y), nz = -sf(q0.z), qw = q0.w;
  const sf inv = sf(1.0f) / ((ny * ny + nx * nx) + (qw * qw + nz * nz));
  const Vec3 p = Rotate(t1, Quat{float(nx * inv), float(ny * inv), float(nz * inv), float(qw * inv)});
  const Vec4 &r0 = M.r[0], &r1 = M.r[1], &r2 = M.r[2], &T = M.r[3];
  const Vec3 W{float((sf(r1.x) * p.y + sf(r0.x) * p.x) + (sf(r2.x) * p.z + T.x)),
               float((sf(r1.y) * p.y + sf(r0.y) * p.x) + (sf(r2.y) * p.z + T.y)),
               float((sf(r1.z) * p.y + sf(r0.z) * p.x) + (sf(r2.z) * p.z + T.z))};
  if (!e.hasObj) return;
  const Vec3 c = w.ObjPos();
  const sf wcx = sf(W.x) - c.x, wcy = sf(W.y) - c.y, wcz = sf(W.z) - c.z;
  const sf s = ((sf(W.y) - T.y) * wcy + (sf(W.x) - T.x) * wcx) + (sf(W.z) - T.z) * wcz;
  if (!(s > 0.0f)) {
    w.ObjMode(3);
    w.ObjTarget(W);
    return;
  }
  const sf s2 = (wcx * (sf(T.x) - c.x) + wcy * (sf(T.y) - c.y)) + wcz * (sf(T.z) - c.z);
  if (s2 >= 0.0f) {
    w.ObjMode(1);
    return;
  }
  w.ObjMode(3);
  w.ObjTarget(c);
}

}  // namespace

float Approach(float cur, float tgt, float acc, float dec, float dt) {
  const float sc = 0.0f <= cur ? 1.0f : -1.0f;
  float st = tgt < 0.0f ? -1.0f : 0.0f;
  st = 0.0f < tgt ? 1.0f : st;
  const float s = st == 0.0f ? sc : st;
  const float a = float(sf(cur) * s), b = float(sf(tgt) * s);
  const float r = b > a ? fmin_sse(float(sf(acc) * dt + a), b) : fmax_sse(float(sf(a) - sf(dec) * dt), b);
  return float(sf(r) * s);
}

float Speed(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  const SpeedConfig& c = e.cfg;
  int32_t m = !(c.slowMag > d.mag) ? 0x18 : 0x17;
  if (d.slowOnly) m = 0x17;
  bool boost = false;
  if (d.boostOk) {
    const uint32_t fm = w.FaceMode();
    boost = !((e.tm7c0 >> 21) & 1) && fm != 4;
  }
  if (boost && w.TmBit802_6()) m = 0x19;
  int32_t cur = d.speedMode;
  if (m != cur) {
    if (m > cur || d.modeTime > F(0x3dcccccd)) {
      d.speedMode = m;
      d.modeTime = 0.0f;
      cur = m;
    } else {
      d.modeTime = float(sf(d.modeTime) + dt);
    }
  }
  const float x = d.mag, a = fmin_sse(c.slowMag, 1.0f);
  if (cur == 0x17) {
    const sf lo = c.slowMin, span = sf(c.slowMax) - lo;
    float t;
    if (Abs(a) > F(0x38d1b717)) {
      t = fmin_sse(fmax_sse(float(sf(x) / a), 0.0f), 1.0f);
    } else {
      t = 0.0f;
      if (x >= 0.0f) t = 0.0f < x ? 1.0f : 0.5f;
    }
    return float(span * t + lo);
  }
  if (cur == 0x18) {
    const sf lo = c.fastMin, span = sf(c.maxSpeed) - lo;
    const float k = float(sf(1.0f) - a);
    float t;
    if (Abs(k) > F(0x38d1b717)) {
      t = fmin_sse(fmax_sse(float((sf(x) - a) / k), 0.0f), 1.0f);
    } else {
      t = 0.0f;
      if (x >= a) t = a < x ? 1.0f : 0.5f;
    }
    return float(span * t + lo);
  }
  if (cur == 0x19) return float(sf(Ramp(x, F(0x3dcccccd), 1.0f)) * (sf(c.boostMax) - c.boostMin) + c.boostMin);
  return c.maxSpeed;
}

void Clip(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  d.clipPhase = F(0x7149f2ca);
  d.clipHash = 0;
  const uint32_t h = e.altClip ? 0xd767df82 : 0x428afc8e;
  if (w.AnimLayer(h) && kIdle > d.stickMag) {
    const float f = ClipPhase(w);
    if (f >= 0.0f) {
      d.clipPhase = f;
      d.animForce = 1;
      d.clipHash = 0x942cec71;
    }
  }
  if (!d.forceFace) return;
  AimEnd(d, dt, e, w);
  if (!d.forceFace) return;
  const float t = w.AnimTime();
  if ((t > d.endPhase && kIdle < d.stickMag) || !e.animA0 || e.animA8) {
    d.forceFace = 0;
    d.clipHash = h;
    w.ObjMode(1);
  }
}

void Displace(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  const float tgt = Speed(d, dt, e, w);
  const Vec3 P = e.moverPos, n = e.moverNormal;
  const float inv = 0.0f < e.moverDt ? float(sf(1.0f) / e.moverDt) : 0.0f;
  const sf vx = sf(inv) * ((sf(P.x) - e.moverPrev.x) - e.moverStep.x);
  const sf vy = ((sf(P.y) - e.moverPrev.y) - e.moverStep.y) * inv;
  const sf vz = ((sf(P.z) - e.moverPrev.z) - e.moverStep.z) * inv;
  const sf k = (vx * n.x + vy * n.y) + vz * n.z;
  const Vec3 v{float(vx - sf(n.x) * k), float(vy - sf(n.y) * k), float(vz - sf(n.z) * k)};
  const float speed = Approach(fmin_sse(Len(v), e.cfg.maxSpeed), tgt, 10.0f, 15.0f, dt);

  const Vec3 F0 = d.faceDir, r0 = V(d.wall.r[0]), r1 = V(d.wall.r[1]), r2 = V(d.wall.r[2]);
  const Vec3 fw{D(F0.y, r1.x, F0.x, r0.x, F0.z, r2.x), D(F0.y, r1.y, F0.x, r0.y, F0.z, r2.y),
                D(F0.y, r1.z, F0.x, r0.z, F0.z, r2.z)};
  d.disp = {float(sf(fw.x) * speed * dt), float(sf(fw.y) * speed * dt), float(sf(fw.z) * speed * dt)};
  d.dir = fw;
  const Vec3 m2 = V(e.xform.r[2]);

  if (d.forceFace) {
    const sf s = Abs(w.RootMotion().z);
    d.disp = {float(s * fw.x), float(s * fw.y), float(s * fw.z)};
    const Mat3 L = MulMat3(d.frame, Wall(d));
    const Vec3 q = d.forcedDir2;
    const Vec3 qw{D(q.x, L.r[0].x, q.y, L.r[1].x, q.z, L.r[2].x), D(q.x, L.r[0].y, q.y, L.r[1].y, q.z, L.r[2].y),
                  D(q.x, L.r[0].z, q.y, L.r[1].z, q.z, L.r[2].z)};
    const bool ahead = D(qw.y, m2.y, qw.x, m2.x, qw.z, m2.z) > F(0x3dcccccd);
    Vec3 face = m2;
    w.RequestFacing(&face, {qw, 100000.0f, 0.0f, F(0x7149f2ca), ahead, 0, 1});
    d.dir = face;
    return;
  }

  Vec3 dir, nrm;
  if (d.animForce) {
    const sf s = Abs(w.RootMotion().z);
    d.disp = {float(s * fw.x), float(s * fw.y), float(s * fw.z)};
    const sf l = (sf(d.disp.y) * d.disp.y + sf(d.disp.x) * d.disp.x) + sf(d.disp.z) * d.disp.z;
    const float len = std::sqrt(float(l));
    const float idt = F(0x2edbe6ff) < Abs(dt) ? float(sf(1.0f) / dt) : 0.0f;
    const float r = float((sf(len) * idt) / speed);
    const float t = Sat(F(0x2edbe6ff) < Abs(speed) ? r : 0.0f);
    nrm = MulMat3(d.frame, Wall(d)).r[1];
    dir = SlerpDir(m2, fw, t);
  } else {
    Vec3 disp = d.disp, target{0, 0, 0}, offset{0, 0, 0};
    dir = fw;
    if (!w.TrackerQuery(&disp, &dir, &target, &offset, e.mover2f8)) return;
    const Vec3 p = w.ActorPosition();
    const Vec3 a{float(sf(offset.x) + p.x), float(sf(offset.y) + p.y), float(sf(offset.z) + p.z)};
    const Vec3 mt = MoveTowardsV(a, target, 0.25f, dt);
    const Vec3 p2 = w.ActorPosition();
    d.disp = {float(sf(mt.x) - p2.x), float(sf(mt.y) - p2.y), float(sf(mt.z) - p2.z)};
    nrm = e.mover2f8;
    dir = SlerpDir(m2, dir, 0.25f);
  }
  const sf k2 = D(dir.x, nrm.x, dir.y, nrm.y, dir.z, nrm.z);
  d.dir = Norm({float(sf(dir.x) - k2 * nrm.x), float(sf(dir.y) - k2 * nrm.y), float(sf(dir.z) - k2 * nrm.z)});
}

void Frame(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  Move(d, dt, e, w);
  Clip(d, dt, e, w);
  Displace(d, dt, e, w);
  w.MessageField(0xcb86ef8f, &d.disp, 12);
  w.MessageField(0xb37847ee, &d.dir, 12);
  w.MessageField(0xaed29f20, &d.clipHash, 4);
  w.MessageField(0xa8ee1a0a, &d.clipPhase, 4);
  w.MessageField(0x8011f4c8, &d.speedMode, 4);
  w.MessageField(0xbcb74ebf, &d.f29c, 4);
  w.MessageField(0xc6d5613e, &d.f1fc, 4);
  w.SendMessage();
  d.prevMode = d.speedMode;
}

void PhaseB(MoveLocal& d, float dt, const Mat4& xform, BaseWorld& w) { base::PhaseB(d, dt, xform, w); }
void CameraFade(MoveLocal& d, const Mat4& xform, BaseWorld& w) { base::CameraFade(d, xform, w); }

}  // namespace msm2::wallcrawl
