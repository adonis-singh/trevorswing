// Oracle test of the HeroStateBeamMove processor (port/state/beam_move_proc.cpp): vf11 0x120b720, OnEnter
// 0x120b7f0, OnExit 0x120b820, the graph message vf16 0x120b8c0, the Local's message 0x120c410, clip play 0x120c860
// with the event fold 0x120bec0 (its event iterators stubbed; the pure getters AnimTime and GraphVarU unlogged, the
// exe also calls them without using the result), the rates 0x120ccd0, the update 0x120cc40 and vf24
// 0x120bb00 run in the exe on a fake processor, mover and anim instances; their engine calls go to stubs that answer
// and append to a call log, and the port's env appends the same records. Per case: the processor, mover, camera and
// instance bytes and the logs must match. Needs the game files.
//
//   state_beam_move_proc_oracle [cases]
#include <immintrin.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam_move_proc.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("");
      default: return uni(-range, range);
    }
  }
  template <class T, size_t N>
  T pick(const T (&a)[N]) { return a[next() % N]; }
};

enum Id {
  kBaseInit = 1, kQ115ca20, kBaseEnter, kHandIk, kAnimRemove, kBaseExit, kRead, kMoverMove, kGraphInt, kGraphReset,
  kTis, kPair, kSetVar, kSetFloat, kSetRate, kActorEvent, kF328e0, kRequest, kEvents, kRootSpeed,
  kBaseUpdate, kF3514aa0, kPhaseT, kInstance, kInstVar, kInstFlag
};
struct Call {
  int id;
  uint32_t a, b;
  float f;
  bool operator==(const Call& o) const { return id == o.id && a == o.a && b == o.b && !std::memcmp(&f, &o.f, 4); }
};
std::vector<Call> g_log;
void log(int id, uint32_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }
uint32_t hash(const void* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
  return h;
}
uint32_t U(float f) { return __builtin_bit_cast(uint32_t, f); }

const uint32_t kVars[] = {0xcb86ef8f, 0xb37847ee, 0x7a248ff0, 0x8011f4c8, 0xfaf1bd0,
                          0xbcb74ebf, 0x419f8944, 0x860eb7a1, 0x16753237, 0x5263ab89};
constexpr int kNumVars = sizeof kVars / sizeof kVars[0];
struct Var {
  bool present, readable;
  uint8_t bytes[12];
};

struct Answers {
  Var vars[kNumVars];
  int32_t graphInt;
  float tis, animTime, rootSpeed, phaseT;
  uint32_t varU;
  bool layer, req, instA, instB;
  int nEvents[2];
  BeamClipEvent events[2][4];
  int eventCursor, kindCursor;
} g_a;

alignas(16) uint8_t g_proc[0x1b8], g_actor[0x40], g_actorX[0x100], g_cache[0x300], g_graph[0x80], g_mover[0x700],
    g_cam[0x80], g_layerInst[0x420], g_reqInst[0x420], g_instA[0x420], g_instB[0x420], g_msgDef[0x20], g_msg[0x10],
    g_cacheD0[0x10], g_gaitObj[0x30], g_list[8 * 0x20];
int32_t g_gaitTbl[8];
uint8_t g_varIdx[kNumVars];
void* g_iterVt[0x20];

void need(bool ok) {
  if (!ok) std::abort();
}
BeamMoveProc& P() { return *reinterpret_cast<BeamMoveProc*>(g_proc); }
int varSlot(uint32_t h) {
  for (int i = 0; i < kNumVars; i++)
    if (kVars[i] == h) return i;
  return -1;
}
bool readVar(uint32_t h, void* out, uint32_t size) {
  const int i = varSlot(h);
  need(i >= 0);
  if (!g_a.vars[i].present) return false;
  log(kRead, h, size);
  if (!g_a.vars[i].readable) return false;
  std::memcpy(out, g_a.vars[i].bytes, size);
  return true;
}
int events(uint32_t tag, uint32_t kind) {
  const int k = tag == 0x305e5717 ? 0 : 1;
  need(kind == (k ? 2u : 4u));
  log(kEvents, tag, uint32_t(g_a.nEvents[k]));
  return k;
}

// exe stubs
MSABI void s_baseInit(const void* p) {
  need(p == g_proc);
  log(kBaseInit);
}
MSABI void s_q115ca20(const void* c, uint8_t v) {
  need(c == g_cacheD0);
  log(kQ115ca20, v);
}
MSABI void s_baseEnter(const void* p, const void* req) {
  need(p == g_proc && req);
  log(kBaseEnter);
}
MSABI void s_handIk(const void* p) {
  need(p == g_proc);
  log(kHandIk);
}
MSABI void s_animRemove(const void* g, uint32_t h) {
  need(g == g_graph);
  log(kAnimRemove, h);
}
MSABI void s_baseExit(const void* p) {
  need(p == g_proc);
  log(kBaseExit);
}
MSABI const uint8_t* s_varIndex(const uint8_t* def, uint32_t h) {
  need(def == g_msgDef + 0x10);
  const int i = varSlot(h);
  need(i >= 0);
  return g_a.vars[i].present ? &g_varIdx[i] : nullptr;
}
MSABI bool s_varRead(const void* msg, uint8_t idx, void* out, uint32_t size) {
  need(msg == g_msg && idx < kNumVars);
  log(kRead, kVars[idx], size);
  if (!g_a.vars[idx].readable) return false;
  std::memcpy(out, g_a.vars[idx].bytes, size);
  return true;
}
MSABI void s_moverMove(const void* m, const Vec3* move, const Vec3* facing, uint8_t turn, uint8_t z) {
  need(m == g_mover && !z);
  log(kMoverMove, hash(move, 12), hash(facing, 12) ^ turn);
}
MSABI uint32_t* s_handle(const void* at, uint32_t* out, uint32_t z) {
  need(at == g_graph + 0x70 && !z);
  *out = 77;
  return out;
}
MSABI const void* s_lookup(const void* cls, uint32_t id) {
  need(cls == ts::Oracle::get().exe.at(0xba9da60));
  if (id == 77) return g_a.layer ? g_layerInst : nullptr;
  need(id == 88);
  return g_a.req ? g_reqInst : nullptr;
}
MSABI void s_graphInt(const void* at, int32_t* v, uint32_t h, uint32_t r9) {
  need(at == g_graph + 0x70 && !r9 && *v == 0);
  log(kGraphInt, h);
  *v = g_a.graphInt;
}
MSABI void s_graphReset(const void* g, uint32_t z) {
  need(g == g_graph && !z);
  log(kGraphReset);
}
MSABI float s_tis(const void* p) {
  need(p == g_proc);
  log(kTis);
  return g_a.tis;
}
MSABI uint32_t s_varU(const void* g, uint32_t h) {
  need(g == g_graph && h == 0xe2e03384);
  return g_a.varU;
}
MSABI void s_pair(const void* g, uint32_t h, uint32_t to, uint32_t from) {
  need(g == g_graph);
  log(kPair, h, to ^ (from << 8));
}
MSABI float s_animTime(const void* g, uint32_t z) {
  need(g == g_graph && !z);
  return g_a.animTime;
}
MSABI float s_junk(const void* g, uint32_t) {
  need(g == g_graph);
  return 0.0f;
}
MSABI void s_setVar(const void* g, uint32_t h, int32_t v) {
  need(g == g_graph);
  log(kSetVar, h, uint32_t(v));
}
MSABI void s_setFloat(const void* g, uint32_t h, float v) {
  need(g == g_graph);
  log(kSetFloat, h, 0, v);
}
MSABI void s_setRate(const void* g, float r, uint32_t z) {
  need(g == g_graph && !z);
  log(kSetRate, 0, 0, r);
}
MSABI void s_actorEvent(const void* a) {
  need(a == g_actor);
  log(kActorEvent);
}
MSABI void s_f328e0(const void* a, const void* g) {
  need(a == g_actor && g == g_graph);
  log(kF328e0);
}
MSABI uint32_t* s_request(const void* g, uint32_t* h, uint32_t clip, uint32_t z, float rate, uint64_t z2) {
  need(g == g_graph && !z && rate == -1.0f && !z2);
  log(kRequest, clip);
  *h = 88;
  return h;
}
MSABI uint32_t s_events(const void* inst, void** list, const void*, float, float t, uint32_t tag, uint64_t a,
                        uint64_t b, uint32_t kind) {
  need(inst == g_reqInst && !a && !b && U(t) == U(*reinterpret_cast<const float*>(g_reqInst + 0x400)));
  const int k = events(tag, kind);
  for (int i = 0; i < g_a.nEvents[k]; i++) {
    std::memset(g_list + 0x20 * i, 0, 8);
    std::memcpy(g_list + 0x20 * i + 8, &g_a.events[k][i].t, 4);
  }
  *list = g_list;
  g_a.eventCursor = k;
  g_a.kindCursor = 0;
  return uint32_t(g_a.nEvents[k]);
}
MSABI uint64_t s_iterVf(void*) { return 0; }
void iterCtor(uint8_t* obj, size_t kindAt) {
  void* vt = g_iterVt;
  std::memcpy(obj, &vt, 8);
  std::memcpy(obj + kindAt, &g_a.events[g_a.eventCursor][g_a.kindCursor++].kind, 4);
}
MSABI void* s_iter305(uint8_t* obj) {
  iterCtor(obj, 0x138);
  return obj;
}
MSABI void* s_iter372(uint8_t* obj) {
  iterCtor(obj, 0x144);
  return obj;
}
MSABI void s_nop(void*) {}
MSABI float s_rootSpeed(const void* g) {
  need(g == g_graph);
  log(kRootSpeed);
  return g_a.rootSpeed;
}
MSABI void s_baseUpdate(const void* p, float dt) {
  need(p == g_proc);
  log(kBaseUpdate, 0, 0, dt);
}
MSABI void s_f3514aa0(const void* m) {
  need(m == g_mover);
  log(kF3514aa0);
}
MSABI float s_phaseT(const void* p, uint32_t z) {
  need(p == g_proc && !z);
  log(kPhaseT);
  return g_a.phaseT;
}
MSABI const void* s_instance(const void* g, uint32_t h) {
  need(g == g_graph && (h == 0x184c2554 || h == 0x6908b4a));
  log(kInstance, h);
  if (h == 0x184c2554) return g_a.instA ? g_instA : nullptr;
  return g_a.instB ? g_instB : nullptr;
}
MSABI void s_instVar(const void* inst, uint32_t h, uint8_t on) {
  need(inst == g_layerInst);
  log(kInstVar, h, on);
}
MSABI void s_instFlag(const void* inst, uint32_t h, uint8_t on) {
  need(inst == g_layerInst);
  log(kInstFlag, h, on);
}

uint8_t* mover() { return *reinterpret_cast<uint8_t**>(g_cache + 0xf8); }
uint8_t* camera() { return *reinterpret_cast<uint8_t**>(g_cache + 0x98); }

struct PortProc final : BeamMoveProcEnv {
  void BaseInit() override { log(kBaseInit); }
  void MoverBit2(bool on) override {
    uint8_t* m = mover();
    if (!m) return;
    uint32_t f;
    std::memcpy(&f, m + 0x154, 4);
    f = on ? f | 4 : f & ~4u;
    std::memcpy(m + 0x154, &f, 4);
  }
  void Q115ca20(uint8_t v) override { log(kQ115ca20, v); }
  void CameraHint(uint32_t h) override {
    if (camera()) std::memcpy(camera() + 0x6c, &h, 4);
  }
  void BaseEnter() override { log(kBaseEnter); }
  void HandIk() override { log(kHandIk); }
  void AnimRemove(uint32_t h) override { log(kAnimRemove, h); }
  void BaseExit() override { log(kBaseExit); }
  bool Read(uint32_t h, void* out, uint32_t size) override { return readVar(h, out, size); }
  Vec3 MoverFacing() override {
    Vec3 v;
    std::memcpy(&v, mover() + 0x680, 12);
    return v;
  }
  void MoverMove(const Vec3& move, const Vec3& facing, uint8_t turn) override {
    log(kMoverMove, hash(&move, 12), hash(&facing, 12) ^ turn);
  }
  uint32_t LayerClass() override {
    uint32_t c = 0;
    if (g_a.layer) std::memcpy(&c, g_layerInst, 4);
    return c;
  }
  int32_t GraphInt(uint32_t h) override {
    log(kGraphInt, h);
    return g_a.graphInt;
  }
  void GraphReset() override { log(kGraphReset); }
  double Clock() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e0); }
  float TimeInState() override {
    log(kTis);
    return g_a.tis;
  }
  uint32_t GraphVarU(uint32_t h) override {
    need(h == 0xe2e03384);
    return g_a.varU;
  }
  uint32_t GaitState(int32_t gait) override { return uint32_t(g_gaitTbl[gait]); }
  void GraphPair(uint32_t h, uint32_t to, uint32_t from) override { log(kPair, h, to ^ (from << 8)); }
  float AnimTime() override { return g_a.animTime; }
  void SetGraphVar(uint32_t h, int32_t v) override { log(kSetVar, h, uint32_t(v)); }
  void SetGraphFloat(uint32_t h, float v) override { log(kSetFloat, h, 0, v); }
  void SetAnimRate(float r) override { log(kSetRate, 0, 0, r); }
  void ActorEvent() override { log(kActorEvent); }
  void ActorF328e0() override { log(kF328e0); }
  uint64_t RequestClip(uint32_t clip) override {
    log(kRequest, clip);
    return g_a.req ? uint64_t(uintptr_t(g_reqInst)) : 0;
  }
  int ClipEvents(uint64_t inst, uint32_t tag, uint32_t kind, BeamClipEvent* out, int max) override {
    need(inst == uint64_t(uintptr_t(g_reqInst)));
    const int k = events(tag, kind);
    need(g_a.nEvents[k] <= max);
    std::memcpy(out, g_a.events[k], sizeof(BeamClipEvent) * g_a.nEvents[k]);
    return g_a.nEvents[k];
  }
  bool InstanceLooping(uint64_t inst) override { return reinterpret_cast<const uint8_t*>(inst)[4] & 4; }
  void InstancePhase(uint64_t inst, uint16_t loops, float phase) override {
    uint8_t* i = reinterpret_cast<uint8_t*>(inst);
    std::memcpy(i + 0x3fc, &loops, 2);
    i[8] |= 1;
    std::memcpy(i + 0x3f4, &phase, 4);
    std::memcpy(i + 0x3f0, &phase, 4);
  }
  float RootSpeed() override {
    log(kRootSpeed);
    return g_a.rootSpeed;
  }
  float Dt() override {
    float s;
    std::memcpy(&s, g_proc + 0x18, 4);
    return float(ts::Oracle::get().exe.ref<double>(0xc10e6e8)) * s;
  }
  void BaseUpdate(float dt) override { log(kBaseUpdate, 0, 0, dt); }
  bool MoverF150() override { return mover()[0x150]; }
  void MoverF3514aa0() override { log(kF3514aa0); }
  float TimeInPhase() override {
    log(kPhaseT);
    return g_a.phaseT;
  }
  uint64_t Instance(uint32_t h) override {
    log(kInstance, h);
    if (h == 0x184c2554) return g_a.instA ? uint64_t(uintptr_t(g_instA)) : 0;
    return g_a.instB ? uint64_t(uintptr_t(g_instB)) : 0;
  }
  float InstanceTime(uint64_t inst) override {
    const uint8_t* i = reinterpret_cast<const uint8_t*>(inst);
    float len, phase;
    std::memcpy(&len, i + 0x400, 4);
    std::memcpy(&phase, i + 0x3f4, 4);
    return len * phase;
  }
  void InstanceRate(uint64_t inst, float r) override {
    uint8_t* i = reinterpret_cast<uint8_t*>(inst);
    i[8] |= 1;
    std::memcpy(i + 0x404, &r, 4);
  }
  uint64_t LayerInstance() override { return g_a.layer ? uint64_t(uintptr_t(g_layerInst)) : 0; }
  void InstanceVar(uint64_t, uint32_t h, bool on) override { log(kInstVar, h, on); }
  void InstanceFlag(uint64_t, uint32_t h, bool on) override { log(kInstFlag, h, on); }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

struct Snapshot {
  uint8_t proc[sizeof g_proc], mover[sizeof g_mover], cam[sizeof g_cam], req[sizeof g_reqInst], a[sizeof g_instA],
      b[sizeof g_instB];
  void save() {
    std::memcpy(proc, g_proc, sizeof proc);
    std::memcpy(mover, g_mover, sizeof mover);
    std::memcpy(cam, g_cam, sizeof cam);
    std::memcpy(req, g_reqInst, sizeof req);
    std::memcpy(a, g_instA, sizeof a);
    std::memcpy(b, g_instB, sizeof b);
  }
  void load() const {
    std::memcpy(g_proc, proc, sizeof proc);
    std::memcpy(g_mover, mover, sizeof mover);
    std::memcpy(g_cam, cam, sizeof cam);
    std::memcpy(g_reqInst, req, sizeof req);
    std::memcpy(g_instA, a, sizeof a);
    std::memcpy(g_instB, b, sizeof b);
  }
  bool operator==(const Snapshot& o) const { return !std::memcmp(this, &o, sizeof *this); }
};

const uint32_t kClips[] = {0, 0, 0x38f6e792, 0x3311fa8, 0x89e39b11, 0xc3cac8ca, 0x1234567};

void randomVarBytes(Rng& r, int i, uint8_t* b) {
  for (int k = 0; k < 12; k++) b[k] = uint8_t(r.next());
  const uint32_t h = kVars[i];
  int32_t v;
  float f;
  switch (h) {
    case 0x8011f4c8: v = int32_t(r.next() % 9) - 1; std::memcpy(b, &v, 4); break;
    case 0xfaf1bd0: v = int32_t(r.pick(kClips)); std::memcpy(b, &v, 4); break;
    case 0xbcb74ebf: v = int32_t(r.next() % 5) - 1; std::memcpy(b, &v, 4); break;
    case 0x419f8944: case 0x16753237: f = r.chance(5) ? r.any(5) : r.uni(-5, 5); std::memcpy(b, &f, 4); break;
    case 0x7a248ff0: case 0x860eb7a1: case 0x5263ab89: b[0] = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next()); break;
    default: {
      for (int k = 0; k < 3; k++) {
        f = r.chance(3) ? r.any(1) : r.uni(-1, 1);
        std::memcpy(b + 4 * k, &f, 4);
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x1202d00, (const void*)&s_baseInit);
  o.exe.patch_jump(0x115ca20, (const void*)&s_q115ca20);
  o.exe.patch_jump(0x1202d90, (const void*)&s_baseEnter);
  o.exe.patch_jump(0x12031f0, (const void*)&s_handIk);
  o.exe.patch_jump(0x28cae60, (const void*)&s_animRemove);
  o.exe.patch_jump(0x1202e50, (const void*)&s_baseExit);
  o.exe.patch_jump(0x3093b20, (const void*)&s_varIndex);
  o.exe.patch_jump(0x35051c0, (const void*)&s_varRead);
  o.exe.patch_jump(0x35145b0, (const void*)&s_moverMove);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28d2a10, (const void*)&s_graphInt);
  o.exe.patch_jump(0x28cb150, (const void*)&s_graphReset);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x28cc260, (const void*)&s_varU);
  o.exe.patch_jump(0x28ce990, (const void*)&s_pair);
  o.exe.patch_jump(0x28cc750, (const void*)&s_animTime);
  o.exe.patch_jump(0x28cc330, (const void*)&s_junk);
  o.exe.patch_jump(0x28cb8c0, (const void*)&s_junk);
  o.exe.patch_jump(0x28ceaf0, (const void*)&s_setVar);
  o.exe.patch_jump(0x28cebc0, (const void*)&s_setFloat);
  o.exe.patch_jump(0x28ce590, (const void*)&s_setRate);
  o.exe.patch_jump(0xf2f3e0, (const void*)&s_actorEvent);
  o.exe.patch_jump(0xf328e0, (const void*)&s_f328e0);
  o.exe.patch_jump(0x28c7080, (const void*)&s_request);
  o.exe.patch_jump(0x28d7820, (const void*)&s_events);
  o.exe.patch_jump(0x23cbe90, (const void*)&s_iter305);
  o.exe.patch_jump(0x20dd3e0, (const void*)&s_iter372);
  for (uint64_t a : {0x23dc150ull, 0x23cdd20ull, 0x20ecc70ull, 0x20df430ull}) o.exe.patch_jump(a, (const void*)&s_nop);
  o.exe.patch_jump(0x28cc530, (const void*)&s_rootSpeed);
  o.exe.patch_jump(0x1218f10, (const void*)&s_baseUpdate);
  o.exe.patch_jump(0x3514aa0, (const void*)&s_f3514aa0);
  o.exe.patch_jump(0x3673d20, (const void*)&s_phaseT);
  o.exe.patch_jump(0x28cc1a0, (const void*)&s_instance);
  o.exe.patch_jump(0x28db0d0, (const void*)&s_instVar);
  o.exe.patch_jump(0x28daca0, (const void*)&s_instFlag);
  for (void*& v : g_iterVt) v = (void*)&s_iterVf;
  for (int i = 0; i < kNumVars; i++) g_varIdx[i] = uint8_t(i);
  put(g_msg, g_msgDef);
  put(g_cache + 0x50, g_graph);
  put(g_cache + 0xd0, g_cacheD0);
  put(g_actor, g_actorX);
  put(g_gaitObj + 0x20, g_gaitTbl);
  o.exe.ref<void*>(0x9e9ba70) = g_gaitObj;
  double& clock = o.exe.ref<double>(0xc10e6e0);
  double& frameDt = o.exe.ref<double>(0xc10e6e8);
  const auto initFn = o.fn<MSABI void (*)(void*)>(0x120b720);
  const auto enterFn = o.fn<MSABI void (*)(void*, const void*)>(0x120b7f0);
  const auto exitFn = o.fn<MSABI void (*)(void*, uint64_t, uint64_t)>(0x120b820);
  const auto graphMsgFn = o.fn<MSABI void (*)(void*, const void*)>(0x120b8c0);
  const auto msgFn = o.fn<MSABI void (*)(void*, const void*)>(0x120c410);
  const auto playFn = o.fn<MSABI void (*)(void*, uint8_t)>(0x120c860);
  const auto ratesFn = o.fn<MSABI void (*)(void*)>(0x120ccd0);
  const auto updateFn = o.fn<MSABI void (*)(void*, float)>(0x120cc40);
  const auto vf24Fn = o.fn<MSABI void (*)(void*)>(0x120bb00);
  const auto stopClipFn = o.fn<MSABI int32_t (*)(void*)>(0x120c230);
  const char* const names[] = {"init", "enter", "exit", "graph message", "message", "play", "rates", "update", "vf24", "stop clip"};
  BeamMoveProc& p = P();
  Rng r(1);
  long failed = 0, ops[10] = {}, requests = 0, pairs = 0, moves = 0, landings = 0;
  for (long n = 0; n < cases; n++) {
    for (uint8_t& x : g_proc) x = uint8_t(r.next());
    put(g_proc + 0x10, g_actor);
    put(g_proc + 0xf0, g_cache);
    {
      const float scale = r.chance(10) ? 1.0f : r.uni(0.0f, 2.0f);
      std::memcpy(g_proc + 0x18, &scale, 4);
    }
    for (uint8_t& x : g_mover) x = uint8_t(r.next());
    for (uint8_t& x : g_cam) x = uint8_t(r.next());
    for (uint8_t* b : {g_layerInst, g_reqInst, g_instA, g_instB})
      for (size_t i = 0; i < 0x420; i++) b[i] = uint8_t(r.next());
    for (uint8_t* inst : {g_instA, g_instB}) {
      const float len = r.uni(0.0f, 2.0f), ph = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
      std::memcpy(inst + 0x400, &len, 4);
      std::memcpy(inst + 0x3f4, &ph, 4);
    }
    if (r.chance(5)) {
      const float len = 1.0f, ph = 0.4f;
      std::memcpy(g_instA + 0x400, &len, 4);
      std::memcpy(g_instA + 0x3f4, &ph, 4);
    }
    {
      const float len = r.uni(0.0f, 3.0f);
      std::memcpy(g_reqInst + 0x400, &len, 4);
    }
    g_mover[0x150] = r.chance(70) ? 0 : 1;
    put(g_cache + 0xf8, g_mover);
    put(g_cache + 0x98, r.chance(80) ? g_cam : nullptr);
    p.clip = int32_t(r.pick(kClips));
    const uint32_t resolved = p.clip ? uint32_t(p.clip) : 0xc3cac8ca;
    p.played = r.chance(40) ? resolved : r.pick(kClips);
    if (r.chance(20)) p.played = 0x3311fa8;
    p.variant = int32_t(r.next() % 5) - 1;
    p.playedVariant = int32_t(r.next() % 4);
    p.gait = int32_t(r.next() % 9) - 1;
    for (int32_t& g : g_gaitTbl) g = int32_t(1 + r.next() % 3);
    g_a.varU = uint32_t(1 + r.next() % 3);
    clock = r.uni(0.0f, 1000.0f);
    p.gaitHold = r.chance(10) ? float(clock) : r.chance(50) ? float(clock) + r.uni(-0.3f, 0.3f) : r.uni(0.0f, 1000.0f);
    p.started = r.chance(70) ? 1 : 0;
    p.turnStart = r.chance(50) ? 0 : 1;
    p.turnFrom = r.chance(10) ? r.any(1) : r.chance(30) ? -1.0f : r.uni(0.0f, 1.0f);
    p.turnTo = r.chance(10) ? r.any(1) : r.chance(30) ? 1e30f : r.uni(0.0f, 1.0f);
    p.speed = r.chance(5) ? r.any(5) : r.uni(-5.0f, 5.0f);
    p.rateNow = r.chance(5) ? r.any(2) : r.chance(30) ? -1.0f : r.uni(0.0f, 2.0f);
    p.landTime = r.chance(5) ? r.any(1) : r.chance(30) ? 1e30f : r.chance(20) ? -1.0f : r.uni(0.0f, 1.0f);
    p.noHandIk = r.chance(50) ? 0 : 1;
    frameDt = r.chance(5) ? 0.0 : double(r.uni(0.001f, 0.05f)) + double(r.uni(0.0f, 1.0f)) * 1e-9;
    for (int i = 0; i < kNumVars; i++) {
      g_a.vars[i].present = r.chance(85);
      g_a.vars[i].readable = r.chance(90);
      randomVarBytes(r, i, g_a.vars[i].bytes);
    }
    if (r.chance(40)) {
      uint32_t c;
      std::memcpy(&c, g_a.vars[4].bytes, 4);
      if (!c) c = 0xc3cac8ca;
      std::memcpy(g_layerInst, &c, 4);
    }
    g_a.graphInt = int32_t(r.next() % 4);
    g_a.tis = r.chance(5) ? r.any(1) : r.chance(30) ? r.uni(0.09f, 0.11f) : r.uni(0.0f, 1.0f);
    if (r.chance(3)) g_a.tis = 0.101f;
    g_a.animTime = r.chance(2) ? INFINITY : r.chance(5) ? r.any(3) : r.chance(30) ? r.uni(0.0f, 1.0f) : r.uni(0.0f, 3.0f);
    g_a.rootSpeed = r.chance(5) ? r.any(3) : r.chance(10) ? 0.01f : r.uni(0.0f, 3.0f);
    g_a.phaseT = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.2f);
    p.steps[1] = r.chance(10) ? g_a.phaseT : r.chance(5) ? r.any(1) : r.uni(0.0f, 1.2f);
    g_a.layer = r.chance(80);
    g_a.req = r.chance(85);
    g_a.instA = r.chance(70);
    g_a.instB = r.chance(70);
    for (int k = 0; k < 2; k++) {
      g_a.nEvents[k] = int(r.next() % (k ? 3 : 5));
      for (BeamClipEvent& e : g_a.events[k]) {
        e.t = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
        e.kind = k ? int32_t(r.next() % 4) : int32_t(r.next() % 4);
      }
    }
    alignas(16) uint8_t req[0x50];
    for (uint8_t& x : req) x = uint8_t(r.next());
    req[0x42] = r.chance(50) ? 0 : 1;
    const int op = int(n % 10);
    if (op == 2 && r.chance(10)) put(g_cache + 0xf8, nullptr);
    const float dt = r.chance(5) ? 0.0f : r.uni(0.001f, 0.05f);
    const uint8_t restart = r.chance(50) ? 0 : 1;

    int32_t exeRet = 0, portRet = 0;
    Snapshot start;
    start.save();
    g_log.clear();
    switch (op) {
      case 0: initFn(g_proc); break;
      case 1: enterFn(g_proc, req); break;
      case 2: exitFn(g_proc, 0, 0); break;
      case 3: graphMsgFn(g_proc, g_msg); break;
      case 4: msgFn(g_proc, g_msg); break;
      case 5: playFn(g_proc, restart); break;
      case 6: ratesFn(g_proc); break;
      case 7: updateFn(g_proc, dt); break;
      case 8: vf24Fn(g_proc); break;
      case 9: exeRet = stopClipFn(g_proc); break;
    }
    const std::vector<Call> exeLog = g_log;
    Snapshot exe;
    exe.save();
    start.load();
    g_log.clear();
    PortProc env;
    switch (op) {
      case 0: BeamMoveProcInit(p, env); break;
      case 1: BeamMoveProcEnter(p, req[0x42], env); break;
      case 2: BeamMoveProcExit(p, env); break;
      case 3: BeamMoveProcGraphMessage(p, env); break;
      case 4: BeamMoveProcMessage(p, env); break;
      case 5: BeamMoveProcPlay(p, restart, env); break;
      case 6: BeamMoveProcRates(p, env); break;
      case 7: BeamMoveProcUpdate(p, dt, env); break;
      case 8: BeamMoveProcVf24(env); break;
      case 9: portRet = BeamMoveProcStopClip(p, env); break;
    }
    Snapshot port;
    port.save();
    ops[op]++;
    if (g_log != exeLog || !(port == exe) || exeRet != portRet) {
      if (failed++ < 8) {
        std::fprintf(stderr, "case %ld: %s, %zu vs %zu calls;", n, names[op], exeLog.size(), g_log.size());
        for (size_t i = 0; i < std::min(exeLog.size(), g_log.size()); i++)
          if (!(exeLog[i] == g_log[i])) {
            std::fprintf(stderr, " call %zu id %d/%d a %x/%x b %x/%x f %g/%g", i, exeLog[i].id, g_log[i].id,
                         exeLog[i].a, g_log[i].a, exeLog[i].b, g_log[i].b, exeLog[i].f, g_log[i].f);
            break;
          }
        for (size_t i = 0; i < sizeof exe.proc; i++)
          if (exe.proc[i] != port.proc[i]) std::fprintf(stderr, " proc+0x%zx %02x/%02x", i, exe.proc[i], port.proc[i]);
        std::fprintf(stderr, "%s%s%s%s%s\n", std::memcmp(exe.mover, port.mover, sizeof exe.mover) ? " mover" : "",
                     std::memcmp(exe.cam, port.cam, sizeof exe.cam) ? " cam" : "",
                     std::memcmp(exe.req, port.req, sizeof exe.req) ? " req" : "",
                     std::memcmp(exe.a, port.a, sizeof exe.a) ? " instA" : "",
                     std::memcmp(exe.b, port.b, sizeof exe.b) ? " instB" : "");
      }
      if (failed > 50) break;
    }
    for (const Call& c : g_log) {
      requests += c.id == kRequest;
      pairs += c.id == kPair;
      moves += c.id == kMoverMove;
      landings += c.id == kActorEvent;
    }
  }
  std::printf("state_beam_move_proc_oracle: %ld cases (init %ld, enter %ld, exit %ld, graph message %ld, message %ld, "
              "play %ld, rates %ld, update %ld, vf24 %ld, stop clip %ld); %ld clip requests, %ld gait changes, %ld mover moves, %ld "
              "actor events; %ld mismatches\n",
              cases, ops[0], ops[1], ops[2], ops[3], ops[4], ops[5], ops[6], ops[7], ops[8], ops[9], requests, pairs, moves,
              landings, failed);
  return failed ? 1 : 0;
}
