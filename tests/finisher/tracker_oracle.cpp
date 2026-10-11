// Oracle test of port/finisher/tracker.cpp: the WAMFinisherStateTracker functions of Spider-Man2.exe run on random fake
// objects beside the port. Under test (real code): 0xfc4500 level, 0xfc4580 CanFinish, 0xfc4320 CanKill, 0xfc4440 damage
// scale, 0xfc4570, 0xfc4cc0 / 0xfc4cd0 FinisherLocked, 0xfc3a10 configure, 0xfc3a80 OnActivate, 0xfc4a40 the state,
// 0xfc3c10 the batch update, the node decisions 0xfd7700 / 0xfd7770. Real helpers: 0xfb94e0 (user flags), 0x69ade0.
// Stubbed (answered from the fake world, every call logged with its arguments and compared in order): the handle lookup
// 0x29bd7b0, the component lookups 0x29bd860 / 0x29bea20, ClassInfo_IsA 0x29ba530, 0xfc41b0, 0x3470de0, 0x447080, 0x36a60a0,
// 0xfb5500, 0x5ea5b0, 0x4b1010, 0xfb9c50, 0xfc35d0, 0x3ef7d0, 0x760810, 0x3f1c40, 0x28a8970, 0x10b7370, the base component
// configure 0x29b9e00 / 0x29b9e50, the graph runtime 0x2bbed00 / 0x2bc5ec0 / 0x2bc5dd0.
// Usage: finisher_tracker_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/finisher.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::finisher;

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
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  float f(float scale, std::initializer_list<float> edges = {}) {
    const uint64_t k = next() % 40;
    if (k < 2) return 0.0f;
    if (k == 2) return -0.0f;
    if (k == 3) return __builtin_bit_cast(float, 0x7fc00000u);
    if (k == 4) return __builtin_bit_cast(float, 0xffc00000u | uint32_t(next() & 0x3fffff));
    if (k == 5) return chance(50) ? INFINITY : -INFINITY;
    if (k == 6) return __builtin_bit_cast(float, uint32_t(next() & 0x807fffff));
    if (k < 20 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  uint32_t flags32() {  // WAMTarget flag words: the bits the code tests are kept likely
    uint32_t v = uint32_t(next());
    if (chance(50)) v &= uint32_t(next());
    if (chance(15)) v = 0;
    if (chance(20)) v |= 1u << (next() % 32);
    return v;
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

// ---- the fake world --------------------------------------------------------------------------------------------
constexpr uint32_t kHT = 0x11, kHH = 0x22, kHB = 0x33, kHP = 0x44, kHH2 = 0x55, kHTrk = 0x66;  // handles that can resolve
alignas(16) uint8_t g_t[0x80], g_tp[0x80], g_ts[3][0x80], g_tsp[3][0x80];
alignas(16) uint8_t g_actor[0x100], g_wactor[0x100], g_hactor[0x100];
alignas(16) uint8_t g_wt[0x200], g_health[0x200], g_health2[0x200], g_bot[0x200], g_part[0x200], g_excl[0x60];
alignas(16) uint8_t g_user[0x190], g_holder[0x100], g_wcomp[0x100], g_weapon[0x500], g_melee[0xf88], g_5ea[0x40];
alignas(16) uint8_t g_aT[0x400], g_aH[0x400], g_aB[0x400], g_aR[0x400], g_cfg[0x100];
alignas(16) uint8_t g_ctx[0x150], g_ctxHolder[0x100], g_node[0x40];
void* g_hvt[16];
void* g_bvt[128];
uint8_t g_clsOk[16], g_clsBad[16];

struct World {
  bool hasWT, hasHealth, hasHealth2, hasBot, hasPart, hasExcl;
  bool hostile, nearGround, has5ea, t4b1010, part[16], blocker[2];
  bool hasHero, hasUser, hasHolder, hasMelee, hasWA, hasWC, hasW760;
  bool botType8, botTypeA;
  bool hasHR, hasHRCfg, hasTrk;
  bool hasAT, hasAH, hasAB;
  bool hasCtx;
  float threshold;
  int blockerAsks;
} W;

struct Log {
  uint32_t id;
  uint64_t a, b;
  bool operator==(const Log& o) const { return id == o.id && a == o.a && b == o.b; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
enum : uint32_t {
  kLResolve = 1, kLVf48, kLIsA, kLBlock, kLFraction, kLPhase, kLHostile, kLNear, kL5ea, kL4b1, kLThresh, kLPart, kLWA,
  kL760, kLKind, kLType, kLVf50, kLHero, kLMelee, kLSlot,
};
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0) { g_log->push_back({id, a, b}); }

const uint8_t* ResolveHandle(uint32_t h) {
  switch (h) {
    case kHT: return W.hasWT ? g_wt : nullptr;
    case kHH: return W.hasHealth ? g_health : nullptr;
    case kHH2: return W.hasHealth2 ? g_health2 : nullptr;
    case kHB: return W.hasBot ? g_bot : nullptr;
    case kHP: return W.hasPart ? g_part : nullptr;
    case kHTrk: return W.hasTrk ? g_t : nullptr;
  }
  return nullptr;
}

uint64_t g_base;  // exe base

// ---- stubs for the exe ------------------------------------------------------------------------------------------
MSABI void* s_resolve(const uint32_t* h) {
  L(kLResolve, *h);
  return const_cast<uint8_t*>(ResolveHandle(*h));
}
MSABI void* s_vf48(uint8_t* c) {
  L(kLVf48, uint64_t(c));
  return c[0x1f9] ? g_clsOk : g_clsBad;
}
MSABI uint8_t s_isa(const uint8_t* a, const uint8_t* b) {
  L(kLIsA, uint64_t(a), uint64_t(b));
  return a == g_clsOk && b == reinterpret_cast<const uint8_t*>(g_base + 0xad82720);
}
MSABI uint8_t s_vf50(uint8_t* c) {
  L(kLVf50, uint64_t(c));
  return c[0x1f8];
}
MSABI uint64_t s_blocker(void* actor, uint8_t derived) {
  L(kLBlock, uint64_t(actor), derived);
  return W.blocker[derived & 1] ? 0x1234 : 0;
}
MSABI float s_fraction(uint8_t* c) {
  L(kLFraction, uint64_t(c));
  return get<float>(c, 0x1f0);
}
MSABI float s_phase(uint8_t* c) {
  L(kLPhase, uint64_t(c));
  return get<float>(c, 0x1f4);
}
MSABI uint8_t s_hostile(void* a, void* b) {
  L(kLHostile, uint64_t(a), uint64_t(b));
  return W.hostile;
}
MSABI uint8_t s_near(void* a) {
  L(kLNear, uint64_t(a));
  return W.nearGround;
}
MSABI void* s_5ea(void* a, uint8_t one) {
  L(kL5ea, uint64_t(a), one);
  return W.has5ea ? g_5ea : nullptr;
}
MSABI uint8_t s_4b1(void* c) {
  L(kL4b1, uint64_t(c));
  return W.t4b1010;
}
MSABI float s_thresh(void* u) {
  L(kLThresh, uint64_t(u));
  return W.threshold;
}
MSABI uint8_t s_part(void* p, int what) {
  L(kLPart, uint64_t(p), uint64_t(what));
  return W.part[what & 15];
}
MSABI void* s_wa(void* bot) {
  L(kLWA, uint64_t(bot));
  return W.hasWA ? g_wactor : nullptr;
}
MSABI void* s_760(void* c) {
  L(kL760, uint64_t(c));
  return W.hasW760 ? g_weapon : nullptr;
}
MSABI int s_kind(void* bot) {
  L(kLKind, uint64_t(bot));
  return get<int>(static_cast<uint8_t*>(bot), 0x20);
}
MSABI uint8_t s_type(void* bot, int t) {
  L(kLType, uint64_t(bot), uint64_t(t));
  return t == 8 ? W.botType8 : W.botTypeA;
}
MSABI void* s_hero(void*) {
  L(kLHero);
  return W.hasHero ? g_hactor : nullptr;
}
MSABI void* s_melee(void* holder) {
  L(kLMelee, uint64_t(holder));
  return W.hasMelee ? g_melee : nullptr;
}
MSABI void s_ignore() {}

bool Is(const uint8_t* table, uint8_t* actor) { return table == actor + 0x80 || table == actor + 0x58; }
void* FindIn(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  if (Is(table, g_actor)) {
    if (c == 0xb2174c0) return W.hasExcl ? g_excl : nullptr;
    if (c == 0xb2173d0) return W.hasAT ? g_aT : nullptr;
    if (c == 0xc21e6b0) return W.hasAH ? g_aH : nullptr;
    if (c == 0xad6ec60) return W.hasAB ? g_aB : nullptr;
    if (c == 0xadf08f0) return W.hasHR ? g_aR : nullptr;
  } else if (Is(table, g_wactor)) {
    if (c == 0xae07bf0) return W.hasWC ? g_wcomp : nullptr;
  } else if (Is(table, g_hactor)) {
    if (c == 0xb216130) return W.hasUser ? g_user : nullptr;
    if (c == 0xb221b40) return W.hasHolder ? g_holder : nullptr;
  }
  std::fprintf(stderr, "unexpected component lookup %llx\n", (unsigned long long)c);
  std::abort();
}
MSABI void* s_findA(uint8_t* table, const void* cls) { return FindIn(table, cls); }
MSABI void* s_findB(uint8_t* table, const void* cls) { return FindIn(table, cls); }
// The graph runtime: 0x2bbed00 returns the object whose +0xa8 is the WAM context; 0x2bc5ec0 gets the output slot's address
// (the node's +0x28 / +0x2c) and the node's fired output is logged; it returns null so nothing is fired further.
MSABI void* s_ctxOwner() { return g_ctxHolder; }
MSABI void* s_slot(uint8_t* slot) {
  L(kLSlot, uint64_t(slot - g_node));
  return nullptr;
}
MSABI void s_fire(void*) { std::abort(); }

// ---- the same answers for the port --------------------------------------------------------------------------------
struct PortEnv : TrackerEnv {
  Switches sw;
  const Switches& Globals() override { return sw; }
  Obj Resolve(uint32_t h) override {
    L(kLResolve, h);
    return ResolveHandle(h);
  }
  bool IsHealth(Obj c) override {
    const uint8_t* p = static_cast<const uint8_t*>(c);
    L(kLVf48, uint64_t(p));
    const uint8_t* cls = p[0x1f9] ? g_clsOk : g_clsBad;
    L(kLIsA, uint64_t(cls), g_base + 0xad82720);
    return cls == g_clsOk;
  }
  uint8_t HealthLocked(Obj c) override { return static_cast<const uint8_t*>(c)[0x1a1]; }
  float HealthMax(Obj c) override { return get<float>(static_cast<const uint8_t*>(c), 0xa0); }
  float HealthNow(Obj c) override { return get<float>(static_cast<const uint8_t*>(c), 0xd0); }
  float HealthFraction(Obj c) override {
    L(kLFraction, uint64_t(c));
    return get<float>(static_cast<const uint8_t*>(c), 0x1f0);
  }
  float HealthPhase(Obj c) override {
    L(kLPhase, uint64_t(c));
    return get<float>(static_cast<const uint8_t*>(c), 0x1f4);
  }
  Obj ResolveSelf(Obj c) override { return Resolve(get<uint32_t>(static_cast<const uint8_t*>(c), 0x1c)); }
  bool HealthDead(Obj c) override {
    L(kLVf50, uint64_t(c));
    return static_cast<const uint8_t*>(c)[0x1f8];
  }
  uint8_t HealthByte100(Obj c) override { return static_cast<const uint8_t*>(c)[0x100]; }
  uint32_t TargetFlagsLow(Obj wt) override { return get<uint32_t>(static_cast<const uint8_t*>(wt), 0x108); }
  uint32_t TargetFlagsHigh(Obj wt) override { return get<uint32_t>(static_cast<const uint8_t*>(wt), 0x10c); }
  uint32_t TargetPartHandle(Obj wt) override { return get<uint32_t>(static_cast<const uint8_t*>(wt), 0x68); }
  bool PartHas(Obj part, int what) override {
    L(kLPart, uint64_t(part), uint64_t(what));
    return W.part[what & 15];
  }
  bool BlockingBehavior(Actor a, bool derived) override {
    L(kLBlock, a, derived);
    return W.blocker[derived & 1];
  }
  bool AllowActiveFinishers(Actor a, uint8_t* allow) override {
    if (a != uint64_t(g_actor)) std::abort();
    if (!W.hasExcl) return false;
    *allow = g_excl[0x48];
    return true;
  }
  bool Hostile(Actor a, Actor hero) override {
    L(kLHostile, a, hero);
    return W.hostile;
  }
  bool NearGroundActor(Actor a) override {
    L(kLNear, a);
    return W.nearGround;
  }
  Obj Comp5ea5b0(Actor a) override {
    L(kL5ea, a, 1);
    return W.has5ea ? g_5ea : nullptr;
  }
  bool Test4b1010(Obj c) override {
    L(kL4b1, uint64_t(c));
    return W.t4b1010;
  }
  float UserThreshold(const wamuser::HeroWAMUser& u) override {
    L(kLThresh, uint64_t(&u));
    return W.threshold;
  }
  Obj BotWeaponActor(Obj bot) override {
    L(kLWA, uint64_t(bot));
    return W.hasWA ? g_wactor : nullptr;
  }
  Obj FindWeaponComponent(Obj) override { return W.hasWC ? g_wcomp : nullptr; }
  Obj Weapon760810(Obj c) override {
    L(kL760, uint64_t(c));
    return W.hasW760 ? g_weapon : nullptr;
  }
  float WeaponPercent(Obj w) override { return get<float>(static_cast<const uint8_t*>(w), 0x400); }
  int BotKind(Obj bot) override {
    L(kLKind, uint64_t(bot));
    return get<int>(static_cast<const uint8_t*>(bot), 0x20);
  }
  bool BotIsType(Obj bot, int t) override {
    L(kLType, uint64_t(bot), uint64_t(t));
    return t == 8 ? W.botType8 : W.botTypeA;
  }
};

struct PortActivate : ActivateEnv {
  uint32_t HandleOf(Actor a, uint32_t cls) override {
    if (a != uint64_t(g_actor)) std::abort();
    const uint8_t* c = nullptr;
    if (cls == 0xb2173d0) c = W.hasAT ? g_aT : nullptr;
    else if (cls == 0xc21e6b0) c = W.hasAH ? g_aH : nullptr;
    else if (cls == 0xad6ec60) c = W.hasAB ? g_aB : nullptr;
    else std::abort();
    return c ? get<uint32_t>(c, 0x1c) : 0;
  }
  bool HitReactLevel(Actor, uint32_t* level) override {
    if (!W.hasHR) return false;
    const uint8_t* cfg = get<const uint8_t*>(g_aR, 0x310);
    if (!cfg) return false;
    *level = get<uint32_t>(cfg, 0x6c);
    return true;
  }
};

void RandomWorld(Rng& r) {
  std::memset(&W, 0, sizeof W);
  W.hasWT = r.chance(85);
  W.hasHealth = r.chance(85);
  W.hasHealth2 = r.chance(70);
  W.hasBot = r.chance(80);
  W.hasPart = r.chance(70);
  W.hasExcl = r.chance(50);
  W.hostile = r.chance(60);
  W.nearGround = r.chance(50);
  W.has5ea = r.chance(60);
  W.t4b1010 = r.chance(50);
  for (bool& b : W.part) b = r.chance(40);
  W.blocker[0] = r.chance(10);
  W.blocker[1] = r.chance(10);
  W.hasHero = r.chance(85);
  W.hasUser = r.chance(85);
  W.hasHolder = r.chance(85);
  W.hasMelee = r.chance(85);
  W.hasWA = r.chance(60);
  W.hasWC = r.chance(70);
  W.hasW760 = r.chance(70);
  W.botType8 = r.chance(50);
  W.botTypeA = r.chance(50);
  W.hasHR = r.chance(80);
  W.hasTrk = r.chance(80);
  W.hasAT = r.chance(80);
  W.hasAH = r.chance(80);
  W.hasAB = r.chance(80);
  W.threshold = r.f(100.0f, {0.0f, 1.0f});
}

void Random(Rng& r, uint8_t* b, size_t n) {
  for (size_t i = 0; i < n; i++) b[i] = uint8_t(r.next());
}

void RandomObjects(Rng& r) {
  Random(r, g_actor, sizeof g_actor);
  put<uint16_t>(g_actor, 0x88, uint16_t(r.next() % 3));
  Random(r, g_wactor, sizeof g_wactor);
  put<uint16_t>(g_wactor, 0x88, uint16_t(r.next() % 3));
  Random(r, g_hactor, sizeof g_hactor);
  put<uint16_t>(g_hactor, 0x88, uint16_t(r.next() % 3));
  const std::initializer_list<float> hedges = {0.0f, 1.0f, 50.0f, 100.0f};
  for (uint8_t* h : {g_health, g_health2}) {
    Random(r, h, 0x200);
    put<void*>(h, 0, g_hvt);
    put<uint32_t>(h, 0x1c, r.chance(60) ? kHH : r.chance(70) ? kHH2 : 0x67u);
    put<float>(h, 0xa0, r.f(300.0f, hedges));
    put<float>(h, 0xd0, r.f(300.0f, hedges));
    put<float>(h, 0x1f0, r.f(2.0f, {0.0f, 0.5f, 1.0f}));
    put<float>(h, 0x1f4, r.f(300.0f, hedges));
    h[0x1a1] = r.chance(25);
    h[0x1f8] = r.chance(10);
    h[0x1f9] = r.chance(85);
    h[0x100] = uint8_t(r.next());
  }
  Random(r, g_bot, 0x200);
  put<void*>(g_bot, 0, g_bvt);
  put<int>(g_bot, 0x20, r.chance(30) ? 3 : r.chance(30) ? 0xa : int(r.next() % 14));
  Random(r, g_wt, sizeof g_wt);
  put<uint32_t>(g_wt, 0x108, r.flags32());
  put<uint32_t>(g_wt, 0x10c, r.flags32());
  put<uint32_t>(g_wt, 0x68, r.chance(75) ? kHP : 0xaau);
  put<uint32_t>(g_wt, 0x6c, r.chance(75) ? 0xbbu : 0xccu);
  Random(r, g_part, sizeof g_part);
  Random(r, g_excl, sizeof g_excl);
  Random(r, g_user, sizeof g_user);
  put<void*>(g_user, 0x10, g_hactor);
  put<uint32_t>(g_user, 0xec, uint32_t(r.next()) & uint32_t(r.next()));
  Random(r, g_weapon, sizeof g_weapon);
  put<float>(g_weapon, 0x400, r.f(2.0f, {0.0f, 1.0f, -1.0f}));
  Random(r, g_melee, sizeof g_melee);
  for (size_t off : {size_t(0xf68), size_t(0xf6c), size_t(0xf70)}) put<float>(g_melee, off, r.f(2.0f, {0.0f, 1.0f}));
}

void RandomTracker(Rng& r, uint8_t* t) {
  Random(r, t, 0x80);
  put<uint64_t>(t, 0x10, uint64_t(g_actor));
  put<uint32_t>(t, 0x4c, r.chance(85) ? kHT : 0x88u);
  put<uint32_t>(t, 0x50, r.chance(65) ? kHH : r.chance(60) ? kHH2 : r.chance(50) ? 0x67u : 0x77u);
  put<uint32_t>(t, 0x58, r.chance(80) ? kHB : 0x99u);
  put<uint32_t>(t, 0x5c, r.chance(70) ? uint32_t(r.next() % 4) : uint32_t(r.next()));
  put<float>(t, 0x60, r.f(1.0f, {0.0f, 0.15f}));
  put<float>(t, 0x64, r.f(300.0f, {-1.0f, 0.0f, 50.0f, 100.0f}));
  put<float>(t, 0x68, r.f(300.0f, {-1.0f, 0.0f, 50.0f, 100.0f}));
  put<float>(t, 0x6c, r.f(2.0f, {-1.0f, 0.0f, 0.5f, 1.0f}));
  put<float>(t, 0x70, r.f(2.0f, {-1.0f, 0.0f, 0.5f, 1.0f}));
  if (r.chance(60)) t[0x75] = 0;
  if (r.chance(50)) t[0x74] &= 0xf;
  if (r.chance(40)) t[0x74] |= 1;
  if (r.chance(60)) t[0x74] &= ~8;
  if (r.chance(50)) t[0x76] |= 8;
  if (r.chance(40)) t[0x76] &= ~4;
  if (r.chance(50)) t[0x76] |= 1;
}

void Switch(Rng& r, Switches& s) {
  const bool dense = r.chance(70);
  uint8_t* p = &s.b216a20;
  for (int i = 0; i < 9; i++) p[i] = dense ? uint8_t(r.chance(80) ? 1 : 0) : uint8_t(r.next());
  if (r.chance(50)) s.b216a20 = r.chance(60);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"finisher_tracker_oracle"};
  Rng r(7);
  const auto& e = o.exe;
  g_base = e.base;
  for (void*& v : g_hvt) v = nullptr;
  g_hvt[9] = reinterpret_cast<void*>(&s_vf48);
  g_hvt[10] = reinterpret_cast<void*>(&s_vf50);
  g_bvt[0x328 / 8] = reinterpret_cast<void*>(&s_kind);
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_resolve));
  e.patch_jump(0x29ba530, reinterpret_cast<const void*>(&s_isa));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_findA));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_findB));
  e.patch_jump(0xfc41b0, reinterpret_cast<const void*>(&s_blocker));
  e.patch_jump(0x3470de0, reinterpret_cast<const void*>(&s_fraction));
  e.patch_jump(0x447080, reinterpret_cast<const void*>(&s_phase));
  e.patch_jump(0x36a60a0, reinterpret_cast<const void*>(&s_hostile));
  e.patch_jump(0xfb5500, reinterpret_cast<const void*>(&s_near));
  e.patch_jump(0x5ea5b0, reinterpret_cast<const void*>(&s_5ea));
  e.patch_jump(0x4b1010, reinterpret_cast<const void*>(&s_4b1));
  e.patch_jump(0xfb9c50, reinterpret_cast<const void*>(&s_thresh));
  e.patch_jump(0xfc35d0, reinterpret_cast<const void*>(&s_part));
  e.patch_jump(0x3ef7d0, reinterpret_cast<const void*>(&s_wa));
  e.patch_jump(0x760810, reinterpret_cast<const void*>(&s_760));
  e.patch_jump(0x3f1c40, reinterpret_cast<const void*>(&s_type));
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_hero));
  e.patch_jump(0x10b7370, reinterpret_cast<const void*>(&s_melee));
  e.patch_jump(0x29b9e00, reinterpret_cast<const void*>(&s_ignore));
  e.patch_jump(0x29b9e50, reinterpret_cast<const void*>(&s_ignore));
  e.patch_jump(0x2bbed00, reinterpret_cast<const void*>(&s_ctxOwner));
  e.patch_jump(0x2bc5ec0, reinterpret_cast<const void*>(&s_slot));
  e.patch_jump(0x2bc5dd0, reinterpret_cast<const void*>(&s_fire));

  using FU = MSABI uint32_t (*)(void*);
  using FB = MSABI uint8_t (*)(void*);
  using FF = MSABI float (*)(void*);
  using FV2 = MSABI void (*)(void*, const void*);
  using FS = MSABI void (*)(void*, void*, float);
  using FBatch = MSABI void (*)(void* const*, int, float);
  using FNode = MSABI void (*)(void*);
  const auto oLevel = o.fn<FU>(0xfc4500);
  const auto oFlat = o.fn<FB>(0xfc4570), oLocked = o.fn<FB>(0xfc4cc0), oLockedD = o.fn<FB>(0xfc4cd0), oKill = o.fn<FB>(0xfc4320);
  const auto oFinish = o.fn<MSABI uint8_t (*)(void*, uint32_t)>(0xfc4580);
  const auto oScale = o.fn<FF>(0xfc4440);
  const auto oCfg = o.fn<FV2>(0xfc3a10);
  const auto oAct = o.fn<FNode>(0xfc3a80);
  const auto oState = o.fn<FS>(0xfc4a40);
  const auto oBatch = o.fn<FBatch>(0xfc3c10);
  const auto oCanDo = o.fn<FNode>(0xfd7700), oCanKill = o.fn<FNode>(0xfd7770);
  // The switches are scattered in the image: 0xb216a20, then 0x99c9b74..7b.
  uint8_t* sw[9] = {e.at(0xb216a20), e.at(0x99c9b74), e.at(0x99c9b75), e.at(0x99c9b76), e.at(0x99c9b77),
                    e.at(0x99c9b78), e.at(0x99c9b79), e.at(0x99c9b7a), e.at(0x99c9b7b)};
  PortEnv penv;
  PortActivate pact;
  auto setSwitches = [&](Rng& rr) {
    Switch(rr, penv.sw);
    const uint8_t* p = &penv.sw.b216a20;
    for (int i = 0; i < 9; i++) *sw[i] = p[i];
  };
  auto logs = [&](const char* what, int i) {
    std::erase_if(g_exeLog, [](const Log& l) { return l.id == kLHero || l.id == kLMelee; });  // the host supplies these
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, what, uint64_t(i));
    g_exeLog.clear();
    g_portLog.clear();
  };
  auto run = [&](auto&& exeSide, auto&& portSide) {
    g_log = &g_exeLog;
    exeSide();
    g_log = &g_portLog;
    portSide();
  };
  int finishTrue = 0, killTrue = 0, possible = 0, locked = 0, nodeTrue = 0;

  for (int i = 0; i < n; i++) {
    RandomWorld(r);
    RandomObjects(r);
    setSwitches(r);
    RandomTracker(r, g_t);
    std::memcpy(g_tp, g_t, sizeof g_t);
    Tracker& pt = *reinterpret_cast<Tracker*>(g_tp);
    const uint32_t bars = r.chance(60) ? uint32_t(r.next() % 6) : uint32_t(r.next());

    // Level, CanFinish, CanKill, damage scale, flat damage, FinisherLocked: pure reads of the tracker image.
    uint32_t a, b;
    run([&] { a = oLevel(g_t); }, [&] { b = Level(pt, penv); });
    k.eq_u32(b, a, "0xfc4500", i);
    logs("0xfc4500 calls", i);
    run([&] { a = oFinish(g_t, bars); }, [&] { b = CanFinish(pt, bars, penv); });
    k.eq_u32(b, a & 0xff, "0xfc4580", i);
    logs("0xfc4580 calls", i);
    finishTrue += (a & 0xff) != 0;
    run([&] { a = oKill(g_t); }, [&] { b = CanKill(pt, penv); });
    k.eq_u32(b, a & 0xff, "0xfc4320", i);
    logs("0xfc4320 calls", i);
    killTrue += (a & 0xff) != 0;
    {
      const uint8_t* h = ResolveHandle(get<uint32_t>(g_t, 0x50));
      const bool crash = !h && (g_t[0x76] & 0x20) && !(get<float>(g_t, 0x68) >= 0.0f);
      if (!crash) {
        float fa, fb;
        run([&] { fa = oScale(g_t); }, [&] { fb = DamageScale(pt, penv); });
        k.eq_f32(fb, fa, "0xfc4440", i);
        logs("0xfc4440 calls", i);
      }
    }
    k.eq_u32(FlatDamage(pt), oFlat(g_t) & 0xff, "0xfc4570", i);
    run([&] { a = oLocked(g_t); }, [&] { b = FinisherLocked(pt, penv); });
    k.eq_u32(b, a & 0xff, "0xfc4cc0", i);
    logs("0xfc4cc0 calls", i);
    locked += b != 0;
    run([&] { a = oLockedD(g_t); }, [&] { b = FinisherLocked(pt, penv); });
    k.eq_u32(b, a & 0xff, "0xfc4cd0", i);
    logs("0xfc4cd0 calls", i);

    // Configure.
    {
      alignas(16) uint8_t setup[0x10];
      Random(r, setup, sizeof setup);
      put<float>(setup, 0, r.f(300.0f, {-1.0f, 0.0f}));
      put<float>(setup, 4, r.f(300.0f, {-1.0f, 0.0f}));
      put<float>(setup, 8, r.f(2.0f, {-1.0f, 0.0f, 1.0f}));
      RandomTracker(r, g_t);
      std::memcpy(g_tp, g_t, sizeof g_t);
      oCfg(g_t, setup);
      g_exeLog.clear();
      TrackerSetup s;
      std::memcpy(&s.threshold, setup, 4);
      std::memcpy(&s.damage, setup + 4, 4);
      std::memcpy(&s.percent, setup + 8, 4);
      s.always = setup[0xc];
      s.ofPhase = setup[0xd];
      Configure(pt, s);
      k.eq_bytes({g_tp, 0x80}, {g_t, 0x80}, "0xfc3a10", uint64_t(i));
    }
    // OnActivate.
    {
      for (uint8_t* c : {g_aT, g_aH, g_aB, g_aR}) {
        Random(r, c, 0x400);
        put<void*>(c, 0x310, nullptr);
      }
      put<void*>(g_aR, 0x310, r.chance(75) ? g_cfg : nullptr);
      Random(r, g_cfg, sizeof g_cfg);
      RandomTracker(r, g_t);
      std::memcpy(g_tp, g_t, sizeof g_t);
      oAct(g_t);
      g_exeLog.clear();
      Activate(pt, pact);
      k.eq_bytes({g_tp, 0x80}, {g_t, 0x80}, "0xfc3a80", uint64_t(i));
    }
    // The state and the batch update.
    {
      RandomTracker(r, g_t);
      std::memcpy(g_tp, g_t, sizeof g_t);
      const float dt = r.chance(70) ? r.uni(0.0f, 0.1f) : r.f(1.0f, {0.0f});
      const bool hasUser = r.chance(85);
      run([&] { oState(g_t, hasUser ? g_user : nullptr, dt); },
          [&] { UpdateState(pt, hasUser ? reinterpret_cast<wamuser::HeroWAMUser*>(g_user) : nullptr, dt, penv); });
      k.eq_bytes({g_tp, 0x80}, {g_t, 0x80}, "0xfc4a40", uint64_t(i));
      logs("0xfc4a40 calls", i);
      possible += (g_t[0x74] & 1) != 0;
    }
    {
      const int count = r.chance(10) ? int(r.next() % 3) - 1 : int(r.next() % 4);
      void* list[3];
      uint8_t* portList[3];
      for (int j = 0; j < 3; j++) {
        RandomTracker(r, g_ts[j]);
        std::memcpy(g_tsp[j], g_ts[j], 0x80);
        list[j] = g_ts[j];
        portList[j] = g_tsp[j];
      }
      const float dt = r.chance(70) ? r.uni(0.0f, 0.1f) : r.f(1.0f, {0.0f});
      const wamuser::HeroWAMUser* user =
          W.hasHero && W.hasUser ? reinterpret_cast<const wamuser::HeroWAMUser*>(g_user) : nullptr;
      FinisherDamagePercents m{get<float>(g_melee, 0xf68), get<float>(g_melee, 0xf6c), get<float>(g_melee, 0xf70)};
      const FinisherDamagePercents* melee = W.hasHero && W.hasHolder && W.hasMelee ? &m : nullptr;
      run([&] { oBatch(list, count, dt); },
          [&] { Update(reinterpret_cast<Tracker* const*>(portList), count, dt, user, melee, penv); });
      logs("0xfc3c10 calls", i);
      for (int j = 0; j < 3; j++) k.eq_bytes({g_tsp[j], 0x80}, {g_ts[j], 0x80}, "0xfc3c10", uint64_t(i));
    }
    // The nodes: the context holder's +0xa8 is the context, ctx +0x80 the WAMTarget component, +0x50 the bars, the
    // WAMTarget's +0x6c the tracker's handle; the output slot the node asks the graph to fire is logged.
    {
      put<void*>(g_ctxHolder, 0xa8, g_ctx);
      Random(r, g_ctx, sizeof g_ctx);
      const bool hasTarget = r.chance(85);
      put<const uint8_t*>(g_ctx, 0x80, hasTarget ? g_wt : nullptr);
      const uint32_t nodeBars = r.chance(70) ? uint32_t(r.next() % 6) : uint32_t(r.next());
      put<uint32_t>(g_ctx, 0x50, nodeBars);
      put<uint32_t>(g_wt, 0x6c, r.chance(80) ? kHTrk : 0xccu);
      RandomTracker(r, g_t);
      std::memset(g_node, 0, sizeof g_node);
      for (int which = 0; which < 2; which++) {
        run([&] { (which == 0 ? oCanDo : oCanKill)(g_node); },
            [&] {
              const Tracker* tracker = nullptr;
              if (hasTarget) {
                const Obj obj = penv.Resolve(get<uint32_t>(g_wt, 0x6c));
                tracker = reinterpret_cast<const Tracker*>(obj);
              }
              const bool yes = which == 0 ? CanDoFinisherOnTarget(tracker, nodeBars, penv) : CanFinisherKillTarget(tracker, penv);
              nodeTrue += yes;
              L(kLSlot, yes ? 0x28 : 0x2c);
            });
        logs(which == 0 ? "0xfd7700 calls" : "0xfd7770 calls", i);
      }
    }
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr, "%d cases: CanFinish true %d, CanKill true %d, locked %d, possible %d, nodes true %d\n", n, finishTrue,
               killTrue, locked, possible, nodeTrue);
  return k.report();
}
