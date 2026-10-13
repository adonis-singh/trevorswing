// Oracle test of WallWindowStep (port/botstate/wall_setup.cpp): the head of BehaviorBotReactGraph's update 0x4a84d0(behavior, dt) from Spider-Man2.exe next to the
// port. The reaction's kind (+0x34) is one the update's switch does nothing for (7, 10, 11, 22, 23, 25, 27, 33 .. 43, or above 44) and the state test 0x327c3a0
// after the switch is a stub answering 0, so the original runs its countdown and returns. Compared: the behavior's bytes.
// Usage: botstate_wall_window_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wall_hit.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::botstate;

namespace {
struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
constexpr size_t kBehavior = 0x500;
alignas(16) uint8_t g_b[2][kBehavior];
long g_asked = 0;
MSABI uint8_t s_stateFailed(const uint8_t* b) {
  if (b != g_b[0]) std::abort();
  ++g_asked;
  return 0;
}
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
float Pick(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 0.1f, 1.0f / 60.0f, 1.0f / 30.0f, -1.0f, NAN, INFINITY};
  return r.chance(25) ? k[r.u(8)] : r.chance(15) ? r.uni(-0.2f, 0.0f) : r.uni(0.0f, 0.2f);
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x327c3a0, (const void*)&s_stateFailed);
  const auto update = o.fn<MSABI void (*)(uint8_t*, float)>(0x4a84d0);
  long bad = 0, shown = 0, delayed = 0, counted = 0, spent = 0, idle = 0;
  static const int8_t kinds[] = {7, 10, 11, 22, 23, 25, 27, 33, 34, 36, 37, 38, 39, 40, 41, 42, 43, 45, 46, 100, -1, -128};
  for (long i = 0; i < n; ++i) {
    for (size_t k = 0; k < kBehavior; k += 8) Set<uint64_t>(g_b[0], k, r.next());
    g_b[0][0x34] = uint8_t(kinds[r.u(sizeof kinds)]);
    const float delay = Pick(r), left = Pick(r), dt = r.chance(60) ? 1.0f / 60.0f : Pick(r);
    Set<float>(g_b[0], 0x3b4, delay), Set<float>(g_b[0], 0x3b8, left);
    std::memcpy(g_b[1], g_b[0], kBehavior);
    update(g_b[0], dt);
    WallWindowStep(g_b[1], dt);
    float d1, l1;
    std::memcpy(&d1, g_b[0] + 0x3b4, 4), std::memcpy(&l1, g_b[0] + 0x3b8, 4);
    if (delay > dt || !(dt >= 0.0f)) ++delayed;
    else if (left > dt) ++counted;
    else if (left > 0.0f) ++spent;
    else ++idle;
    if (std::memcmp(g_b[0], g_b[1], kBehavior)) {
      ++bad;
      if (shown++ < 5) {
        float d2, l2;
        std::memcpy(&d2, g_b[1] + 0x3b4, 4), std::memcpy(&l2, g_b[1] + 0x3b8, 4);
        std::fprintf(stderr, "case %ld: delay %g window %g dt %g -> orig %g %g, port %g %g\n", i, delay, left, dt, d1, l1, d2, l2);
      }
    }
  }
  std::printf("wall window countdown (0x4a84d0's head): %ld cases, %ld mismatches (the delay running %ld, the window counted down %ld, spent %ld, nothing left %ld; the original reached its "
              "tail %ld times)\n", n, bad, delayed, counted, spent, idle, g_asked);
  return bad || g_asked != n ? 1 : 0;
}
