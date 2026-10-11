// Helpers the Web Whip oracles share: the random generator, byte access and the stack poisoning of the double run of the original.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>

namespace atorc {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
};
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
inline void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
// The original runs twice with the stack poisoned 0x55 / 0xaa; only the bits both runs agree on are compared.
__attribute__((noinline)) inline void poison(uint8_t v) {
  volatile uint8_t buf[0x3000];
  for (auto& b : buf) b = v;
  asm volatile("" ::"r"(buf) : "memory");
}
inline float rpos(Rng& r) { return float(int(r.next() % 4001) - 2000) * 0.01f; }
// Floats with the special values and a small set, so that equalities (boundaries) occur.
inline float rf(Rng& r) {
  switch (r.next() % 20) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return __builtin_bit_cast(float, uint32_t(0x7fc00000u | (r.next() & 0x3fffff)));
    case 3: return r.chance(50) ? INFINITY : -INFINITY;
    case 4: return 1e-5f * float(int(r.next() % 2001) - 1000);
    case 5: case 6: case 7: case 8: {
      static const float set[] = {0.0f, 1.0f, -1.0f, 0.5f, 0.25f, 0.2f, 2.0f, 0.125f, 0.001f, 0.0001f, 4.0f, 0.4f};
      return set[r.next() % 12];
    }
    default: return rpos(r);
  }
}

}  // namespace atorc
