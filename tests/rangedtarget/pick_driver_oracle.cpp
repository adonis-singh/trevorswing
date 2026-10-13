// Oracle test of the per-type pick driver 0x10da470 (port/rangedtarget/driver.cpp PickType) from Spider-Man2.exe next to the port, on random
// scenes (scene.h) with random pick modes, stick state, persistent pick records and result slots. Everything below it runs for real in the
// original (the setups, 0x10d8bf0, the best-entry search and the score callbacks); the handle lookup 0x28a8970 and the actor position 0x378800
// are logging stubs over fake actors, and the exe's globals (view cone, blend byte, mode overrides) are set in the image and handed to the port.
// Compared: the whole processor image and the call logs. Usage: rangedtarget_pick_driver_oracle [cases] [seed]
#include "world.h"

using namespace rtest;
using namespace msm2;

using namespace rtest::world;
namespace {
struct CountingEngine : PortEngine {
  long scores = 0, finite = 0;
  void Score(uint64_t callback, uint8_t* p, rt::ScoreOut* out, const uint8_t* q, uint8_t* r) override {
    rt::Engine::Score(callback, p, out, q, r);
    ++scores;
    finite += out->score >= 0.0f && out->score < 1e29f;
  }
};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  Install(o);
  const auto original = o.fn<MSABI void (*)(uint8_t*, uint16_t, uint8_t, uint8_t, uint8_t)>(0x10da470);
  uint8_t* const image = reinterpret_cast<uint8_t*>(o.exe.base);
  CountingEngine engine;
  Tally t{"pick driver 0x10da470"};
  long handled = 0, gated = 0, slotChanged = 0, recordChanged = 0, withMode[4] = {};
  alignas(16) static uint8_t before[rt::kProcessorSize];
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    const uint16_t type = uint16_t(r.u(13));
    Both<uint16_t>(0xa194, uint16_t(r.chance(85) ? r.next() | (1u << type) : r.next() & ~(1u << type)));
    Both<uint8_t>(0x9fd8, uint8_t(r.chance(75) ? r.next() & ~0xcu : r.next()));
    Both<uint8_t>(0xa068, uint8_t(r.next()));
    if (r.chance(5)) Both<float>(0x9fec, 0.0001f);  // exactly the stick threshold of the narrow picks (0x38d1b717)
    const bool mostlyThree = r.chance(30);
    for (int k = 0; k < 13; ++k) {
      Both<int32_t>(0xd7f8 + 4 * k, int32_t(mostlyThree && r.chance(50) ? 3 : r.chance(95) ? r.u(9) : r.next()));
      Both<int32_t>(0xd82c + 4 * k, int32_t(mostlyThree && r.chance(50) ? 3 : r.chance(95) ? r.u(9) : r.next()));
      Both<int32_t>(0xd860 + 4 * k, int32_t(r.chance(80) ? r.u(2) : r.u(4)));
      uint8_t rec[0xe0];
      for (auto& b : rec) b = uint8_t(r.next());
      rec[0x7b] = uint8_t(r.chance(80) ? r.u(2) : r.u(5));  // an index past the instance-type array reads garbage exponents
      put<uint32_t>(rec + 0x10, r.chance(50) ? get<uint32_t>(scene.proc[0] + rt::off::kCandidates + 0x24) : r.u(6));
      Both(0xd898 + size_t(k) * 0xe0, rec, 0xe0);
      uint8_t res[12];
      for (auto& b : res) b = uint8_t(r.next());
      if (r.chance(75)) put<uint32_t>(res, 0);  // no previous pick: the driver tries its setups only then
      Both(0xe3f8 + size_t(k) * 12, res, 12);
    }
    rt::PickGlobals& g = engine.globals;
    for (int k = 0; k < 4; ++k) g.viewCone.f[k] = (k % 2 ? 1.0f : -1.0f) * r.f(0.2f, 1.5f);
    for (int k = 0; k < 4; ++k) put<float>(image + 0x99e78f0 + 4 * k, g.viewCone.f[k]);
    g.aimViewBlend = uint8_t(r.u(3) ? r.u(2) : r.next());
    g.overrideType = r.chance(60) ? type : r.u(13);
    g.overrideModeA = r.chance(70) ? 0 : int32_t(r.u(9));
    g.overrideModeB = r.chance(70) ? 0 : int32_t(r.u(9));
    image[0x99e7970] = g.aimViewBlend;
    put<uint32_t>(image + 0x99e7974, g.overrideType);
    put<int32_t>(image + 0xb223088, g.overrideModeA);
    put<int32_t>(image + 0xb22308c, g.overrideModeB);
    const uint8_t a = r.chance(95) ? uint8_t(r.u(2)) : uint8_t(r.next());
    const uint8_t b = r.chance(95) ? uint8_t(r.u(2)) : uint8_t(r.next());
    const uint8_t mode = r.chance(92) ? uint8_t(r.u(2)) : uint8_t(3 + r.u(250));
    std::memcpy(before, scene.proc[0], sizeof before);
    calls[0].clear(), calls[1].clear();
    original(scene.proc[0], type, a, b, mode);
    rt::PickType(scene.proc[1], type, a, b, mode, engine);
    ++t.cases, t.checks += 2;
    ++withMode[mode < 3 ? mode : 3];
    gated += (get<uint16_t>(before + 0xa194) >> type) & 1;
    handled += get<uint32_t>(scene.proc[0] + 0xe3f8 + 12 * type) != 0 && (get<uint16_t>(before + 0xa194) >> type & 1);
    slotChanged += std::memcmp(before + 0xe3f8 + 12 * type, scene.proc[0] + 0xe3f8 + 12 * type, 12) != 0;
    recordChanged += std::memcmp(before + 0xd898 + 0xe0 * type, scene.proc[0] + 0xd898 + 0xe0 * type, 0xe0) != 0;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || calls[0].v != calls[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld type %u a %u b %u mode %u\n", i, type, a, b, mode);
        int budget = 8;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (calls[0].v != calls[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", calls[0].v.size(), calls[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld score callbacks, %ld finite\n", engine.scores, engine.finite);
  std::printf("  %ld cases ended with a nonzero result handle;\n  %ld cases passed the type gate, %ld changed the result slot, %ld changed the stored record; mode 0 / 1 / 2 / other: %ld %ld %ld %ld\n", handled, gated,
              slotChanged, recordChanged, withMode[0], withMode[1], withMode[2], withMode[3]);
  return t.bad ? 1 : 0;
}
