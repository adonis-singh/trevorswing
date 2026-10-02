// The player ped (peds.tsc + its component drawables in drawables.tsc) and CPU skinning into world-space meshes.
// Bone transforms follow CodeWalker's Bone.UpdateAnimTransform/UpdateSkinTransform: world = parent * T * R * S,
// skin = world * bindInv; a vertex is the weighted sum of its (up to) four bones' skin transforms.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "tse/cache.h"
#include "tse/frame_layout.h"
#include "tse/world.h"

namespace tse {

struct BoneLocal {
    float rot[4];  // xyzw, parent-relative
    Vec3 trans, scale;
};

// One geometry of the ped, posed: vertices in world space, indices local to the mesh, drawables.tsc material.
struct SkinnedMesh {
    uint32_t material;
    std::vector<fmt::Vertex> verts;
    std::vector<uint16_t> idx;
};

class PedModel {
public:
    PedModel(const Cache& cache, const std::string& pedsPath);
    const fmt::PedHeader& header() const { return hdr_; }
    std::span<const fmt::PedBone> bones() const { return bones_; }
    std::span<const fmt::PedComponent> components() const { return comps_; }
    std::vector<BoneLocal> restPose() const;
    int boneByTag(uint32_t tag) const;  // -1 if absent
    // Model-to-world transform of every bone for a parent-relative pose.
    std::vector<Mat34> boneWorld(const std::vector<BoneLocal>& local, const Mat34& toWorld) const;
    FrameLayout frameLayout() const;  // pedFrameLayout of its peds.tsc
    // High LOD of every component, posed (one SkinnedMesh per geometry).
    void skin(const std::vector<Mat34>& world, std::vector<SkinnedMesh>& out) const;
private:
    const Cache& cache_;
    CacheFile file_;
    fmt::PedHeader hdr_;
    std::span<const fmt::PedBone> bones_;
    std::span<const fmt::PedComponent> comps_;
    std::span<const fmt::SkinVertex> skin_;
    std::vector<int16_t> byTag_;  // bone tag (u16) -> index, -1
};

// The frame layout GTA's creature gives the ped of peds.tsc (the layout the motion-tree compose job poses).
FrameLayout pedFrameLayout(const CacheFile& peds);

}  // namespace tse
