// Oracle test of the HeroWeaponManagerLocal accessors (port/state/weapon_manager.cpp, msm2/weapon_manager.h): 0x115c140, 0x115cb90, 0x115cbb0, 0x115b440,
// 0x115ca20, 0x115d990, 0x115e0e0, 0x115dd50, vf +0x108 0x115ab10, 0x115db00, 0x115c720, 0x115dfb0, 0x115e000 (with 0x146f8c0) on random managers and callee
// answers. The originals run from Spider-Man2.exe with 0x3746780 and 0x146f8c0 real; the weapon lookups, the slot calls, the component lookups, the weapon's
// vf +0x440, the +0x60 object's vf +0x70 and 0x3673d70 are logging stubs. Compares results, call logs and the manager's bytes. Needs the game files.
// Usage: state_weapon_manager_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/weapon_manager.h"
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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, 0.5f, 1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 8];
}
enum Call : uint32_t { kWeapon = 1, kSlot, kCount, kVf440, kFind, kTime, kVf70 };
constexpr int kSlots = 4;
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t mgr[0x940] = {}, weapon[0x20] = {}, slot[kSlots][0x80] = {}, ctx[0x200] = {}, obj60[0x20] = {}, obj120[0x80] = {}, actor[0x100] = {},
                      firing[0x200] = {};
  const void* wvt[0x100] = {};
  const void* ovt[0x40] = {};
  const uint8_t* base;
  bool weaponOk, hasSlot[kSlots], compat[kSlots][kSlots], hasFiring, vf70;
  uint32_t count;
  float time;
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
int slotIndex(const void* p) {
  for (int i = 0; i < kSlots; i++)
    if (p == c.slot[i]) return i;
  std::abort();
}

MSABI void* s_weapon(void* m, uint32_t h) {
  (void)m;
  val(1, kWeapon), val(1, h);
  return c.weaponOk ? c.weapon : nullptr;
}
MSABI void* s_slot(void* w, uint32_t i) {
  if (w != c.weapon) std::abort();
  val(1, kSlot), val(1, i);
  return i < kSlots && c.hasSlot[i] ? c.slot[i] : nullptr;
}
MSABI uint32_t s_count(void*) { return val(1, kCount), c.count; }
MSABI bool s_vf440(void* w, void* a, void* b) {
  val(1, kVf440), val(1, slotIndex(a)), val(1, slotIndex(b));
  return c.compat[slotIndex(a)][slotIndex(b)];
}
void* find(const uint8_t* p, uint32_t off, const void* cls) {
  if (p - off != c.actor || uint32_t(uint64_t(cls) - uint64_t(c.base)) != 0xb2639b0) std::abort();
  val(1, kFind);
  return c.hasFiring ? c.firing : nullptr;
}
MSABI void* s_findA(const uint8_t* p, const void* cls) { return find(p, 0x80, cls); }
MSABI void* s_findB(const uint8_t* p, const void* cls) { return find(p, 0x58, cls); }
MSABI float s_time(void* t) { return t == c.firing ? (val(1, kTime), c.time) : (std::abort(), 0.0f); }
MSABI bool s_vf70(void*, uint32_t a) { return val(1, kVf70), val(1, a), c.vf70; }

struct Port final : WeaponManagerEnv {
  uint64_t WeaponOf(uint32_t h) override { return val(0, kWeapon), val(0, h), c.weaponOk ? uint64_t(c.weapon) : 0; }
  bool SlotKind(uint64_t, uint32_t i, uint32_t* kind) override {
    val(0, kSlot), val(0, i);
    if (!(i < kSlots && c.hasSlot[i])) return false;
    *kind = ld<uint32_t>(c.slot[i] + 0x60);
    return true;
  }
  uint32_t SlotCount(uint64_t) override { return val(0, kCount), c.count; }
  bool SlotsCompatible(uint64_t, uint32_t a, uint32_t b) override { return val(0, kVf440), val(0, int(a)), val(0, int(b)), c.compat[a][b]; }
  uint32_t Frame() override { return ld<uint32_t>(c.base + 0xc10e708); }
  uint64_t TimeBits() override { return ld<uint64_t>(c.base + 0xc10e6e0); }
  bool HasObj60() override { return ld<uint64_t>(c.ctx + 0x60) != 0; }
  bool Obj60Vf70(uint32_t a) override { return val(0, kVf70), val(0, a), c.vf70; }
  bool HasObj120() override { return ld<uint64_t>(c.ctx + 0x120) != 0; }
  uint32_t Obj120F68() override { return ld<uint32_t>(c.obj120 + 0x68); }
  uint64_t FiringComp() override { return val(0, kFind), c.hasFiring ? uint64_t(c.firing) : 0; }
  uint8_t FiringF194(uint64_t) override { return ld<uint8_t>(c.firing + 0x194); }
  float FiringF17c(uint64_t) override { return ld<float>(c.firing + 0x17c); }
  float FiringTime(uint64_t) override { return val(0, kTime), c.time; }
};
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_weapon_manager_oracle"};
  Rng r(61);
  c.base = &o.exe.ref<uint8_t>(0);
  const std::pair<uint32_t, const void*> patches[] = {{0x3747290, (const void*)&s_weapon}, {0x185a9b0, (const void*)&s_slot},
                                                      {0x3737980, (const void*)&s_count},  {0x29bd860, (const void*)&s_findA},
                                                      {0x29bea20, (const void*)&s_findB},  {0x3673d70, (const void*)&s_time}};
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.wvt[0x440 / 8] = (const void*)&s_vf440;
  c.ovt[0x70 / 8] = (const void*)&s_vf70;
  put<uint64_t>(c.weapon, uint64_t(c.wvt));
  put<uint64_t>(c.obj60, uint64_t(c.ovt));
  auto f_mode = o.fn<MSABI int32_t (*)(void*)>(0x115c140);
  auto f_setMode = o.fn<MSABI void (*)(void*, int32_t)>(0x115cb90);
  auto f_setOv = o.fn<MSABI void (*)(void*, int32_t)>(0x115cbb0);
  auto f_clrOv = o.fn<MSABI void (*)(void*)>(0x115b440);
  auto f_setState = o.fn<MSABI void (*)(void*, uint8_t)>(0x115ca20);
  auto f_clr928 = o.fn<MSABI void (*)(void*)>(0x115d990);
  auto f_done = o.fn<MSABI void (*)(void*)>(0x115e0e0);
  auto f_ready = o.fn<MSABI bool (*)(void*)>(0x115dd50);
  auto f_can = o.fn<MSABI bool (*)(void*)>(0x115ab10);
  auto f_sel = o.fn<MSABI void (*)(void*, uint64_t*, uint32_t*)>(0x115db00);
  auto f_act = o.fn<MSABI bool (*)(void*)>(0x115c720);
  auto f_start = o.fn<MSABI bool (*)(void*)>(0x115dfb0);
  auto f_over = o.fn<MSABI bool (*)(void*)>(0x115e000);
  enum Fn { kMode, kSetMode, kSetOv, kClrOv, kSetState, kClr928, kDone, kReady, kCan, kSel, kAct, kStart, kOver, kFns };
  static const char* names[kFns] = {"0x115c140", "0x115cb90", "0x115cbb0", "0x115b440", "0x115ca20", "0x115d990", "0x115e0e0",
                                    "0x115dd50", "0x115ab10", "0x115db00", "0x115c720", "0x115dfb0", "0x115e000"};
  static Port port;
  alignas(16) static uint8_t mo[0x940], mp[0x940];
  long trues[kFns] = {}, moved = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      c.weaponOk = r.chance(85);
      for (int a = 0; a < kSlots; a++) {
        c.hasSlot[a] = r.chance(80);
        put<uint32_t>(c.slot[a] + 0x60, r.chance(80) ? uint32_t(r.next() % 2) : uint32_t(r.next() % 4));
        for (int b = 0; b < kSlots; b++) c.compat[a][b] = r.chance(50);
      }
      c.count = r.chance(10) ? 0 : uint32_t(r.next() % 6);
      c.hasFiring = r.chance(70), c.vf70 = r.chance(40);
      c.time = r.chance(10) ? ext(r) : r.uni(0, 1);
      put<uint8_t>(c.firing + 0x194, r.chance(50) ? 0 : uint8_t(r.next()));
      put<float>(c.firing + 0x17c, r.chance(15) ? c.time : r.chance(10) ? ext(r) : r.uni(0, 1));
      put<uint64_t>(c.ctx + 0x60, r.chance(70) ? uint64_t(c.obj60) : 0);
      put<uint64_t>(c.ctx + 0x120, r.chance(70) ? uint64_t(c.obj120) : 0);
      put<uint32_t>(c.obj120 + 0x68, r.chance(50) ? 0 : uint32_t(r.next()));
      put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 2);
      o.exe.ref<uint32_t>(0xc10e708) = uint32_t(r.next());
      o.exe.ref<uint64_t>(0xc10e6e0) = r.next();
      for (uint32_t off = 0; off < sizeof mo; off += 8) put<uint64_t>(mo + off, r.next());
      put<uint64_t>(mo + 0x10, uint64_t(c.actor));
      put<uint64_t>(mo + 0x8d8, uint64_t(c.ctx));
      put<uint8_t>(mo + 0x744, r.chance(50) ? 0 : uint8_t(r.next()));
      put<uint32_t>(mo + 0x82c, uint32_t(r.next() % 4));
      put<uint32_t>(mo + 0x914, r.chance(50) ? (r.chance(50) ? 1u : 9u) : uint32_t(r.next() % 12));
      put<uint32_t>(mo + 0x910, uint32_t(r.next() % 5));
      for (uint32_t off : {0x858u, 0x85cu}) put<float>(mo + off, r.chance(55) ? 0.0f : r.chance(10) ? ext(r) : r.uni(0, 3));
      put<int32_t>(mo + 0x87c, r.chance(50) ? 0 : r.chance(30) ? int32_t(r.next()) : int32_t(r.next() % 5));
      std::memcpy(mp, mo, sizeof mo);
      for (auto& l : c.log) l.clear();
      WeaponManager& pm = *reinterpret_cast<WeaponManager*>(mp);
      const int32_t v = int32_t(r.next() % 6);
      const uint8_t sv = uint8_t(r.next());
      uint64_t want = 0, got = 0, wantSlot = 0, gotSlot = 0;
      uint32_t wantH = 0, gotH = 0;
      switch (f) {
        case kMode: want = uint32_t(f_mode(mo)), got = uint32_t(WeaponMode(pm)); break;
        case kSetMode: f_setMode(mo, v), SetMode(pm, v, port); break;
        case kSetOv: f_setOv(mo, v), SetOverride(pm, v, port); break;
        case kClrOv: f_clrOv(mo), ClearOverride(pm, port); break;
        case kSetState: f_setState(mo, sv), SetState(pm, sv); break;
        case kClr928: f_clr928(mo), ClearF928(pm); break;
        case kDone: f_done(mo), FireDone(pm, port); break;
        case kReady: want = f_ready(mo), got = Ready(pm, port); break;
        case kCan: want = f_can(mo), got = CanFire(pm, port); break;
        case kSel: f_sel(mo, &wantSlot, &wantH), SelectedSlot(pm, &gotSlot, &gotH, port); break;
        case kAct: want = f_act(mo), got = FiringActive(port); break;
        case kStart: want = f_start(mo), got = FiringStarted(port); break;
        case kOver: want = f_over(mo), got = FiringOver(port); break;
      }
      if (f == kSel) {
        k.eq_u32(uint32_t(gotSlot), uint32_t(wantSlot), names[f], i);
        k.eq_u32(uint32_t(gotSlot >> 32), uint32_t(wantSlot >> 32), names[f], i);
        k.eq_u32(gotH, wantH, names[f], i);

        moved += ld<uint32_t>(mo + 0x910) != uint32_t(wantSlot);
      } else if (f == kMode || f == kReady || f == kCan || f >= kAct) {
        k.eq_u32(uint32_t(got), uint32_t(want), names[f], i);
      }
      trues[f] += want != 0;
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({mp, sizeof mp}, {mo, sizeof mo}, names[f], i);
    }
  }
  std::fprintf(stderr, "true results:");
  for (int f = 0; f < kFns; f++) std::fprintf(stderr, " %ld", trues[f]);
  std::fprintf(stderr, "\n");
  return k.report();
}
