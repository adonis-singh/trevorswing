// Hero::SwingCollider (MSM2 HeroStateSwingLocal +0x140): asynchronous world probes of the swing state.
// Issue (0x14686c0, from HeroStateSwingLocal::Update) starts the wall plant rays, the swing line test and
// the look-ahead sweeps; the results are read on later frames (0x14684c0 from UpdateMotion, 0x1468470
// line check, 0x1467aa0 wall normal). RE notes: docs/re/attach-points.md "SwingCollider".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::attach {

struct SwingCollider {
  uint32_t wallHandle[9];     // +0x00 wall plant rays, index 3*side + height
  uint32_t aheadHandle[7];    // +0x24 look-ahead sweeps, +16 deg .. -16 deg
  uint32_t sideHandleA[4];    // +0x40 side sweeps toward +side at 2, 4, 6, 8 m ahead
  uint32_t sideHandleB[4];    // +0x50 side sweeps toward -side
  uint32_t lineHandle;        // +0x60 swing line test
  uint32_t _pad64;
  const void* _owner;         // +0x68 HeroStateSwingLocal, unused by the port
  Vec3 lineFrom;              // +0x70 hero position + (0, 2, 0)
  Vec3 lineTo;                // +0x7c world attach point
  Vec3 lineHit;               // +0x88
  float lineFraction;         // +0x94 -1 while the line test is pending, 1 when clear
  float lineBlockedTime;      // +0x98
  float aheadDist[7];         // +0x9c horizontal distance to the hit, 40 when clear
  Vec3 aheadHit[7];           // +0xb8
  Vec3 aheadNormal[7];        // +0x10c
  float sideDistA[4];         // +0x160
  float sideDistB[4];         // +0x170
  Vec3 sideHitA[4];           // +0x180
  Vec3 sideHitB[4];           // +0x1b0
  Vec3 sideNormalA[4];        // +0x1e0
  Vec3 sideNormalB[4];        // +0x210
  Vec3 side;                  // +0x240 (vel.z, 0, -vel.x) normalized
  float stuckTime;            // +0x24c
  uint8_t wallPending;        // +0x250 wall plant rays issued, not yet read
  uint8_t _pad251[7];
};
static_assert(offsetof(SwingCollider, lineHandle) == 0x60);
static_assert(offsetof(SwingCollider, lineFrom) == 0x70);
static_assert(offsetof(SwingCollider, aheadDist) == 0x9c);
static_assert(offsetof(SwingCollider, sideDistA) == 0x160);
static_assert(offsetof(SwingCollider, sideNormalB) == 0x210);
static_assert(offsetof(SwingCollider, stuckTime) == 0x24c);
static_assert(sizeof(SwingCollider) == 0x258);

// Asynchronous world collision (MSM2 0x9f57530 manager). Rays and sweeps ignore the hero (filter mode 5,
// the hero's physics body and actor excluded, params byte +0x14 bit 0 cleared). Handles are consumed by
// result(), which sets them to kNoCollision like MSM2 0x2beea10.
struct CollisionQueries {
  struct Hit {
    float fraction;  // [0x2bf1a80(result, 0)] along from -> to
    Vec3 pos;        // [0x2bf1a40(result, 0)]
    Vec3 normal;     // [0x2bf1960(result, 0)]
  };
  virtual uint32_t issue_ray(const Vec3& from, const Vec3& to) = 0;                   // [0x2c006d0]
  virtual uint32_t issue_sweep(const Vec3& from, const Vec3& to, float radius) = 0;   // [0x2c00900]
  virtual bool ready(uint32_t handle) = 0;                                           // [0x2beead0]
  // False when the test found nothing (or is not finished). Sets `handle` to kNoCollision.
  virtual bool result(uint32_t& handle, Hit* hit) = 0;                               // [0x2beea10]
  virtual ~CollisionQueries() = default;
};
constexpr uint32_t kNoCollision = 0xffff;

// Swing state values the collider reads (HeroStateSwingLocal fields and engine queries).
struct ColliderInput {
  Vec3 heroPos;       // actor world matrix translation
  Vec3 vel;           // swing velocity, state +0x598
  float ownerX, ownerZ;  // state +0x404, +0x40c: origin of the horizontal hit distances
  Vec3 attach;        // Swing_WorldAttachB 0x1339540
  bool wallPlant;     // hero component 0xc22b320 +0x1a8
  Vec3 moverVel;      // hero component 0xc22b320 virtual 0x80
  float timeInState;  // State_TimeInState(state)
};

// 0x14686c0: IssueWallPlantTests 0x1467270, IssueSwingLineTest (inline), IssueLookAheadTests 0x1466cd0.
void collider_issue(SwingCollider& c, const ColliderInput& in, CollisionQueries& q);
// 0x14684c0 SwingCollider_Update: stuck timer, line result 0x14678c0, sweep results 0x1467590.
void collider_update(SwingCollider& c, float dt, const ColliderInput& in, CollisionQueries& q);
// 0x1468470: line result with dt = (float)simulation dt global; true when stuck > 0.05 or blocked > 0.1.
bool collider_line_broken(SwingCollider& c, float dt, CollisionQueries& q);
// 0x1467aa0 (via 0x1466b70): wall normal from the 9 wall plant hits; false if not pending or any ray missed.
bool collider_wall_hit(SwingCollider& c, CollisionQueries& q, Vec3* normal);

}  // namespace msm2::attach
