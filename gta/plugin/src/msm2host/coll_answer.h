// The GTA answers to MSM2's collision queries (msm2/coll.h) as native hit records: Phase 1's answers (World's map
// queries, the engine collision through hostRay / hostCapsuleCast / hostOverlap) in the layout the exe's query
// service produces. The standalone's query service (engine/src/msm2/world_queries.cpp) answers the translated
// program with these; engine/tests/world_queries_host_test.cpp compares them with the Phase 1 adapters' answers.
// docs/re/world-queries.md.
//
// GTA's side of each field:
// - fraction: the hit distance over the query length (segment for rays and sweeps, the move for casts); for overlaps
//   the distance to the surface (hknp's closest-points distance).
// - position: the contact's; the sync ray's is from + (to - from) * fraction, as 0x2befb30 computes it.
// - flags, material (+0x3a and +0x3c), key: the primitive's MSM2 surface (World's RayHit, engine_world.h
//   Msm2Surface: GTA material and map / prop / fence / foliage / water class).
// - body: 0 for GTA's map and props, which are static here: MSM2's static world resolves to no entity (every recorded
//   wall corner hit's 0x2bf17e0 entity is 0). A vehicle's body is its GTA handle with generation 1, so its entity id
//   (0x2bf17e0) is (1 << 20) | handle; the standalone has no vehicle collidables yet and stops on one.
// - part -1, local 0.
// - which surfaces a query meets: the request's mask (+6 & 0x7ff), InsomniacCollisionFilter's any-common-bit test
//   0x2bd83c0 against the surface's flags, every surface for 0 (the hit limit applies to the surfaces that pass).
#pragma once
#include <cstdint>
#include <vector>

#include <cmath>
#include <stdexcept>
#include <string>
#include "msm2/coll.h"
#include "msm2/cylinder.h"
#include "traversal.h"

namespace msm2host {

// The triangle flags of GTA's map polygons (MSM2's building walls: kWallRun 0x80 and kWallCrawl 0x200 among them),
// the default of RayHit.
constexpr uint32_t kMapHitFlags = 0x6bf;

}  // namespace msm2host

namespace msm2host::coll {

using msm2::coll::Hit;

// |v| as msm2host::length (coords.h) computes it.
inline float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// A vehicle's body: index = GTA handle, generation 1.
inline uint32_t body(const RayHit& h) { return h.vehicle ? (1u << 24 | (uint32_t(h.entity) & 0xffffff)) : 0; }

// CollResult_HitEntityId 0x2bf17e0 of a body: ((generation & 0x7ff) << 20) | (index & 0xfffff), 0 without one.
inline uint32_t entityId(uint32_t body) { return body ? ((body >> 24) & 0x7ff) << 20 | (body & 0xfffff) : 0; }

// The hit mask of request preset `preset` (0x2bcdee0 copies it from the table PhysicsSystem vf1 0x35a6a80 builds:
// kMove 1, kHeroMove 2, kGround 4, kProjectile 8, kTargeting 0x10, kCamera 0x20, kCamObstruct 0x40, kWallRun 0x80,
// kWater 0x100, kWallCrawl 0x200, kHeroAltMove 0x400; preset 19 keeps 0xffff). The filter tests +6 & 0x7ff.
inline uint16_t presetMask(uint32_t preset) {
    static constexpr uint16_t kMasks[20] = {5, 1, 5, 7, 2, 0x404, 4, 4, 4, 8, 0x10, 0x20, 0x40, 8, 8, 0x80, 0x200, 0x100,
                                            0x104, 0xffff};
    if (preset >= 20) throw std::logic_error("request preset " + std::to_string(preset));
    return kMasks[preset];
}

inline Hit hit(const RayHit& h, float fraction, Vec3 pos) {
    Hit r{};
    r.fraction = fraction;
    r.flags = h.flags;
    r.body = body(h);
    r.normal = h.normal;
    r.pos = pos;
    r.key = h.key;
    r.part = -1;
    r.material = h.material;
    r.material2 = uint16_t(h.material);
    return r;
}

// The `maxHits` nearest hits of a ray, sweep or casts (World::rays / sweeps / capsuleCasts / convexCasts) on the
// surfaces `mask` meets, as records.
inline std::vector<Hit> records(const std::vector<RayHit>& hits, float length) {
    std::vector<Hit> r;
    for (const RayHit& h : hits) r.push_back(hit(h, h.dist / length, h.pos));
    return r;
}
// Coll_IssueRay 0x2c006d0: at the contacts.
inline std::vector<Hit> rays(World& w, Vec3 from, Vec3 to, uint16_t maxHits, uint16_t mask,
                             std::vector<RayHit>& scratch) {
    w.rays(from, to, maxHits, mask, scratch);
    return records(scratch, length(to - from));
}
// The sync ray 0x2c00720: its positions from the fractions (0x2befb30).
inline std::vector<Hit> raysNow(World& w, Vec3 from, Vec3 to, uint16_t maxHits, uint16_t mask,
                                std::vector<RayHit>& scratch) {
    std::vector<Hit> r = rays(w, from, to, maxHits, mask, scratch);
    for (Hit& h : r) {
        const float f = h.fraction;
        h.pos = {(to.x - from.x) * f + from.x, (to.y - from.y) * f + from.y, (to.z - from.z) * f + from.z};
    }
    return r;
}
// Sphere sweeps 0x2c00900 / 0x2c00950: a sphere of `radius` from `from` to `to`.
inline std::vector<Hit> sweeps(World& w, Vec3 from, Vec3 to, float radius, uint16_t maxHits, uint16_t mask,
                               std::vector<RayHit>& scratch) {
    w.sweeps(from, to, radius, maxHits, mask, scratch);
    return records(scratch, length(to - from));
}
// Capsule casts 0x2c007d0 / 0x2c00830: the capsule (axis a-b, radius) moved by `move`.
inline std::vector<Hit> capsules(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                                 std::vector<RayHit>& scratch) {
    w.capsuleCasts(a, b, radius, move, maxHits, mask, scratch);
    return records(scratch, length(move));
}

// Crawl casts 0x2c00890 / 0x2c008f0 (0x2bee810 / 0x2bf0df0): the hknpCylinderShape a-b of `radius` (16 vertices,
// convex radius 0.015, built at a as the exe builds it) moved by `move`, the `maxHits` first contacts.
inline std::vector<Hit> cylinders(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                                  std::vector<RayHit>& scratch) {
    const msm2::coll::Cylinder c = msm2::coll::BuildCylinder({0.0f, 0.0f, 0.0f}, {b.x - a.x, b.y - a.y, b.z - a.z}, radius,
                                                             msm2::coll::kCrawlCylinderVertices,
                                                             msm2::coll::kCrawlCylinderConvexRadius);
    std::vector<Vec3> pts;
    for (const Vec3& v : c.vertices) pts.push_back({v.x + a.x, v.y + a.y, v.z + a.z});
    w.convexCasts(pts, c.convexRadius, move, maxHits, mask, scratch);
    return records(scratch, length(move));
}

// One hit (limit 1): the nearest.
inline bool first(std::vector<Hit> hits, Hit& out) {
    if (hits.empty()) return false;
    out = hits[0];
    return true;
}
inline bool ray(World& w, Vec3 from, Vec3 to, uint16_t mask, Hit& out) {
    std::vector<RayHit> s;
    return first(rays(w, from, to, 1, mask, s), out);
}
inline bool rayNow(World& w, Vec3 from, Vec3 to, uint16_t mask, Hit& out) {
    std::vector<RayHit> s;
    return first(raysNow(w, from, to, 1, mask, s), out);
}
inline bool sweep(World& w, Vec3 from, Vec3 to, float radius, uint16_t mask, Hit& out) {
    std::vector<RayHit> s;
    return first(sweeps(w, from, to, radius, 1, mask, s), out);
}
inline bool capsule(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t mask, Hit& out) {
    std::vector<RayHit> s;
    return first(capsules(w, a, b, radius, move, 1, mask, s), out);
}

// The hit collector of every query (IgCollisionQueryHitCollector vf4 0x2bd5f50) over a stream of hits: below
// `maxHits` each hit is added (two hits of one body and shape key keep the nearer; GTA's contacts are one per
// primitive, so none merge); when full, a hit nearer than the early-out replaces the farthest stored one (the first
// of equal fractions, 0x2bd5cf0), and the early-out becomes that one's fraction.
class Collector {
public:
    explicit Collector(uint16_t maxHits) : cap_(maxHits) {}
    void add(const Hit& h) {
        if (hits_.size() < cap_) {
            hits_.push_back(h);
            return;
        }
        if (!(earlyOut_ > h.fraction)) return;
        size_t far = 0;
        for (size_t i = 1; i < hits_.size(); ++i)
            if (hits_[i].fraction > hits_[far].fraction) far = i;
        earlyOut_ = hits_[far].fraction;
        if (hits_[far].fraction > h.fraction) hits_[far] = h;
    }
    const std::vector<Hit>& hits() const { return hits_; }

private:
    uint16_t cap_;
    float earlyOut_ = 1.84467441e19f;  // the collector's reset value (.data 0xaa7f250)
    std::vector<Hit> hits_;
};

// Overlap contacts (World::overlap, every one) on the surfaces `mask` meets, through the collector: the hits of the
// closest-points query.
inline std::vector<Hit> collect(const std::vector<RayHit>& contacts, uint16_t maxHits, uint16_t mask) {
    Collector k(maxHits);
    for (const RayHit& h : contacts)
        if (World::meets(h, mask)) k.add(hit(h, h.dist, h.pos));
    return k.hits();
}

// Overlaps 0x2c00680 / 0x2c006c0: every obstacle within `radius` of `c` (hknp closest points), through the
// collector.
inline std::vector<Hit> overlap(World& w, Vec3 c, float radius, uint16_t maxHits, uint16_t mask,
                                std::vector<RayHit>& scratch) {
    w.overlap(c, radius, scratch);
    return collect(scratch, maxHits, mask);
}

}  // namespace msm2host::coll
