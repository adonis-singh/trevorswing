// Oracle test of port/rangedtarget/biases.cpp: stage 8 0x10e43e0 (the per-query bias records) from Spider-Man2.exe next to the port, on random scenes (scene.h) whose
// HeightData entries (selection +0x178) get random corner and band values, with the candidates' bias components behind the logging stub of 0x29bd7b0.
// Compared: the whole processor image and the call logs. Usage: rangedtarget_biases_oracle [cases] [seed]
#include "scene.h"

using namespace rtest;
using namespace msm2;

namespace {
Log g_log[2];
alignas(16) uint8_t g_comp[4][0x120];
int g_compOf[0x40];

MSABI uint8_t* s_comp(const uint32_t* h) {
  g_log[0].put(*h);
  const int i = g_compOf[*h & 0x3f];
  return i ? g_comp[i - 1] : nullptr;
}
struct PortEngine : rt::Engine {
  uint64_t ComponentFromHandle(uint32_t h) override {
    g_log[1].put(h);
    const int i = g_compOf[h & 0x3f];
    return i ? uint64_t(g_comp[i - 1]) : 0;
  }
  bool ComponentFlags(uint64_t c, uint32_t mask) override { return (get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + 0x98) & mask) != 0; }
};

// A HeightData corner pair: mostly ordered ascending, sometimes inverted or degenerate.
void Corners(Rng& r, uint8_t* h, size_t at) {
  float a = r.f(-1, 2), b = r.f(-1, 2), c = r.f(-1, 2), d = r.f(-1, 2);
  if (r.chance(50)) std::tie(a, b, c, d) = std::tuple(std::min(a, b), std::max(a, b), std::min(c, d), std::max(c, d));
  if (r.chance(10)) b = a;
  if (r.chance(10)) c = d;
  put<float>(h + at, a), put<float>(h + at + 4, b), put<float>(h + at + 8, c), put<float>(h + at + 12, d);
}

void RandomHeight(Rng& r, uint8_t* cfg) {
  for (int e = 0; e < 3; ++e) {
    uint8_t* h = cfg + 0x178 + 0xf8 * e;
    for (int b = 0; b < 0xf8; b += 8) put<uint64_t>(h + b, r.next());
    put<float>(h + 8, r.f(-1, 2));
    const float lo = r.f(-40, 40);
    put<float>(h + 0x28, lo), put<float>(h + 0x2c, r.chance(15) ? lo : lo + r.f(0, 60));
    put<float>(h + 0x30, r.f(-40, 40)), put<float>(h + 0x34, r.chance(15) ? get<float>(h + 0x30) : get<float>(h + 0x30) + r.f(-30, 60));
    Corners(r, h, 0x40);
    Corners(r, h, 0x58);
    for (size_t o : {0x70, 0x74, 0x78, 0x88, 0x8c, 0x90, 0xb0, 0xb4, 0xb8, 0xd0, 0xd4, 0xd8, 0xf0, 0xf4, 0xf8 - 4}) put<float>(h + o, r.f(-1, 2));
    put<float>(h + 0x9c, r.f(-2, 2)), put<float>(h + 0xc4, r.f(-2, 2)), put<float>(h + 0xe4, r.f(-2, 2));
    for (size_t o : {0x98, 0xa0, 0xc0, 0xe0}) h[o] = r.chance(60);
  }
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_comp));
  const uint8_t* image = reinterpret_cast<const uint8_t*>(o.exe.base);
  const std::pair<uint32_t, uint32_t> constants[] = {{0x530c2a0, 0x42652ee0}, {0x52f7dd4, 0x38d1b717}, {0x52f5cb8, 0x3f800000}, {0x52f7df0, 0x3f000000}, {0x52f5cbc, 0xbf800000}, {0x5325090, 0x3f733333}};
  for (auto [rva, bits] : constants)
    if (get<uint32_t>(image + rva) != bits) {
      std::fprintf(stderr, "constant at 0x%x is %08x, not %08x\n", rva, get<uint32_t>(image + rva), bits);
      return 2;
    }
  const auto original = o.fn<MSABI void (*)(uint8_t*)>(0x10e43e0);
  PortEngine engine;
  Scene& scene = *new Scene;
  Tally t{"stage 8 biases 0x10e43e0"};
  long touched = 0, lowered[3] = {};
  for (long i = 0; i < n; ++i) {
    scene.Randomize(r, r.chance(10) ? 0 : int(r.chance(80) ? 1 + r.u(8) : r.u(0xc1)));
    uint8_t* const p = scene.proc[0];
    RandomHeight(r, scene.cfg);
    for (auto& c : g_comp)
      for (int b = 0; b < 0x120; ++b) c[b] = uint8_t(r.next());
    for (int h = 0; h < 0x40; ++h) g_compOf[h] = r.chance(70) ? 1 + int(r.u(4)) : 0;
    put<float>(p + 0x9f50, r.f(-2, 2));
    put<float>(p + 0x9f98, r.f(-1, 2));
    p[0x9fd8] = r.chance(50) ? 0 : uint8_t(r.next());
    p[0x9fd9] = uint8_t(r.next());
    for (int k = 0; k < 8; ++k) {
      uint8_t* c = p + rt::off::kCandidates + size_t(k) * rt::kCandidateStride;
      put<uint32_t>(c + 0x18, r.u(0x40));
      put<uint16_t>(c + 0x2e, uint16_t(r.next()));
    }
    for (int j = 0; j < 0xc0; ++j) {
      uint8_t* q = p + rt::off::kQueries + size_t(j) * rt::kQueryStride;
      put<float>(q + 0x24, r.f(-2, 2));
      put<float>(q + 0x2c, r.f(0, 1));
      put<float>(q + 0x20, r.f(-1.5f, 1.5f));
      put<float>(q + 0x30, r.f(-1, 2));
      put<float>(q + 0xc, r.f(-5, 5));
    }
    put<float>(p + 0x9ef4, r.f(-5, 5));
    std::memcpy(scene.proc[1], p, sizeof scene.proc[0]);
    g_log[0].clear(), g_log[1].clear();
    original(scene.proc[0]);
    rt::BiasStage(scene.proc[1], engine);
    ++t.cases, t.checks += 2;
    for (int j = 0; j < 0x80 * 6; ++j)
      if (get<uint32_t>(scene.proc[0] + 0xcc00 + 4 * j) != 0) {
        ++touched;
        break;
      }
    lowered[(p[0x9fd8] & 0xd) ? 2 : (p[0x9fd9] & 2) ? 1 : 0] += 1;
    if (std::memcmp(scene.proc[0], scene.proc[1], rt::kProcessorSize) || g_log[0].v != g_log[1].v) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld\n", i);
        int budget = 10;
        DiffReport("proc", scene.proc[0], scene.proc[1], rt::kProcessorSize, &budget);
        if (g_log[0].v != g_log[1].v) std::fprintf(stderr, "  call logs differ (%zu vs %zu bytes)\n", g_log[0].v.size(), g_log[1].v.size());
      }
    }
  }
  t.report();
  std::printf("  %ld cases with a nonzero bias record; hero modes 0 / 1 / 2 (by flags): %ld / %ld / %ld\n", touched, lowered[0], lowered[1], lowered[2]);
  return t.bad ? 1 : 0;
}
