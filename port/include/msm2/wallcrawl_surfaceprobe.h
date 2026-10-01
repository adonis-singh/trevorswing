// MSM2 WallCrawlSurfaceProbe (ClassInfo 0xb1f4ab0, 0xe0 bytes): the crawl's bend over an edge. Each frame it takes
// the nearer of WallCornerHunter records 0 and 4 (edges from the ray on the hero's up side first), places two
// points 0.75 m either side of the edge on the two surfaces, and, while the hero is between them, measures how far
// it has turned from the first surface's normal toward the second's; the bend angle (a ramp up and down over the
// crossing, scaled by the angle between the surfaces) is sprung into graph variable 0xa1eeb2b6. The crawl states
// switch it on and off (0xf5c050 / 0xf5c040). RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallcorner.h"

namespace msm2::wallcrawl {

struct SurfaceProbe {
  uint8_t _00[0x10];
  uint64_t actor;     // +0x10
  float timeScale;    // +0x18 component time scale
  uint8_t _1c[9];
  uint8_t flags;      // +0x25 bit 0 enabled, bit 1 suspended
  uint8_t _26[0x2a];
  uint32_t graph;     // +0x50 graph component handle (0x29bd7b0)
  Vec3 a;             // +0x54 point 0.75 m from the edge on the surface the hero leaves
  Vec3 aNormal;       // +0x60 its normal
  Vec3 aDir;          // +0x6c from a toward the previous frame's edge point
  Vec3 b;             // +0x78 point 0.75 m from the edge on the surface ahead
  Vec3 bNormal;       // +0x84 its normal
  Vec3 edge;          // +0x90 edge point (kept for the next frame)
  Vec3 pos;           // +0x9c hero point on the bend
  Vec3 normal;        // +0xa8 normal on the bend
  Vec3 dir;           // +0xb4 direction on the bend
  float vel;          // +0xc0 SpringStep velocity (degrees)
  float target;       // +0xc4 bend angle target (radians)
  float angle;        // +0xc8 bend angle (radians)
  Vec3 pivot;         // +0xcc bend centre (0x30d52c0; kept when the lines do not meet)
  uint8_t concave;    // +0xd8 the record's edge came from the up-side ray
  uint8_t useFirst;   // +0xd9 record 0 (else record 4)
  uint8_t edgeOn;     // +0xda an edge to bend over
  uint8_t on;         // +0xdb switched on by the crawl states
  uint8_t _dc[4];
};
static_assert(offsetof(SurfaceProbe, flags) == 0x25 && offsetof(SurfaceProbe, a) == 0x54 &&
              offsetof(SurfaceProbe, vel) == 0xc0 && offsetof(SurfaceProbe, pivot) == 0xcc &&
              offsetof(SurfaceProbe, on) == 0xdb && sizeof(SurfaceProbe) == 0xe0);

struct SurfaceProbeWorld {
  virtual const wallcorner::Record& Record(int i) = 0;  // 0xf58b20(hunter, i)
  virtual Vec3 HunterUp() = 0;                          // hunter +0x2344, read after the record calls
  virtual const Mat4* ActorTransform() = 0;             // [actor]; null without
  virtual void SetBend(float v) = 0;                    // 0x28cebc0(0x29bd7b0(+0x50), 0xa1eeb2b6, v)
};

// 0x30d52c0(out, p0, d0, p1, d1): where the line p1 + u d1 meets the line p0 + t d0; false (out unwritten) when the
// lines are parallel or skew (1e-4).
bool LineIntersect(Vec3* out, const Vec3& p0, const Vec3& d0, const Vec3& p1, const Vec3& d1);

// One component of the batch update 0xf5bdf0: skipped unless enabled and not suspended; else the record pick
// 0xf5c940, the bend 0xf5c060, then the spring and the graph variable.
void SurfaceProbeFrame(SurfaceProbe& p, float dt, SurfaceProbeWorld& w);

}  // namespace msm2::wallcrawl
