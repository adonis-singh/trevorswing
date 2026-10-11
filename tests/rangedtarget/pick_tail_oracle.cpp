// Oracle test of the small stage 9 drivers 0x10dce10 (traversal strike pick, port PickTraversalStrike) and 0x10dc620 (takedown pick, PickTakedown)
// from Spider-Man2.exe next to the port, on random scenes (world.h). The handle lookups 0x28a8970 / 0x29bd7b0 are logging stubs over fake actors and
// components (flag words +0x108 / +0x10c); the takedown pick runs the setup 0x10e1f90, the best-entry search and the score callback for real.
// Compared: the whole processor image and the call logs. Usage: rangedtarget_pick_tail_oracle [cases] [seed]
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
  const auto strike = o.fn<MSABI void (*)(uint8_t*)>(0x10dce10);
  const auto takedown = o.fn<MSABI void (*)(uint8_t*)>(0x10dc620);
  PortEngine engine;
  Tally t[2] = {{"traversal strike pick 0x10dce10"}, {"takedown pick 0x10dc620"}};
  long changed[2] = {};
  alignas(16) static uint8_t before[rt::kProcessorSize];
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    const int which = int(r.u(2));
    RandomizePicks(r, which ? int32_t(r.chance(30) ? 0 : r.chance(50) ? 2 : 3 + r.u(3)) : 0);
    Both<uint16_t>(0xa194, uint16_t(r.next() | (which ? 0x40 : 4)));
    if (r.chance(15)) Both<uint16_t>(0xa194, uint16_t(r.next() & ~(which ? 0x40 : 4)));
    if (which == 0) {
      Both<uint32_t>(0xe3f8 + 12, r.chance(25) ? 0 : r.u(6));  // the web strike's pick
    } else {
      RandomizeGlobals(o, engine, r, 6);
    }
    std::memcpy(before, scene.proc[0], sizeof before);
    calls[0].clear(), calls[1].clear();
    if (which == 0) {
      strike(scene.proc[0]);
      rt::PickTraversalStrike(scene.proc[1], engine);
      changed[0] += std::memcmp(before + 0xe410, scene.proc[0] + 0xe410, 12) != 0;
    } else {
      takedown(scene.proc[0]);
      rt::PickTakedown(scene.proc[1], engine);
      changed[1] += std::memcmp(before + 0xe440, scene.proc[0] + 0xe440, 12) != 0;
    }
    ++t[which].cases, t[which].checks += 2;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || calls[0].v != calls[1].v) {
      ++t[which].bad;
      if (t[which].shown++ < 4) {
        std::fprintf(stderr, "%s case %ld\n", t[which].name, i);
        int budget = 8;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (calls[0].v != calls[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", calls[0].v.size(), calls[1].v.size());
      }
    }
  }
  t[0].report();
  t[1].report();
  std::printf("  %ld strike cases changed the type 2 result, %ld takedown cases changed the type 6 result\n", changed[0], changed[1]);
  return t[0].bad + t[1].bad ? 1 : 0;
}
