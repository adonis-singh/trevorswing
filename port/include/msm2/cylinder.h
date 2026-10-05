// hknpCylinderShape as MSM2 builds it for the wall crawl body's cast (crawl casts 0x2c00890 / 0x2c008f0 ->
// 0x2bee810 / 0x2bf0df0 build it with 0x4a6def0(buffer, a, b, radius, 16 vertices, convex radius 0.015)): two rings
// of vertices around the axis a-b, the convex hull of which, grown by the convex radius, is the cast shape. The rings
// are inset by the convex radius, so the shape is a flat-ended cylinder of `radius` from a to b with rounded rims.
// docs/re/abilities/wall-crawl.md "Crawl body".
#pragma once
#include <vector>

#include "msm2/math.h"

namespace msm2::coll {

struct Cylinder {
  std::vector<Vec3> vertices;  // ring at a then ring at b, each from angle 0 (0x4a6d320 +0x40 array)
  float convexRadius;          // +0x20: min(convex radius, half length, radius)
};

// 0x4a6def0 -> 0x4a6d320: the vertices (2 * n, n clamped to 2..64) and the convex radius of the cylinder a-b.
Cylinder BuildCylinder(const Vec3& a, const Vec3& b, float radius, int n, float convexRadius);

// hkMath sin / cos 0x4784e90 / 0x4784c20 (lane 0 of the four-wide versions).
float HkSin(float x);
float HkCos(float x);

// The crawl body's cast shape: 16 vertices, convex radius 0.015 (.rdata 0x532f098) (0x2bf0df0 / 0x2bed220).
constexpr int kCrawlCylinderVertices = 16;
constexpr float kCrawlCylinderConvexRadius = 0.015f;

}  // namespace msm2::coll
