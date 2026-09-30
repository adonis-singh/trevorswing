// World queries over an imported cache: entity transforms, LOD selection, collision in world space.
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "tse/cache.h"

namespace tse {

struct Vec3 {
    float x, y, z;
};

// Row-major 3x4: rows produce x, y, z; column 3 is the translation.
struct Mat34 {
    std::array<float, 12> m;
    static Mat34 identity() { return {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}}; }
    static Mat34 from(const float* p) {
        Mat34 r;
        for (int i = 0; i < 12; i++) r.m[i] = p[i];
        return r;
    }
    Vec3 apply(Vec3 v) const {
        return {m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3], m[4] * v.x + m[5] * v.y + m[6] * v.z + m[7],
                m[8] * v.x + m[9] * v.y + m[10] * v.z + m[11]};
    }
};
Mat34 operator*(const Mat34& a, const Mat34& b);

// Object-to-world matrix of an entity: rotation from its quaternion, scaleXY on local x/y, scaleZ on local z.
Mat34 entityMatrix(const fmt::Entity& e, bool withScale);

namespace archflag {
constexpr uint32_t ShadowOnly = 2048, DoubleSided = 65536;
}

struct WorldView {
    const Cache& cache;
    std::span<const fmt::Ymap> ymaps;
    std::span<const fmt::Archetype> archetypes;
    std::span<const fmt::Entity> entities;
    // LOD children in the default state, CSR by parent. A parent with fewer than numChildren here (children are MLO
    // instances, script-only ymaps, or outside the imported region) keeps drawing, as a LOD stays drawn in GTA until
    // all its children are available.
    std::vector<uint32_t> childStart, children;
    explicit WorldView(const Cache& c);

    // Default world state: the ymap is loaded without scripts (not scripted, not an IPL map group).
    bool defaultState(const fmt::Entity& e) const;
    float lodDist(uint32_t entity) const;
    // LOD tree walk by distance from the roots (entities without a parent within their lodDist). Shadow-only
    // archetypes are excluded (they never reach the colour passes).
    std::vector<uint32_t> visibleEntities(Vec3 camera) const;
};

// Drawable LOD level for a distance (0 = high .. 3 = very low), skipping empty levels.
int drawableLod(const fmt::Drawable& d, float distance);

// Collision triangles (PolyTri only) of a bound in world space, appended as 9 floats per triangle.
// Returns the number of triangles; counts analytic primitives per PartType/PolyType into prims.
struct PrimCounts {
    uint32_t box = 0, sphere = 0, capsule = 0, cylinder = 0, disc = 0;
};
uint32_t appendCollisionTriangles(const Cache& c, uint32_t bound, const Mat34& toWorld, std::vector<float>& out, PrimCounts& prims);

}  // namespace tse
