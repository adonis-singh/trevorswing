// Shared pieces of the ranged-target oracles (port/rangedtarget): the original function from Spider-Man2.exe and the port
// run on byte-identical copies of the processor image with every MSM2 call answered from the same fake objects and logged;
// the image and the call logs are compared bit for bit.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/ranged_target.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace rtest {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next() ^ (seed * 0xd1b54a32d192ed03ull); }  // streams of different seeds are unrelated
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  // Mostly uniform in [a, b]; `special` percent of the time a boundary value: zeros, NaN, infinities, denormals, the range ends.
  float f(float a, float b, int special = 4) {
    if (!chance(special)) return uni(a, b);
    switch (next() % 9) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return __builtin_bit_cast(float, 0xffc00000u);
      case 4: return chance(50) ? INFINITY : -INFINITY;
      case 5: return __builtin_bit_cast(float, uint32_t(next() & 0x807fffff));  // denormal
      case 6: return a;
      case 7: return b;
      default: return chance(50) ? 1.0f : -1.0f;
    }
  }
};

// Byte log of the calls one side made.
struct Log {
  std::vector<uint8_t> v;
  void bytes(const void* p, size_t n) {
    const auto* b = static_cast<const uint8_t*>(p);
    v.insert(v.end(), b, b + n);
  }
  template <class T> void put(T x) { bytes(&x, sizeof x); }
  void clear() { v.clear(); }
};

inline void put64(uint8_t* at, const void* p) {
  const uint64_t v = uint64_t(p);
  std::memcpy(at, &v, 8);
}
template <class T> inline void put(uint8_t* at, T v) { std::memcpy(at, &v, sizeof v); }
template <class T> inline T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

// Reports the first differing bytes of two images.
inline void DiffReport(const char* what, const uint8_t* want, const uint8_t* got, size_t n, int* budget) {
  for (size_t i = 0; i < n && *budget > 0; ++i) {
    if (want[i] == got[i]) continue;
    size_t j = i;
    while (j < n && j < i + 8 && want[j] != got[j]) ++j;
    std::fprintf(stderr, "  %s +0x%zx: orig", what, i);
    for (size_t k = i; k < j; ++k) std::fprintf(stderr, " %02x", want[k]);
    std::fprintf(stderr, " port");
    for (size_t k = i; k < j; ++k) std::fprintf(stderr, " %02x", got[k]);
    std::fprintf(stderr, "\n");
    --*budget;
    i = j;
  }
}

struct Tally {
  const char* name;
  long cases = 0, checks = 0, bad = 0;
  int shown = 0;
  void report() const {
    std::printf("%s: %ld cases, %ld checks, %ld mismatches\n", name, cases, checks, bad);
  }
};

}  // namespace rtest
