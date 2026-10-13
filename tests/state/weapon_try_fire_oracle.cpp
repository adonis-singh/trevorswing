// Oracle test of port/state/weapon_try_fire.cpp: the originals WeaponWebShooter vf22 0x1886870 and WeaponBase vf22 0x3732fd0 (the weapon's try-fire decision per trigger)
// from Spider-Man2.exe next to the ports on one random weapon image. The weapon's virtuals (vf62 trigger kind, vf92 inputs, vf87 can fire, vf85, vf50 charge test, vf89,
// vf26, vf76 / 77 / 79 / 80 / 81), the mode lookup 0x3984880 and the slot write 0x3738420 are logging stubs over the same answers; the slot read 0x37379f0 and the byte
// global 0x99e7bf4 are the original's own. Compared: the returned byte, the two output words, the weapon's bytes and the call logs (every argument).
// Usage: state_weapon_try_fire_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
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
};
enum Call : uint32_t { kMode = 1, kKind, kInputs, kCanFire, kRefused, kCharge, kChargeRefused, kCancel, k76, k77, k79, k80, k81, kSlot };

constexpr size_t kWeapon = 0x700;
std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_weapon[2][kWeapon], g_cfg[0x100], g_entry[0x40], g_mode[0x40];
uint64_t g_vtable[0x60];
struct World {
  uint32_t kind;
  uint8_t in[4];
  bool canFire[2], charge, v76, v77, v79, v80, v81;
  int canFireCalls;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
void Self(const uint8_t* w) {
  if (w != g_weapon[0]) std::abort();
}
bool CanFire(int side) {
  Put(side, {kCanFire});
  return g.canFire[g.canFireCalls++ ? 1 : 0];
}

MSABI const uint8_t* s_entry(const uint8_t* cfg, uint32_t index) {
  if (cfg != g_cfg) std::abort();
  Put(0, {kMode, index});
  return g_entry;
}
MSABI uint32_t s_kind(const uint8_t* w, uint32_t index) { return Self(w), Put(0, {kKind, index}), g.kind; }
MSABI void s_inputs(const uint8_t* w, uint8_t* out, uint64_t input, float f, const uint8_t* mode) {
  Self(w);
  if (mode != g_mode) std::abort();
  Put(0, {kInputs, uint32_t(input), uint32_t(input >> 32), __builtin_bit_cast(uint32_t, f)});
  std::memcpy(out, g.in, 4);
}
MSABI uint8_t s_canFire(const uint8_t* w, const uint8_t* mode) { return Self(w), mode == g_mode ? CanFire(0) : (std::abort(), 0); }
MSABI void s_refused(const uint8_t* w, const uint8_t* mode) {
  Self(w);
  if (mode != g_mode) std::abort();
  Put(0, {kRefused});
}
MSABI uint8_t s_charge(const uint8_t* w, float amount, uint32_t index) { return Self(w), Put(0, {kCharge, __builtin_bit_cast(uint32_t, amount), index}), g.charge; }
MSABI void s_chargeRefused(const uint8_t* w, uint32_t index) { Self(w), Put(0, {kChargeRefused, index}); }
MSABI void s_cancel(const uint8_t* w, uint32_t index) { Self(w), Put(0, {kCancel, index}); }
MSABI uint8_t s_76(const uint8_t* w, uint8_t pressed) { return Self(w), Put(0, {k76, pressed}), g.v76; }
MSABI uint8_t s_77(const uint8_t* w) { return Self(w), Put(0, {k77}), g.v77; }
MSABI uint8_t s_79(const uint8_t* w, uint8_t b1) { return Self(w), Put(0, {k79, b1}), g.v79; }
MSABI uint8_t s_80(const uint8_t* w, uint8_t b0, uint8_t b1, uint8_t b2) { return Self(w), Put(0, {k80, b0, b1, b2}), g.v80; }
MSABI uint8_t s_81(const uint8_t* w, uint8_t b1, uint8_t b2) { return Self(w), Put(0, {k81, b1, b2}), g.v81; }
MSABI void s_slot(const uint8_t* w, uint32_t index, uint8_t state) { Self(w), Put(0, {kSlot, index, state}); }

struct PortEnv final : TryFireEnv {
  bool disabled = false;
  uint32_t ModeCount() override {
    uint32_t n;
    std::memcpy(&n, g_cfg + 0xd8, 4);
    return n;
  }
  const uint8_t* ModeDef(uint32_t index) override { return Put(1, {kMode, index}), g_mode; }
  uint32_t TriggerKind(uint32_t index) override { return Put(1, {kKind, index}), g.kind; }
  void ReadInputs(uint8_t out[4], uint64_t input, float f, const uint8_t* mode) override {
    if (mode != g_mode) std::abort();
    Put(1, {kInputs, uint32_t(input), uint32_t(input >> 32), __builtin_bit_cast(uint32_t, f)});
    std::memcpy(out, g.in, 4);
  }
  bool CanFire(const uint8_t* mode) override { return mode == g_mode ? ::CanFire(1) : (std::abort(), false); }
  void Refused(const uint8_t*) override { Put(1, {kRefused}); }
  bool ChargeTest(float amount, uint32_t index) override { return Put(1, {kCharge, __builtin_bit_cast(uint32_t, amount), index}), g.charge; }
  void ChargeRefused(uint32_t index) override { Put(1, {kChargeRefused, index}); }
  void Cancel(uint32_t index) override { Put(1, {kCancel, index}); }
  bool Vf76(bool pressed) override { return Put(1, {k76, pressed}), g.v76; }
  bool Vf77() override { return Put(1, {k77}), g.v77; }
  bool Vf79(uint8_t b1) override { return Put(1, {k79, b1}), g.v79; }
  bool Vf80(uint8_t b0, uint8_t b1, uint8_t b2) override { return Put(1, {k80, b0, b1, b2}), g.v80; }
  bool Vf81(uint8_t b1, uint8_t b2) override { return Put(1, {k81, b1, b2}), g.v81; }
  bool FireDisabled() override { return disabled; }
  void SetSlotState(uint32_t index, uint8_t state) override { Put(1, {kSlot, index, state}); }
};

template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x3984880, (const void*)&s_entry);
  o.exe.patch_jump(0x3738420, (const void*)&s_slot);
  const auto slot = [](size_t off, auto fn) { g_vtable[off / 8] = uint64_t(fn); };
  slot(0x1f0, &s_kind), slot(0x2e0, &s_inputs), slot(0x2b8, &s_canFire), slot(0x2a8, &s_refused), slot(0x190, &s_charge), slot(0x2c8, &s_chargeRefused);
  slot(0xd0, &s_cancel), slot(0x260, &s_76), slot(0x268, &s_77), slot(0x278, &s_79), slot(0x280, &s_80), slot(0x288, &s_81);
  uint8_t* const disabled = reinterpret_cast<uint8_t*>(o.exe.base + 0x99e7bf4);
  using Fn = MSABI uint8_t (*)(uint8_t*, uint64_t, float, uint32_t, uint32_t*);
  const Fn orig[2] = {o.fn<Fn>(0x3732fd0), o.fn<Fn>(0x1886870)};
  PortEnv env;
  long bad = 0, shown = 0, fired[2] = {0, 0}, asked[2] = {0, 0}, own = 0, results[16] = {};
  for (long i = 0; i < n; ++i) {
    const int which = r.chance(50);  // 0: the base, 1: the web shooter's override
    for (auto& b : g_weapon[0]) b = uint8_t(r.next());
    for (auto& b : g_mode) b = uint8_t(r.next());
    Set<uint64_t>(g_weapon[0], 0, uint64_t(g_vtable));
    Set<uint64_t>(g_weapon[0], 0x48, uint64_t(g_cfg));
    Set<uint64_t>(g_entry, 0x18, uint64_t(g_mode));
    Set<uint32_t>(g_cfg, 0xd8, r.chance(90) ? 8 : r.u(9));
    const uint32_t index = r.chance(95) ? r.u(8) : uint32_t(r.next());
    for (uint32_t k = 0; k < 8; ++k) g_weapon[0][0x188 + k * 0x38] = r.chance(85) ? uint8_t(1 + r.u(3)) : uint8_t(r.next());
    g_weapon[0][0x569] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    Set<uint32_t>(g_mode, 0x10, r.chance(80) ? r.u(12) : uint32_t(r.next()));
    Set<uint32_t>(g_mode, 0x1c, r.chance(40) ? 0x10 : uint32_t(r.next()));
    g.kind = which && r.chance(60) ? 0xc : r.chance(95) ? r.u(14) : uint32_t(r.next());
    for (auto& b : g.in) b = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    g.canFire[0] = r.chance(75), g.canFire[1] = r.chance(75), g.charge = r.chance(60);
    g.v76 = r.chance(40), g.v77 = r.chance(50), g.v79 = r.chance(30), g.v80 = r.chance(40), g.v81 = r.chance(50);
    *disabled = env.disabled = r.chance(8);
    const uint64_t input = r.next();
    const float f = float(r.u(1000)) * 0.01f;
    std::memcpy(g_weapon[1], g_weapon[0], kWeapon);
    uint32_t outs[2][2] = {{0xaaaaaaaa, 0xbbbbbbbb}, {0xaaaaaaaa, 0xbbbbbbbb}};
    g_log[0].clear(), g_log[1].clear();
    g.canFireCalls = 0;
    const uint8_t want = orig[which](g_weapon[0], input, f, index, outs[0]);
    g.canFireCalls = 0;
    const uint8_t got = which ? WebShooterTryFire(g_weapon[1], input, f, index, outs[1], env) : WeaponTryFire(g_weapon[1], input, f, index, outs[1], env);
    ++asked[which], fired[which] += want != 0;
    own += which && g.kind == 0xc;
    if (want && outs[0][1] < 16) ++results[outs[0][1]];
    if (want != got || std::memcmp(outs[0], outs[1], sizeof outs[0]) || std::memcmp(g_weapon[0], g_weapon[1], kWeapon) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 4) {
        std::fprintf(stderr, "case %ld (%s, kind %u, index %u, slot %u, inputs %u %u %u %u): ret orig %u port %u, out %x %x / %x %x\n", i, which ? "web shooter" : "base", g.kind, index,
                     index < 8 ? g_weapon[1][0x188 + index * 0x38] : 0, g.in[0], g.in[1], g.in[2], g.in[3], want, got, outs[0][0], outs[0][1], outs[1][0], outs[1][1]);
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  *disabled = 0;
  std::printf("weapon try-fire 0x3732fd0 / 0x1886870: %ld cases, %ld checks, %ld mismatches\n", n, 4 * n, bad);
  std::printf("  base %ld (%ld fired), web shooter %ld (%ld of its own kind 0xc, %ld fired); results:", asked[0], fired[0], asked[1], own, fired[1]);
  for (int k = 0; k < 16; ++k)
    if (results[k]) std::printf(" %d: %ld", k, results[k]);
  std::printf("\n");
  return bad ? 1 : 0;
}
