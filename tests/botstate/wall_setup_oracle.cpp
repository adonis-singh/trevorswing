// Oracle test of port/botstate/wall_setup.cpp: BehaviorBotReactGraph's wall type setup 0x4aecf0 and the trajectory check's seeds for a reaction 0x4aefe0 from
// Spider-Man2.exe next to the ports on one random behavior image. The handle and actor lookups 0x29bd7b0 / 0x28a8970, the class test 0x29ba530, the config 0x69ade0,
// the wall types' vf1, the event's distance 0xbe0a00 and hit direction 0x2ffe480, the component 0x28a42c0, the positions 0x378800 and the seeds 0x62d420 / 0x62d880
// are logging stubs over the same answers; Normalize is the original's own against the ported math. Compared: the behavior image and the call logs (the seeds by bits).
// Usage: botstate_wall_setup_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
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
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
  float gate() {  // a value around the gates: 0, -0, NaN, negative, positive
    switch (u(8)) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return -1.0f;
      default: return uni(-0.5f, 3.0f);
    }
  }
};
enum Call : uint32_t { kHr = 1, kIsA, kCfg, kHash, kWam, kEvent, kComponent, kDamager, kPos, kHitDir, kSeedDistance, kSeedVelocity };

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_b[2][0x500], g_ev[0x300], g_p8[0x100], g_p98[0x60], g_hrHolder[0x40], g_hr[0x20], g_cfg[0x100], g_wam[0x200], g_type[2][0x40], g_capsule[0x80], g_owner[0x20],
    g_obj[0x80], g_dmg[0x20], g_comp[0x40];
uint64_t g_hrVt[16], g_typeVt[2][4];
struct World {
  bool e8, hr, isa, cfg, wam, evHas, capsule, obj, damager;
  uint32_t hash[2];
  float evDist;
  Vec3 botPos, dmgPos, hitDir;
} g;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

MSABI const uint8_t* s_handle(const uint8_t* p) {
  if (p == g_hrHolder + 0x1c) return Put(0, {kHr}), g.hr ? g_hr : nullptr;
  if (p == g_b[0] + 0x70) return Put(0, {kWam}), g.wam ? g_wam : nullptr;
  std::abort();
}
MSABI const void* s_hrClass(const uint8_t*) { return g_hr; }
MSABI uint8_t s_isA(const void* ci, const void*) { return ci == g_hr ? (Put(0, {kIsA}), g.isa) : (std::abort(), 0); }
MSABI const uint8_t* s_config(const uint8_t* comp) {
  if (comp && comp != g_hr) std::abort();
  Put(0, {kCfg, comp != nullptr});
  return g.cfg ? g_cfg : nullptr;
}
MSABI uint32_t s_hash0(const uint8_t*) { return Put(0, {kHash, 0}), g.hash[0]; }
MSABI uint32_t s_hash1(const uint8_t*) { return Put(0, {kHash, 1}), g.hash[1]; }
MSABI uint8_t s_event(float* out, const uint8_t* ev) {
  if (ev != g_ev) std::abort();
  Put(0, {kEvent});
  if (g.evHas) *out = g.evDist;
  return g.evHas;
}
MSABI const uint8_t* s_actor(const uint8_t* p) {
  if (p == g_b[0] + 0x48) return g_owner;
  Put(0, {kDamager, Get<uint32_t>(p, 0)});
  return g.damager ? g_dmg : nullptr;
}
MSABI const uint8_t* s_component(const uint8_t* actor, const void*, uint32_t zero) {
  if (actor != g_owner || zero) std::abort();
  Put(0, {kComponent});
  return g_comp;
}
MSABI const Vec3* s_position(const uint8_t* actor) {
  Put(0, {kPos, actor == g_dmg});
  return actor == g_dmg ? &g.dmgPos : actor == g_owner ? &g.botPos : (std::abort(), nullptr);
}
MSABI Vec3* s_hitDir(Vec3* out, const uint8_t* p) {
  if (p != g_ev + 0x1e8) std::abort();
  Put(0, {kHitDir});
  *out = g.hitDir;
  return out;
}
void SeedDistance(int side, const Vec3& d) { Put(side, {kSeedDistance, Bits(d.x), Bits(d.y), Bits(d.z)}); }
void SeedVelocity(int side, const Vec3& v, float gravity) { Put(side, {kSeedVelocity, Bits(v.x), Bits(v.y), Bits(v.z), Bits(gravity)}); }
MSABI void s_seedDistance(const uint8_t* comp, const Vec3* d) { comp == g_comp ? SeedDistance(0, *d) : std::abort(); }
MSABI void s_seedVelocity(const uint8_t* comp, const Vec3* v, float gravity) { comp == g_comp ? SeedVelocity(0, *v, gravity) : std::abort(); }

struct PortEnv final : botstate::WallSetupEnv {
  const uint8_t* HitReactConfig() override {
    bool comp = false;
    if (g.e8) {
      Put(1, {kHr});
      if (g.hr) Put(1, {kIsA}), comp = g.isa;
    }
    Put(1, {kCfg, comp});
    return g.cfg ? g_cfg : nullptr;
  }
  uint32_t TypeHash(const uint8_t* type) override {
    const uint32_t i = type == g_type[1];
    return Put(1, {kHash, i}), g.hash[i];
  }
  const uint8_t* ComponentFromHandle(uint32_t) override { return Put(1, {kWam}), g.wam ? g_wam : nullptr; }
  bool EventWallStickDistance(const uint8_t*, float* out) override {
    Put(1, {kEvent});
    if (g.evHas) *out = g.evDist;
    return g.evHas;
  }
  const uint8_t* TrajectoryComponent() override { return Put(1, {kComponent}), g_comp; }
  const uint8_t* Capsule() override { return g.capsule ? g_capsule : nullptr; }
  const uint8_t* BotObject() override { return g.obj ? g_obj : nullptr; }
  bool DamagerPosition(const uint8_t* ev, Vec3* bot, Vec3* damager) override {
    Put(1, {kDamager, Get<uint32_t>(ev, 0x138)});
    if (!g.damager) return false;
    Put(1, {kPos, 0, kPos, 1});
    *bot = g.botPos, *damager = g.dmgPos;
    return true;
  }
  Vec3 HitDirection(const uint8_t*) override { return Put(1, {kHitDir}), g.hitDir; }
  void SeedDistance(const Vec3& d) override { ::SeedDistance(1, d); }
  void SeedVelocity(const Vec3& v, float gravity) override { ::SeedVelocity(1, v, gravity); }
};

Vec3 Vec(Rng& r) {
  const int kind = int(r.u(8));
  if (kind == 0) return {0.0f, 0.0f, 0.0f};
  if (kind == 1) return {0.0f, r.uni(-2.0f, 2.0f), 0.0f};  // nothing in the plane
  if (kind == 2) return {r.gate(), r.gate(), r.gate()};
  return {r.uni(-3.0f, 3.0f), r.uni(-3.0f, 3.0f), r.uni(-3.0f, 3.0f)};
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x69ade0, (const void*)&s_config);
  o.exe.patch_jump(0xbe0a00, (const void*)&s_event);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x28a42c0, (const void*)&s_component);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  o.exe.patch_jump(0x2ffe480, (const void*)&s_hitDir);
  o.exe.patch_jump(0x62d420, (const void*)&s_seedDistance);
  o.exe.patch_jump(0x62d880, (const void*)&s_seedVelocity);
  g_hrVt[0x48 / 8] = uint64_t(&s_hrClass);
  g_typeVt[0][1] = uint64_t(&s_hash0), g_typeVt[1][1] = uint64_t(&s_hash1);
  const auto setup = o.fn<MSABI void (*)(uint8_t*, uint8_t*, uint8_t*, uint8_t*, const Vec3*, const Vec3*, float)>(0x4aecf0);
  const auto seed = o.fn<MSABI void (*)(uint8_t*, uint8_t*, float, const Vec3*, const Vec3*, float)>(0x4aefe0);
  PortEnv env;
  constexpr uint32_t kHashes[4] = {0x241361a6, 0x3538470e, 0x594f7d2d, 0x12345678};
  long bad = 0, shown = 0, calls[2] = {}, light = 0, heavy = 0, byDistance = 0, byVelocity = 0;
  for (long i = 0; i < n; ++i) {
    uint8_t* b = g_b[0];
    for (auto& x : g_b[0]) x = uint8_t(r.next());
    for (auto& x : g_ev) x = uint8_t(r.next());
    for (auto& x : g_cfg) x = uint8_t(r.next());
    for (auto& x : g_wam) x = uint8_t(r.next());
    for (auto& x : g_comp) x = uint8_t(r.next());
    for (auto& t : g_type)
      for (auto& x : t) x = uint8_t(r.next());
    g = {r.chance(90), r.chance(90), r.chance(90), r.chance(92), r.chance(85), r.chance(60), r.chance(60), r.chance(85), r.chance(60), {}, r.uni(0.0f, 3.0f), {}, {}, {}};
    g.hash[0] = kHashes[r.chance(45) ? 0 : r.chance(45) ? 1 : r.chance(80) ? 2 : 3], g.hash[1] = kHashes[r.chance(45) ? 0 : r.chance(60) ? 1 : r.u(4)];
    g.botPos = Vec(r), g.dmgPos = r.chance(8) ? g.botPos : Vec(r), g.hitDir = Vec(r);
    Set<uint64_t>(b, 8, uint64_t(g_p8));
    Set<uint64_t>(g_p8, 0xe8, g.e8 ? uint64_t(g_hrHolder) : 0);
    Set<uint64_t>(g_p8, 0x98, uint64_t(g_p98));
    Set<uint64_t>(g_p98, 0x48, g.capsule ? uint64_t(g_capsule) : 0);
    Set<uint64_t>(g_hr, 0, uint64_t(g_hrVt));
    Set<uint64_t>(g_owner, 0, g.obj ? uint64_t(g_obj) : 0);
    for (int k = 0; k < 2; ++k) Set<uint64_t>(g_type[k], 0, uint64_t(g_typeVt[k]));
    Set<float>(g_capsule, 0x70, r.uni(0.2f, 0.7f));
    Set<Vec3>(g_obj, 0x20, Vec(r)), Set<float>(g_obj, 0x78, r.chance(70) ? r.uni(0.5f, 2.0f) : r.gate());
    g_cfg[0x70] = r.chance(88) ? uint8_t(1 + r.u(255)) : 0;
    Set<float>(g_cfg, 0xac, r.chance(50) ? r.uni(0.2f, 2.0f) : r.gate()), Set<float>(g_cfg, 0xb8, r.uni(0.0f, 2.0f));
    for (int k = 0; k < 2; ++k) {
      g_type[k][0x28] = r.chance(50) ? 0 : uint8_t(1 + r.u(255));
      for (size_t off : {0x2c, 0x30, 0x34, 0x38}) Set<float>(g_type[k], off, r.gate());
      if (r.chance(50)) Set<float>(g_type[k], 0x28, r.gate());  // the heavy type's damage (the light type's flag byte)
    }
    Set<float>(b, 0x3bc, r.uni(0.0f, 50.0f));
    std::memcpy(g_b[1], g_b[0], sizeof g_b[0]);
    const int which = r.chance(70) ? 0 : 1;
    const Vec3 dir = Vec(r), vel = Vec(r);
    const bool hasDir = r.chance(30), hasVel = r.chance(40), hasFallback = r.chance(80), hasType = r.chance(97);
    const float gravity = r.chance(50) ? r.gate() : 0.0f, distance = r.gate();
    g_log[0].clear(), g_log[1].clear();
    ++calls[which];
    if (which == 0) {
      setup(g_b[0], g_ev, hasType ? g_type[0] : nullptr, hasFallback ? g_type[1] : nullptr, hasDir ? &dir : nullptr, hasVel ? &vel : nullptr, gravity);
      botstate::WallTypeSetup(g_b[1], g_ev, hasType ? g_type[0] : nullptr, hasFallback ? g_type[1] : nullptr, hasDir ? &dir : nullptr, hasVel ? &vel : nullptr, gravity, env);
      light += g_b[0][0x3b0] == 1 && Get<uint32_t>(g_b[0], 0x3b4) == Get<uint32_t>(g_type[0], 0x30);
      heavy += g_b[0][0x3b1] == 1;
    } else {
      seed(g_b[0], g_ev, distance, hasDir ? &dir : nullptr, hasVel ? &vel : nullptr, gravity);
      botstate::WallSeedForReaction(g_b[1], g_ev, distance, hasDir ? &dir : nullptr, hasVel ? &vel : nullptr, gravity, env);
    }
    for (uint32_t v : g_log[0]) byDistance += v == kSeedDistance, byVelocity += v == kSeedVelocity;
    Set<uint64_t>(g_b[1], 8, Get<uint64_t>(g_b[0], 8));
    if (std::memcmp(g_b[0], g_b[1], sizeof g_b[0]) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 6) {
        std::fprintf(stderr, "case %ld (function %d, hashes %x %x)\n", i, which, g.hash[0], g.hash[1]);
        for (size_t k = 0; k < sizeof g_b[0]; k += 4)
          if (std::memcmp(g_b[0] + k, g_b[1] + k, 4)) std::fprintf(stderr, "  +%#zx: orig %08x port %08x\n", k, Get<uint32_t>(g_b[0], k), Get<uint32_t>(g_b[1], k));
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          std::fprintf(stderr, "\n");
        }
      }
    }
  }
  std::printf("wall type setup 0x4aecf0 / reaction seed 0x4aefe0: %ld cases, %ld mismatches\n", n, bad);
  std::printf("  setup %ld, seed %ld; seeds by distance %ld, by velocity %ld; behaviors left heavy %ld\n", calls[0], calls[1], byDistance, byVelocity, heavy);
  (void)light;
  return bad ? 1 : 0;
}
