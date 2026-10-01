// Code shared by the wall crawl exit states ToJump and ToFall (their shared states agree up to +0x204 and on
// the velocity at +0x234; OnEnter, OnExit, the refresh batch and the velocity helpers are the same instructions).
#pragma once
#include "msm2/wallcrawl_exit.h"
#include "util.h"

namespace msm2::wallcrawl::util {

// 0x13dad90: half the actor's up row (forward row when entered from Perch) with a downward term.
inline Vec3 ExitVelocity(const Mat4& A, bool perch) {
  const Vec4& d = perch ? A.r[2] : A.r[1];
  float s = Sat(float(sf(d.y) - F(0xbf800000)));
  sf h = F(0x3f000000);
  return {float(h * d.x), float(sf(d.y) * h - ((sf(1.0f) - s) * h + 1.0f)), float(h * d.z)};
}

// 0x1401700 / 0x13ff7c0: the velocity in world space to the hero mover.
template <class S>
void ApplyVelocity(const S& s, ExitWorld& w) {
  const Vec3& v = s.vel;
  const Mat4& E = s.ent;
  w.HeroVelocity({D(v.y, E.r[1].x, v.x, E.r[0].x, v.z, E.r[2].x), D(v.x, E.r[0].y, v.y, E.r[1].y, v.z, E.r[2].y),
                  D(v.x, E.r[0].z, v.y, E.r[1].z, v.z, E.r[2].z)});
}

// 0x1400760 / 0x13fe370 with the state's setup.
template <class S, class Setup>
void ExitOnEnter(S& s, uint32_t entity, ExitWorld& w, Setup setup) {
  w.SharedBaseOnEnter();
  s.entity = w.HandleCopy(entity);
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
  w.MoverJumpFlags();
  w.SetPlatform(s.entity);
  setup();
  w.GraphVar(0xddb2b88c, s.param);
  w.GraphRequest(s.anim);
  w.Hero10ba850();
  Vec3 v = ExitVelocity(w.ActorTransform(), w.PrevIsPerch());
  const Mat4& I = s.inv;
  s.vel = {D(v.y, I.r[1].x, v.x, I.r[0].x, v.z, I.r[2].x), D(v.x, I.r[0].y, v.y, I.r[1].y, v.z, I.r[2].y),
           D(v.x, I.r[0].z, v.y, I.r[1].z, v.z, I.r[2].z)};
  ApplyVelocity(s, w);
}

// 0x1401800 / 0x13ff8c0. pos(W, m, k): the clip end point in world space from the entry pose W, the graph's
// root motion translation m and the clip fraction k.
template <class S, class Pos>
void ExitMotion(S& s, ExitWorld& w, Pos pos) {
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
  Vec3 P = pos(W, rm.t, k);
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

template <class S>
void ExitRefresh(S& s, ExitWorld& w) {
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
}

// 0x1400a10 / 0x13fe630.
template <class S>
void ExitOnExit(S& s, ExitWorld& w) {
  w.MoverRelease();
  if (w.HasHero()) w.HeroSpeed(float(sf(Len(s.vel)) * F(0x40a00000)));
  w.SharedBaseOnExit();
}

// 0x1401e30 / 0x13fffa0.
template <class Wld>
void ExitLocalOnEnter(ExitLocal& d, Wld& w) {
  w.DriverOnEnter();
  Vec3 v = w.CamOffset();
  Mat4 C = w.CamMatrix();
  d.camPoint = {float(sf(D(C.r[0].x, v.x, C.r[1].x, v.y, C.r[2].x, v.z)) + C.r[3].x),
                float(sf(D(C.r[0].y, v.x, C.r[1].y, v.y, C.r[2].y, v.z)) + C.r[3].y),
                float(sf(D(C.r[0].z, v.x, C.r[1].z, v.y, C.r[2].z, v.z)) + C.r[3].z)};
  w.CameraEnter(d.camPoint);
}

template <class Wld>
void ExitLocalOnExit(Wld& w) {
  w.DriverOnExit();
  w.CameraExit();
}

}  // namespace msm2::wallcrawl::util
