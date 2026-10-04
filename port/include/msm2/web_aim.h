// HeroWebShooterManager aim fields +0xd4..+0xf8; initialization 0x115f340 and update 0x11618c0.
#pragma once
#include "msm2/anim.h"

namespace msm2::webline {

struct AimState {
  float yaw = 1e30f, yawVelocity = 0.0f;
  float pitch = 1e30f, pitchVelocity = 0.0f;
  float yawMin = -180.0f, yawMax = 180.0f;
  float pitchMin = -90.0f, pitchMax = 90.0f;
  uint32_t unused = 0;
  uint8_t flags = 3;
  uint8_t pad[3]{};
};
static_assert(sizeof(AimState) == 0x28 && offsetof(AimState, flags) == 0x24);

// actor is the actual world matrix; chest adds 1m to its world Y before computing the target direction.
// Updates retained aim/spring state and writes DirectionYaw/Pitch, then AimHorizontal/Vertical in native order.
void AimUpdate(AimState& state, const Mat4& actor, const Vec3& target, float dt, bool chest, anim::AnimGraph& graph);

}  // namespace msm2::webline
