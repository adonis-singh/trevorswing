#include "msm2/havok_tagfile.h"

#include <cstring>

namespace msm2::havok {
namespace {

struct Finish {
  std::string_view type;
  uint32_t rva, offset, value, bytes;
};
// MSM2's hkReflect::Type post-load callbacks in each cloth type's .data record (0x1000000 flag), disassembled.
// The shape kind, operator/constraint kind and cloth-data state are ignored fields in TAG0.
constexpr Finish kFinish[] = {
    {"hclAntiPinchConstraintSet", 0x4535e10, 0x24, 19, 4},
    {"hclBendLinkConstraintSetMx", 0x4528590, 0x24, 14, 4},
    {"hclBendStiffnessConstraintSetMx", 0x452e4c0, 0x24, 16, 4},
    {"hclBonePlanesConstraintSet", 0x45334e0, 0x24, 10, 4},
    {"hclBoneSpaceSkinPNOperator", 0x4536230, 0x24, 19, 4},
    {"hclCapsuleShape", 0x4527260, 0x18, 2, 4},
    {"hclClothData", 0x452ef50, 0x90, 0, 1},
    {"hclCompressibleLinkConstraintSetMx", 0x45372e0, 0x24, 21, 4},
    {"hclConstraintSet", 0x45319a0, 0x24, 0, 4},
    {"hclConvexGeometryShape", 0x4528690, 0x18, 9, 4},
    {"hclLocalRangeConstraintSet", 0x4528700, 0x24, 5, 4},
    {"hclMeshBoneDeformOperator", 0x4537420, 0x24, 16, 4},
    {"hclMoveParticlesOperator", 0x452d890, 0x24, 11, 4},
    {"hclObjectSpaceSkinPNOperator", 0x45276b0, 0x24, 23, 4},
    {"hclOperator", 0x452bf90, 0x24, 0, 4},
    {"hclPlaneShape", 0x452e7c0, 0x18, 1, 4},
    {"hclSimpleMeshBoneDeformOperator", 0x4528650, 0x24, 17, 4},
    {"hclSimulateOperator", 0x452bba0, 0x24, 1, 4},
    {"hclStandardLinkConstraintSetMx", 0x4530d80, 0x24, 13, 4},
    {"hclStretchLinkConstraintSetMx", 0x4536a30, 0x24, 15, 4},
    {"hclTaperedCapsuleShape", 0x4530ce0, 0x18, 3, 4},
    {"hclVolumeConstraint", 0x452c4d0, 0x24, 6, 4},
    {"hclVolumeConstraintMx", 0x452e530, 0x24, 17, 4},
};

const Finish* find(std::string_view type) {
  for (const Finish& f : kFinish)
    if (f.type == type) return &f;
  return nullptr;
}

}  // namespace

uint64_t ClothFinishRva(std::string_view type) {
  const Finish* f = find(type);
  return f ? f->rva : 0;
}

void ClothFinishLoaded(std::string_view type, void* object) {
  if (const Finish* f = find(type))
    std::memcpy(static_cast<uint8_t*>(object) + f->offset, &f->value, f->bytes);
}

}  // namespace msm2::havok
