// Oracle test of stage 9 0x10e4e90 (port/rangedtarget/stage9.cpp PickAll) from Spider-Man2.exe next to the port: the result slots slide, the records
// clear, and the picks of every type run in the original's order (the per-type driver 0x10da470, the traversal strike pick, the thrown-object pick,
// the takedown pick) over random scenes (world.h). Aim modes 1 and 2 (0x10daec0 / 0x10dba30) are not ported and are not generated. Compared: the whole
// processor image and the call logs. Usage: rangedtarget_pick_all_oracle [cases] [seed]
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
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10e4e90);
  PortEngine engine;
  Tally t{"stage 9 pick all 0x10e4e90"};
  long picks[13] = {};
  alignas(16) static uint8_t before[rt::kProcessorSize];
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    RandomizePicks(r, r.chance(60) ? 0 : int32_t(3 + r.u(4)));
    RandomizeGlobals(o, engine, r, uint16_t(r.u(13)));
    std::memcpy(before, scene.proc[0], sizeof before);
    calls[0].clear(), calls[1].clear();
    original(scene.proc[0]);
    rt::PickAll(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    for (int k = 0; k < 13; ++k) picks[k] += get<uint32_t>(scene.proc[0] + 0xe3f8 + 12 * k) != 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || calls[0].v != calls[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 10;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (calls[0].v != calls[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", calls[0].v.size(), calls[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  cases ending with a result handle, per pick type 0..12:");
  for (long p : picks) std::printf(" %ld", p);
  std::printf("\n");
  return t.bad ? 1 : 0;
}
