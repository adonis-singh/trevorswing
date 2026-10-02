// Camera modes 6 / 7 module (FollowController +0x4c0): the queries of 0xf71740.
#include <cstring>

#include "msm2/camera.h"
#include "msm2/ledge.h"

namespace msm2::camera {

namespace {

template <class T>
T at(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

}  // namespace

Mode6Game Mode6_Queries(const FollowController& c, const Mode6Hero& h) {
  Mode6Game g;
  Mat4 a{};
  if (h.actor) {
    a = *h.actor;
  } else {
    a.r[0].x = a.r[1].y = a.r[2].z = a.r[3].w = 1.0f;
  }
  Vec3 v74{a.r[2].x, a.r[2].y, a.r[2].z};
  Vec3 v68 = v74;
  Vec3 target{-a.r[0].x, -a.r[0].y, -a.r[0].z};
  if (h.tracker && at<uint64_t>(h.tracker, 0x88)) {
    const Vec3 tangent = at<Vec3>(h.tracker, 0x70);
    v74 = tangent;
    target = at<Vec3>(h.tracker, 0x64);
    if (h.line) {
      const Vec3 d = msm2::Norm({h.lineB.x - h.lineA.x, h.lineB.y - h.lineA.y, h.lineB.z - h.lineA.z});
      const float dot = (d.x * tangent.x + tangent.y * d.y) + tangent.z * d.z;
      const float s = 0.0f <= dot ? 1.0f : -1.0f;
      v74 = {d.x * s, s * d.y, s * d.z};
      target = ledge::Side(v74);
    }
  }
  if (c.m6_set_74_on) {
    v74 = c.m6_set_74;
    target = c.m6_set_target;
  }
  if (h.beamMove) v68 = h.beamMoveAlong ? v74 : Vec3{-v74.x, -v74.y, -v74.z};
  if (c.m6_set_68_on) v68 = c.m6_set_68;
  g.v68 = v68;
  g.v74 = v74;
  g.target = target;
  g.mat = h.camera;
  if (!c.m6_active) {
    if (c.m6_ea) g.e8 = 0;
    else if (!h.base || (h.baseIdle && h.baseCharge)) g.e8 = 1;
    else g.e8 = c.m6_e8;
  } else if (c.m6_e8) {
    g.e8 = !h.enter && (!h.base || (h.idle && h.idleCharge));
  }
  return g;
}

}  // namespace msm2::camera
