// HeroStateWallCrawlBaseLocal code shared by the crawl states (fields up to +0x1e8 are the same in every
// Local struct).
#pragma once
#include <immintrin.h>

#include "util.h"

namespace msm2::wallcrawl::base {

using namespace util;

inline const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// vf23 0x13dc3f0
template <class L>
void UpdateWall(L& d, BaseWorld& w) {
  Mat4 m;
  if (!w.WallMatrix(&m)) m = kIdentity;
  d.wall = m;
  d.base = Inverse(m);
}

// vf20 0x13dc060
template <class L>
void CameraFade(L& d, const Mat4& xform, BaseWorld& w) {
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
    int32_t v = _mm_cvttss_si32(_mm_set_ss(float(sf(d.savedFade) * 16384.0f)));
    v = v > -0x8000 ? v : -0x8000;
    const int16_t s = v < 0x7fff ? int16_t(v) : int16_t(0x7fff);
    if (w.Fade() != s) w.SetFade(s);
    d.hidden = 0;
  }
}

// 0x13dca40 with the driver's vf23 = UpdateWall, vf24 empty, vf20 = CameraFade.
template <class L>
void PhaseB(L& d, float dt, const Mat4& xform, BaseWorld& w) {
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

}  // namespace msm2::wallcrawl::base
