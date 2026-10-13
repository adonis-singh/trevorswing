// Oracle test of WeaponGameReadInputs (port/state/weapon_try_fire.cpp): the original WeaponGame vf92 0x1859a30 (the trigger's four input bytes) from Spider-Man2.exe
// next to the port on one random weapon, user, button table and mode. The user 0x3737cb0, the component lookups 0x29bd860 / 0x29bea20 / 0x29bd7b0, the manager's
// 0x1896da0 / 0x115df10 / 0x115de80, the button cache's 0x1056720 / 0x1056430 / 0x10569d0 and the base read 0x3734fa0 are logging stubs over the same answers; the
// tap's maximum hold is the case's value in the global 0xc27a008. Compared: the four bytes, the weapon's bytes and the call logs (every argument, floats by bits).
// Usage: state_weapon_input_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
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
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
enum Call : uint32_t { kUser = 1, kFind, kManager, kSlot, kFiresA, kFiresB, kPressed, kHeld, kTapped, kBase };
constexpr uint32_t kClasses[3] = {0xb21fc70, 0xb224210, 0xb2639b0};
constexpr size_t kWeapon = 0x700, kEntries = 6;

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_weapon[2][kWeapon], g_user[0x100], g_comp[3][0x940], g_mgrComp[0x100], g_manager[0x40], g_input[kEntries * 0x18 + 0x20], g_mode[0x40];
int g_side = 0;
struct World {
  bool user, comp[3], mgrComp, manager, firesA, firesB, pressed, held, tapped[2];
  uint32_t slot;
  uint8_t base[4];
  int taps[2];
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

const uint8_t* Find(int side, const uint8_t* user, uint32_t cls) {
  if (user != g_user) std::abort();
  for (uint32_t i = 0; i < 3; ++i)
    if (kClasses[i] == cls) return Put(side, {kFind, i}), g.comp[i] ? g_comp[i] : nullptr;
  std::abort();
}
bool Pressed(int side, const uint8_t* cache, uint32_t button, float window, uint32_t evenConsumed, uint32_t sinceDown) {
  if (cache != g_comp[0]) std::abort();
  return Put(side, {kPressed, button, Bits(window), evenConsumed, sinceDown}), g.pressed;
}
bool Held(int side, const uint8_t* cache, uint32_t button, float minHold, float maxAge, uint32_t a, uint32_t b) {
  if (cache != g_comp[0]) std::abort();
  return Put(side, {kHeld, button, Bits(minHold), Bits(maxAge), a, b}), g.held;
}
bool Tapped(int side, const uint8_t* cache, uint32_t button, float window, float maxHold, uint32_t a, uint32_t b) {
  if (cache != g_comp[0]) std::abort();
  return Put(side, {kTapped, button, Bits(window), Bits(maxHold), a, b}), g.tapped[g.taps[side]++ ? 1 : 0];
}
void Base(int side, const uint8_t* w, uint8_t* out, const uint8_t* input, float f, const uint8_t* mode) {
  if (w != g_weapon[side] || (input && input != g_input) || mode != g_mode) std::abort();
  Put(side, {kBase, input != nullptr, Bits(f)});
  std::memcpy(out, g.base, 4);
}

MSABI const uint8_t* s_user(const uint8_t* w) { return w == g_weapon[0] ? (Put(0, {kUser}), g.user ? g_user : nullptr) : (std::abort(), nullptr); }
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) {
  if (!Get<uint16_t>(p - 0x80, 0x88)) std::abort();
  return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base));
}
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) {
  if (Get<uint16_t>(p - 0x58, 0x88)) std::abort();
  return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base));
}
MSABI const uint8_t* s_handle(const uint8_t* h) { return h == g_weapon[0] + 0x5c8 ? (Put(0, {kManager}), g.mgrComp ? g_mgrComp : nullptr) : (std::abort(), nullptr); }
MSABI uint32_t s_slot(const uint8_t* m, uint64_t owner) { return m == g_manager ? (Put(0, {kSlot, uint32_t(owner), uint32_t(owner >> 32)}), g.slot) : (std::abort(), 0); }
MSABI uint8_t s_firesA(const uint8_t* m, uint32_t slot) { return m == g_manager ? (Put(0, {kFiresA, slot}), g.firesA) : (std::abort(), 0); }
MSABI uint8_t s_firesB(const uint8_t* m, uint32_t slot) { return m == g_manager ? (Put(0, {kFiresB, slot}), g.firesB) : (std::abort(), 0); }
MSABI uint8_t s_pressed(const uint8_t* c, uint32_t button, float window, uint32_t evenConsumed, uint32_t sinceDown) { return Pressed(0, c, button, window, evenConsumed & 0xff, sinceDown & 0xff); }
MSABI uint8_t s_held(const uint8_t* c, uint32_t button, float minHold, float maxAge, uint32_t a, uint32_t b) { return Held(0, c, button, minHold, maxAge, a & 0xff, b & 0xff); }
MSABI uint8_t s_tapped(const uint8_t* c, uint32_t button, float window, float maxHold, uint32_t a, uint32_t b) { return Tapped(0, c, button, window, maxHold, a & 0xff, b & 0xff); }
MSABI uint8_t* s_base(const uint8_t* w, uint8_t* out, const uint8_t* input, float f, const uint8_t* mode) { return Base(0, w, out, input, f, mode), out; }

struct PortEnv final : WeaponInputEnv {
  const uint8_t* User() override { return Put(1, {kUser}), g.user ? g_user : nullptr; }
  const uint8_t* FindComponent(const uint8_t* user, uint32_t cls) override { return Find(1, user, cls); }
  const uint8_t* ManagerComponent(const uint8_t* h) override { return h == g_weapon[1] + 0x5c8 ? (Put(1, {kManager}), g.mgrComp ? g_mgrComp : nullptr) : (std::abort(), nullptr); }
  uint32_t ManagerSlot(const uint8_t*, uint64_t owner) override { return Put(1, {kSlot, uint32_t(owner), uint32_t(owner >> 32)}), g.slot; }
  bool ManagerFiresA(const uint8_t*, uint32_t slot) override { return Put(1, {kFiresA, slot}), g.firesA; }
  bool ManagerFiresB(const uint8_t*, uint32_t slot) override { return Put(1, {kFiresB, slot}), g.firesB; }
  bool Pressed(const uint8_t* c, uint32_t button, float window, bool sinceDown) override { return ::Pressed(1, c, button, window, 0, sinceDown); }
  bool Held(const uint8_t* c, uint32_t button, float minHold, float maxAge) override { return ::Held(1, c, button, minHold, maxAge, 0, 0); }
  bool Tapped(const uint8_t* c, uint32_t button, float window, float maxHold) override { return ::Tapped(1, c, button, window, maxHold, 0, 0); }
  float TapMaxHold() override { return *reinterpret_cast<float*>(ts::Oracle::get().exe.base + 0xc27a008); }
  void BaseReadInputs(uint8_t out[4], const uint8_t* input, float f, const uint8_t* mode) override { Base(1, g_weapon[1], out, input, f, mode); }
};

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x3737cb0, (const void*)&s_user);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x1896da0, (const void*)&s_slot);
  o.exe.patch_jump(0x115df10, (const void*)&s_firesA);
  o.exe.patch_jump(0x115de80, (const void*)&s_firesB);
  o.exe.patch_jump(0x1056720, (const void*)&s_pressed);
  o.exe.patch_jump(0x1056430, (const void*)&s_held);
  o.exe.patch_jump(0x10569d0, (const void*)&s_tapped);
  o.exe.patch_jump(0x3734fa0, (const void*)&s_base);
  float* const tapMaxHold = reinterpret_cast<float*>(o.exe.base + 0xc27a008);
  const auto read = o.fn<MSABI uint8_t* (*)(uint8_t*, uint8_t*, const uint8_t*, float, const uint8_t*)>(0x1859a30);
  PortEnv env;
  long bad = 0, shown = 0, own = 0, base = 0, byManager = 0, since = 0, bytes[4] = {};
  for (long i = 0; i < n; ++i) {
    for (size_t k = 0; k < kWeapon; k += 8) Set<uint64_t>(g_weapon[0], k, r.next());
    std::memcpy(g_weapon[1], g_weapon[0], kWeapon);
    for (auto& c : g_comp)
      for (size_t k = 0; k < sizeof c; k += 8) Set<uint64_t>(c, k, r.next());
    for (size_t k = 0; k < sizeof g_input; k += 8) Set<uint64_t>(g_input, k, r.next());
    for (size_t k = 0; k < sizeof g_mode; k += 8) Set<uint64_t>(g_mode, k, r.next());
    g = {};
    g.user = r.chance(93), g.comp[0] = r.chance(92), g.comp[1] = r.chance(60), g.comp[2] = r.chance(35);
    g.mgrComp = r.chance(80), g.manager = r.chance(80), g.firesA = r.chance(60), g.firesB = r.chance(60);
    g.pressed = r.chance(50), g.held = r.chance(50), g.tapped[0] = r.chance(50), g.tapped[1] = r.chance(50);
    g.slot = uint32_t(r.next());
    for (auto& b : g.base) b = uint8_t(r.next());
    Set<uint16_t>(g_user, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    Set<uint64_t>(g_mgrComp, 0xd8, g.manager ? uint64_t(g_manager) : 0);
    if (r.chance(50)) g_comp[1][0x934] &= uint8_t(~0x10);
    const uint32_t entry = r.u(kEntries);
    Set<int32_t>(g_mode, 8, int32_t(entry));
    if (r.chance(8)) Set<uint32_t>(g_input, entry * 0x18 + 0x14, 0);
    const bool input = r.chance(93);
    const float f = r.chance(60) ? 0.2f : r.uni(0.0f, 1.0f);
    *tapMaxHold = r.chance(30) ? 0.0f : r.uni(0.0f, 1.0f);
    g_log[0].clear(), g_log[1].clear();
    uint8_t out[2][4] = {{0xee, 0xee, 0xee, 0xee}, {0xee, 0xee, 0xee, 0xee}};
    const uint8_t* ret = read(g_weapon[0], out[0], input ? g_input : nullptr, f, g_mode);
    WeaponGameReadInputs(g_weapon[1], out[1], input ? g_input : nullptr, f, g_mode, env);
    bool wasBase = false;
    for (size_t k = 0; k < g_log[0].size(); ++k) wasBase |= g_log[0][k] == kBase && k + 3 == g_log[0].size();
    (wasBase ? base : own)++;
    if (!wasBase) {
      for (int k = 0; k < 4; ++k) bytes[k] += out[0][k] != 0;
      bool pressedAsked = false;
      for (size_t k = 0; k + 4 < g_log[0].size(); ++k)
        if (g_log[0][k] == kPressed && g_log[0][k + 3] == 0 && g_log[0][k + 4] <= 1 && k + 5 + 6 + 6 + 6 == g_log[0].size()) pressedAsked = true, since += g_log[0][k + 4];
      byManager += !pressedAsked;
    }
    if (ret != out[0] || std::memcmp(out[0], out[1], 4) || std::memcmp(g_weapon[0], g_weapon[1], kWeapon) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 5) {
        std::fprintf(stderr, "case %ld: bytes orig %02x %02x %02x %02x port %02x %02x %02x %02x\n", i, out[0][0], out[0][1], out[0][2], out[0][3], out[1][0], out[1][1], out[1][2], out[1][3]);
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("weapon input read 0x1859a30: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  its own read %ld times (byte 0 by the manager %ld, the press asked since the button went down %ld; bytes set %ld / %ld / %ld / %ld), the base's %ld\n", own, byManager, since, bytes[0],
              bytes[1], bytes[2], bytes[3], base);
  return bad ? 1 : 0;
}
