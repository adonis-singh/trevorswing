// Oracle test of the HeroStateBeamIdle processor OnEnter 0x1208350 and its clip request 0x1209140, and of the
// HeroStateBeamIdleChargeJump processor OnEnter 0x1209de0 and update tail 0x1209e10, and BeamIdle's intro test 0x1209050
// and anim update 0x1208ab0, and the processor OnExit 0x12088c0 (port/state/beam.cpp). The exe runs
// on a fake processor, cache, graph, mover and perch target; each engine call goes to a stub that answers and appends a
// record to a call log, and the port's env appends the same records. Per case: random processor bytes, request,
// answers (layer and requested instances present or not, event times, graph float, combat, the perch target's mode),
// BeamIdle's or ChargeJump's OnEnter, then the intro test and ChargeJump's update on a chosen anim phase, eventA,
// eventEnd, phase-done answer and time in phase, then BeamIdle's anim update 0x1208ab0 on a chosen phase, entry bit,
// flags, fidget timer, dt and answers (combat, graph instances, camera, phase clock, random), then OnExit with the next
// class PointLaunch or not and each cache object present or not; after each step the processor, the logs and the memory the exe writes directly (mover +0x154,
// [cache+0x98] +0x6c, [cache+0x2a8] +0x88) must match. Needs the game files.
//
//   state_beam_enter_oracle [cases]
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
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

enum Id {
  kBase = 1, kProcFlags, kHeroPerch, kLayer, kInstFlag, kInstVar, kPair, kPhase, kF32780, kSetFloat, kEvent, kIk,
  kFbb0a0, kCa20, kCbb0, kVel, kPerchTarget, kReset, kF2f7e0, kSetBool, kGetFloat, kCombat, kDd50, kRequest, kPhaseDone,
  kPhaseTime, kGraphInst, kRate, kPhaseClock, kRandom, kCamBusy, kA8e4d0, kFidget, kBaseExit, kMacroClear, kB440
};
struct Call {
  int id;
  uint64_t a;
  uint32_t b;
  float f;
  bool operator==(const Call& o) const {
    return id == o.id && a == o.a && b == o.b && std::memcmp(&f, &o.f, 4) == 0;
  }
};
std::vector<Call> g_log;
void log(int id, uint64_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }

// The answers of one case.
struct Answers {
  bool layer, req, combat, hasD8, dd50, has278, target, targetComp;
  uint32_t layerClass;
  float events[4];  // layer 0x372bbe14, layer 0x3bff28c9, requested 0x372bbe14, requested 0x3bff28c9
  float graphFloat;
  uint8_t f2f7e0, targetMode;
  Vec3 vel;
  bool phaseDone;
  float phaseTime;
  bool inst8f, instStance, hasCam, camBusy, a8e4d0;
  uint32_t instWord;
  float phaseClock, rnd;
} g_a;

constexpr uint32_t kLayerHandle = 0x1a7e, kReqHandle = 0x2e9;
constexpr uint64_t kLayerInst = 1, kReqInst = 2;  // the port's instance ids
alignas(16) uint8_t g_proc[0x1b8];
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_graph[0x100];
alignas(16) uint8_t g_layerInst[0x410], g_reqInst[0x410];
alignas(16) uint8_t g_mover[0x200];
alignas(16) uint8_t g_c98[0x100], g_c2a8[0x100], g_c278[0x100], g_ca8[0x10], g_c1f0[0x10], g_d0[0x10], g_d8[0x10];
alignas(16) uint8_t g_actorObj[0x10], g_targetEnt[0x100], g_comp[0x90];
alignas(16) ledge::Entry g_ref;
alignas(16) uint8_t g_graphInst[0x10], g_cam[0x10];
void* g_camVt[0x20];
const void* g_a8e4d0Arg;
constexpr uint64_t kGraphInstId = 3;
void* g_moverVt[0x20];
void* g_macroVt[0x20];
const void* g_pointLaunchCls;
const void* g_compCls;
constexpr uint64_t kTargetHandle = 0x7a76e7;

uint64_t instId(const void* inst) {
  if (inst == g_layerInst) return kLayerInst;
  if (inst == g_reqInst) return kReqInst;
  std::abort();
}

MSABI void s_base(const void* proc, const void* req) {
  if (proc != g_proc || !req) std::abort();
  log(kBase);
}
MSABI void s_procFlags(const void* proc, uint32_t flags) {
  if (proc != g_proc) std::abort();
  log(kProcFlags, flags);
}
MSABI const void* s_resolve(const uint64_t* h) {
  if (*h == g_ref.handle) return g_targetEnt + 0x80;  // the perched entity: only passed on to 0xf1be40
  if (*h == kTargetHandle) return g_a.target ? g_targetEnt : nullptr;
  std::abort();
}
MSABI void s_heroPerch(const void* c, const void* ent) {
  if (c != g_ca8 || ent != g_targetEnt + 0x80) std::abort();
  log(kHeroPerch);
}
MSABI uint32_t* s_handle(const void* at, uint32_t* out, uint64_t r8) {
  if (at != g_graph + 0x70 || r8) std::abort();
  *out = kLayerHandle;
  return out;
}
MSABI void* s_lookup(const void*, uint32_t h) {
  if (h == kLayerHandle) {
    log(kLayer, g_a.layer);
    return g_a.layer ? g_layerInst : nullptr;
  }
  if (h == kReqHandle) return g_a.req ? g_reqInst : nullptr;
  std::abort();
}
MSABI void s_instFlag(const void* inst, uint32_t hash, uint8_t on) { log(kInstFlag, instId(inst), hash, on); }
MSABI void s_instVar(const void* inst, uint32_t hash, uint8_t on) { log(kInstVar, instId(inst), hash, on); }
MSABI void s_pair(const void* graph, uint32_t a, uint32_t b) {
  if (graph != g_graph) std::abort();
  log(kPair, a, b);
}
MSABI void s_phase(const void* at, uint8_t id) {
  if (at != g_proc + 0x178) std::abort();
  log(kPhase, id);
  g_proc[0x178] = id;
}
MSABI void s_f32780(const void* actor) {
  if (actor != g_actorObj) std::abort();
  log(kF32780);
}
MSABI void s_setFloat(const void* graph, uint32_t hash, float v) {
  if (graph != g_graph) std::abort();
  log(kSetFloat, 0, hash, v);
}
MSABI float s_event(const void* actor, const void* inst, uint32_t tag) {
  if (actor != g_actorObj || (tag != 0x372bbe14 && tag != 0x3bff28c9)) std::abort();
  const uint64_t id = inst ? instId(inst) : 0;
  log(kEvent, id, tag);
  return g_a.events[(id == kReqInst ? 2 : 0) + (tag == 0x3bff28c9)];
}
MSABI void s_ik(const void* proc) {
  if (proc != g_proc) std::abort();
  log(kIk);
}
MSABI void s_fbb0a0(const void* c, uint32_t hash) {
  if (c != g_c1f0) std::abort();
  log(kFbb0a0, hash);
}
MSABI void s_ca20(const void* o, uint8_t v) {
  if (o != g_d0) std::abort();
  log(kCa20, v);
}
MSABI void s_cbb0(const void* o, uint32_t v) {
  if (o != g_d0) std::abort();
  log(kCbb0, v);
}
MSABI Vec3* s_vel(const void* mover, Vec3* out, uint64_t r8) {
  if (mover != g_mover || r8) std::abort();
  log(kVel);
  *out = g_a.vel;
  return out;
}
MSABI const void* s_compActor(const void* at, const void* cls) {
  if (at != g_targetEnt + 0x80 || cls != g_compCls) std::abort();
  return g_a.targetComp ? g_comp : nullptr;
}
MSABI const void* s_compList(const void* at, const void* cls) {
  if (at != g_targetEnt + 0x58 || cls != g_compCls) std::abort();
  return g_a.targetComp ? g_comp : nullptr;
}
MSABI void s_reset(const void* graph, uint64_t r) {
  if (graph != g_graph || r) std::abort();
  log(kReset);
}
MSABI uint8_t s_f2f7e0(const void* actor) {
  if (actor != g_actorObj) std::abort();
  log(kF2f7e0);
  return g_a.f2f7e0;
}
MSABI void s_setBool(const void* graph, uint32_t hash, uint8_t v) {
  if (graph != g_graph) std::abort();
  log(kSetBool, v, hash);
}
MSABI void s_getFloat(const void* at, float* v, uint32_t hash, uint8_t one) {
  if (at != g_graph + 0x70 || one != 1 || *v != 0.0f) std::abort();
  log(kGetFloat, 0, hash);
  *v = g_a.graphFloat;
}
MSABI bool s_combat(const void* o) {
  if (o != g_d0) std::abort();
  log(kCombat);
  return g_a.combat;
}
MSABI bool s_dd50(const void* o) {
  if (o != g_d8) std::abort();
  log(kDd50);
  return g_a.dd50;
}
MSABI bool s_phaseDone(const void* proc, uint32_t i) {
  if (proc != g_proc || i) std::abort();
  log(kPhaseDone);
  return g_a.phaseDone;
}
MSABI float s_phaseTime(const void* proc, uint32_t i) {
  if (proc != g_proc || i) std::abort();
  log(kPhaseTime);
  return g_a.phaseTime;
}
MSABI void* s_graphInst(const void* graph, uint32_t anim) {
  if (graph != g_graph) std::abort();
  log(kGraphInst, 0, anim);
  const bool on = anim == 0x8fb2406f ? g_a.inst8f : g_a.instStance;
  std::memcpy(g_graphInst + 4, &g_a.instWord, 4);
  return on ? g_graphInst : nullptr;
}
MSABI void s_rate(const void* graph, float rate, uint64_t layer) {
  if (graph != g_graph || layer) std::abort();
  log(kRate, 0, 0, rate);
}
MSABI float s_phaseClock(const void* at) {
  if (at != g_proc + 0x178) std::abort();
  log(kPhaseClock);
  return g_a.phaseClock;
}
MSABI float s_random(float lo, float hi) {
  log(kRandom, 0, uint32_t(hi), lo);
  return g_a.rnd;
}
MSABI bool s_camBusy(const void* cam, uint32_t kind) {
  if (cam != g_cam || kind != 0x2c) std::abort();
  log(kCamBusy);
  return g_a.camBusy;
}
MSABI bool s_a8e4d0(const void* at) {
  if (at != g_a8e4d0Arg) std::abort();
  log(kA8e4d0);
  return g_a.a8e4d0;
}
MSABI void s_fidget(const void* proc, uint32_t anim) {
  if (proc != g_proc) std::abort();
  log(kFidget, 0, anim);
}
MSABI void s_baseExit(const void* proc, const void* next) {
  if (proc != g_proc) std::abort();
  log(kBaseExit, next == g_pointLaunchCls);
}
MSABI void s_macroClear(const void* c, uint32_t bits) {
  if (c != g_ca8) std::abort();
  log(kMacroClear, bits);
}
MSABI void s_b440(const void* o) {
  if (o != g_d0) std::abort();
  log(kB440);
}
MSABI void s_request(const void* graph, uint32_t* h, uint32_t anim, uint64_t r9, float rate, uint64_t a6) {
  if (graph != g_graph || r9 || a6) std::abort();
  log(kRequest, anim, 0, rate);
  *h = kReqHandle;
}

struct PortEnv final : BeamIdleUpdateEnv {
  BeamIdleProc* proc = nullptr;
  uint32_t moverBits = 0, cameraHint = 0;
  bool cameraSet = false, crawlCleared = false;
  void BaseEnter() override { log(kBase); }
  void ProcFlags(uint32_t f) override { log(kProcFlags, f); }
  void HeroPerch() override { log(kHeroPerch); }
  uint64_t LayerInstance() override {
    log(kLayer, g_a.layer);
    return g_a.layer ? kLayerInst : 0;
  }
  uint32_t InstanceClass(uint64_t) override { return g_a.layerClass; }
  void InstanceFlag(uint64_t inst, uint32_t hash, bool on) override { log(kInstFlag, inst, hash, on); }
  void InstanceVar(uint64_t inst, uint32_t hash, bool on) override { log(kInstVar, inst, hash, on); }
  void GraphPair(uint32_t a, uint32_t b) override { log(kPair, a, b); }
  void SetPhase(uint8_t id) override {
    log(kPhase, id);
    proc->phase[0] = id;
  }
  void ActorF32780() override { log(kF32780); }
  void SetGraphFloat(uint32_t hash, float v) override { log(kSetFloat, 0, hash, v); }
  float EventTime(uint64_t inst, uint32_t tag) override {
    log(kEvent, inst, tag);
    return g_a.events[(inst == kReqInst ? 2 : 0) + (tag == 0x3bff28c9)];
  }
  void HandIk() override { log(kIk); }
  void MoverFlags(uint32_t bits) override { moverBits |= bits; }
  void Fbb0a0(uint32_t hash) override { log(kFbb0a0, hash); }
  void Q115ca20(uint8_t v) override { log(kCa20, v); }
  void Q115cbb0(uint32_t v) override { log(kCbb0, v); }
  Vec3 MoverVelocity() override {
    log(kVel);
    return g_a.vel;
  }
  void CameraHint(uint32_t hash) override { cameraHint = hash, cameraSet = true; }
  bool PerchTargetMode(uint8_t* mode) override {
    if (!g_a.has278 || !g_a.target || !g_a.targetComp) return false;
    *mode = g_a.targetMode;
    return true;
  }
  void ClearCrawlFlag() override { crawlCleared = true; }
  void GraphReset() override { log(kReset); }
  uint8_t ActorF2f7e0() override {
    log(kF2f7e0);
    return g_a.f2f7e0;
  }
  void SetGraphBool(uint32_t hash, uint8_t v) override { log(kSetBool, v, hash); }
  float GraphFloat(uint32_t hash) override {
    log(kGetFloat, 0, hash);
    return g_a.graphFloat;
  }
  bool HasCombat() override {
    log(kCombat);
    return g_a.combat;
  }
  bool Q115dd50() override {
    if (!g_a.hasD8) return false;
    log(kDd50);
    return g_a.dd50;
  }
  uint64_t RequestClip(uint32_t anim, float rate) override {
    log(kRequest, anim, 0, rate);
    return g_a.req ? kReqInst : 0;
  }
  bool PhaseDone() override {
    log(kPhaseDone);
    return g_a.phaseDone;
  }
  float TimeInPhase() override {
    log(kPhaseTime);
    return g_a.phaseTime;
  }
  uint64_t GraphInstance(uint32_t anim) override {
    log(kGraphInst, 0, anim);
    return (anim == 0x8fb2406f ? g_a.inst8f : g_a.instStance) ? kGraphInstId : 0;
  }
  uint32_t InstanceWord(uint64_t inst) override {
    if (inst != kGraphInstId) std::abort();
    return g_a.instWord;
  }
  void GraphRequest(uint32_t anim) override { log(kRequest, anim, 0, -1.0f); }
  void SetAnimRate(float rate) override { log(kRate, 0, 0, rate); }
  float PhaseClock() override {
    log(kPhaseClock);
    return g_a.phaseClock;
  }
  float Random(float lo, float hi) override {
    log(kRandom, 0, uint32_t(hi), lo);
    return g_a.rnd;
  }
  bool CameraBusy() override {
    if (!g_a.hasCam) return false;
    log(kCamBusy);
    return g_a.camBusy;
  }
  bool Q0a8e4d0() override {
    log(kA8e4d0);
    return g_a.a8e4d0;
  }
  void Fidget(uint32_t anim) override { log(kFidget, 0, anim); }
};

struct PortExitEnv final : BeamIdleExitEnv {
  bool toPointLaunch = false, has98 = false, hasA8 = false, has2a8 = false, hasD0 = false;
  uint32_t moverCleared = 0, cameraHint = 0;
  bool cameraSet = false, crawlSet = false;
  void BaseExit() override { log(kBaseExit, toPointLaunch); }
  void MoverClear(uint32_t bits) override { moverCleared |= bits; }
  void CameraHint(uint32_t hash) override {
    if (has98) cameraHint = hash, cameraSet = true;
  }
  void MacroClear(uint32_t bits) override {
    if (hasA8) log(kMacroClear, bits);
  }
  void SetCrawlFlag() override { crawlSet = has2a8; }
  void Q115b440() override {
    if (hasD0) log(kB440);
  }
  void GraphPair(uint32_t a, uint32_t b) override { log(kPair, a, b); }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

float event(Rng& r) { return r.chance(20) ? -1.0f : r.chance(5) ? 0.0f : r.uni(0, 2); }

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x1202d90, (const void*)&s_base);
  o.exe.patch_jump(0x119e120, (const void*)&s_procFlags);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0xf1be40, (const void*)&s_heroPerch);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28daca0, (const void*)&s_instFlag);
  o.exe.patch_jump(0x28db0d0, (const void*)&s_instVar);
  o.exe.patch_jump(0x28ce990, (const void*)&s_pair);
  o.exe.patch_jump(0x3676910, (const void*)&s_phase);
  o.exe.patch_jump(0xf32780, (const void*)&s_f32780);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_setFloat);
  o.exe.patch_jump(0x3257000, (const void*)&s_event);
  o.exe.patch_jump(0x12031f0, (const void*)&s_ik);
  o.exe.patch_jump(0xfbb0a0, (const void*)&s_fbb0a0);
  o.exe.patch_jump(0x115ca20, (const void*)&s_ca20);
  o.exe.patch_jump(0x115cbb0, (const void*)&s_cbb0);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compActor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x28cb150, (const void*)&s_reset);
  o.exe.patch_jump(0xf2f7e0, (const void*)&s_f2f7e0);
  o.exe.patch_jump(0x28ceaf0, (const void*)&s_setBool);
  o.exe.patch_jump(0x28d2a10, (const void*)&s_getFloat);
  o.exe.patch_jump(0x115c720, (const void*)&s_combat);
  o.exe.patch_jump(0x115dd50, (const void*)&s_dd50);
  o.exe.patch_jump(0x28c7080, (const void*)&s_request);
  o.exe.patch_jump(0x3673dc0, (const void*)&s_phaseDone);
  o.exe.patch_jump(0x3673d20, (const void*)&s_phaseTime);
  o.exe.patch_jump(0x28cc1a0, (const void*)&s_graphInst);
  o.exe.patch_jump(0x28ce590, (const void*)&s_rate);
  o.exe.patch_jump(0x3676890, (const void*)&s_phaseClock);
  o.exe.patch_jump(0x38b4f0, (const void*)&s_random);
  o.exe.patch_jump(0xa8e4d0, (const void*)&s_a8e4d0);
  o.exe.patch_jump(0x119e380, (const void*)&s_fidget);
  o.exe.patch_jump(0x1202e50, (const void*)&s_baseExit);
  o.exe.patch_jump(0x115b440, (const void*)&s_b440);
  g_macroVt[0x58 / 8] = (void*)&s_macroClear;
  put(g_ca8, g_macroVt);
  g_pointLaunchCls = o.exe.at(0xb255bb0);
  g_a8e4d0Arg = o.exe.at(0x9937b60);
  g_camVt[0x70 / 8] = (void*)&s_camBusy;
  put(g_cam, g_camVt);
  g_compCls = o.exe.at(0xb1f8b70);
  g_moverVt[0x80 / 8] = (void*)&s_vel;
  const auto onEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1208350);
  const auto chargeEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1209de0);
  const auto chargeUpdate = o.fn<MSABI void (*)(void*)>(0x1209e10);
  const auto introDone = o.fn<MSABI bool (*)(const void*)>(0x1209050);
  const auto animUpdate = o.fn<MSABI void (*)(void*, float)>(0x1208ab0);
  const auto onExit = o.fn<MSABI void (*)(void*, const void*)>(0x12088c0);
  const void* otherCls = o.exe.at(0xb237940);

  Rng r(1);
  long failed = 0, charge = 0, clips = 0, requested = 0, ik = 0, modes78 = 0, chargeEnters = 0, loops = 0, intros = 0, fidgets = 0, stances = 0, phaseSets[8] = {}, exitPairs = 0, macroClears = 0;
  for (long n = 0; n < cases; n++) {
    for (uint8_t& b : g_proc) b = uint8_t(r.next());
    for (uint8_t& b : g_mover) b = uint8_t(r.next());
    for (uint8_t& b : g_c98) b = uint8_t(r.next());
    for (uint8_t& b : g_c2a8) b = uint8_t(r.next());
    put(g_mover, g_moverVt);
    put(g_proc + 0x10, g_actorObj);
    put(g_proc + 0xf0, g_cache);
    put(g_proc + 0x100, &g_ref);
    g_ref.handle = r.next() | 1;
    g_a.hasD8 = r.chance(70);
    const bool has98 = r.chance(70), has2a8 = r.chance(70);
    g_a.has278 = r.chance(70);
    put(g_cache + 0x50, g_graph);
    put(g_cache + 0x98, has98 ? g_c98 : nullptr);
    put(g_cache + 0xa8, g_ca8);
    put(g_cache + 0xd0, g_d0);
    put(g_cache + 0xd8, g_a.hasD8 ? g_d8 : nullptr);
    put(g_cache + 0xf8, g_mover);
    put(g_cache + 0x1f0, g_c1f0);
    put(g_cache + 0x278, g_a.has278 ? g_c278 : nullptr);
    put(g_cache + 0x2a8, has2a8 ? g_c2a8 : nullptr);
    std::memcpy(g_c278 + 0x7c, &kTargetHandle, 8);
    const uint16_t sel = r.chance(50) ? uint16_t(1 + r.next() % 3) : uint16_t(0);
    std::memcpy(g_targetEnt + 0x88, &sel, 2);

    BeamIdleRequest q;
    for (size_t i = 0; i < sizeof q; i++) reinterpret_cast<uint8_t*>(&q)[i] = uint8_t(r.next());
    q.anim = r.chance(50) ? 0 : uint32_t(r.next());
    q.f40 = r.chance(10) ? 0.03f : r.uni(0, 0.06f);
    for (uint8_t* b : {&q.f44, &q.f45, &q.charge, &q.f49, &q.f4a, &q.f4c, &q.f4d})
      *b = r.chance(50) ? 0 : uint8_t(1 + r.next() % 255);

    g_a.layer = r.chance(80);
    g_a.req = r.chance(80);
    g_a.combat = r.chance(20);
    g_a.dd50 = r.chance(20);
    g_a.target = r.chance(80);
    g_a.targetComp = r.chance(80);
    g_a.layerClass = uint32_t(r.next());
    std::memcpy(g_layerInst, &g_a.layerClass, 4);
    for (float& e : g_a.events) e = event(r);
    g_a.graphFloat = r.chance(40) ? 0.0f : r.chance(40) ? 1.0f : r.chance(5) ? __builtin_nanf("") : r.uni(0, 1);
    g_a.f2f7e0 = uint8_t(r.next() % 3);
    g_a.targetMode = r.chance(30) ? uint8_t(7 + r.next() % 2) : uint8_t(r.next() % 10);
    g_a.vel = {r.uni(-5, 5), r.chance(10) ? (r.chance(50) ? 0.0f : -0.0f) : r.uni(-10, 10), r.uni(-5, 5)};
    g_comp[0x87] = g_a.targetMode;

    BeamIdleProc p;
    std::memcpy(&p, g_proc, sizeof p);
    uint32_t mover154, hint;
    std::memcpy(&mover154, g_mover + 0x154, 4);
    std::memcpy(&hint, g_c98 + 0x6c, 4);
    const uint8_t crawl88 = g_c2a8[0x88];

    const bool chargeState = r.chance(50);
    chargeEnters += chargeState;
    g_log.clear();
    (chargeState ? chargeEnter : onEnter)(g_proc, &q);
    std::vector<Call> exeLog = g_log;
    g_log.clear();
    PortEnv env;
    env.proc = &p;
    if (chargeState)
      BeamChargeJumpOnEnter(p, q, env);
    else
      BeamIdleOnEnter(p, q, env);
    const bool enterOk = std::memcmp(g_proc, &p, sizeof p) == 0;
    std::vector<Call> portLog = g_log;

    // ChargeJump's update on the entered processor (0x3676910 is a stub, so the phase byte is set here).
    const uint8_t phase = r.chance(40) ? 4 : r.chance(40) ? 1 : uint8_t(r.next());
    g_proc[0x178] = p.phase[0] = phase;
    if (r.chance(30)) {
      const float a = r.chance(10) ? __builtin_nanf("") : r.uni(0, 1);
      std::memcpy(g_proc + 0x194, &a, 4);
      p.eventA = a;
    }
    if (r.chance(30)) {
      const float e = r.chance(10) ? __builtin_nanf("") : r.uni(0, 1);
      std::memcpy(g_proc + 0x198, &e, 4);
      p.eventEnd = e;
    }
    g_a.phaseDone = r.chance(30);
    g_a.phaseTime = r.chance(10) ? p.eventA : r.chance(10) ? p.eventEnd : r.chance(5) ? __builtin_nanf("") : r.uni(0, 1.5f);
    g_log.clear();
    const bool exeIntro = introDone(g_proc);
    exeLog.insert(exeLog.end(), g_log.begin(), g_log.end());
    g_log.clear();
    const bool portIntro = BeamIdleIntroDone(p, env);
    portLog.insert(portLog.end(), g_log.begin(), g_log.end());
    intros += portIntro && (phase == 1 || phase == 4);
    g_a.layer = r.chance(80);
    g_a.req = r.chance(80);
    g_log.clear();
    chargeUpdate(g_proc);
    exeLog.insert(exeLog.end(), g_log.begin(), g_log.end());
    g_log.clear();
    BeamChargeJumpUpdate(p, env);
    loops += p.anim == 0xbe7e406b && (phase == 1 || phase == 4);
    portLog.insert(portLog.end(), g_log.begin(), g_log.end());

    // BeamIdle's vf23 on the processor as ChargeJump's update left it.
    const uint8_t aphase = r.chance(85) ? uint8_t(r.next() % 7) : uint8_t(r.next());
    g_proc[0x178] = p.phase[0] = aphase;
    g_proc[0x17a] = p.phase[2] = uint8_t(r.next());
    g_proc[0x1a8] = p.flags = uint8_t(r.next());
    const float timer = r.chance(10) ? __builtin_nanf("") : r.chance(30) ? r.uni(0, 0.05f) : r.uni(0, 8);
    std::memcpy(g_proc + 0x1a0, &timer, 4);
    p.fidgetTimer = timer;
    const float dt = r.chance(5) ? __builtin_nanf("") : r.chance(5) ? -r.uni(0, 0.05f) : r.chance(10) ? timer : r.uni(0, 0.05f);
    g_a.combat = r.chance(20);
    g_a.inst8f = r.chance(50);
    g_a.instStance = r.chance(50);
    g_a.instWord = uint32_t(r.next());
    g_a.hasCam = r.chance(70);
    put(g_cache + 0x60, g_a.hasCam ? g_cam : nullptr);
    g_a.camBusy = r.chance(20);
    g_a.a8e4d0 = r.chance(20);
    g_a.phaseClock = r.chance(10) ? 3.0f : r.chance(5) ? __builtin_nanf("") : r.uni(0, 6);
    g_a.rnd = r.uni(5, 8);
    g_a.phaseDone = r.chance(40);
    g_a.phaseTime = r.chance(10) ? p.eventA : r.uni(0, 1.5f);
    g_a.req = r.chance(80);
    g_log.clear();
    animUpdate(g_proc, dt);
    exeLog.insert(exeLog.end(), g_log.begin(), g_log.end());
    g_log.clear();
    BeamIdleAnimUpdate(p, dt, env);
    for (const Call& c : g_log) {
      fidgets += c.id == kFidget;
      stances += c.id == kRate;
      if (c.id == kPhase && c.a < 8) phaseSets[c.a]++;
    }
    portLog.insert(portLog.end(), g_log.begin(), g_log.end());

    // OnExit on the processor as the anim update left it.
    PortExitEnv xenv;
    xenv.toPointLaunch = r.chance(30);
    xenv.has98 = has98;
    xenv.hasA8 = r.chance(80);
    xenv.has2a8 = has2a8;
    xenv.hasD0 = r.chance(80);
    put(g_cache + 0xa8, xenv.hasA8 ? g_ca8 : nullptr);
    put(g_cache + 0xd0, xenv.hasD0 ? g_d0 : nullptr);
    g_proc[0x1a8] = p.flags = r.chance(50) ? uint8_t(p.flags ^ 8) : p.flags;
    uint32_t exitMover, exitHint;
    std::memcpy(&exitMover, g_mover + 0x154, 4);
    std::memcpy(&exitHint, g_c98 + 0x6c, 4);
    const uint8_t exitCrawl = g_c2a8[0x88];
    g_log.clear();
    onExit(g_proc, xenv.toPointLaunch ? g_pointLaunchCls : otherCls);
    exeLog.insert(exeLog.end(), g_log.begin(), g_log.end());
    g_log.clear();
    BeamIdleOnExit(p, xenv.toPointLaunch, xenv);
    for (const Call& c : g_log) exitPairs += c.id == kPair, macroClears += c.id == kMacroClear;
    portLog.insert(portLog.end(), g_log.begin(), g_log.end());
    g_log = std::move(portLog);
    uint32_t exeExitMover, exeExitHint;
    std::memcpy(&exeExitMover, g_mover + 0x154, 4);
    std::memcpy(&exeExitHint, g_c98 + 0x6c, 4);
    const bool exitOk = exeExitMover == (exitMover & ~xenv.moverCleared) &&
                        exeExitHint == (xenv.cameraSet ? xenv.cameraHint : exitHint) &&
                        g_c2a8[0x88] == (xenv.crawlSet ? uint8_t(exitCrawl | 8) : exitCrawl);

    uint32_t exe154, exeHint;
    std::memcpy(&exe154, &exitMover, 4);
    std::memcpy(&exeHint, &exitHint, 4);
    const uint32_t port154 = mover154 | env.moverBits;
    const uint32_t portHint = has98 && env.cameraSet ? env.cameraHint : hint;
    const uint8_t port88 = has2a8 && env.crawlCleared ? uint8_t(crawl88 & ~8) : crawl88;
    const bool ok = enterOk && exeIntro == portIntro && std::memcmp(g_proc, &p, sizeof p) == 0 && exeLog == g_log && exe154 == port154 &&
                    exeHint == portHint && exitCrawl == port88 && exitOk;
    charge += (p.flags & 8) != 0;
    bool clip = false, req = false, didIk = false;
    for (const Call& c : g_log) clip |= c.id == kRequest, req |= c.id == kRequest && g_a.req, didIk |= c.id == kIk;
    clips += clip, requested += req, ik += didIk;
    modes78 += uint32_t(p.mode - 7) <= 1;
    if (!ok && failed++ < 10) {
      size_t at = 0;
      while (at < exeLog.size() && at < g_log.size() && exeLog[at] == g_log[at]) at++;
      std::fprintf(stderr, "case %ld: proc %s, logs %zu/%zu first diff at %zu (exe id %d port id %d), mover %08x/%08x, "
                   "hint %08x/%08x, crawl %02x/%02x\n", n,
                   std::memcmp(g_proc, &p, sizeof p) == 0 ? "same" : "differs", exeLog.size(), g_log.size(), at,
                   at < exeLog.size() ? exeLog[at].id : -1, at < g_log.size() ? g_log[at].id : -1, exe154, port154,
                   exeHint, portHint, exitCrawl, port88);
      for (size_t i = 0; i < sizeof p; i++)
        if (g_proc[i] != reinterpret_cast<const uint8_t*>(&p)[i]) {
          std::fprintf(stderr, "  proc +0x%zx exe %02x port %02x\n", i, g_proc[i], reinterpret_cast<const uint8_t*>(&p)[i]);
          break;
        }
    }
  }
  std::printf("beam idle / charge jump processor: %ld cases (%ld ChargeJump OnEnter, %ld charge, %ld clip requests, %ld with an instance, "
              "%ld hand IK, %ld perch mode 7/8, %ld crouch loops, %ld intros done in phase 1/4; anim update: %ld fidgets, %ld "
              "stances, phases set 0-5 %ld/%ld/%ld/%ld/%ld/%ld; OnExit: %ld tag resets, %ld macro clears), %ld mismatches\n", cases, chargeEnters, charge, clips,
              requested, ik, modes78, loops, intros, fidgets, stances, phaseSets[0], phaseSets[1], phaseSets[2],
              phaseSets[3], phaseSets[4], phaseSets[5], exitPairs, macroClears, failed);
  return failed != 0;
}
