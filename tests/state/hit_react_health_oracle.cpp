// Oracle test of HeroHealth's hit bookkeeping (port/state/hit_react_health.cpp) and MoverUpVelocity
// (port/state/release.cpp) on random HeroHealth images, packets, clocks and movers. From Spider-Man2.exe as they are:
// 0xee6260 (TimeSinceHit; 0x3470f90 real, the custom data lookup 0x3426850 a stub), 0xee7620 (the stagger update
// HeroHealth vf12 0xee5460 inlines; 0x107df60 / 0x107e0c0 real on a HeroConfigManager image) and 0x1137ac0 (0x1137a10
// real). HeroHealth vf11 0xee4c00's knockback rule (HeroHealthImmunity) runs inside 0xee4c00's damage code and is not
// called alone. Compares the results and the HeroHealth bytes.
// Usage: state_hit_react_health_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/state.h"
#include "msm2/state_hit_react.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

uint64_t rng = 0x4ea17b00c7ull;
uint64_t next() {
  uint64_t z = (rng += 0x9e3779b97f4a7c15ull);
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
bool chance(int pct) { return int(next() % 100) < pct; }
float uni(float a, float b) { return a + (b - a) * float((next() >> 40) * 0x1p-24); }
float val(float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 15.0f, 1e30f, -1e30f, INFINITY, NAN};
  return chance(4) ? k[next() % 10] : uni(a, b);
}
double dval(double a, double b) {
  static const double k[] = {0.0, -1e30, 1e30, 0.1, NAN};
  return chance(5) ? k[next() % 5] : a + (b - a) * double((next() >> 11) * 0x1p-53);
}
template <class T> void put(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
template <class T> T get(const uint8_t* p, uint32_t off) { T v; std::memcpy(&v, p + off, sizeof v); return v; }

alignas(16) uint8_t health[0x238], packet[kPktSize], cache[0x100], mgr[0x60], shared[0x1000], unique[0x100];
alignas(16) uint8_t mover[0x800];
const uint8_t* holder[8];
bool custom;
int customCalls;

MSABI bool n_custom(const void* p, uint32_t hash) {
  if (p != packet || hash != 0xfa935c55) std::abort();
  ++customCalls;
  return custom;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  o.exe.patch_jump(0x3426850, (const void*)n_custom);
  auto o_since = o.fn<MSABI float (*)(void*)>(0xee6260);
  auto o_stagger = o.fn<MSABI void (*)(void*, const void*, double)>(0xee7620);
  auto o_up = o.fn<MSABI Vec3* (*)(const void*, Vec3*, uint64_t, uint64_t)>(0x1137ac0);
  double& clock = o.exe.ref<double>(0xc10e6e0);
  put(health, 0x1c8, (const void*)cache);
  put(cache, 0x80, (const void*)mgr);
  put(mgr, 0x48, (const void*)holder);
  holder[0] = shared;
  holder[4] = unique;  // holder +0x20
  uint64_t checks = 0, fails = 0;
  for (int i = 0; i < n; ++i) {
    // TimeSinceHit
    {
      for (auto& b : health) b = uint8_t(next());
      for (auto& b : packet) b = uint8_t(next());
      put(health, 0x1c8, (const void*)cache);
      put(health, 0x60, chance(80) ? (const void*)packet : nullptr);
      const double now = dval(0, 1000);
      put(health, 0x80, chance(50) ? now - dval(0, 0.3) : dval(-1e30, 1000));
      put(health, 0x1f0, chance(50) ? now - dval(0, 0.3) : dval(-1e30, 1000));
      put(packet, kPktResponseFlags, uint32_t(chance(20) ? 4 : next() & ~4u));
      custom = chance(20);
      clock = now;
      customCalls = 0;
      const float e = o_since(health);
      const int calls = customCalls;
      const float p = HeroHealthTimeSinceHit(*reinterpret_cast<const HeroHealthView*>(health), now, custom);
      ++checks;
      // The port takes the lookup's answer as a parameter; the exe asks only when it reaches the lookup.
      if (std::bit_cast<uint32_t>(e) != std::bit_cast<uint32_t>(p) && fails++ < 6)
        std::printf("FAIL TimeSinceHit case %d: port %a exe %a (lookups %d)\n", i, p, e, calls);
    }
    // stagger
    {
      for (auto& b : health) b = uint8_t(next());
      put(health, 0x1c8, (const void*)cache);
      put(packet, kPktKnockbackAmount, val(-20, 120));
      put(health, 0x1f8, val(-50, 200));
      put(shared, 0x880 + 0x48, val(0, 3));
      unique[0x38 + 0x70] = uint8_t(chance(50));
      put(unique, 0x38 + 0x74, val(0, 3));
      const double now = dval(0, 1000), previous = chance(70) ? now - dval(0, 3) : dval(-1e30, 1000);
      clock = now;
      alignas(16) uint8_t e[sizeof health];
      uint8_t before[sizeof health];
      std::memcpy(before, health, sizeof health);
      o_stagger(health, packet, previous);
      std::memcpy(e, health, sizeof health);
      std::memcpy(health, before, sizeof health);
      const float window = unique[0x38 + 0x70] ? get<float>(unique, 0x38 + 0x74) : get<float>(shared, 0x880 + 0x48);
      HeroHealthStagger(*reinterpret_cast<HeroHealthView*>(health), packet, previous, now, window);
      ++checks;
      if (std::memcmp(health, e, sizeof health) && fails++ < 6)
        std::printf("FAIL stagger case %d: port %a exe %a\n", i, get<float>(health, 0x1f8), get<float>(e, 0x1f8));
    }
    // MoverUpVelocity
    {
      for (int off = 0x2bc; off < 0x460; off += 4) put(mover, off, val(-50, 50));
      put(mover, 0x44c, chance(5) ? 0.0f : val(0, 0.05f));
      Vec3 e{};
      o_up(mover + 0x2bc, &e, 0, 1);
      const Vec3 p = MoverUpVelocity(*reinterpret_cast<const msm2::state::MoverStandard*>(mover));
      ++checks;
      if (std::memcmp(&e, &p, sizeof e) && fails++ < 6)
        std::printf("FAIL MoverUpVelocity case %d: port %a %a %a exe %a %a %a\n", i, p.x, p.y, p.z, e.x, e.y, e.z);
    }
  }
  std::printf("hit_react_health_oracle: %llu checks, %llu mismatches\n", (unsigned long long)checks,
              (unsigned long long)fails);
  return fails ? 1 : 0;
}
