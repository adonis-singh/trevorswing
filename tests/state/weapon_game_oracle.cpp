// Oracle test of WeaponGame vf87 0x1857a80 (can fire) and vf50 0x1857c40 (the charge test) (port/state/weapon_try_fire.cpp): the originals from Spider-Man2.exe next to the
// ports on one random weapon and mode. The handle lookup 0x29bd7b0, WeaponBase vf87 0x3734bc0, 0x185a720, 0x3737820 and the weapon's vf49 are logging stubs over the same
// answers; the u32 global 0xc27a004 is the original's own. Compared: the returned byte and the call logs (every argument).
// Usage: state_weapon_game_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/weapon_web_shooter.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::weapon;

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
  float amount() {  // a charge: mostly small values either side of 0, now and then 0, -0, NaN, an infinity
    switch (next() % 12) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u | uint32_t(next() & 0xffff));
      case 3: return chance(50) ? INFINITY : -INFINITY;
      default: return float(int(next() % 41) - 10) * 0.25f;
    }
  }
};
enum Call : uint32_t { kComponent = 1, kBase, kNeeded, kAmmo, kCharge };

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_weapon[0x700], g_mode[0x40], g_comp[0x80];
uint64_t g_vtable[0x60];
struct World {
  bool comp, base, ammo;
  float needed, have;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }

MSABI const uint8_t* s_component(const uint8_t* handle) {
  if (handle != g_weapon + 0x688) std::abort();
  Put(0, {kComponent});
  return g.comp ? g_comp : nullptr;
}
MSABI uint8_t s_base(const uint8_t* w, const uint8_t* mode) {
  if (w != g_weapon || mode != g_mode) std::abort();
  Put(0, {kBase});
  return g.base;
}
MSABI float s_needed(const uint8_t* w, float amount, uint32_t index) {
  if (w != g_weapon) std::abort();
  Put(0, {kNeeded, Bits(amount), index});
  return g.needed;
}
MSABI const uint8_t* s_ammo(const uint8_t* w, uint32_t zero) {
  if (w != g_weapon) std::abort();
  Put(0, {kAmmo, zero});
  return g.ammo ? g_comp : nullptr;
}
MSABI float s_charge(const uint8_t* w, uint32_t index) {
  if (w != g_weapon) std::abort();
  Put(0, {kCharge, index});
  return g.have;
}

struct PortEnv final : WeaponGameEnv {
  bool off = false;
  const uint8_t* UserComponent() override { return Put(1, {kComponent}), g.comp ? g_comp : nullptr; }
  bool BaseCanFire(const uint8_t* mode) override { return mode == g_mode ? (Put(1, {kBase}), g.base) : (std::abort(), false); }
  float ChargeNeeded(float amount, uint32_t index) override { return Put(1, {kNeeded, Bits(amount), index}), g.needed; }
  bool HasAmmo() override { return Put(1, {kAmmo, 0}), g.ammo; }
  bool ChargeTestOff() override { return off; }
  float ChargeOf(uint32_t index) override { return Put(1, {kCharge, index}), g.have; }
};

template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x3734bc0, (const void*)&s_base);
  o.exe.patch_jump(0x185a720, (const void*)&s_needed);
  o.exe.patch_jump(0x3737820, (const void*)&s_ammo);
  g_vtable[0x188 / 8] = uint64_t(&s_charge);
  uint32_t* const off = reinterpret_cast<uint32_t*>(o.exe.base + 0xc27a004);
  const auto canFire = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t*)>(0x1857a80);
  const auto chargeTest = o.fn<MSABI uint8_t (*)(uint8_t*, float, uint32_t)>(0x1857c40);
  PortEnv env;
  long bad = 0, shown = 0, yes[2] = {0, 0}, compared = 0;
  for (long i = 0; i < n; ++i) {
    for (auto& b : g_weapon) b = uint8_t(r.next());
    for (auto& b : g_mode) b = uint8_t(r.next());
    for (auto& b : g_comp) b = uint8_t(r.next());
    Set<uint64_t>(g_weapon, 0, uint64_t(g_vtable));
    Set<uint32_t>(g_mode, 0x14, r.chance(30) ? 0 : r.chance(70) ? uint32_t(1u << r.u(8)) | (r.chance(30) ? 1u << r.u(8) : 0) : uint32_t(r.next()));
    Set<uint32_t>(g_comp, 0x68, r.chance(50) ? 0 : r.chance(80) ? 1 + r.u(4) : uint32_t(r.next()));
    g_weapon[0x6cc] = r.chance(85) ? uint8_t(r.next() & 0xfe) : uint8_t(r.next());
    g = {r.chance(85), r.chance(60), r.chance(90), r.amount(), r.amount()};
    if (r.chance(40)) g.have = g.needed;  // the boundary
    *off = env.off = r.chance(5);
    if (!env.off && r.chance(3)) *off = 2 + r.u(5);
    const float amount = r.amount();
    const uint32_t index = uint32_t(r.next());
    g_log[0].clear(), g_log[1].clear();
    const uint8_t want0 = canFire(g_weapon, g_mode);
    const uint8_t want1 = chargeTest(g_weapon, amount, index);
    const uint8_t got0 = WeaponGameCanFire(g_mode, env);
    const uint8_t got1 = WeaponGameChargeTest(g_weapon, amount, index, env);
    yes[0] += want0 != 0, yes[1] += want1 != 0;
    for (uint32_t v : g_log[0]) compared += v == kCharge;
    if (want0 != got0 || want1 != got1 || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 4) {
        std::fprintf(stderr, "case %ld: can fire orig %u port %u, charge test orig %u port %u (needed %g have %g)\n", i, want0, got0, want1, got1, double(g.needed), double(g.have));
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  *off = 0;
  std::printf("weapon can-fire 0x1857a80 / charge test 0x1857c40: %ld cases, %ld checks, %ld mismatches\n", n, 4 * n, bad);
  std::printf("  can fire %ld, charge test passed %ld (%ld compared the charge)\n", yes[0], yes[1], compared);
  return bad ? 1 : 0;
}
