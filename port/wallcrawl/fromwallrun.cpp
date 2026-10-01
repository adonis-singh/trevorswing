// HeroStateWallRunToWallCrawl (shared: OnEnter 0x1405d50, OnExit 0x1406220, batches 0x1406550 / 0x1406610, done
// 0x14068a0) and HeroStateWallRunToWallCrawlLocal (OnEnter 0x14077d0, CheckTransitions 0x1407820).
#include "msm2/wallcrawl_fromwallrun.h"

#include <cmath>

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kUnset = F(0x7149f2ca);  // 1e30

// D(v.x, r0, v.y, r1, v.z, r2) over the rows of m's 3x3.
Vec3 Rot(const Vec3& v, const Mat4& m) {
  return {D(v.x, m.r[0].x, v.y, m.r[1].x, v.z, m.r[2].x), D(v.x, m.r[0].y, v.y, m.r[1].y, v.z, m.r[2].y),
          D(v.x, m.r[0].z, v.y, m.r[1].z, v.z, m.r[2].z)};
}
// Rot with x summed y term first, as vf21 0x1406360 and 0x14068e0 do.
Vec3 RotPose(const Vec3& v, const Mat4& m) {
  return {D(v.y, m.r[1].x, v.x, m.r[0].x, v.z, m.r[2].x), D(v.x, m.r[0].y, v.y, m.r[1].y, v.z, m.r[2].y),
          D(v.x, m.r[0].z, v.y, m.r[1].z, v.z, m.r[2].z)};
}
Vec3 Sub(const Vec3& a, const Vec3& b) {
  return {float(sf(a.x) - b.x), float(sf(a.y) - b.y), float(sf(a.z) - b.z)};
}

// vf21 0x1406360.
void WorldFromLocal(FromWallRunShared& s) {
  s.start = Mul(s.startLocal, s.base.ent);
  s.target = Mul(s.targetLocal, s.base.ent);
  s.rest = RotPose(s.restLocal, s.base.ent);
  s.vel = RotPose(s.velLocal, s.base.ent);
}

// 0x14068e0.
void LocalFromWorld(FromWallRunShared& s) {
  s.startLocal = Mul(s.start, s.base.inv);
  s.targetLocal = Mul(s.target, s.base.inv);
  s.restLocal = RotPose(s.rest, s.base.inv);
  s.velLocal = RotPose(s.vel, s.base.inv);
}

// 0x1413d20(&v, &up): yaw of v in degrees in BasisFromDir((0,1,0), up).
float Yaw(const Vec3& v, const Vec3& up) {
  const Mat3 b = BasisFromDir({0.0f, 1.0f, 0.0f}, up);
  const float y = D(v.x, b.r[0].x, v.y, b.r[0].y, v.z, b.r[0].z);
  const float x = D(v.x, b.r[2].x, v.y, b.r[2].y, v.z, b.r[2].z);
  return float(sf(Atan2(y, x)) * F(0x42652ee0));
}

// 0x1406a90: sweeps from the start pose to above the target point along the target up, once.
void BodyClearance(FromWallRunShared& s, FromWallRunWorld& w) {
  if (s.clearance != kUnset && !std::isnan(s.clearance)) return;
  const Vec3 U = V(s.target.r[1]), S = V(s.start.r[3]), T = V(s.target.r[3]);
  const float q = F(0x3e800000);
  const Vec3 B = {float(sf(U.x) * q + T.x), float(sf(U.y) * q + T.y), float(sf(U.z) * q + T.z)};
  static const uint32_t kFrac[4] = {0x3e800000, 0x3ecccccd, 0x3f066666, 0x3f28f5c3};
  s.clearance = F(0x3f28f5c3);
  for (uint32_t bits : kFrac) {
    const float f = F(bits);
    const sf ux = sf(U.x) * f, uy = sf(U.y) * f, uz = sf(U.z) * f;
    const Vec3 from = {float(ux + S.x), float(uy + S.y), float(uz + S.z)};
    const Vec3 to = {float(ux + B.x), float(uy + B.y), float(uz + B.z)};
    Vec3 h;
    if (w.Sweep(from, to, f, &h)) {
      const Vec3 d = Sub(h, T);
      s.clearance = fmax_sse(s.clearance, D(d.x, U.x, d.y, U.y, d.z, U.z));
      return;
    }
    s.clearance = float((sf(f) + f) + q);
  }
}

// 0x1406d50: the entry velocity fades over 0.15 s; the capsule grows from the clearance left above the hero.
void Body(FromWallRunShared& s, FromWallRunWorld& w) {
  const float k = float(sf(1.0f) - Sat(float(sf(w.TimeInState()) * F(0x40d55555))));
  const Vec3 v = {float(sf(k) * s.vel.x), float(sf(k) * s.vel.y), float(sf(k) * s.vel.z)};
  const Vec3 U = V(s.target.r[1]), T = V(s.target.r[3]);
  const float along = D(U.y, v.y, U.x, v.x, U.z, v.z);
  const Vec3 a = Sub(V(w.ActorTransform().r[3]), T);
  const float e = D(a.x, U.x, a.y, U.y, a.z, U.z);
  const float h = float(sf(s.clearance) - fmax_sse(e, 0.0f));
  const float lift = fmax_sse(float((sf(F(0x3e800000)) - along) - e), 0.0f);
  const float room = float((sf(h) - along) - F(0x3d4ccccd));
  const float half = float((sf(room) - lift) * F(0x3f000000));
  const float grow = Sat(float((sf(w.TimeInState()) - F(0x3d4ccccd)) * F(0x40555556)));
  const float radius = fmin_sse(float(sf(grow) * F(0x3e851eb9) + F(0x3ecccccd)), half);
  const float bottom = float(sf(radius) + lift);
  const float top = fmax_sse(float(sf(fmin_sse(float((sf(bottom) + F(0x3e19999a)) + radius), room)) - radius),
                             float(sf(bottom) + F(0x3a83126f)));
  w.BodySize(bottom, top, radius);
  w.HmmCapsule(radius);
  w.HeroMove(v);
}

// 0x1407060: the clip's root motion since the last step, as fractions of what is left until blendEnd along and
// across the target up, closes the gap to the target plane and the rest; the rotation slerps by the root angle.
void Motion(FromWallRunShared& s, FromWallRunWorld& w) {
  const float t = w.AnimTime();
  const RootMotion r1 = w.GraphRootMotion(s.prevTime, t);
  const RootMotion r2 = w.GraphRootMotion(s.prevTime, s.blendEnd);
  s.prevTime = t;
  const Vec3 U = V(s.target.r[1]);
  Vec3 disp{0.0f, 0.0f, 0.0f};
  if (!(t >= s.blendEnd)) {
    const Vec3 d1 = Rot(r1.t, s.start), d2 = Rot(r2.t, s.start);
    const float u1 = D(U.y, d1.y, U.x, d1.x, U.z, d1.z);
    const Vec3 p1 = {float(sf(d1.x) - sf(U.x) * u1), float(sf(d1.y) - sf(U.y) * u1),
                     float(sf(d1.z) - sf(U.z) * u1)};
    const float u2 = D(d2.y, U.y, d2.x, U.x, d2.z, U.z);
    const Vec3 p2 = {float(sf(d2.x) - sf(u2) * U.x), float(sf(d2.y) - sf(u2) * U.y),
                     float(sf(d2.z) - sf(u2) * U.z)};
    const float up = Abs(u2) >= F(0x3a83126f) ? Sat(float(sf(u1) / u2)) : 1.0f;
    const float l2 = Len(p2);
    const float side = l2 >= F(0x3a83126f) ? Sat(float(sf(Len(p1)) / l2)) : 1.0f;

    const Vec3 A = w.ActorPosition(), T = V(s.target.r[3]);
    const sf uu = (sf(U.x) * U.x + sf(U.y) * U.y) + sf(U.z) * U.z;
    const Vec3 g = Sub(T, A);
    const sf num = sf(D(g.y, U.y, g.x, U.x, g.z, U.z));
    const float k = sf(F(0x26901d7d)) < sf(Abs(float(uu))) ? float(num / uu) : 0.0f;
    const Vec3 R = s.rest;
    const float ru = D(R.x, U.x, R.y, U.y, R.z, U.z);
    const sf sx = (sf(R.x) - sf(U.x) * ru) * side, sy = (sf(R.y) - sf(U.y) * ru) * side,
             sz = (sf(R.z) - sf(U.z) * ru) * side;
    disp = {float((sf(U.x) * k) * up + sx), float((sf(U.y) * k) * up + sy), float((sf(U.z) * k) * up + sz)};
    s.rest = {float(sf(R.x) - sx), float(sf(R.y) - sy), float(sf(R.z) - sz)};
  }
  Vec3 axis;
  float a1, a2;
  QuatToAxisAngle(r1.q, &axis, &a1);
  QuatToAxisAngle(r2.q, &axis, &a2);
  const float frac = a2 >= F(0x3a83126f) ? Sat(float(sf(a1) / a2)) : 1.0f;
  const Mat3 rot = MatSlerp(M3(w.ActorTransform()), M3(s.target), frac);
  w.MoverF104(U);
  w.MoverUp(U);
  w.MoverMode(4);
  w.MoverPose(disp, rot);
  w.HmmFacing(V(s.target.r[2]));
}

}  // namespace

void FromWallRunOnEnter(FromWallRunShared& s, const FromWallRunData& d, FromWallRunWorld& w) {
  w.BaseOnEnter();
  const Mat4& E = s.base.ent;
  const Vec3& p = d.point;
  const Vec3 P = {float((sf(p.z) * E.r[2].x + sf(p.x) * E.r[0].x) + (sf(p.y) * E.r[1].x + E.r[3].x)),
                  float((sf(E.r[2].y) * p.z + sf(E.r[0].y) * p.x) + (sf(E.r[1].y) * p.y + E.r[3].y)),
                  float((sf(p.z) * E.r[2].z + sf(E.r[0].z) * p.x) + (sf(E.r[1].z) * p.y + E.r[3].z))};
  const Vec3 N = Rot(d.normal, E), U = Rot(d.dir, E);
  s.start = w.ActorTransform();
  s.target = BasisFromDirPos(P, U, N);
  s.rest = Sub(V(s.target.r[3]), V(s.start.r[3]));
  s.clearance = kUnset;
  w.MoverCrawlFlags();
  s.vel = w.HmmVelocity();
  w.InputMode(true);
  LocalFromWorld(s);
  s.prevTime = 0.0f;
  const float yaw = Yaw(V(s.target.r[2]), V(s.target.r[1]));
  w.GraphRestart();
  w.GraphVar(0x4c4ff823, Sat(float((sf(yaw) - F(0xc2b40000)) * F(0x3bb60b61))));
  w.GraphRequest(0xd7ab2a8d);
  const float end = w.ActorEvent(0x3bff28c9);
  s.end = end < 0.0f ? kUnset : end;
  float blend = w.ActorEvent(0xafea2dde);
  if (!(blend >= 0.0f)) blend = s.end == kUnset || std::isnan(s.end) ? float(sf(w.ClipLength()) * F(0x3f4ccccd)) : s.end;
  s.blendEnd = blend;
  w.PostEnter();
}

void FromWallRunOnExit(FromWallRunShared& s, FromWallRunWorld& w) {
  w.BaseOnExit();
  if (w.HasMover()) {
    w.MoverClearFlags();
    if (w.NextIsCrawl()) {
      const Vec3 up = V(s.target.r[1]);
      w.MoverF104(up);
      w.MoverUp(up);
      w.MoverFacing(V(s.target.r[2]));
    }
    w.MoverMode(2);
  }
  w.GroundProcClear();
  w.HmmExit();
  w.InputMode(false);
}

void FromWallRunFrame(FromWallRunShared& s, FromWallRunWorld& w) {
  WorldFromLocal(s);
  BodyClearance(s, w);
  Body(s, w);
  Motion(s, w);
  LocalFromWorld(s);
}

void FromWallRunFrameB(FromWallRunShared& s, FromWallRunWorld& w) {
  w.BaseRefresh();
  WorldFromLocal(s);
  WorldFromLocal(s);
}

bool FromWallRunDone(const FromWallRunShared& s, FromWallRunWorld& w) {
  if (w.StateDone()) return true;
  return w.TimeInPhase() >= s.end;
}

void FromWallRunLocalOnEnter(FromWallRunWorld& w) {
  w.DriverOnEnter();
  w.CameraFromWallRun();
}

bool FromWallRunLocalCheckTransitions(const FromWallRunShared& s, FromWallRunWorld& w) {
  if (!FromWallRunDone(s, w)) return false;
  if (w.Tm538()) return true;
  return w.Tm530();
}

}  // namespace msm2::wallcrawl
