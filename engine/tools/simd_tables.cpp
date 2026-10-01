// Writes engine/include/tse/simd_tables.inc: rcpss / rsqrtss results measured on this CPU, for the portable path of
// tse/simd.h. Run on the machine the recordings were made on (AMD Ryzen 9 9950X3D):
//   c++ -O2 -msse4.1 engine/tools/simd_tables.cpp -o /tmp/simd_tables && /tmp/simd_tables > engine/include/tse/simd_tables.inc
// rcpss depends on the top 12 mantissa bits and scales with the exponent; rsqrtss on the top 12 mantissa bits and
// the exponent's parity. tests/simd checks the tables against the CPU for every input.
#include <immintrin.h>

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {

uint32_t rcp(uint32_t x) {
  float f, r;
  std::memcpy(&f, &x, 4);
  r = _mm_cvtss_f32(_mm_rcp_ss(_mm_set_ss(f)));
  uint32_t u;
  std::memcpy(&u, &r, 4);
  return u;
}

uint32_t rsqrt(uint32_t x) {
  float f, r;
  std::memcpy(&f, &x, 4);
  r = _mm_cvtss_f32(_mm_rsqrt_ss(_mm_set_ss(f)));
  uint32_t u;
  std::memcpy(&u, &r, 4);
  return u;
}

void table(const char* name, int n, uint32_t (*fn)(uint32_t), const uint32_t* exps, int nexp) {
  std::printf("inline constexpr uint32_t %s[%d] = {", name, n * nexp);
  for (int e = 0; e < nexp; ++e)
    for (int i = 0; i < n; ++i)
      std::printf("%s0x%08x,", (e * n + i) % 8 ? " " : "\n    ", fn(exps[e] << 23 | uint32_t(i) << 11));
  std::printf("\n};\n");
}

}  // namespace

int main() {
  _mm_setcsr(0x1f80);
  std::printf("// Written by engine/tools/simd_tables.cpp on an AMD Ryzen 9 9950X3D. Do not edit.\n");
  std::printf("// kRcpTable[m >> 11]: rcpss of the float with exponent 127 and mantissa m.\n");
  const uint32_t rcpExp[] = {127};
  table("kRcpTable", 4096, rcp, rcpExp, 1);
  std::printf("// kRsqrtTable[(e & 1) << 12 | m >> 11]: rsqrtss of the float with exponent 128 (even e) or 127 (odd e).\n");
  const uint32_t rsqrtExp[] = {128, 127};
  table("kRsqrtTable", 4096, rsqrt, rsqrtExp, 2);
}
