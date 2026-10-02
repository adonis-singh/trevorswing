// Oracle test of the Run phase helpers (port/state/run.cpp): SetPhase 0x3676910, RunStopEnded vf 0x190 0x13062d0,
// RunGaitSwitch 0x1308390, RunWalkRunSwitch vf 0x160 0x1305850, RunStopClip 0x1308250, from Spider-Man2.exe. The
// clocks (0x34588b0, globals 0xc10e6f8 / 0xc10e6e0, 0x28a8970 + 0x28a5340), graph queries (0x28cb900, 0x28cb8c0,
// 0x28cc750), State_TimeInState, 0x32580f0 and the clip lookup (0x28ce180, 0x28b6720, 0x28d7b40, 0x28cc150) are stubs.
// Compares the driver, the result and the stub calls.
// Needs the game files. Usage: state_run_phase_oracle <recordings> <test set> [cases]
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(6) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

enum Ev : uint8_t { eClock = 1, eEnd1, eEnd2, eGtime, eTis, eAvail, eResolve, eReady };

struct Ctx {
  std::vector<uint8_t> log;
  float clockA = 0, gtime = 0, tis = 0;
  double clockB = 0, clockC = 0, clockD = 0;
  bool entity = false, end1 = false, end2 = false, avail = false, inst = false;
  int32_t ready = 0;
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
} c;

alignas(16) uint8_t g_actor[0x40], g_cache[0x300], g_graph[0x100], g_avoid[0x200], g_entity[0x40], g_inst[0x40];
uint64_t g_base = 0;

MSABI float s_clockA(void*) { return c.add(eClock), c.clockA; }
MSABI void* s_entity(void*) { return c.add(eClock), c.entity ? (void*)g_entity : nullptr; }
MSABI double s_clockD(void* e) {
  if (e != g_entity) std::abort();
  return c.clockD;
}
MSABI bool s_end1(void* g, float t, uint32_t z) {
  if (g != g_graph || t != 0.05f || z != 0) std::abort();
  return c.add(eEnd1), c.end1;
}
MSABI bool s_end2(void* g, uint32_t z) {
  if (g != g_graph || z != 0) std::abort();
  return c.add(eEnd2), c.end2;
}
MSABI float s_gtime(void* g, uint32_t z) {
  if (g != g_graph || z != 0) std::abort();
  return c.add(eGtime), c.gtime;
}
MSABI float s_tis(void*) { return c.add(eTis), c.tis; }
MSABI bool s_avail(void* a, uint32_t hash, uint32_t one) {
  if (a != g_actor || one != 1) std::abort();
  return c.add(eAvail, hash), c.avail;
}
MSABI uint32_t* s_resolve(void* g, uint32_t* out, uint32_t hash, uint32_t z) {
  if (g != g_graph || z != 0) std::abort();
  c.add(eResolve, hash);
  return *out = 0x77, out;
}
MSABI void* s_lookup(void* cls, uint32_t h) {
  if (uint64_t(cls) != g_base + 0xba9da60 || h != 0x77) std::abort();
  return c.inst ? (void*)g_inst : nullptr;
}
MSABI int32_t s_ready(void* inst, uint32_t z) {
  if (inst != g_inst || z != 0) std::abort();
  return c.add(eReady), c.ready;
}
MSABI void s_release(void* g, uint32_t h) {
  if (g != g_graph || h != 0x77) std::abort();
}

struct Env : RunPhaseEnv {
  RunDriver& d;
  explicit Env(RunDriver& drv) : d(drv) {}
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { return c.add(eTis), c.tis; }
  float TimeInPhase() override { std::abort(); }
  Mat4 ActorXform() override { std::abort(); }
  float PhaseClock() override {
    if (d.phaseFlags & 2) return c.add(eClock), c.clockA;
    if (d.phaseFlags & 4) return float(c.clockB);
    if (d.phaseFlags & 8) {
      c.add(eClock);
      if (c.entity) return float(c.clockD);
    }
    return float(c.clockC);
  }
  float GraphTime() override { return c.add(eGtime), c.gtime; }
  bool GraphEnding() override {
    c.add(eEnd1);
    if (!c.end1) return false;
    c.add(eEnd2);
    return !c.end2;
  }
  bool ClipAvailable(uint32_t hash) override { return c.add(eAvail, hash), c.avail; }
  bool ClipReady(uint32_t hash) override {
    c.add(eResolve, hash);
    if (!c.inst) return false;
    c.add(eReady);
    return c.ready != 0;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_phase_oracle"};
  Rng r(1);
  g_base = o.exe.base;

  o.exe.patch_jump(0x34588b0, (const void*)&s_clockA);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x28a5340, (const void*)&s_clockD);
  o.exe.patch_jump(0x28cb900, (const void*)&s_end1);
  o.exe.patch_jump(0x28cb8c0, (const void*)&s_end2);
  o.exe.patch_jump(0x28cc750, (const void*)&s_gtime);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x32580f0, (const void*)&s_avail);
  o.exe.patch_jump(0x28ce180, (const void*)&s_resolve);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28d7b40, (const void*)&s_ready);
  o.exe.patch_jump(0x28cc150, (const void*)&s_release);
  double& clockB = o.exe.ref<double>(0xc10e6f8);
  double& clockC = o.exe.ref<double>(0xc10e6e0);
  auto o_set = o.fn<MSABI void (*)(void*, uint8_t)>(0x3676910);
  auto o_ended = o.fn<MSABI bool (*)(void*)>(0x13062d0);
  auto o_gait = o.fn<MSABI bool (*)(void*)>(0x1308390);
  auto o_walkRun = o.fn<MSABI bool (*)(void*)>(0x1305850);
  auto o_stop = o.fn<MSABI void (*)(void*)>(0x1308250);

  static void* drvVt[0x60];
  for (auto& p : drvVt) p = (void*)&std::abort;
  drvVt[0x158 / 8] = (void*)(o.exe.base + 0x12502a0);
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_cache, 0x50, g_graph);
  put(g_cache, 0x2c0, g_avoid);
  int counts[5]{}, trues = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0, drvVt);
    put(db, 0x10, g_actor);
    put(db, 0x128, g_cache);
    d.phase = uint8_t(r.next() % 10);
    d.phaseFlags = uint8_t(r.next());
    d.f190 = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
    d.prevF190 = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
    d.gait = r.chance(90) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next());
    d.prevGait = r.chance(90) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next());
    d.phaseEventTime = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.phase5Hold = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.f214 = r.chance(40) ? 0.0f : val(r, -0.2f, 1.5f);
    d.slowStop = r.chance(50) ? 0 : uint8_t(r.next());
    const uint32_t avoidFlags = r.chance(70) ? uint32_t(r.next() & ~2u) : uint32_t(r.next());
    std::memcpy(g_avoid + 0x174, &avoidFlags, 4);

    c.clockA = val(r, 0, 100), c.clockB = double(val(r, 0, 100)) + 1e-9 * double(r.next() % 1000);
    c.clockC = double(val(r, 0, 100)) + 1e-9 * double(r.next() % 1000), c.clockD = double(val(r, 0, 100)) * 1.0000001;
    clockB = c.clockB, clockC = c.clockC;
    c.entity = r.chance(60), c.end1 = r.chance(40), c.end2 = r.chance(40);
    c.gtime = r.chance(10) ? d.phaseEventTime : r.chance(10) ? d.phase5Hold : val(r, -0.2f, 1.5f);
    c.tis = r.chance(10) ? d.f214 : val(r, -0.2f, 1.5f);
    c.avail = r.chance(60), c.inst = r.chance(70);
    c.ready = r.chance(40) ? 0 : int32_t(r.next());

    const int fn = int(r.next() % 5);
    const uint8_t phase = r.chance(50) ? d.phase : uint8_t(r.next() % 10);
    alignas(16) RunDriver e = d;
    bool exeRes = false, portRes = false;
    c.log.clear();
    switch (fn) {
      case 0: o_set(reinterpret_cast<uint8_t*>(&e) + 0x144, phase); break;
      case 1: exeRes = o_ended(&e); break;
      case 2: exeRes = o_gait(&e); break;
      case 3: exeRes = o_walkRun(&e); break;
      default: o_stop(&e); break;
    }
    const std::vector<uint8_t> exeLog = c.log;

    c.log.clear();
    Env env(d);
    switch (fn) {
      case 0: SetPhase(d, phase, env); break;
      case 1: portRes = RunStopEnded(d, env); break;
      case 2: portRes = RunGaitSwitch(d, env); break;
      case 3: portRes = RunWalkRunSwitch(d, (avoidFlags >> 1 & 1) != 0, env); break;
      default: RunStopClip(d, env); break;
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_u32(portRes, exeRes, "result", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    ++counts[fn], trues += exeRes;
  }
  std::fprintf(stderr, "set %d, ended %d, gait %d, walk/run %d, stop clip %d, true %d\n", counts[0], counts[1],
               counts[2], counts[3], counts[4], trues);
  return k.report();
}
