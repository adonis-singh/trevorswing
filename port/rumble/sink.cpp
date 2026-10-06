// MSM2's rumble output stage: docs/re/rumble.md, msm2/rumble_sink.h.
#include "msm2/rumble_sink.h"

#include <algorithm>
#include <cstring>


namespace msm2::rumble {

namespace {
// maxss a, b: a when a > b, else b (b also when either is NaN).
float MaxSs(float a, float b) { return a > b ? a : b; }
float MinSs(float a, float b) { return a < b ? a : b; }
}  // namespace

void Consume(Sink& s, const Buffer& b, float volPrev, float volNext) {
  s.idle = 0;
  const uint32_t n = std::min(s.channels, b.channels);
  // divss by cvtdq2ps(maxFrames); the gain steps with addss after each sample's mulss.
  const float step = (volNext - volPrev) / float(int32_t(b.maxFrames));
  for (uint32_t ch = 0; ch < n; ++ch) {
    float gain = volPrev;
    const float* x = b.samples + size_t(ch) * b.maxFrames;
    for (uint32_t i = 0; i < b.maxFrames; ++i) {
      uint32_t bits;
      std::memcpy(&bits, &x[i], 4);
      bits &= 0x7fffffffu;  // andps with the abs mask
      float a;
      std::memcpy(&a, &bits, 4);
      const float v = a * gain;
      gain = gain + step;
      s.peak[ch] = MaxSs(v, s.peak[ch]);
    }
  }
}

bool FrameEnd(Sink& s, float published[4]) {
  ++s.idle;
  if (s.idle > 2) return false;
  const uint32_t n = std::max<uint32_t>(s.channels, 2);
  for (uint32_t i = 0; i < n; ++i) published[i] = s.peak[i];
  for (uint32_t i = 0; i < s.channels; ++i) s.peak[i] = 0.0f;
  return true;
}

float PadMotor(float v) { return MinSs(MaxSs(v, 0.0f), 1.0f); }

uint16_t XInputSpeed(float v) { return uint16_t(int32_t(v * 65535.0f)); }

}  // namespace msm2::rumble
