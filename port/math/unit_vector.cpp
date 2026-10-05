#include "msm2/math.h"

namespace msm2 {

namespace {

// 0x3079930: the stored word is big-endian.
uint16_t Swap(uint16_t w) { return uint16_t(w << 8 | w >> 8); }

// The constructor 0x314e5f0's table (serializer +8): for code c (bits 0..6 a, 7..12 b, folded to 0x7f - a / 0x7f - b
// when a + b >= 0x7f), 1 / sqrt(max(((0x7e - a - b)^2 + a^2) + b^2, 0)), the integers through their 32-bit values.
struct Scales {
  float s[0x2000];
  Scales() {
    for (uint32_t i = 0; i < 0x2000; ++i) {
      uint32_t b = i >> 7, a = i & 0x7f;
      const bool fold = a + b >= 0x7f;
      if (fold) b = 0x7f - b;
      if (fold) a = 0x7f - a;
      const sf fb = float(int64_t(b)), fc = float(int64_t(uint32_t(0x7e - a - b))), fa = float(int64_t(a));
      const sf sum = (fc * fc + fa * fa) + fb * fb;
      s[i] = float(sf(1.0f) / sqrt_ss(fmax_sse(sum, sf(0.0f))));
    }
  }
};
const Scales kScales;

}  // namespace

uint16_t UnitVectorPack(const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  uint16_t signs = 0;
  if (!(x >= sf(0.0f))) signs = 0x8000, x = -x;
  if (!(y >= sf(0.0f))) signs |= 0x4000, y = -y;
  if (!(z >= sf(0.0f))) signs |= 0x2000, z = -z;
  const sf sum = (y + x) + z;
  if (!(sum >= sf(1e-4f))) return 0;
  const sf k = sf(126.0f) / sum;
  const int64_t xi = simd::cvttss_si64(simd::set_ss(float(k * x)));
  const int64_t yi = simd::cvttss_si64(simd::set_ss(float(k * y)));
  const bool low = uint32_t(xi) < 0x40;
  const uint16_t hi = low ? uint16_t(xi) : uint16_t(0x7f - uint16_t(xi));
  const uint16_t lo = low ? uint16_t(yi) : uint16_t(0x7f - uint16_t(yi));
  return Swap(uint16_t(signs | uint16_t(hi << 7) | lo));
}

Vec3 UnitVectorUnpack(uint16_t stored) {
  const uint16_t w = Swap(stored);
  uint32_t a = w & 0x7f, b = (w >> 7) & 0x3f;
  const bool fold = !(a + b < 0x7f);
  if (fold) a = 0x7f - a, b = 0x7f - b;
  const sf t = kScales.s[w & 0x1fff];
  const sf ya = sf(float(int64_t(a))) * t, xb = sf(float(int64_t(b))) * t;
  const sf zc = sf(float(int64_t(uint32_t(0x7e - b - a)))) * t;
  sf x = (w & 0x8000) ? -xb : xb, y = (w & 0x4000) ? -ya : ya, z = (w & 0x2000) ? -zc : zc;
  const sf m = fmax_sse(fmax_sse(sf(fabs_bits(float(y))), sf(fabs_bits(float(z)))), sf(fabs_bits(float(x))));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    y = y * inv;
    z = inv * z;
    x = x * inv;
    const sf s = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    x = s * x;
    y = s * y;
    z = s * z;
  }
  return {float(x), float(y), float(z)};
}

}  // namespace msm2
