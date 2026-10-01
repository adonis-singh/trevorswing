// HeroStateWallCrawlToStand (shared, 0x1402360 / 0x1402960 / 0x1402ff0 / 0x14027c0 / 0x1402690 / 0x14026c0 /
// 0x14025c0) and HeroStateWallCrawlToStandLocal (0x1403620 / 0x1403760 / 0x14036f0).
#include "msm2/wallcrawl_tostand.h"

#include "exit_common.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

// 0x1402960: clip, target basis over the ledge point, and the rotation, end-point offset and blend window the
// clip's root motion leaves out.
void Setup(ToStandShared& s, const Vec3& p, ToStandWorld& w) {
  s.anim = 0x43c59335;
  if (!w.RequestClip(s.anim)) return;
  Mat4 W = Mul(s.start, s.ent);
  const Mat4 &E = s.ent, &I = s.inv;
  sf qx = (sf(p.z) * E.r[2].x + sf(p.x) * E.r[0].x) + (sf(p.y) * E.r[1].x + E.r[3].x);
  sf qy = (sf(p.z) * E.r[2].y + sf(p.x) * E.r[0].y) + (sf(p.y) * E.r[1].y + E.r[3].y);
  sf qz = (sf(p.z) * E.r[2].z + sf(p.x) * E.r[0].z) + (sf(p.y) * E.r[1].z + E.r[3].z);
  sf dx = sf(W.r[3].x) - qx, dy = sf(W.r[3].y) - qy, dz = sf(W.r[3].z) - qz;
  sf k = (dy * W.r[1].y + dx * W.r[1].x) + dz * W.r[1].z;
  Vec3 v{float(dx - k * W.r[1].x), float(dy - k * W.r[1].y), float(dz - sf(W.r[1].z) * k)};
  float ang = AngleBetweenUnnorm({0, 1, 0}, v);
  if (!(v.y > 0.0f)) ang = float(sf(F(0x40c90fdb)) - ang);
  s.param = Sat(float(sf(ang) * F(0x3e22f983)));

  RootMotion rm = w.ClipRootMotion();
  const Vec3& t = rm.t;
  Vec3 P{float(sf(t.y) * W.r[1].x + qx), float(sf(t.y) * W.r[1].y + qy), float(sf(t.y) * W.r[1].z + qz)};
  Mat4 T = BasisYPos(P, {0, 1, 0}, V(W.r[1]));
  Mat3 M1 = MulMat3(QuatToMat(rm.q), M3(W));
  Vec3 end{float((sf(t.x) * W.r[0].x + sf(t.y) * W.r[1].x) + (sf(t.z) * W.r[2].x + W.r[3].x)),
           float((sf(t.x) * W.r[0].y + sf(t.y) * W.r[1].y) + (sf(t.z) * W.r[2].y + W.r[3].y)),
           float((sf(t.y) * W.r[1].z + sf(t.x) * W.r[0].z) + (sf(t.z) * W.r[2].z + W.r[3].z))};
  s.rotOff = MulMat3(M3(T), Inverse(M1));
  Vec3 d = V(T.r[3]) - end;
  s.target = Mul(T, s.inv);
  s.posOff = {D(d.y, I.r[1].x, d.x, I.r[0].x, d.z, I.r[2].x), D(d.y, I.r[1].y, d.x, I.r[0].y, d.z, I.r[2].y),
              D(d.y, I.r[1].z, d.x, I.r[0].z, d.z, I.r[2].z)};
  s.t0 = fmax_sse(w.ClipEvent(0x3425fd39), 0.0f);
  s.t1 = w.ClipEvent(0xa2db0e32);
  if (!(s.t1 >= 0.0f)) s.t1 = w.ClipLength();
  float r = w.ClipEvent(0x3bff28c9);
  s.length = r < 0.0f ? F(0x7149f2ca) : r;
}

}  // namespace

void ToStandOnEnter(ToStandShared& s, uint32_t entity, const Vec3& point, ToStandWorld& w) {
  w.SharedBaseOnEnter();
  s.entity = w.HandleCopy(entity);
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
  s.start = Mul(w.ActorTransform(), s.inv);
  s.target = s.start;
  s.rotOff = kI3;
  s.posOff = {0, 0, 0};
  s.t0 = 0.0f;
  s.t1 = F(0x447a0000);
  s.param = 0.0f;
  s.anim = 0;
  w.MoverHold();
  w.MoverJumpFlags();
  s.moverId = w.MoverId();
  w.MoverPlatform(s.entity);
  w.GraphVar(0xddb2b88c, s.param);
  s.graphId = w.GraphId();
  Setup(s, point, w);
}

void ToStandMotion(ToStandShared& s, ToStandWorld& w) {
  if (!w.GraphHasAnim(s.anim)) return;
  RootMotion rm = w.GraphRootMotion();
  Mat4 W = Mul(s.start, s.ent);
  const Vec3& p = s.posOff;
  const Mat4& E = s.ent;
  Vec3 o{D(p.y, E.r[1].x, p.x, E.r[0].x, p.z, E.r[2].x), D(p.x, E.r[0].y, p.y, E.r[1].y, p.z, E.r[2].y),
         D(p.x, E.r[0].z, p.y, E.r[1].z, p.z, E.r[2].z)};
  float a = s.t0;
  float span = float(sf(s.t1) - a);
  float t = w.AnimTime();
  float k = 0.0f;
  if (Abs(span) > F(0x38d1b717))
    k = Sat(float((sf(t) - a) / span));
  else if (t >= a)
    k = a < t ? 1.0f : 0.5f;
  Mat3 rot = MulMat3(MatSlerp(kI3, s.rotOff, k), MulMat3(QuatToMat(rm.q), M3(W)));
  const Vec3& m = rm.t;
  w.MoverUp(rot.r[1]);
  w.MoverModes(4, 4);
  Vec3 ap = w.ActorPosition();
  Vec3 P{float(((sf(k) * o.x + W.r[3].x) + sf(m.z) * W.r[2].x) + (sf(m.x) * W.r[0].x + sf(m.y) * W.r[1].x)),
         float(((sf(k) * o.y + W.r[3].y) + sf(m.z) * W.r[2].y) + (sf(m.y) * W.r[1].y + sf(m.x) * W.r[0].y)),
         float(((sf(k) * o.z + W.r[3].z) + sf(m.z) * W.r[2].z) + (sf(m.x) * W.r[0].z + sf(m.y) * W.r[1].z))};
  w.MoverPose(P - ap, rot);
}

void ToStandRefresh(ToStandShared& s, ToStandWorld& w) { ExitRefresh(s, w); }

bool ToStandDone(const ToStandShared&, ToStandWorld& w) { return !w.GraphA0() || w.GraphA8(); }

bool ToStandCanLeave(const ToStandShared& s, ToStandWorld& w) {
  if (!w.GraphA0() || w.GraphA8()) return true;
  return w.AnimTime() > s.length;
}

void ToStandOnExit(ToStandShared&, ToStandWorld& w) {
  w.MoverRelease();
  w.SharedBaseOnExit();
}

void ToStandLocalOnEnter(ToStandLocal& d, uint32_t entity, ToStandWorld& w) {
  w.DriverOnEnter();
  d.entity = w.HandleCopy(entity);
  d.ent = w.EntityMatrix(d.entity);
  d.inv = Inverse(d.ent);
  d.f1d0 = 0;
}

bool ToStandLocalCheckTransitions(const ToStandShared& s, ToStandWorld& w) {
  if (ToStandCanLeave(s, w) && w.TmMove()) return true;
  if (ToStandDone(s, w)) return w.TmIdle();
  return false;
}

void ToStandLocalOnExit(ToStandWorld& w) {
  w.CameraExit();
  w.DriverOnExit();
}

}  // namespace msm2::wallcrawl
