// Ground root-motion edge guard 1458ce0 and DropoffHunter direction request
// f0cb30.
#pragma once
#include "msm2/dropoff.h"
#include "msm2/mover.h"

namespace msm2::state {
struct GroundMotionEnv {
  virtual uint64_t SyncedAnim() = 0; // optional SyncedAnimManagerGame b87e080
  virtual const mover::MoverStandard *Mover() = 0;    // c22b320
  virtual const dropoff::DropoffHunter *Hunter() = 0; // b1f0800
  virtual bool OwnsHeight(uint64_t synced) = 0; // 36a1040(synced, actor handle)
  virtual uint32_t HeightQuery(uint64_t synced,
                               float minimum) = 0; // 369ffe0(synced,&minimum,0)
  virtual float HeightResult(uint64_t synced,
                             uint32_t query) = 0; // 36a09c0, result +4
  virtual bool
  DropEdge(float distance,
           float height) = 0; // f0c660(actor,&dist,&height,distance,height)
};
// 1458a50's further calls: the actor position 378800 and the hunter's drop-off
// ahead f0bdd0(hunter, &dist, &height, maxDist, minHeight).
struct GroundMotionTowardEnv : GroundMotionEnv {
  virtual Vec3 ActorPosition() = 0;
  virtual bool DropAhead(float maxDist, float minHeight, float *dist,
                         float *height) = 0;
};
bool GroundMotionBlocked(bool hasActor, float distance, float height,
                         GroundMotionEnv &); // 1458ce0
// 1458a50(actor, &target, &disp, distance, height): the edge guard of a melee
// move toward a target. With a SyncedAnimManagerGame the actor does not own
// (36a1040), the limit is the manager's height (369ffe0 / 36a09c0) + 0.7, at
// least 0.1, and a displacement that does not head toward the target (its XZ
// dot below 1e-4) compares the drop against the mover's +0x5d4 * 0.98 (0.35
// without a mover) instead; the actor's height above ground is added on the
// ground. True when the hunter's drop-off ahead (f0bdd0 within distance, 0.7
// when negative) is deeper than the limit.
bool GroundMotionBlockedToward(bool hasActor, const Vec3 &target,
                               const Vec3 &disp, float distance, float height,
                               GroundMotionTowardEnv &); // 1458a50
} // namespace msm2::state

namespace msm2::dropoff {
void RequestDirection(DropoffHunter &, const Vec3 &); // f0cb30
}
