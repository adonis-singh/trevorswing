// HeroStateWallRunMove activation vf10 0x141faa0 and vf15 0x141fd10, the receiver of Motion's message.
#include <cstring>

#include "msm2/wallrun.h"

namespace msm2::wallrun {

template <class T>
static void Put(WallRunRemote& r, uint32_t at, T v) {
  std::memcpy(reinterpret_cast<uint8_t*>(&r) + at, &v, sizeof v);
}

void ActivateRemote(WallRunRemote& r, uint32_t clip, uint32_t side) {
  // The stores of 0x141faa0, 0x1413780 and 0x119deb0 in their order and widths.
  reinterpret_cast<uint8_t*>(&r)[0xe8] |= 2;
  Put<uint32_t>(r, 0xf8, 1);
  Put<uint64_t>(r, 0x104, 0x3f800000);
  Put<uint32_t>(r, 0x100, 0);
  for (uint32_t at : {0x10cu, 0x120u, 0x134u, 0x14cu, 0x160u, 0x174u}) {
    Put<uint64_t>(r, at, 0);
    Put<uint32_t>(r, at + 8, 0);
  }
  for (uint32_t at : {0x118u, 0x12cu}) Put<uint64_t>(r, at, 0x3f800000);
  Put<uint32_t>(r, 0x140, 0x3f800000);
  for (uint32_t at : {0x144u, 0x158u, 0x16cu}) Put<uint64_t>(r, at, 0x3f800000);
  Put<uint32_t>(r, 0x180, 0x3f800000);
  Put<uint32_t>(r, 0x1dc, 0xc2ca0000);
  Put<uint32_t>(r, 0x1d8, 0x3f800000);
  Put<uint16_t>(r, 0x1e0, 0);
  Put<uint64_t>(r, 0x1e4, 0x7149f2ca);
  Put<uint8_t>(r, 0x1e3, 0);
  Put<uint32_t>(r, 0x1a4, 0xbf800000);
  r.anim_cur = clip;
  r.anim_hash = clip;
  r.side_cur = side;
  r.side_left = side;
  Put<uint32_t>(r, 0x1a0, 0x7149f2ca);
  Put<uint64_t>(r, 0x190, 0);
}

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
