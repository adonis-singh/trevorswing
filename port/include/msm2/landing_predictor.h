// Trajectory landing predictor (PredictTrajectory 0x1455380, IssueTrajectory 0x1454d00, reset 0x1456130): a
// ballistic arc from the hero position split into 16 segments of `step` seconds, cast against the world
// asynchronously. Each frame the predictor reads last frame's results (segment casts along the arc, plus a sweep
// down and a ray up from every segment midpoint), derives the landing point, normal and time to land, then issues
// the casts for the next frame. HeroStateJump batch A 0x12df410 runs it on processor +0x108; wall run and other
// states call it too. docs/re/landing-predictor.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::predict {

// TrajectoryResult (0x2a8 bytes).
struct TrajectoryResult {
  Vec3 mid[16];       // +0x000 segment midpoints (issue); never cleared
  Vec3 arc[17];       // +0x0c0 arc points at i * step; zeroed after every read, refilled by the issue
  uint32_t seg[16];   // +0x18c casts arc[i] -> arc[i + 1]
  uint32_t down[16];  // +0x1cc sweeps from mid[i] to 1000 m below (world y)
  uint32_t up[16];    // +0x20c rays from mid[i] + 1 m to + 1000 m (world y)
  Vec3 land;          // +0x24c landing point + up * offset; (0, -1000, 0) without a hit
  Vec3 landArc;       // +0x258 landing point on the arc
  Vec3 normal;        // +0x264 landing surface normal, (0, 1, 0) without a hit
  uint32_t key;       // +0x270 hit entity key (0x2bf1720 record: (+0x8 & 0x7ff) << 20 | (+0xc & 0xfffff))
  float f274;         // +0x274 0
  float step;         // +0x278 segment duration, 0.1875
  float floorUp;      // +0x27c highest down-sweep hit along up (-1e30)
  float floorT;       // +0x280 its segment start time (1000)
  float floorGap;     // +0x284 smallest midpoint height above a down-sweep hit (1e30)
  float floorGapT;    // +0x288
  float ceilUp;       // +0x28c lowest up-ray hit along up (1e30)
  float ceilT;        // +0x290
  float ceilGap;      // +0x294 smallest up-ray hit height above the midpoint (1e30)
  float ceilGapT;     // +0x298
  float timeToLand;   // +0x29c (1000)
  float clampTime;    // +0x2a0 time to reach the mover's clamp plane, when in (0, 100) (1000)
  uint8_t hit;        // +0x2a4 a segment cast hit
  uint8_t pad2a5[3];
};
static_assert(offsetof(TrajectoryResult, arc) == 0xc0 && offsetof(TrajectoryResult, seg) == 0x18c &&
              offsetof(TrajectoryResult, down) == 0x1cc && offsetof(TrajectoryResult, up) == 0x20c &&
              offsetof(TrajectoryResult, land) == 0x24c && offsetof(TrajectoryResult, key) == 0x270 &&
              offsetof(TrajectoryResult, step) == 0x278 && offsetof(TrajectoryResult, timeToLand) == 0x29c &&
              offsetof(TrajectoryResult, hit) == 0x2a4 && sizeof(TrajectoryResult) == 0x2a8);

// MoverStandard (component ClassInfo 0xc22b320) fields the predictor reads.
struct MoverClamp {
  float f380;    // +0x380 with +0x45f, falling below it ends the prediction (time 0.02)
  Vec3 point;    // +0x394 clamp plane point (+0x398 height, msm2/zip.h GroundClamp)
  uint8_t f45f;  // +0x45f
  uint8_t active;  // +0x460 clamp plane active
};

// First hit of a finished collision test (hit 0 of the result list).
struct Hit {
  float t;         // +0x00 fraction along the test (0x2bf1a80)
  uint32_t flags;  // +0x04 (0x2bf1880)
  Vec3 normal;     // +0x0c (0x2bf1960)
  Vec3 pos;        // +0x18 (0x2bf1a40)
  uint32_t key;    // entity key as TrajectoryResult::key, 0 without an entity record (0x2bf1720)
};

constexpr uint32_t kNoHandle = 0xffff;
constexpr uint32_t kProfileMid = 0xb;  // collision profile of the midpoint casts

struct PredictEnv {
  virtual const MoverClamp* Clamp() = 0;  // the actor's MoverStandard, null without one
  // Coll_GetResult 0x2beea10(&handle): null when unfinished or without a hit. The port stores kNoHandle in the
  // handle afterwards, as the game does.
  virtual const Hit* Result(uint32_t handle) = 0;
  // 0x2c00720: synchronous ray with the predictor's filter (profile `profile`, the actor excluded).
  virtual const Hit* RayNow(const Vec3& from, const Vec3& to, uint32_t profile) = 0;
  virtual bool CastsAllowed() = 0;  // 0x28a5b60(actor)
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t profile) = 0;  // 0x2c00900
  virtual uint32_t Ray(const Vec3& from, const Vec3& to, uint32_t profile) = 0;                  // 0x2c006d0
};

struct PredictArgs {
  Vec3 pos;
  Vec3 vel;
  float accel;        // acceleration along up (HeroStateJump: -processor +0x3b8)
  float maxTime;      // segments start up to this time
  float radius;       // segment casts are sweeps of this radius when > 0, else rays
  const Vec3* up;     // null: (0, 1, 0)
  float offset;       // landing point offset along up
  uint32_t flags;     // bit 0: segment profile 3 (else 1); bit 1: no steep-hit ray; bit 2: dh from landArc;
                      // bit 4: no issue
};

// 0x1455380 PredictTrajectory(actor, r, pos, vel, accel, maxTime, radius, up, offset, flags): returns r.hit.
bool PredictTrajectory(TrajectoryResult& r, const PredictArgs& a, PredictEnv& env);
// 0x1454d00 IssueTrajectory (same arguments): fills mid/arc and issues the casts.
void IssueTrajectory(TrajectoryResult& r, const PredictArgs& a, PredictEnv& env);
// 0x1456130(r, full).
void ResetTrajectory(TrajectoryResult& r, bool full);

}  // namespace msm2::predict
