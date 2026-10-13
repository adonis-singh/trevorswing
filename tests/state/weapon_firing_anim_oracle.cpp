// Oracle test of HeroWeaponStateFiring's animation side (port/state/weapon_firing_anim.cpp, msm2/weapon_firing.h FiringAnimEnv) against Spider-Man2.exe, on random
// states, managers and animation entities (the engine's calls are logging stubs that answer from the case):
//   fire      0x146f1c0 (the request of +0x138, its AllowEarlyTransitionEvent time), additive 0x146f0e0 (the same for +0x13c and the warning)
//   prepare   0x146f340 (the flag and the six pinned tags)
//   weights   0x1470990, the animations' weights and rates (stance 1's partial tween, stances 3 and 4's post fire rate), the early release, the aim weight
//   exit      OnExit 0x146ea70 (the manager's hand weights, the animations' release, a re-entry keeping them)
// Not covered: the mirror 0x1470e70 (the manager's +0x8f1 bit 3 set) and the base animation 0x14702a0, which the host does not reach with the install's config (docs/re/web-shooter.md).
// Compared: the states' and the managers' bytes, the entities' bytes and the call logs with their arguments.
// Usage: state_weapon_firing_anim_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "msm2/weapon_firing.h"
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
enum Call : uint32_t { kRequest = 1, kEvent, kWarn, kFlag, kPin, kSetVar, kRelease, kLayerRate, kWeaponOf, kWeaponExit, kHandFlag, kBaseExit };
constexpr size_t kState = kFiringSize, kEntity = 0x440;
constexpr uint32_t kHandles[3] = {0x1001, 0x1002, 0x1003};  // the fire, additive and base animations' entities (the third is never looked up)

std::vector<uint32_t> g_log[2];
uint8_t* g_base = nullptr;
void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
void Fill(Rng& r, uint8_t* b, size_t n) {
  for (size_t k = 0; k + 8 <= n; k += 8) Set<uint64_t>(b, k, r.next());
}

alignas(16) uint8_t g_s[2][kState], g_mgr[2][0x940], g_ent[2][3][kEntity], g_actor[0x100], g_graph[0x100], g_w[0x700];
uint64_t g_wvt[0x40];
struct World {
  bool ent[3], weapon, handFlag;
  uint32_t newHandle;
  float evTime, layerRate, timeInState;
} g;
uint8_t* Entity(int side, uint32_t handle) {
  for (int i = 0; i < 3; ++i)
    if (handle == kHandles[i]) return g.ent[i] ? g_ent[side][i] : nullptr;
  return nullptr;
}
uint32_t EntityIndex(const uint8_t* e) {
  for (int i = 0; i < 3; ++i)
    if (e == g_ent[0][i]) return uint32_t(i);
  std::abort();
}

// ---- the exe's stubs (side 0)
MSABI uint32_t* s_request(const uint8_t* graph, uint32_t* out, uint32_t cls, uint32_t zero, float blend, uint32_t zero2) {
  if (graph != g_graph || zero || zero2) std::abort();
  Put(0, {kRequest, cls, Bits(blend)});
  *out = g.newHandle;
  return out;
}
MSABI uint8_t* s_lookup(const void*, uint32_t handle) { return Entity(0, handle); }
MSABI float s_event(const uint8_t* actor, const uint8_t* entity, uint32_t event) {
  if (actor != g_actor) std::abort();
  Put(0, {kEvent, EntityIndex(entity), event});
  return g.evTime;
}
MSABI const char* s_name(const uint8_t*) { return "x"; }
MSABI void s_warn(const uint8_t*, const void*, const char*, const char*) { Put(0, {kWarn}); }
MSABI void s_flag(const uint8_t* e, uint32_t name, uint8_t on) { Put(0, {kFlag, EntityIndex(e), name, on}); }
MSABI void s_pin(const uint8_t* e, uint32_t name, uint8_t on) { Put(0, {kPin, EntityIndex(e), name, on}); }
MSABI void s_setVar(const uint8_t* graph, uint32_t name, float v) { graph == g_graph ? Put(0, {kSetVar, name, Bits(v)}) : std::abort(); }
MSABI void s_release(const uint8_t* graph, uint32_t handle, float scale, uint64_t zero) {
  if (graph != g_graph || zero) std::abort();
  Put(0, {kRelease, handle, Bits(scale)});
}
MSABI float s_layerRate(const uint8_t* graph, uint32_t zero) { return graph == g_graph && zero == 0 ? (Put(0, {kLayerRate}), g.layerRate) : (std::abort(), 0.0f); }
MSABI float s_timeInState(const uint8_t* s) { return s == g_s[0] ? g.timeInState : (std::abort(), 0.0f); }
MSABI void s_baseExit(const uint8_t* s) { s == g_s[0] ? Put(0, {kBaseExit}) : std::abort(); }
MSABI uint8_t* s_weaponOf(const uint8_t* mgr, uint32_t handle) { return mgr == g_mgr[0] ? (Put(0, {kWeaponOf, handle}), g.weapon ? g_w : nullptr) : (std::abort(), nullptr); }
MSABI void s_weaponExit(const uint8_t* w) { w == g_w ? Put(0, {kWeaponExit}) : std::abort(); }
MSABI uint8_t* s_handWeapon(const uint8_t* mgr, uint32_t zero) { return mgr == g_mgr[0] && zero == 0 ? g_w : (std::abort(), nullptr); }
MSABI uint8_t s_handFlag(const uint8_t* w) { return w == g_w ? (Put(0, {kHandFlag}), g.handFlag) : (std::abort(), 0); }
const uint8_t* Find(const uint8_t* owner, const void* cls) {
  if (owner != g_actor) std::abort();
  const uint32_t rva = uint32_t(uint64_t(cls) - uint64_t(g_base));
  if (rva == 0xba9e3a0) return g_graph;
  if (rva == 0xb2240a0) return g_mgr[0];
  std::abort();
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Get<uint16_t>(p - 0x80, 0x88) ? Find(p - 0x80, cls) : (std::abort(), nullptr); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return !Get<uint16_t>(p - 0x58, 0x88) ? Find(p - 0x58, cls) : (std::abort(), nullptr); }

// ---- the port's side (side 1)
struct Env final : FiringAnimEnv {
  uint32_t Request(uint32_t cls) override { return Put(1, {kRequest, cls, Bits(-1.0f)}), g.newHandle; }
  uint8_t* Entity(uint32_t handle) override { return ::Entity(1, handle); }
  float EventTime(uint8_t* e, uint32_t event) override {
    for (int i = 0; i < 3; ++i)
      if (e == g_ent[1][i]) return Put(1, {kEvent, uint32_t(i), event}), g.evTime;
    std::abort();
  }
  void NotAdditive() override { Put(1, {kWarn}); }
  float TimeInState() override { return g.timeInState; }
  void SetVar(uint32_t name, float v) override { Put(1, {kSetVar, name, Bits(v)}); }
  void Release(uint32_t handle, float scale) override { Put(1, {kRelease, handle, Bits(scale)}); }
  float LayerRate() override { return Put(1, {kLayerRate}), g.layerRate; }
  float LayerPhase() override { std::abort(); }
  void SetPhase(uint8_t*, float) override { std::abort(); }
  uint8_t* CurrentOf(uint32_t) override { std::abort(); }
  uint32_t Tag(uint32_t) override { std::abort(); }
  uint32_t Playing() override { std::abort(); }
  const uint8_t* Config() override { std::abort(); }
  const uint8_t* AimAnim(uint32_t) override { std::abort(); }
  bool ActorFlag(uint32_t) override { std::abort(); }
  uint32_t Probe(uint32_t) override { std::abort(); }
  uint32_t Ready(uint8_t*) override { std::abort(); }
  void ProbeFree(uint32_t) override { std::abort(); }
  void EntityFlag(uint8_t* e, uint32_t name, bool on) override {
    for (int i = 0; i < 3; ++i)
      if (e == g_ent[1][i]) return Put(1, {kFlag, uint32_t(i), name, on});
    std::abort();
  }
  void EntityPin(uint8_t* e, uint32_t name) override {
    for (int i = 0; i < 3; ++i)
      if (e == g_ent[1][i]) return Put(1, {kPin, uint32_t(i), name, 1});
    std::abort();
  }
  bool EntityInt(uint8_t*, uint32_t, int32_t*) override { std::abort(); }
  bool EntityBound(uint8_t*, uint32_t) override { std::abort(); }
  void EntitySetInt(uint8_t*, int32_t, uint32_t) override { std::abort(); }
  void EntitySetFloat(uint8_t*, uint32_t, float) override { std::abort(); }
  void GraphFloat(uint32_t, float*) override { std::abort(); }
  void BaseExit() override { Put(1, {kBaseExit}); }
  uint8_t* Weapon(uint32_t handle) override { return Put(1, {kWeaponOf, handle}), g.weapon ? g_w : nullptr; }
  void WeaponExit(uint8_t*) override { Put(1, {kWeaponExit}); }
  bool HandWeaponFlag() override { return Put(1, {kHandFlag}), g.handFlag; }
};

float Time(Rng& r) { return r.chance(4) ? __builtin_nanf("") : r.chance(25) ? -r.uni(0.0f, 1.0f) : r.chance(8) ? 0.0f : r.uni(0.0f, 1.0f); }

// The world of a case: both sides' state, manager and entities equal, the answers of the stubs.
void Case(Rng& r) {
  g = {};
  Fill(r, g_s[0], kState);
  Fill(r, g_mgr[0], sizeof g_mgr[0]);
  Fill(r, g_w, sizeof g_w);
  Fill(r, g_actor, sizeof g_actor);
  for (auto& e : g_ent[0]) Fill(r, e, kEntity);
  uint8_t* s = g_s[0];
  Set<uint64_t>(s, 0x10, uint64_t(g_actor));
  Set<uint64_t>(s, 0xf0, uint64_t(g_mgr[0]));
  Set<uint64_t>(g_w, 0, uint64_t(g_wvt));
  Set<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
  for (int i = 0; i < 2; ++i) Set<uint32_t>(s, 0x114 + 4 * size_t(i), r.chance(85) ? kHandles[i] : 0);
  Set<uint32_t>(s, 0x11c, r.chance(50) ? kHandles[2] : 0);
  Set<uint32_t>(s, 0x138, r.chance(70) ? 0x7da387eau : uint32_t(r.next()));
  Set<uint32_t>(s, 0x13c, r.chance(50) ? 0 : uint32_t(r.next()));
  Set<uint32_t>(s, 0x100, r.u(4));
  s[0x18c] = r.chance(35) ? 3 : r.chance(30) ? 1 : uint8_t(r.u(5));
  Set<uint32_t>(s, 0x190, r.chance(80) ? r.u(3) : uint32_t(r.next()));
  for (const size_t off : {0x140, 0x148}) Set<uint32_t>(s, off, r.chance(30) ? 0 : uint32_t(r.next()));
  for (const size_t off : {0x14c, 0x150, 0x154, 0x158, 0x15c, 0x160, 0x164, 0x168, 0x174, 0x178, 0x180}) Set<float>(s, off, Time(r));
  for (const size_t off : {0x184, 0x188}) Set<float>(s, off, r.chance(40) ? __builtin_bit_cast(float, 0x7149f2cau) : Time(r));
  for (auto& e : g_ent[0]) {  // flags +4 (additive, looping, blending out), the rate and phase words
    Set<uint32_t>(e, 4, uint32_t(r.next()));
    Set<uint32_t>(e, 8, r.chance(30) ? 0 : uint32_t(r.next()));
    e[0x1e] = uint8_t(r.u(3));
    for (const size_t off : {0x3f4, 0x400, 0x404}) Set<float>(e, off, r.chance(10) ? __builtin_bit_cast(float, uint32_t(r.next())) : r.uni(-1.0f, 3.0f));
  }
  for (size_t off = 0x838; off < 0x850; off += 4) Set<float>(g_mgr[0], off, r.uni(0.0f, 1.0f));
  g_mgr[0][0x8f1] &= uint8_t(~8);  // the mirror 0x1470e70 (bit 3) is not covered: it asks the engine for the playing animation's variables
  for (bool& e : g.ent) e = r.chance(80);
  g.weapon = r.chance(85), g.handFlag = r.chance(50);
  g.newHandle = r.chance(85) ? kHandles[r.u(3)] : 0;
  g.evTime = r.chance(40) ? 0.0f : Time(r), g.layerRate = r.chance(8) ? __builtin_bit_cast(float, 0x7fc00000u) : r.uni(-30.0f, 30.0f), g.timeInState = r.uni(0.0f, 1.0f);
  if (r.chance(30)) g.timeInState = Get<float>(s, 0x164);  // the boundaries: the pitch hold, the wrist snap and the fire time
  else if (r.chance(15)) g.timeInState = Get<float>(s, 0x174);
  else if (r.chance(15)) g.timeInState = Get<float>(s, 0x160);
  std::memcpy(g_s[1], g_s[0], kState);
  std::memcpy(g_mgr[1], g_mgr[0], sizeof g_mgr[0]);
  std::memcpy(g_ent[1], g_ent[0], sizeof g_ent[0]);
  g_log[0].clear(), g_log[1].clear();
}
bool Same() {
  uint8_t a[kState], b[kState];
  std::memcpy(a, g_s[0], kState), std::memcpy(b, g_s[1], kState);
  std::memset(a + 0xf0, 0, 8), std::memset(b + 0xf0, 0, 8);
  return !std::memcmp(a, b, kState) && !std::memcmp(g_mgr[0], g_mgr[1], sizeof g_mgr[0]) && !std::memcmp(g_ent[0], g_ent[1], sizeof g_ent[0]) && g_log[0] == g_log[1];
}
struct Tally {
  long bad = 0, shown = 0;
  void Show(const char* what, long i) {
    ++bad;
    if (shown++ >= 4) return;
    std::fprintf(stderr, "%s case %ld differs\n", what, i);
    for (int side = 0; side < 2; ++side) {
      std::fprintf(stderr, "  %s:", side ? "port" : "orig");
      for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
      std::fprintf(stderr, "\n");
    }
    for (size_t k = 0; k < kState; ++k)
      if (g_s[0][k] != g_s[1][k]) std::fprintf(stderr, "  state +%#zx: %02x / %02x\n", k, g_s[0][k], g_s[1][k]);
    for (int e = 0; e < 3; ++e)
      for (size_t k = 0; k < kEntity; ++k)
        if (g_ent[0][e][k] != g_ent[1][e][k]) std::fprintf(stderr, "  entity %d +%#zx: %02x / %02x\n", e, k, g_ent[0][e][k], g_ent[1][e][k]);
    for (size_t k = 0; k < sizeof g_mgr[0]; ++k)
      if (g_mgr[0][k] != g_mgr[1][k]) std::fprintf(stderr, "  manager +%#zx: %02x / %02x\n", k, g_mgr[0][k], g_mgr[1][k]);
  }
};
WeaponManager& Mgr(int side) { return *reinterpret_cast<WeaponManager*>(g_mgr[side]); }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = reinterpret_cast<uint8_t*>(o.exe.base);
  const auto patch = [&](uint64_t rva, auto fn) { o.exe.patch_jump(rva, (const void*)fn); };
  patch(0x28c7080, &s_request), patch(0x28b6720, &s_lookup), patch(0x3257000, &s_event), patch(0x28a52e0, &s_name), patch(0x3c6900, &s_warn), patch(0x28db0d0, &s_flag);
  patch(0x28daca0, &s_pin), patch(0x28cebc0, &s_setVar), patch(0x28cadb0, &s_release), patch(0x28cc700, &s_layerRate), patch(0x3673d70, &s_timeInState);
  patch(0x3674a80, &s_baseExit), patch(0x3747290, &s_weaponOf), patch(0x185a6f0, &s_weaponExit), patch(0x115bac0, &s_handWeapon), patch(0x185abc0, &s_handFlag);
  patch(0x29bd860, &s_findFast), patch(0x29bea20, &s_findSlow);
  Env env;
  Tally t;
  long fireWith = 0, fireNone = 0, additiveWarn = 0;
  for (long i = 0; i < n; ++i) {  // ---- fire and additive and prepare
    Case(r);
    const int which = int(i % 3);
    if (which == 0) {
      o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x146f1c0)(g_s[0], g_graph);
      FiringFireAnim(g_s[1], env);
      (Entity(1, Get<uint32_t>(g_s[1], 0x114)) ? fireWith : fireNone)++;
    } else if (which == 1) {
      o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x146f0e0)(g_s[0], g_graph);
      FiringAdditiveAnim(g_s[1], env);
      for (const uint32_t v : g_log[1]) additiveWarn += v == kWarn;
    } else {
      uint8_t* e = Entity(0, kHandles[r.u(2)]);
      o.fn<MSABI void (*)(uint8_t*, uint8_t*)>(0x146f340)(g_s[0], e);
      FiringEntityPrepare(e ? g_ent[1][e == g_ent[0][1]] : nullptr, env);
    }
    if (!Same()) t.Show("fire / additive / prepare", i);
  }
  std::printf("fire 0x146f1c0 / additive 0x146f0e0 / prepare 0x146f340: %ld cases, %ld mismatches (a fire entity %ld, none %ld; the additive warning %ld)\n", n, t.bad, fireWith,
              fireNone, additiveWarn);
  if (t.bad) return 1;
  {  // ---- weights
    const auto weights = o.fn<MSABI void (*)(uint8_t*, float)>(0x1470990);
    Tally w;
    long stance[6] = {}, rate = 0, early = 0, aimDown = 0, snap = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      const float dt = r.chance(10) ? 0.0f : r.uni(0.0f, 0.1f);
      g_log[0].clear(), g_log[1].clear();
      std::memcpy(g_s[1], g_s[0], kState);
      weights(g_s[0], dt);
      FiringWeights(g_s[1], Mgr(1), dt, env);
      stance[g_s[0][0x18c] < 5 ? g_s[0][0x18c] : 5]++;
      for (const uint32_t v : g_log[1]) early += v == kRelease;
      rate += Get<uint32_t>(g_ent[0][0], 8) != Get<uint32_t>(g_ent[1][0], 8) || Get<uint32_t>(g_ent[0][0], 8) & 1;
      aimDown += Get<float>(g_s[1], 0x158) == 0.0f;
      snap += Get<float>(g_s[1], 0x154) != Get<float>(g_s[0], 0x154) || g_s[1][0x18c] == 1;
      if (!Same()) {
        if (w.shown < 3) std::fprintf(stderr, "  stance %d hold %g blend %g t %g fire %g aim before %g\n", g_s[0][0x18c], Get<float>(g_s[1], 0x164), Get<float>(g_s[1], 0x168), g.timeInState, Get<float>(g_s[1], 0x160), 0.0f);
        w.Show("weights", i);
      }
    }
    std::printf("weights 0x1470990: %ld cases, %ld mismatches (stance 0 %ld, 1 %ld, 2 %ld, 3 %ld, 4 %ld, other %ld; releases %ld; the aim weight 0 %ld)\n", n, w.bad, stance[0], stance[1],
                stance[2], stance[3], stance[4], stance[5], early, aimDown);
    if (w.bad) return 1;
  }
  {  // ---- exit
    const auto exit = o.fn<MSABI void (*)(uint8_t*, const void*)>(0x146ea70);
    Tally x;
    long again = 0, lowers = 0, hands = 0, fireBits = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      const bool next = r.chance(35);
      Set<uint64_t>(g_mgr[0], 0, uint64_t(g_wvt)), Set<uint64_t>(g_mgr[1], 0, uint64_t(g_wvt));
      g_s[0][0x18c] = g_s[1][0x18c] = r.chance(15) ? 2 : g_s[0][0x18c];
      exit(g_s[0], next ? static_cast<const void*>(g_base + 0xb2639b0) : static_cast<const void*>(g_base + 0xb2639a0));
      FiringExit(g_s[1], Mgr(1), next, env);
      again += next, lowers += g_s[0][0x18c] == 2, hands += Get<uint32_t>(g_s[0], 0x190) <= 2;
      for (const uint32_t v : g_log[1]) fireBits += v == kFlag;
      if (!Same()) x.Show("exit", i);
    }
    std::printf("exit 0x146ea70: %ld cases, %ld mismatches (a re-entry %ld; stance 2 %ld; the hand in 0 .. 2 %ld; the entity's flags set %ld)\n", n, x.bad, again, lowers, hands, fireBits);
    if (x.bad) return 1;
  }
  return 0;
}
