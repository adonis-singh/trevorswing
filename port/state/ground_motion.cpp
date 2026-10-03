#include "msm2/ground_motion.h"

namespace msm2::state {
bool GroundMotionBlocked(bool hasActor, float distance, float height,
                         GroundMotionEnv &e) {
  if (!hasActor)
    return false;
  const float minimum = sf(height) < sf(0) ? 1.5f : height;
  const float range =
      sf(distance) < sf(0) ? FloatFromBits(0x3f333333) : distance;
  const uint64_t synced = e.SyncedAnim();
  const auto *m = e.Mover();
  const auto *hunter = e.Hunter();
  if (!hunter)
    return false;
  sf limit;
  if (synced && !e.OwnsHeight(synced)) {
    const uint32_t query = e.HeightQuery(synced, minimum);
    limit = fmax_sse(fmax_sse(sf(e.HeightResult(synced, query)), sf(0)) +
                         FloatFromBits(0x3f333333),
                     sf(FloatFromBits(0x3dcccccd)));
  } else {
    limit = minimum;
  }
  if (sf(0) >= sf(m->contactTime))
    limit = limit + m->heightAbove;
  return !(limit >= sf(hunter->param[2])) && e.DropEdge(range, float(limit));
}
} // namespace msm2::state

namespace msm2::dropoff {
void RequestDirection(DropoffHunter &d, const Vec3 &direction) {
  d.dirRequestOn = 1;
  d.dirRequest = direction;
}
} // namespace msm2::dropoff
