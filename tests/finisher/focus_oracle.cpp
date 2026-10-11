// Oracle test of port/finisher/focus.cpp: HeroSpiderAssaultManager's AddFocus / SpendFocus 0x10f1ed0, the bar counts 0x10f28f0 /
// 0x10f2910 and the resets 0x10f2d50 / 0x10f3130 from Spider-Man2.exe on random fake managers beside the port. Compared: the
// whole manager image (0x140 bytes), the rage meter / cooldown factors written, the ordered log of engine calls with their
// arguments (messages with hash, sender and options, component lookups, creation, clock use) and the messages' fields.
// Real: 0x29ba730 (the actor's handle). Stubbed: 0x107dc50, 0x1f76be0 (segment i), the component lookups 0x29bd860 / 0x29bea20,
// 0x1581d90, 0x156fc70, 0xbeac40, 0x29bd7b0, 0x28a42c0 and the DDLScoped dance around it, 0x3420d10, 0x2a3eea0, 0x338b410.
// Usage: finisher_focus_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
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
    if (k < 20 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  // The factors and amounts the real game keeps finite: a NaN gain loops forever in the original's spend loop (0x10f22f0, jb on a NaN).
  float fin(float scale, std::initializer_list<float> edges = {}) {
    float v;
    do v = f(scale, edges); while (!std::isfinite(v));
    return v;
  }
  double d(double scale) {
    const uint64_t k = next() % 20;
    if (k < 3) return 0.0;
    if (k == 3) return __builtin_bit_cast(double, 0x7ff8000000000000ull);
    if (k == 4) return -1.0;
    return double(uni(-float(scale), float(scale)));
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

constexpr uint32_t kDMH = 0x4242;  // the handle of the DamageModMultOutgoing component
alignas(16) uint8_t g_m[0x140], g_mp[0x140];
alignas(16) uint8_t g_hactor[0x100], g_cache[0x300], g_cm[0x60], g_cfg[0x200], g_rage[0x100], g_ragePort[0x100], g_cool[0x900],
    g_coolPort[0x900], g_comb[0x60], g_perkA[0x300], g_perkB[0x300], g_dm[0x100], g_dm2[0x100];
alignas(16) uint8_t g_seg[8][0x20];
alignas(16) uint8_t g_msgs[16][0x200];
FocusSegment g_portSeg[8];
uint64_t g_base;

struct World {
  bool hasA, hasB, hasDM, rageActive, engaged;
  float scale;
  float segCount;
} W;

struct Log {
  uint32_t id;
  uint64_t a, b, c, d;
  bool operator==(const Log& o) const { return id == o.id && a == o.a && b == o.b && c == o.c && d == o.d; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
size_t g_exeMsgs = 0;
enum : uint32_t { kLPerkA, kLPerkB, kLScale, kLResolve, kLCreate, kLSetDm, kLPost, kLActor };
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0) { g_log->push_back({id, a, b, c, d}); }

uint32_t Sender() {
  return ((uint32_t(get<uint16_t>(g_hactor, 8)) & 0x7ff) << 20) | (get<uint32_t>(g_hactor, 0xc) & 0xfffff);
}
bool OptionsB(uint32_t hash) {  // the events posted with the sender's handle by pointer (r9) and a5 = 1, a9 = 0
  return hash != kEventGain && hash != kEventBarStep;
}

MSABI void* s_cfg(void*) { return g_cfg; }
MSABI void* s_seg(void*, uint32_t i) { return g_seg[i & 7]; }
bool IsHero(const uint8_t* table) { return table == g_hactor + 0x80 || table == g_hactor + 0x58; }
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  if (!IsHero(table)) std::abort();
  if (c == 0xb6b39c0) return W.hasA ? g_perkA : nullptr;
  if (c == 0xb6afdf0) return W.hasB ? g_perkB : nullptr;
  std::abort();
}
MSABI float s_perkA(uint8_t* c) {
  L(kLPerkA, uint64_t(c));
  return get<float>(c, 0x200);
}
MSABI float s_perkB(uint8_t* c) {
  L(kLPerkB, uint64_t(c));
  return get<float>(c, 0x200);
}
MSABI void* s_scale(void*, uint8_t* out, float one, uint32_t what, uint64_t actor, uint64_t local) {
  (void)local;
  L(kLScale, uint64_t(out) != 0, __builtin_bit_cast(uint32_t, one), what, actor);
  put<float>(out, 8, W.scale);
  return out;
}
MSABI void* s_resolve(const uint32_t* h) {
  L(kLResolve, *h);
  return *h == kDMH && W.hasDM ? g_dm : nullptr;
}
MSABI void* s_create(void* actor, const void* cls, void*) {
  L(kLCreate, uint64_t(actor), reinterpret_cast<uint64_t>(cls) - g_base);
  put<uint32_t>(g_dm2, 0x1c, kDMH);
  return g_dm2;
}
MSABI void s_ignore() {}
MSABI void s_setdm(void* c, float v) { L(kLSetDm, uint64_t(c), __builtin_bit_cast(uint32_t, v)); }
MSABI void* s_post(void*, uint32_t hash, uint32_t sender, void* r9, uint64_t a5, uint64_t, uint64_t, uint64_t, uint64_t a9) {
  L(kLPost, hash, sender, (r9 != nullptr) | (uint64_t(uint32_t(a5)) << 1), uint8_t(a9));
  if (g_exeMsgs >= 16) std::abort();
  return g_msgs[g_exeMsgs++];
}
// 0x29ba730 as the original computes it (the swing oracle's setup replaces it with a stub).
MSABI uint32_t* s_actorId(uint8_t* comp, uint32_t* out) {
  const uint8_t* actor = get<const uint8_t*>(comp, 0x10);
  *out = ((uint32_t(get<uint16_t>(actor, 8)) & 0x7ff) << 20) | (get<uint32_t>(actor, 0xc) & 0xfffff);
  return out;
}
MSABI void s_actorEvent(void* actor, uint32_t id, uint64_t x) { L(kLActor, uint64_t(actor), id, x); }

struct PortEnv : FocusEnv {
  FocusConfig cfg;
  FocusEvent events[16];
  size_t used = 0;
  double Clock() override { return get<double>(reinterpret_cast<uint8_t*>(g_base + 0xc10e6e0), 0); }
  double Clock2() override { return get<double>(reinterpret_cast<uint8_t*>(g_base + 0xa17ede0), 0); }
  const FocusConfig& Config() override { return cfg; }
  bool RageActive() override { return W.rageActive; }
  bool PerkBonus(float* v) override {
    if (!W.hasA) return false;
    L(kLPerkA, uint64_t(g_perkA));
    *v = get<float>(g_perkA, 0x200);
    return true;
  }
  bool PerkScale(float* v) override {
    if (!W.hasB) return false;
    L(kLPerkB, uint64_t(g_perkB));
    *v = get<float>(g_perkB, 0x200);
    return true;
  }
  float FocusScale() override {
    L(kLScale, 1, __builtin_bit_cast(uint32_t, 1.0f), 0xf, uint64_t(g_hactor));
    return W.scale;
  }
  Obj ResolveDamageMod(uint32_t h) override {
    L(kLResolve, h);
    return h == kDMH && W.hasDM ? g_dm : nullptr;
  }
  Obj CreateDamageMod(uint32_t* handle) override {
    L(kLCreate, uint64_t(g_hactor), 0xc2188e0);
    *handle = kDMH;
    return g_dm2;
  }
  void SetDamageMod(Obj c, float v) override { L(kLSetDm, uint64_t(c), __builtin_bit_cast(uint32_t, v)); }
  void SetRageMeterMultiplier(float v) override { put<float>(g_ragePort, 0x84, v); }
  void SetCooldownRate(float v) override { put<float>(g_coolPort, 0x7cc, v); }
  bool Engaged() override { return W.engaged; }
  FocusEvent& Post(uint32_t hash) override {
    const bool b = OptionsB(hash);
    L(kLPost, hash, Sender(), (b ? 1u : 0u) | ((b ? 1u : 0u) << 1), b ? 0 : 1);
    return events[used++];
  }
  void ActorEvent(uint32_t id) override { L(kLActor, uint64_t(g_hactor), id, 0); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"finisher_focus_oracle"};
  Rng r(11);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x107dc50, reinterpret_cast<const void*>(&s_cfg));
  e.patch_jump(0x1f76be0, reinterpret_cast<const void*>(&s_seg));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x1581d90, reinterpret_cast<const void*>(&s_perkA));
  e.patch_jump(0x156fc70, reinterpret_cast<const void*>(&s_perkB));
  e.patch_jump(0xbeac40, reinterpret_cast<const void*>(&s_scale));
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_resolve));
  e.patch_jump(0x28a42c0, reinterpret_cast<const void*>(&s_create));
  for (uint64_t rva : {0x3b2cff0ull, 0x3b39190ull, 0x3b36a70ull, 0x3b2e550ull}) e.patch_jump(rva, reinterpret_cast<const void*>(&s_ignore));
  e.patch_jump(0x3420d10, reinterpret_cast<const void*>(&s_setdm));
  e.patch_jump(0x2a3eea0, reinterpret_cast<const void*>(&s_post));
  e.patch_jump(0x29ba730, reinterpret_cast<const void*>(&s_actorId));
  e.patch_jump(0x338b410, reinterpret_cast<const void*>(&s_actorEvent));

  using FAdd = MSABI void (*)(void*, float, uint32_t, const char*);
  using FReset = MSABI void (*)(void*);
  using FResetA = MSABI void (*)(void*, float);
  using FCount = MSABI uint32_t (*)(void*);
  const auto oAdd = o.fn<FAdd>(0x10f1ed0);
  const auto oResetSaved = o.fn<FReset>(0x10f2d50);
  const auto oReset = o.fn<FResetA>(0x10f3130);
  const auto oCount = o.fn<FCount>(0x10f28f0), oAvail = o.fn<FCount>(0x10f2910);
  double& clock0 = e.ref<double>(0xc10e6e0);
  double& clock2 = e.ref<double>(0xa17ede0);
  PortEnv penv;
  Focus& pm = *reinterpret_cast<Focus*>(g_mp);
  size_t gains = 0, losses = 0, full = 0, empties = 0, bonus = 0;

  for (int i = 0; i < n; i++) {
    // The world.
    std::memset(&W, 0, sizeof W);
    W.hasA = r.chance(50);
    W.hasB = r.chance(50);
    W.hasDM = r.chance(50);
    W.rageActive = r.chance(40);
    W.engaged = r.chance(60);
    W.scale = r.fin(3.0f, {1.0f, 0.0f});
    put<uint16_t>(g_hactor, 8, uint16_t(r.next()));
    put<uint32_t>(g_hactor, 0xc, uint32_t(r.next()));
    std::memset(g_cache, 0, sizeof g_cache);
    put<void*>(g_cache, 0x80, g_cm);
    put<void*>(g_cache, 0x220, g_rage);
    put<void*>(g_cache, 0x180, g_cool);
    put<void*>(g_cache, 0x148, g_comb);
    g_rage[0x90] = W.rageActive;
    g_comb[0x48] = W.engaged ? 3 : uint8_t(r.next() % 3);
    for (uint8_t* p : {g_perkA, g_perkB}) put<float>(p, 0x200, r.fin(3.0f, {0.0f, 1.0f}));
    clock0 = r.d(100.0);
    clock2 = r.d(100.0);
    // The config: the segments as the original indexes them (0x20 bytes) and as the port takes them.
    const uint32_t segCount = uint32_t(r.next() % 6);
    put<uint32_t>(g_cfg, 0x68, segCount);
    put<float>(g_cfg, 0x1e4, r.fin(3.0f, {1.0f, 0.0f}));
    for (int s = 0; s < 8; s++) {
      for (size_t off : {size_t(0x8), size_t(0xc), size_t(0x10), size_t(0x14), size_t(0x18)}) put<float>(g_seg[s], off, r.fin(3.0f, {1.0f, 0.0f, 0.5f}));
      FocusSegment& p = g_portSeg[s];
      p.maxEnergy = get<float>(g_seg[s], 8);
      p.focusMultiplier = get<float>(g_seg[s], 0xc);
      p.damageMultiplierWhenFull = get<float>(g_seg[s], 0x10);
      p.abilityCooldownRate = get<float>(g_seg[s], 0x14);
      p.rageMeterMultiplier = get<float>(g_seg[s], 0x18);
    }
    penv.cfg = {segCount, g_portSeg, get<float>(g_cfg, 0x1e4)};
    // The manager.
    for (auto& b : g_m) b = uint8_t(r.next());
    put<void*>(g_m, 0x10, g_hactor);
    put<void*>(g_m, 0x48, g_cache);
    put<uint32_t>(g_m, 0x54, r.chance(70) ? kDMH : 0u);
    uint8_t flags = uint8_t(r.next());
    if (r.chance(85)) flags |= 0x10;
    if (r.chance(70)) flags |= 8;
    if (r.chance(60)) flags &= ~2;
    g_m[0xd9] = flags;
    put<float>(g_m, 0xc0, r.chance(60) ? 1.0f : (r.chance(8) ? __builtin_bit_cast(float, 0x7fc00000u) : r.fin(3.0f, {1.0f, 0.0f})));
    put<uint32_t>(g_m, 0x108, uint32_t(r.next() % 5));
    put<uint32_t>(g_m, 0x10c, uint32_t(r.next() % 5));
    put<uint32_t>(g_m, 0x114, r.chance(70) ? 0u : uint32_t(r.next() % 6));
    const uint32_t count = (flags & 0x20) ? get<uint32_t>(g_m, 0x10c) : get<uint32_t>(g_m, 0x108);
    put<uint32_t>(g_m, 0x110, count && r.chance(90) ? uint32_t(r.next() % std::max(1u, std::min(count, 4u))) : uint32_t(r.next() % 4));
    put<uint32_t>(g_m, 0x118, uint32_t(r.next() % 5));
    put<uint32_t>(g_m, 0x68, uint32_t(r.next()));
    put<double>(g_m, 0x120, r.d(100.0));
    put<double>(g_m, 0x128, r.chance(70) ? std::fabs(r.d(50.0)) + 0.5 : r.d(50.0));
    put<float>(g_m, 0x134, r.chance(50) ? 0.0f : r.fin(150.0f, {100.0f}));
    for (int b = 0; b < 4; b++) {
      const float mx = r.chance(80) ? 100.0f : r.f(150.0f, {0.0f, 100.0f});
      float fill = r.chance(25) ? 0.0f : r.chance(25) ? mx : r.chance(10) ? r.f(150.0f) : r.uni(0.0f, std::isfinite(mx) ? std::fabs(mx) : 100.0f);
      if (fill == -INFINITY) fill = -1.0f;  // -inf loops forever in the original's spend loop (-inf - -inf is NaN, jb on a NaN)
      put<float>(g_m, 0xe8 + 8 * b, fill);
      put<float>(g_m, 0xec + 8 * b, mx);
    }
    std::memset(g_msgs, 0, sizeof g_msgs);
    std::memcpy(g_mp, g_m, sizeof g_m);
    std::memset(g_ragePort, 0, 0x100);
    std::memset(g_rage + 0x80, 0, 8);
    std::memcpy(g_ragePort, g_rage, 0x100);
    std::memset(g_cool, 0, sizeof g_cool);
    std::memset(g_coolPort, 0, sizeof g_coolPort);
    penv.used = 0;
    penv.events[0] = {};
    for (FocusEvent& ev : penv.events) ev = {};
    g_exeMsgs = 0;
    g_exeLog.clear();
    g_portLog.clear();

    // The count helpers.
    k.eq_u32(BarCount(pm), oCount(g_m), "0x10f28f0", uint64_t(i));
    k.eq_u32(BarsAvailable(pm), oAvail(g_m), "0x10f2910", uint64_t(i));

    // One of AddFocus (random amount and flags), ResetFocusSaved, ResetFocus.
    const int which = int(r.next() % 8);
    const float level = float(int(r.next() % 4));
    const float amount = which < 4 ? (r.chance(40) ? -100.0f * level : r.chance(50) ? r.fin(60.0f, {0.0f, 3.0f, 2.0f, 100.0f}) : r.fin(500.0f)) : r.fin(100.0f);
    const float amountOrNan = r.chance(2) ? __builtin_bit_cast(float, 0x7fc00000u) : amount;
    const uint32_t flagsArg = r.chance(40) ? 10u : r.chance(30) ? 2u : uint32_t(r.next() % 64);
    if (std::getenv("DBGCASE")) { std::fprintf(stderr, "case %d which %d amount %g flags %u d9 %02x open %u full %u count %u/%u used %u fills:", i, which, amountOrNan, flagsArg, g_m[0xd9], get<uint32_t>(g_m,0x110), get<uint32_t>(g_m,0x118), get<uint32_t>(g_m,0x108), get<uint32_t>(g_m,0x10c), get<uint32_t>(g_m,0x114)); for (int b=0;b<4;b++) std::fprintf(stderr, " %g/%g", get<float>(g_m,0xe8+8*b), get<float>(g_m,0xec+8*b)); std::fprintf(stderr, "\n"); }
    g_log = &g_exeLog;
    if (which < 5) oAdd(g_m, amountOrNan, flagsArg, nullptr);
    else if (which < 7) oResetSaved(g_m);
    else oReset(g_m, amount);
    g_log = &g_portLog;
    if (which < 5) AddFocus(pm, amountOrNan, flagsArg, penv);
    else if (which < 7) ResetFocusSaved(pm, penv);
    else ResetFocus(pm, amount, penv);
    g_log = &g_exeLog;

    k.eq_bytes({g_mp, sizeof g_mp}, {g_m, sizeof g_m}, which < 5 ? "0x10f1ed0 manager" : "reset manager", uint64_t(i));
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, "engine calls in order", uint64_t(i));
    if (!same && k.failed < 6) {
      for (const Log& l : g_exeLog) std::fprintf(stderr, "  exe  %u %llx %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c, (unsigned long long)l.d);
      for (const Log& l : g_portLog) std::fprintf(stderr, "  port %u %llx %llx %llx %llx\n", l.id, (unsigned long long)l.a, (unsigned long long)l.b, (unsigned long long)l.c, (unsigned long long)l.d);
    }
    k.eq_u32(get<uint32_t>(g_ragePort, 0x84), get<uint32_t>(g_rage, 0x84), "rage meter factor", uint64_t(i));
    k.eq_u32(get<uint32_t>(g_coolPort, 0x7cc), get<uint32_t>(g_cool, 0x7cc), "cooldown factor", uint64_t(i));
    k.eq_u32(penv.used, uint32_t(g_exeMsgs), "messages posted", uint64_t(i));
    for (size_t j = 0; j < penv.used && j < g_exeMsgs; j++) {
      const FocusEvent& ev = penv.events[j];
      k.eq_u32(uint32_t(ev.flags8), get<uint32_t>(g_msgs[j], 8), "message +8", uint64_t(i));
      k.eq_u32(uint32_t(ev.flags18), get<uint32_t>(g_msgs[j], 0x18), "message +0x18", uint64_t(i));
      k.eq_u32(ev.u138, get<uint32_t>(g_msgs[j], 0x138), "message +0x138", uint64_t(i));
            k.eq_f32(ev.f148, get<float>(g_msgs[j], 0x148), "message +0x148", uint64_t(i));
    }
    for (const Log& l : g_exeLog) {
      if (l.id == kLPost) {
        gains += l.a == kEventGain;
        losses += l.a == kEventFullLoss;
        full += l.a == kEventFullChanged;
        empties += l.a == kEventEmpty;
        bonus += l.a == kEventBonus;
      }
    }
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr, "%d cases: gain events %zu, full-bar changes %zu, loss events %zu, empty events %zu, bonus events %zu\n", n, gains, full,
               losses, empties, bonus);
  return k.report();
}
