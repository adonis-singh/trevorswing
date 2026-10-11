// Oracle test of the thrown-object pick 0x10dc6d0 (port/rangedtarget/thrown.cpp PickThrownObject) from Spider-Man2.exe next to the port, on random
// scenes (world.h) with random held-target / stick / cone state. The stick turn 0x10d9780, the angle regions, Atan2, Normalize, AngleXZ, the
// best-entry search and the aim-mode score callback run for real in the original; the handle lookup, the bone position 0x36b0b70 and the stick
// direction 0x14144e4f0 are logging stubs (world.h). Compared: the whole processor image and the call logs. Usage: rangedtarget_pick_thrown_oracle [cases] [seed]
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
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10dc6d0);
  PortEngine engine;
  Tally t{"thrown object pick 0x10dc6d0"};
  long ran = 0, picked = 0, toward = 0, stickAt = 0;
  alignas(16) static uint8_t before[rt::kProcessorSize];
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    RandomizePicks(r, 0);
    Both<uint16_t>(0xa194, uint16_t(r.chance(90) ? 0x10 : 0));  // the type 4 gate
    RandomizeGlobals(o, engine, r, 4);
    std::memcpy(before, scene.proc[0], sizeof before);
    calls[0].clear(), calls[1].clear();
    original(scene.proc[0]);
    rt::PickThrownObject(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    ran += (before[0xa194] & 0x10) != 0;
    picked += std::memcmp(before + 0xe568, scene.proc[0] + 0xe568, 8) != 0;
    toward += calls[0].v.size() > 0;
    for (size_t k = 0; k + 4 <= calls[0].v.size(); k += 4) stickAt += get<uint32_t>(calls[0].v.data() + k) == kStickAt && false;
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
  std::printf("  %ld cases passed the gate, %ld changed the held target / joint, %ld made engine calls\n", ran, picked, toward);
  (void)stickAt;
  return t.bad ? 1 : 0;
}
