// HeroTransitionManager +0x480 0x1120e60 (HeroStateSyncedThrow request with the target's velocity as the throw
// direction) from the disassembly (msm2/state_web_yank.h); the data constructor is 0x12769a0 on 0x119e0f0.
#include <cstring>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_web_yank.h"

namespace msm2::state {

bool TransitionSyncedThrow(const uint8_t* target, const uint8_t* object, uint32_t idSyncedThrow,
                           SyncedThrowTmEnv& env) {
  if (!target) return false;
  uint8_t d[0x70] = {};
  auto put32 = [&](size_t off, uint32_t v) { std::memcpy(d + off, &v, 4); };
  TransitionDataInitBase(d);
  put32(0, idSyncedThrow);
  d[4] = 0x50;
  put32(0x40, 1);
  uint16_t w;
  uint32_t v;
  std::memcpy(&w, target + 8, 2);
  std::memcpy(&v, target + 0xc, 4);
  const uint64_t handle = env.HandleOfId(uint32_t(w & 0x7ff) << 20 | (v & 0xfffff));
  std::memcpy(d + 0x24, &handle, 8);
  // The target's velocity over its scale: 1 / scale when the scale is positive, else 0 (a NaN scale gives 0).
  sf x(0.0f), y(0.0f), z(1.0f);
  if (object) {
    float scale, ox, oy, oz;
    std::memcpy(&scale, object + 0x78, 4);
    std::memcpy(&ox, object + 0x20, 4);
    std::memcpy(&oy, object + 0x24, 4);
    std::memcpy(&oz, object + 0x28, 4);
    const sf inv = sf(scale) > sf(0.0f) ? sf(1.0f) / sf(scale) : sf(0.0f);
    x = inv * sf(ox), y = inv * sf(oy), z = inv * sf(oz);
  }
  const float fx = float(x), fy = float(y), fz = float(z);
  std::memcpy(d + 0x2c, &fx, 4), std::memcpy(d + 0x30, &fy, 4), std::memcpy(d + 0x34, &fz, 4);
  d[0x4c] |= 1;
  put32(0x38, 0x6eaee50), put32(0x3c, 0x55), put32(0x44, 1), put32(0x48, 1);  // the constructor's defaults overwritten
  return env.Request(kClsSyncedThrow, d);
}

}  // namespace msm2::state
