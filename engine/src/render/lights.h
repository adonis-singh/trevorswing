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

struct LightList {
    std::vector<DeferredLight> lights;  // entity lights, then LOD lights
    uint32_t entity = 0, lod[3] = {};   // lod: point, spot, capsule
};

// Timecycle frame values the light build reads (fn_404210: [0x14481c8c0] + 0x68c, + 0x690).
struct LightTc {
    float lightFalloffMult, lodlightRangeMult;
};

class SceneLights {
public:
    explicit SceneLights(const Cache& c);
    // Entity lights: at most kMaxLights, the nearest by distance beyond their bounding radius (fn_3fa7b0).
    // visible(centre, radius) is the view frustum test of fn_3ef140. LOD lights of the loaded lodlights ymaps:
    // fn_404210's instances (diffuse only), at most kMaxLodLights per type.
    LightList build(const WorldView& world, std::span<const uint32_t> entities, Vec3 eye, const Conditions& cond, const LightTc& tc,
                    const std::function<bool(Vec3, float)>& visible) const;
    static constexpr size_t kMaxLights = 1024;
    static constexpr uint32_t kMaxLodLights[3] = {0x200, 0x1800, 0x180};

private:
    void lodLights(const WorldView& world, Vec3 eye, const Conditions& cond, const LightTc& tc,
                   const std::function<bool(Vec3, float)>& visible, LightList& out) const;
    std::span<const fmt::Light> lights_;
    std::vector<uint32_t> start_;  // per drawable, CSR into lights_
    // fn_c87140 with the min flag: the minimum of the 3 x 3 min-height cells around each of the four cells nearest to
    // (x, y), interpolated bilinearly (along y, then x).
    float minGround(float x, float y) const;
    // [0x143d39ec0] + 0x100c as fn_3f2ef0 writes it each frame (.data 0x2888708..0x2888710): 1 + clamp((h - 50) / 450),
    // h = max(0, camera z - minGround).
    float lodRangeScale(Vec3 eye) const;
    std::span<const fmt::LodLight> lod_;
    fmt::HeightmapGrid grid_;
    std::span<const uint8_t> minHeights_;
};

}  // namespace tse
