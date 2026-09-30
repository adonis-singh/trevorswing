// Oracle test: web-zip functions that are pure math, run as original machine code (Spider-Man2.exe mapped by
// tests/math/pe.h) against the port on generated inputs, bit for bit. Needs the game files.
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../math/pe.h"
#include "msm2/zip_target.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

// Mostly unit-range values, with zeros, exact axes, large, denormal and NaN inputs mixed in.
struct Gen {
  std::mt19937_64 r{0x7a1b};
  float f() {
    const uint32_t k = r() % 64;
    if (k == 0) return 0.0f;
    if (k == 1) return -0.0f;
    if (k == 2) return __builtin_bit_cast(float, 0x7fc00000u | (uint32_t)(r() & 0x803fffff));
    if (k == 3) return __builtin_bit_cast(float, (uint32_t)(r() & 0x807fffff));
    if (k == 4) return (r() & 1 ? 1.0f : -1.0f) * 1e30f;
    if (k == 5) return r() & 1 ? 1.0f : -1.0f;
    return std::uniform_real_distribution<float>(-1.0f, 1.0f)(r);
  }
  Vec3 v() { return {f(), f(), f()}; }
};

bool same(const Vec3& a, const Vec3& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

}  // namespace

int main() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  pe::Image exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });

  using Cone = MSABI Vec3* (*)(Vec3*, const Vec3*, const Mat4*, float);
  const Cone cone = (Cone)exe.va(0x1457950);
  Gen g;
  const float lims[3] = {__builtin_bit_cast(float, 0x3e32b8c2u), __builtin_bit_cast(float, 0x3f490fdbu), 0.0f};
  const uint64_t N = 4000000;
  uint64_t bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    Mat4 cam{};
    const Vec3 fw = g.v();
    cam.r[2] = {fw.x, fw.y, fw.z, 0.0f};
    const Vec3 dir = g.v();
    const float lim = i % 4 == 3 ? g.f() : lims[i % 3];
    Vec3 want;
    cone(&want, &dir, &cam, lim);
    const Vec3 got = zip::StickCone(dir, cam, lim);
    if (!same(got, want) && bad++ < 10)
      std::printf("StickCone mismatch: dir %08x %08x %08x fwd %08x %08x lim %08x: got %08x %08x %08x want %08x %08x %08x\n",
                  __builtin_bit_cast(uint32_t, dir.x), __builtin_bit_cast(uint32_t, dir.y),
                  __builtin_bit_cast(uint32_t, dir.z), __builtin_bit_cast(uint32_t, fw.x),
                  __builtin_bit_cast(uint32_t, fw.z), __builtin_bit_cast(uint32_t, lim),
                  __builtin_bit_cast(uint32_t, got.x), __builtin_bit_cast(uint32_t, got.y),
                  __builtin_bit_cast(uint32_t, got.z), __builtin_bit_cast(uint32_t, want.x),
                  __builtin_bit_cast(uint32_t, want.y), __builtin_bit_cast(uint32_t, want.z));
  }
  std::printf("zip_oracle_cone: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
