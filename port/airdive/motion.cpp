#include <cmath>

#include "msm2/airdive_motion.h"

namespace msm2::airdive {

Vec3 Motion(const abilities::AirDiveLocal& d, float dt, float dtScale, float animTime) {
  const float step = dt * dtScale;
  const float span = 0.33f * d.exitTime;
  float a;
  if (std::fabs(span) > 1e-4f) {
    a = animTime / span;
    a = a > 0.0f ? a : 0.0f;
    a = a < 1.0f ? a : 1.0f;
  } else if (animTime >= 0.0f) {
    a = 0.0f < animTime ? 1.0f : 0.5f;
  } else {
    a = 0.0f;
  }
  return {((d.exitVel.x - d.entryVel.x) * a + d.entryVel.x) * step,
          ((d.exitVel.y - d.entryVel.y) * a + d.entryVel.y) * step,
          ((d.exitVel.z - d.entryVel.z) * a + d.entryVel.z) * step};
}

}  // namespace msm2::airdive
