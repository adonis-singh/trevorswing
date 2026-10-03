// GTA V's software occlusion (the rage occlusion system [0x142e9ffc8], run each frame by fn_2aae50): the box occluders
// and occlude models of the loaded ymaps rasterized into a 128 x 72 inverse-depth buffer, reduced to the buffer the
// visibility tests read (fn_2c0c20 for lights, the scan for entities and LOD lights).
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "tse/cache.h"
#include "tse/renderer.h"
#include "tse/world.h"

namespace tse {

class Occlusion {
public:
    static constexpr int kW = 128, kH = 72;  // fn_1ef9680's raster window (0x14271d080); 2 x 2 samples per pixel
    explicit Occlusion(const Cache& c);
    // fn_2aa600 for the main viewport: every occluder of the occluder ymaps whose streaming extents contain the eye,
    // boxes (fn_1efe870's decode, the 12 triangles of 0x142945e80) and occlude models (fn_1efc090), front faces only;
    // per sample the nearest occluder (fn_1f08280 / fn_1f07bd0), per pixel the farthest of its 4 samples (fn_1f07190).
    void build(const Camera& cam);
    // fn_1f06820 / fn_1f06050: false when no face of the hull (triangles over v) facing the way fn_1f02010 keeps is
    // nearer than the buffer at any pixel centre; true when a vertex is behind the near plane.
    bool hull(std::span<const Vec3> v, std::span<const uint8_t> triangles, bool swap) const;
    bool box(Vec3 mn, Vec3 mx) const;
    // fn_2c0c20 (fn_3ef140, lights without flag bit 31): a capsule with an extent as its box, a spot with cos outer
    // >= 0.01 as the cap fn_2aa740 builds, other lights as the icosahedron of their radius.
    bool light(uint8_t type, Vec3 pos, Vec3 dir, float radius, float cosOuter, float extent) const;
    // fn_1ef9c20 with the eye's region (fn_946680's entity test, bias the context's +0x2aac; the LOD light job
    // fn_2c15c0, bias 0): false when the box's silhouette is off one screen edge or no buffer sample inside it is
    // farther than the box's nearest point less bias.
    bool aabb(Vec3 mn, Vec3 mx, float bias) const;
    // fn_946680 in the main view: the box around the archetype bounds transformed by the entity matrix m
    bool entity(const Mat34& m, const fmt::Archetype& a) const;
    struct ClipVert {
        float x, y, z, w;
    };
    std::span<const float> pixels() const { return pixels_; }  // inverse depth, row-major, y down
    uint32_t boxes = 0, models = 0, triangles = 0;             // rasterized by the last build (in view)

private:
    struct View {
        Vec3 eye, right, up, fwd;  // right / up scaled by 1 / tan of the half angles
    };
    struct ScreenVert {
        float x, y, iz;
    };
    ScreenVert project(Vec3 p) const;
    ClipVert clip(Vec3 p) const;
    float cell(int x, int y, int lane) const;  // the 64 x 36 grid's lane (x0y0, x1y0, x0y1, x1y1), row-major past a row's end
    template <class F>
    static bool rasterize(ScreenVert a, ScreenVert b, ScreenVert c, int n, float o, int w, int h, F f);
    void triangle(Vec3 a, Vec3 b, Vec3 c);
    void fill(ScreenVert a, ScreenVert b, ScreenVert c);
    std::span<const fmt::OccluderMap> maps_;
    std::span<const fmt::BoxOccluder> boxes_;
    std::span<const fmt::OccludeModel> models_;
    std::span<const uint8_t> data_;
    View view_{};
    std::vector<float> samples_, pixels_;
};

}  // namespace tse
