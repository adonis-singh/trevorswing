// HeroTransitionManager vf224 0x112ede0 TransitionSwim.
#include "msm2/state_swim.h"

namespace msm2::state {

bool TransitionSwim(const TransitionManager& tm, uint32_t arg, bool forced, const uint8_t* data, SwimEnv& env) {
  if (env.NoSwimVolume() || (tm.f801 & 0x10)) return false;
  const bool skid = data ? data[0x19] != 0 : true;
  const mover::MoverStandard* m = env.Mover();
  if (!m) return false;
  if (!forced || !m->pubValidB) {
    // vcomiss heightB, 0; ja: above the water. vcomiss (heightGround - heightB), 1.4 (.data 0x99e7a98); jbe: shallow.
    if (sf(m->heightB) > sf(0.0f)) return false;
    if (!(sf(m->heightGround) - m->heightB > sf(FloatFromBits(0x3fb33333)))) return false;
  }
  bool clear = false;
  if (skid) {
    // The horizontal speed (TM +0x7a8, +0x7b0) as the robust length: m = max(|x|, |z|), sqrt((z/m)^2 + (x/m)^2) * m.
    const sf vx(tm.heroVel.x), vz(tm.heroVel.z);
    const sf mm = fmax_sse(fabs_bits(vx), fabs_bits(vz)), k = sf(1.0f) / mm;
    const sf a = vz * k, b = vx * k;
    const sf r = sqrt_ss(a * a + b * b) * mm;
    const sf speed = sf(0.0f) < mm ? r : sf(0.0f);
    if (!((tm.f7d0 >> 8) & 1) && speed > sf(env.MinSpeedForDragFirst())) {
      // vcomiss 1e-4, [tracker +0x3f4]; setb: a pending +0x3f4 (or NaN) skips the skid and is cleared by the swim.
      const float t = env.Tracker3f4();
      clear = !(0.0001f >= t);
      if (!clear && env.WaterSkid()) return true;
    }
  }
  if (!env.RequestSwim(arg, data)) return false;
  if (clear) env.ClearTracker3f4();
  return true;
}

bool JumpSwimTransition(const JumpProcessor& p, JumpSwimEnv& env) {
  const mover::MoverStandard& m = env.Mover();
  const int32_t js = env.TrackerJumpState();
  const uint32_t cls = js == 2 || js == 4 ? 0xb183da55u : 0x7855324cu;
  bool forced = false;
  if (!env.NoSwimVolume() && sf(FloatFromBits(0x3fb33333)) < sf(m.heightGround) - m.heightB) {
    float range;
    if (env.ClipRange(cls, 0xa2db0e32, &range) && sf(0.0f) <= sf(range))
      forced = sf(p.f3a8) <= sf(env.Dt()) + range;
  }
  uint8_t data[0x20] = {};
  data[0x18] = 1;
  data[0x19] = 1;
  return env.Swim(cls, forced, data);
}

}  // namespace msm2::state
