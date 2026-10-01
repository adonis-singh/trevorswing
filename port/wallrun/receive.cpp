// HeroStateWallRunMove vf15 0x141fd10: the receiver of Motion's message.
#include <cstring>

#include "msm2/wallrun.h"

namespace msm2::wallrun {

static Vec3 ThroughFrame(const Mat4& m, const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  return {float((y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x)),
          float((x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y)),
          float((x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z))};
}

void Receive(WallRunRemote& r, const WallRunMessage& m, WallRunRemoteCalls& c) {
  r.f1dc = -101.0f;
  c.SetF21c(m.f21c);
  r.normal = m.normal;
  r.vel_dir = m.vel_dir;
  r.anim_hash = m.anim_hash;
  r.f1f6 = m.f1f6;
  std::memcpy(&r.rate, &m.f1f0, 4);
  r.l_normal = ThroughFrame(r.frame, r.normal);
  r.l_vel_dir = ThroughFrame(r.frame, r.vel_dir);
  if (int32_t(m.side_left) >= 0) r.side_left = m.side_left;
  c.Anim(r);
  Vec3 facing;
  if (m.turned) {
    facing = m.facing;
  } else {
    facing = TurnAway(r.vel_dir, r.normal);
    if (c.HasVolume() && c.VolumeFacesWall()) facing = -r.normal;
  }
  c.MoverMove(m.disp, facing);
}

}  // namespace msm2::wallrun
