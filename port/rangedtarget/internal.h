// Helpers shared by the ranged-target ports that are not part of the public interface.
#pragma once
#include "msm2/ranged_target.h"

namespace msm2::rt::detail {

inline sf Abs(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
inline sf C(uint32_t bits) { return FloatFromBits(bits); }
// vucomiss / jne not taken: equal or unordered.
inline bool Same(sf x, sf y) { return !(x < y || x > y); }
// Some component of the 12-byte vector at `v` is ordered-unequal to zero (the inverse of three `vucomiss 0 / jne` falling through).
inline bool NonZero(const uint8_t* v) {
  for (size_t k = 0; k < 12; k += 4) {
    const sf x = rdf(v, k);
    if (x < sf(0.0f) || x > sf(0.0f)) return true;
  }
  return false;
}
// The timer object of the pick state (0x3676910 sets its state, stamped with its clock; flags byte +2: 2 the unscaled clock, 4 the second game clock, 8 an actor's; none the game
// clock): its clock now, and the set.
sf TimerNow(const uint8_t* timer, Engine& engine);
void TimerSet(uint8_t* timer, uint8_t state, Engine& engine);
// 0x3129560(out, v, angle): v turned about +Y.
inline Vec3 RotateY(const Vec3& v, sf angle) {
  float s, c;
  SinCos(&s, &c, float(angle));
  return {float(sf(v.x) * sf(c) + sf(v.z) * sf(s)), v.y, float(sf(v.z) * sf(c) - sf(v.x) * sf(s))};
}

}  // namespace msm2::rt::detail
