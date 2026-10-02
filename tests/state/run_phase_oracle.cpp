// Oracle test of the Run phase helpers (port/state/run.cpp): SetPhase 0x3676910, RunStopEnded vf 0x190 0x13062d0,
// RunGaitSwitch 0x1308390, RunWalkRunSwitch vf 0x160 0x1305850, RunStopClip 0x1308250, RunTurnStart 0x13084c0,
// RunStart vf 0x170 0x1305c20, RunPhaseStep vf 0x110 0x1304ca0, from Spider-Man2.exe. The clocks (0x34588b0, globals 0xc10e6f8 / 0xc10e6e0, 0x28a8970 +
// 0x28a5340), graph queries (0x28cb900, 0x28cb8c0, 0x28cc750, 0x28cc260 + 0x30bcfd0, Handle_Get), State_TimeInState, HasCombat 0x115c720, the phase timer age 0x3676890,
// the actor transform 0x3967b0, 0x32580f0, the clip lookup (0x28ce180, 0x28b6720, 0x28d7b40, 0x28cc150) and clip
// variables (0x28f3b50, 0x28dafe0) are stubs; the enum table [0x9e9ba70] +0x20 and the
// crowd mode 0xb2488a4 are generated.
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

enum Ev : uint8_t { eClock = 1, eEnd1, eEnd2, eGtime, eTis, eAvail, eResolve, eReady, eRelease, eXf, eGait,
                    eHandle, eVar, eVarValue, eEnum, eCombat, eAge };

struct Ctx {
  std::vector<uint8_t> log;
  float clockA = 0, gtime = 0, tis = 0, age = 0;
  double clockB = 0, clockC = 0, clockD = 0;
  bool entity = false, end1 = false, end2 = false, avail = false, inst = false;
  int32_t ready = 0, gaitIdx = 0, mode = 0;
  bool combat = false;
  uint32_t clipId = 0, gaitVar = 0;
  Mat4 xf{};
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
} c;

alignas(16) uint8_t g_actor[0x40], g_cache[0x300], g_graph[0x100], g_avoid[0x200], g_entity[0x40], g_inst[0x400],
    g_instVars[0x40], g_enumMgr[0x40], g_mover[0x700], g_combat[0x40];
uint32_t g_enumTbl[32];
uint64_t g_base = 0;
uint8_t* g_driver = nullptr;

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
MSABI bool s_avail(void* a, uint32_t hash, uint8_t one) {
  if (a != g_actor || one != 1) std::abort();
  return c.add(eAvail, hash), c.avail;
}
MSABI uint32_t* s_resolve(void* g, uint32_t* out, uint32_t hash, uint32_t z) {
  if (g != g_graph || z != 0) std::abort();
  c.add(eResolve, hash);
  return *out = 0x77, out;
}
MSABI void* s_lookup(void* cls, uint32_t h) {
  if (uint64_t(cls) != g_base + 0xba9da60) std::abort();
  if (h == 0x66) return g_inst;
  if (h != 0x77) std::abort();
  return c.inst ? (void*)g_inst : nullptr;
}
MSABI uint32_t* s_handle(void* p, uint32_t* out) {
  if (p != g_graph + 0x70) std::abort();
  c.add(eHandle);
  return *out = 0x66, out;
}
MSABI int32_t s_ready(void* inst, uint32_t z) {
  if (inst != g_inst || z != 0) std::abort();
  return c.add(eReady), c.ready;
}
MSABI void s_release(void* g, uint32_t h) {
  if (g != g_graph || h != 0x77) std::abort();
  c.add(eRelease);
}
MSABI float s_age(void* timer) {
  if (timer != g_driver + 0x144) std::abort();
  return c.add(eAge), c.age;
}
MSABI bool s_combat(void* o) {
  if (o != g_combat) std::abort();
  return c.add(eCombat), c.combat;
}
MSABI Mat4* s_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  return c.add(eXf), *out = c.xf, out;
}
MSABI uint32_t s_graphVar(void* g, uint32_t hash) {
  if (g != g_graph || hash != 0x6341694) std::abort();
  return c.gaitVar;
}
MSABI int32_t s_gaitIdx(void* m, uint32_t v) {
  if (m != g_enumMgr || v != c.gaitVar) std::abort();
  return c.add(eGait), c.gaitIdx;
}
bool InstVars(void* b) {
  void* p;
  std::memcpy(&p, g_inst + 0x50, 8);
  const bool direct = !(g_inst[7] & 2) && !g_inst[0x36c];
  return b == (direct ? p : (void*)(g_inst + 0x58));
}
MSABI void s_var(void* b, uint32_t var, uint32_t v) {
  if (!InstVars(b)) std::abort();
  c.add(eVar, var), c.add(eVarValue, v);
}
MSABI void s_enum(void* inst, int32_t v, uint32_t var) {
  if (inst != g_inst) std::abort();
  c.add(eEnum, var), c.add(eVarValue, uint32_t(v));
}

struct Env : RunPhaseEnv {
  RunDriver& d;
  explicit Env(RunDriver& drv) : d(drv) {}
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { return c.add(eTis), c.tis; }
  float TimeInPhase() override { std::abort(); }
  Mat4 ActorXform() override { return c.add(eXf), c.xf; }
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
  bool GraphNearEnd() override { return c.add(eEnd1), c.end1; }
  bool LayerLooping() override { return c.add(eEnd2), c.end2; }
  bool GraphRunning() override { return (g_graph[0xa0] & 1) && !(g_graph[0xa8] & 1); }
  bool AvoidHoldsGait() override { return g_avoid[0x174] & 2; }
  bool HasCombat() override { return c.add(eCombat), c.combat; }
  float PhaseTimerAge() override { return c.add(eAge), c.age; }
  int32_t CrowdMode() override { return c.mode; }
  void ClearMoverFacingSpeed() override { std::memset(g_mover + 0x69c, 0, 4); }
  bool ClipAvailable(uint32_t hash) override { return c.add(eAvail, hash), c.avail; }
  int32_t GaitIndex() override { return c.add(eGait), c.gaitIdx; }
  int32_t CurrentClipId() override { return c.add(eHandle), int32_t(c.clipId); }
  bool ClipAcquire(uint32_t hash) override { return c.add(eResolve, hash), c.inst; }
  void ClipVar(uint32_t var, int32_t index) override { c.add(eVar, var), c.add(eVarValue, g_enumTbl[index]); }
  void ClipEnum(uint32_t var, int32_t value) override { c.add(eEnum, var), c.add(eVarValue, uint32_t(value)); }
  bool ClipReady() override { return c.add(eReady), c.ready != 0; }
  void ClipRelease() override { c.add(eRelease); }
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
  o.exe.patch_jump(0x3967b0, (const void*)&s_xform);
  o.exe.patch_jump(0x28cc260, (const void*)&s_graphVar);
  o.exe.patch_jump(0x30bcfd0, (const void*)&s_gaitIdx);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28f3b50, (const void*)&s_var);
  o.exe.patch_jump(0x28dafe0, (const void*)&s_enum);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.patch_jump(0x3676890, (const void*)&s_age);
  o.exe.ref<void*>(0x9e9ba70) = g_enumMgr;
  int32_t& crowdMode = o.exe.ref<int32_t>(0xb2488a4);
  double& clockB = o.exe.ref<double>(0xc10e6f8);
  double& clockC = o.exe.ref<double>(0xc10e6e0);
  auto o_set = o.fn<MSABI void (*)(void*, uint8_t)>(0x3676910);
  auto o_ended = o.fn<MSABI bool (*)(void*)>(0x13062d0);
  auto o_gait = o.fn<MSABI bool (*)(void*)>(0x1308390);
  auto o_walkRun = o.fn<MSABI bool (*)(void*)>(0x1305850);
  auto o_stop = o.fn<MSABI void (*)(void*)>(0x1308250);
  auto o_turn = o.fn<MSABI bool (*)(void*)>(0x13084c0);
  auto o_start = o.fn<MSABI void (*)(void*)>(0x1305c20);
  auto o_step = o.fn<MSABI void (*)(void*)>(0x1304ca0);

  static void* drvVt[0x60];
  for (auto& p : drvVt) p = (void*)&std::abort;
  drvVt[0x158 / 8] = (void*)(o.exe.base + 0x12502a0);
  drvVt[0x160 / 8] = (void*)(o.exe.base + 0x1305850);
  drvVt[0x170 / 8] = (void*)(o.exe.base + 0x1305c20);
  drvVt[0x190 / 8] = (void*)(o.exe.base + 0x13062d0);
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_cache, 0x50, g_graph);
  put(g_cache, 0x2c0, g_avoid);
  put(g_cache, 0xd8, g_combat);
  put(g_cache, 0xf8, g_mover);
  put(g_enumMgr, 0x20, g_enumTbl);
  put(g_inst, 0x50, g_instVars);
  for (auto& v : g_enumTbl) v = uint32_t(r.next());
  int counts[8]{}, trues = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0, drvVt);
    put(db, 0x10, g_actor);
    put(db, 0x128, g_cache);
    d.phase = uint8_t(r.next() % 11);
    d.phaseFlags = uint8_t(r.next());
    d.f190 = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
    d.prevF190 = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
    d.gait = r.chance(90) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next() % std::size(g_enumTbl));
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
    c.gaitIdx = int32_t(r.next()), c.gaitVar = uint32_t(r.next()), c.clipId = uint32_t(r.next());
    std::memcpy(g_inst, &c.clipId, 4);
    g_inst[7] = uint8_t(r.next()), g_inst[0x36c] = r.chance(70) ? 0 : uint8_t(r.next());
    for (int row = 0; row < 4; ++row)
      c.xf.r[row] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    const bool diagonal = r.chance(20);
    if (diagonal) c.xf.r[0] = {1, 0, 0, 0}, c.xf.r[1] = {0, 1, 0, 0}, c.xf.r[2] = {0, 0, 1, 0};
    const auto vec = [&] {
      if (diagonal) {
        float a = r.uni(0.1f, 1.2f), b = a;
        for (int u = int(r.next() % 7) - 3; u; u += u > 0 ? -1 : 1) b = std::nextafter(b, u > 0 ? 2.0f : 0.0f);
        return Vec3{r.chance(50) ? a : -a, 0.0f, r.chance(50) ? b : -b};
      }
      if (r.chance(3)) return Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
      if (r.chance(15)) {
        const float a = r.uni(-3.2f, 3.2f), e = r.uni(-0.5f, 0.5f), m = std::sqrt(r.chance(50) ? 0.8f : 1.2f);
        Vec3 v{std::sin(a) * std::cos(e) * m, std::sin(e) * m, std::cos(a) * std::cos(e) * m};
        for (int u = int(r.next() % 5) - 2; u; u += u > 0 ? -1 : 1) v.x = std::nextafter(v.x, u > 0 ? 2.0f : -2.0f);
        return v;
      }
      if (r.chance(15)) return Vec3{c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z};
      if (r.chance(15)) return Vec3{-c.xf.r[2].x, val(r, -0.1f, 0.1f), -c.xf.r[2].z};
      const float a = r.uni(-3.2f, 3.2f), m = r.chance(30) ? val(r, 0.7f, 1.3f) : 1.0f;
      return Vec3{std::sin(a) * m, r.chance(50) ? 0.0f : val(r, -0.3f, 0.3f), std::cos(a) * m};
    };
    d.dir = vec();
    d.reverseDir = vec();
    d.f34c = uint8_t(r.next()), d.f34d = uint8_t(r.next());
    d.f243 = r.chance(50) ? 0 : uint8_t(r.next());
    d.sprint = r.chance(50) ? 0 : uint8_t(r.next());
    d.startClip = uint32_t(r.next()), d.turnClip = uint32_t(r.next());
    d.f1e8 = r.chance(30) ? 0 : int32_t(r.next());
    d.reverseTime = r.chance(10) ? 0.1f : r.chance(40) ? 0.0f : val(r, 0, 0.3f);
    d.startRootEnd = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.startTurnEnd = r.chance(30) ? -1.0f : val(r, -0.2f, 1.5f);
    d.f20c = r.chance(30) ? -1.0f : r.chance(10) ? 0.0f : val(r, -0.2f, 1.5f);
    d.startGaitIndex = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
    d.f17c = r.chance(50) ? 0 : uint8_t(r.next()), d.prevF17c = r.chance(50) ? 0 : uint8_t(r.next());
    g_graph[0xa0] = uint8_t(r.next()), g_graph[0xa8] = uint8_t(r.next());
    c.combat = r.chance(50), c.mode = r.chance(70) ? int32_t(r.next() % 4) : int32_t(r.next());
    crowdMode = c.mode;
    c.age = r.chance(10) ? 3.0f : r.chance(10) ? 2.0f : val(r, 0, 6);
    const float times[] = {d.phaseEventTime, d.phase5Hold, d.startRootEnd, d.startTurnEnd, d.f20c};
    if (r.chance(30)) c.gtime = times[r.next() % std::size(times)];
    for (float* f : {&d.phaseEventTime, &d.phase5Hold, &d.startRootEnd, &d.startTurnEnd, &d.f20c})
      if (r.chance(5)) *f = r.chance(50) ? 0.0f : -0.0f;

    const int fn = int(r.next() % 8);
    const uint8_t phase = r.chance(50) ? d.phase : uint8_t(r.next() % 10);
    alignas(16) RunDriver e = d;
    g_driver = reinterpret_cast<uint8_t*>(&e);
    std::memset(g_mover + 0x69c, 0x5a, 4);
    bool exeRes = false, portRes = false;
    c.log.clear();
    switch (fn) {
      case 0: o_set(reinterpret_cast<uint8_t*>(&e) + 0x144, phase); break;
      case 1: exeRes = o_ended(&e); break;
      case 2: exeRes = o_gait(&e); break;
      case 3: exeRes = o_walkRun(&e); break;
      case 4: o_stop(&e); break;
      case 5: exeRes = o_turn(&e); break;
      case 6: o_start(&e); break;
      default:
        o_step(&e);
        c.log.erase(c.log.begin(), c.log.begin() + 5);  // vf110 reads the actor transform first and never uses it
        break;
    }
    const std::vector<uint8_t> exeLog = c.log;
    uint32_t exeMover, portMover;
    std::memcpy(&exeMover, g_mover + 0x69c, 4);
    std::memset(g_mover + 0x69c, 0x5a, 4);

    c.log.clear();
    Env env(d);
    switch (fn) {
      case 0: SetPhase(d, phase, env); break;
      case 1: portRes = RunStopEnded(d, env); break;
      case 2: portRes = RunGaitSwitch(d, env); break;
      case 3: portRes = RunWalkRunSwitch(d, env); break;
      case 4: RunStopClip(d, env); break;
      case 5: portRes = RunTurnStart(d, env); break;
      case 6: RunStart(d, env); break;
      default: RunPhaseStep(d, env); break;
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_u32(portRes, exeRes, "result", i);
    std::memcpy(&portMover, g_mover + 0x69c, 4);
    k.eq_u32(portMover, exeMover, "mover +0x69c", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    ++counts[fn], trues += exeRes;
  }
  std::fprintf(stderr, "set %d, ended %d, gait %d, walk/run %d, stop clip %d, turn %d, start %d, step %d, true %d\n",
               counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], counts[6], counts[7], trues);
  return k.report();
}
