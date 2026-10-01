// HeroStateWallRunJumpLocal: motion 0x141ba30 and vf19 0x141b5f0.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallrun.h"
#include "msm2/wallrun_jumpstate.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// Rows of the wall frame applied to a direction, as 0x141b5f0 does.
Vec3 FrameDir(const Mat4& m, const Vec3& v) {
  const sf x = v.x, y = v.y, z = v.z;
  return {float((y * sf(m.r[1].x) + x * sf(m.r[0].x)) + z * sf(m.r[2].x)),
          float((x * sf(m.r[0].y) + y * sf(m.r[1].y)) + z * sf(m.r[2].y)),
          float((x * sf(m.r[0].z) + y * sf(m.r[1].z)) + z * sf(m.r[2].z))};
}

}  // namespace

Vec3 JumpMotion(WallRunJumpLocal& d, float dt_, WallRunJumpLocalCalls& c) {
  const sf dt = dt_;
  const sf nx = d.grav_dir.x, ny = d.grav_dir.y, nz = d.grav_dir.z;
  {
    const sf vx = d.vel.x, vy = d.vel.y, vz = d.vel.z;
    if (((vx * nx) + (vy * ny)) + nz * vz > sf(-0.0f)) d.grav = d.grav_down;
  }
  const sf g = d.grav;
  const sf ox = d.vel.x, oy = d.vel.y, oz = d.vel.z;
  const sf vx = (nx * g) * dt + ox, vy = (g * ny) * dt + oy, vz = (g * nz) * dt + oz;
  d.vel = {float(vx), float(vy), float(vz)};
  Vec3 out = {float(((vx + ox) * sf(0.5f)) * dt), float(((oy + vy) * sf(0.5f)) * dt),
              float(((oz + vz) * sf(0.5f)) * dt)};
  if (((vy * ny) + (vx * nx)) + vz * nz > sf(0.0f)) {
    const WallRunJumpRemote& r = c.Remote();
    if (r.landed) {
      const sf mx = -nx, my = -ny, mz = -nz;
      const sf plane = ((my * sf(r.land_point.y)) + (mx * sf(r.land_point.x))) + mz * sf(r.land_point.z);
      const Vec3 P = c.Position();
      const sf dist = (((my * sf(P.y)) + (mx * sf(P.x))) + mz * sf(P.z)) - plane;
      const sf px = out.x, py = out.y, pz = out.z;
      const sf proj = ((px * nx) + (py * ny)) + nz * pz;
      if (proj > dist) {
        const sf n2 = ((nx * nx) + (ny * ny)) + nz * nz;
        const sf q = proj / n2;
        const sf s = sf(F(0x26901d7d)) < fabs_bits(n2) ? q : sf(0.0f);
        const sf ax = s * nx, ay = s * ny, az = s * nz;
        const sf a2 = ((ay * ay) + (ax * ax)) + az * az;
        const sf k = dist / sqrt_ss(a2);
        const bool tiny = a2 < sf(F(0x26901d7d));
        out.x = float((tiny ? dist : k * ax) + (px - proj * nx));
        out.y = float((py - proj * ny) + (tiny ? sf(0.0f) : k * ay));
        out.z = float((pz - proj * nz) + (tiny ? sf(0.0f) : k * az));
      }
    }
  }
  const Mat4& q = d.to_local;
  d.l_vel = {float((vy * sf(q.r[1].x) + vx * sf(q.r[0].x)) + vz * sf(q.r[2].x)),
             float((vx * sf(q.r[0].y) + vy * sf(q.r[1].y)) + vz * sf(q.r[2].y)),
             float((vx * sf(q.r[0].z) + vy * sf(q.r[1].z)) + vz * sf(q.r[2].z))};
  return out;
}

void JumpFrame(WallRunJumpLocal& d, WallRunJumpLocalCalls& c) {
  Mat4 x;
  Vec3 s;
  const bool ok = c.WallTransform(d.wall_handle, &x, &s);
  WallFrameOf(ok ? &x : nullptr, s, &d.to_world, &d.to_local);
  d.grav_dir = FrameDir(d.to_world, d.l_grav_dir);
  d.vel = FrameDir(d.to_world, d.l_vel);
}

}  // namespace msm2::wallrun
