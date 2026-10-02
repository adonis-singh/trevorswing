// Drawable and fragment lights of the drawn entities, built into GTA V's deferred light list (fn_3ffa50 per light
// entity, fn_400560, fn_3ef140, fn_3fa7b0) and converted to the shader constants of the deferred point, spot and
// capsule programs (lighting_locals.deferredLightParams, fn_3820e0 + fn_3dca50).
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "coronas.h"
#include "occlusion.h"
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

// A light of the reflection cube (fn_3face0's 15-word record, read by deferred_cube cs_directional_cube): a capsule's
// segment start, 1 / falloff^2, direction, falloff exponent, colour x intensity, capsule length, the spot cone's
// scale and offset, and the pixel classes it lights (bit 1 interior, bit 2 exterior).
struct CubeLight {
    float pos[3], invFalloff2, dir[3], falloffExp, colour[3], extent, spotScale, spotOffset;
    uint32_t mask;
};
static_assert(sizeof(CubeLight) == 60);

struct LightList {
    std::vector<DeferredLight> lights;  // entity lights, then LOD lights
    std::vector<CubeLight> cube;        // the reflection phase's list 0 (fn_3ef140), at most 128 (fn_310220)
    uint32_t entity = 0, lod[3] = {};   // lod: point, spot, capsule
    std::vector<CoronaRecord> coronas;  // entity light coronas (fn_400100), then LOD light coronas (fn_2c15c0)
    uint32_t entityCoronas = 0;
};

// The view frustum's four side planes, inside where n . p + d >= 0.
struct Frustum {
    std::array<Vec4f, 4> planes;
    bool sphere(Vec3 c, float r) const;
    bool box(Vec3 mn, Vec3 mx) const;  // fn_141ec1a10: the corner furthest along each plane normal
};

// Timecycle frame values the light build reads (fn_404210: [0x14481c8c0] + 0x68c, + 0x690).
struct LightTc {
    float lightFalloffMult, lodlightRangeMult;
};

// One LOD light sprite (fn_406700's instance: position, colour R G B in bytes 0..2, alpha = intensity x hour fade /
// 256 in byte 3) and the near distance of its category (GeneralParams0.y; closer sprites are not drawn).
struct DistantSprite {
    float pos[3], nearDist;
    uint32_t rgba, pad[3];
};
static_assert(sizeof(DistantSprite) == 32);

// visualsettings.dat distantlights.hourStart / hourEnd / streetLightHourStart / streetLighthourEnd.
struct DistantHours {
    float start, end, streetStart, streetEnd;
};

class SceneLights {
public:
    explicit SceneLights(const Cache& c);
    // Entity lights: at most kMaxLights, the nearest by distance beyond their bounding radius (fn_3fa7b0). Each light
    // is a light entity of the visibility scan (lod type orphan HD, its owner's lodDist): it exists while the distance
    // to its centre is within lodDist x lodScale[5] + 20 + kLightEntityListMargin. fn_3ef140 does not frustum-test
    // entity lights (the scan's frustum test is not ported); they are tested here with fn_3ef990's bounds as fn_3ef140
    // tests other lights (a sphere for points), then against the occlusion buffer (fn_2c0c20). LOD lights of the loaded lodlights ymaps:
    // fn_404210's instances (diffuse only), at most kMaxLodLights per type. Coronas of both (lodCoronas).
    LightList build(const WorldView& world, std::span<const VisibleEntity> entities, const std::array<float, 7>& lodScale, Vec3 eye,
                    const Conditions& cond, const LightTc& tc, const Frustum& frustum, const Occlusion& occlusion,
                    const CoronaSettings& cs) const;
    static constexpr size_t kMaxLights = 1024;
    static constexpr uint32_t kMaxLodLights[3] = {0x200, 0x1800, 0x180};

    // fn_406700: medium and large LOD lights of every loaded lodlights ymap whose box reaches past the category's
    // sprite distance, street lights faded by the street hours, the others by the general hours.
    std::vector<DistantSprite> distantSprites(const WorldView& world, Vec3 eye, const Conditions& cond, const DistantHours& hours) const;

private:
    // hd: the sorted hashes of the entity lights kept (fn_3fa7b0's list at 0x143d37690); a LOD light with one of them is
    // skipped. The job's two other lists (0x143d386a0, param block +0x1a8) are not traced.
    void lodLights(const WorldView& world, Vec3 eye, const Conditions& cond, const LightTc& tc, const Frustum& frustum,
                   const Occlusion& occlusion, std::span<const uint32_t> hd, LightList& out) const;
    // fn_2c15c0 (the LOD light job fn_2c1360): coronas of the loaded LOD lights in the frustum within their category's
    // corona range, without those of hd.
    void lodCoronas(const WorldView& world, Vec3 eye, const Conditions& cond, const Frustum& frustum, const CoronaSettings& cs,
                    std::span<const uint32_t> hd, LightList& out) const;
    std::span<const fmt::Light> lights_;
    std::vector<uint32_t> start_;  // per drawable, CSR into lights_
    std::span<const uint32_t> archetypeEffects_;  // per archetype, its ytyp extension count
    // fn_3ffa50: an archetype light with a nonzero lightHash is replaced by the owning entity's light effect instance
    // with the same lightHash (entity +0x10 extension, hash 0x143d4bd94).
    const fmt::Light& entityLight(uint32_t entity, const fmt::Light& archetypeLight) const;
    std::span<const fmt::Light> entityLights_;
    std::vector<uint32_t> entityStart_;  // per entity, CSR into entityLights_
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
