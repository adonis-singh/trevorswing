// GTA's serialized CMPXCHG16B: native instruction vs portable memory/register/ZF effects, with guards.
#include "tse/simd.h"
#include <array>
#include <cstdio>
#include <random>

template <bool Locked>
bool check(uint64_t& comparisons) {
  struct alignas(16) Memory { std::array<uint64_t, 2> before, value, after; };
  std::mt19937_64 random(0x1e9f0b3 + Locked);
  for (uint64_t i = 0; i < 1000000; ++i) {
    Memory original;
    for (auto* part : {&original.before, &original.value, &original.after})
      for (auto& word : *part) word = random();
    if (i % 16 == 0) original.value = {0, ~uint64_t{0}};
    if (i % 16 == 1) original.value = {uint64_t{1} << 63, 1};
    auto native = original, portable = original;
    uint64_t low = original.value[0], high = original.value[1];
    if (i % 3 == 1) low ^= 1;
    if (i % 3 == 2) high ^= 1;
    uint64_t nl = low, nh = high, pl = low, ph = high, nextLow = random(), nextHigh = random();
    if (i % 16 == 2) { nextLow = low; nextHigh = high; }
#if TSE_SIMD_NATIVE
    bool nz = simd::native::cmpxchg16b<Locked>(native.value.data(), nl, nh, nextLow, nextHigh);
#else
    bool nz = i % 3 == 0;
    if (nz) native.value = {nextLow, nextHigh};
    else { nl = original.value[0]; nh = original.value[1]; }
#endif
    bool pz = simd::portable::cmpxchg16b<Locked>(portable.value.data(), pl, ph, nextLow, nextHigh);
    comparisons += 4;
    if (nz != pz || nl != pl || nh != ph || std::memcmp(&native, &portable, sizeof native)) {
      std::printf("CMPXCHG16B locked%d case%llu FAIL\n", Locked, (unsigned long long)i);
      return false;
    }
  }
  return true;
}
int main() {
  uint64_t comparisons = 0;
  if (!check<false>(comparisons) || !check<true>(comparisons)) return 1;
  std::printf("CMPXCHG16B2M cases/%llu comparisons/0 (serialized RMW) PASS\n", (unsigned long long)comparisons);
}
