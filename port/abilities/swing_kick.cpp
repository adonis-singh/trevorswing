#include "msm2/abilities_swing_kick.h"

namespace msm2::swingkick {

namespace {
constexpr sf kTiny = __builtin_bit_cast(float, 0x26901d7du);  // 1e-15
}

Vec3 Integrate(TweakSync& s, float dt) {
  const sf vx = s.vel.x, vy = s.vel.y, vz = s.vel.z, t = dt;
  const XZ d = NormXZ_MaxZ0X(vx, vz);
  const sf speed = MoveTowards(float(LenXZ_MaxXZ(vx, vz)), s.targetSpeed, s.accel, dt);
  const sf sq = d.x * d.x + d.z * d.z;
  const sf k = speed / sqrt_ss(sq);
  const bool tiny = sq < kTiny;
  const sf nx = tiny ? speed : d.x * k;
  const sf nz = tiny ? sf(0.0f) : k * d.z;
  const sf ny = t * s.gravity + vy;
  const sf half = 0.5f;
  const Vec3 out{float((nx + vx) * half * t), float((ny + vy) * half * t), float((nz + vz) * half * t)};
  s.vel = {float(nx), float(ny), float(nz)};
  return out;
}

}  // namespace msm2::swingkick
