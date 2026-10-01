#include <cstring>

#include "msm2/launch_tracker.h"
#include "msm2/math.h"

namespace msm2::launch {

namespace {

float f32(const uint8_t* p, uint32_t off) {
  float v;
  std::memcpy(&v, p + off, 4);
  return v;
}

}  // namespace

void TrackerLaunchMomentum(tracker::Tracker& t, tracker::TrackerHost& h, const tracker::MomentumConfig& c,
                           const uint8_t* swingConfig, float stick, float power) {
  uint8_t* trk = reinterpret_cast<uint8_t*>(&t);
  if (!(1e-4f > f32(trk, 0x354))) return;
  const uint8_t* g = swingConfig;
  const float s = fmin_sse(fmax_sse(stick, 0.0f), 1.0f);
  const float p = fmin_sse(fmax_sse(power, 0.0f), 1.0f);
  float r[4];
  for (uint32_t i = 0; i < 4; i++) {
    const float lo = (f32(g, 0xe40 + 4 * i) - f32(g, 0xe10 + 4 * i)) * s + f32(g, 0xe10 + 4 * i);
    const float hi = (f32(g, 0xea0 + 4 * i) - f32(g, 0xe70 + 4 * i)) * s + f32(g, 0xe70 + 4 * i);
    r[i] = (hi - lo) * p + lo;
  }
  tracker::FallMomentum(t, h, c, r[0], r[1], r[3]);
  std::memcpy(trk + 0x354, &r[2], 4);
}

}  // namespace msm2::launch
