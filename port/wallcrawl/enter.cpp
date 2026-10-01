// HeroStateWallCrawlMoveLocal OnEnter 0x13e9ff0 with base OnEnter 0x13dbc90, vf26 0x13eae80 and 0x13ed5f0.
#include "msm2/wallcrawl.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

// endPhase from the 0x3bff28c9 config of a (layer 0 length of len when negative or NaN), forceEnd from the
// 0x372bbe14 config of len (endPhase when negative or NaN).
void SetEnd(MoveLocal& d, const void* a, const void* len, MoveWorld& w) {
  float r = w.EntityRange(a, 0x3bff28c9);
  if (!(r >= 0.0f)) r = w.EntityLength(len);
  d.endPhase = r;
  float r2 = w.EntityRange(len, 0x372bbe14);
  if (!(r2 >= 0.0f)) r2 = d.endPhase;
  d.forceEnd = r2;
}

}  // namespace

void BaseOnEnter(BaseLocal& d, BaseWorld& w) {
  w.DriverOnEnter();
  d.entity = w.EnterHandle();
  UpdateWall(d, w);
}

void RebuildFrame(MoveLocal& d, const MoveEnv& e, MoveWorld& w) {
  const Vec3 pu = w.PlatformUp();
  const Vec3& mu = e.moverUp;
  Vec3 t;
  if (!(Abs(D(pu.y, mu.y, pu.x, mu.x, pu.z, mu.z)) >= F(0x3f733333)))
    t = {float(sf(mu.y) * pu.z - sf(mu.z) * pu.y), float(sf(mu.z) * pu.x - sf(mu.x) * pu.z),
         float(sf(mu.x) * pu.y - sf(mu.y) * pu.x)};
  else
    t = V(e.xform.r[0]);
  const Vec3 a{float(sf(t.y) * mu.z - sf(mu.y) * t.z), float(sf(mu.x) * t.z - sf(mu.z) * t.x),
               float(sf(mu.y) * t.x - sf(t.y) * mu.x)};
  d.frame = MulMat3(BasisFromDirY(mu, Norm(a)), Inverse(Wall(d)));
}

void ClipSetup(MoveLocal& d, uint8_t flags, const MoveEnv& e, MoveWorld& w) {
  d.animLimit = d.endPhase = d.forceEnd = 1000.0f;
  d.forceFace = 0;
  uint32_t h = w.AnimHandle(0x942cec71);
  if (const void* ent = w.Entity(h)) {
    const float r = w.EntityRange(ent, 0x3bff28c9);
    d.animLimit = r < 0.0f ? 1000.0f : r;
  } else {
    d.animLimit = 0.5f;
  }
  w.AnimActivate(h);
  const void* l0 = w.Entity(w.Layer0Handle());
  if (l0 && !(w.EntityFlags(l0) & 4) && (flags & 0x10)) {
    d.forceFace = 1;
    SetEnd(d, l0, l0, w);
    AimEnd(d, 0.0f, e, w);
    return;
  }
  if (!(flags & 0xf)) {
    if (!l0 || (w.EntityFlags(l0) & 4)) d.endPhase = d.forceEnd = 0.5f;
    return;
  }
  h = w.AnimHandle(flags & 1 ? 0x3cea963b : flags & 2 ? 0x94ec17a6 : flags & 4 ? 0x80086153 : 0xd7391c3b);
  if (const void* ent = w.Entity(h)) {
    d.forceFace = 1;
    SetEnd(d, ent, l0, w);
  }
  w.AnimActivate(h);
}

void OnEnter(MoveLocal& d, uint8_t flags, const MoveEnv& e, MoveWorld& w) {
  BaseOnEnter(d.b, w);
  RebuildFrame(d, e, w);
  const Mat3 W = Wall(d), I = Inverse(W), L = MulMat3(d.frame, W);
  const Vec4& r2 = e.xform.r[2];
  d.moveDir = {D(r2.x, I.r[0].x, r2.y, I.r[1].x, r2.z, I.r[2].x), D(r2.x, I.r[0].y, r2.y, I.r[1].y, r2.z, I.r[2].y),
               D(r2.x, I.r[0].z, r2.y, I.r[1].z, r2.z, I.r[2].z)};
  d.faceDir = d.moveDir;
  d.forcedDir = {0.0f, 0.0f, 0.0f};
  d.forcedDir2 = d.moveDir;
  d.angle = F(0x7149f2ca);
  d.heldAng = d.heldMag = 0.0f;
  d.angVel = 0.0f;
  d.altTime = d.altAngle = 0.0f;
  d.f29c = 0;
  d.resteer = d.keepDir = d.forceFace = d.animForce = 0;
  d.speedMode = d.prevMode = -1;
  d.slowOnly = d.boostOk = 0;
  d.clipHash = d.f1fc = 0;
  d.reversed = 0;
  ClipSetup(d, flags, e, w);
  Speed(d, 0.0f, e, w);
  w.ActionMessage(d.speedMode);
  if (w.TrackerReset() && !(F(0x3e4ccccd) > e.tracker50)) d.resteer = d.keepDir = 1;
  w.ObjSetup(w.ActorQuery(0x14541f0) && !w.ActorQuery(0x14541b0));
  const Mat4 ox = w.ObjXform();
  const Vec4& o = ox.r[2];
  const Vec3 pu = w.PlatformUp();
  bool flip = false;
  if (D(o.x, pu.x, o.y, pu.y, o.z, pu.z) > 0.0f)
    flip = !(D(o.x, L.r[1].x, o.y, L.r[1].y, o.z, L.r[1].z) >= F(0xbf000000));
  d.objFlip = flip;
  w.ObjMode(1);
}

}  // namespace msm2::wallcrawl
