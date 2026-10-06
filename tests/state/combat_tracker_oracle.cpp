// CombatTracker's update 0xa596f0 against the exe: the state setters 0xa59330 / 0xa59450 / 0xa59530 and the
// components (0x29bd7b0 on +0x58 / +0x5c, the second's vf+0x60) are stubs that log and change the tracker the same way
// on both sides.
#include "msm2/combat_tracker.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace msm2::combat;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t v = 0x5c0ba7d1e4f3a291ull;
  uint64_t next() {
    v ^= v << 13;
    v ^= v >> 7;
    return v ^= v << 17;
  }
  float number() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc021ab, 0xbf800000, 0x3f800000};
    return next() % 4 ? float(int(next() % 2000) - 400) * 0.01f
                      : std::bit_cast<float>(special[next() % std::size(special)]);
  }
};
struct Comp {
  uint8_t b[0x10000];
};
struct NearComp {
  const void* vtbl;
};
struct Context {
  CombatTracker* t;
  Comp attackers;
  NearComp near;
  bool hasAttackers, hasNear, nearResult;
  std::vector<uint32_t> log[2];
} c;
const void* nearVtbl[16];
void enter(CombatTracker& t, int which, int s) {
  c.log[s].push_back(0x100 + which);
  t.state = int8_t(which);
  if (which == 3) t.f80 = 6, t.f84 = -1.0f;
  if (which == 2) t.f80 = 2, t.f84 = -1.0f;
  if (which == 1) t.fa8 |= 2, t.f9c = t.fa0;
}
MSABI void s_enter3(CombatTracker* t) { enter(*t, 3, 1); }
MSABI void s_enter2(CombatTracker* t) { enter(*t, 2, 1); }
MSABI void s_enter1(CombatTracker* t) { enter(*t, 1, 1); }
MSABI void* s_resolve(uint32_t* h) {
  if (h == &c.t->attackers) {
    c.log[1].push_back(0x200);
    return c.hasAttackers ? &c.attackers : nullptr;
  }
  if (h == &c.t->near) {
    c.log[1].push_back(0x201);
    return c.hasNear ? &c.near : nullptr;
  }
  std::abort();
}
MSABI bool s_near(NearComp*, uint32_t f98) {
  c.log[1].push_back(0x300);
  c.log[1].push_back(f98);
  return c.nearResult;
}
struct Env final : CombatTrackerEnv {
  int32_t mode = 0;
  int32_t Mode() override { return mode; }
  bool Attackers(int32_t* n) override {
    c.log[0].push_back(0x200);
    if (!c.hasAttackers) return false;
    std::memcpy(n, c.attackers.b + 0xfff4, 4);
    return true;
  }
  bool Near(uint32_t f98, bool* r) override {
    c.log[0].push_back(0x201);
    if (!c.hasNear) return false;
    c.log[0].push_back(0x300);
    c.log[0].push_back(f98);
    *r = c.nearResult;
    return true;
  }
  void Enter3() override { enter(*c.t, 3, 0); }
  void Enter2() override { enter(*c.t, 2, 0); }
  void Enter1() override { enter(*c.t, 1, 0); }
};
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0xa59330, reinterpret_cast<const void*>(&s_enter3));
  o.exe.patch_jump(0xa59450, reinterpret_cast<const void*>(&s_enter2));
  o.exe.patch_jump(0xa59530, reinterpret_cast<const void*>(&s_enter1));
  o.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_resolve));
  nearVtbl[12] = reinterpret_cast<const void*>(&s_near);
  c.near.vtbl = nearVtbl;
  auto update = o.fn<MSABI void (*)(CombatTracker*, float)>(0xa596f0);
  int32_t& mode = o.exe.ref<int32_t>(0xc1e5a60);
  ts::Checker check{"state_combat_tracker_oracle"};
  Rng r;
  Env e;
  static CombatTracker a, b;
  uint64_t states[4] = {};
  for (uint64_t i = 0; i < 300000; ++i) {
    auto* p = reinterpret_cast<uint8_t*>(&a);
    for (size_t k = 0; k < sizeof a; ++k) p[k] = uint8_t(r.next());
    a.state = int8_t(r.next() % 5);
    a.f80 = int32_t(r.next() & 0xe);
    a.f84 = r.number();
    a.f88 = r.number();
    a.f8c = uint32_t(r.next() & 7);
    a.f90 = int32_t(r.next() % 3) - 1;
    a.f9c = r.number();
    a.fa0 = r.number();
    a.fa4 = r.number();
    a.fb0 = r.next() % 4 == 0;
    const int32_t m = int32_t(r.next() % 5);
    const int32_t n = r.next() % 3 ? 0 : int32_t(r.next() % 4);
    std::memcpy(c.attackers.b + 0xfff4, &n, 4);
    c.hasAttackers = r.next() % 4 != 0;
    c.hasNear = r.next() % 3 != 0;
    c.nearResult = r.next() & 1;
    const float dt = r.next() % 8 ? float(r.next() % 100) * 0.001f : r.number();
    b = a;
    c.log[0].clear();
    c.log[1].clear();
    mode = m;
    c.t = &a;
    update(&a, dt);
    e.mode = m;
    c.t = &b;
    CombatTrackerUpdate(b, dt, e);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(&b), sizeof b}, {reinterpret_cast<const uint8_t*>(&a), sizeof a},
                   "tracker", i);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[0].data()), c.log[0].size() * 4},
                   {reinterpret_cast<const uint8_t*>(c.log[1].data()), c.log[1].size() * 4}, "calls", i);
    if (a.state >= 1 && a.state <= 3) ++states[a.state];
    if (check.failed >= 20) return check.report();
  }
  std::printf("300000 cases; after: state 1 %llu, 2 %llu, 3 %llu\n", (unsigned long long)states[1],
              (unsigned long long)states[2], (unsigned long long)states[3]);
  return check.report();
}
