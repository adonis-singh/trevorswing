#include "msm2/havok_tagfile.h"

#include <cstdio>
#include <cstdlib>

namespace msm2::havok {

// Primary vtables (RVA) of the Havok classes MSM2's suit tagfiles hold, from the RTTI complete object locators.
uint64_t VtableRva(std::string_view type) {
  static constexpr std::pair<std::string_view, uint64_t> kTable[] = {
      {"hclAntiPinchConstraintSet", 0x8aa2d18},
      {"hclBendLinkConstraintSetMx", 0x8aa4c98},
      {"hclBendStiffnessConstraintSetMx", 0x8a9f910},
      {"hclBonePlanesConstraintSet", 0x8aa0878},
      {"hclBoneSpaceSkinPNOperator", 0x8a9e5c0},
      {"hclBufferDefinition", 0x8aa1270},
      {"hclCapsuleShape", 0x8aa5700},
      {"hclClothContainer", 0x8a8c848},
      {"hclClothData", 0x8aa8488},
      {"hclClothState", 0x8aabb20},
      {"hclCollidable", 0x8aa9718},
      {"hclCompressibleLinkConstraintSetMx", 0x8aa34a8},
      {"hclConvexGeometryShape", 0x8aa61d0},
      {"hclLocalRangeConstraintSet", 0x8aa7298},
      {"hclMeshBoneDeformOperator", 0x8aa89e0},
      {"hclMoveParticlesOperator", 0x8aac740},
      {"hclObjectSpaceSkinPNOperator", 0x8aa2f78},
      {"hclPlaneShape", 0x8aa7af8},
      {"hclScratchBufferDefinition", 0x8aae3e0},
      {"hclSimClothData", 0x8a9aee8},
      {"hclSimClothPose", 0x8a9a930},
      {"hclSimpleMeshBoneDeformOperator", 0x8aa9e90},
      {"hclSimulateOperator", 0x8a9b0a0},
      {"hclStandardLinkConstraintSetMx", 0x8aaac20},
      {"hclStateDependencyGraph", 0x8aa6880},
      {"hclStretchLinkConstraintSetMx", 0x8a9c258},
      {"hclTaperedCapsuleShape", 0x8aa9000},
      {"hclTransformSetDefinition", 0x8aa31b8},
      {"hclVolumeConstraint", 0x8a9ef90},
      {"hclVolumeConstraintMx", 0x8aa0ee8},
      {"hknpBoxShape", 0x8be19b0},
      {"hknpCapsuleShape", 0x8be17c0},
      {"hknpConvexShape", 0x8be1700},
      {"hknpLimitedHingeConstraintData", 0x8bd9bd8},
      {"hknpPhysicsSceneData", 0x8bded80},
      {"hknpPhysicsSystemData", 0x5d45970},
      {"hknpRagdollConstraintData", 0x8be0178},
      {"hknpRefDragProperties", 0x8bd2988},
      {"hknpShapeMassProperties", 0x8bd8120},
  };
  for (const auto& [name, rva] : kTable)
    if (name == type) return rva;
  std::fprintf(stderr, "havok: no vtable for %.*s\n", int(type.size()), type.data());
  std::abort();
}

}  // namespace msm2::havok
