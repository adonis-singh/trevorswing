// CAkHdrBus's exponential window update 0x4dd3f90; level/peak/window are dB. Parameter lookup stays in the caller.
#pragma once
#include <cstdint>

namespace msm2::wwise {

float HdrReleaseCoefficient(float seconds, uint32_t frames, uint32_t rate);

struct HdrWindow {
  float peak = -4096, top = -4096, window = -4096;
  float threshold = 0, ratioCoef = 0, releaseCoef = 0;
  uint8_t flags = 0;  // bus +0x1c4; bit 1 says the window is changing

  void Update(float busLevel);
};

}  // namespace msm2::wwise
