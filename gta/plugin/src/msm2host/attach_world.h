// GTA implementations of port/attach's world interface (port/include/msm2/attach.h):
//   VolumeDatabase  sphere query over the generated volumes (.tsvol) and this frame's vehicle boxes
//   LineTestService segment tests: GTA shape test (map, vehicles, objects; player excluded) + vehicle boxes
// MSM2's registry order is insertion order; ours is .tsvol file order, then vehicles in GTA's pool order.
// MSM2's line tests are asynchronous (issued this frame, read by SelectBest later); GTA's synchronous shape
// test is evaluated at issue time and its result kept for hit().
#pragma once
#include <cstddef>
#include <vector>

#include "msm2/attach.h"
#include "world.h"

namespace msm2host {

static_assert(sizeof(msm2::attach::SwingVolume) == sizeof(tsvol::Record));
static_assert(offsetof(msm2::attach::SwingVolume, half) == offsetof(tsvol::Record, half_extents) &&
              offsetof(msm2::attach::SwingVolume, radius) == offsetof(tsvol::Record, radius) &&
              offsetof(msm2::attach::SwingVolume, anchor) == offsetof(tsvol::Record, anchor) &&
              offsetof(msm2::attach::SwingVolume, flags) == offsetof(tsvol::Record, flags));
static_assert(uint32_t{msm2::attach::kAttachToBottom} == tsvol::kBottomFace &&
              uint32_t{msm2::attach::kZFaceAttachOnly} == tsvol::kZFaceOnly &&
              uint32_t{msm2::attach::kCustomLineAttach} == tsvol::kAnchorMode &&
              uint32_t{msm2::attach::kAttachToInterior} == tsvol::kSixFaces);

class GtaVolumeDatabase final : public msm2::attach::VolumeDatabase {
public:
    explicit GtaVolumeDatabase(GtaWorld& w) : world_(w) {}
    int query(const float center[3], float radius, const msm2::attach::SwingVolume** out, int cap) const override;

private:
    GtaWorld& world_;
    mutable std::vector<const tsvol::Record*> found_;
};

class GtaLineTests final : public msm2::attach::LineTestService {
public:
    explicit GtaLineTests(GtaWorld& w) : world_(w) {}
    uint32_t issue(const float from[3], const float to[3]) override;
    bool hit(uint32_t handle) const override { return results_.at(handle % kRing); }

private:
    static constexpr uint32_t kRing = 4096;
    GtaWorld& world_;
    uint32_t next_ = 1;
    std::vector<bool> results_ = std::vector<bool>(kRing);
};

}  // namespace msm2host
