// The hero's wall impact during an air reaction: HeroTransitionManager vf208 TransitionWallFlop 0x112cdc0 (+0x680),
// which HeroStateAirHitReactLocal's vf12 0x12c1cf0 tries every frame, requesting HeroStateWallFlop (ClassInfo
// 0xb24bc50) when the mover's body touched a wall (contact normal |y| <= 0.3) while flying into it (the horizontal
// move against the normal, dot <= -0.5) at 5 m/s or more. RE notes: docs/re/hit-react.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/mover.h"
#include "msm2/state.h"

namespace msm2::state {

// HeroStateWallFlop transition data (0x133f110 on 0x119e0f0, 0x48 bytes).
#pragma pack(push, 1)
struct WallFlopRequest {
  uint32_t typeId;       // +0x00 global 0xb24bccc
  uint8_t size;          // +0x04 0x48
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 and +0x23 not written
  Vec3 pos;              // +0x24 the contact point's x, z at the hero's height (TM +0x714)
  Vec3 normal;           // +0x30 the contact normal (constructor: 0, 0, 1)
  uint8_t handle[8];     // +0x3c EntityHandle of the AirHitReact's attacker id (null)
  float c6;              // +0x44 the AirHitReact's custom value (constructor -1)
};
#pragma pack(pop)
static_assert(offsetof(WallFlopRequest, pos) == 0x24 && offsetof(WallFlopRequest, normal) == 0x30 &&
              offsetof(WallFlopRequest, handle) == 0x3c && offsetof(WallFlopRequest, c6) == 0x44 &&
              sizeof(WallFlopRequest) == 0x48);
// 0x133f110: the defaults.
WallFlopRequest WallFlopRequestBase(uint32_t typeId);

struct WallFlopEnv {
  virtual uint64_t Handle(uint32_t id) = 0;               // 0x34d2ae0(&out, &id): EntityHandle of the id's entity
  virtual bool Request(const WallFlopRequest& r) = 0;     // [tm+0x50] vf+0x50(0xb24bc50, &r)
};
// 0x112cdc0(tm, handle, c6) on the mover [cache+0xf8]. typeId: global 0xb24bccc.
bool TransitionWallFlop(const TransitionManager& tm, const mover::MoverStandard& m, uint32_t handle, float c6,
                        uint32_t typeId, WallFlopEnv& env);

}  // namespace msm2::state
