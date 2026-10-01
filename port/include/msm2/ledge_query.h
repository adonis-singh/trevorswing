// LedgePath segment query (HeroFreeRunTargeting's candidate search): a line from a point along a direction
// (0xfa2970 init, 0xfa3250 line), a LedgePathHunter list entry's path bound to it (0xfa33f0), and the points of
// the path's segments closest to the line inside a box around it (0xfa2a90, per segment 0xfa2d70).
// RE notes: docs/re/abilities/free-run.md, "Segment query".
#pragma once
#include <cstdint>

#include "msm2/ledge.h"

namespace msm2::ledge {

// The path 0xfa33f0 binds: the entry, its LedgePath component (ClassInfo 0xb1f8b70) and the entity transform
// when its type byte is 4.
struct SegPath {
  const Entry* entry = nullptr;   // +0x00
  bool comp = false;              // +0x08 component found
  uint32_t compHandle = 0;        // component +0x1c, its own handle (copied to the candidates)
  uint32_t flags78 = 0;           // component +0x78 (bit 12: skipped)
  const CurveXform* owner = nullptr;  // [[component+0x10]]: the bounds (null: none)
  const CurveXform* x = nullptr;  // +0x10
};

struct SegQuery {
  SegPath path;
  Vec3 origin;        // +0x18
  Vec3 dir;           // +0x24
  Vec3 flatOrigin;    // +0x30 (origin.x, 0, origin.z)
  Vec3 flatDir;       // +0x3c XZ-normalized dir
  Vec3 end;           // +0x48 origin + dir * 250
  Vec3 flatEnd;       // +0x54
  Vec3 perp;          // +0x60 XZ-normalized (flatDir.z, 0, -flatDir.x)
  float alongMax;     // +0x6c
  float alongMin;     // +0x70
  float dyMax;        // +0x74
  float dyMin;        // +0x78
  float lateral;      // +0x7c
  uint8_t flat;       // +0x80 bit 0: segments projected to the XZ plane
};

// A collected point (0x58).
struct SegCandidate {
  Entry e;            // the list entry with the point's curve parameter, refreshed (0xfaa060)
  uint32_t compHandle;  // +0x44 the LedgePath component (0x29bd7b0)
  float lateral;      // +0x48 along perp
  float dy;           // +0x4c
  float along;        // +0x50 along flatDir
  float dist;         // +0x54
};
static_assert(sizeof(SegCandidate) == 0x58);

struct SegLookup : RefLookup {
  // 0x34d2d20 on the entry handle: false when it resolves to no entity (the binding is kept).
  virtual bool bind(uint64_t handle, SegPath* out) = 0;
};

// 0xfa2970: zero line, dir (0, 0, 1), along max and dy max / min 1e30, along min and lateral 0, not flat.
SegQuery InitQuery();
// 0xfa3250.
void SetLine(SegQuery& q, const Vec3& origin, const Vec3& dir);
// 0xfa33f0.
void Bind(SegQuery& q, const Entry& e, SegLookup& world);
// 0xfa2d70: the point of segment i closest to the line (flat: blended with the closest point to the flat line by
// how parallel the segment is to flatDir, 0x99c9a88 / 0x99c9a8c), its segment parameter and the segment length;
// with ahead, whether the point is not behind the origin. Segments shorter than 0.001 give their middle. When
// the 3D closest-point test fails the original returns uninitialised values; this returns point 0, s 0.001.
bool Segment(const SegQuery& q, int32_t i, Vec3* p, float* s, float* len, bool ahead, float g9a88, float g9a8c);
// 0xfa2a90: candidates of the bound path, at most max.
uint32_t Collect(const SegQuery& q, SegCandidate* out, uint32_t max, float g9a88, float g9a8c, RefLookup& world);

}  // namespace msm2::ledge
