// Camera2::CombatCameraMover (msm2/combat_camera.h, docs/re/combat-camera.md). Every comparison follows the instruction the exe uses (vcomiss with
// jb / ja / jbe: an unordered compare sets CF and ZF); tests/camera/combat_camera_oracle.cpp checks the words against the exe.
#include "msm2/combat_camera.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2::combatcam {

namespace {
template <class T> T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

constexpr float kEps = __builtin_bit_cast(float, 0x38d1b717u);     // .rdata 0x52f7dd4: 0.0001
constexpr float kNegEps = __builtin_bit_cast(float, 0xb8d1b717u);  // .rdata 0x52f7e10: -0.0001
}  // namespace

void ZoomHysteresis(uint8_t* m, const DistanceIn& in) {
  if (!in.speed) return;
  const float d = rd<float>(m, kFitDistance) - rd<float>(m, kHeldDistance);
  const bool snap = m[kDistanceSnap] != 0;
  const float out = snap ? 0.0f : in.speed->hysteresisOut, inward = snap ? 0.0f : in.speed->hysteresisIn;
  if (!in.boomModified) {
    const auto cooled = [&] { return float(in.now - rd<double>(m, kDistanceTime)) > in.speed->cooldown; };
    bool change;
    if (d >= out && cooled()) {
      wr<int32_t>(m, kDistanceDir, 1);
      change = true;
    } else if (!(d > -inward) && cooled()) {
      wr<int32_t>(m, kDistanceDir, -1);
      change = true;
    } else {
      const int32_t dir = rd<int32_t>(m, kDistanceDir);
      bool arrived;  // the change in progress has reached the fit distance or passed it
      if (d > kEps) arrived = dir == -1;
      else if (dir == 1) arrived = true;
      else if (!(d >= kNegEps)) arrived = false;
      else arrived = dir == -1;
      if (arrived) wr<int32_t>(m, kDistanceDir, 0);
      change = !arrived && dir != 0;
    }
    if (change) {
      const float gain = d >= 0.0f ? in.speed->gainOut : in.speed->gainIn;
      wr<float>(m, kHeldDistance, rd<float>(m, kFitDistance));
      wr<float>(m, kDistanceGain, gain);
      wr<double>(m, kDistanceTime, in.now);
    }
  }
  m[kDistanceSnap] = 0;
}

void DistanceStep(uint8_t* m, float dt, const DistanceIn& in) {
  ZoomHysteresis(m, in);
  wr<float>(m, kDistanceGoal, in.setDistanceModified ? in.setDistance : rd<float>(m, kHeldDistance));
  wr<float>(m, kDistance, in.distanceModified ? in.distance : ExpDecay(rd<float>(m, kDistance), rd<float>(m, kDistanceGoal), rd<float>(m, kDistanceGain), dt));
  const bool ease = !in.setDistanceModified && in.distanceModified;
  wr<float>(m, kHeldBlend, ease ? ExpDecay(rd<float>(m, kHeldBlend), rd<float>(m, kHeldDistance), rd<float>(m, kDistanceGain), dt) : rd<float>(m, kHeldDistance));
}

}  // namespace msm2::combatcam
