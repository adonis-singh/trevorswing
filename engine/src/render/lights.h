// Drawable and fragment lights of the drawn entities, built into GTA V's deferred light list (fn_3ffa50 per light
// entity, fn_400560, fn_3ef140, fn_3fa7b0) and converted to the shader constants of the deferred point, spot and
// capsule programs (lighting_locals.deferredLightParams, fn_3820e0 + fn_3dca50).
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "tse/cache.h"
#include "tse/lighting.h"
#include "tse/world.h"

namespace tse {

// engine/shaders/light.vert: deferredLightParams[0..13], then the world-space box the light volume is drawn over.
struct DeferredLight {
    std::array<Vec4f, 14> params;
    Vec4f boxMin, boxMax;
};
static_assert(sizeof(DeferredLight) == 256);

class SceneLights {
public:
    explicit SceneLights(const Cache& c);
    // At most kMaxLights, the nearest by distance beyond their bounding radius (fn_3fa7b0). visible(centre, radius)
    // is the view frustum test of fn_3ef140.
    std::vector<DeferredLight> build(const WorldView& world, std::span<const uint32_t> entities, Vec3 eye, const Conditions& cond,
                                     const std::function<bool(Vec3, float)>& visible) const;
    static constexpr size_t kMaxLights = 1024;

private:
    std::span<const fmt::Light> lights_;
    std::vector<uint32_t> start_;  // per drawable, CSR into lights_
};

}  // namespace tse
