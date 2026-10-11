// Oracle test of the pick-by-setup switch 0x10d8bf0 (port/rangedtarget/pick.cpp PickBySetup) from Spider-Man2.exe next to the port, on random
// scenes (scene.h): the setups 0x10e2110 / 0x10e24e0 / 0x10e2f40, the best-entry search 0x10e1020 and the score callbacks 0x10e0190 run for real in
// the original; the handle lookup 0x28a8970 and the actor position 0x378800 are logging stubs over fake actors. Compared: the pick
// record, the three out words, the return value, the whole processor image and the call logs. Usage: rangedtarget_pick_setup_oracle [cases] [seed]
#include "world.h"

using namespace rtest;
using namespace msm2;

using namespace rtest::world;

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  Install(o);
  const auto original =
      o.fn<MSABI uint64_t (*)(uint8_t**, uint16_t, uint32_t, const Vec3*, uint8_t*, uint8_t, uint8_t*)>(0x10d8bf0);
  PortEngine engine;
  Tally t{"pick by setup 0x10d8bf0"};
  long byKind[9] = {}, returned[9] = {}, picked = 0;
  alignas(16) static uint8_t rec[2][0x100];
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    for (int b = 0; b < 0x100; ++b) rec[0][b] = rec[1][b] = uint8_t(r.next());
    rec[0][0x7b] = rec[1][0x7b] = uint8_t(r.chance(80) ? r.u(2) : r.u(5));  // an index past the instance-type array reads garbage exponents
    put<uint32_t>(rec[0] + 8, r.chance(80) ? 0 : r.u(6)), put<uint32_t>(rec[1] + 8, get<uint32_t>(rec[0] + 8));
    put<int32_t>(rec[0] + 0xc, r.chance(30) ? -1 : int32_t(r.u(3))), put<int32_t>(rec[1] + 0xc, get<int32_t>(rec[0] + 0xc));
    const uint32_t kind = r.chance(95) ? r.u(9) : r.u(0x100);
    const uint16_t type = uint16_t(r.u(13));
    const Vec3 direction = Scene::DirectionOf(r);
    const uint8_t flagByte = r.chance(95) ? uint8_t(r.u(2)) : uint8_t(r.next());
    alignas(16) uint8_t out[2][12];
    for (int b = 0; b < 12; ++b) out[0][b] = out[1][b] = uint8_t(r.chance(30) ? 0 : r.next());
    uint8_t initialOut[12];
    std::memcpy(initialOut, out[0], 12);
    uint8_t* proc0 = scene.proc[0];
    if (getenv("RT_DEBUG")) std::fprintf(stderr, "case %ld kind %u type %u nq %u\n", i, kind, type, proc0[rt::off::kQueryCount]);
    calls[0].clear(), calls[1].clear();
    const uint64_t want = original(&proc0, type, kind, &direction, rec[0], flagByte, out[0]) & 0xff;
    const uint64_t got = rt::PickBySetup(scene.proc[1], type, kind, &direction, rec[1], flagByte, out[1], engine);
    ++t.cases, t.checks += 4;
    if (kind < 9) ++byKind[kind], returned[kind] += want;
    picked += std::memcmp(out[0], initialOut, 12) != 0;
    const bool bad = want != got || std::memcmp(rec[0], rec[1], 0x100) || std::memcmp(out[0], out[1], 12) ||
                     std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || calls[0].v != calls[1].v;
    if (bad) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld kind %u type %u: ret orig %llu port %llu\n", i, kind, type, (unsigned long long)want, (unsigned long long)got);
        int budget = 6;
        DiffReport("rec", rec[0], rec[1], 0x100, &budget);
        DiffReport("out", out[0], out[1], 12, &budget);
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (calls[0].v != calls[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", calls[0].v.size(), calls[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  by kind 0..8:");
  for (int k = 0; k < 9; ++k) std::printf(" %ld(%ld)", byKind[k], returned[k]);
  std::printf("; %ld cases where a pick was written\n", picked);
  return t.bad ? 1 : 0;
}
