// IdleChargeJump processor reset/enter/anim/phaseA and driver vf22 vs the exe, with logging callee boundaries.
// Random full objects, changing virtual-call outputs, missing/cached graph clips and special timer floats.
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_idle_charge_jump.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {
struct Rng {
  uint64_t state = 0xb839165975bcc8cfull;
  uint64_t next() {
    uint64_t z = (state += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float number() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x3f800000, 0x7f800000, 0xff800000,
                                    0x7fc052a1, 0xffc01234, 1, 0x80000001};
    if (next() % 5 == 0) return std::bit_cast<float>(special[next() % std::size(special)]);
    return float(next() >> 40) * 0x1p-20f - 8.0f;
  }
  template <class T> void bytes(T& v) {
    for (size_t i = 0; i < sizeof v; ++i) reinterpret_cast<uint8_t*>(&v)[i] = uint8_t(next());
  }
};
enum Call : uint32_t { kReset, kVar, kEnter, kGraphHas, kIdleAnim, kPhase, kUpdate, kCombatMode, kHandle, kTimes, kRandom,
                       kLegIk, kIdleExit, kCount };
struct Context {
  IdleChargeJumpProc p;
  IdleDriver d;
  IdleData data;
  alignas(16) std::array<uint8_t, 0x330> cache{};
  alignas(16) std::array<uint8_t, 0x750> combat{};
  alignas(16) std::array<uint8_t, 0x10> handle{};
  alignas(16) std::array<uint8_t, 0x10> graph{}, tm{};
  std::array<const void*, 0x30> procVtable{};
  std::array<const void*, 0x10> tmVtable{};
  const uint8_t* base;
  bool hasCombat, hasHandle, idleExit;
  uint8_t graphHas;
  uint32_t idleAnim, random, updateXor;
  float from, to;
  std::vector<uint8_t> log[2];
  uint64_t counts[kCount]{};
} c;
void need(bool yes) { if (!yes) std::abort(); }
template <class T> void put(void* where, const T& v) { std::memcpy(where, &v, sizeof v); }
template <class T> T get(const void* where) { T v; std::memcpy(&v, where, sizeof v); return v; }
template <class T> void val(int side, const T& v) {
  const auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[side].insert(c.log[side].end(), b, b + sizeof v);
}
void call(int side, Call k) { val(side, uint32_t(k)); if (side) ++c.counts[k]; }
void reset(int side) {
  call(side, kReset);
  c.p.idle.fidgets = c.p.idle.combatFidgets = 1;
  c.p.idle.base[0x20] ^= 0x59;
}
void enter(int side, const IdleData& d) {
  call(side, kEnter), val(side, d);
  c.p.idle.f169 = d.flags >> 1 & 1;
  c.p.idle.fidgets ^= 0x31;
}
void update(int side, float dt) {
  call(side, kUpdate), val(side, dt);
  c.p.idle.combat ^= c.updateXor;
  c.p.idle.timerDone ^= 1;
}
void combatMode(int side) { call(side, kCombatMode); c.combat[0x747] ^= 0x25; }
void legIk(int side) { call(side, kLegIk); c.p.idle.noLegIk ^= 1; }
uint32_t combatHandle(int side) {
  call(side, kHandle);
  return c.hasHandle ? ((get<uint16_t>(c.handle.data() + 8) & 0x7ff) << 20) |
                           (get<uint32_t>(c.handle.data() + 12) & 0xfffff) : 0;
}

MSABI void s_var(void* g, uint32_t hash, uint32_t value) {
  need(g == c.graph.data()); call(1, kVar), val(1, hash), val(1, value);
}
MSABI void s_reset(void* p) { need(p == &c.p); reset(1); }
MSABI void s_enter(void* p, const IdleData* d) { need(p == &c.p && d == &c.data); enter(1, *d); }
MSABI uint8_t s_graphHas(void* g, uint32_t anim) {
  need(g == c.graph.data()); call(1, kGraphHas), val(1, anim); return c.graphHas;
}
MSABI uint32_t s_idleAnim(void* p, int32_t mode) {
  need(p == &c.p); call(1, kIdleAnim), val(1, mode); return c.idleAnim;
}
MSABI void s_phase(void* p, const uint8_t* cls, uint32_t zero, float dt) {
  need(p == &c.p && cls == c.base + kIdleClass && !zero); call(1, kPhase), val(1, dt);
}
MSABI void s_update(void* p, float dt) { need(p == &c.p); update(1, dt); }
MSABI void s_combatMode(void* p) { need(p == &c.p); combatMode(1); }
MSABI void* s_handle(void* combat, uint32_t zero) {
  need(combat == (c.hasCombat ? c.combat.data() : nullptr) && !zero);
  call(1, kHandle); return c.hasHandle ? c.handle.data() : nullptr;
}
MSABI void s_times(void* p, float* a, float* b, float* from, float* to) {
  need(p == &c.p && !a && !b && from && to); call(1, kTimes); *from = c.from, *to = c.to;
}
MSABI uint32_t s_random() { call(1, kRandom); return c.random; }
MSABI void s_legIk(void* p) { need(p == &c.p); legIk(1); }
MSABI bool s_idleExit(void* tm, uint8_t force, uint32_t a3, uint32_t a4, uint8_t animFlag,
                      uint32_t anim, const Vec3* dir, float speed, uint8_t a9, uint8_t a10,
                      uint8_t a11, uint8_t a12, float ease, uint8_t a14) {
  need(tm == c.tm.data() && force == 1 && !a3 && !a4 && animFlag == 1 && !dir && speed == 1.0f &&
       !a9 && a10 == 1 && !a11 && !a12 && ease == 0.0f && !a14);
  call(1, kIdleExit), val(1, anim); return c.idleExit;
}

struct Port final : IdleChargeJumpEnv {
  void IdleReset() override { reset(0); }
  void SetGraphVar(uint32_t h, uint32_t v) override { call(0, kVar), val(0, h), val(0, v); }
  void IdleOnEnter(const IdleData& d) override { enter(0, d); }
  bool HasCombat() override { return c.hasCombat; }
  void CombatFlag() override { put(c.combat.data() + 0x744, get<uint32_t>(c.combat.data() + 0x744) | 0x4000u); }
  uint8_t GraphHas(uint32_t a) override { call(0, kGraphHas), val(0, a); return c.graphHas; }
  uint32_t IdleAnim(int32_t mode) override { call(0, kIdleAnim), val(0, mode); return c.idleAnim; }
  void PhaseBegin(float dt) override { call(0, kPhase), val(0, dt); }
  void Update(float dt) override { update(0, dt); }
  void CombatMode() override { combatMode(0); }
  uint32_t CombatHandle() override { return combatHandle(0); }
  void Times(float* from, float* to) override { call(0, kTimes); *from = c.from, *to = c.to; }
  uint32_t Random() override { call(0, kRandom); return c.random; }
  void LegIk() override { legIk(0); }
  bool IdleExit(uint32_t a) override { call(0, kIdleExit), val(0, a); return c.idleExit; }
};

void randomize(Rng& r) {
  r.bytes(c.p), r.bytes(c.d), r.bytes(c.data), r.bytes(c.combat), r.bytes(c.handle);
  c.hasCombat = r.next() & 1, c.hasHandle = r.next() & 1, c.idleExit = r.next() & 1;
  c.graphHas = uint8_t(r.next()), c.idleAnim = uint32_t(r.next());
  c.random = uint32_t(r.next()), c.updateXor = r.next() % 3 ? 0 : uint32_t(r.next());
  c.from = r.number(), c.to = r.number();
  // Exercise cached presence, including a raw noncanonical byte; other cases force GraphHas.
  c.p.checkedAnim = r.next() % 3 == 0 ? 0xf6231f8b : r.next() % 2 ? 0x966648f2 : uint32_t(r.next());
  const uint32_t handle = c.hasHandle ? ((get<uint16_t>(c.handle.data() + 8) & 0x7ff) << 20) |
                           (get<uint32_t>(c.handle.data() + 12) & 0xfffff) : 0;
  if (r.next() % 2) c.p.idle.combat = handle ^ c.updateXor;
  put(c.p.idle.base, c.procVtable.data());
  put(c.p.idle.base + 0xf0, c.cache.data());
  put(c.cache.data() + 0x50, c.graph.data());
  put(c.cache.data() + 0xd0, c.hasCombat ? c.combat.data() : nullptr);
  put(c.d.pad100 + 0x10, c.tm.data());
  for (auto& log : c.log) log.clear();
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  const int cases = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Oracle& o = ts::Oracle::get();
  c.base = o.exe.at(0);
  for (auto [rva, fn] : {std::pair<uint32_t, const void*>{0x28ce990, (const void*)&s_var},
                         {0x1360230, (const void*)&s_reset},
                         {0x1360320, (const void*)&s_enter}, {0x28cd810, (const void*)&s_graphHas},
                         {0x1360fb0, (const void*)&s_idleAnim}, {0x29ba030, (const void*)&s_phase},
                         {0x3747230, (const void*)&s_handle}, {0x307ec20, (const void*)&s_random}})
    o.exe.patch_jump(rva, fn);
  c.procVtable[0xa0 / 8] = (const void*)&s_update;
  c.procVtable[0xf8 / 8] = (const void*)&s_combatMode;
  c.procVtable[0xe8 / 8] = (const void*)&s_times;
  c.procVtable[0xa8 / 8] = (const void*)&s_legIk;
  c.tmVtable[0x68 / 8] = (const void*)&s_idleExit;
  put(c.tm.data(), c.tmVtable.data());
  const auto resetFn = o.fn<MSABI void (*)(void*)>(0x1362bd0);
  const auto enterFn = o.fn<MSABI void (*)(void*, const IdleData*)>(0x1362c10);
  const auto animFn = o.fn<MSABI uint32_t (*)(void*, int32_t)>(0x1362c80);
  const auto phaseFn = o.fn<MSABI void (*)(void*, float)>(0x1362960);
  const auto stanceFn = o.fn<MSABI bool (*)(void*)>(0x1362f40);
  Port port;
  Rng r;
  ts::Checker check{"state_idle_charge_jump_oracle"};
  for (int i = 0; i < cases; ++i) {
    for (int f = 0; f < 5; ++f) {
      randomize(r);
      const int32_t modes[] = {0, 1, 2, 3, 4, -1, INT32_MIN, INT32_MAX};
      const int32_t mode = modes[r.next() % std::size(modes)];
      const float dt = r.number();
      const auto beforeP = c.p;
      const auto beforeD = c.d;
      const auto beforeCombat = c.combat;
      uint32_t want = 0, got = 0;
      if (f == 0) resetFn(&c.p);
      else if (f == 1) enterFn(&c.p, &c.data);
      else if (f == 2) want = animFn(&c.p, mode);
      else if (f == 3) phaseFn(&c.p, dt);
      else want = stanceFn(&c.d);
      const auto wantP = c.p;
      const auto wantD = c.d;
      const auto wantCombat = c.combat;
      c.p = beforeP, c.d = beforeD, c.combat = beforeCombat;
      if (f == 0) IdleChargeJumpReset(c.p, port);
      else if (f == 1) IdleChargeJumpOnEnter(c.p, c.data, port);
      else if (f == 2) got = IdleChargeJumpAnim(c.p, mode, port);
      else if (f == 3) IdleChargeJumpPhaseA(c.p, dt, port);
      else got = IdleChargeJumpStance(c.d, port);
      char label[40];
      std::snprintf(label, sizeof label, "function %d result", f);
      check.eq_u32(got, want, label, i);
      check.eq_bytes({reinterpret_cast<const uint8_t*>(&c.p), sizeof c.p},
                     {reinterpret_cast<const uint8_t*>(&wantP), sizeof wantP}, "processor", i);
      check.eq_bytes({reinterpret_cast<const uint8_t*>(&c.d), sizeof c.d},
                     {reinterpret_cast<const uint8_t*>(&wantD), sizeof wantD}, "driver", i);
      check.eq_bytes(c.combat, wantCombat, "combat", i);
      check.eq_bytes(c.log[0], c.log[1], "calls", i);
      if (check.failed >= 20) return check.report();
    }
  }
  std::printf("%d cases; original calls: graph checks %llu, fallback anim %llu, timer resets %llu, idle exits %llu\n",
              cases, (unsigned long long)c.counts[kGraphHas], (unsigned long long)c.counts[kIdleAnim],
              (unsigned long long)c.counts[kTimes], (unsigned long long)c.counts[kIdleExit]);
  return check.report();
}
