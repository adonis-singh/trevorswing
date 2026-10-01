// MSM2 MoveProcessorGroundWallCrawl (0x780 bytes, ClassInfo 0xb6a8850, vtable 0x5484538): the hero's ground
// mover processor while crawling. It derives from MoveProcessorGroundStandard and adds the crawl surface:
// every frame vf13 issues 24 groups of three rays around the hero (IssueProbes 0x152db90) and vf11 averages
// the normals of last frame's hits into the mover's surface normal (0x152e1b0), or takes the normal from the
// crawl cylinder's curve (0x152e590). RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallcrawl {

// One probe position: three ray handles (center -> p, p -> q, q -> r) and p.
struct ProbeSlot {
  uint32_t h[3];  // +0x00
  Vec3 p;         // +0x0c
};
static_assert(sizeof(ProbeSlot) == 0x18);

struct ProbeHit {
  Vec3 pos;       // +0x00 hit position
  Vec3 normal;    // +0x0c
  Vec3 p;         // +0x18 the slot's p
  uint8_t valid;  // +0x24 hit flag bit 9 and within the max angle of `up`
  uint8_t pad25[3];
};
static_assert(sizeof(ProbeHit) == 0x28);

// MoveProcessorGroundWallCrawl from +0x150 (the part before is MoveProcessorGroundStandard).
struct SurfaceProc {
  ProbeSlot slots[24];  // +0x150 row-major, 3 rows (0.4, 0, -0.4 along the side) of 8
  ProbeHit hits[24];    // +0x390
  uint32_t cylinder;    // +0x750 crawl cylinder entity handle (0 = none)
  Vec3 center;          // +0x754 processor position + 0.5 up
  Vec3 up;              // +0x760 mover +0x60c at the issue
  Vec3 fwd;             // +0x76c HeroMoverManager +0xea0 at the issue
  uint8_t off;          // +0x778 no surface update
  uint8_t flip;         // +0x779 negate the cylinder normal
  uint8_t pad77a[6];
};
static_assert(sizeof(SurfaceProc) == 0x780 - 0x150);

struct RayHit {
  Vec3 pos;        // CollResult_HitPosition 0x2bf1a40
  Vec3 normal;     // 0x2bf1960
  uint32_t flags;  // CollResult_HitFlags 0x2bf1880
};

struct SurfaceWorld {
  // MoverBase of the processor (0x3522da0): +0x150 active, +0x154 flags (bit 2: no probes), +0x2ac position,
  // +0x60c reference up; the result goes to +0x600.
  virtual bool MoverActive() = 0;
  virtual uint32_t MoverFlags() = 0;
  virtual Vec3 MoverPos() = 0;
  virtual Vec3 MoverUp() = 0;
  virtual Vec3 MoverNormal() = 0;
  virtual void SetMoverNormal(const Vec3& n) = 0;
  // Ray request 0x2bcdee0(req, 0x10), exclusions 0x2bd6cd0(PhysicsComponent +0x3bc) and 0x2bd6bc0(actor),
  // flag bit 0 of +0x14 cleared; RayEnd is 0x2bd6b90.
  virtual void RayBegin() = 0;
  // Coll_IssueRay 0x2c006d0([0x9f57530], &h, &req, from, to, 0, 1, name): the result handle.
  virtual uint32_t Ray(const Vec3& from, const Vec3& to) = 0;
  virtual void RayEnd() = 0;
  // Coll_GetResult 0x2beea10: null while pending or without a hit.
  virtual const RayHit* Result(uint32_t handle) = 0;
  virtual Vec3 MoverForward() = 0;   // HeroMoverManager +0xea0 (0x10bace0)
  virtual Vec3 ActorPosition() = 0;  // Driver_ActorPosition 0x29ba760
  virtual float MaxAngleDeg() = 0;   // 0xf58ba0: WallCornerHunter +0x2350, 40 without the component
  // Crawl cylinder: 0x28a8970(&handle) entity with type byte +0x5f == 4, else null.
  virtual const void* Cylinder(uint32_t handle) = 0;
  // 0x29e7250(shape, &out, &p, &t, 0, 8) with t = 0 in: closest point, its parameter in *t.
  virtual Vec3 CurveClosest(const void* c, const Vec3& p, float* t) = 0;
  virtual float CurveAdvance(const void* c, float t, float dist) = 0;  // 0x3108c00(shape+0x80, t, dist, 0, 0)
  virtual Vec3 CurvePoint(const void* c, float t) = 0;                 // 0x310f440(shape+0x80, &out, t)
  virtual Mat4 CurveMatrix(const void* c) = 0;                         // shape +0x00
};

// vf0 0x152d710 after MoveProcessorGroundStandard vf0: flags, cylinder and hits cleared.
void SurfaceReset(SurfaceProc& p);
// IssueProbes 0x152db90 (vf13 0x152d750 after the parent's vf13). pos: processor +0x50.
void SurfaceIssue(SurfaceProc& p, const Vec3& pos, SurfaceWorld& w);
// 0x152e1b0 (vf11 0x152d770 after the parent's vf11): hits from last frame's rays, mean normal of the valid
// ones (normalised) into mover +0x600 when a component moved by more than 0.01.
void SurfaceCollect(SurfaceProc& p, SurfaceWorld& w);
// 0x152e590: on a crawl cylinder, mover +0x600 = the direction from the curve to the mover, perpendicular to
// the weighted mean tangent over +-0.35/0.66/1/2 m. False without a cylinder.
bool SurfaceCylinder(SurfaceProc& p, SurfaceWorld& w);

}  // namespace msm2::wallcrawl
