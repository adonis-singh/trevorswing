// Oracle test of WeaponWebShooter vf92 0x1886a60 (port/state/web_shooter_input.cpp, msm2/weapon_web_shooter.h) on random weapons, users, components, clocks
// and trigger values. The original runs from Spider-Man2.exe; 0x3737cb0, the component lookups 0x29bd860 / 0x29bea20, the component's vf +0x108 and
// WeaponGame vf92 0x1859a30 are logging stubs. Compares the call log, the output word and the weapon's bytes. Needs the game files.
// Usage: state_web_shooter_input_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/weapon_web_shooter.h"
#include "oracle.h"

using namespace msm2::weapon;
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
  double uni(double a, double b) { return a + (b - a) * double(next() >> 11) * 0x1p-53; }
};
enum Call : uint32_t { kUser = 1, kFind, kVf108, kBase };
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t user[0x100] = {}, comp[0x20] = {}, weapon[0x700 + 0x20] = {}, input[0x20] = {};
  const void* compVt[0x80] = {};
  bool hasUser, hasComp, vf108;
  uint32_t baseWord;
  const uint8_t* base;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }

MSABI void* s_user(void*) { return val(1, kUser), c.hasUser ? c.user : nullptr; }
void* find(const uint8_t* p, uint32_t off, const void* cls) {
  if (p - off != c.user) std::abort();
  if (uint32_t(uint64_t(cls) - uint64_t(c.base)) != 0xb2240a0) std::abort();
  val(1, kFind);
  return c.hasComp ? c.comp : nullptr;
}
MSABI void* s_findA(const uint8_t* p, const void* cls) { return find(p, 0x80, cls); }
MSABI void* s_findB(const uint8_t* p, const void* cls) { return find(p, 0x58, cls); }
MSABI bool s_vf108(void*) { return val(1, kVf108), c.vf108; }
MSABI void s_base(void* w, uint32_t* out, void* a3, float a4, const uint8_t* in) {
  if (w != c.weapon || in != c.input) std::abort();
  val(1, kBase), val(1, uint64_t(a3)), val(1, std::bit_cast<uint32_t>(a4));
  *out = c.baseWord;
}

struct Port final : WebShooterInputEnv {
  double now;
  uint64_t User() override { return val(0, kUser), c.hasUser ? uint64_t(c.user) : 0; }
  uint64_t ManagerComponent(uint64_t) override { return val(0, kFind), c.hasComp ? uint64_t(c.comp) : 0; }
  bool ComponentVf108(uint64_t) override { return val(0, kVf108), c.vf108; }
  double Now() override { return now; }
  void BaseReadInputs(uint32_t* out) override {
    val(0, kBase), val(0, uint64_t(0x1234)), val(0, std::bit_cast<uint32_t>(0.5f));
    *out = c.baseWord;
  }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_web_shooter_input_oracle"};
  Rng r(51);
  c.base = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {{0x3737cb0, (const void*)&s_user}, {0x29bd860, (const void*)&s_findA},
                                                      {0x29bea20, (const void*)&s_findB}, {0x1859a30, (const void*)&s_base}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.compVt[0x108 / 8] = (const void*)&s_vf108;
  const uint64_t vt = uint64_t(c.compVt);
  std::memcpy(c.comp, &vt, 8);
  auto o_fn = o.fn<MSABI void (*)(void*, uint32_t*, void*, float, const uint8_t*)>(0x1886a60);
  static Port port;
  WebShooterTap pw;
  long held = 0, zeroed = 0, base = 0;
  for (int i = 0; i < n; ++i) {
    c.hasUser = r.chance(80), c.hasComp = r.chance(70), c.vf108 = r.chance(60);
    c.baseWord = uint32_t(r.next());
    put<uint16_t>(c.user + 0x88, r.chance(50) ? 0 : 2);
    uint32_t in8 = r.chance(40) ? uint32_t(r.next() % 16) : uint32_t(r.next());
    if (r.chance(10)) in8 = 8;
    put<uint32_t>(c.input + 8, in8);
    for (auto& l : c.log) l.clear();
    std::memset(c.weapon, 0, sizeof c.weapon);
    for (uint32_t off = 0; off < 0x700; off += 8) put<uint64_t>(c.weapon + off, r.next());
    const double now = r.chance(5) ? std::nan("") : r.uni(0, 1000);
    double tap = r.chance(30) ? now - 0.25 : r.chance(40) ? now - r.uni(0, 0.5) : r.uni(0, 1000);
    if (r.chance(3)) tap = r.chance(50) ? INFINITY : std::nan("");
    put<double>(c.weapon + 0x6d0, tap);
    put<uint32_t>(c.weapon + 0x6d8, r.chance(30) ? 0 : uint32_t(r.next()));
    o.exe.ref<double>(0xc10e6e0) = now;
    std::memcpy(&pw, c.weapon, sizeof pw);
    uint32_t want = 0x77777777, got = 0x77777777;
    o_fn(c.weapon, &want, reinterpret_cast<void*>(0x1234), 0.5f, c.input);
    port.now = now;
    WebShooterReadInputs(pw, in8, &got, port);
    k.eq_u32(got, want, "0x1886a60 output", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1886a60 calls", i);
    k.eq_bytes({reinterpret_cast<uint8_t*>(&pw), sizeof pw}, {c.weapon, sizeof pw}, "0x1886a60 weapon", i);
    held += pw.tapHold != 0;
    zeroed += ld<uint32_t>(c.weapon + 0x6d8) == 0;
    base += want == c.baseWord;
  }
  std::fprintf(stderr, "%d cases: %ld ended with a hold, %ld without, %ld from the base read\n", n, held, zeroed, base);
  return k.report();
}
