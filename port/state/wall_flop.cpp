// HeroTransitionManager TransitionWallFlop 0x112cdc0 (msm2/state_wall_flop.h).
#include <cstring>

#include "msm2/state_air.h"
#include "msm2/state_wall_flop.h"

namespace msm2::state {

WallFlopRequest WallFlopRequestBase(uint32_t typeId) {
  WallFlopRequest r;
  std::memset(&r, 0, sizeof r);
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&r));
  r.typeId = typeId;
  r.size = 0x48;
  r.normal = {0.0f, 0.0f, 1.0f};
  r.c6 = -1.0f;
  return r;
}

bool TransitionWallFlop(const TransitionManager& tm, const mover::MoverStandard& m, uint32_t handle, float c6,
                        uint32_t typeId, WallFlopEnv& env) {
  if ((tm.f7d0 >> 8) & 1) return false;
  if (!m.f1a8) return false;
  const sf dt = m.moveTime;
  const sf k = dt > sf(0.0f) ? sf(1.0f) / dt : sf(0.0f);
  const sf vz = k * m.move.z, vx = sf(m.move.x) * k;
  const sf nx = m.contact16c.x, ny = m.contact16c.y, nz = m.contact16c.z;
  sf fx = nx, fz = nz;
  const sf mn = fmax_sse(fmax_sse(sf(0.0f), fabs_bits(nz)), fabs_bits(nx));
  if (mn > sf(0.0f)) {
    const sf r = sf(1.0f) / mn;
    const sf xx = r * nx, yy = r * sf(0.0f), zz = r * nz;
    const sf s = sf(1.0f) / sqrt_ss((yy * yy + xx * xx) + zz * zz);
    fx = xx * s, fz = zz * s;
  }
  if (fabs_bits(ny) > FloatFromBits(0x3e99999a)) return false;  // ja: unordered goes on
  sf dx = vx, dz = vz;
  const sf mv = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
  if (mv > sf(0.0f)) {
    const sf r = sf(1.0f) / mv;
    const sf zz = r * vz, xx = r * vx;
    const sf s = sf(1.0f) / sqrt_ss(zz * zz + xx * xx);
    dx = s * xx, dz = s * zz;
  }
  if (fx * dx + fz * dz > FloatFromBits(0xbf000000)) return false;  // ja: unordered goes on
  const sf ms = fmax_sse(fabs_bits(vx), fabs_bits(vz));
  const sf r = sf(1.0f) / ms;
  const sf zz = r * vz, xx = r * vx;
  const sf speed = sf(0.0f) < ms ? sqrt_ss(zz * zz + xx * xx) * ms : sf(0.0f);
  if (!(speed >= FloatFromBits(0x40a00000))) return false;  // jb: unordered too
  WallFlopRequest q = WallFlopRequestBase(typeId);
  q.pos = {m.contact160.x, TmGet<float>(tm, 0x714), m.contact160.z};
  q.normal = m.contact16c;
  const uint64_t h = env.Handle(handle);
  std::memcpy(q.handle, &h, 8);
  q.c6 = c6;
  return env.Request(q);
}

}  // namespace msm2::state
