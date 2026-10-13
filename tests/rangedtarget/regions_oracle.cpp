// Oracle test of port/rangedtarget/regions.cpp: the original angle confidence 0x10dd170 and angle regions 0x10dd840 from
// Spider-Man2.exe next to the port on random stick / reference vectors (axis aligned ones give exact angles) and native-layout
// region arrays (both pointer forms, entries at the exact angle). Nothing is stubbed (Wine's acosf runs for real).
// Compared: the returned confidence and the two region outputs. Usage: rangedtarget_regions_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {
alignas(16) uint8_t g_proc[rt::kProcessorSize];
alignas(16) uint8_t g_cfg[0x8c8];
alignas(16) uint8_t g_conf[8][0x10];
alignas(16) uint8_t g_regions[8][0x18];

void Array(Rng& r, size_t at, void* data, uint32_t count) {
  put<uint32_t>(g_cfg + at + 8, count);
  if (r.chance(50))
    put<uint64_t>(g_cfg + at, uint64_t(data));
  else
    put<uint64_t>(g_cfg + at, 0x8000000000000000ull | uint32_t(int32_t(uint64_t(data) - uint64_t(g_cfg + at))));
}
float RegionAngle(Rng& r) {
  static const float k[] = {0, 45, 90, 135, 180, 30, 60, 120};
  return r.chance(50) ? k[r.u(8)] : r.f(0, 180, 4);
}
Vec3 RandomVector(Rng& r, bool axis) {
  if (axis) {
    static const Vec3 k[] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}, {2, 0, 0}, {0, 0, 4}, {0, 1, 0}, {0, 0, 0}};
    return k[r.u(8)];
  }
  return {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)};
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const auto confidence = o.fn<MSABI float (*)(const uint8_t*, const Vec3*, const Vec3*)>(0x10dd170);
  const auto regions = o.fn<MSABI void (*)(const uint8_t*, const Vec3*, const Vec3*, float*, float*)>(0x10dd840);
  Tally t[2] = {{"angle confidence 0x10dd170"}, {"angle regions 0x10dd840"}};
  long below = 0, between = 0;
  for (long i = 0; i < n; ++i) {
    put64(g_proc + rt::off::kSelection, g_cfg);
    put<float>(g_proc + 0x9f14, r.chance(20) ? 0.0f : r.f(0, 1.2f));
    const uint32_t cc = r.chance(10) ? 0 : r.u(7), rc = r.chance(10) ? 0 : r.u(7);
    for (int k = 0; k < 8; ++k) {
      put<float>(g_conf[k] + 8, RegionAngle(r));
      put<float>(g_conf[k] + 0xc, r.f(0, 1.5f));
      put<float>(g_regions[k] + 0x10, RegionAngle(r));
      put<float>(g_regions[k] + 8, r.f(0, 90));
      put<float>(g_regions[k] + 0xc, r.f(0, 90));
    }
    Array(r, 0xf0, g_conf, cc);
    Array(r, 0xe0, g_regions, rc);
    const bool axis = r.chance(40);
    const Vec3 a = RandomVector(r, axis), b = RandomVector(r, axis);
    const float want = confidence(g_proc, &a, &b), got = rt::AngleConfidence(g_proc, a, b);
    ++t[0].cases, ++t[0].checks;
    if (std::memcmp(&want, &got, 4)) {
      ++t[0].bad;
      if (t[0].shown++ < 6) std::fprintf(stderr, "confidence case %ld: orig %g port %g\n", i, want, got);
    }
    float w[2] = {-9, -9}, g[2] = {-9, -9};
    regions(g_proc, &a, &b, w, w + 1);
    rt::AngleRegionAt(g_proc, a, b, g, g + 1);
    ++t[1].cases, t[1].checks += 2;
    if (std::memcmp(w, g, 8)) {
      ++t[1].bad;
      if (t[1].shown++ < 6) std::fprintf(stderr, "regions case %ld: orig %g %g port %g %g\n", i, w[0], w[1], g[0], g[1]);
    }
    below += cc > 0 && rc > 0;
    between += std::memcmp(w, g, 8) == 0 && w[1] != 45.0f;
  }
  t[0].report();
  t[1].report();
  std::printf("  %ld cases with regions on both, %ld region outputs other than the default\n", below, between);
  return t[0].bad + t[1].bad ? 1 : 0;
}
