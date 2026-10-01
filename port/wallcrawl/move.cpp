// HeroStateWallCrawlMoveLocal motion 0x13eb1f0 and its steer helpers 0x13eec30, 0x13ef150, 0x13edb70, 0x13ed250.
#include <cmath>

#include "msm2/camera.h"
#include "msm2/wallcrawl.h"

namespace msm2::wallcrawl {
namespace {

using camera::MulMat3;

constexpr float F(uint32_t b) { return FloatFromBits(b); }

// (a1*b1 + a2*b2) + a3*b3
float D(float a1, float b1, float a2, float b2, float a3, float b3) {
  return float((sf(a1) * b1 + sf(a2) * b2) + sf(a3) * b3);
}
Vec3 V(const Vec4& v) { return {v.x, v.y, v.z}; }
float Abs(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) & 0x7fffffffu); }
// vmaxss(vmaxss(|z|,|y|),|x|) > 0: the test of the inline Norm.
bool Nonzero(const Vec3& v) { return fmax_sse(fmax_sse(Abs(v.z), Abs(v.y)), Abs(v.x)) > 0.0f; }
Mat3 Wall(const MoveLocal& d) { return {{V(d.wall[0]), V(d.wall[1]), V(d.wall[2])}}; }
// v times the inverse of the wall frame.
Vec3 ToFrame(const Vec3& s, const Mat3& m) {
  const Mat3 I = Inverse(m);
  return {D(s.y, I.r[1].x, s.x, I.r[0].x, s.z, I.r[2].x), D(s.y, I.r[1].y, s.x, I.r[0].y, s.z, I.r[2].y),
          D(s.y, I.r[1].z, s.x, I.r[0].z, s.z, I.r[2].z)};
}
// moveDir in world space, the grouping of the two steer helpers' alternate-angle test.
Vec3 MoveWorldAlt(const MoveLocal& d) {
  const Vec3 p = d.moveDir, r0 = V(d.wall[0]), r1 = V(d.wall[1]), r2 = V(d.wall[2]);
  return {D(p.y, r1.x, p.x, r0.x, p.z, r2.x), D(p.y, r1.y, p.x, r0.y, p.z, r2.y),
          D(p.y, r1.z, p.x, r0.z, p.z, r2.z)};
}
// moveDir in world space, the grouping of the helpers' return value.
Vec3 MoveWorldOut(const MoveLocal& d) {
  const Vec3 p = d.moveDir, r0 = V(d.wall[0]), r1 = V(d.wall[1]), r2 = V(d.wall[2]);
  return {D(p.x, r0.x, p.y, r1.x, p.z, r2.x), D(p.y, r1.y, p.x, r0.y, p.z, r2.y),
          D(p.y, r1.z, p.x, r0.z, p.z, r2.z)};
}
// (L row 0, row 1, row 2) . v with the grouping (v.y*L[i].y + L[i].x*v.x) + v.z*L[i].z.
Vec3 DotRows(const Mat3& L, const Vec3& v) {
  return {D(v.y, L.r[0].y, L.r[0].x, v.x, v.z, L.r[0].z), D(v.y, L.r[1].y, L.r[1].x, v.x, v.z, L.r[1].z),
          D(v.y, L.r[2].y, L.r[2].x, v.x, v.z, L.r[2].z)};
}
// v*B as a row vector, grouping (v.y*B[1][j] + v.x*B[0][j]) + v.z*B[2][j].
Vec3 RowMul(const Vec3& v, const Mat3& B) {
  return {D(v.y, B.r[1].x, v.x, B.r[0].x, v.z, B.r[2].x), D(v.y, B.r[1].y, v.x, B.r[0].y, v.z, B.r[2].y),
          D(v.y, B.r[1].z, v.x, B.r[0].z, v.z, B.r[2].z)};
}
bool Eq0(float x) { return !std::islessgreater(x, 0.0f); }

}  // namespace

Vec3 Blend(const BlendArgs& s) {
  const float a = Abs(s.angle);
  if (!(a >= s.t0)) return s.a;
  const float lo = float(sf(90.0f) - s.t1);
  const Vec3 bs = s.angle >= 0.0f ? s.b : -s.b;
  if (!(a >= lo)) {
    const float span = float(sf(lo) - s.t0);
    const float w = Abs(span) > F(0x38d1b717) ? Sat(float((sf(a) - s.t0) / span)) : (s.t0 < a ? 1.0f : 0.5f);
    const float c = Cos(float(sf(w) * F(0x40490fdb)));
    return Norm(SlerpDir(s.a, bs, float((sf(1.0f) - c) * 0.5f)));
  }
  const float hi = float(sf(s.t1) + 90.0f);
  if (!(a >= hi)) return bs;
  const float span = float((sf(180.0f) - s.t2) - hi);
  const float w = Abs(span) > F(0x38d1b717) ? Sat(float((sf(a) - hi) / span)) : (hi < a ? 1.0f : 0.5f);
  const float c = Cos(float(sf(w) * F(0x40490fdb)));
  return Norm(SlerpDir(bs, -s.a, float((sf(1.0f) - c) * 0.5f)));
}

Vec3 CameraSteer(const Mat4& cam, const Mat3& L, float ang, int32_t mode) {
  const Vec3 c1 = V(cam.r[1]), c2 = V(cam.r[2]);
  const Vec3 l0 = L.r[0], l1 = L.r[1], l2 = L.r[2];
  const float f5 = D(c2.x, l2.x, c2.y, l2.y, c2.z, l2.z);
  const float f6 = D(c1.y, l1.y, c1.x, l1.x, c1.z, l1.z);
  const float deg = float(sf(ang) * F(0x42652ee0));
  bool flag = false;
  float a1 = deg;
  if (f5 >= F(0xbf000000)) {
    if (f5 > 0.5f && !(f6 >= F(0xbf000000))) {
      a1 = float(sf(ang) * F(0xc2652ee0));
      flag = true;
    }
  } else if (f6 > 0.5f) {
    const float m = 0.0f <= ang ? F(0x40490fdb) : F(0xc0490fdb);
    a1 = float((sf(ang) - m) * F(0x42652ee0));
    flag = true;
  }
  const Vec3 r1 = Blend({a1, l2, l0, 10.0f, 10.0f, 10.0f});
  const float cr = D(c2.y, l0.y, c2.x, l0.x, c2.z, l0.z);
  const float a2 = float(sf(AngleBetween(c2, l2)) * (0.0f <= cr ? F(0x42652ee0) : F(0xc2652ee0)));
  const Vec3 r2 = Blend({a2, l2, l0, 10.0f, 10.0f, 10.0f});
  const Vec3 n = Norm(RotateAxisAngle(r2, l1, F(0x3fc90fdb)));
  Vec3 r3 = Blend({deg, r2, n, 5.0f, 5.0f, 5.0f});
  if (mode == 2) r3 = r1;
  const float k1 = D(c2.x, l2.x, c2.y, l2.y, c2.z, l2.z);
  const Vec3 p1 = {float(sf(c2.x) - sf(k1) * l2.x), float(sf(c2.y) - sf(k1) * l2.y),
                   float(sf(c2.z) - sf(k1) * l2.z)};
  const Vec3 n1 = -l1;
  const float k2 = D(c2.y, n1.y, c2.x, n1.x, c2.z, n1.z);
  const Vec3 p2 = {float(sf(c2.x) - sf(k2) * n1.x), float(sf(c2.y) - sf(k2) * n1.y),
                   float(sf(c2.z) - sf(k2) * n1.z)};
  const float sg = flag ? 1.0f : -1.0f;
  const float a = float(sf(AngleBetweenUnnorm(p1, sg * l1)) * F(0x42652ee0));
  Vec3 res = r1;
  if (mode == 1) {
    const float b = AngleBetweenUnnorm(p2, 0.0f <= f5 ? l2 : -l2);
    if (float(sf(Abs(a)) - Abs(float((sf(F(0x3fc90fdb)) - b) * F(0x42652ee0)))) > 45.0f) res = r3;
  } else if (mode == 0) {
    res = SlerpDir(r1, r3, Sat(float((sf(Abs(a)) - 15.0f) * F(0x3c888889))));
  }
  return Norm(res);
}

Vec3 SteerStick(MoveLocal& d, MoveWorld& w) {
  const Vec3 U = w.PlatformUp();
  const Mat3 W = Wall(d);
  const Vec3 l1 = MulMat3(d.frame, W).r[1];
  const float s = 0.0f <= D(l1.x, U.x, l1.y, U.y, l1.z, U.z) ? 1.0f : -1.0f;
  Vec3 up = l1 * s;
  if (d.objFlip) up = l1;
  const stick::Args a{true, F(0x3ca3d70a), 0.0f, &up, stick::kMoveX, stick::kMoveY, false, true, 0};
  const Vec3 st = w.Stick(a, nullptr, nullptr);
  if (!(0.0f >= d.altTime)) {
    const Vec3 alt = w.StickAt(d.altAngle, up);
    const Vec3 wv = MoveWorldAlt(d);
    if (AngleBetween(wv, alt) < AngleBetween(wv, st)) {
      d.altAngle = d.angle;
      d.moveDir = ToFrame(st, W);
    }
  } else {
    d.moveDir = ToFrame(st, W);
  }
  return MoveWorldOut(d);
}

Vec3 SteerCamera(MoveLocal& d, const MoveEnv& e, MoveWorld& w) {
  const Mat3 W = Wall(d);
  const Mat3 L = MulMat3(d.frame, W);
  const Vec3 a = CameraSteer(w.CameraXform(), L, d.angle, e.mode);
  if (!(0.0f >= d.altTime)) {
    const Vec3 b = CameraSteer(w.CameraXform(), L, d.altAngle, e.mode);
    const Vec3 wv = MoveWorldAlt(d);
    if (AngleBetween(wv, b) < AngleBetween(wv, a)) {
      d.altAngle = d.angle;
      d.moveDir = ToFrame(a, W);
    }
  } else {
    d.moveDir = ToFrame(a, W);
  }
  return MoveWorldOut(d);
}

void Move(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w) {
  const Vec3 r0 = V(d.wall[0]), r1 = V(d.wall[1]), r2 = V(d.wall[2]);
  const Mat3 Lo = MulMat3(d.frame, Wall(d));
  const Vec3 U = w.PlatformUp();
  const Vec3 G = e.moverUp;
  const float dotUG = D(U.y, G.y, U.x, G.x, U.z, G.z);
  const float absUG = Abs(dotUG);
  Vec3 A = Lo.r[0];
  if (!(absUG >= F(0x3f733333)))
    A = {float(sf(G.y) * U.z - sf(G.z) * U.y), float(sf(G.z) * U.x - sf(G.x) * U.z),
         float(sf(G.x) * U.y - sf(G.y) * U.x)};
  const Vec3 S = {float(sf(A.y) * G.z - sf(A.z) * G.y), float(sf(A.z) * G.x - sf(A.x) * G.z),
                  float(sf(A.x) * G.y - sf(A.y) * G.x)};
  const bool flip = !(D(A.x, Lo.r[0].x, A.y, Lo.r[0].y, A.z, Lo.r[0].z) >= 0.0f);
  const Mat3 Bs = BasisFromDirY(G, Norm(S));
  d.frame = MulMat3(Bs, Mat3{{V(d.base[0]), V(d.base[1]), V(d.base[2])}});

  // Facing projected off the new frame up.
  const Vec3 f = d.faceDir;
  const Vec3 lv = {D(r0.x, f.x, f.y, r1.x, f.z, r2.x), D(f.y, r1.y, r0.y, f.x, f.z, r2.y),
                   D(f.y, r1.z, f.x, r0.z, f.z, r2.z)};
  const Vec3 b1 = Bs.r[1];
  const float t = D(lv.y, b1.y, lv.x, b1.x, lv.z, b1.z);
  const Vec3 pr = {float(sf(lv.x) - sf(t) * b1.x), float(sf(lv.y) - sf(t) * b1.y), float(sf(lv.z) - sf(t) * b1.z)};
  const Vec3 x2 = V(e.xform.r[2]);
  const Vec3 Fd = Nonzero(pr) ? Norm(pr) : x2;

  const stick::Args sa{true, F(0x3ca3d70a), 0.0f, nullptr, stick::kMoveX, stick::kMoveY, false, true, 0xcf8dea56};
  w.Stick(sa, &d.stickMag, &d.stickAng);
  const bool hold = e.hasObj && w.ObjHold() >= F(0x3d23d70a);
  float mag = d.stickMag;
  bool low = F(0x3ca3d70a) > mag;
  if (low) {
    const float rt = float(sf(dt) + d.releaseTime);
    d.releaseTime = rt;
    if (!(rt >= F(0x3d4ccccd))) {
      mag = d.heldMag;
      low = false;
      d.stickMag = mag;
      d.stickAng = d.heldAng;
    }
  } else {
    d.releaseTime = 0.0f;
  }
  d.mag = mag;

  const Vec3 p = d.moveDir;
  const Vec3 wpl = {D(r0.x, p.x, p.y, r1.x, p.z, r2.x), D(r0.y, p.x, p.y, r1.y, p.z, r2.y),
                    D(p.x, r0.z, p.y, r1.z, p.z, r2.z)};
  Vec3 dl, V70;
  if (mag >= F(0x3ca3d70a)) {
    dl = {D(Lo.r[0].x, wpl.x, wpl.y, Lo.r[0].y, wpl.z, Lo.r[0].z),
          D(wpl.y, Lo.r[1].y, Lo.r[1].x, wpl.x, Lo.r[1].z, wpl.z),
          D(Lo.r[2].y, wpl.y, wpl.x, Lo.r[2].x, Lo.r[2].z, wpl.z)};
    V70 = wpl;
  } else {
    dl = DotRows(Lo, Fd);
    V70 = Fd;
  }
  Vec3 V80 = Fd;

  bool forced = false;
  if (d.animForce) {
    if (low && !(w.AnimTime() >= d.animLimit) && e.animA0 && !e.animA8) {
      d.mag = 1.0f;
      forced = true;
    }
  } else if (d.forceFace) {
    d.mag = fmax_sse(float(sf(F(0x3d23d70a)) + F(0x3d4ccccd)), mag);
    d.keepDir = 0;
    forced = true;
    const Vec3 qw = RowMul(d.forcedDir2, Bs);
    wallrun::FacingRequest req{qw, F(0x47c35000), 0.0f, F(0x7149f2ca),
                               uint8_t(D(qw.y, x2.y, qw.x, x2.x, qw.z, x2.z) > F(0x3dcccccd)), 0, 1};
    Vec3 face = x2;
    w.RequestFacing(&face, req);
    dl = DotRows(Lo, face);
  }

  const Vec3 N = e.hasObj ? V(w.ObjXform().r[2]) : Vec3{0.0f, 0.0f, 1.0f};
  if (D(N.x, U.x, N.y, U.y, N.z, U.z) > 0.0f && !(D(N.y, b1.y, N.x, b1.x, N.z, b1.z) >= F(0xbf000000))) {
    if (e.hasObj && !d.objFlip) {
      d.objFlip = 1;
      d.resteer = 1;
    }
  } else if (e.hasObj && d.objFlip) {
    d.objFlip = 0;
    d.resteer = 1;
  }
  if (d.keepDir || (flip && d.resteer)) {
    dl = DotRows(Lo, V70);
    d.keepDir = 0;
  }

  bool trk = false;
  if (e.hasTracker && w.TrackerReady()) {
    d.resteer = 0;
    trk = true;
  }
  const float thr = 0.0f <= dotUG ? F(0x3e800000) : F(0x3f59999a);
  int steer = 0;  // 1 stick, 2 camera
  if (absUG >= thr) {
    if (!low && (!d.resteer || F(0x3e4ccccd) > e.tracker50 || forced)) steer = 1;
  } else if (!(F(0x3ca3d70a) >= d.stickMag) && (F(0x3e4ccccd) > e.tracker50 || forced || hold || trk)) {
    steer = 2;
  }
  if (steer) {
    d.altTime = float(sf(d.altTime) - dt);
    d.resteer = 0;
    d.angle = d.stickAng;
    V70 = steer == 1 ? SteerStick(d, w) : SteerCamera(d, e, w);
  } else {
    if (!std::islessgreater(d.angle, F(0x7149f2ca))) d.angle = d.stickAng;
    if (!(absUG >= thr)) d.resteer = 1;
    d.altAngle = d.angle;
    d.altTime = 0.5f;
    V70 = Norm(RowMul(dl, Bs));
  }

  if (trk) {
    Vec3 dir = V70;
    float m = d.stickMag;
    w.TrackerSteer(&dir, &m, F(0x3e99999a), e.mover2f8, d.stickAng);
    d.stickMag = m;
    d.mag = m;
    V70 = dir;
  }
  if (forced) {
    if (Eq0(d.forcedDir.x) && Eq0(d.forcedDir.y) && Eq0(d.forcedDir.z)) {
      d.forcedDir = ToFrame(V70, Bs);
      d.forcedDir2 = d.forcedDir;
    }
    if (!(F(0x3ca3d70a) >= d.stickMag)) {
      const Vec3 q = d.forcedDir;
      const Vec3 qw = {D(q.x, Bs.r[0].x, q.y, Bs.r[1].x, q.z, Bs.r[2].x),
                       D(q.x, Bs.r[0].y, q.y, Bs.r[1].y, q.z, Bs.r[2].y),
                       D(q.x, Bs.r[0].z, q.y, Bs.r[1].z, q.z, Bs.r[2].z)};
      if (D(qw.y, V70.y, qw.x, V70.x, qw.z, V70.z) > F(0x3f5db22d)) d.forcedDir2 = ToFrame(V70, Bs);
    }
    V70 = Norm(RowMul(dl, Bs));
    V80 = V70;
  }

  const bool rev = !(D(V80.y, V70.y, V80.x, V70.x, V80.z, V70.z) >= F(0xbf400000));
  if (rev) {
    V80 = Fd;
    V70 = wpl;
  }
  d.reversed = rev;
  if (!(Abs(float(sf(D(V80.y, V70.y, V80.x, V70.x, V80.z, V70.z)) - F(0xbf800000))) > F(0x3c23d70a))) {
    const bool neg = ((~(w.Random() >> 15)) & 1) == 0;
    const Vec3 R = neg ? -Bs.r[0] : Bs.r[0];
    const Vec3 axis = {float(sf(R.z) * V80.y - sf(R.y) * V80.z), float(sf(R.x) * V80.z - sf(R.z) * V80.x),
                       float(sf(R.y) * V80.x - sf(R.x) * V80.y)};
    V80 = Rotate(V80, AxisAngle(axis, F(0x3d0efa35)));
  }
  const sf k = narrow(sd(e.clockDt)) * d.timeScale;
  const float c1 = float(k * e.moverRates.x), c2 = float(k * e.moverRates.y), c3 = float(k * e.moverRates.z);
  if (!(D(V80.y, V70.y, V80.x, V70.x, V80.z, V70.z) >= F(0xbf7d70a4)))
    V80 = RotateAxisAngle(V80, b1, F(0x3c8efa35));
  V80 = RotToward(V80, V70, &d.angVel, c1, c2, c3, dt);
  w.SetFacing(V80);
  d.faceDir = {D(r0.y, V80.y, V80.x, r0.x, V80.z, r0.z), D(V80.y, r1.y, V80.x, r1.x, V80.z, r1.z),
               D(V80.y, r2.y, V80.x, r2.x, V80.z, r2.z)};
  d.moveDir = {D(r0.y, V70.y, V70.x, r0.x, V70.z, r0.z), D(r1.y, V70.y, r1.x, V70.x, r1.z, V70.z),
               D(r2.y, V70.y, r2.x, V70.x, r2.z, V70.z)};
}

}  // namespace msm2::wallcrawl
