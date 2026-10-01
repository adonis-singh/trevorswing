// Wall run facing and root-motion velocity 0x1424d10.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

void Facing(WallRunMove& d, Vec3* vel, Vec3* facing, uint8_t* turned, float dt, WallRunWorld& w) {
  *turned = 0;
  sf at = w.AnimTime();
  if (d.anim.value == 1) {
    sf t = d.f214 == 0 ? at : sf(0.0f);
    if (!(t >= sf(d.anim_range0))) {
      Vec3 target = TurnAway(d.vel_dir, d.normal);
      if (d.f214 && !d.anim_keep_clip) {
        const Vec4& z = ActorOrIdentity(w).r[2];
        *facing = {z.x, z.y, z.z};
      } else if (!w.RequestFacing(facing, {target, 100000.0f, 0.0f, 1e30f, 1, 1, 1})) {
        sf sdt = w.StateDt();
        sf k = sdt / (sf(d.anim_range0) - fmax_sse(t - sdt, sf(0.0f)));
        *facing = SlerpDir(*facing, target, float(k));
      }
      *turned = 1;
    }
    if (!(sf(d.anim_range1) > sf(0.0f))) return;
    if (d.f214) {
      *vel = {0.0f, 0.0f, 0.0f};
      return;
    }
    if (t >= sf(d.anim_range1)) return;
    sf len = Len(w.RootMotion());
    *vel = {float(len * sf(d.vel_dir.x)), float(len * sf(d.vel_dir.y)), float(len * sf(d.vel_dir.z))};
    d.speed = float(sf(Len(*vel)) / fmax_sse(sf(dt), sf(0.01f)));
    return;
  }
  if (d.anim.value != 4 || d.f214) return;
  d.vel_dir = d.w274;
  if (!(at >= sf(d.anim_range0))) {
    w.RequestFacing(facing, {d.w274, 100000.0f, 0.0f, 1e30f, 0, 1, 1});
    *turned = 1;
  }
  if (at >= sf(d.anim_range1)) return;
  Mat4 m = ActorOrIdentity(w);
  Vec3 rm = w.RootMotion();
  sf x = rm.x, y = rm.y, z = rm.z;
  sf vx = (sf(m.r[1].x) * y + sf(m.r[0].x) * x) + sf(m.r[2].x) * z;
  sf vy = (sf(m.r[1].y) * y + sf(m.r[0].y) * x) + sf(m.r[2].y) * z;
  sf vz = (sf(m.r[1].z) * y + sf(m.r[0].z) * x) + sf(m.r[2].z) * z;
  sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
  sf dot = (nx * vx + ny * vy) + nz * vz;
  *vel = {float(vx - nx * dot), float(vy - ny * dot), float(vz - nz * dot)};
  d.speed = float(sf(Len(*vel)) / fmax_sse(sf(dt), sf(0.01f)));
}

}  // namespace msm2::wallrun
