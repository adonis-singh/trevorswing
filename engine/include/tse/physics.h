// Collision world over collision.tsc: one instance per static ybn (identity) and per placed prop (unscaled entity
// matrix, as GTA places bounds), a BVH per bound in bound space shared by its instances, and a BVH over instances.
// Queries filter primitives by their part's archetype type flags (EBoundCompositeFlags in CodeWalker).
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_set>
#include <vector>

#include "tse/world.h"

namespace tse {

namespace typeflag {
constexpr uint32_t Unknown = 1u << 0, MapWeapon = 1u << 1, MapDynamic = 1u << 2, MapAnimal = 1u << 3, MapCover = 1u << 4,
                   MapVehicle = 1u << 5, Object = 1u << 13, Foliage = 1u << 19, Glass = 1u << 26, MapRiver = 1u << 27,
                   MapStairs = 1u << 30, MapDeepSurface = 1u << 31;
constexpr uint32_t TestScript = 1u << 24;
// Static ybn parts without flags are all ma@ (bounds store layer 2): GTA's LOS probes pass through them (they hit
// the road 5 mm below), so no type.
constexpr uint32_t UntypedMa = 0, UntypedMaInclude = ~0u;
// fn_132e3e0 (CBaseModelInfo vf 20) gives an archetype's phArchetype its flags: dynamic archetypes (ytyp flag
// 0x20000) are objects, include 0x7f33ec4 (0x7f33ec0 with flag 0x4000000); other base archetypes (model type 1)
// whose bound is not a composite 0x3e / 0x7f3be40; special attribute 11 or 13 then makes either foliage. A non-dynamic composite keeps
// its file's per-child flags.
constexpr uint32_t kArchDynamic = 0x20000, kArchDynamicChildrenAll = 0x4000000;
constexpr uint32_t DynamicPropType = Object, DynamicPropInclude = 0x7f33ec4, DynamicPropIncludeAll = 0x7f33ec0,
                   MapPropType = 0x3e, MapPropInclude = 0x7f3be40, FoliagePropType = Foliage, FoliagePropInclude = 0x5f33ec4;
}  // namespace typeflag

// A query collides with a primitive when (prim type & typeMask) and (prim include & probeType), minus the materials
// its options exclude, and, with `accept`, when it accepts the primitive's material type, its instance's entity (-1 for
// a static ybn) and its type flags: a caller's own surface filter (MSM2's request masks,
// engine/src/traversal/engine_world.cpp).
struct Probe {
    uint32_t typeMask, probeType, options;
    const std::function<bool(uint32_t material, int32_t entity, uint32_t typeFlags)>* accept = nullptr;
};
// Measured on rays1 (options 0 and 7 only): option 7 skips polygons and parts whose phMaterial has SEE_THROUGH or
// SHOOT_THROUGH, and nothing by material type (map GLASS_* surfaces are hit). Which of bits 1 and 4 skips SHOOT_THROUGH
// is not measured yet; it is filed under IgnoreGlass.
namespace probeopt {
constexpr uint32_t IgnoreGlass = 1, IgnoreSeeThru = 2, IgnoreNoCollision = 4;
}
// START_SHAPE_TEST_LOS_PROBE(include flags, options): include 1 map, 2 vehicles, 4 peds, 8 ragdolls, 16 objects,
// 32 pickups, 64 glass, 128 river, 256 foliage, -1 everything; options as probeopt.
Probe losProbe(int includeFlags, int options);

struct CollisionHit {
    float t;  // fraction along the segment
    Vec3 pos, normal;
    uint32_t instance, part, poly;  // poly = fmt::kNone for an analytic part
    uint32_t materialType;          // index into collision.tsc "materialnames"
    int32_t entity;                 // world.tsc entity index, -1 for a static ybn
    uint32_t typeFlags;             // the primitive's type flags (typeflag::MapRiver: GTA's water surfaces)
};

class CollisionWorld {
public:
    // Static ybns (map-group ones only if their group is active) and the collision of loaded in-region entities,
    // those whose bound box meets the xy box `xy` (min x, min y, max x, max y; the Phase 1 host streams the map by
    // tile, everything else places the whole cache).
    CollisionWorld(const Cache& c, const WorldView& w, const std::unordered_set<std::string>& activeIplGroups,
                   std::array<float, 4> xy = {-INFINITY, -INFINITY, INFINITY, INFINITY});

    // Nearest hit of the segment a->b.
    bool segment(Vec3 a, Vec3 b, const Probe& probe, CollisionHit& hit) const;
    // The `maxHits` nearest hits of the segment, one per primitive, in the order MSM2's query collector keeps them
    // (Nearest in collision.cpp): the first `maxHits` found, then each nearer one in the place of the farthest.
    void segment(Vec3 a, Vec3 b, const Probe& probe, uint16_t maxHits, std::vector<CollisionHit>& out) const;
    // First contact of the capsule (axis a-b, radius r) moved by t * move, t in [0, 1]: hit.t = t, pos the obstacle's
    // point, normal from it toward the capsule. Both sides of triangles collide. A capsule touching at t = 0 and
    // moving away does not hit, nor one that starts overlapping a primitive (overlap finds those).
    bool capsule(Vec3 a, Vec3 b, float r, Vec3 move, const Probe& probe, CollisionHit& hit) const;
    // The `maxHits` first contacts of the capsule cast, one per primitive, kept as segment()'s.
    void capsule(Vec3 a, Vec3 b, float r, Vec3 move, const Probe& probe, uint16_t maxHits,
                 std::vector<CollisionHit>& out) const;
    // The `maxHits` first contacts, one per primitive, of the convex hull of pts[0..n) (n <= 128) grown by r moved by
    // t * move, as capsule() casts the capsule (hknp's convex shapes: vertices and a convex radius).
    void convex(const Vec3* pts, int n, float r, Vec3 move, const Probe& probe, uint16_t maxHits,
                std::vector<CollisionHit>& out) const;
    // Every primitive closer than r to c: t = the distance to its surface (negative inside a sphere, capsule or
    // cylinder's radius), pos its closest point, normal from it toward c.
    void overlap(Vec3 c, float r, const Probe& probe, std::vector<CollisionHit>& out) const;

    struct Instance {
        uint32_t bound;
        int32_t entity;
        Mat34 toWorld, toLocal;
        float mn[3], mx[3];  // world AABB
    };
    const std::vector<Instance>& instances() const { return inst_; }
    const char* materialName(uint32_t materialType) const;
    const char* boundName(uint32_t bound) const;
    size_t primCount() const { return prims_.size(); }

    // Primitive in bound space. Tri: a, b, c. Sphere: a = centre, r. Capsule and cylinder: axis segment a-b, r (a disc
    // is a cylinder along its local X). Box: a = corner, b/c/d = edge vectors.
    enum PrimType : uint32_t { Tri, Sphere, Capsule, Cylinder, Box };
    struct Prim {
        float a[3], b[3], c[3], d[3], r;
        uint32_t type, typeFlags, includeFlags, part, poly, material;
        uint32_t ignore;  // probeopt bits that skip this prim (material class and polygon material flags)
    };
    // convex()'s cast against one primitive (t in [0, 1]): the box worlds of the host tests use it.
    static bool castConvexPrim(const Prim& p, const Vec3* pts, int n, float r, Vec3 move, float& t, Vec3& pos,
                               Vec3& normal);

private:
    struct Node {
        float mn[3], mx[3];
        uint32_t start, count;  // leaf: prims [start, start + count); inner (count 0): children start, start + 1
    };
    struct BoundTree {
        uint32_t node = fmt::kNone;  // root in nodes_, kNone when the bound has no primitive
    };
    void buildBound(uint32_t bound, const fmt::Archetype* archetype);  // nullptr: a static ybn
    uint32_t buildNodes(std::vector<Node>& nodes, std::vector<uint32_t>& order, const std::vector<float>& boxes, uint32_t start,
                        uint32_t count);
    template <class T>
    struct Nearest;
    void segmentBound(uint32_t instance, Vec3 a, Vec3 b, const Probe& probe, Nearest<float>& near) const;
    // Instances whose world AABB meets the box, and an instance's primitives (passing the probe) whose node boxes
    // meet a box in bound space.
    template <class F>
    void instancesNear(const float* mn, const float* mx, F&& visit) const;
    template <class F>
    void nearPrims(const Instance& in, const float* mn, const float* mx, const Probe& probe, F&& visit) const;

    const Cache& c_;
    std::vector<Prim> prims_;
    std::vector<Node> nodes_;       // per-bound trees
    std::vector<BoundTree> trees_;  // per bound in collision.tsc
    std::vector<uint32_t> typing_;  // per bound: the archetype typing it was built with (~0u: not built)
    std::vector<Instance> inst_;
    std::vector<Node> top_;         // over inst_
    std::vector<uint32_t> topOrder_;
};

}  // namespace tse
