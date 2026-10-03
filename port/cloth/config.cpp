#include "msm2/cloth.h"

#include <cmath>
#include <stdexcept>

#include "tse/simd.h"

namespace msm2::cloth {

PhysicsConfig LoadPhysicsConfig(const assets::Archives& archives, std::string_view actor) {
  const auto node = assets::ActorComponent(archives, actor, "PhysicsComponent");
  PhysicsConfig out;
  const auto field = [&](std::string_view name) {
    const auto* v = node.find(name);
    if (v && v->kind != assets::ConfigNode::Kind::Number)
      throw std::invalid_argument("cloth: PhysicsComponent scalar type");
    return v;
  };
  const auto byte = [&](std::string_view name, uint8_t& out) {
    if (const auto* v = field(name)) {
      if (!std::isfinite(v->number) || v->number < 0 || v->number > 255 || std::trunc(v->number) != v->number)
        throw std::invalid_argument("cloth: PhysicsComponent byte range");
      out = uint8_t(v->number);
    }
  };
  if (const auto* v = field("ClothTeleportDistance")) out.teleportDistance = v->f32();
  byte("ClothSettleIterations", out.warmupSteps);
  byte("ClothSettlingFrameCount", out.warmupFrames);
  if (const auto* v = field("ClothSettleOnSpawn")) out.settleOnSpawn = v->number != 0;
  return out;
}

Config BodyConfig(const PhysicsConfig& physics, Config prior) {
  //2be2b59 squares first;2be3cef uses the component value as minss's FIRST operand.
  const float squared = simd::mul_ss(physics.teleportDistance, physics.teleportDistance);
  prior.teleportSquared = simd::cvtss_f32(simd::min_ss(simd::set_ss(squared), simd::set_ss(prior.teleportSquared)));
  prior.warmupSteps = physics.warmupSteps;
  prior.warmupFrames = physics.warmupFrames;
  prior.flags |= physics.settleOnSpawn ? 8 : 0;
  return prior;
}

Config PartConfig(const PhysicsConfig& physics, bool helperPlaced, Config prior) {
  prior.flags = helperPlaced ? 0x88 : 0x08;
  prior.teleportSquared = simd::mul_ss(physics.teleportDistance, physics.teleportDistance);
  prior.warmupSteps = physics.warmupSteps;
  return prior;
}

}  // namespace msm2::cloth
