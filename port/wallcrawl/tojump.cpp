// HeroStateWallCrawlToJump (shared, 0x1400760 / 0x1400e00 / 0x1401800 / 0x1400c70 / 0x14009b0 / 0x1400a10) and
// HeroStateWallCrawlToJumpLocal (0x1401e30 / 0x1401fc0 / 0x1402060).
#include "msm2/wallcrawl_tojump.h"

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const Mat3 kI3 = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

Mat3 M3(const Mat4& m) { return {{V(m.r[0]), V(m.r[1]), V(m.r[2])}}; }

Mat4 Rows(const Mat3& b, const Vec3& pos) {
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return m;
}

// 0x13dad90: half the actor's up row (forward row when entered from Perch) with a downward term.
Vec3 ExitVelocity(const Mat4& A, bool perch) {
  const Vec4& d = perch ? A.r[2] : A.r[1];
  float s = Sat(float(sf(d.y) - F(0xbf800000)));
  sf h = F(0x3f000000);
  return {float(h * d.x), float(sf(d.y) * h - ((sf(1.0f) - s) * h + 1.0f)), float(h * d.z)};
}

// 0x1401700: the velocity in world space to the hero mover.
void ApplyVelocity(const ToJumpShared& s, ToJumpWorld& w) {
  const Vec3& v = s.vel;
  const Mat4& E = s.ent;
  w.HeroVelocity({D(v.y, E.r[1].x, v.x, E.r[0].x, v.z, E.r[2].x), D(v.x, E.r[0].y, v.y, E.r[1].y, v.z, E.r[2].y),
                  D(v.x, E.r[0].z, v.y, E.r[1].z, v.z, E.r[2].z)});
}

// 0x1400e00: target basis, clip variable and the rotation the clip's root motion leaves out.
void Setup(ToJumpShared& s, ToJumpWorld& w) {
  Mat4 A = w.ActorTransform();
  s.length = F(0x7149f2ca);
  s.anim = 0x479d08a5;
  if (!w.SelectClip(0x479d08a5)) {
    Mat4 T = Rows(BasisFromDirY({0, 1, 0}, V(A.r[1])), V(A.r[3]));
    sf k = F(0x3dcccccd);
    T.r[3].x = float(k * T.r[2].x + A.r[3].x);
    T.r[3].y = float(k * T.r[2].y + A.r[3].y);
    T.r[3].z = float(k * T.r[2].z + A.r[3].z);
    s.rotOff = MulMat3(M3(T), Inverse(M3(A)));
    s.target = Mul(T, s.inv);
    s.start = Mul(A, s.inv);
    s.anim = 0;
    s.param = 0.0f;
    return;
  }

  Vec3 a1 = V(A.r[1]), a2 = V(A.r[2]);
  Mat3 B = BasisFromDirY({0, 1, 0}, {-a1.x, -a1.y, -a1.z});
  const Vec3 &b0 = B.r[0], &b1 = B.r[1], &b2 = B.r[2];
  float k = D(a2.x, b2.x, a2.y, b2.y, a2.z, b2.z);
  Vec3 p = Norm({float(sf(a2.x) - sf(k) * b2.x), float(sf(a2.y) - sf(k) * b2.y), float(sf(a2.z) - sf(k) * b2.z)});
  float side = -D(p.y, b0.y, p.x, b0.x, p.z, b0.z);
  float ang = AngleBetween({-b1.x, -b1.y, -b1.z}, p);
  float sign = 0.0f <= side ? 1.0f : -1.0f;
  if (!(sign >= 0.0f)) ang = float(sf(F(0x40c90fdb)) - ang);
  s.param = Sat(float(sf(ang) * F(0x3e22f983)));
  w.ClipVar(s.param);
  RootMotion rm = w.ClipRootMotion();

  Mat3 M1 = MulMat3(QuatToMat(rm.q), M3(A));
  const Vec3& t = rm.t;
  Vec3 P;
  P.x = float((sf(t.y) * A.r[1].x + sf(t.x) * A.r[0].x) + (sf(t.z) * A.r[2].x + A.r[3].x));
  P.y = float((sf(t.y) * A.r[1].y + sf(t.x) * A.r[0].y) + (sf(t.z) * A.r[2].y + A.r[3].y));
  P.z = float((sf(t.y) * A.r[1].z + sf(t.x) * A.r[0].z) + (sf(t.z) * A.r[2].z + A.r[3].z));
  if (!(D(M1.r[2].x, b2.x, M1.r[2].y, b2.y, M1.r[2].z, b2.z) >= F(0xbf333333))) B = BasisFromDirY({0, 1, 0}, a1);
  s.rotOff = MulMat3(B, Inverse(M1));
  Mat4 T = Rows(B, P);
  s.start = Mul(A, s.inv);
  s.target = Mul(T, s.inv);
  float r = w.ClipEvent(0x7eff416);
  s.length = r < 0.0f ? F(0x7149f2ca) : r;
  w.ClipRelease();
}

}  // namespace

void ToJumpOnEnter(ToJumpShared& s, uint32_t entity, ToJumpWorld& w) {
  w.SharedBaseOnEnter();
  s.entity = w.HandleCopy(entity);
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
  w.MoverJumpFlags();
  w.SetPlatform(s.entity);
  Setup(s, w);
  w.GraphVar(0xddb2b88c, s.param);
  w.GraphRequest(s.anim);
  w.Hero10ba850();
  Vec3 v = ExitVelocity(w.ActorTransform(), w.PrevIsPerch());
  const Mat4& I = s.inv;
  s.vel = {D(v.y, I.r[1].x, v.x, I.r[0].x, v.z, I.r[2].x), D(v.x, I.r[0].y, v.y, I.r[1].y, v.z, I.r[2].y),
           D(v.x, I.r[0].z, v.y, I.r[1].z, v.z, I.r[2].z)};
  ApplyVelocity(s, w);
}

void ToJumpMotion(ToJumpShared& s, ToJumpWorld& w) {
  ApplyVelocity(s, w);
  RootMotion rm = w.GraphRootMotion();
  Mat4 W = Mul(s.start, s.ent);
  float len = w.AnimLength();
  float t = w.AnimTime();
  float k = 0.0f;
  if (Abs(len) > F(0x38d1b717))
    k = Sat(float(sf(t) / len));
  else if (t >= 0.0f)
    k = 0.0f < t ? 1.0f : 0.5f;
  Mat3 rot = MulMat3(MatSlerp(kI3, s.rotOff, k), MulMat3(QuatToMat(rm.q), M3(W)));
  const Vec3& m = rm.t;
  Vec3 P;
  P.x = float((sf(m.z) * W.r[2].x + W.r[3].x) + (sf(m.x) * W.r[0].x + sf(m.y) * W.r[1].x));
  P.y = float((sf(m.z) * W.r[2].y + W.r[3].y) + (sf(m.x) * W.r[0].y + sf(m.y) * W.r[1].y));
  P.z = float((sf(m.x) * W.r[0].z + sf(m.y) * W.r[1].z) + (sf(m.z) * W.r[2].z + W.r[3].z));
  w.MoverUp({0, 1, 0});
  w.MoverModes(4, 4);
  Vec3 disp = P - w.ActorPosition();
  w.MoverPose(disp, rot);

  const Vec3& v = s.vel;
  const Mat4 &E = s.ent, &I = s.inv;
  Vec3 g{float(sf(D(v.y, E.r[1].x, v.x, E.r[0].x, v.z, E.r[2].x)) - disp.x),
         float(sf(D(v.x, E.r[0].y, v.y, E.r[1].y, v.z, E.r[2].y)) - disp.y),
         float(sf(D(v.x, E.r[0].z, v.y, E.r[1].z, v.z, E.r[2].z)) - disp.z)};
  s.vel = {D(g.y, I.r[1].x, g.x, I.r[0].x, g.z, I.r[2].x), D(g.y, I.r[1].y, g.x, I.r[0].y, g.z, I.r[2].y),
           D(g.y, I.r[1].z, g.x, I.r[0].z, g.z, I.r[2].z)};
}

void ToJumpRefresh(ToJumpShared& s, ToJumpWorld& w) {
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
}

bool ToJumpDone(const ToJumpShared& s, ToJumpWorld& w) {
  float t = w.AnimTime();
  return !(w.GraphA0() && !w.GraphA8() && !(t >= s.length));
}

void ToJumpOnExit(ToJumpShared& s, ToJumpWorld& w) {
  w.MoverRelease();
  if (w.HasHero()) w.HeroSpeed(float(sf(Len(s.vel)) * F(0x40a00000)));
  w.SharedBaseOnExit();
}

void ToJumpLocalOnEnter(ToJumpLocal& d, ToJumpWorld& w) {
  w.DriverOnEnter();
  Vec3 v = w.CamOffset();
  Mat4 C = w.CamMatrix();
  d.camPoint = {float(sf(D(C.r[0].x, v.x, C.r[1].x, v.y, C.r[2].x, v.z)) + C.r[3].x),
                float(sf(D(C.r[0].y, v.x, C.r[1].y, v.y, C.r[2].y, v.z)) + C.r[3].y),
                float(sf(D(C.r[0].z, v.x, C.r[1].z, v.y, C.r[2].z, v.z)) + C.r[3].z)};
  w.CameraEnter(d.camPoint);
}

bool ToJumpLocalCheckTransitions(const ToJumpShared& s, ToJumpWorld& w) {
  if (!ToJumpDone(s, w)) return false;
  return w.Tm2d0(V(Mul(s.start, s.ent).r[1]));
}

void ToJumpLocalOnExit(ToJumpWorld& w) {
  w.DriverOnExit();
  w.CameraExit();
}

}  // namespace msm2::wallcrawl
