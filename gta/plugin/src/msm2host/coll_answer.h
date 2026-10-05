// The GTA answers to MSM2's collision queries (msm2/coll.h) as native hit records: Phase 1's answers (World's map
// queries, the engine collision through hostRay / hostCapsuleCast / hostOverlap) in the layout the exe's query
// service produces. The standalone's query service (engine/src/msm2/world_queries.cpp) answers the translated
// program with these; engine/tests/world_queries_host_test.cpp compares them with the Phase 1 adapters' answers.
// docs/re/world-queries.md.
//
// GTA's side of each field:
// - fraction: the hit distance over the query length (segment for rays and sweeps, the move for capsule casts), as
//   the Phase 1 adapters compute it; for overlaps the distance to the surface (hknp's closest-points distance).
// - flags: wallprobe.h's rule (map 0x6bf, vehicle 0x43f, water 0x120).
// - body 0: GTA's map and its props are static here (no physics), and MSM2's static world resolves to no entity
//   (every recorded wall corner hit's 0x2bf17e0 entity is 0). A vehicle needs a GTA entity registered as an MSM2
//   collidable (body table 0xc0bdbc8), which does not exist yet: such a hit stops.
// - part -1, local 0, key 0, material 0: GTA surfaces have no MSM2 material (the Phase 1 adapters answer 0).
#pragma once
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "coords.h"
#include "msm2/coll.h"
#include "traversal.h"
#include "wallprobe.h"

namespace msm2host::coll {

using msm2::coll::Hit;

inline Hit hit(const RayHit& h, float fraction, Vec3 pos) {
    if (h.vehicle) throw std::logic_error("collision query hit a GTA vehicle: GTA entities are not MSM2 collidables yet");
    Hit r{};
    r.fraction = fraction;
    r.flags = h.water ? 0x120u : kMapHitFlags;
    r.normal = h.normal;
    r.pos = pos;
    r.part = -1;
    return r;
}

// Nearest hit of the segment (hknp castRay's closest-hit answer). The async ray's position is the contact's.
inline bool ray(World& w, Vec3 from, Vec3 to, Hit& out) {
    RayHit h{};
    if (!w.ray(from, to, h)) return false;
    out = hit(h, h.dist / length(to - from), h.pos);
    return true;
}

// The sync ray (0x2befb30) places its hit at from + (to - from) * fraction itself.
inline bool rayNow(World& w, Vec3 from, Vec3 to, Hit& out) {
    if (!ray(w, from, to, out)) return false;
    const float f = out.fraction;
    out.pos = {(to.x - from.x) * f + from.x, (to.y - from.y) * f + from.y, (to.z - from.z) * f + from.z};
    return true;
}

// Sphere of `radius` swept from `from` to `to`: first contact.
inline bool sweep(World& w, Vec3 from, Vec3 to, float radius, Hit& out) {
    RayHit h{};
    if (!w.sweep(from, to, radius, h)) return false;
    out = hit(h, h.dist / length(to - from), h.pos);
    return true;
}

// Capsule (axis a-b, radius) moved by `move`: first contact.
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

// Every obstacle within `radius` of `c` (hknp closest points), through the collector.
inline std::vector<Hit> overlap(World& w, Vec3 c, float radius, uint16_t maxHits, std::vector<RayHit>& scratch) {
    w.overlap(c, radius, scratch);
    Collector k(maxHits);
    for (const RayHit& h : scratch) k.add(hit(h, h.dist, h.pos));
    return k.hits();
}

}  // namespace msm2host::coll
