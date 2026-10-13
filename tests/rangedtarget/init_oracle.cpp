// Oracle test of port/rangedtarget/init.cpp: the processor's constructor 0x10d8490 followed by its activation 0x10d7e90 (with the candidate reset 0x10dcfc0) from
// Spider-Man2.exe next to InitProcessor, on byte-identical images full of random bytes (so a missed store shows). The activation's engine calls (the cache lookup 0xf230a0,
// the default selection 0x1f6dc10, the handle map's set-up 0x3095330 and clear 0x3096cd0, the collider component 0x28a42c0, the batch registration 0x29b9ef0, the
// component base's field constructor 0x2d695d0, 0x3093290) are patched to no-ops (the lookup returns the case's cache); the hold timer helper and the vector constructors
// run for real; the two image clock doubles are set per case. Compared: the processor image outside the places the port leaves out (the vtable pointers and the handle map,
// see init.cpp) and the cache. Usage: rangedtarget_init_oracle [cases] [seed]
#include "rt_oracle.h"

using namespace rtest;
using namespace msm2;

namespace {
alignas(16) uint8_t g_img[2][rt::kProcessorSize];
alignas(16) uint8_t g_cache[2][0x300];
uint8_t* g_cacheForOriginal = g_cache[0];
MSABI uint8_t* s_cache(uint8_t*) { return g_cacheForOriginal; }
MSABI void s_nop() {}

struct InitEngine : rt::Engine {
  uint64_t base = 0;
  double ClockB() override { return get<double>(reinterpret_cast<const uint8_t*>(base + 0xc10e6f8)); }
  double GameClock() override { return get<double>(reinterpret_cast<const uint8_t*>(base + 0xc10e6e0)); }
};

// The bytes a comparison skips: the vtable pointers and the handle map.
bool Skipped(size_t i) {
  if (i < 8) return true;                              // the component's vtable
  if (i >= 0x80 && i < 0x5b0) return true;             // the handle map (header and tables)
  if (i >= 0x20 && i < 0x44) return true;              // the base's field constructor (a no-op here)
  if (i >= 0xa1a0 && i < 0xa1a8) return true;          // the ranges' vtable
  if (i >= 0xcbf8 && i < 0xcbf8 + 0x18 * 0x80 && (i - 0xcbf8) % 0x18 < 8) return true;  // the bias records' vtables
  if (i >= 0xe570 && i < 0xe578) return true;         // the yank scoring's vtable
  if (i >= 0xe598 && i < 0xe5a0) return true;         // its remap's vtable
  return false;
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.set_import("vcruntime140.dll!memset", reinterpret_cast<void*>(o.ucrt.export_va("memset")));
  o.exe.patch_jump(0xf230a0, (const void*)&s_cache);
  for (uint32_t rva : {0x1f6dc10u, 0x3095330u, 0x3096cd0u, 0x28a42c0u, 0x29b9ef0u, 0x2d695d0u, 0x3093290u}) o.exe.patch_jump(rva, (const void*)&s_nop);
  const auto ctor = o.fn<MSABI void (*)(uint8_t*)>(0x10d8490);
  const auto activate = o.fn<MSABI void (*)(uint8_t*)>(0x10d7e90);
  InitEngine engine;
  engine.base = o.exe.base;
  Tally t{"processor init 0x10d8490 + 0x10d7e90"};
  for (long i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof g_img[0]; b += 8) put<uint64_t>(g_img[0] + b, r.next());
    for (size_t b = 0; b < sizeof g_cache[0]; b += 8) put<uint64_t>(g_cache[0] + b, r.next());
    std::memcpy(g_img[1], g_img[0], sizeof g_img[0]);
    std::memcpy(g_cache[1], g_cache[0], sizeof g_cache[0]);
    const double now = r.uni(0, 20);
    o.exe.ref<double>(0xc10e6e0) = now;
    o.exe.ref<double>(0xc10e6f8) = r.chance(50) ? now : r.uni(0, 20);
    // the component's owner actor (+0x10) is a constructor argument of the engine: the original reads it for the cache lookup only
    ctor(g_img[0]);
    activate(g_img[0]);
    rt::InitProcessor(g_img[1], g_cache[1], engine);
    // the original stored the pointers of its own cache buffer; the port the pointers of its own
    put<uint64_t>(g_img[0] + 0x48, 0), put<uint64_t>(g_img[1] + 0x48, 0);
    put<uint64_t>(g_cache[0] + 0x138, 0), put<uint64_t>(g_cache[1] + 0x138, 0);
    ++t.cases, t.checks += 2;
    bool bad = std::memcmp(g_cache[0], g_cache[1], sizeof g_cache[0]) != 0;
    size_t first = 0;
    for (size_t k = 0; k < sizeof g_img[0] && !bad; ++k)
      if (!Skipped(k) && g_img[0][k] != g_img[1][k]) bad = true, first = k;
    if (bad) {
      ++t.bad;
      if (t.shown++ < 4) {
        std::fprintf(stderr, "case %ld: first image difference at +0x%zx\n", i, first);
        int budget = 12;
        for (size_t k = 0; k < sizeof g_img[0] && budget > 0; ++k)
          if (!Skipped(k) && g_img[0][k] != g_img[1][k]) {
            std::fprintf(stderr, "  +0x%zx orig %02x port %02x\n", k, g_img[0][k], g_img[1][k]);
            --budget;
          }
        DiffReport("cache", g_cache[0], g_cache[1], sizeof g_cache[0], &budget);
      }
    }
  }
  t.report();
  return t.bad ? 1 : 0;
}
