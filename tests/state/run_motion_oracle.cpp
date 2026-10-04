// Oracle test of HeroStateRunLocal vf22 0x13030c0, the frame's motion (port/state/run.cpp RunMotion), from
// Spider-Man2.exe, with the graph time 0x28cc750, Handle_Get 0x28d2480, EntityRegistry_Lookup 0x28b6720, the speed and
// steering config getters (0x107ddd0, 0x107c810, 0x107cfb0, 0x107ccb0, 0x107c820, 0x107cfe0, 0x107ccc0),
// State_TimeInState 0x3673d70, the actor matrix 0x3967b0 and the mover's velocity (vf+0x80) patched to stubs, on random
// drivers (phase, flags, start/stop directions, root motion record, gait, turn mode and timers), graph root records,
// configs, speeds and dt. Compares the motion, the driver, the call counts and the configs used.
// Needs the game files. Usage: state_run_motion_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/state_run.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.001f, 0.05f, 1e-8f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(5) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

Vec3 vec(Rng& r, float l) {
  if (r.chance(5)) return {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  if (r.chance(5)) return {0, 0, 0};
  return {r.uni(-l, l), r.uni(-l, l), r.uni(-l, l)};
}

enum { kWalk, kRun, kSprint, kSteerRun, kSteerWalk, kSteerSprint, kCfgs };

struct Ctx {
  const void* graph = nullptr;
  const void* cfgRoot = nullptr;
  const void* mover = nullptr;
  const void* drv = nullptr;
  const void* actor = nullptr;
  float time[2]{}, tis = 0;
  Vec3 vel{};
  Mat4 m{};
  alignas(16) uint8_t cfg[kCfgs][0x40]{};
  int times = 0, vels = 0, tiss = 0, handles = 0, lookups = 0, roots = 0, speedCfg = -1, speedCalls = 0, steerCfg = -1;
  std::vector<uint8_t> calls;
} c;

MSABI float s_time(const void* graph, uint32_t idx) {
  if (graph != c.graph || idx != 0 || c.times > 1) std::abort();
  c.calls.push_back(3);
  return c.time[c.times++];
}
MSABI uint32_t* s_handle(const void* h, uint32_t* out, uint64_t z) {
  if (h != static_cast<const uint8_t*>(c.graph) + 0x70 || z != 0) std::abort();
  c.handles++;
  c.calls.push_back(1);
  *out = 0x1234;
  return out;
}
MSABI void* s_lookup(const void*, uint32_t id) {
  if (id != 0x1234) std::abort();
  c.lookups++;
  c.calls.push_back(2);
  return nullptr;
}
MSABI const void* s_root(const void* src) {
  if (src != c.cfgRoot) std::abort();
  c.roots++;
  return nullptr;
}
template <int K>
MSABI const void* s_cfg(const void* src) {
  if (src != c.cfgRoot) std::abort();
  if (K <= kSprint) c.speedCfg = K, c.speedCalls++;
  else c.steerCfg = K;
  return c.cfg[K];
}
MSABI float s_tis(const void* drv) {
  if (drv != c.drv) std::abort();
  c.tiss++;
  return c.tis;
}
MSABI Mat4* s_xform(const void* actor, Mat4* out) {
  if (actor != c.actor) std::abort();
  *out = c.m;
  return out;
}
MSABI Vec3* s_vel(const void* mover, Vec3* out, uint8_t exclude) {
  if (mover != c.mover || exclude != 1) std::abort();
  c.vels++;
  c.calls.push_back(4);
  *out = c.vel;
  return out;
}

struct Env : RunMotionEnv {
  int times = 0, vels = 0, tiss = 0, lookups = 0, speedCfg = -1, speedCalls = 0, steerCfg = -1;
  std::vector<uint8_t> calls;
  void MotionClipLookup() override { ++lookups;calls.push_back(1);calls.push_back(2); }
  float GraphTime() override { calls.push_back(3);return c.time[times++]; }
  Vec3 MoverVelocity() override { calls.push_back(4);return vels++, c.vel; }
  float TimeInState() override { return tiss++, c.tis; }
  float TimeInPhase() override { std::abort(); }
  float PhaseTimerAge() override { std::abort(); }
  const RunSpeedCfg& SpeedCfg(int32_t gait) override {
    speedCalls++;
    speedCfg = gait == kGaitWalk ? kWalk : gait == kGaitSprint ? kSprint : kRun;
    return *reinterpret_cast<const RunSpeedCfg*>(c.cfg[speedCfg]);
  }
  const RunSteerCfg& SteerCfg(int32_t gait, bool sprint) override {
    steerCfg = sprint ? kSteerSprint : gait == kGaitWalk ? kSteerWalk : kSteerRun;
    return *reinterpret_cast<const RunSteerCfg*>(c.cfg[steerCfg]);
  }
  Mat4 ActorXform() override { return c.m; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_motion_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x28cc750, (const void*)&s_time);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x107ddd0, (const void*)&s_root);
  o.exe.patch_jump(0x107cfb0, (const void*)&s_cfg<kWalk>);
  o.exe.patch_jump(0x107c810, (const void*)&s_cfg<kRun>);
  o.exe.patch_jump(0x107ccb0, (const void*)&s_cfg<kSprint>);
  o.exe.patch_jump(0x107c820, (const void*)&s_cfg<kSteerRun>);
  o.exe.patch_jump(0x107cfe0, (const void*)&s_cfg<kSteerWalk>);
  o.exe.patch_jump(0x107ccc0, (const void*)&s_cfg<kSteerSprint>);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x3967b0, (const void*)&s_xform);
  auto o_motion =
      o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float, const void*, float, float, float)>(0x13030c0);
  static const uint8_t phases[] = {0, 1, 2, 3, 5, 6, 9};
  static const int32_t gaits[] = {kGaitWalk, kGaitRun, kGaitSprint, -1, 0};

  alignas(16) static uint8_t graph[0x700], actorComp[0x10], cache[0x100], mover[0x780], cfgRoot[0x10];
  alignas(16) static float xf[0x20];
  static void* moverVt[0x20];
  moverVt[0x80 / 8] = (void*)&s_vel;
  c.graph = graph, c.actor = actorComp, c.mover = mover, c.cfgRoot = cfgRoot;
  int paths[5] = {};
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    for (auto& b : graph) b = uint8_t(r.next());
    for (auto& cf : c.cfg)
      for (int j = 0; j < 0x40; j += 4) {
        const float f = j == 0x30 ? val(r, 0, 3) : j == 0x28 ? val(r, -0.2f, 0.5f) : val(r, 0, 12);
        std::memcpy(cf + j, &f, 4);
      }
    for (float& f : xf) f = val(r, -2, 2);
    xf[0x1e] = r.chance(80) ? 1.0f : val(r, -1, 3);
    const bool hasXf = r.chance(90);
    void* xfp = hasXf ? (void*)xf : nullptr;
    std::memcpy(actorComp, &xfp, 8);
    void* vt = moverVt;
    std::memcpy(mover, &vt, 8);
    const int8_t moverMode = r.chance(70) ? int8_t(r.next() % 3) : int8_t(r.next());
    mover[0x45c] = uint8_t(moverMode);

    d.phase = r.chance(95) ? phases[r.next() % 7] : uint8_t(r.next());
    d.flags150 = r.chance(70) ? uint32_t(r.next() & 7) : uint32_t(r.next());
    d.f34c = r.chance(70) ? uint8_t(r.next() & 9) : uint8_t(r.next());
    d.f34d = r.chance(70) ? uint8_t(r.next() & 0xa) : uint8_t(r.next());
    d.f21a = r.chance(60) ? 0 : uint8_t(r.next());
    d.startRootEnd = val(r, -0.5f, 1.5f);
    d.startTurnEnd = val(r, -0.5f, 1.5f);
    d.startDir = vec(r, 1);
    d.stopDir = vec(r, 1);
    d.gait = r.chance(95) ? gaits[r.next() % 5] : int32_t(r.next());
    d.wallTime = r.chance(60) ? 0.0f : val(r, -0.1f, 1);
    d.turnMode = r.chance(95) ? int32_t(r.next() % 4) : int32_t(r.next());
    d.turnTime = r.chance(50) ? 0.0f : val(r, -0.01f, 0.01f);
    d.sprint = r.chance(60) ? 0 : uint8_t(r.next());
    d.platformTime = val(r, 0, 2);
    const Vec3 prev = vec(r, 50);
    Vec3 now = prev;
    const Vec3 dp = vec(r, 0.2f);
    now = {now.x + dp.x, now.y + dp.y, now.z + dp.z};
    std::memcpy(d.rootRec + 0x14, &prev, 12);
    std::memcpy(graph + 0x5c4, &now, 12);
    const float side = val(r, -0.1f, 0.1f);
    std::memcpy(graph + 0x54c, &side, 4);

    const void* gp = graph;
    const void* mp = mover;
    const void* rp = cfgRoot;
    std::memcpy(cache + 0x50, &gp, 8);
    std::memcpy(cache + 0x80, &rp, 8);
    std::memcpy(cache + 0xf8, &mp, 8);
    const void* cp = cache;
    const void* ap = actorComp;
    std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x128, &cp, 8);
    std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x10, &ap, 8);

    const Vec3 dir = vec(r, 1);
    const float speed = val(r, 0, 9), target = val(r, 0, 9), dt = r.chance(80) ? 1.0f / 60 : val(r, 0, 0.1f);
    c.time[0] = val(r, -0.5f, 1.5f), c.time[1] = val(r, -0.5f, 1.5f);
    c.tis = val(r, -0.2f, 1);
    c.vel = vec(r, 8);
    for (int j = 0; j < 4; ++j) c.m.r[j] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    c.times = c.vels = c.tiss = c.handles = c.lookups = c.roots = c.speedCalls = 0;
    c.calls.clear();
    c.speedCfg = c.steerCfg = -1;

    alignas(16) RunDriver e = d;
    c.drv = &e;
    alignas(16) Vec3 want{};
    if (o_motion(&e, &want, &dir, 0.0f, nullptr, speed, target, dt) != &want) std::abort();
    Env env;
    const RunMotionIn in{hasXf ? xf : nullptr, graph + 0x5b0, side};
    const Vec3 got = RunMotion(d, dir, speed, target, dt, *reinterpret_cast<const mover::MoverStandard*>(mover), in, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {reinterpret_cast<const uint8_t*>(&want), 12}, "motion", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_u32(env.times, c.times, "graph time calls", i);
    k.eq_u32(env.vels, c.vels, "mover velocity calls", i);
    k.eq_u32(env.tiss, c.tiss, "TimeInState calls", i);
    k.eq_u32(env.speedCalls, c.speedCalls, "speed config calls", i);
    k.eq_u32(uint32_t(env.speedCfg), uint32_t(c.speedCfg), "speed config", i);
    k.eq_u32(uint32_t(env.steerCfg), uint32_t(c.steerCfg), "steering config", i);
    k.eq_u32(c.handles, c.lookups, "graph entity lookups", i);
    k.eq_u32(env.lookups, c.lookups, "ported graph entity lookups", i);
    k.eq_bytes(env.calls, c.calls, "handle/lookup/time/velocity call order", i);
    paths[c.handles == 0 ? (c.speedCalls ? 0 : 1) : (c.speedCalls ? 2 : c.times ? 3 : 4)]++;
  }
  std::fprintf(stderr, "speed %d, early zero %d, start then speed %d, root motion return %d, velocity/zero %d\n",
               paths[0], paths[1], paths[2], paths[3], paths[4]);
  return k.report();
}
