// Shared pieces of the melee oracles: the random source, byte image access and the thread block the originals' static
// guards read (gs:[0x58] -> TLS slot +0x160, the init epoch).
#pragma once
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace melee_test {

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
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  float f(float scale) {
    switch (next() % 24) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return chance(50) ? INFINITY : -INFINITY;
      case 4: return -1.0f;
      case 5: return 1.0f;
      case 6: return 0.0001f;
      default: return uni(-scale, scale);
    }
  }
};

template <class T> inline void put(void* b, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(b) + off, &v, sizeof v); }
template <class T> inline T get(const void* b, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(b) + off, sizeof v);
  return v;
}

alignas(16) inline uint8_t g_teb[0x2000];
alignas(16) inline uint8_t g_tls[0x200];
inline void* g_tlsvec[4];
inline void ThreadSetup() {
  uint64_t self = reinterpret_cast<uint64_t>(g_teb);
  std::memcpy(g_teb + 0x30, &self, 8);
  put<int32_t>(g_tls, 0x160, 0x7fffffff);  // the thread's init epoch: the statics count as initialized
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

}  // namespace melee_test
