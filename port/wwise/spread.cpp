// Native4dc2b30 templates and4dc8680 resize; device density and allocator remain caller inputs.
#include "msm2/wwise_panner.h"
#include "msm2/math.h"
#include "tse/simd.h"
#include <bit>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace msm2::wwise {
namespace {
using simd::add_ss;
using simd::sub_ss;
using simd::mul_ss;
using simd::div_ss;
float Float(uint32_t value) { return simd::cvtss_f32(simd::cvtsi64_ss(simd::setzero_ps(), value)); }
bool Resize(SpreadSampleBuffer& buffer, uint32_t count, SpreadSampleEnv& env) {
  if (count >= buffer.count && count > buffer.capacity) {
    const uint32_t capacity = buffer.capacity - buffer.count + count;
    auto* data = env.Reallocate(buffer.data, uint64_t(capacity) * sizeof(PanVector), 16);
    if (!data) return false;
    buffer.data = data;
    buffer.capacity = capacity;
  }
  buffer.count = count;
  return true;
}
}
uint32_t BuildSpreadSamples(uint32_t channels, bool threeDimensional, float density,
                            SpreadSampleBuffer& buffer, SpreadSampleEnv& env) {
  if (channels < 1 || channels > 7 || !std::isfinite(density) || density < 0 ||
      buffer.count > buffer.capacity || (buffer.capacity && !buffer.data))
    throw std::invalid_argument("invalid spread template domain");
  const float half = mul_ss(div_ss(1, Float(channels)), std::bit_cast<float>(0x40490fdbu));
  const int64_t rawRows = simd::cvttss_si64(simd::set_ss(add_ss(mul_ss(half, density), std::bit_cast<float>(0x3f8147aeu))));
  if (rawRows < 1 || rawRows > std::numeric_limits<uint32_t>::max() / 8 - 4)
    throw std::invalid_argument("spread template count outside supported domain");
  uint32_t rows = uint32_t(rawRows);
  if (!threeDimensional) {
    if (rows & 3) rows += 4 - (rows & 3);
    if (!Resize(buffer, rows, env)) return 2;
    float phase = mul_ss(div_ss(Float(rows - 1), Float(rows)), half);
    const float step = div_ss(add_ss(half, half), Float(rows));
    for (uint32_t i = 0; i < rows; ++i) {
      float sine, cosine;
      const float angle = std::bit_cast<float>(std::bit_cast<uint32_t>(phase) ^ 0x80000000u);
      SinCosF(&sine, &cosine, angle);
      phase = sub_ss(phase, step);
      buffer.data[i] = {sine, 0, cosine, 0};
    }
  } else {
    rows += rows & 1;
    if (!Resize(buffer, rows * 8, env)) return 2;
    const float low = crt_cosf(half);
    const float step = div_ss(sub_ss(1, low), Float(rows));
    float height = add_ss(mul_ss(step, 0.5f), low);
    // Native eight azimuth constants;5*pi/4 is407b53d2, not the rounded expression407b53d1.
    constexpr uint32_t angles[] = {0,0x3f490fdb,0x3fc90fdb,0x4016cbe4,0x40490fdb,0x407b53d2,0x4096cbe4,0x40afeddf};
    std::array<std::array<float, 2>, 8> directions;
    for (unsigned i = 0; i < 8; ++i)
      SinCosF(&directions[i][0], &directions[i][1], std::bit_cast<float>(angles[i]));
    for (uint32_t row = 0; row < rows; ++row) {
      const float radius = simd::sqrt_ss(sub_ss(1, mul_ss(height, height)));
      for (unsigned i = 0; i < 8; ++i)
        buffer.data[row * 8 + i] = {mul_ss(directions[i][1], radius), mul_ss(directions[i][0], radius), height, 0};
      height = add_ss(height, step);
    }
  }
  return 1;
}
}  // namespace msm2::wwise
