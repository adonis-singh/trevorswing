#include "msm2/cloth_gravity.h"

namespace msm2::cloth {

void HeroGravityInit(HeroGravity& state) { state.flags &= 0xfc; }
void HeroGravityAxes(HeroGravity& state, bool enabled) {
  state.flags = (state.flags & 0xfe) | uint8_t(enabled);
}
Gravity HeroGravityModelsPlaced() { return {{0, -9.8f, 0}, 0, false}; }

std::optional<Gravity> HeroGravityUpdate(HeroGravity& state, const HeroGravityInput& input) {
  const uint8_t prior = state.flags;
  state.flags = (state.flags & 0xfd) | (input.tmPresent ? input.tmFlags801 & 2 : 0);
  if (state.flags & 2) {
    if (prior & 2) return std::nullopt;  //106c2bf: no gravity setter
    return HeroGravityModelsPlaced();
  }
  if (!(state.flags & 1)) return Gravity{{-0.f, -9.8f, -0.f}, 0xb11bab9, true};
  Vec3 y{0, 1, 0}, z{0, 0, 1};
  if (input.actorPresent) {
    //106c40d..106c42c: unordered/nonpositive scales use zero; division remains full precision.
    const sf iy = sf(input.scaleY) > sf(0) ? sf(1) / sf(input.scaleY) : sf(0);
    const sf iz = sf(input.scaleZ) > sf(0) ? sf(1) / sf(input.scaleZ) : sf(0);
    y = {float(iy * sf(input.actor.r[1].x)), float(iy * sf(input.actor.r[1].y)), float(iy * sf(input.actor.r[1].z))};
    z = {float(iz * sf(input.actor.r[2].x)), float(iz * sf(input.actor.r[2].y)), float(iz * sf(input.actor.r[2].z))};
  }
  Vec3 direction = -z;
  if (input.controllerPresent) {
    if (input.controllerFlags & 0x40000) direction = y;
    else if (input.controllerFlags & 0x10000) direction = -y;
  }
  return Gravity{{float(sf(direction.x) * sf(9.8f)), float(sf(direction.y) * sf(9.8f)),
                  float(sf(direction.z) * sf(9.8f))}, 0, false};
}

}  // namespace msm2::cloth
