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

bool GroundMotionBlockedToward(bool hasActor, const Vec3 &target,
                               const Vec3 &disp, float distance, float height,
                               GroundMotionTowardEnv &e) {
  if (!hasActor)
    return false;
  const sf zero = 0.0f;
  const sf minimum = sf(height) < zero ? sf(1.5f) : sf(height);
  const sf range = sf(distance) < zero ? sf(FloatFromBits(0x3f333333))
                                       : sf(distance);
  const uint64_t synced = e.SyncedAnim();
  const auto *m = e.Mover();
  const auto *hunter = e.Hunter();
  if (!hunter)
    return false;
  bool away = false;
  sf limit;
  if (synced && !e.OwnsHeight(synced)) {
    const uint32_t query = e.HeightQuery(synced, float(minimum));
    limit = fmax_sse(fmax_sse(sf(e.HeightResult(synced, query)), zero) +
                         sf(FloatFromBits(0x3f333333)),
                     sf(FloatFromBits(0x3dcccccd)));
    const Vec3 p = e.ActorPosition();
    const sf dz = sf(target.z) - sf(p.z), dx = sf(target.x) - sf(p.x);
    away = !(dz * sf(disp.z) + dx * sf(disp.x) >= sf(0.0001f));
  } else {
    limit = minimum;
  }
  sf above = 0.0f;
  if (zero >= sf(m->contactTime)) {
    above = m->heightAbove;
    limit = limit + above;
  }
  if (limit >= sf(hunter->param[2]))
    return false;
  float dist, drop;
  if (!e.DropAhead(float(range), 0.0f, &dist, &drop))
    return false;
  if (!away)
    return sf(drop) > limit;
  // MSM2 tests &mover->stepA for null (0.35 then); a null mover already faulted
  // on contactTime above.
  return sf(drop) > sf(m->stepA) * sf(0.98f) + above;
}
} // namespace msm2::state

namespace msm2::dropoff {
void RequestDirection(DropoffHunter &d, const Vec3 &direction) {
  d.dirRequestOn = 1;
  d.dirRequest = direction;
}
} // namespace msm2::dropoff
