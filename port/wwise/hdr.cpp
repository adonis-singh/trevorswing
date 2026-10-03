#include "msm2/wwise_hdr.h"
#include <cmath>

namespace msm2::wwise {

float HdrReleaseCoefficient(float seconds, uint32_t frames, uint32_t rate) {
  return seconds > 0 ? std::exp(-float(frames) / (float(rate) * seconds)) : 0;
}

void HdrWindow::Update(float busLevel) {
  float target = threshold;
  const float over = (peak - busLevel) - threshold;
  if (over > 0) target = over * ratioCoef + threshold;
  if (target >= top) {
    flags = uint8_t((flags & ~2) | (target > top ? 2 : 0));
    top = target;
  } else {
    top = (1.f - releaseCoef) * target + top * releaseCoef;
    if (top - target >= 0.5f) flags |= 2;
  }
  window = top + busLevel;
  peak = -4096;
}

}  // namespace msm2::wwise
