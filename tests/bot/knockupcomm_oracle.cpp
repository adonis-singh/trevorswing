// Oracle test of BotStateKnockUpCommunicator's setters (port/bot/knock_up_comm.cpp): 0x848f50, 0x848f20 and 0x848ef0 from Spider-Man2.exe beside
// the ports, each on a random component image (the state of every value, 2 and its neighbours often; the value's flag bits 0 and 2), a random hero
// handle and time (a NaN and the bits of -1e30 among them) and random clocks (.data 0xc10e6e0 / 0xc10e6f8, written to the exe's image). 0x3676910
// runs in the exe. Compared: every byte of the component.
//  - Not covered: 0x3676910's clocks of flag bits 1 and 3.
// Needs the game files. Usage: bot_knockupcomm_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/bot_knockup_comm.h"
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
  float range(float lo, float hi) { return lo + (hi - lo) * (float(next() >> 40) * (1.0f / 16777216.0f)); }
};
struct Port final : bot::KnockUpCommEnv {
  double a = 0.0, b = 0.0;
  float Clock(uint8_t flags) override { return float((flags & 4) ? b : a); }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_knockupcomm_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_knockupcomm_oracle"};
  Rng r(61);
  auto o_arrival = o.fn<MSABI void (*)(uint8_t*, uint32_t, float)>(0x848f50);
  auto o_reached = o.fn<MSABI void (*)(uint8_t*)>(0x848f20);
  auto o_release = o.fn<MSABI void (*)(uint8_t*)>(0x848ef0);
  Port port;
  int taken = 0, refused = 0, changed = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) uint8_t c0[0x90], cO[0x90], cP[0x90];
    for (size_t at = 0; at < sizeof c0; at += 8) {
      const uint64_t v = r.next();
      std::memcpy(c0 + at, &v, 8);
    }
    c0[0x4c] = uint8_t(r.chance(85) ? r.next() % 6 : r.next());
    c0[0x4e] = uint8_t((r.next() & 1) | (r.chance(40) ? 4 : 0));
    port.a = r.range(0.0f, 1000.0f), port.b = r.range(0.0f, 1000.0f);
    std::memcpy(o.fn<uint8_t*>(0xc10e6e0), &port.a, 8), std::memcpy(o.fn<uint8_t*>(0xc10e6f8), &port.b, 8);
    const uint32_t hero = uint32_t(r.next());
    float time = r.range(-1.0f, 2.0f);
    if (r.chance(5)) time = std::nanf("");
    if (r.chance(5)) time = 0.0f;
    const auto run = [&](const char* what, auto&& original, auto&& ported) {
      std::memcpy(cO, c0, sizeof c0), std::memcpy(cP, c0, sizeof c0);
      original(), ported();
      k.eq_bytes({cO, sizeof cO}, {cP, sizeof cP}, what, i);
    };
    run("0x848f50 arrival", [&] { o_arrival(cO, hero, time); }, [&] { bot::KnockUpCommArrival(cP, hero, time, port); });
    c0[0x4c] <= 2 ? ++taken : ++refused;
    run("0x848f20 reached", [&] { o_reached(cO); }, [&] { bot::KnockUpCommReached(cP, port); });
    changed += c0[0x4c] != 3;
    run("0x848ef0 release", [&] { o_release(cO); }, [&] { bot::KnockUpCommRelease(cP, port); });
  }
  std::fprintf(stderr, "%d cases: the arrival taken %d, refused %d; the reached call changing the state %d\n", n, taken, refused, changed);
  return k.report();
}
