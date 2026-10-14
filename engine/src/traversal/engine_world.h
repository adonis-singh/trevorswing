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

// MSM2's surface of a GTA primitive: its triangle flags (hit +0x04), PhysicsAVMaterials index (+0x3a, +0x3c) and
// material key (+0x30), by GTA material type, whether an entity (a prop) owns it and the primitive's type flags (a
// MapRiver primitive is water).
struct Msm2Surface {
    uint16_t flags;
    int16_t material;
    uint64_t key;
};
Msm2Surface msm2Surface(const CollisionWorld& w, uint32_t gtaMaterial, bool entity, uint32_t typeFlags);
Msm2Surface msm2Surface(const CollisionWorld& w, const char* gtaMaterial, bool entity, uint32_t typeFlags);

// msm2host::World's ray (map part), capsule cast and overlap answered by the engine collision world, for EngineWorld
// and the GTA plugin's GtaWorld (the same query in both hosts). `scratch` holds the overlap's contacts between calls.
bool hostRay(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit, bool stairs = false);
bool hostCapsuleCast(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                     msm2host::RayHit& hit, bool stairs = false);
void hostOverlap(const CollisionWorld& w, msm2host::Vec3 c, float radius, std::vector<CollisionHit>& scratch,
                 std::vector<msm2host::RayHit>& out, bool stairs = false);
// The `maxHits` nearest of each (CollisionWorld's hit limit) among the primitives whose MSM2 flags meet `mask` (0: all);
// `scratch` holds the engine hits between calls.
void hostRays(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits, uint16_t mask,
              std::vector<CollisionHit>& scratch, std::vector<msm2host::RayHit>& out, bool stairs = false);
void hostCapsuleCasts(const CollisionWorld& w, msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move,
                      uint16_t maxHits, uint16_t mask, std::vector<CollisionHit>& scratch,
                      std::vector<msm2host::RayHit>& out, bool stairs = false);
void hostConvexCasts(const CollisionWorld& w, const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move,
                     uint16_t maxHits, uint16_t mask, std::vector<CollisionHit>& scratch,
                     std::vector<msm2host::RayHit>& out, bool stairs = false);

class EngineWorld final : public msm2host::World {
public:
    EngineWorld(const CollisionWorld& collision, const std::string& tsvolPath);

    void gather(msm2host::Vec3 center, float radius, std::vector<msm2host::Volume>& out) override;
    bool ray(msm2host::Vec3 a, msm2host::Vec3 b, msm2host::RayHit& hit) override;
    // A sphere sweep: the capsule cast with both ends at a, moved to b.
    bool sweep(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::RayHit& hit) override {
        return hostCapsuleCast(collision_, a, a, radius, b - a, hit, stairs);
    }
    bool capsuleCast(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move, msm2host::RayHit& hit) override {
        return hostCapsuleCast(collision_, a, b, radius, move, hit, stairs);
    }
    void overlap(msm2host::Vec3 c, float radius, std::vector<msm2host::RayHit>& out) override {
        hostOverlap(collision_, c, radius, contacts_, out, stairs);
    }
    void rays(msm2host::Vec3 a, msm2host::Vec3 b, uint16_t maxHits, uint16_t mask,
              std::vector<msm2host::RayHit>& out) override {
        hostRays(collision_, a, b, maxHits, mask, contacts_, out, stairs);
    }
    void sweeps(msm2host::Vec3 a, msm2host::Vec3 b, float radius, uint16_t maxHits, uint16_t mask,
                std::vector<msm2host::RayHit>& out) override {
        hostCapsuleCasts(collision_, a, a, radius, b - a, maxHits, mask, contacts_, out, stairs);
    }
    void capsuleCasts(msm2host::Vec3 a, msm2host::Vec3 b, float radius, msm2host::Vec3 move, uint16_t maxHits,
                      uint16_t mask, std::vector<msm2host::RayHit>& out) override {
        hostCapsuleCasts(collision_, a, b, radius, move, maxHits, mask, contacts_, out, stairs);
    }
    void convexCasts(const std::vector<msm2host::Vec3>& pts, float radius, msm2host::Vec3 move, uint16_t maxHits,
                     uint16_t mask, std::vector<msm2host::RayHit>& out) override {
        hostConvexCasts(collision_, pts, radius, move, maxHits, mask, contacts_, out, stairs);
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
