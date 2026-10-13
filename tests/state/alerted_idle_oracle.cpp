// Oracle test of port/state/alerted_idle.cpp against Spider-Man2.exe: HeroStateAlertedIdle's four overrides on HeroStateIdle, vf10 0x1358ab0 (reset),
// vf11 0x1358af0 (enter), vf25 0x1358b60 (the class to play) and vf29 0x1358be0 (the fidget times). The originals run on random processor images; Idle's
// own functions (0x1360230, 0x1360320, 0x1360fb0, 0x13618f0) and the graph's (0x28ce990 set a variable, 0x28cd810 has a class) are logging stubs with
// random answers (NaN and infinities among the times). Compared: the processor image, the combat component's flag word, the calls with their arguments in
// order, the results.
// Usage: state_alerted_idle_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_alerted_idle.h"
#include "oracle.h"

using namespace msm2::state;
#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s = 0x51ab3c9d2f7e6b01ull;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float number() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x40a00000, 0x41000000, 0x7f800000, 0xff800000, 0x7fc052a1, 0xffc01234};
    if (next() % 4 == 0) return std::bit_cast<float>(special[next() % std::size(special)]);
    return float(next() >> 40) * 0x1p-20f - 4.0f;  // -4 .. 12
  }
};

alignas(16) uint8_t g_proc[2][0x178], g_cache[0x100], g_graph[0x10], g_combat[2][0x750];
IdleData g_data;
int g_side;  // 0 the exe's run, 1 the port's
std::vector<uint64_t> g_log[2];
bool g_hasCombat;
uint8_t g_graphHas;
uint32_t g_idleAnim;
float g_times[4];
int g_err;

void Log(uint64_t v) { g_log[g_side].push_back(v); }
MSABI void s_reset(void* p) {
  if (p != g_proc[0]) g_err = __LINE__;
  Log(1);
  g_proc[0][0x160] = 0x77, g_proc[0][0x161] = 0x78, g_proc[0][0x162] = 0x79;  // the port's stub writes the same: the overrides come after it
}
MSABI void s_setVar(void* graph, uint32_t key, uint32_t value) {
  if (graph != g_graph) g_err = __LINE__;
  Log(2), Log(key), Log(value);
}
MSABI void s_enter(void* p, const void* data) {
  if (p != g_proc[0] || data != &g_data) g_err = __LINE__;
  Log(3);
}
MSABI uint8_t s_graphHas(void* graph, uint32_t cls) {
  if (graph != g_graph) g_err = __LINE__;
  Log(4), Log(cls);
  return g_graphHas;
}
MSABI uint32_t s_idleAnim(void* p, int32_t mode) {
  if (p != g_proc[0]) g_err = __LINE__;
  Log(5), Log(uint32_t(mode));
  return g_idleAnim;
}
MSABI void s_times(void* p, float* a, float* b, float* c, float* d) {
  if (p != g_proc[0]) g_err = __LINE__;
  Log(6), Log((a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0) | (d ? 8 : 0));
  if (a) *a = g_times[0];
  if (b) *b = g_times[1];
  if (c) *c = g_times[2];
  if (d) *d = g_times[3];
}

struct PortEnv final : AlertedIdleEnv {
  void IdleReset() override {
    Log(1);
    g_proc[1][0x160] = 0x77, g_proc[1][0x161] = 0x78, g_proc[1][0x162] = 0x79;
  }
  void SetGraphVar(uint32_t key, uint32_t value) override { Log(2), Log(key), Log(value); }
  void IdleOnEnter(const IdleData&) override { Log(3); }
  bool HasCombat() override { return g_hasCombat; }
  void CombatFlag() override {
    uint32_t f;
    std::memcpy(&f, g_combat[1] + 0x744, 4);
    f |= 0x4000;
    std::memcpy(g_combat[1] + 0x744, &f, 4);
  }
  uint8_t GraphHas(uint32_t cls) override {
    Log(4), Log(cls);
    return g_graphHas;
  }
  uint32_t IdleAnim(int32_t mode) override {
    Log(5), Log(uint32_t(mode));
    return g_idleAnim;
  }
  void IdleTimes(float* a, float* b, float* c, float* d) override {
    Log(6), Log((a ? 1 : 0) | (b ? 2 : 0) | (c ? 4 : 0) | (d ? 8 : 0));
    if (a) *a = g_times[0];
    if (b) *b = g_times[1];
    if (c) *c = g_times[2];
    if (d) *d = g_times[3];
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_alerted_idle_oracle"};
  Rng r;
  const auto& e = o.exe;
  e.patch_jump(0x1360230, (const void*)&s_reset);
  e.patch_jump(0x1360320, (const void*)&s_enter);
  e.patch_jump(0x1360fb0, (const void*)&s_idleAnim);
  e.patch_jump(0x13618f0, (const void*)&s_times);
  e.patch_jump(0x28ce990, (const void*)&s_setVar);
  e.patch_jump(0x28cd810, (const void*)&s_graphHas);
  const auto oReset = o.fn<MSABI void (*)(void*)>(0x1358ab0);
  const auto oEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1358af0);
  const auto oAnim = o.fn<MSABI uint32_t (*)(void*, int32_t)>(0x1358b60);
  const auto oTimes = o.fn<MSABI void (*)(void*, float*, float*, float*, float*)>(0x1358be0);
  PortEnv env;
  int counts[4] = {}, flagged = 0, own = 0, raised = 0;
  for (int i = 0; i < n; i++) {
    for (uint8_t& b : g_proc[0]) b = uint8_t(r.next());
    for (uint8_t& b : g_combat[0]) b = uint8_t(r.next());
    g_hasCombat = r.next() % 4 != 0;
    void* cache = g_cache;
    std::memcpy(g_proc[0] + 0xf0, &cache, 8);
    void* graph = g_graph;
    std::memcpy(g_cache + 0x50, &graph, 8);
    void* combat = g_hasCombat ? g_combat[0] : nullptr;
    std::memcpy(g_cache + 0xd0, &combat, 8);
    g_proc[0][0x169] = r.next() % 3 == 0 ? 0 : uint8_t(r.next());
    if (r.next() % 2) {
      const uint32_t cached = r.next() % 2 ? 0xecb475a5u : uint32_t(r.next());
      std::memcpy(g_proc[0] + 0x170, &cached, 4);
    }
    g_graphHas = r.next() % 3 == 0 ? 0 : uint8_t(r.next());
    g_idleAnim = uint32_t(r.next());
    for (float& t : g_times) t = r.number();
    std::memcpy(g_proc[1], g_proc[0], sizeof g_proc[0]);
    std::memcpy(g_combat[1], g_combat[0], sizeof g_combat[0]);
    g_log[0].clear(), g_log[1].clear();
    AlertedIdleProc& p = *reinterpret_cast<AlertedIdleProc*>(g_proc[1]);
    const int which = int(r.next() % 4);
    counts[which]++;
    uint32_t got = 0, want = 0;
    float out[2][4];
    for (auto& side : out)
      for (float& v : side) v = -77.0f;
    const unsigned mask = unsigned(r.next() % 16);
    if (which == 0) {
      g_side = 0, oReset(g_proc[0]);
      g_side = 1, AlertedIdleReset(p.idle, &p.checkedAnim, &p.present, env);
    } else if (which == 1) {
      g_side = 0, oEnter(g_proc[0], &g_data);
      g_side = 1, AlertedIdleOnEnter(p.idle, g_data, env);
      uint32_t before, after;
      std::memcpy(&before, g_combat[0] + 0x744, 4), std::memcpy(&after, g_combat[1] + 0x744, 4);
      flagged += g_hasCombat && g_proc[1][0x169] != 0;
      (void)before, (void)after;
    } else if (which == 2) {
      const int32_t mode = r.next() % 3 == 0 ? int32_t(r.next()) : int32_t(r.next() % 7) - 1;
      g_side = 0, want = oAnim(g_proc[0], mode);
      g_side = 1, got = AlertedIdleAnim(&p.checkedAnim, &p.present, mode, env);
      own += got == 0xecb475a5u;
    } else {
      float* a[2][4];
      for (int s = 0; s < 2; s++)
        for (int j = 0; j < 4; j++) a[s][j] = (mask >> j) & 1 ? &out[s][j] : nullptr;
      g_side = 0, oTimes(g_proc[0], a[0][0], a[0][1], a[0][2], a[0][3]);
      g_side = 1, AlertedIdleTimes(a[1][0], a[1][1], a[1][2], a[1][3], env);
      raised += (a[1][0] && out[1][0] == 5.0f) || (a[1][1] && out[1][1] == 8.0f);
    }
    k.eq_bytes({g_proc[1], sizeof g_proc[1]}, {g_proc[0], sizeof g_proc[0]}, "the processor image", uint64_t(i));
    k.eq_bytes({g_combat[1], sizeof g_combat[1]}, {g_combat[0], sizeof g_combat[0]}, "the combat component", uint64_t(i));
    k.eq_u32(uint32_t(g_log[0] == g_log[1]), 1, "the calls in order", uint64_t(i));
    k.eq_u32(got, want, "the class", uint64_t(i));
    k.eq_bytes({reinterpret_cast<uint8_t*>(out[1]), sizeof out[1]}, {reinterpret_cast<uint8_t*>(out[0]), sizeof out[0]}, "the times", uint64_t(i));
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d vf10, %d vf11 (%d set the combat flag), %d vf25 (%d the idle class of its own check), %d vf29 (%d raised a time)\n", n, counts[0], counts[1], flagged,
               counts[2], own, counts[3], raised);
  return k.report();
}
