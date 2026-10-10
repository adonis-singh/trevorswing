// Oracle test of port/rangedtarget/stick.cpp: the original stick turn 0x10d9780 from Spider-Man2.exe next to the port, with the
// processor class flag (the byte at 0xb222651) both ways, on random stick vectors, hero facing / elevation and configs. Nothing is
// stubbed: Acos (Wine CRT), LinearStep, AxisAngle and Rotate are the engine's own code. Compared: the output vector bits.
// Usage: rangedtarget_stick_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const auto original = o.fn<MSABI Vec3* (*)(const uint8_t*, Vec3*, const Vec3*)>(0x10d9780);
  uint8_t& flag = o.exe.ref<uint8_t>(0xb222651);
  alignas(16) static uint8_t proc[rt::kProcessorSize], cfg[0x8c8];
  Tally t{"rangedtarget_stick_oracle"};
  long turned = 0;
  for (long i = 0; i < n; ++i) {
    flag = r.chance(85);
    put64(proc + rt::off::kSelection, cfg);
    put<float>(cfg + 0xc8, r.chance(10) ? 0.0f : r.f(0, 45));
    put<float>(proc + 0x9f54, r.f(-1, 1));
    put<float>(proc + 0x9f58, 0.0f);
    put<float>(proc + 0x9f5c, r.f(-1, 1));
    put<float>(proc + 0x9f50, r.chance(10) ? (r.chance(50) ? 0.0f : -0.0f) : r.f(-1.5f, 1.5f));
    Vec3 in = {r.f(-1, 1), r.f(-1, 1), r.f(-1, 1)};
    if (r.chance(10)) in = {0, 0, 0};
    if (r.chance(10)) in.y = r.chance(50) ? 0.0f : -0.0f;
    Vec3 want = {-7, -7, -7};
    original(proc, &want, &in);
    const Vec3 got = rt::StickTurn(proc, in, flag);
    ++t.cases, t.checks += 3;
    turned += flag && std::memcmp(&want, &in, sizeof want) != 0;
    if (std::memcmp(&want, &got, sizeof want)) {
      ++t.bad;
      if (t.shown++ < 6)
        std::fprintf(stderr, "case %ld: in %g %g %g flag %d orig %g %g %g port %g %g %g\n", i, in.x, in.y, in.z, flag, want.x, want.y,
                     want.z, got.x, got.y, got.z);
    }
  }
  t.report();
  std::printf("  %ld cases with the turn applied\n", turned);
  return t.bad ? 1 : 0;
}
