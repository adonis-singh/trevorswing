// Oracle test of the Run processor (port/state/run_proc.cpp) against Spider-Man2.exe: the message handler vf15
// 0x12ff8e0 (RunProcMessage) with its real vf22 0x13002b0, vf24 0x1300e70, vf28 0x1301570 and graph variables vf23
// 0x1300360 (RunProcGraphVars), and vf23 on its own, with the real lean vf20 0x12ffdb0 (SpringStep, AngleXZ), idle
// anim vf21 0x1300280, stop rate vf25 0x1300fb0, slope vf26 0x1301140 / vf27 0x1301250, turn vf29 0x1301740
// (EngineAtan2, 0x3113170) and pins vf30 0x13019f0. Mover_SetF5c8 0x3514e50 runs as it is. Stubs: the processor's
// vf31 / 32, the message members (0x3093b20 / 0x35051c0), 0x28a5b60, MoverStandard_Move 0x35145b0, the head look
// 0x1459690, the foot effect (0x325e780, 0x325e720, 0x32607e0, 0x32607f0), the sound 0x2a3eea0 and its actor id
// 0x29ba730, the ride component's interface, 0xf8fe00, the graph float read 0x28d2a10, GetSharedHeroConfig 0x107df40,
// the steering configs (0x107ccc0, 0x107cfe0, 0x107c820), the actor matrix 0x3967b0, the graph calls (0x28cc260,
// 0x28ce990, 0x28ceaf0, 0x28cebc0, 0x28cc330, 0x28cc750, 0x28cb8c0, 0x28cc7a0, 0x28cc530, 0x28ce590, 0x28cc1a0,
// 0x28daca0, 0x28db0d0, 0x28cadb0), Handle_Get 0x28d2480, EntityRegistry_Lookup 0x28b6720, State_Dt 0x29ba820,
// State_TimeInState 0x3673d70, the variant entry 0x1eff7d0, Xorshift128 0x307ec20, the component lookups (0x29bd860,
// 0x29bea20, 0x28a8970), 0x115c6e0 and 0xf16470. Compares the processor, the instances, the mover's facing rates, the
// effect's +0x78, the idle anim and the calls with side effects.
// Needs the game files. Usage: state_run_proc_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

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

enum Ev : uint8_t { eSteer = 1, eTag, eInt, eFloat, eRequest, ePinTag, ePinValue, eRelease, eClipFx, eRate, eRandom,
                    eInstance, eField, eSize, eLocal, eMove, eHead, eFxParam, eFxOff, eFxBegin, eFxEnd, eSound, eInit,
                    eFlags, eUnlock, eSubscribe, eBaseEnter, eWeaponMode, eHeroGraph, eBaseExit, eFxStop, eReleaseCls,
                    eRestart, eVirtualIdle, eVirtualStop };

constexpr uint32_t kKeys[] = {0xcb86ef8f, 0xb37847ee, 0x5becae87, 0x71e819a6, 0xc9a08f92, 0xc6d5613e,
                              0xbcb74ebf, 0x8011f4c8, 0xf877c628, 0x955047ae, 0xcb342342, 0x7a248ff0,
                              0xbeda8e97, 0x5263ab89, 0x31b78a49, 0x3ecc7218, 0x3cb31d7d};
constexpr uint32_t kSizes[] = {12, 12, 4, 4, 4, 1, 4, 4, 1, 1, 1, 1, 1, 1, 4, 4, 4};
constexpr int kN = int(std::size(kKeys));

constexpr int kEnum = 64, kInst = 4, kInstSize = 0x470;
uint32_t g_moveTwist = 0, g_twist = 0;

struct Ctx {
  std::vector<uint8_t> log;
  uint32_t animGaitVar = 0, modeVar = 0, gaitVar = 0;
  uint32_t layerHandle = 0;
  bool hasLayer = false, event = false, weapon = false;
  bool compA = false, entity = false, linkedGraph = false, linkedInst = false, twistInst = false, fxComp = false;
  bool reqOk[3]{};
  int req = 0;
  bool ride = false;
  float rideSpeed = 0, rideBank = 0;
  Vec3 rideVel{};
  Mat4 xf{};
  alignas(16) uint8_t steer[3][0x48]{};
  bool stopComp = false, hasSlopeVar = false, hasTurnVar = false;
  float slopeVar = 0, slopeRate = 0, turnVar = 0;
  float stopDist = 0;
  bool overridden = false, overrideStop = false;
  uint32_t overrideAnim = 0;
  float overrideRate = 0;
  float dt = 0, dur = 0, time = 0, phase = 0, rootSpeed = 0, tis = 0;
  uint32_t rand = 0, variants = 0;
  RunVariant variant[6]{};
  bool present[kN]{}, fail[kN]{};
  uint8_t value[kN][12]{};
  bool local = false, fxKeep = false;
  float headYaw = 0, headPitch = 0;
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
  void addf(Ev e, float f) {
    uint32_t v;
    std::memcpy(&v, &f, 4);
    add(e, v);
  }
  int index(uint32_t key) const {
    for (int i = 0; i < kN; ++i)
      if (kKeys[i] == key) return i;
    std::abort();
  }
} c;

alignas(16) uint8_t g_actor[0x100], g_ent[0x100], g_cache[0x400], g_graph[0x100], g_mover[0x800], g_weapon[0x10],
    g_avoid[0x180], g_cfg[0x20], g_ride[0x120], g_cfgRoot[0x60], g_compA[0x80], g_entity[0x100], g_linked[0x10], g_fxComp[0x10], g_stopComp[0x10], g_layerInst[0x410];
alignas(16) uint8_t g_inst[2][kInst][kInstSize];  // [0] exe, [1] port
alignas(16) uint8_t g_fx[0x100], g_msgObj[0x40], g_speedTable[0x48], g_camHint[0x80], g_stateTag[0x248],
    g_heroGraph[0x10], g_data[0x50], g_event[0x140];
uint8_t g_keyIdx[kN];
void* g_msg[2] = {g_msgObj, nullptr};
int g_side = 0, g_clocks = 0;
uint32_t g_enum[kEnum];
uint8_t* g_proc = nullptr;
uintptr_t g_base = 0;

// Exercise the exe's virtual boundaries independently of the base Run implementations.
MSABI uint32_t s_virtualIdle(void* p) {
  if (p != g_proc) std::abort();
  c.add(eVirtualIdle, c.overrideAnim);
  return c.overrideAnim;
}
MSABI bool s_virtualStop(void* p, float* rate) {
  if (p != g_proc || !rate) std::abort();
  c.addf(eVirtualStop, *rate);
  if (c.overrideStop) *rate = c.overrideRate;
  return c.overrideStop;
}

uint32_t instIndex(const void* p) {
  for (int s = 0; s < 2; ++s)
    for (int i = 0; i < kInst; ++i)
      if (p == g_inst[s][i]) return uint32_t(i);
  if (p == g_layerInst) return kInst;
  std::abort();
}
void* inst(int i) { return g_inst[g_side][i]; }

uint32_t graphU(uint32_t hash) {
  if (hash == 0x6341694) return c.animGaitVar;
  if (hash == 0x557e5c21) return c.modeVar;
  if (hash == 0xe2e03384) return c.gaitVar;
  if (hash == 0x10a1907e) return 0;
  std::abort();
}
float graphVarF(uint32_t hash) {
  if (hash == 0xe656b7c) return c.hasSlopeVar ? c.slopeVar : 0.0f;
  if (hash == 0x2960a194) return c.hasTurnVar ? c.turnVar : 0.0f;
  std::abort();
}
void* request(uint32_t clip, float blend) {
  c.add(eRequest, clip), c.addf(eRequest, blend);
  if (c.req >= 3) std::abort();
  const int k = c.req++;
  return c.reqOk[k] ? inst(k < 2 ? k : 0) : nullptr;
}
void* instanceOf(bool linked, uint32_t cls) {
  c.add(eInstance, cls);
  if (!linked) {
    if (cls != g_moveTwist) std::abort();
    return c.twistInst ? inst(2) : nullptr;
  }
  return c.linkedInst ? inst(3) : nullptr;
}
float actorScale() {
  void* e;
  std::memcpy(&e, g_actor, 8);
  float s = 1.0f;
  if (e) std::memcpy(&s, static_cast<uint8_t*>(e) + 0x78, 4);
  return s;
}

MSABI uint32_t s_graphU(void* g, uint32_t hash) { return g == g_graph ? graphU(hash) : (std::abort(), 0u); }
MSABI void s_tag(void* g, uint32_t hash, uint32_t v) {
  if (g != g_graph) std::abort();
  c.add(eTag, hash), c.add(eTag, v);
}
MSABI void s_int(void* g, uint32_t hash, int32_t v) {
  if (g != g_graph) std::abort();
  c.add(eInt, hash), c.add(eInt, uint32_t(v));
}
MSABI void s_float(void* g, uint32_t hash, float v) {
  if (g != g_graph && g) std::abort();
  c.add(eFloat, hash), c.addf(eFloat, v);
}
MSABI uint32_t* s_handleGet(void* h, uint32_t* out, uint8_t z) {
  if (h != g_graph + 0x70 || z) std::abort();
  return *out = c.layerHandle, out;
}
MSABI void* s_lookup(void* reg, uint32_t h) {
  if (reg != (void*)(g_base + 0xba9da60) || h != c.layerHandle) std::abort();
  return c.hasLayer ? g_layerInst : nullptr;
}
MSABI float s_dt(void* p) { return p == g_proc ? c.dt : (std::abort(), 0.0f); }
MSABI float s_tis(void* p) { return p == g_proc ? c.tis : (std::abort(), 0.0f); }
MSABI float s_dur(void* g, uint32_t l) { return g == g_graph && !l ? c.dur : (std::abort(), 0.0f); }
MSABI float s_time(void* g, uint32_t l) { return g == g_graph && !l ? c.time : (std::abort(), 0.0f); }
MSABI bool s_event(void* g, uint32_t l) { return g == g_graph && !l ? c.event : (std::abort(), false); }
MSABI float s_phase(void* g, uint32_t l) { return g == g_graph && !l ? c.phase : (std::abort(), 0.0f); }
MSABI float s_rootSpeed(void* g) { return g == g_graph ? c.rootSpeed : (std::abort(), 0.0f); }
MSABI void s_rate(void* g, float r, uint32_t l) {
  if (g != g_graph) std::abort();
  c.addf(eRate, r), c.add(eRate, l);
}
MSABI void* s_instance(void* g, uint32_t cls) {
  if (g != g_graph && g != g_linked) std::abort();
  return instanceOf(g == g_linked, cls);
}
MSABI void s_pinTag(void* in, uint32_t hash, uint8_t one) {
  if (one != 1) std::abort();
  c.add(ePinTag, instIndex(in)), c.add(ePinTag, hash);
}
MSABI bool s_pinValue(void* in, uint32_t hash, uint8_t one) {
  if (one != 1) std::abort();
  return c.add(ePinValue, instIndex(in)), c.add(ePinValue, hash), true;
}
MSABI void s_release(void* g, uint32_t h, float blend, uint8_t z) {
  if (g != g_graph || blend != 1.0f || z) std::abort();
  c.add(eRelease, h);
}
MSABI const RunVariant* s_variant(void* cfg, uint32_t i) {
  if (cfg != g_cfg || i >= c.variants) std::abort();
  return &c.variant[i];
}
MSABI uint32_t s_random() { return c.add(eRandom), c.rand; }
void* findComponent(const void* container, const void* cls) {
  if (cls == (void*)(g_base + 0xbae4b00)) {
    if (container != g_actor + 0x80 && container != g_actor + 0x58) std::abort();
    return c.compA ? g_compA : nullptr;
  }
  if (cls == (void*)(g_base + 0xba9e3a0)) {
    if (container != g_entity + 0x80 && container != g_entity + 0x58) std::abort();
    return c.linkedGraph ? g_linked : nullptr;
  }
  if (cls == (void*)(g_base + 0xc2356e0)) {
    if (container != g_actor + 0x80 && container != g_actor + 0x58) std::abort();
    return c.ride ? g_ride : nullptr;
  }
  if (cls == (void*)(g_base + 0xb1f8210)) {
    if (container != g_actor + 0x80 && container != g_actor + 0x58) std::abort();
    return c.stopComp ? g_stopComp : nullptr;
  }
  if (cls == (void*)(g_base + 0xb1f1820)) {
    if (container != g_actor + 0x80 && container != g_actor + 0x58) std::abort();
    return c.fxComp ? g_fxComp : nullptr;
  }
  std::abort();
}
MSABI void* s_findA(const void* container, const void* cls) {
  uint16_t w;
  std::memcpy(&w, static_cast<const uint8_t*>(container) - 0x80 + 0x88, 2);
  if (!w) std::abort();
  return findComponent(container, cls);
}
MSABI void* s_findB(const void* container, const void* cls) {
  uint16_t w;
  std::memcpy(&w, static_cast<const uint8_t*>(container) - 0x58 + 0x88, 2);
  if (w) std::abort();
  return findComponent(container, cls);
}
MSABI void* s_entity(const void* h) {
  if (h != g_compA + 0x50) std::abort();
  return c.entity ? g_entity : nullptr;
}
MSABI bool s_weapon(void* w) { return w == g_weapon ? c.weapon : (std::abort(), false); }
MSABI void s_clipFx(void* comp, uint32_t clip) {
  if (comp != g_fxComp) std::abort();
  c.add(eClipFx, clip);
}
MSABI float s_rideSpeed(void*) { return c.rideSpeed; }
MSABI void s_rideVel(void*, Vec3* v) { *v = c.rideVel; }
MSABI float s_rideBank(void*) { return c.rideBank; }
const void* steer(void* o, int k) {
  if (o != g_cfgRoot) std::abort();
  c.add(eSteer, uint32_t(k));
  return c.steer[k];
}
MSABI const void* s_steerSprint(void* o) { return steer(o, 2); }
MSABI const void* s_steerWalk(void* o) { return steer(o, 1); }
MSABI const void* s_steerRun(void* o) { return steer(o, 0); }
MSABI Mat4* s_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  return *out = c.xf, out;
}
MSABI float s_stopDist(void* comp) { return comp == g_stopComp ? c.stopDist : (std::abort(), 0.0f); }
MSABI float* s_varRead(void* h, float* out, uint32_t hash, uint8_t one) {
  if (h != g_graph + 0x70 || one != 1 || *out != 0.0f) std::abort();
  *out = graphVarF(hash);
  return out;
}
alignas(16) uint8_t g_shared[0xe00];
MSABI void* s_shared(void* o) { return o == g_cfgRoot ? g_shared : (std::abort(), nullptr); }
MSABI void* s_request(void* p, uint32_t clip, uint32_t flag, float blend, uint64_t z) {
  if (p != g_proc || flag || z) std::abort();
  return request(clip, blend);
}
MSABI void* s_cfg(void* p) { return p == g_proc ? g_cfg : (std::abort(), nullptr); }

MSABI const uint8_t* s_member(const void* t, uint32_t key) {
  if (t != g_msgObj + 0x10) std::abort();
  c.add(eField, key);
  const int i = c.index(key);
  return c.present[i] ? &g_keyIdx[i] : nullptr;
}
MSABI bool s_read(void* msg, uint64_t idx, void* dst, uint64_t size) {
  if (msg != g_msg || idx >= uint64_t(kN) || size != kSizes[idx]) std::abort();
  c.add(eSize, uint32_t(size));
  if (c.fail[idx]) return false;
  std::memcpy(dst, c.value[idx], size);
  return true;
}
MSABI bool s_local(void* a) {
  if (a != g_actor) std::abort();
  return c.add(eLocal), c.local;
}
void moveLog(const Vec3& d, const Vec3& f, bool turn) {
  for (float v : {d.x, d.y, d.z, f.x, f.y, f.z}) c.addf(eMove, v);
  c.add(eMove, turn);
}
MSABI void s_move(void* m, const Vec3* d, const Vec3* f, uint8_t turn, uint8_t snap) {
  if (m != g_mover || snap != 1) std::abort();
  moveLog(*d, *f, turn != 0);
}
void headLog(float yaw, float pitch, float ym, float pm) {
  for (float v : {yaw, pitch, ym, pm}) c.addf(eHead, v);
}
MSABI void s_head(void* a, float yaw, float pitch, float ym, float pm, float* yo, float* po) {
  if (a != g_actor || *yo != 0.0f || *po != 0.0f) std::abort();
  headLog(yaw, pitch, ym, pm);
  *yo = c.headYaw, *po = c.headPitch;
}
MSABI void s_fxParam(void* fx, uint32_t param, uint8_t one, uint64_t z, uint8_t b, float a1, float a2, uint32_t v) {
  if (fx != g_fx || one != 1 || z != 0 || b != 0 || a1 != 0x1.cccccc0p-2f || a2 != 0x1.cccccc0p-2f) std::abort();
  c.add(eFxParam, param), c.add(eFxParam, v);
}
MSABI void s_fxOff(void* fx, uint32_t param, uint64_t z) {
  if (fx != g_fx || z != 0) std::abort();
  c.add(eFxOff, param);
}
MSABI void s_fxBegin(void* fx, uint32_t six) {
  float k;
  std::memcpy(&k, g_fx + 0x78, 4);
  if (fx != g_fx || six != 6 || k != 0.5f) std::abort();
  c.add(eFxBegin);
}
MSABI void s_fxEnd(void* fx) {
  if (fx != g_fx) std::abort();
  c.add(eFxEnd);
}
uint32_t g_actorId = 0;
MSABI uint32_t* s_actorId(void* p, uint32_t* out) {
  if (p != g_proc) std::abort();
  return *out = g_actorId, out;
}
MSABI void s_sound(void* cls, uint32_t event, uint32_t id, uint64_t z0, uint32_t z1, uint8_t z2, uint64_t z3,
                   uint32_t z4, uint8_t one, float a, float b, uint64_t z5, uint64_t z6) {
  if (cls != reinterpret_cast<void*>(ts::Oracle::get().exe.base + 0xbb51c20) || id != g_actorId || z0 || z1 || z2 ||
      z3 || z4 || one != 1 || z5 || z6)
    std::abort();
  c.add(eSound, event), c.addf(eSound, a), c.addf(eSound, b);
}

MSABI void s_initProc(void* p) { return p == g_proc ? c.add(eInit) : std::abort(); }
MSABI void s_procFlags(void* p, uint32_t f) { return p == g_proc ? c.add(eFlags, f) : std::abort(); }
MSABI const void* s_speedTable(void* o) { return o == g_cfgRoot ? g_speedTable : (std::abort(), nullptr); }
void* s_lockVt[0x10];
void* g_lockObj[1] = {s_lockVt};
MSABI void s_unlock(void* o, uint32_t a, uint32_t b) {
  if (o != g_lockObj) std::abort();
  c.add(eUnlock, a), c.add(eUnlock, b);
}
MSABI void s_subscribe(void* p, const uint8_t* sub) {
  ts::Oracle& o = ts::Oracle::get();
  uint64_t q[4];
  uint32_t flags;
  std::memcpy(q, sub, 16), std::memcpy(q + 2, sub + 0x18, 16), std::memcpy(&flags, sub + 0x28, 4);
  if (p != g_proc || q[0] != o.exe.base + 0x1301e60 || q[1] || q[2] != o.exe.ref<uint64_t>(0xba80300) || q[3] ||
      flags != 0x10101)
    std::abort();
  c.add(eSubscribe);
}
MSABI void s_stateOnEnter(void* p, void* d) { return p == g_proc && d == g_data ? c.add(eBaseEnter) : std::abort(); }
MSABI void s_enterData(void* p, void* d, void* cls) {
  if (p != g_proc || d != g_data || cls != (void*)(g_base + 0xb248790)) std::abort();
  c.add(eBaseEnter, 1);
}
MSABI void s_weaponMode(void* w, uint32_t m) { return w == g_weapon ? c.add(eWeaponMode, m) : std::abort(); }
MSABI void s_weaponMode2(void* w, uint32_t m) { return w == g_weapon ? c.add(eWeaponMode, 0x100 | m) : std::abort(); }
MSABI void s_heroGraph(void* h, uint32_t hash) { return h == g_heroGraph ? c.add(eHeroGraph, hash) : std::abort(); }
MSABI void s_baseExit(void* p) { return p == g_proc ? c.add(eBaseExit) : std::abort(); }
MSABI void s_fxStop1(void* fx) { return fx == g_fx ? c.add(eFxStop, 1) : std::abort(); }
MSABI void s_fxStop2(void* fx) { return fx == g_fx ? c.add(eFxStop, 2) : std::abort(); }
MSABI void s_releaseCls(void* g, uint32_t cls) { return g == g_graph ? c.add(eReleaseCls, cls) : std::abort(); }
MSABI void s_restart(void* g, uint32_t l) { return g == g_graph ? c.add(eRestart, l) : std::abort(); }
uint8_t* cachePtr(size_t off) {
  uint8_t* q;
  std::memcpy(&q, g_cache + off, 8);
  return q;
}

struct Env : RunProcEnv {
  uint32_t IdleAnim(const RunProc& p) override {
    return c.overridden ? s_virtualIdle(const_cast<RunProc*>(&p)) : RunProcGraphEnv::IdleAnim(p);
  }
  bool StopRate(RunProc& p, float* rate) override {
    return c.overridden ? s_virtualStop(&p, rate) : RunProcGraphEnv::StopRate(p, rate);
  }
  bool HasGraph() override {
    void* g;
    std::memcpy(&g, g_cache + 0x50, 8);
    return g != nullptr;
  }
  uint32_t GraphU(uint32_t hash) override { return graphU(hash); }
  void GraphTag(uint32_t hash, uint32_t v) override { c.add(eTag, hash), c.add(eTag, v); }
  void GraphInt(uint32_t hash, int32_t v) override { c.add(eInt, hash), c.add(eInt, uint32_t(v)); }
  void GraphFloat(uint32_t hash, float v) override { c.add(eFloat, hash), c.addf(eFloat, v); }
  uint32_t EnumHash(int32_t i) override { return i >= 0 && i < kEnum ? g_enum[i] : (std::abort(), 0u); }
  bool Ride(float* speed, Vec3* vel, float* dirX, float* dirZ) override {
    if (!c.ride) return false;
    *speed = c.rideSpeed, *vel = c.rideVel;
    std::memcpy(dirX, g_ride + 0x58, 4), std::memcpy(dirZ, g_ride + 0x60, 4);
    return true;
  }
  float RideBank() override { return c.rideBank; }
  const RunSteerCfg& SteerCfg(int32_t gait) override {
    const int k = gait == kGaitSprint ? 2 : gait == kGaitWalk ? 1 : 0;
    c.add(eSteer, uint32_t(k));
    return *reinterpret_cast<const RunSteerCfg*>(c.steer[k]);
  }
  Mat4 ActorXform() override { return c.xf; }
  RunLayerInst* LayerInstance() override {
    return c.hasLayer ? reinterpret_cast<RunLayerInst*>(g_layerInst) : nullptr;
  }
  float Dt() override { return c.dt; }
  float GraphVarF(uint32_t hash) override { return graphVarF(hash); }
  float SlopeRate() override { return c.slopeRate; }
  float LayerDuration() override { return c.dur; }
  float LayerTime() override { return c.time; }
  bool LayerLooping() override { return c.event; }
  float LayerPhase() override { return c.phase; }
  float LayerRootSpeed() override { return c.rootSpeed; }
  float TimeInState() override { return c.tis; }
  uint32_t VariantCount() override { return c.variants; }
  const RunVariant& Variant(uint32_t i) override { return i < c.variants ? c.variant[i] : (std::abort(), c.variant[0]); }
  uint32_t Random() override { return c.add(eRandom), c.rand; }
  uint32_t AvoidFlags() override {
    uint32_t f;
    std::memcpy(&f, g_avoid + 0x174, 4);
    return f;
  }
  bool WeaponActive() override { return c.weapon; }
  void* LinkedGraph() override { return c.compA && c.entity && c.linkedGraph ? g_linked : nullptr; }
  void* Instance(void* g, uint32_t cls) override {
    if (g && g != g_linked) std::abort();
    return instanceOf(g != nullptr, cls);
  }
  void* Request(uint32_t clip, float blend) override { return request(clip, blend); }
  void PinTag(void* in, uint32_t hash) override { c.add(ePinTag, instIndex(in)), c.add(ePinTag, hash); }
  void PinValue(void* in, uint32_t hash) override { c.add(ePinValue, instIndex(in)), c.add(ePinValue, hash); }
  bool Looping(void* in) override { return (static_cast<uint8_t*>(in)[4] & 4) != 0; }
  void SetClock(void* in, uint16_t loops, float phase) override {
    auto* b = static_cast<uint8_t*>(in);
    std::memcpy(b + 0x3fc, &loops, 2);
    std::memcpy(b + 0x3f4, &phase, 4);
    std::memcpy(b + 0x3f0, &phase, 4);
    b[8] |= 1;
    ++g_clocks;
  }
  void Release(void* in) override {
    uint32_t h;
    std::memcpy(&h, static_cast<uint8_t*>(in) + 0x42c, 4);
    c.add(eRelease, h);
  }
  void ClipFx(uint32_t clip) override {
    if (c.fxComp) c.add(eClipFx, clip);
  }
  float ActorScale() override { return actorScale(); }
  bool HasStopTarget() override { return c.stopComp; }
  float StopDistance() override { return c.stopDist; }
  void SetRate(float r, int l) override { c.addf(eRate, r), c.add(eRate, uint32_t(l)); }
  bool MessageField(uint32_t key, void* dst, uint32_t size) override {
    c.add(eField, key);
    const int i = c.index(key);
    if (!c.present[i]) return false;
    if (size != kSizes[i]) std::abort();
    c.add(eSize, size);
    if (c.fail[i]) return false;
    std::memcpy(dst, c.value[i], size);
    return true;
  }
  void MoverMove(const Vec3& d, const Vec3& f, bool turn) override { moveLog(d, f, turn); }
  bool LocalActor() override { return c.add(eLocal), c.local; }
  void HeadLook(float yaw, float pitch, float ym, float pm, float* yo, float* po) override {
    headLog(yaw, pitch, ym, pm);
    *yo = c.headYaw, *po = c.headPitch;
  }
  bool HasFootFx() override {
    void* p;
    std::memcpy(&p, g_cache + 0x318, 8);
    return p != nullptr;
  }
  void FootFxParam(uint32_t param, uint32_t v) override { c.add(eFxParam, param), c.add(eFxParam, v); }
  void FootFxParamOff(uint32_t param) override { c.add(eFxOff, param); }
  void FootFxBegin() override {
    const float k = 0.5f;
    std::memcpy(g_fx + 0x78, &k, 4);
    c.add(eFxBegin);
  }
  void FootFxEnd() override { c.add(eFxEnd); }
  bool FootFxKeep() override { return c.fxKeep; }
  void Sound(uint32_t event, float a, float b) override { c.add(eSound, event), c.addf(eSound, a), c.addf(eSound, b); }
  void InitProcessor() override { c.add(eInit); }
  void SetProcFlags(uint32_t f) override { c.add(eFlags, f); }
  const RunSpeedTable& BaseSpeedTable() override { return *reinterpret_cast<const RunSpeedTable*>(g_speedTable); }
  void AbilityUnlock() override {
    if (cachePtr(0x60)) c.add(eUnlock, 1), c.add(eUnlock, 3);
  }
  void CameraHint(uint32_t h) override {
    if (uint8_t* q = cachePtr(0x98)) std::memcpy(q + 0x6c, &h, 4);
  }
  void StateTag(int32_t t) override {
    if (uint8_t* q = cachePtr(0x2d8)) std::memcpy(q + 0x240, &t, 4);
  }
  void Subscribe() override { c.add(eSubscribe); }
  void BaseOnEnter() override { c.add(eBaseEnter), c.add(eBaseEnter, 1); }
  void WeaponModes() override { c.add(eWeaponMode, 3), c.add(eWeaponMode, 0x102); }
  void HeroGraphRequest(uint32_t hash) override { c.add(eHeroGraph, hash); }
  void BaseOnExit() override { c.add(eBaseExit); }
  void FootFxStop() override { c.add(eFxStop, 1), c.add(eFxStop, 2); }
  void ReleaseClass(uint32_t cls) override { c.add(eReleaseCls, cls); }
  void RestartLayer(uint32_t l) override { c.add(eRestart, l); }
};

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
// Static guards read gs:[0x58][tls index] +0x160; 0x7fffffff marks every guarded static as initialised.
void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_proc_oracle"};
  Rng r(1);
  g_base = o.exe.base;
  thread_setup();
  o.exe.ref<uint32_t>(0xc349cf0) = 0;

  auto o_hash = o.fn<MSABI uint32_t (*)(const char*, uint32_t)>(0x307b620);
  g_moveTwist = o_hash("Move_Twist", 0xedb88320);
  g_twist = o_hash("Twist", 0xedb88320);
  o.exe.ref<uint32_t>(0xb248780) = g_moveTwist;
  o.exe.ref<uint32_t>(0xb248880) = g_twist;

  o.exe.patch_jump(0x28cc260, (const void*)&s_graphU);
  o.exe.patch_jump(0x28ce990, (const void*)&s_tag);
  o.exe.patch_jump(0x28ceaf0, (const void*)&s_int);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_float);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handleGet);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x29ba820, (const void*)&s_dt);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x28cc330, (const void*)&s_dur);
  o.exe.patch_jump(0x28cc750, (const void*)&s_time);
  o.exe.patch_jump(0x28cb8c0, (const void*)&s_event);
  o.exe.patch_jump(0x28cc7a0, (const void*)&s_phase);
  o.exe.patch_jump(0x28cc530, (const void*)&s_rootSpeed);
  o.exe.patch_jump(0x28ce590, (const void*)&s_rate);
  o.exe.patch_jump(0x28cc1a0, (const void*)&s_instance);
  o.exe.patch_jump(0x28daca0, (const void*)&s_pinTag);
  o.exe.patch_jump(0x28db0d0, (const void*)&s_pinValue);
  o.exe.patch_jump(0x28cadb0, (const void*)&s_release);
  o.exe.patch_jump(0x1eff7d0, (const void*)&s_variant);
  o.exe.patch_jump(0x307ec20, (const void*)&s_random);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findA);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findB);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity);
  o.exe.patch_jump(0x115c6e0, (const void*)&s_weapon);
  o.exe.patch_jump(0xf16470, (const void*)&s_clipFx);
  o.exe.patch_jump(0x107ccc0, (const void*)&s_steerSprint);
  o.exe.patch_jump(0x107cfe0, (const void*)&s_steerWalk);
  o.exe.patch_jump(0x107c820, (const void*)&s_steerRun);
  o.exe.patch_jump(0x3967b0, (const void*)&s_xform);
  o.exe.patch_jump(0xf8fe00, (const void*)&s_stopDist);
  o.exe.patch_jump(0x28d2a10, (const void*)&s_varRead);
  o.exe.patch_jump(0x107df40, (const void*)&s_shared);
  o.exe.patch_jump(0x3093b20, (const void*)&s_member);
  o.exe.patch_jump(0x35051c0, (const void*)&s_read);
  o.exe.patch_jump(0x28a5b60, (const void*)&s_local);
  o.exe.patch_jump(0x35145b0, (const void*)&s_move);
  o.exe.patch_jump(0x1459690, (const void*)&s_head);
  o.exe.patch_jump(0x325e780, (const void*)&s_fxParam);
  o.exe.patch_jump(0x325e720, (const void*)&s_fxOff);
  o.exe.patch_jump(0x32607e0, (const void*)&s_fxBegin);
  o.exe.patch_jump(0x32607f0, (const void*)&s_fxEnd);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  o.exe.patch_jump(0x119deb0, (const void*)&s_initProc);
  o.exe.patch_jump(0x119e120, (const void*)&s_procFlags);
  o.exe.patch_jump(0x107ca30, (const void*)&s_speedTable);
  o.exe.patch_jump(0x29b9ef0, (const void*)&s_subscribe);
  o.exe.patch_jump(0x3673ab0, (const void*)&s_stateOnEnter);
  o.exe.patch_jump(0x3673f60, (const void*)&s_enterData);
  o.exe.patch_jump(0x115ca20, (const void*)&s_weaponMode);
  o.exe.patch_jump(0x115cb90, (const void*)&s_weaponMode2);
  o.exe.patch_jump(0xfbb0a0, (const void*)&s_heroGraph);
  o.exe.patch_jump(0x3674a80, (const void*)&s_baseExit);
  o.exe.patch_jump(0x325e710, (const void*)&s_fxStop1);
  o.exe.patch_jump(0x325e700, (const void*)&s_fxStop2);
  o.exe.patch_jump(0x28cae60, (const void*)&s_releaseCls);
  o.exe.patch_jump(0x28cb150, (const void*)&s_restart);
  for (auto& f : s_lockVt) f = (void*)&std::abort;
  s_lockVt[0x58 / 8] = (void*)&s_unlock;
  auto o_init = o.fn<MSABI void (*)(void*)>(0x12ff520);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x12ff7a0);
  auto o_exit = o.fn<MSABI void (*)(void*, void*, void*)>(0x12ff6f0);
  auto o_event = o.fn<MSABI void (*)(void*, void*)>(0x1301e60);
  uint8_t& fxKeep = o.exe.ref<uint8_t>(0xb1f1a20);
  static void* rideVt[0x10];
  for (auto& f : rideVt) f = (void*)&std::abort;
  rideVt[0x68 / 8] = (void*)&s_rideVel;
  rideVt[0x70 / 8] = (void*)&s_rideSpeed;
  rideVt[0x78 / 8] = (void*)&s_rideBank;
  static void* rideObj[2] = {rideVt, nullptr};
  double& clockRef = o.exe.ref<double>(0xc10e6e0);
  auto o_vars = o.fn<MSABI void (*)(void*, uint8_t)>(0x1300360);
  auto o_message = o.fn<MSABI void (*)(void*, void*)>(0x12ff8e0);
  auto o_idle = o.fn<MSABI uint32_t (*)(void*)>(0x1300280);
  auto o_stop = o.fn<MSABI bool (*)(void*, float*)>(0x1300fb0);

  static void* procVt[0x40];
  for (auto& p : procVt) p = (void*)&std::abort;
  procVt[0xa0 / 8] = (void*)(o.exe.base + 0x12ffdb0);
  procVt[0xa8 / 8] = (void*)(o.exe.base + 0x1300280);
  procVt[0xb0 / 8] = (void*)(o.exe.base + 0x13002b0);
  procVt[0xb8 / 8] = (void*)(o.exe.base + 0x1300360);
  procVt[0xc0 / 8] = (void*)(o.exe.base + 0x1300e70);
  procVt[0xc8 / 8] = (void*)(o.exe.base + 0x1300fb0);
  procVt[0xd0 / 8] = (void*)(o.exe.base + 0x1301140);
  procVt[0xd8 / 8] = (void*)(o.exe.base + 0x1301250);
  procVt[0xe0 / 8] = (void*)(o.exe.base + 0x1301570);
  procVt[0xe8 / 8] = (void*)(o.exe.base + 0x1301740);
  procVt[0xf0 / 8] = (void*)(o.exe.base + 0x13019f0);
  procVt[0xf8 / 8] = (void*)&s_request;
  procVt[0x100 / 8] = (void*)&s_cfg;
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_cache, 0xf8, g_mover);
  put(g_cache, 0xd0, g_weapon);
  put(g_cache, 0x2c0, g_avoid);
  put(g_cache, 0x1f0, g_heroGraph);
  static void* cfgRootSlot = nullptr;
  put(g_cfgRoot, 0x48, &cfgRootSlot);
  put(g_cache, 0x80, g_cfgRoot);
  put(g_ride, 0x118, rideObj);
  static void* enumObj[8];
  enumObj[0x20 / 8] = g_enum;
  o.exe.ref<void*>(0x9e9ba70) = enumObj;
  for (int i = 0; i < kN; ++i) g_keyIdx[i] = uint8_t(i);

  const uint32_t clips[] = {0, 0, 0xccf0abb4, 0x6c5e4010, 0xafd5ec47, 0x11111111, 0x22222222};
  const uint32_t gaits[] = {0x588b006a, 0x33333333, 0x44444444, 0x55555555};
  auto pick = [&r](const auto& a) { return a[r.next() % std::size(a)]; };
  int requests = 0, randoms = 0, sounds = 0, moves = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunProc p;
    for (size_t j = 0; j < sizeof p; ++j) reinterpret_cast<uint8_t*>(&p)[j] = uint8_t(r.next());
    auto* pb = reinterpret_cast<uint8_t*>(&p);
    put(pb, 0, procVt);
    put(pb, 0x10, g_actor);
    put(pb, 0xf0, g_cache);
    p.clip = int32_t(pick(clips));
    p.prevClip = r.chance(40) ? p.clip : int32_t(pick(clips));
    p.idleAnim = r.chance(50) ? 0 : uint32_t(r.next());
    if (r.chance(50)) p.animRateScale = 0;
    if (r.chance(50)) p.prevAnimRateScale = 0;
    p.direction = r.chance(30) ? -1 : r.chance(80) ? int32_t(r.next() % 16) : int32_t(r.next() % kEnum);
    for (float* f : {&p.speed, &p.gaitSwitchAt, &p.minRate, &p.requestBlend, &p.leanWeight, &p.leanWeightVel,
                     &p.leanHold, &p.rideLean, &p.leanAngleVel})
      *f = val(r, -2, 4);
    p.leanAngle = val(r, -60, 60);
    p.sprinting = r.chance(60) ? 0 : uint8_t(r.next());
    if (r.chance(30)) p.gait = kGaitWalk;
    if (r.chance(30)) p.leanHold = r.uni(0, 0.02f);
    p.f13c = r.chance(40) ? -101.0f : r.chance(10) ? -100.0f : val(r, -150, 10);
    p.twist = r.chance(30) ? 0.5f : val(r, 0, 1);
    p.animGait = r.chance(30) ? 0 : int32_t(pick(gaits));
    p.animGaitSet = r.chance(50) ? -1 : int8_t(r.next() % kEnum);
    p.gait = r.chance(30) ? -1 : int32_t(r.next() % kEnum);
    p.forcedVariant = r.chance(70) ? -1 : int32_t(r.next() % 6);
    for (uint8_t* b : {&p.requested, &p.f17a, &p.f17f, &p.f181})
      if (r.chance(50)) *b = 0;
    c.variants = uint32_t(r.next() % 6);
    p.variant = r.chance(30) ? -1 : int32_t(r.next() % (c.variants + 1));
    for (auto& v : c.variant) {
      v.weight = r.chance(20) ? 0.0f : val(r, -0.5f, 3);
      v.repeat = r.chance(50) ? 0 : uint8_t(r.next());
    }
    std::memcpy(g_cfg + 0x10, &c.variants, 4);
    for (auto& e : g_enum) e = r.chance(70) ? pick(gaits) : uint32_t(r.next());

    c.animGaitVar = r.chance(80) ? pick(gaits) : uint32_t(r.next());
    c.modeVar = r.chance(50) ? 0x4655a8c0 : uint32_t(r.next());
    c.gaitVar = pick(gaits);
    c.layerHandle = uint32_t(r.next());
    c.hasLayer = r.chance(80), c.event = r.chance(50), c.weapon = r.chance(10);
    c.compA = r.chance(70), c.entity = r.chance(80), c.linkedGraph = r.chance(70), c.linkedInst = r.chance(70);
    c.twistInst = r.chance(50), c.fxComp = r.chance(70);
    for (bool& b : c.reqOk) b = r.chance(80);
    c.ride = r.chance(20);
    c.rideSpeed = val(r, 0, 10), c.rideBank = val(r, -2, 2);
    c.rideVel = {val(r, -10, 10), val(r, -10, 10), val(r, -10, 10)};
    for (int off : {0x58, 0x60}) {
      const float v = val(r, -1, 1);
      std::memcpy(g_ride + off, &v, 4);
    }
    if (r.chance(50)) c.rideVel = {c.rideSpeed * r.uni(0.5f, 1), r.uni(-1, 1), c.rideSpeed * r.uni(0, 0.5f)};
    for (auto& cfg : c.steer)
      for (int e = 0; e < 0x48 / 4; ++e) {
        // SpringStep's CRT exp / pow would reach the error handler with non-finite constants.
        const float v = e >= 0x30 / 4 && e < 0x40 / 4 ? -r.uni(0.5f, 30) : e < 0x30 / 4 ? val(r, -100, 100) : val(r, 0, 40);
        std::memcpy(cfg + 4 * e, &v, 4);
      }
    for (auto& row : c.xf.r) row = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    Vec3 facing{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    if (r.chance(10)) {  // |lean angle| equal to the target's
      const Vec3 fw{c.xf.r[2].x, c.xf.r[2].y, c.xf.r[2].z};
      const float t = float(sf(57.295776f) * AngleBetweenXZ(fw, facing));
      p.leanAngle = r.chance(50) ? t : -t;
    }
    std::memcpy(g_mover + 0x680, &facing, 12);
    c.dt = r.chance(3) ? 0.0f : r.uni(0, 0.05f), c.dur = val(r, 0, 2), c.time = val(r, 0, 2);
    if (r.chance(20)) c.time = c.dur - r.uni(0, 0.08f);
    if (r.chance(10)) c.time = float(sf(c.dur) - (sf(c.dt) + sf(0.015f)));
    c.phase = r.chance(10) ? val(r, -1, 1) : r.uni(-0.5f, 5);
    c.rootSpeed = val(r, 0, 8), c.tis = r.chance(30) ? r.uni(0, 0.2f) : val(r, 0, 3);
    c.stopComp = r.chance(80), c.stopDist = val(r, 0, 5);
    c.overridden = r.chance(30);
    c.overrideAnim = uint32_t(r.next());
    c.overrideStop = r.chance(50);
    c.overrideRate = val(r, 0, 2);
    procVt[0xa8 / 8] = c.overridden ? (void*)&s_virtualIdle : (void*)(o.exe.base + 0x1300280);
    procVt[0xc8 / 8] = c.overridden ? (void*)&s_virtualStop : (void*)(o.exe.base + 0x1300fb0);
    c.hasSlopeVar = r.chance(80), c.slopeVar = val(r, -60, 60), c.slopeRate = val(r, 0, 200);
    std::memcpy(g_shared + 0xd90, &c.slopeRate, 4);
    if (r.chance(50)) p.slopeInit = 0;
    p.motion = r.chance(10) ? Vec3{r.uni(-0.005f, 0.005f), r.uni(-0.005f, 0.005f), r.uni(-0.005f, 0.005f)}
                            : Vec3{val(r, -3, 3), val(r, -3, 3), val(r, -3, 3)};
    c.hasTurnVar = r.chance(80), c.turnVar = r.chance(10) ? val(r, -1000, 1000) : r.uni(-180, 180);
    for (int off : {0x2ec, 0x2f0, 0x2f4, 0x370, 0x374, 0x378}) {
      const float v = val(r, -1, 1);
      std::memcpy(g_mover + off, &v, 4);
    }
    g_mover[0x45f] = r.chance(50) ? 0 : uint8_t(r.next());
    const bool alongNormal = r.chance(5);
    c.rand = uint32_t(r.next());
    if (r.chance(5)) {  // the draw lands one step past the first variant's weight
      const uint32_t m = 1 + uint32_t(r.next() % 1000);
      c.variants = 2, p.variant = -1;
      c.variant[0].weight = float(m) * 0x1p-23f, c.variant[1].weight = 1.0f - c.variant[0].weight;
      c.rand = (2 * m + 1) << 8 | uint32_t(r.next() & 0xff);
      std::memcpy(g_cfg + 0x10, &c.variants, 4);
    }
    const double clock = double(r.uni(0, 100)) + 1e-9 * double(r.next() % 4000);
    if (r.chance(30)) p.gaitSwitchAt = float(clock) + (r.chance(50) ? 0.0f : r.uni(-0.2f, 0.2f));
    clockRef = clock;

    put(g_cache, 0x50, r.chance(3) ? nullptr : g_graph);
    const uint16_t w = r.chance(50) ? 0 : 1 + uint16_t(r.next() % 4);
    std::memcpy(g_actor + 0x88, &w, 2);
    const uint16_t we = r.chance(50) ? 0 : 1;
    std::memcpy(g_entity + 0x88, &we, 2);
    put(g_actor, 0, r.chance(20) ? nullptr : g_ent);
    const float scale = val(r, 0.5f, 2);
    std::memcpy(g_ent + 0x78, &scale, 4);
    const uint32_t layerCls = r.chance(25)   ? uint32_t(p.prevClip)
                              : r.chance(25) ? (p.idleAnim ? p.idleAnim : 0xdfaef7c8u)
                                             : uint32_t(r.next());
    std::memcpy(g_layerInst, &layerCls, 4);
    const uint32_t layerFlags = uint32_t(r.next());
    const float layerPhase = val(r, 0, 1), layerDur = val(r, 0, 3);
    std::memcpy(g_layerInst + 4, &layerFlags, 4);
    std::memcpy(g_layerInst + 0x3f4, &layerPhase, 4);
    std::memcpy(g_layerInst + 0x400, &layerDur, 4);
    const uint32_t avoidFlags = uint32_t(r.next());
    std::memcpy(g_avoid + 0x174, &avoidFlags, 4);
    const bool slow = r.chance(15);
    for (int off : {0x2d4, 0x2d8, 0x2dc, 0x2e0, 0x2e4, 0x2e8, 0x304, 0x308, 0x30c, 0x3c4, 0x3c8, 0x3cc}) {
      const float v = slow ? r.uni(-0.0006f, 0.0006f) : val(r, -3, 3);
      std::memcpy(g_mover + off, &v, 4);
    }
    const float mt = r.chance(10) ? 0.0f : val(r, 0, 0.05f);
    std::memcpy(g_mover + 0x44c, &mt, 4);
    if (alongNormal && std::isfinite(mt) && mt > 0.0f) {  // the move nearly along the contact normal
      const Vec3 u = Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
      const float s = r.uni(0.02f, 1);
      const Vec3 d{mt * (u.x * s + r.uni(-0.001f, 0.001f)), mt * (u.y * s + r.uni(-0.001f, 0.001f)),
                   mt * (u.z * s + r.uni(-0.001f, 0.001f))};
      std::memcpy(g_mover + 0x370, &u, 12);
      std::memcpy(g_mover + 0x2d4, &d, 12);
      std::memset(g_mover + 0x304, 0, 12);
      std::memset(g_mover + 0x3c4, 0, 12);
      g_mover[0x45f] = 1;
    }
    for (int j = 0; j < kInst; ++j)
      for (int b = 0; b < kInstSize; ++b) g_inst[0][j][b] = g_inst[1][j][b] = uint8_t(r.next());
    const uint8_t force = r.chance(50) ? 0 : uint8_t(r.next());

    enum Mode { kMessage, kGraph, kInit, kEnter, kExit, kEvent } mode;
    const int m20 = int(r.next() % 20);
    mode = m20 < 8 ? kMessage : m20 < 13 ? kGraph : m20 < 15 ? kInit : m20 < 18 ? kEnter : m20 < 19 ? kExit : kEvent;
    for (auto& b : g_data) b = uint8_t(r.next());
    g_data[0x45] = r.chance(50) ? 0xff : uint8_t(r.next() % kEnum);
    for (auto& b : g_event) b = uint8_t(r.next());
    for (int e = 0; e < 0x48 / 4; ++e) {
      const float v = val(r, 0, 10);
      std::memcpy(g_speedTable + 4 * e, &v, 4);
    }
    put(g_cache, 0x60, r.chance(20) ? nullptr : g_lockObj);
    put(g_cache, 0x98, r.chance(20) ? nullptr : g_camHint);
    put(g_cache, 0x2d8, r.chance(20) ? nullptr : g_stateTag);
    for (int j = 0; j < 4; ++j) g_camHint[0x6c + j] = uint8_t(r.next()), g_stateTag[0x240 + j] = uint8_t(r.next());
    uint8_t hint0[4], tag0[4];
    std::memcpy(hint0, g_camHint + 0x6c, 4), std::memcpy(tag0, g_stateTag + 0x240, 4);
    g_actorId = uint32_t(r.next());
    p.prevSprinting = r.chance(50) ? 0 : uint8_t(r.next());
    p.footFxAllowed = r.chance(30) ? 0 : uint8_t(r.next());
    p.footFx = r.chance(50) ? 0 : uint8_t(r.next());
    for (float* f : {&p.pitchRange, &p.yawRange, &p.headPitchMax, &p.headYawMax}) *f = val(r, 0.1f, 3.2f);
    for (int j = 0; j < kN; ++j) {
      c.present[j] = r.chance(j == 0 ? 85 : 75), c.fail[j] = r.chance(5);
      for (auto& b : c.value[j]) b = uint8_t(r.next());
      if (kSizes[j] == 1 && r.chance(50)) c.value[j][0] = 0;
    }
    auto setValue = [](int j, const auto& v) { std::memcpy(c.value[j], &v, sizeof v); };
    setValue(0, r.chance(10) ? Vec3{r.uni(-0.005f, 0.005f), r.uni(-0.005f, 0.005f), r.uni(-0.005f, 0.005f)}
                             : Vec3{val(r, -3, 3), val(r, -3, 3), val(r, -3, 3)});
    setValue(1, Vec3{val(r, -2, 2), val(r, -2, 2), val(r, -2, 2)});
    setValue(2, r.chance(40) ? -101.0f : r.chance(10) ? -100.0f : val(r, -150, 10));
    setValue(4, int32_t(pick(clips)));
    setValue(6, r.chance(30) ? -1 : r.chance(80) ? int32_t(r.next() % 16) : int32_t(r.next() % kEnum));
    setValue(7, r.chance(30) ? -1 : r.chance(70) ? int32_t(0x17 + r.next() % 3) : int32_t(r.next() % kEnum));
    for (int j : {3, 15, 16}) setValue(j, val(r, -4, 4));
    setValue(14, r.chance(30) ? 0.5f : val(r, 0, 1));
    c.local = r.chance(70), c.fxKeep = r.chance(50);
    fxKeep = c.fxKeep;
    c.headYaw = val(r, -2, 2), c.headPitch = val(r, -1, 1);
    put(g_cache, 0x318, r.chance(20) ? nullptr : g_fx);
    for (int j = 0; j < 12; ++j) g_mover[0x5c8 + j] = uint8_t(r.next());
    for (int j = 0; j < 4; ++j) g_fx[0x78 + j] = uint8_t(r.next());
    uint8_t mover0[12], fx0[4];
    std::memcpy(mover0, g_mover + 0x5c8, 12), std::memcpy(fx0, g_fx + 0x78, 4);

    alignas(16) RunProc ex = p;
    g_proc = reinterpret_cast<uint8_t*>(&ex);
    g_side = 0, c.req = 0;
    c.log.clear();
    switch (mode) {
      case kMessage: o_message(&ex, g_msg); break;
      case kGraph: o_vars(&ex, force); break;
      case kInit: o_init(&ex); break;
      case kEnter: o_enter(&ex, g_data); break;
      case kExit: o_exit(&ex, g_data, g_data); break;
      case kEvent: o_event(&ex, g_event); break;
    }
    const uint32_t exeIdle = o_idle(&ex);
    const std::vector<uint8_t> exeLog = c.log;
    uint8_t exeMover[12], exeFx[4];
    std::memcpy(exeMover, g_mover + 0x5c8, 12), std::memcpy(exeFx, g_fx + 0x78, 4);
    std::memcpy(g_mover + 0x5c8, mover0, 12), std::memcpy(g_fx + 0x78, fx0, 4);
    uint8_t exeHint[4], exeTag[4];
    std::memcpy(exeHint, g_camHint + 0x6c, 4), std::memcpy(exeTag, g_stateTag + 0x240, 4);
    std::memcpy(g_camHint + 0x6c, hint0, 4), std::memcpy(g_stateTag + 0x240, tag0, 4);

    g_proc = reinterpret_cast<uint8_t*>(&p);
    g_side = 1, c.req = 0;
    c.log.clear();
    Env env;
    auto& mover = *reinterpret_cast<mover::MoverStandard*>(g_mover);
    switch (mode) {
      case kMessage: RunProcMessage(p, mover, clock, env); break;
      case kGraph: RunProcGraphVars(p, force != 0, mover, clock, env); break;
      case kInit: RunProcInit(p, env); break;
      case kEnter: {
        RunEnterData in{};
        std::memcpy(&in.idleAnim, g_data + 0x2f, 4);
        in.gaitIndex = int8_t(g_data[0x45]);
        std::memcpy(&in.flags, g_data + 0x46, 2);
        RunProcEnter(p, mover, clock, in, env);
        break;
      }
      case kExit: RunProcExit(p, env); break;
      case kEvent: {
        uint32_t layer;
        std::memcpy(&layer, g_event + 0x138, 4);
        RunProcEvent(layer, env);
        break;
      }
    }
    const uint32_t avoidFlagsNow = env.AvoidFlags();
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p}, {reinterpret_cast<const uint8_t*>(&ex), sizeof ex},
               "processor", i);
    k.eq_bytes({&g_inst[1][0][0], sizeof g_inst[1]}, {&g_inst[0][0][0], sizeof g_inst[0]}, "instances", i);
    k.eq_bytes({g_mover + 0x5c8, 12}, {exeMover, 12}, "mover facing rates", i);
    k.eq_bytes({g_fx + 0x78, 4}, {exeFx, 4}, "foot fx +0x78", i);
    k.eq_bytes({g_camHint + 0x6c, 4}, {exeHint, 4}, "camera hint", i);
    k.eq_bytes({g_stateTag + 0x240, 4}, {exeTag, 4}, "state tag", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    k.eq_u32(RunProcIdleAnim(p, avoidFlagsNow), exeIdle, "idle anim", i);
    float exeRate = val(r, -1, 2), portRate = exeRate;
    const bool nullRate = r.chance(10);
    g_proc = reinterpret_cast<uint8_t*>(&ex), g_side = 0;
    const bool exeStop = o_stop(&ex, nullRate ? nullptr : &exeRate);
    g_proc = reinterpret_cast<uint8_t*>(&p), g_side = 1;
    const bool portStop = RunProcStopRate(p, nullRate ? nullptr : &portRate, env);
    k.eq_u32(portStop, exeStop, "base stop rate return", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&portRate), 4},
               {reinterpret_cast<const uint8_t*>(&exeRate), 4}, "base stop rate output", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&p), sizeof p},
               {reinterpret_cast<const uint8_t*>(&ex), sizeof ex}, "base stop rate processor", i);
    for (size_t j = 0; j < exeLog.size(); j += 5) {
      requests += exeLog[j] == eRequest, randoms += exeLog[j] == eRandom;
      sounds += exeLog[j] == eSound, moves += exeLog[j] == eMove;
    }
  }
  std::fprintf(stderr, "request entries %d, random draws %d, clocks set %d, sound entries %d, move entries %d\n",
               requests, randoms, g_clocks, sounds, moves);
  return k.report();
}
