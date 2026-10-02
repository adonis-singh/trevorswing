// Oracle test of 0x29decf0 (an action's bound sources held above a threshold over a time window; the free-run
// mount 0x1113130 asks it for kSprint with (0, 0.4, 0, 0.2, 0.2)) and 0x29deee0 (a press inside the window; the
// sprint mount driver asks it with (0, window, 0, 0.2, 0.2)) and 0x29df0e0 (a release inside the window; the ground
// jump asks it for kJump with (0, 0.05, 0, 0.2, 0.2) while charged): the original machine code (Spider-Man2.exe at
// 0x140000000) with a stand-in input context (vf0 hands out the sources, +0x2e0 the frame-dt ring) against
// msm2::input::HeldAbove, PressedIn and ReleasedIn per source on the same random histories, rings and parameters.
//
//   input_held_oracle [cases]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "msm2/input.h"
#include "pe.h"

using namespace msm2::input;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";

pe::Image g_exe;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  int below(int n) { return int(next() % uint64_t(n)); }
};

// A source value: mostly a trigger (0, 1 or between), sometimes negative, tiny or NaN.
float value(Rng& r) {
  switch (r.below(10)) {
    case 0: return 0.0f;
    case 1: return -r.uni(0.0f, 1.0f);
    case 2: return r.uni(0.0f, 1e-6f);
    case 3: return __builtin_nanf("");
    case 4:
    case 5: return 1.0f;
    default: return r.uni(0.0f, 1.0f);
  }
}

uint32_t state(Rng& r) {
  const int k = r.below(10);
  return k < 6 ? 0u : k < 9 ? 1u : uint32_t(r.next());
}

// One input source as the game lays it out: history at +8 (state +8, previous state +0xc, value +0x10, previous
// +0x14, ring +0x18); the ring header (capacity, count, head) then (value, state) pairs.
struct GameSource {
  alignas(8) uint8_t b[0x20] = {};
  std::vector<uint8_t> ring;
};

constexpr int kMaxSources = 3;
struct Ctx {
  const void* vt;
  uint8_t pad[0x2d8];
  int32_t dtSize;  // +0x2e0
  int32_t _2e4;
  int32_t dtHead;  // +0x2e8
  int32_t _2ec;
  const float* dts;  // +0x2f0
};
static_assert(offsetof(Ctx, dtSize) == 0x2e0 && offsetof(Ctx, dtHead) == 0x2e8 && offsetof(Ctx, dts) == 0x2f0);

struct Case {
  int sources = 0;
  GameSource src[kMaxSources];
  const void* binding = nullptr;
} g_case;

MSABI int s_sources(void*, const void* binding, void** out, int max, uint8_t flag) {
  if (binding != g_case.binding || max != 16 || flag != 1) std::abort();
  for (int i = 0; i < g_case.sources; i++) out[i] = &g_case.src[i];
  return g_case.sources;
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 2000000;
  std::string home = getenv("HOME");
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });
  thread_setup();
  using Fn = MSABI bool (*)(void*, const void*, const float*);
  const Fn origHeld = (Fn)RVA(0x29decf0);
  const Fn origPressed = (Fn)RVA(0x29deee0);
  const Fn origReleased = (Fn)RVA(0x29df0e0);
  const void* vt[1] = {(const void*)&s_sources};
  static Ctx ctx;
  ctx.vt = vt;
  Rng r(1);
  uint64_t checked = 0, failed = 0, held = 0, pressed = 0, released = 0, multi = 0;
  std::vector<float> dts;
  std::vector<std::vector<float>> portRings(kMaxSources);
  for (long n = 0; n < cases; n++) {
    // Frame-dt ring (300 in the game; smaller ones wrap more).
    ctx.dtSize = r.chance(70) ? 300 : 1 + r.below(12);
    ctx.dtHead = r.below(ctx.dtSize);
    dts.resize(ctx.dtSize);
    for (float& d : dts) d = r.chance(90) ? r.uni(0.008f, 0.05f) : (r.chance(50) ? 0.0f : r.uni(0.0f, 0.5f));
    ctx.dts = dts.data();
    g_case.sources = r.chance(85) ? 1 : r.below(kMaxSources + 1);
    multi += g_case.sources > 1;
    History hs[kMaxSources];
    Ring rings[kMaxSources];
    for (int s = 0; s < g_case.sources; s++) {
      GameSource& gs = g_case.src[s];
      const float v = value(r), prev = value(r);
      std::memcpy(gs.b + 0x10, &v, 4);
      std::memcpy(gs.b + 0x14, &prev, 4);
      const uint32_t st = state(r), prevSt = state(r);
      std::memcpy(gs.b + 0x8, &st, 4);
      std::memcpy(gs.b + 0xc, &prevSt, 4);
      const bool hasRing = r.chance(90);
      uint64_t ringAddr = 0;
      hs[s] = {v, prev, nullptr, st, prevSt};
      if (hasRing) {
        const int cap = r.chance(70) ? 60 : 1 + r.below(8);
        const int count = r.chance(70) ? cap : r.below(cap + 1);
        const int head = r.below(cap);
        gs.ring.assign(0xc + size_t(cap) * 8, 0);
        std::memcpy(gs.ring.data(), &cap, 4);
        std::memcpy(gs.ring.data() + 4, &count, 4);
        std::memcpy(gs.ring.data() + 8, &head, 4);
        // A held run of random length, then other values.
        const int run = r.below(cap + 1);
        portRings[s].assign(size_t(cap) * 2, 0.0f);
        for (int i = 0; i < cap; i++) {
          const float x = i < run ? 1.0f : value(r);
          const int j = (head - i + cap) % cap;
          const uint32_t xs = state(r);
          std::memcpy(gs.ring.data() + 0xc + size_t(j) * 8, &x, 4);
          std::memcpy(gs.ring.data() + 0x10 + size_t(j) * 8, &xs, 4);
          portRings[s][size_t(j) * 2] = x;
          portRings[s][size_t(j) * 2 + 1] = __builtin_bit_cast(float, xs);
        }
        ringAddr = (uint64_t)gs.ring.data();
        rings[s] = {cap, count, head, portRings[s].data()};
        hs[s].ring = &rings[s];
      }
      std::memcpy(gs.b + 0x18, &ringAddr, 8);
    }
    float p[5];
    switch (r.below(5)) {
      case 0: p[0] = 0.0f, p[1] = 0.4f, p[2] = 0.0f; break;  // the mount's
      case 4: p[0] = 0.0f, p[1] = 0.05f, p[2] = 0.0f; break;  // the ground jump's
      case 1: p[0] = r.uni(-1.0f, 1.0f), p[1] = r.uni(0.0f, 1.5f), p[2] = 0.0f; break;
      case 2: p[0] = r.uni(0.0f, 0.5f), p[1] = r.chance(30) ? 0.0f : r.uni(0.0f, 1.0f), p[2] = r.uni(0.0f, 0.6f); break;
      default: p[0] = 0.0f, p[1] = r.uni(0.0f, 0.2f), p[2] = r.chance(50) ? 0.0f : r.uni(-0.1f, 0.1f); break;
    }
    p[3] = 0.2f, p[4] = 0.2f;
    g_case.binding = &dts;
    const DtRing dr{ctx.dtSize, ctx.dtHead, dts.data()};
    bool wantHeld = false, wantPressed = false, wantReleased = false;
    for (int s = 0; s < g_case.sources; s++) {
      wantHeld = wantHeld || HeldAbove(hs[s], dr, p);
      wantPressed = wantPressed || PressedIn(hs[s], dr, p);
      wantReleased = wantReleased || ReleasedIn(hs[s], dr, p);
    }
    const bool gotHeld = origHeld(&ctx, g_case.binding, p);
    const bool gotPressed = origPressed(&ctx, g_case.binding, p);
    const bool gotReleased = origReleased(&ctx, g_case.binding, p);
    checked += 3;
    held += gotHeld;
    pressed += gotPressed;
    released += gotReleased;
    if (gotReleased != wantReleased && failed++ < 10)
      std::fprintf(stderr, "case %ld released: exe %d port %d (sources %d, p %a %a %a)\n", n, gotReleased,
                   wantReleased, g_case.sources, p[0], p[1], p[2]);
    if (gotHeld != wantHeld && failed++ < 10)
      std::fprintf(stderr, "case %ld held: exe %d port %d (sources %d, p %a %a %a)\n", n, gotHeld, wantHeld,
                   g_case.sources, p[0], p[1], p[2]);
    if (gotPressed != wantPressed && failed++ < 10)
      std::fprintf(stderr, "case %ld pressed: exe %d port %d (sources %d, p %a %a %a)\n", n, gotPressed, wantPressed,
                   g_case.sources, p[0], p[1], p[2]);
  }
  std::printf("%llu cases (%llu held, %llu pressed, %llu released, %llu with several sources)\n",
              (unsigned long long)(checked / 3), (unsigned long long)held, (unsigned long long)pressed,
              (unsigned long long)released, (unsigned long long)multi);
  std::printf("input_held_oracle: %llu checks, %llu mismatches -> %s\n", (unsigned long long)checked,
              (unsigned long long)failed, failed ? "FAIL" : "PASS");
  return failed ? 1 : 0;
}
