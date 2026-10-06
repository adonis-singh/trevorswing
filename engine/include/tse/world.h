// World queries over an imported cache: entity transforms, LOD selection, collision in world space.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <unordered_set>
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

struct VisibleEntity {
    uint32_t entity;
    uint8_t alpha;  // entity +0xac: 255 opaque, lower while fading out at the end of its LOD range
};

struct WorldView {
    const Cache& cache;
    std::span<const fmt::Ymap> ymaps;
    std::span<const fmt::Archetype> archetypes;
    std::span<const fmt::Entity> entities;
    // LOD children in the default state, CSR by parent. A parent with fewer than numChildren here (children are MLO
    // instances, script-only ymaps, or outside the imported region) keeps drawing, as a LOD stays drawn in GTA until
    // all its children are available.
    std::vector<uint32_t> childStart, children;
    std::vector<uint8_t> childLodLevel;  // per children entry, its lodLevel
    std::vector<Mat34> matrices;         // per entity, entityMatrix(e, true)
    // The loaded entities without a LOD parent, grouped by LOD level and 32 m xy cell; a bucket keeps the
    // box of its roots' positions and their largest lodDist, so the scan skips buckets that are out of range.
    struct RootBucket {
        float min[3], max[3], lodDist;
        uint32_t lodLevel, start, count;  // the bucket's roots: roots[start, start + count)
    };
    std::vector<RootBucket> rootBuckets;
    struct Root {
        uint32_t entity;
        float pos[3], lodDist;  // the entity's, kept here for the range test
    };
    std::vector<Root> roots;
    // Per ymap: loaded in this world state. A ymap loads when its parent ymap does; a map-group (IPL) ymap only when
    // its group is active (every map-group ymap is also flagged scripted); another scripted root ymap only when it is
    // active by its own name (REQUEST_IPL of the ymap). Active names are GTA's IPL state (IS_IPL_ACTIVE, recorded by
    // the Phase 1 plugin: gta/harness/ipl_state.py -> data/gta/ipl_state.json -> engine/tools/ipl_active.py).
    std::vector<uint8_t> ymapLoaded;
    WorldView(const Cache& c, const std::unordered_set<std::string>& activeIplGroups);

    bool loaded(const fmt::Entity& e) const { return ymapLoaded[e.ymap]; }
    // GTA's entity lodDist (entity +0xa8) as set at load: the LOD parent's childLodDist, 1.5x for an orphan HD
    // entity, otherwise the entity's (or its archetype's) own. Matches all 395 entities of visscan persp_mazebank_close.
    float lodDist(uint32_t entity) const;
    // GTA's scan (fn_312f30): an entity is in range while the camera is within lodDist x lodScale[lodLevel] + 20 m of
    // its LOD parent (of itself for a root), fading out over the last 20 m; a parent is hidden once every child is
    // fully in range and stays opaque while a child fades in. lodScale is per rage::eLodType (0x1442e2ba0).
    // Shadow-only archetypes are excluded (they never reach the colour passes). Sorted by entity.
    std::vector<VisibleEntity> visibleEntities(Vec3 camera, const std::array<float, 7>& lodScale) const;
};

// Active IPL group names, one per line (engine/tools/ipl_active.py).
std::unordered_set<std::string> readIplGroups(const std::string& path);

// Drawable LOD level for a distance (0 = high .. 3 = very low), skipping empty levels.
int drawableLod(const fmt::Drawable& d, float distance);

// Collision triangles (PolyTri only) of a bound in world space, appended as 9 floats per triangle.
// Returns the number of triangles; counts analytic primitives per PartType/PolyType into prims.
struct PrimCounts {
    uint32_t box = 0, sphere = 0, capsule = 0, cylinder = 0, disc = 0;
};
uint32_t appendCollisionTriangles(const Cache& c, uint32_t bound, const Mat34& toWorld, std::vector<float>& out, PrimCounts& prims);

}  // namespace tse
