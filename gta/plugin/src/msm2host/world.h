// GTA implementation of msm2host::World: generated swing volumes (.tsvol, volumes/README.md), vehicle
// bounding boxes as volumes, GTA shape tests for rays, plus analytic ray/box tests against the boxes of vehicles the
// shape test does not see (GTA's dummy traffic has no collision; a box is wrong for rays where the shape test works:
// a flatbed's box is cab-high over the bed).
#pragma once
#include <cstdlib>
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

// Distance (m) from a GTA-space point to a vehicle's model bounding box, 0 inside it.
float vehicleBoxGap(int vehicle, const float* pointGta);

class GtaWorld final : public World {
public:
    // Loads a .tsvol file (Windows path). Aborts through std::runtime_error on a malformed file or a
    // gta_to_msm2 transform that differs from coords.h.
    void load(const std::string& path);
    // Rebuilds vehicle volumes for vehicles within `radius` metres (GTA units) of `centerGta`.
    void beginFrame(Vec3 centerMsm2, float radius, int ignorePed);

    void gather(Vec3 center, float radius, std::vector<Volume>& out) override;
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override;
    // GTA's synchronous probe is a line: the map part ignores the radius; vehicle boxes are grown by it.
    bool sweep(Vec3 a, Vec3 b, float radius, RayHit& hit) override;
    // No GTA query answers these (gta-host: tse::CollisionWorld over collision.tsc in the DLL); nothing calls them yet.
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { std::abort(); }
    void overlap(Vec3, float, std::vector<RayHit>&) override { std::abort(); }
    Mat4 entityTransform(int entity) override;
    void spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) override;

    // Brute-force version of spheres() over every record (check of the grid path).
    size_t spheresBrute(Vec3 c, float r) const;
    size_t staticCount() const { return hdr_ ? hdr_->volume_count : 0; }
    size_t vehicleCount() const { return vehRecs_.size(); }
    const std::vector<int>& vehicles() const { return vehEntities_; }
    // Position in storage order: static records in file order, then this frame's vehicle records.
    size_t storageIndex(const tsvol::Record* r) const {
        return r >= recs_ && r < recs_ + staticCount() ? static_cast<size_t>(r - recs_)
                                                       : staticCount() + static_cast<size_t>(r - vehRecs_.data());
    }
    const std::string& path() const { return path_; }

private:
    bool probe(Vec3 a, Vec3 b, float grow, RayHit& hit);

    std::string path_;
    std::vector<char> file_;
    const tsvol::Header* hdr_ = nullptr;
    const tsvol::Record* recs_ = nullptr;
    const uint32_t* cellStart_ = nullptr;
    const uint32_t* cellItems_ = nullptr;
    std::vector<uint32_t> stamp_;
    float maxRadius_ = 0;  // largest static volume sphere radius
    uint32_t stampNow_ = 0;
    std::vector<tsvol::Record> vehRecs_;
    std::vector<int> vehEntities_;
    std::vector<bool> vehRayBox_;  // rays hit the vehicle's box (the shape test does not see the vehicle)
    int ignorePed_ = 0;
};

}  // namespace msm2host
