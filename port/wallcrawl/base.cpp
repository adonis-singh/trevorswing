// HeroStateWallCrawlBaseLocal code shared by the crawl states.
#include "msm2/wallcrawl.h"
#include "tse/simd.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

}  // namespace

void UpdateWall(BaseLocal& d, BaseWorld& w) {
  Mat4 m;
  if (!w.WallMatrix(&m)) m = kIdentity;
  d.wall = m;
  d.base = Inverse(m);
}

void BaseActivate(BaseLocal& d, bool zip, BaseWorld& w) {
  w.DriverActivate();
  d.stickMag = d.stickAng = 0.0f;
  d.look = w.Facing();
  d.entity = 0;
  d.wall = d.base = kIdentity;
  d.savedFade = 0.0f;
  d.hidden = 0;
  w.ActivateFlags(zip);
}

void CameraFade(BaseLocal& d, const Mat4& xform, BaseWorld& w) {
  static constexpr uint32_t kBones[7] = {0xb11bab9, 0x23d65072, 0x37519912, 0x5cdc16fb,
                                         0xc5acb805, 0x5b19cd33, 0x22e68930};
  const Mat4 cam = w.ViewXform();
  float mn = F(0x7149f2ca);
  for (uint32_t h : kBones) {
    const Mat4 b = Mul(w.Bone(h), xform);
    const Vec3 v{float(sf(cam.r[3].x) - b.r[3].x), float(sf(cam.r[3].y) - b.r[3].y),
                 float(sf(cam.r[3].z) - b.r[3].z)};
    mn = fmin_sse(Len(v), mn);
  }
  if (!d.hidden) {
    if (!(mn >= 1.0f)) {
      const int16_t f = w.Fade();
      d.savedFade = float(sf(float(f)) * F(0x38800000));
      if (f != 0) w.SetFade(0);
      d.hidden = 1;
    }
  } else if (mn > F(0x3f8ccccd)) {
    int32_t v = simd::cvttss_si32(simd::set_ss(float(sf(d.savedFade) * 16384.0f)));
    v = v > -0x8000 ? v : -0x8000;
    const int16_t s = v < 0x7fff ? int16_t(v) : int16_t(0x7fff);
    if (w.Fade() != s) w.SetFade(s);
    d.hidden = 0;
  }
}

void PhaseB(BaseLocal& d, float dt, const Mat4& xform, BaseWorld& w) {
  w.StateCallback(dt);
  UpdateWall(d, w);
  if (w.TimeSinceMessage() > F(0x3dcccccd) || Eq0(w.TimeInState())) {
    w.MessageField(0x5b5233fd, &d.look, 12);
    w.MessageField(0x71e819a6, &d.stickMag, 4);
    w.SendPhaseMessage();
  }
  const Vec3 v = d.look;
  const float k = F(0x3c23d70a);
  const bool zero = !(Abs(v.x) > k) && !(Abs(v.y) > k) && !(Abs(v.z) > k);
  w.SetLook(zero ? Vec3{xform.r[2].x, xform.r[2].y, xform.r[2].z} : Norm(v));
  CameraFade(d, xform, w);
}

StickFacing StickRelative(const Vec3& face, const Vec3& up, const Vec3& c, BaseWorld& w) {
  StickFacing o{face, 0.0f, 0.0f};
  if (!w.StickPolar(&o.mag, &o.ang)) return o;
  o.ang = stick::SnapAngle(o.ang, F(0x3f866666), 4, 0.0f);
  if (!(o.mag > F(0x3ecccccd))) return o;
  const sf k = (sf(up.x) * c.x + sf(up.y) * c.y) + sf(up.z) * c.z;
  const Vec3 f = Norm({float(sf(c.x) - sf(up.x) * k), float(sf(c.y) - sf(up.y) * k),
                       float(sf(c.z) - sf(up.z) * k)});
  const Vec3 s = Norm({float(sf(up.y) * f.z - sf(up.z) * f.y), float(sf(up.z) * f.x - sf(up.x) * f.z),
                       float(sf(up.x) * f.y - sf(up.y) * f.x)});
  float sn, cs;
  SinCos(&sn, &cs, o.ang);
  o.dir = Norm({float(sf(sn) * s.x + sf(f.x) * cs), float(sf(sn) * s.y + sf(f.y) * cs),
                float(sf(sn) * s.z + sf(f.z) * cs)});
  return o;
}

void BaseMotion(BaseLocal& d, BaseWorld& w) {
  const Mat4 cam = w.ViewXform();
  const Vec3 up = w.MoverUp();
  const StickFacing o = StickRelative(w.Facing(), up, {cam.r[2].x, cam.r[2].y, cam.r[2].z}, w);
  d.look = o.dir;
  d.stickMag = o.mag;
  d.stickAng = o.ang;
  w.SetFacing(d.look);
}

}  // namespace msm2::wallcrawl
