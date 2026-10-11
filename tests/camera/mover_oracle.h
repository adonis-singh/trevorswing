// Shared by the anim camera mover oracles (anim_mover_*_oracle.cpp): the original Spider-Man2.exe mapped by swingoracle, a random generator with the
// edge values the code branches on, and helpers for the fake engine objects the stubbed callees return.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "msm2/anim_mover.h"
#include "msm2/math.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace moveroracle {

struct Rng {
  uint64_t s;
  bool nonFinite = true;  // false: f() never returns an infinity or a NaN (inputs of CRT math calls: a domain error in ucrtbase calls a kernel32 function the loader lacks)
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  // A float with the edge values the code branches on (zero, minus zero, NaNs, infinities, the given edges and their neighbours).
  float f(float scale, std::initializer_list<float> edges = {}, int oddPct = 5) {
    const uint64_t k = next() % 100;
    if (int(k) < oddPct) {
      switch (next() % 6) {
        case 0: return 0.0f;
        case 1: return -0.0f;
        case 2: return nonFinite ? __builtin_bit_cast(float, 0x7fc00000u) : 0.0f;
        case 3: return nonFinite ? __builtin_bit_cast(float, 0xffc00000u | uint32_t(next() & 0x3fffff)) : -0.0f;
        case 4: return nonFinite ? (chance(50) ? INFINITY : -INFINITY) : 1e-30f;
        default: return nonFinite ? __builtin_bit_cast(float, uint32_t(next())) : uni(-1e-3f, 1e-3f);
      }
    }
    if (k < 30 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  double d(double scale) {
    const uint64_t k = next() % 20;
    if (k < 3) return 0.0;
    if (k == 3) return __builtin_bit_cast(double, 0x7ff8000000000000ull);
    if (k == 4) return -1.0;
    return double(uni(-float(scale), float(scale)));
  }
  // A unit-ish direction (sometimes denormal-short, zero, or not normalised).
  void dir(float* o) {
    for (int i = 0; i < 3; i++) o[i] = uni(-1.0f, 1.0f);
    if (chance(8)) o[next() % 3] = 0.0f;
    if (chance(4)) o[0] = o[1] = o[2] = 0.0f;
    if (chance(70)) {
      const float l = std::sqrt(o[0] * o[0] + o[1] * o[1] + o[2] * o[2]);
      if (l > 0) for (int i = 0; i < 3; i++) o[i] /= l;
    }
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

inline uint64_t classRva(const void* classInfoVa, const ts::Oracle& o) { return uint64_t(reinterpret_cast<uintptr_t>(classInfoVa)) - o.exe.base; }

}  // namespace moveroracle
