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
bool GroundMotionBlocked(bool hasActor, float distance, float height,
                         GroundMotionEnv &); // 1458ce0
} // namespace msm2::state

namespace msm2::dropoff {
void RequestDirection(DropoffHunter &, const Vec3 &); // f0cb30
}
