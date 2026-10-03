// The user-approved standalone driving adaptation: GTA's composed pose on a selected MSM2 model rig.
// Clip selection, time, vehicle attachment and solver inputs belong to the GTA task runtime.
#pragma once
#include <span>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/pose.h"
#include "tse/cache.h"
#include "tse/world.h"

namespace tse {

class DrivingRetargeter {
public:
    DrivingRetargeter(const CacheFile& sourcePed, const msm2::assets::Model& targetModel,
                      const msm2::pose::Rig& targetRig, const std::string& boneMap);
    // Source object matrices in GTA character space (Z up), in peds.tsc bone order. Actor/seat placement
    // enters as parent in MSM2 space (Y up), with the target root at the leg-scaled source root position.
    // Leaves unmapped target local joints at their bind transforms.
    msm2::pose::Pose pose(std::span<const Mat34> source, const msm2::pose::Matrix& parent) const;
    // Source bone index -> target joint index for the native solver adapter, -1 when not mapped.
    int targetJoint(uint32_t sourceBone) const;
    float rootScale() const { return scale_; }
    size_t mappedBones() const { return mapped_; }

private:
    struct Mapping {
        int source = -1, sourceAim = -1, targetAim = -1;
        msm2::Mat4 correction{};
        msm2::Vec3 localAim{};
    };
    const msm2::pose::Rig& rig_;
    msm2::pose::Pose bind_;
    std::vector<Mapping> mapping_;
    std::vector<int16_t> parents_;
    std::vector<int> bySource_;
    std::vector<msm2::Mat4> sourceBind_;
    int rootSource_ = -1, rootTarget_ = -1;
    float scale_ = 1;
    size_t mapped_ = 0;
};

}  // namespace tse
