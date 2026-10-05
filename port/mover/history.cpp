#include "msm2/mover_history.h"

namespace msm2::mover {

void Push(History& h, const Vec3& actor, bool moving, const Vec3& displacement, const Vec3& contact,
          const Vec3& platform, float dt) {
  h.Head = int32_t((uint32_t(h.Head) + 1u) % uint32_t(History::kCapacity));
  if (h.Last <= h.Head) h.Last = h.Head;
  HistoryEntry& e = h.Entries[h.Head];
  if (moving) {
    e.Delta = displacement - contact;
    e.DeltaOffPlatform = {float(sf(displacement.x) - contact.x - platform.x),
                          float(sf(displacement.y) - contact.y - platform.y),
                          float(sf(displacement.z) - contact.z - platform.z)};
  } else {
    e.Delta = e.DeltaOffPlatform = {0.0f, 0.0f, 0.0f};
  }
  e.Dt = dt;
  e.Position = actor;
  e.Direction = Norm(e.Delta);
}

Vec3 AverageVelocity(const History& h, float window, bool offPlatform) {
  int n = h.Last + 1;
  if (History::kCapacity < n) n = History::kCapacity;
  sf time = 0.0f, x = 0.0f, y = 0.0f, z = 0.0f;
  for (int i = 0, k = h.Head; i < n; i++, k--) {
    const HistoryEntry& e = h.Entries[k < 0 ? k + History::kCapacity : k];
    const Vec3& v = offPlatform ? e.DeltaOffPlatform : e.Delta;
    time = time + sf(e.Dt);
    z = z + sf(v.z), y = y + sf(v.y), x = x + sf(v.x);
    if (time > sf(window)) break;
  }
  if (!(time > sf(FloatFromBits(0x38d1b717)))) return {0.0f, 0.0f, 0.0f};
  const sf inv = sf(1.0f) / time;
  return {float(x * inv), float(y * inv), float(z * inv)};
}

float AverageSpeed(const History& h, uint8_t window, bool offPlatform) {
  const Vec3 vel = AverageVelocity(h, float(window), offPlatform);
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(vel.y)), fabs_bits(sf(vel.z))), fabs_bits(sf(vel.x)));
  const sf s = sf(1.0f) / m;
  const sf sx = s * sf(vel.x), sy = s * sf(vel.y), sz = s * sf(vel.z);
  const sf r = sqrt_ss(sy * sy + sx * sx + sz * sz) * m;
  return float(sf(0.0f) < m ? r : sf(0.0f));
}

float AverageDirection(const History& h, float window, bool offPlatform, const Vec3* forward, float scaleZ,
                       Vec3* dir) {
  const Vec3 vel = AverageVelocity(h, window, offPlatform);
  // vucomiss 0 / jne per component: a NaN component counts as 0.
  const auto zero = [](float v) { return !(v < 0.0f || v > 0.0f); };
  if (!zero(vel.x) || !zero(vel.y) || !zero(vel.z)) {
    *dir = Norm(vel);
  } else if (!forward) {
    *dir = {0.0f, 0.0f, 1.0f};
  } else {
    const sf s = sf(scaleZ) > sf(0.0f) ? sf(1.0f) / sf(scaleZ) : sf(0.0f);
    *dir = {float(s * sf(forward->x)), float(s * sf(forward->y)), float(s * sf(forward->z))};
  }
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(vel.y)), fabs_bits(sf(vel.z))), fabs_bits(sf(vel.x)));
  const sf s = sf(1.0f) / m;
  const sf sx = s * sf(vel.x), sy = s * sf(vel.y), sz = s * sf(vel.z);
  const sf r = sqrt_ss(sy * sy + sx * sx + sz * sz) * m;
  return float(sf(0.0f) < m ? r : sf(0.0f));
}

}  // namespace msm2::mover
