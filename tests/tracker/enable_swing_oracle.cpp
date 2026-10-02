// Oracle test of the tracker's EnableSwingEvent handler 0xf30aa0 (port/tracker/timers.cpp OnEnableSwingEvent): the
// original from Spider-Man2.exe on random trackers whose cache (+0x48) holds a lock object (+0x60) that records its
// release calls (vf11), against the port. EnableType is kAll, kRePressOnly or random; the timers +0x3c8..+0x3e4 are
// drawn from -1, 0, small positives, negatives and NaN. Compares the tracker (0x780 bytes) byte for byte and the
// releases (index, set) in order. Needs the game files.
// Usage: tracker_enable_swing_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/tracker_timers.h"
#include "oracle.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float timer() {
    switch (next() % 6) {
      case 0: return -1.0f;
      case 1: return 0.0f;
      case 2: return float(next() % 1000) * 1e-3f;
      case 3: return -float(next() % 4000) * 1e-3f;
      case 4: return std::nanf("");
      default: return float(next() % 100000) * 1e-3f;
    }
  }
};

std::vector<uint32_t> g_exeReleases;
MSABI void s_release(void*, uint32_t index, uint32_t set) { g_exeReleases.push_back(index << 8 | set); }
MSABI void s_other(void*) { std::abort(); }

struct RecordHost : tracker::TimersHost {
  std::vector<uint32_t> releases;
  bool Bit802_5() override { std::abort(); }
  void LockAdd(uint32_t) override { std::abort(); }
  void LockRelease(uint32_t index) override { releases.push_back(index << 8 | 2); }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"tracker_enable_swing_oracle"};
  Rng r(1);

  auto o_handler = o.fn<MSABI void (*)(void*, void*)>(0xf30aa0);

  void* vtable[16];
  for (void*& v : vtable) v = (void*)&s_other;
  vtable[0x58 / 8] = (void*)&s_release;
  void* lockObj[2] = {vtable, nullptr};
  alignas(16) uint8_t cache[0x100]{};
  const uint64_t lockAddr = reinterpret_cast<uint64_t>(lockObj);
  std::memcpy(cache + 0x60, &lockAddr, 8);
  const uint64_t cacheAddr = reinterpret_cast<uint64_t>(cache);

  alignas(16) uint8_t orig[0x780];
  alignas(16) uint8_t port[0x780];
  alignas(16) uint8_t msg[0x140]{};
  int released = 0;
  for (int i = 0; i < cases; ++i) {
    for (size_t j = 0; j < sizeof orig; j += 8) {
      const uint64_t v = r.next();
      std::memcpy(orig + j, &v, 8);
    }
    std::memcpy(orig + 0x48, &cacheAddr, 8);
    for (uint32_t off = 0x3bc; off < 0x3e8; off += 4) {
      const float t = r.timer();
      std::memcpy(orig + off, &t, 4);
    }
    std::memcpy(port, orig, sizeof orig);
    const int32_t type = r.chance(45) ? 0 : r.chance(80) ? 1 : int32_t(r.next());
    std::memcpy(msg + 0x138, &type, 4);

    g_exeReleases.clear();
    o_handler(orig, msg);
    RecordHost h;
    tracker::OnEnableSwingEvent(port, h, type);
    released += !h.releases.empty();

    k.eq_bytes({port, sizeof port}, {orig, sizeof orig}, "tracker", i);
    k.eq_u32(uint32_t(h.releases.size()), uint32_t(g_exeReleases.size()), "release count", i);
    for (size_t j = 0; j < h.releases.size() && j < g_exeReleases.size(); ++j)
      k.eq_u32(h.releases[j], g_exeReleases[j], "release (index << 8 | set)", i);
  }
  std::fprintf(stderr, "%d cases, %d with releases\n", cases, released);
  return k.report();
}
