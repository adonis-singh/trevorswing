// HeroStateWallCrawlToJump (shared, 0x1400760 / 0x1400e00 / 0x1401800 / 0x1400c70 / 0x14009b0 / 0x1400a10) and
// HeroStateWallCrawlToJumpLocal (0x1401e30 / 0x1401fc0 / 0x1402060).
#include "msm2/wallcrawl_tojump.h"

#include "exit_common.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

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
  ExitOnEnter(s, entity, w, [&] { Setup(s, w); });
}

void ToJumpMotion(ToJumpShared& s, ToJumpWorld& w) {
  ExitMotion(s, w, [](const Mat4& W, const Vec3& m, float) {
    return Vec3{float((sf(m.z) * W.r[2].x + W.r[3].x) + (sf(m.x) * W.r[0].x + sf(m.y) * W.r[1].x)),
                float((sf(m.z) * W.r[2].y + W.r[3].y) + (sf(m.x) * W.r[0].y + sf(m.y) * W.r[1].y)),
                float((sf(m.x) * W.r[0].z + sf(m.y) * W.r[1].z) + (sf(m.z) * W.r[2].z + W.r[3].z))};
  });
}

void ToJumpRefresh(ToJumpShared& s, ToJumpWorld& w) { ExitRefresh(s, w); }

bool ToJumpDone(const ToJumpShared& s, ToJumpWorld& w) {
  float t = w.AnimTime();
  return !(w.GraphA0() && !w.GraphA8() && !(t >= s.length));
}

void ToJumpOnExit(ToJumpShared& s, ToJumpWorld& w) { ExitOnExit(s, w); }

void ToJumpLocalOnEnter(ToJumpLocal& d, ToJumpWorld& w) { ExitLocalOnEnter(d, w); }

bool ToJumpLocalCheckTransitions(const ToJumpShared& s, ToJumpWorld& w) {
  if (!ToJumpDone(s, w)) return false;
  return w.Tm2d0(V(Mul(s.start, s.ent).r[1]));
}

void ToJumpLocalOnExit(ToJumpWorld& w) { ExitLocalOnExit(w); }

}  // namespace msm2::wallcrawl
