// The StateValue (a phase byte with its previous value, flags and the time it was set): 0x3676910 set and 0x3676890 age.
// Layout: +0 value, +1 previous, +2 flags (bit 0 set, bit 1: the clock is 0x34588b0), +4 float time of the last set.
#pragma once
#include <cstdint>
#include <cstring>

#include "msm2/math.h"

namespace msm2::state {

// 0x3676910: the time source is read first (t), then the previous value, the "set" bit, the time and the value are written.
inline void StateValueSet(uint8_t* o, uint8_t v, float t) {
  if (o[0] != v) o[1] = o[0];
  o[2] |= 1;
  std::memcpy(o + 4, &t, 4);
  o[0] = v;
}
// 0x3676890: max(now - set time, 0); a NaN gives 0.
inline float StateValueAge(const uint8_t* o, float now) {
  float set;
  std::memcpy(&set, o + 4, 4);
  return float(fmax_sse(sf(now) - sf(set), sf(0.0f)));
}

}  // namespace msm2::state
