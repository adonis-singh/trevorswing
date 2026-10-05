// The GTA answers to MSM2's collision queries (msm2/coll.h) as native hit records: Phase 1's answers (World's map
// queries, the engine collision through hostRay / hostCapsuleCast / hostOverlap) in the layout the exe's query
// service produces. The standalone's query service (engine/src/msm2/world_queries.cpp) answers the translated
// program with these; engine/tests/world_queries_host_test.cpp compares them with the Phase 1 adapters' answers.
// docs/re/world-queries.md.
//
// GTA's side of each field:
// - fraction: the hit distance over the query length (segment for rays and sweeps, the move for capsule casts); for
//   overlaps the distance to the surface (hknp's closest-points distance).
// - position: the contact's; the sync ray's is from + (to - from) * fraction, as 0x2befb30 computes it.
// - flags: map 0x6bf, vehicle 0x43f, water 0x120 (wallprobe.h).
// - body: 0 for GTA's map and its props, which are static here: MSM2's static world resolves to no entity (every
//   recorded wall corner hit's 0x2bf17e0 entity is 0). A vehicle's body is its GTA handle with generation 1, so
//   its entity id (0x2bf17e0) is (1 << 20) | handle; the standalone has no vehicle collidables yet and stops on one.
// - part -1, local 0, key 0, material 0: GTA surfaces have no MSM2 material.
#pragma once
#include <cstdint>
#include <vector>

#include <cmath>
#include "msm2/coll.h"
#include "msm2/cylinder.h"
#include "traversal.h"

namespace msm2host {

// Hit flags of GTA hits. MSM2 building walls report 0x6bf (bit 7 wall-runnable, bit 9 crawlable; most frequent
// value on walls in the recorded test set), vehicle boxes get 0x43f (neither).
constexpr uint32_t kMapHitFlags = 0x6bf, kVehicleHitFlags = 0x43f;

}  // namespace msm2host

namespace msm2host::coll {

using msm2::coll::Hit;

// |v| as msm2host::length (coords.h) computes it.
inline float length(Vec3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// A vehicle's body: index = GTA handle, generation 1.
inline uint32_t body(const RayHit& h) { return h.vehicle ? (1u << 24 | (uint32_t(h.entity) & 0xffffff)) : 0; }

// CollResult_HitEntityId 0x2bf17e0 of a body: ((generation & 0x7ff) << 20) | (index & 0xfffff), 0 without one.
inline uint32_t entityId(uint32_t body) { return body ? ((body >> 24) & 0x7ff) << 20 | (body & 0xfffff) : 0; }

inline Hit hit(const RayHit& h, float fraction, Vec3 pos) {
    Hit r{};
    r.fraction = fraction;
    r.flags = h.water ? 0x120u : h.vehicle ? kVehicleHitFlags : kMapHitFlags;
    r.body = body(h);
    r.normal = h.normal;
    r.pos = pos;
    r.part = -1;
    return r;
}

// Coll_IssueRay 0x2c006d0: the nearest hit of the segment (hknp castRay's closest hit), at the contact.
inline bool ray(World& w, Vec3 from, Vec3 to, Hit& out) {
    RayHit h{};
    if (!w.ray(from, to, h)) return false;
    out = hit(h, h.dist / length(to - from), h.pos);
    return true;
}

// The sync ray 0x2c00720 (0x2befb30) places its hit at from + (to - from) * fraction itself.
inline bool rayNow(World& w, Vec3 from, Vec3 to, Hit& out) {
    if (!ray(w, from, to, out)) return false;
    const float f = out.fraction;
    out.pos = {(to.x - from.x) * f + from.x, (to.y - from.y) * f + from.y, (to.z - from.z) * f + from.z};
    return true;
}

// The `maxHits` nearest hits of a ray, sweep or capsule cast (World::rays / sweeps / capsuleCasts), as records.
inline std::vector<Hit> records(const std::vector<RayHit>& hits, float length) {
    std::vector<Hit> r;
    for (const RayHit& h : hits) r.push_back(hit(h, h.dist / length, h.pos));
    return r;
}
inline std::vector<Hit> rays(World& w, Vec3 from, Vec3 to, uint16_t maxHits, std::vector<RayHit>& scratch) {
    w.rays(from, to, maxHits, scratch);
    return records(scratch, length(to - from));
}
// The sync ray's positions from the fractions (0x2befb30).
inline std::vector<Hit> raysNow(World& w, Vec3 from, Vec3 to, uint16_t maxHits, std::vector<RayHit>& scratch) {
    std::vector<Hit> r = rays(w, from, to, maxHits, scratch);
    for (Hit& h : r) {
        const float f = h.fraction;
        h.pos = {(to.x - from.x) * f + from.x, (to.y - from.y) * f + from.y, (to.z - from.z) * f + from.z};
    }
    return r;
}
inline std::vector<Hit> sweeps(World& w, Vec3 from, Vec3 to, float radius, uint16_t maxHits,
                               std::vector<RayHit>& scratch) {
    w.sweeps(from, to, radius, maxHits, scratch);
    return records(scratch, length(to - from));
}
inline std::vector<Hit> capsules(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits,
                                 std::vector<RayHit>& scratch) {
    w.capsuleCasts(a, b, radius, move, maxHits, scratch);
    return records(scratch, length(move));
}

// Crawl casts 0x2c00890 / 0x2c008f0 (0x2bee810 / 0x2bf0df0): the hknpCylinderShape a-b of `radius` (16 vertices,
// convex radius 0.015, built at a as the exe builds it) moved by `move`, the `maxHits` first contacts.
inline std::vector<Hit> cylinders(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits,
                                  std::vector<RayHit>& scratch) {
    const msm2::coll::Cylinder c = msm2::coll::BuildCylinder({0.0f, 0.0f, 0.0f}, {b.x - a.x, b.y - a.y, b.z - a.z}, radius,
                                                             msm2::coll::kCrawlCylinderVertices,
                                                             msm2::coll::kCrawlCylinderConvexRadius);
    std::vector<Vec3> pts;
    for (const Vec3& v : c.vertices) pts.push_back({v.x + a.x, v.y + a.y, v.z + a.z});
    w.convexCasts(pts, c.convexRadius, move, maxHits, scratch);
    return records(scratch, length(move));
}

// Sphere sweeps 0x2c00900 / 0x2c00950: a sphere of `radius` from `from` to `to`, first contact.
inline bool sweep(World& w, Vec3 from, Vec3 to, float radius, Hit& out) {
    RayHit h{};
    if (!w.sweep(from, to, radius, h)) return false;
    out = hit(h, h.dist / length(to - from), h.pos);
    return true;
}

// Capsule casts 0x2c007d0 / 0x2c00830: the capsule (axis a-b, radius) moved by `move`, first contact.
inline bool capsule(World& w, Vec3 a, Vec3 b, float radius, Vec3 move, Hit& out) {
    RayHit h{};
    if (!w.capsuleCast(a, b, radius, move, h)) return false;
    out = hit(h, h.dist / length(move), h.pos);
    return true;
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

// Overlap contacts (World::overlap) through the collector: the hits of the closest-points query.
inline std::vector<Hit> collect(const std::vector<RayHit>& contacts, uint16_t maxHits) {
    Collector k(maxHits);
    for (const RayHit& h : contacts) k.add(hit(h, h.dist, h.pos));
    return k.hits();
}

// Overlaps 0x2c00680 / 0x2c006c0: every obstacle within `radius` of `c` (hknp closest points), through the
// collector.
inline std::vector<Hit> overlap(World& w, Vec3 c, float radius, uint16_t maxHits, std::vector<RayHit>& scratch) {
    w.overlap(c, radius, scratch);
    return collect(scratch, maxHits);
}

}  // namespace msm2host::coll
