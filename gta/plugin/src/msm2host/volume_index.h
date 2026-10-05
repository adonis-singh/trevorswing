// The static part of msm2host::World shared by the GTA plugin (GtaWorld) and the standalone engine (EngineWorld):
// a loaded .tsvol file (volumes/runtime/tsvol.h) with its XZ grid, and the analytic segment test against a volume
// box. No GTA natives.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "coords.h"
#include "tsvol.h"

namespace msm2host {

// Segment a->b against an oriented box record; returns the entry parameter t in (0,1] and the face normal. A
// segment that starts inside the box does not hit it.
bool segmentBox(const tsvol::Record& r, Vec3 a, Vec3 b, float& t, Vec3& n);

class VolumeIndex {
public:
    // Loads a .tsvol file. Throws std::runtime_error on a malformed file or a gta_to_msm2 transform that differs
    // from coords.h.
    void load(const std::string& path);

    // Static records whose XZ disc (center, |(hx, hz)|) intersects the disc (center, radius), in grid order.
    void gather(Vec3 center, float radius, std::vector<const tsvol::Record*>& out);
    // Static records whose bounding sphere touches the sphere (c, r) as MSM2's sphere database tests it (0x3159a10),
    // in file order.
    void spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out);
    size_t spheresBrute(Vec3 c, float r) const;

    size_t count() const { return hdr_ ? hdr_->volume_count : 0; }
    const tsvol::Record* records() const { return recs_; }
    bool contains(const tsvol::Record* r) const { return r >= recs_ && r < recs_ + count(); }
    const std::string& path() const { return path_; }

private:
    std::string path_;
    std::vector<char> file_;
    const tsvol::Header* hdr_ = nullptr;
    const tsvol::Record* recs_ = nullptr;
    const uint32_t* cellStart_ = nullptr;
    const uint32_t* cellItems_ = nullptr;
    std::vector<uint32_t> stamp_;
    float maxRadius_ = 0;  // largest volume sphere radius
    uint32_t stampNow_ = 0;
};

}  // namespace msm2host
