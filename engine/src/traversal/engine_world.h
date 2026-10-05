// Engine implementation of msm2host::World (gta/plugin/src/msm2host/traversal.h), the interface the ported MSM2
// traversal queries: generated swing volumes (.tsvol, shared VolumeIndex) and LOS segments against the engine
// collision world, with the include flags and options GtaWorld gives GTA's shape test. No vehicles yet.
#pragma once
#include <string>
#include <vector>

#include "tse/physics.h"
#include "traversal.h"
#include "volume_index.h"

namespace tse {

// msm2host::World's ray (map part), capsule cast and overlap answered by the engine collision world, for EngineWorld
// and the GTA plugin's GtaWorld (the same query in both hosts). `scratch` holds the overlap's contacts between calls.
bool hostRay(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit);
bool hostCapsuleCast(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                     msm2host::RayHit& hit);
void hostOverlap(const CollisionWorld& w, msm2host::Vec3 c, float radius, std::vector<CollisionHit>& scratch,
                 std::vector<msm2host::RayHit>& out);
// The `maxHits` nearest of each (CollisionWorld's hit limit); `scratch` holds the engine hits between calls.
void hostRays(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits,
              std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out);
void hostCapsuleCasts(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                      uint16_t maxHits, std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out);
void hostConvexCasts(const CollisionWorld& w, const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move,
                     uint16_t maxHits, std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out);

class EngineWorld final : public msm2host::World {
public:
    EngineWorld(const CollisionWorld& collision, const std::string& tsvolPath);

    void gather(msm2host::Vec3 center, float radius, std::vector<msm2host::Volume>& out) override;
    bool ray(msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) override;
    // A sphere sweep: the capsule cast with both ends at a, moved to b.
    bool sweep(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::RayHit& hit) override {
        return hostCapsuleCast(collision_, a, a, radius, b - a, hit);
    }
    bool capsuleCast(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move, msm2host::RayHit& hit) override {
        return hostCapsuleCast(collision_, a, b, radius, move, hit);
    }
    void overlap(msm2host::Vec3 c, float radius, std::vector<msm2host::RayHit>& out) override {
        hostOverlap(collision_, c, radius, contacts_, out);
    }
    void rays(msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits, std::vector<msm2host::RayHit>& out) override {
        hostRays(collision_, a, b, maxHits, contacts_, out);
    }
    void sweeps(msm2host::Vec3 a, msm2host::Vec3 b, float radius, uint16_t maxHits,
                std::vector<msm2host::RayHit>& out) override {
        hostCapsuleCasts(collision_, a, a, radius, b - a, maxHits, contacts_, out);
    }
    void capsuleCasts(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move, uint16_t maxHits,
                      std::vector<msm2host::RayHit>& out) override {
        hostCapsuleCasts(collision_, a, b, radius, move, maxHits, contacts_, out);
    }
    void convexCasts(const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move, uint16_t maxHits,
                     std::vector<msm2host::RayHit>& out) override {
        hostConvexCasts(collision_, pts, radius, move, maxHits, contacts_, out);
    }
    msm2host::Mat4 entityTransform(int entity) override;
    void spheres(msm2host::Vec3 c, float r, std::vector<const tsvol::Record*>& out) override;

    // Ray in GTA space with GTA's probe for the host's own queries (ground probes).
    bool rayGta(Vec3 a, Vec3 b, CollisionHit& hit) const;

private:
    const CollisionWorld& collision_;
    msm2host::VolumeIndex volumes_;
    std::vector<const tsvol::Record*> found_;
    std::vector<CollisionHit> contacts_;
};

}  // namespace tse
