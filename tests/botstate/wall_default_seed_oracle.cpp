// Oracle test of TrajectoryDefaultSeed (port/botstate/wall_trajectory.cpp): WallHitTrajectoryCheck's seed from the bot's own motion, 0x62d5d0, from Spider-Man2.exe next
// to the port on random components, movers and states. The component lookups 0x29bd860 / 0x29bea20, the mover's vf16, the state class getters 0x3f5600 / 0x3f5ba0 /
// 0x3f68c0, the state lookup 0x3675a90 and the states' getters 0x8333d0 / 0x833130 / 0x848400 / 0x8483f0 are logging stubs over the same answers. Compared: the
// component's bytes and the call logs.
// Usage: botstate_wall_default_seed_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_trajectory.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::botstate;
using msm2::Vec3;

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
enum Call : uint32_t { kFind = 1, kVelocity, kState, kFlungV, kFlungG, kKnockV, kKnockG };
constexpr size_t kComp = 0x780;
std::vector<uint32_t> g_log[2];
uint8_t* g_base = nullptr;
alignas(16) uint8_t g_comp[2][kComp], g_actor[0x100], g_mover[0x720], g_states[0x40], g_state[3][0x20];
uint64_t g_moverVt[0x20];
struct World {
  Vec3 moverV, flungV, knockV;
  float flungG, knockG;
  bool state[3];
} g;
void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }

const uint8_t* Find(const uint8_t* owner, const void* cls) {
  if (owner != g_actor) std::abort();
  const uint32_t rva = uint32_t(uint64_t(cls) - uint64_t(g_base));
  Put(0, {kFind, rva});
  if (rva == 0xc22b320) return g_mover;
  if (rva == 0xc247f40) return g_states;
  std::abort();
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return *reinterpret_cast<const uint16_t*>(p - 0x80 + 0x88) ? Find(p - 0x80, cls) : (std::abort(), nullptr); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return !*reinterpret_cast<const uint16_t*>(p - 0x58 + 0x88) ? Find(p - 0x58, cls) : (std::abort(), nullptr); }
MSABI void s_velocity(const uint8_t* mover, Vec3* out, uint8_t one) {
  if (mover != g_mover || one != 1) std::abort();
  Put(0, {kVelocity});
  *out = g.moverV;
}
MSABI uint64_t s_classA() { return 1; }
MSABI uint64_t s_classB() { return 2; }
MSABI uint64_t s_classC() { return 3; }
MSABI const uint8_t* s_state(const uint8_t* states, uint64_t cls, uint64_t zero) {
  if (states != g_states || cls < 1 || cls > 3 || uint32_t(zero) != 0) std::abort();
  Put(0, {kState, uint32_t(cls)});
  return g.state[cls - 1] ? g_state[cls - 1] : nullptr;
}
MSABI Vec3* s_flungV(const uint8_t* st, Vec3* buffer) { return st == g_state[0] ? (Put(0, {kFlungV}), *buffer = g.flungV, buffer) : (std::abort(), nullptr); }
MSABI float s_flungG(const uint8_t* st) { return st == g_state[0] ? (Put(0, {kFlungG}), g.flungG) : (std::abort(), 0.0f); }
MSABI Vec3* s_knockV(const uint8_t* st, Vec3* buffer) { return st == g_state[1] ? (Put(0, {kKnockV}), *buffer = g.knockV, buffer) : (std::abort(), nullptr); }
MSABI float s_knockG(const uint8_t* st) { return st == g_state[1] ? (Put(0, {kKnockG}), g.knockG) : (std::abort(), 0.0f); }

struct PortEnv final : DefaultSeedEnv {
  Vec3 MoverVelocity() override { return Put(1, {kFind, 0xc22b320, kVelocity, kFind, 0xc247f40}), g.moverV; }
  bool FlungState(Vec3* v, float* gr) override {
    Put(1, {kState, 1});
    if (!g.state[0]) return false;
    Put(1, {kFlungV, kFlungG});
    *v = g.flungV, *gr = g.flungG;
    return true;
  }
  bool KnockUpState(Vec3* v, float* gr) override {
    Put(1, {kState, 2});
    if (!g.state[1]) return false;
    Put(1, {kKnockV, kKnockG});
    *v = g.knockV, *gr = g.knockG;
    return true;
  }
  bool ThirdState() override { return Put(1, {kState, 3}), g.state[2]; }
};

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = reinterpret_cast<uint8_t*>(o.exe.base);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x3f5600, (const void*)&s_classA);
  o.exe.patch_jump(0x3f5ba0, (const void*)&s_classB);
  o.exe.patch_jump(0x3f68c0, (const void*)&s_classC);
  o.exe.patch_jump(0x3675a90, (const void*)&s_state);
  o.exe.patch_jump(0x8333d0, (const void*)&s_flungV);
  o.exe.patch_jump(0x833130, (const void*)&s_flungG);
  o.exe.patch_jump(0x848400, (const void*)&s_knockV);
  o.exe.patch_jump(0x8483f0, (const void*)&s_knockG);
  g_moverVt[0x80 / 8] = uint64_t(&s_velocity);
  const auto seed = o.fn<MSABI void (*)(uint8_t*)>(0x62d5d0);
  PortEnv env;
  long bad = 0, shown = 0, flung = 0, knock = 0, third = 0, plain = 0, kept = 0, seeded = 0;
  for (long i = 0; i < n; ++i) {
    for (size_t k = 0; k < kComp; k += 8) Set<uint64_t>(g_comp[0], k, r.next());
    for (size_t k = 0; k < sizeof g_mover; k += 8) Set<uint64_t>(g_mover, k, r.next());
    Set<uint64_t>(g_comp[0], 0x10, uint64_t(g_actor));
    Set<uint64_t>(g_mover, 0, uint64_t(g_moverVt));
    Set<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
    const auto vec = [&r] { return Vec3{r.uni(-30.0f, 30.0f), r.uni(-30.0f, 30.0f), r.uni(-30.0f, 30.0f)}; };
    g = {};
    g.moverV = r.chance(8) ? Vec3{0, 0, 0} : vec(), g.flungV = vec(), g.knockV = vec();
    g.flungG = r.uni(-30.0f, 30.0f), g.knockG = r.uni(-30.0f, 30.0f);
    g.state[0] = r.chance(25), g.state[1] = r.chance(30), g.state[2] = r.chance(40);
    g_mover[0x716] = r.chance(60);
    Set<float>(g_mover, 0x61c, r.uni(-30.0f, 30.0f));
    Set<float>(g_comp[0], 0x6cc, r.chance(70) ? 0.066f : r.uni(0.0f, 0.5f));
    g_comp[0][0x684] = r.chance(50);
    // an earlier seed's displacement: about as long as the new one will be, sometimes NaN
    const float scale = r.chance(50) ? 2.0f : 0.5f;
    Set<float>(g_comp[0], 0x688, r.uni(-1.0f, 1.0f) * scale), Set<float>(g_comp[0], 0x68c, r.chance(3) ? NAN : r.uni(-1.0f, 1.0f) * scale), Set<float>(g_comp[0], 0x690, r.uni(-1.0f, 1.0f) * scale);
    std::memcpy(g_comp[1], g_comp[0], kComp);
    const bool wasSeeded = g_comp[0][0x684] != 0;
    uint8_t before[12];
    std::memcpy(before, g_comp[0] + 0x688, 12);
    g_log[0].clear(), g_log[1].clear();
    seed(g_comp[0]);
    TrajectoryDefaultSeed(g_comp[1], g_mover, env);
    (g.state[0] ? flung : g.state[1] ? knock : g.state[2] ? third : plain)++;
    seeded += wasSeeded, kept += wasSeeded && !std::memcmp(before, g_comp[0] + 0x688, 12);
    if (std::memcmp(g_comp[0], g_comp[1], kComp) || g_log[0] != g_log[1]) {
      ++bad;
      if (shown++ < 4) {
        std::fprintf(stderr, "case %ld differs\n", i);
        for (int side = 0; side < 2; ++side) {
          std::fprintf(stderr, "  %s:", side ? "port" : "orig");
          for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
          float f[7];
          std::memcpy(f, g_comp[side] + 0x688, sizeof f);
          std::fprintf(stderr, " | %g %g %g  %g %g %g  %g\n", f[0], f[1], f[2], f[3], f[4], f[5], f[6]);
        }
      }
    }
  }
  std::printf("trajectory default seed 0x62d5d0: %ld cases, %ld mismatches (the first state %ld, the second %ld, the third %ld, the mover's own %ld; an earlier seed %ld, its displacement kept %ld)\n", n, bad,
              flung, knock, third, plain, seeded, kept);
  return bad ? 1 : 0;
}
