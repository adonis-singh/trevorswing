// Oracle test of port/botstate/wall_hit.cpp: the original 0x4b2810 (BehaviorBotReactGraph's wall-hit check) from Spider-Man2.exe next to the port on one random behavior
// image. The component / actor lookups 0x29bd7b0, 0x28a8970, 0x29bd860 / 0x29bea20, the config 0x4b0400 + 0x69ade0, the webbed test 0x16c2970, the finder's query
// 0x62c030, the wall stick request 0x4bd5f0, the light reaction 0x4bd3f0 and the behavior's vf 0xc0 / 0xc8 are logging stubs over the same answers.
// Compared: the returned byte and the call logs (every argument). Usage: botstate_wall_hit_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_hit.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2;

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
  float timer() {  // a countdown: mostly a small value either side of 0, now and then 0, -0, NaN, an infinity
    switch (next() % 10) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return chance(50) ? INFINITY : -INFINITY;
      default: return float(int(next() % 2001) - 1000) * 0.001f;
    }
  }
};
enum Call : uint32_t { kComponent = 1, kConfig, kActor, kFind, kWebbed, kFeature, kStick, kKind4, kHeavy, kLight };
constexpr uint32_t kClasses[4] = {0xb87a000, 0xbae9a10, 0xc1edfb0, 0xae988a0};

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_behavior[0x500], g_finder[0x40], g_wam[0x200], g_cfg[0x100], g_feature[0x80], g_actor[2][0x100], g_comp[4][0x80];
uint64_t g_vtable[32];
struct World {
  bool finder, wam, entity, comp[4], webbed, feature, stick, kind4, heavy, light;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// The answers (side 0 the original's stubs, 1 the port's env).
const uint8_t* Component(int side, uint32_t handle) {
  Put(side, {kComponent, handle});
  if (handle >> 24 == 0x64) return g.finder ? g_finder : nullptr;
  if (handle >> 24 == 0x70) return g.wam ? g_wam : nullptr;
  std::abort();
}
const uint8_t* Actor(int side, uint32_t handle) {
  Put(side, {kActor, handle});
  if (handle >> 24 == 0x48) return g_actor[0];
  if (handle >> 24 == 0x24) return g.entity ? g_actor[1] : nullptr;
  std::abort();
}
const uint8_t* Find(int side, const uint8_t* actor, uint32_t cls) {
  for (int i = 0; i < 4; ++i)
    if (kClasses[i] == cls) {
      if (actor != g_actor[i == 0 ? 0 : 1]) std::abort();
      Put(side, {kFind, uint32_t(i)});
      return g.comp[i] ? g_comp[i] : nullptr;
    }
  std::abort();
}
const uint8_t* Feature(int side, const uint8_t* finder, uint32_t mask, bool webbedKind, float hi, float lo) {
  if (finder != g_finder) std::abort();
  Put(side, {kFeature, mask, uint32_t(webbedKind), Bits(hi), Bits(lo)});
  return g.feature ? g_feature : nullptr;
}

MSABI const uint8_t* s_component(const uint32_t* handle) { return Component(0, *handle); }
MSABI const uint8_t* s_token(const uint8_t* b) { return b == g_behavior ? g_behavior + 8 : (std::abort(), nullptr); }
MSABI const uint8_t* s_config(const uint8_t* token) {
  if (token != g_behavior + 8) std::abort();
  Put(0, {kConfig});
  return g_cfg;
}
MSABI const uint8_t* s_actor(const uint32_t* handle) { return Actor(0, *handle); }
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base)); }
MSABI uint8_t s_webbed(const uint8_t* comp) {
  if (comp != g_comp[0]) std::abort();
  Put(0, {kWebbed});
  return g.webbed;
}
MSABI const uint8_t* s_feature(const uint8_t* finder, uint32_t mask, uint8_t webbedKind, float hi, float lo) { return Feature(0, finder, mask, webbedKind, hi, lo); }
bool Tail(int side, uint32_t call, const uint8_t* feature, bool answer) {
  if (feature != g_feature) std::abort();
  Put(side, {call});
  return answer;
}
MSABI uint8_t s_stick(const uint8_t* b, const uint8_t* f) { return b == g_behavior ? Tail(0, kStick, f, g.stick) : (std::abort(), 0); }
MSABI uint8_t s_kind4(const uint8_t* b, const uint8_t* f) { return b == g_behavior ? Tail(0, kKind4, f, g.kind4) : (std::abort(), 0); }
MSABI uint8_t s_heavy(const uint8_t* b, const uint8_t* f) { return b == g_behavior ? Tail(0, kHeavy, f, g.heavy) : (std::abort(), 0); }
MSABI uint8_t s_light(const uint8_t* b, const uint8_t* f) { return b == g_behavior ? Tail(0, kLight, f, g.light) : (std::abort(), 0); }

struct PortEnv final : botstate::WallHitEnv {
  const uint8_t* ComponentFromHandle(uint32_t h) override { return Component(1, h); }
  const uint8_t* HitReactConfig() override {
    Put(1, {kConfig});
    return g_cfg;
  }
  uint64_t ActorFromHandle(uint32_t h) override { return uint64_t(Actor(1, h)); }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override { return uint64_t(Find(1, reinterpret_cast<const uint8_t*>(actor), cls)); }
  bool WebbedActive(uint64_t comp) override {
    if (comp != uint64_t(g_comp[0])) std::abort();
    Put(1, {kWebbed});
    return g.webbed;
  }
  const uint8_t* FinderFeature(const uint8_t* finder, uint32_t mask, bool webbedKind, float hi, float lo) override { return Feature(1, finder, mask, webbedKind, hi, lo); }
  const uint8_t* ComponentData(uint64_t comp) override { return reinterpret_cast<const uint8_t*>(comp); }
  bool WallStick(const uint8_t* f) override { return Tail(1, kStick, f, g.stick); }
  bool WallKind4(const uint8_t* f) override { return Tail(1, kKind4, f, g.kind4); }
  bool WallHeavy(const uint8_t* f) override { return Tail(1, kHeavy, f, g.heavy); }
  bool WallLight(const uint8_t* f) override { return Tail(1, kLight, f, g.light); }
};

template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x4b0400, (const void*)&s_token);
  o.exe.patch_jump(0x69ade0, (const void*)&s_config);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x16c2970, (const void*)&s_webbed);
  o.exe.patch_jump(0x62c030, (const void*)&s_feature);
  o.exe.patch_jump(0x4bd5f0, (const void*)&s_stick);
  o.exe.patch_jump(0x4bd3f0, (const void*)&s_light);
  g_vtable[0xc0 / 8] = uint64_t(&s_kind4), g_vtable[0xc8 / 8] = uint64_t(&s_heavy);
  const auto check = o.fn<MSABI uint8_t (*)(uint8_t*, uint8_t)>(0x4b2810);
  PortEnv env;
  long bad = 0, shown = 0, started = 0, asked = 0, stickMask = 0, sticks = 0;
  for (long i = 0; i < n; ++i) {
    for (auto& b : g_behavior) b = uint8_t(r.next());
    for (auto& b : g_cfg) b = uint8_t(r.next());
    for (auto& b : g_feature) b = uint8_t(r.next());
    for (auto& b : g_wam) b = uint8_t(r.next());
    for (auto& a : g_actor) {
      for (auto& b : a) b = uint8_t(r.next());
      Set<uint16_t>(a, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    }
    for (auto& c : g_comp)
      for (auto& b : c) b = uint8_t(r.next());
    Set<uint64_t>(g_behavior, 0, uint64_t(g_vtable));
    Set<uint32_t>(g_behavior, 0x64, 0x64000000u | r.u(1 << 20));
    Set<uint32_t>(g_behavior, 0x70, 0x70000000u | r.u(1 << 20));
    Set<uint32_t>(g_behavior, 0x48, 0x48000000u | r.u(1 << 20));
    Set<float>(g_behavior, 0x3b4, r.chance(60) ? -0.5f : r.timer());
    Set<float>(g_behavior, 0x3b8, r.chance(60) ? 1.5f : r.timer());
    for (size_t off : {0x3b0, 0x3b1, 0x3b2}) g_behavior[off] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    g_behavior[0x34] = r.chance(30) ? 0xc : r.chance(30) ? 0x1f : uint8_t(r.next());
    Set<uint32_t>(g_behavior, 0x328, r.chance(40) ? 0x18 : uint32_t(r.next()));
    g_cfg[0x88] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    g_cfg[0x89] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
    g_comp[3][0x48] = r.chance(60) ? 0 : uint8_t(1 + r.u(255));
    Set<uint32_t>(g_feature, 0x24, 0x24000000u | r.u(1 << 20));
    Set<uint32_t>(g_feature, 0x34, r.chance(90) ? r.u(9) : uint32_t(r.next()));
    g = {r.chance(92), r.chance(80), r.chance(80), {r.chance(50), r.chance(40), r.chance(40), r.chance(70)}, r.chance(50), r.chance(85), r.chance(60), r.chance(50), r.chance(50), r.chance(50)};
    const bool entity = r.chance(60);
    g_log[0].clear(), g_log[1].clear();
    const uint8_t want = check(g_behavior, entity);
    const uint8_t got = botstate::WallHitCheck(g_behavior, entity, env);
    started += want != 0;
    for (size_t k = 0; k + 1 < g_log[0].size(); ++k)
      if (g_log[0][k] == kFeature) ++asked, stickMask += (g_log[0][k + 1] & 0xe0) != 0;
    sticks += !g_log[0].empty() && g_log[0].back() == kStick && want;
    if (want != got || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 4) {
        std::fprintf(stderr, "case %ld: ret orig %u port %u\n", i, want, got);
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("wall hit check 0x4b2810: %ld cases, %ld checks, %ld mismatches\n", n, 2 * n, bad);
  std::printf("  %ld asked the finder (%ld with the stick's kinds in the mask), %ld started a reaction, %ld of them the wall stick\n", asked, stickMask, started, sticks);
  return bad ? 1 : 0;
}
