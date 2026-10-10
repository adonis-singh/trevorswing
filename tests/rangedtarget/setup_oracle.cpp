// Oracle test of port/rangedtarget/setup.cpp: the original pick setups 0x10e2110, 0x10e24e0, 0x10e28a0 and 0x10e2c10 from
// Spider-Man2.exe next to the port, on random processor images, native-layout configs (per-action, instance-type, confidence and
// angle-region arrays in both pointer forms) and random initial pick records. Nothing is stubbed: Atan2, NegElevation, the angle
// regions 0x10dd170 / 0x10dd840 and the Wine CRT acosf run for real in the original. Compared: the whole 0x100-byte record and the
// returned flag. Usage: rangedtarget_setup_oracle [cases per function] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {
alignas(16) uint8_t g_proc[2][rt::kProcessorSize];
alignas(16) uint8_t g_rec[2][0x100];
alignas(16) uint8_t g_cfg[0x8c8];
alignas(16) uint8_t g_entries[8][0x20];
alignas(16) uint8_t g_types[4][0x50];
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
Vec3 Direction(Rng& r) {
  const int mode = r.u(10);
  if (mode == 0) return {0, 0, 0};
  if (mode == 1) return {r.f(-1, 1), r.f(-1, 1), 0.0f};
  if (mode == 2) return {0.0f, r.f(-1, 1), 0.0f};
  if (mode == 3) return {r.f(-1, 1, 15), r.f(-1, 1, 15), r.f(-1, 1, 15)};
  return {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)};
}

void RandomState(Rng& r) {
  for (size_t b = 0; b < sizeof g_proc[0]; b += 8) put<uint64_t>(g_proc[0] + b, r.next());
  put64(g_proc[0] + rt::off::kSelection, g_cfg);
  const Vec3 stick = Direction(r), latched = Direction(r);
  put<Vec3>(g_proc[0] + 0xa034, stick);
  put<Vec3>(g_proc[0] + 0xa1e4, latched);
  put<Vec3>(g_proc[0] + rt::off::kHeroPosition, {r.f(-50, 50), r.f(-5, 5), r.f(-50, 50)});
  put<Vec3>(g_proc[0] + 0x9f54, {r.f(-1, 1), 0.0f, r.f(-1, 1)});
  put<float>(g_proc[0] + 0x9f14, r.chance(20) ? 0.0f : r.f(0, 1.2f));
  for (int t = 0; t < 13; ++t) {
    put<float>(g_proc[0] + 0xa0f8 + 8 * t, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
    put<float>(g_proc[0] + 0xa0fc + 8 * t, r.chance(25) ? 0.0f : r.f(-1, 20, 6));
    put<float>(g_proc[0] + 0xa160 + 4 * t, r.f(0, 4));
  }
  g_proc[0][0x9fe0] = r.chance(60) ? 0 : uint8_t(r.u(3));
  put<uint32_t>(g_proc[0] + 0xa064, uint32_t(r.next()));
  put<float>(g_proc[0] + 0x9fec, r.chance(25) ? 0.0f : r.f(0, 1, 6));
  std::memcpy(g_proc[1], g_proc[0], sizeof g_proc[0]);

  for (size_t b = 0; b < sizeof g_cfg; b += 8) put<uint64_t>(g_cfg + b, r.next());
  const uint32_t actions = r.chance(10) ? 0 : r.u(6);
  put<uint32_t>(g_cfg + 0x4c0, r.u(5));
  for (auto& e : g_entries) {
    for (int b = 0; b < 0x20; ++b) e[b] = uint8_t(r.next());
    put<uint32_t>(e + 8, r.chance(30) ? 0 : uint32_t(1) << r.u(13));
    e[0xc] = r.chance(50);
    e[0xd] = r.chance(50);
    e[0x14] = r.chance(50);
    put<uint32_t>(e + 0x10, r.u(6));
    put<uint32_t>(e + 0x18, r.u(6));
  }
  put<uint32_t>(g_cfg + 0x4d0, actions);
  Array(r, 0x4c8, g_entries, actions);
  put<uint32_t>(g_cfg + 0x4d0, actions);
  for (auto& t : g_types) {
    for (int b = 0; b < 0x50; ++b) t[b] = uint8_t(r.next());
    t[0x44] = uint8_t(r.u(2));
  }
  Array(r, 0x4b8, g_types, 4);
  put<uint32_t>(g_cfg + 0x4c0, r.u(5));
  for (int k = 0; k < 8; ++k) {
    put<float>(g_conf[k] + 8, RegionAngle(r));
    put<float>(g_conf[k] + 0xc, r.f(0, 1.5f));
    put<float>(g_regions[k] + 0x10, RegionAngle(r));
    put<float>(g_regions[k] + 8, r.f(0, 90));
    put<float>(g_regions[k] + 0xc, r.f(0, 90));
  }
  Array(r, 0xf0, g_conf, r.chance(10) ? 0 : r.u(7));
  Array(r, 0xe0, g_regions, r.chance(10) ? 0 : r.u(7));
  for (int b = 0; b < 0x100; ++b) g_rec[0][b] = g_rec[1][b] = uint8_t(r.next());
  g_rec[0][0x7b] = g_rec[1][0x7b] = uint8_t(r.chance(80) ? r.u(2) : r.u(5));
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  const auto stick = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint16_t, uint8_t)>(0x10e2110);
  const auto directed = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint16_t, const Vec3*, uint8_t)>(0x10e24e0);
  const auto latched = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint16_t, uint8_t)>(0x10e28a0);
  const auto narrow = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*, uint16_t, const Vec3*, uint8_t)>(0x10e2c10);
  const uint64_t callback = o.exe.base + 0x10e0190;
  Tally t[4] = {{"setup stick 0x10e2110"}, {"setup directed 0x10e24e0"}, {"setup latched stick 0x10e28a0"}, {"setup narrow 0x10e2c10"}};
  long returned[4] = {};
  for (long i = 0; i < n; ++i) {
    RandomState(r);
    const int which = int(r.u(4));
    const uint16_t type = uint16_t(r.chance(95) ? r.u(13) : r.u(0x40));
    const bool flag = r.chance(50);
    const Vec3 dir = Direction(r);
    uint8_t want = 0, got = 0;
    switch (which) {
      case 0: want = stick(g_proc[0], g_rec[0], type, flag); got = rt::SetupStick(g_proc[1], g_rec[1], type, flag, callback); break;
      case 1: want = directed(g_proc[0], g_rec[0], type, &dir, flag); got = rt::SetupDirected(g_proc[1], g_rec[1], type, dir, flag, callback); break;
      case 2: want = latched(g_proc[0], g_rec[0], type, flag); got = rt::SetupLatchedStick(g_proc[1], g_rec[1], type, flag, callback); break;
      default: want = narrow(g_proc[0], g_rec[0], type, &dir, flag); got = rt::SetupDirectedNarrow(g_proc[1], g_rec[1], type, dir, flag, callback);
    }
    ++t[which].cases, t[which].checks += 2;
    returned[which] += want;
    if ((want & 0xff) != got || std::memcmp(g_rec[0], g_rec[1], 0x100)) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld type %u flag %d: returned orig %d port %d\n", t[which].name, i, type, flag, want, got);
        int budget = 6;
        DiffReport("rec", g_rec[0], g_rec[1], 0x100, &budget);
      }
    }
    if (std::memcmp(g_proc[0], g_proc[1], rt::kProcessorSize)) {
      ++t[which].bad;
      if (t[which].shown++ < 4) std::fprintf(stderr, "%s case %ld: processor changed\n", t[which].name, i);
    }
  }
  long bad = 0;
  for (int k = 0; k < 4; ++k) {
    t[k].report();
    bad += t[k].bad;
  }
  std::printf("  returned true: %ld %ld %ld %ld\n", returned[0], returned[1], returned[2], returned[3]);
  return bad ? 1 : 0;
}
