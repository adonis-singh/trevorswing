// Oracle test of ButtonTapped 0x10569d0 (port/input/buttons.cpp) on random HeroButtonCache slots: blocked actions,
// slot indices past 0x40, consume, pending and cancelled presses, the down flag, hold times and release times around
// the window and maxHold boundaries, NaN times and windows. The original runs from Spider-Man2.exe with the input clock 0xc10e6f8 set; its
// hash map lookup 0x3093b20 is a stub returning the first slot with the hash, as the port's lookup does.
// Needs the game files. Usage: abilities_buttons_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdlib>
#include <cstring>

#include "msm2/buttons.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::input;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint32_t kSlots = 0x9d8, kStride = 0x78;

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  double uni(double a, double b) { return a + (b - a) * double(next() >> 11) * 0x1p-53; }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

alignas(16) ButtonCache g_cache;
const uint8_t* g_slot;

// 0x3093b20(map, hash): the map's entry, which points at the slot (its +0x00 is the slot index).
MSABI const void* s_lookup(const void*, uint32_t hash) {
  const uint32_t n = g_cache.get<uint32_t>(0x27e8);
  for (uint32_t i = 0; i < n; i++)
    if (g_cache.get<uint32_t>(kSlots + i * kStride + 0x20) == hash) {
      g_slot = g_cache.b + kSlots + i * kStride;
      return &g_slot;
    }
  return nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"abilities_buttons_oracle"};
  Rng r(1);
  o.exe.patch_jump(0x3093b20, (const void*)&s_lookup);
  auto o_tapped = o.fn<MSABI bool (*)(void*, uint32_t, float, float, bool, bool)>(0x10569d0);
  double* clock = reinterpret_cast<double*>(o.exe.base + 0xc10e6f8);
  const uint32_t hashes[] = {0xd69724b0, 0x514d1888, 0xcd07a28};
  int n_true = 0;
  for (int i = 0; i < n; ++i) {
    std::memset(g_cache.b, 0, sizeof g_cache.b);
    const double now = r.uni(0, 1000);
    const uint32_t slots = 1 + uint32_t(r.next() % 3);
    g_cache.set<uint32_t>(0x27e8, slots);
    g_cache.set<uint32_t>(0x58, r.chance(97) ? slots : 0);
    for (uint32_t j = 0; j < slots; j++) {
      const uint32_t s = kSlots + j * kStride;
      g_cache.set<uint32_t>(s, r.chance(97) ? j : 0x40 + uint32_t(r.next() % 4));
      g_cache.set<uint32_t>(s + 0x20, hashes[(j + r.next() % 2) % 3]);
      const double down = now - r.uni(0, 2);
      g_cache.set<double>(s + 0x48, down);
      g_cache.set<double>(s + 0x40, r.chance(70) ? down - r.uni(0, 5) : r.chance(50) ? down : down + r.uni(0, 1));
      const double presses[] = {-1.0, -2.0, 0.0, -0.0, NAN};
      g_cache.set<double>(s + 0x50, r.chance(70) ? down : presses[r.next() % 5]);
      const float maxHold = 0.2f;
      const float hold = r.chance(3) ? NAN : r.chance(20) ? maxHold : r.chance(10) ? 0x1.99999ap-3f : float(r.uni(0, 0.5));
      g_cache.set<float>(s + 0x60, hold);
      g_cache.set<uint32_t>(s + 0x68, uint32_t(r.next() % 8));
      const double rel = r.chance(3) ? NAN : r.chance(20) ? now - double(0.2f) : r.chance(10) ? 1e30 : now - r.uni(0, 0.5);
      g_cache.set<double>(s + 0x58, rel);
    }
    const uint32_t blocked = r.chance(10) ? 1 : 0;
    g_cache.set<uint32_t>(0x27fc, blocked);
    g_cache.set<uint32_t>(0x27ec, hashes[r.next() % 3]);
    const uint32_t hash = r.chance(3) ? 0 : hashes[r.next() % 3];
    const float window = r.chance(3) ? NAN : r.chance(70) ? 0.2f : float(r.uni(0, 1));
    const float maxHold = r.chance(3) ? NAN : r.chance(70) ? 0.2f : float(r.uni(0, 1));
    const bool evenConsumed = r.chance(20), anyPress = r.chance(20);
    *clock = now;
    const bool want = o_tapped(&g_cache, hash, window, maxHold, evenConsumed, anyPress);
    const bool got = ButtonTapped(g_cache, hash, window, maxHold, evenConsumed, anyPress, now);
    k.eq_u32(got, want, "0x10569d0", i);
    n_true += want;
  }
  std::fprintf(stderr, "0x10569d0: %d cases, %d taps\n", n, n_true);
  return k.report();
}
