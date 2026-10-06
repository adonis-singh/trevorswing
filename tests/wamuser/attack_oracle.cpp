// Oracle test of HeroWAMUser's attack graph tags 0xfbb590 and stance 0xfbb0a0 (port/wamuser/attack.cpp): the originals
// from Spider-Man2.exe next to the port on random states (moves with and without a WebStrikeIntro HeroStateType and
// strike bits, targets with and without a transform, edge floats in every position and direction). Compared: the
// HeroWAMUser bytes and the ordered log of graph tags / floats and tracker calls. Stubbed: 0xfbe2c0, the HeroStateType's
// vf+0x40, Driver_ActorPosition 0x29ba760, 0x378800, Actor_FindComponent 0x29bd860 / 0x29bea20, 0x3eef60, the graph
// setters 0x28ce990 / 0x28cebc0, the macro's vf+0x60, 0xf329f0 and 0xf32b40. Real: 0x311dad0 BasisFromDirectionPos.
// Usage: wamuser_attack_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wam_user.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wamuser;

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
  float f(float scale) {
    switch (next() % 20) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, chance(50) ? 0x7fc00000u : 0xffc00000u);
      case 3: return chance(50) ? INFINITY : -INFINITY;
      case 4: return chance(50) ? 2.5f : -0.5f;
      case 5: return 0.707f;
      default: return uni(-scale, scale);
    }
  }
};

template <class T> void put(void* b, size_t off, T v) { std::memcpy(static_cast<uint8_t*>(b) + off, &v, sizeof v); }
template <class T> T get(const void* b, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(b) + off, sizeof v);
  return v;
}

alignas(16) uint8_t g_user[0x190], g_userP[0x190];
alignas(16) uint8_t g_cache[0x300], g_hero[0x100], g_target[0x100], g_xform[0x80];
alignas(16) uint8_t g_move[0x1c0], g_def[0x480], g_hst[0x80], g_macro[0x10], g_mover[0x780], g_tracker[0x200];
alignas(16) uint8_t g_beam[0x200], g_grasp[0x10], g_kind[0x10], g_graph[0x10];
void* g_hstVt[16];
void* g_macroVt[16];
float g_heroPos[3], g_targetPos[3];

struct World {
  bool move, webStrike, beam, beamBit, grasp, kindComp, xform;
  uint32_t macro, kindTag;
} W;

std::vector<uint64_t> g_log;
int g_err;
#define ERR (g_err++)
void Log(uint64_t a, uint64_t b, uint64_t c) {
  g_log.push_back(a);
  g_log.push_back(b);
  g_log.push_back(c);
}

constexpr uint32_t kMove = 0x1234;

MSABI void* s_move(const uint32_t* h) { return W.move && *h == kMove ? g_move : nullptr; }
MSABI uint8_t s_isA(void* self, uint32_t h) {
  if (self != g_hst || h != 0xc6aa87cb) ERR;
  return W.webStrike;
}
MSABI float* s_heroPos(void* u) {
  if (u != g_user) ERR;
  return g_heroPos;
}
MSABI float* s_targetPos(void* a) {
  if (a != g_target) ERR;
  return g_targetPos;
}
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - ts::Oracle::get().exe.base;
  uint8_t* actor = table - 0x58;
  if (table == g_hero + 0x80 || table == g_target + 0x80) actor = table - 0x80;
  if (actor == g_hero) {
    if (c == 0xb237840) return W.beam ? g_beam : nullptr;
    if (c == 0xb24be40) return W.grasp ? g_grasp : nullptr;
  }
  if (actor == g_target && c == 0xad6ec60) return W.kindComp ? g_kind : nullptr;
  ERR;
  return nullptr;
}
MSABI uint32_t s_kindTag(void* comp) {
  if (comp != g_kind) ERR;
  return W.kindTag;
}
MSABI void s_tag(void* g, uint32_t key, uint32_t v) {
  if (g != g_graph) ERR;
  Log(1, key, v);
}
MSABI void s_float(void* g, uint32_t key, float v) {
  if (g != g_graph) ERR;
  Log(2, key, __builtin_bit_cast(uint32_t, v));
}
MSABI uint8_t s_macro(void* self, uint32_t mask) {
  if (self != g_macro) ERR;
  return (W.macro & mask) != 0;
}
MSABI void s_fallMode(void* t, uint32_t a, uint32_t b, uint32_t c) {
  if (t != g_tracker || a || b || c) ERR;
  Log(3, 0, 0);
}
MSABI void s_f146(void* t) {
  if (t != g_tracker) ERR;
  Log(4, 0, 0);
}

struct Env final : AttackTagsEnv {
  const uint8_t* Move(uint32_t m) override { return W.move && m == kMove ? g_move : nullptr; }
  bool IsA(const void* o, uint32_t h) override {
    if (o != g_hst || h != 0xc6aa87cb) ERR;
    return W.webStrike;
  }
  Vec3 HeroPosition() override { return {g_heroPos[0], g_heroPos[1], g_heroPos[2]}; }
  Vec3 TargetPosition(uint64_t t) override {
    if (t != uint64_t(reinterpret_cast<uintptr_t>(g_target))) ERR;
    return {g_targetPos[0], g_targetPos[1], g_targetPos[2]};
  }
  const uint8_t* TargetTransform(uint64_t) override { return W.xform ? g_xform : nullptr; }
  bool TargetTag(uint64_t, uint32_t* tag) override {
    if (!W.kindComp) return false;
    *tag = W.kindTag;
    return true;
  }
  void SetTag(uint32_t key, uint32_t v) override { Log(1, key, v); }
  void SetFloat(uint32_t key, float v) override { Log(2, key, __builtin_bit_cast(uint32_t, v)); }
  bool Macro(uint32_t mask) override { return (W.macro & mask) != 0; }
  const uint8_t* BeamIdle() override { return W.beam ? g_beam : nullptr; }
  bool WallGrasp() override { return W.grasp; }
  float MoverContactTime() override { return get<float>(g_mover, 0x6dc); }
  void TrackerFallMode0() override { Log(3, 0, 0); }
  void TrackerF146() override { Log(4, 0, 0); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wamuser_attack_oracle"};
  Rng r(7);
  const auto& e = o.exe;
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x29ba760, (const void*)&s_heroPos);
  e.patch_jump(0x378800, (const void*)&s_targetPos);
  e.patch_jump(0x29bd860, (const void*)&s_find);
  e.patch_jump(0x29bea20, (const void*)&s_find);
  e.patch_jump(0x3eef60, (const void*)&s_kindTag);
  e.patch_jump(0x28ce990, (const void*)&s_tag);
  e.patch_jump(0x28cebc0, (const void*)&s_float);
  e.patch_jump(0xf329f0, (const void*)&s_fallMode);
  e.patch_jump(0xf32b40, (const void*)&s_f146);
  g_hstVt[8] = (void*)&s_isA;
  g_macroVt[12] = (void*)&s_macro;
  put<void*>(g_hst, 0, g_hstVt);
  put<void*>(g_macro, 0, g_macroVt);
  put<void*>(g_move, 0x90, g_def);
  put<void*>(g_cache, 0x50, g_graph);
  put<void*>(g_cache, 0xa8, g_macro);
  put<void*>(g_cache, 0xf8, g_mover);
  put<void*>(g_cache, 0x250, g_tracker);
  put<uint16_t>(g_hero, 0x88, 0);
  put<uint16_t>(g_target, 0x88, 0);
  const auto oTags = o.fn<MSABI void (*)(void*, void*, const float*, uint32_t, uint8_t)>(0xfbb590);
  const auto oStance = o.fn<MSABI void (*)(void*, uint32_t)>(0xfbb0a0);
  Env env;
  int withTarget = 0, ranged = 0, stanced = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : g_user) b = uint8_t(r.next());
    put<void*>(g_user, 0x10, g_hero);
    put<void*>(g_user, 0x58, g_cache);
    for (int c = 0; c < 3; ++c) put<float>(g_user, 0xe0 + 4 * size_t(c), r.chance(85) ? r.uni(-1, 1) : r.f(2));
    if (r.chance(50)) put<uint32_t>(g_user, 0xec, get<uint32_t>(g_user, 0xec) & ~0x40u);
    W.move = r.chance(80);
    W.webStrike = r.chance(15);
    put<void*>(g_def, 0x258, g_hst);
    put<uint64_t>(g_move, 0xd0, r.chance(60) ? 0 : (r.next() & 0x3000));
    put<float>(g_def, 0x198, r.chance(70) ? r.uni(0, 6) : r.f(10));
    put<float>(g_def, 0x19c, r.chance(70) ? r.uni(0, 12) : r.f(20));
    for (int c = 0; c < 3; ++c) {
      g_heroPos[c] = r.chance(90) ? r.uni(-20, 20) : r.f(100);
      g_targetPos[c] = r.chance(90) ? g_heroPos[c] + r.uni(-8, 8) : r.f(100);
    }
    const bool target = r.chance(60);
    W.xform = r.chance(85);
    put<void*>(g_target, 0, W.xform ? (void*)g_xform : nullptr);
    for (int c = 0; c < 3; ++c) put<float>(g_xform, 0x20 + 4 * size_t(c), r.chance(85) ? r.uni(-1, 1) : r.f(2));
    put<float>(g_xform, 0x78, r.chance(80) ? r.uni(0.5f, 2) : r.f(2));
    float dir[3];
    for (float& d : dir) d = r.chance(85) ? r.uni(-1, 1) : r.f(2);
    W.macro = uint32_t(r.next()) & (r.chance(50) ? 0 : 0x1fc000);
    W.beam = r.chance(50);
    put<uint8_t>(g_beam, 0x1a8, uint8_t(r.next()));
    W.grasp = r.chance(30);
    put<float>(g_mover, 0x6dc, r.chance(80) ? r.uni(-2, 2) : r.f(5));
    W.kindComp = r.chance(70);
    W.kindTag = uint32_t(r.next());
    const bool stance = r.chance(60);
    std::memcpy(g_userP, g_user, sizeof g_user);
    g_log.clear();
    oTags(g_user, target ? g_target : nullptr, dir, kMove, stance);
    const std::vector<uint64_t> want = g_log;
    g_log.clear();
    AttackTags(*reinterpret_cast<HeroWAMUser*>(g_userP), target ? uint64_t(reinterpret_cast<uintptr_t>(g_target)) : 0, dir,
               kMove, stance, env);
    k.eq_bytes(g_userP, g_user, "0xfbb590 user", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want.data()), want.size() * 8}, "0xfbb590 calls", uint64_t(i));
    withTarget += target;
    for (size_t j = 0; j + 2 < want.size(); j += 3) {
      ranged += want[j] == 2;
      stanced += want[j] == 1 && want[j + 1] == 0x3b8958d4;
    }
    // 0xfbb0a0.
    const uint32_t st = uint32_t(r.next());
    std::memcpy(g_userP, g_user, sizeof g_user);
    g_log.clear();
    oStance(g_user, st);
    const std::vector<uint64_t> want2 = g_log;
    g_log.clear();
    SetStance(*reinterpret_cast<HeroWAMUser*>(g_userP), st, env);
    k.eq_bytes(g_userP, g_user, "0xfbb0a0 user", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want2.data()), want2.size() * 8}, "0xfbb0a0 calls", uint64_t(i));
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d with a target, %d range tags, %d stance tags\n", n, withTarget, ranged, stanced);
  return k.report();
}
