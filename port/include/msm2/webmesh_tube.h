// The web line's tube: MSM2's spline tube builder 0x2b1c760 (bounds 0x2b1fdd0, spline fit 0x310be30, ring count
// 0x2b1f340) and its job 0x2b17040 -> 0x2b1f420, which writes the tube into a GPU buffer in MSM2's packed vertex
// format. The rope render update 0xaaca50 calls it every frame with the rope points. Notes: docs/re/webline-render.md.
#pragma once
#include <cstdint>
#include <array>
#include <span>
#include <vector>

#include "msm2/math.h"

namespace msm2 {
//3079ae0: scalar VCVTPS2PH with explicit round-to-nearest-even, independent of caller rounding mode.
uint16_t ToHalf(float);

// 0x2b1c760's descriptor (aaca50 fills it): points, count, radius (+0xc), four vertex scales (+0x10, as halves
// per vertex), u tiling (+0x20: > 0 metres per u, else u = t), second tiling (+0x24, -1 for ropes), sides (+0x28),
// spline mode (+0x2c: 2 linear, 3 Catmull-Rom).
struct SplineTubeDesc {
  const Vec3* points;
  uint32_t count;
  float radius;
  float scale[4];
  float tile;
  float tile2;
  uint32_t sides;
  uint8_t mode;
};

// 0x2b1f420's output, one vertex per (ring, side) with side = 0..sides (the seam vertex repeats side 0).
// Vertex (16 bytes): i16 x, y, z (position = center + v * scale); u16 tangent y (10 bits) | 0x4000; u32 normal x | y
// << 10 | tangent x << 20 | tangent z sign << 30 | normal z sign << 31 (10-bit hemisphere code xy / sqrt(4|z| + 4)
// + 0.5); i16 u, v (u * uvScale[0]).
struct SplineTube {
  Vec3 center, extent;
  float scale;
  uint32_t cacheKey;  // native2b1c805..2b1c86a, mesh+38; ready mesh skips a matching key
  float uvScale[2];
  uint16_t uvBits;  // 0x2b1f420 return: U nibble | second U nibble << 4 (third input is zero)
  uint32_t rings, sides;
  std::vector<uint8_t> verts;
  Vec3 previousCenter{};
  std::vector<uint8_t> previousVerts;  // 0x2b5b540: duplicated four-i16 position, one16B record/current vertex
  std::vector<uint16_t> color;  // four halves per vertex (desc scale)
  std::vector<int16_t> uv1;     // u, v per vertex (uv1 * uvScale[1])
  std::vector<uint16_t> idx;    // triangle list
};

// count >= 2. rings = 0 when 0x2b1f340 gives a single ring (the original draws nothing).
// The previous model instance's retained control points/+0x34 scale and matrix translation.
// 0x2b1c760 fits them using the CURRENT descriptor mode; vertex counts may differ.
struct SplineTubeHistory {
  const Vec3* points;
  uint32_t count;
  Vec3 center;
  float scale;
};
SplineTube BuildSplineTube(const SplineTubeDesc& d, const SplineTubeHistory* previous = nullptr);
uint32_t SplineTubeCacheKey(const SplineTubeDesc& d);

// 0xaaca50's core tube of a rope: points rope +0x2c (count +0x83c, at most 128 kept), radius +0x864 (HeroRopeConfig
// InnerRadius), u tiling +0x870 (TileDistance), Catmull-Rom unless +0x840 is set, sides 6, scales 1, tile2 -1. Built
// only with count >= 2 and finite first and last points; rings = 0 otherwise.
SplineTube BuildRopeTube(const Vec3* points, uint32_t count, float innerRadius, float tileDistance, bool linear,
                         const SplineTubeHistory* previous = nullptr);

// The rope's knot block (rope +0x878..+0x8bf; aaca50 hangs it on the tube's spline mesh +0x98 when the knot models
// are loaded): flags, RopeKnotData (MinInterval .. EndOffset), the knot list's model count, cumulative weights and
// (ScaleXY, ScaleZ) per model (RopeKnotListConfig).
struct RopeKnots {
  uint32_t flags;  // bit 1: random mirror, bit 2: random roll (else pi)
  float minInterval, maxInterval, minScaleXY, maxScaleXY, minScaleZ, maxScaleZ, fadeDistance, startOffset, endOffset;
  uint32_t models;
  const float* weights;  // models entries; null: the models in turn
  const float* scales;   // two per model; null: 1
};
struct RopeKnot {
  uint32_t model;
  Mat4 transform;  // rows: model x, y (ring plane), z along the rope, then position
  uint16_t dither; // native GenerateSplineKnots template +9a, retained RNG remainder65535
};
struct RopeKnotView {
  std::span<const std::array<float,4>> modelSpheres; // installed Model +e0, in knot-model order
  std::array<std::array<float,4>,6> planes;         // actual native view +2e0
};
// 0x2c6e280: sphere against six planes, including native operation order and unordered rejection.
bool SplineSphereInFrustum(const std::array<std::array<float,4>,6>& planes,const Vec3& centre,float radius);

// 0x2b4a4c0 (GenerateSplineKnots) on BuildRopeTube's spline, for a rope whose tube was built: knots every
// [minInterval, maxInterval] metres of arc between the offsets, kept within fadeDistance of eye. The original also
// drops knots outside the view frustum (0x2c6e280 on the model's bounding sphere), when view is supplied. seed: the
// original's is the tube model instance's address % 65535.
std::vector<RopeKnot> BuildRopeKnots(const Vec3* points, uint32_t count, bool linear, const RopeKnots& k, uint32_t seed,
                                     const Vec3& eye,const RopeKnotView* view=nullptr);

}  // namespace msm2
