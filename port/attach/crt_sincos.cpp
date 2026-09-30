#include <cstdlib>

#include "internal.h"

namespace msm2::attach::detail {
namespace {

// One lane of the 4-lane sine at 0x5069580 (|x| <= 10000).
float sin_lane(float x) {
  float a = fabs_bits(x);
  if (!(a <= F(0x461c4000))) std::abort();  // Payne-Hanek path not ported
  float k = a * F(0x3ea2f983) + F(0x4b400000);
  uint32_t odd = __builtin_bit_cast(uint32_t, k) << 31;
  float n = k - F(0x4b400000);
  float r = a - F(0x40490000) * n;
  r = r - F(0x3a7da000) * n;
  r = r - F(0x34222000) * n;
  r = r - F(0x2cb4611a) * n;
  float r2 = r * r;
  r = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, r) ^ odd);
  float p = F(0x362edef8) * r2 + F(0xb94fb7ff);
  p = p * r2 + F(0x3c088766);
  p = p * r2 + F(0xbe2aaaa6);
  r = r + (r2 * p) * r;
  uint32_t sign = __builtin_bit_cast(uint32_t, x) & 0x80000000u;
  return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, r) ^ sign);
}

}  // namespace

void crt_sincosf(float x, float* s, float* c) {
  float a = fabs_bits(x);
  if (!(a >= F(0x39000000))) {
    *s = x;
    *c = 1.0f - (a * a) * 0.5f;
    return;
  }
  *s = sin_lane(x);
  *c = sin_lane(a + F(0x3fc90fdb));
}

}  // namespace msm2::attach::detail
