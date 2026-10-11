// Oracle test of port/melee/anim_impact.cpp's fire: the original AnimImpactEventManager fire 0xaf8cb0 of Spider-Man2.exe, which
// runs the no-target hit (gate 0xaf9be0, damage request 0xaf55e0), the impacts' target hits 0xaf61f0 and the nearest-impact search
// 0xaf7280, beside Component::Fire on random managers (0x1728 bytes) in a fake world.
// Real: 0xaf8cb0, 0xaf9be0, 0xaf55e0, 0xaf61f0, 0xaf7280 and the impact records' accessor 0x16eded0. Stubbed engine callees (each logs
// its arguments; the port's Env logs the same events in the same order, and the two logs must be equal): the graph lookups
// 0x29bd7b0 / 0x28cc1a0 / 0x28cc750, the component lookups 0x29bd860 / 0x29bea20, the synced manager's 0x36a0d30 / 0x36a0db0 /
// 0x36a0940 / 0x36a0c00 / 0x36a09c0 / 0x36a0970, 0x351f100, the attack-failed event (0x240f990, 0x2412170, 0x29ba890, 0x24116a0,
// 0x240fc00), the damage request (0x39ec8b0, 0x39ef690, 0x3425e70, 0xfb8d00, 0x3409b40, 0x39eee10, 0x39ec9d0), the joint position
// (0x2b16f60, 0x2b15fe0, 0x31151c0, 0x2b16f20, 0x2b15dc0), the target's nudges (0x42dee0, 0x5ea5b0, 0x3276d90, 0x3277300,
// 0x367f680), 0x1157e70, and the effects of an impact without a sync index (0x342a450, 0xaf6870, 0xaf6f70, 0xaf5510: the port
// throws "not ported" exactly when the original takes them). Pure lookups (handle to actor 0x28a8970, positions 0x378800 / 0x29ba760,
// handles 0x29ba730, the step 0x29ba820, the move 0xfbe2c0 and its state types 0xaf4e20 / 0xaf4f20 / 0xaf4ea0 / 0x699ec0) are
// answered from the world and not logged. Compared: the manager image after the call, the request bytes at every send, the logs.
// The special state type's branch (0xaea57d0) is not generated: its +0x28 is never positive or NaN (the port throws there).
// Usage: anim_impact_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "msm2/anim_impact.h"
#include "oracle.h"

using namespace msm2;
namespace ai = msm2::animimpact;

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
  float f(float scale, std::initializer_list<float> edges = {}) {
    const uint64_t k = next() % 40;
    if (k < 2) return 0.0f;
    if (k == 2) return -0.0f;
    if (k == 3) return __builtin_bit_cast(float, 0x7fc00000u);
    if (k == 4) return __builtin_bit_cast(float, 0xffc00000u | uint32_t(next() & 0x3fffff));
    if (k == 5) return chance(50) ? INFINITY : -INFINITY;
    if (k < 20 && edges.size()) {
      const float e = edges.begin()[next() % edges.size()];
      const int d = int(next() % 3) - 1;
      return d == 0 ? e : std::nextafter(e, d > 0 ? INFINITY : -INFINITY);
    }
    return uni(-scale, scale);
  }
  // Finite floats, with the edge values and signed zeros.
  float fin(float scale, std::initializer_list<float> edges = {}) {
    float v;
    do v = f(scale, edges); while (!std::isfinite(v));
    return v;
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

constexpr size_t kMgr = 0x1730;
alignas(16) uint8_t g_m[kMgr];
alignas(16) uint8_t g_hero[0x100], g_htf[0x100], g_tgt[3][0x100], g_ttf[3][0x100];
alignas(16) uint8_t g_sm[0x1000], g_graph48[16], g_graph50[16], g_node[0x420], g_data[12][0xf8], g_type[0x20], g_badType[0x20];
alignas(16) uint8_t g_stSynced[0x40], g_stSpecial[0x40], g_stT2[0x40], g_stC38[0x40], g_move[0x200];
alignas(16) uint8_t g_compB2[0x40], g_compB3[0x40], g_compBeh[3][0x40], g_compImp[3][0x40], g_objA[3][0x10], g_objB[3][0x10];
alignas(16) uint8_t g_mat1[0x40], g_mat2[0x40], g_point[0x40];
alignas(16) uint8_t g_req[ai::kRequestSize], g_exeReq[ai::kRequestSize], g_reqInit[ai::kRequestSize];
alignas(16) uint8_t g_tgtVt[3][0x40];
float g_hpos[3], g_defaultPos[3];
uint32_t g_hashes[64];
uint8_t g_jointTable[0x40];
uint64_t g_base;
uint32_t g_hid, g_tid[3];

struct World {
  bool hasMove, hasGraph48, hasGraph50, hasNode, hasSM, hasB2, hasB3, hasBeh[3], hasImp[3], hasA[3], hasB[3];
  bool syncA, syncB, g351, stSynced, stSpecial, stT2, stC38, j1, j3;
  float weight, layerTime, dt, dmgScale, offset[3][3], pointv[3], jointpos[3], clock;
  uint32_t part[4], dmgFlags, clockBits;
  uint64_t dmgBits;
} W;

struct Log {
  uint32_t id;
  uint64_t v[8];
  bool operator==(const Log& o) const { return id == o.id && std::memcmp(v, o.v, sizeof v) == 0; }
};
std::vector<Log> g_exeLog, g_portLog;
std::vector<Log>* g_log = &g_exeLog;
size_t g_exeSends = 0, g_portSends = 0;
bool g_exeEffects = false;
std::vector<std::vector<uint8_t>> g_exeReqs, g_portReqs;
enum : uint32_t {
  kLGraph, kLNode, kLLayer, kLFind, kLSyncA, kLSyncB, kLPart, kLPoint, kLOffset, kLWeight, kLG351, kLEvent, kLProp, kLMoveDmg, kLHitFx,
  kLSend, kLJ1, kLJ2, kLMul, kLJ3, kLJ4, kLSpecial, kLVf20, kLTarget, kLBeh1, kLBeh2, kLImp, kLEffect, kLTable
};
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0, uint64_t e = 0, uint64_t f = 0, uint64_t g = 0,
       uint64_t h = 0) {
  g_log->push_back({id, {a, b, c, d, e, f, g, h}});
}
uint64_t fnv(const uint8_t* p, size_t n) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (size_t i = 0; i < n; i++) h = (h ^ p[i]) * 0x100000001b3ull;
  return h;
}
// A float as logged: every NaN is one value. Which of two NaN operands an SSE operation returns is the instruction's operand order,
// which the compiler is free to commute, so the NaN's sign and payload are not compared (no NaN occurs in the game's values).
uint64_t fb(float v) { return v != v ? 0x7fc00000u : __builtin_bit_cast(uint32_t, v); }

// ---- the world's pure answers
uint8_t* ActorOf(uint32_t h) {
  if (h == 0) return nullptr;
  if (h == g_hid) return g_hero;
  for (int k = 0; k < 3; k++)
    if (h == g_tid[k]) return g_tgt[k];
  return nullptr;
}
int ActorIndex(const uint8_t* a) {  // -1 the hero
  for (int k = 0; k < 3; k++)
    if (a == g_tgt[k]) return k;
  return -1;
}
const float* PosOf(const uint8_t* actor) {
  const uint8_t* tf = get<const uint8_t*>(actor, 0);
  return tf ? reinterpret_cast<const float*>(tf + 0x30) : g_defaultPos;
}
const uint8_t* ComponentOf(const uint8_t* actor, uint32_t cls) {
  const int k = ActorIndex(actor);
  if (k < 0) {
    if (cls == 0xc24eb60) return W.hasSM ? g_sm : nullptr;
    if (cls == 0xb223f20) return W.hasB2 ? g_compB2 : nullptr;
    if (cls == 0xb216130) return W.hasB3 ? g_compB3 : nullptr;
    std::abort();
  }
  if (cls == 0xc1e3820) return W.hasBeh[k] ? g_compBeh[k] : nullptr;
  if (cls == 0xc248be0) return W.hasImp[k] ? g_compImp[k] : nullptr;
  std::abort();
}
const uint8_t* StateOf(uint32_t hash) {
  switch (hash) {
    case 0x65f62a4b: return W.stSynced ? g_stSynced : nullptr;
    case 0xb6f463c9: return W.stSpecial ? g_stSpecial : nullptr;
    case 0x2a103e96: return W.stT2 ? g_stT2 : nullptr;
    case 0xc3823366: return W.stC38 ? g_stC38 : nullptr;
  }
  std::abort();
}
const uint8_t* RecordData(const uint8_t* m, uint32_t i) {  // 0x16eded0 on the record
  const uint8_t* rec = m + 0x58 + size_t(i) * 0x158;
  const uint8_t* type = get<const uint8_t*>(rec, 0x148);
  if (type && get<uint32_t>(type, 8) == 0xfbceb9c7u) return get<const uint8_t*>(rec, 0x140);
  return nullptr;
}
// What the stand-in for 0xfb8d00 does to the request.
void MoveDamageEffect(uint8_t* req) {
  put<float>(req, 0x144, W.dmgScale);
  put<uint32_t>(req, 0x160, W.dmgFlags);
  put<uint64_t>(req, 0x8, get<uint64_t>(req, 0x8) ^ W.dmgBits);
}
void JointPos(float out[3]) { std::memcpy(out, W.jointpos, 12); }

// ---- the stubs (the original's calls)
MSABI void* s_graph(uint8_t* slot) {
  const uint64_t off = uint64_t(slot - g_m);
  L(kLGraph, off);
  return off == 0x48 ? (W.hasGraph48 ? g_graph48 : nullptr) : (W.hasGraph50 ? g_graph50 : nullptr);
}
MSABI void* s_node(void* g, uint32_t clip) {
  L(kLNode, g == g_graph48, clip);
  return W.hasNode ? g_node : nullptr;
}
MSABI float s_layer(void*, uint32_t layer) {
  L(kLLayer, layer);
  return W.layerTime;
}
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint8_t* actor = table - 0x80;
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  L(kLFind, uint64_t(ActorIndex(actor) + 1), c);
  return const_cast<uint8_t*>(ComponentOf(actor, uint32_t(c)));
}
MSABI uint8_t* s_resolve(const uint32_t* h) { return ActorOf(*h); }
MSABI const float* s_apos(uint8_t* actor) { return PosOf(actor); }
MSABI uint32_t* s_hhandle(void*, uint32_t* out) {
  *out = g_hid;
  return out;
}
MSABI const float* s_hpos(void*) { return g_hpos; }
MSABI float s_dt(void*) { return W.dt; }
MSABI void s_sendev(void*, uint8_t* ev, uint32_t handle) { L(kLEvent, handle, fnv(ev + 8, ai::kEventSize - 8)); }
MSABI void* s_move(void*) { return W.hasMove ? g_move : nullptr; }
MSABI void* s_st1(void*) { return const_cast<uint8_t*>(StateOf(0x65f62a4b)); }
MSABI void* s_st2(void*) { return const_cast<uint8_t*>(StateOf(0xb6f463c9)); }
MSABI void* s_st3(void*) { return const_cast<uint8_t*>(StateOf(0x2a103e96)); }
MSABI void* s_st4(void*) { return const_cast<uint8_t*>(StateOf(0xc3823366)); }
MSABI bool s_syncA(void*) {
  L(kLSyncA);
  return W.syncA;
}
MSABI bool s_syncB(void*, uint32_t h, uint32_t arg) {
  L(kLSyncB, h, arg);
  return W.syncB;
}
MSABI uint32_t* s_part(void*, uint32_t* out, uint32_t idx) {
  L(kLPart, idx);
  *out = W.part[idx & 3];
  return out;
}
MSABI uint8_t* s_point(void*, void*, uint32_t h, uint32_t r9) {
  L(kLPoint, h, r9);
  for (int a = 0; a < 3; a++) put<float>(g_point, 0x30 + 4 * a, W.pointv[a]);
  return g_point;
}
MSABI void s_offset(void*, float* out, uint32_t h, const float* pos, const float* apos) {
  L(kLOffset, h, pos != nullptr, fb(apos[0]), fb(apos[1]), fb(apos[2]), pos ? fb(pos[0]) : 0, pos ? fb(pos[1]) : 0, pos ? fb(pos[2]) : 0);
  std::memcpy(out, W.offset[h & 1 ? 1 : 0], 12);
}
MSABI float s_weight(void*, uint32_t h, uint32_t z) {
  L(kLWeight, h, z);
  return W.weight;
}
MSABI bool s_g351(void*, const uint32_t* h) {
  L(kLG351, *h);
  return W.g351;
}
MSABI void s_evctor(uint8_t* ev) { std::memset(ev, 0, ai::kEventSize); }
MSABI void s_nop() {}
MSABI void s_reqctor(uint8_t* req) { std::memcpy(req, g_reqInit, ai::kRequestSize); }
MSABI void s_prop(uint8_t* req, uint32_t hash, const void* p, uint32_t size) {
  uint64_t v = 0;
  std::memcpy(&v, p, size < 8 ? size : 8);
  (void)req;
  L(kLProp, hash, size, v);
}
MSABI void s_movedmg(void* comp, uint32_t move, int32_t code, uint8_t* req, uint8_t) {
  L(kLMoveDmg, comp == g_compB3, move, uint32_t(code));
  MoveDamageEffect(req);
}
MSABI void s_hitfx(void*, const uint32_t* h, const float* dir, const float* pos, const float* neg, int32_t m1, uint8_t* req) {
  L(kLHitFx, *h, fb(dir[0]) | fb(dir[1]) << 32, fb(dir[2]), fb(pos[0]) | fb(pos[1]) << 32, fb(pos[2]), fb(neg[0]) | fb(neg[1]) << 32,
    fb(neg[2]), uint64_t(m1) ^ fnv(req + 8, ai::kRequestSize - 8));
}
MSABI void s_send(uint8_t* req) {
  L(kLSend, fnv(req + 8, ai::kRequestSize - 8));
  g_exeReqs.emplace_back(req + 8, req + ai::kRequestSize);
}
MSABI void s_special(void*, uint32_t move) { L(kLSpecial, move); }
MSABI void s_vf20a(void*, float x) { L(kLVf20, 0, fb(x)); }
MSABI void s_vf20b(void*, float x) { L(kLVf20, 1, fb(x)); }
void* g_vtA[8], *g_vtB[8];
MSABI void* s_42dee0(uint8_t* actor, uint8_t dl) {
  const int k = ActorIndex(actor);
  L(kLTarget, 0, uint64_t(k + 1), dl);
  return W.hasA[k] ? g_objA[k] : nullptr;
}
MSABI void* s_5ea5b0(uint8_t* actor, uint8_t dl) {
  const int k = ActorIndex(actor);
  L(kLTarget, 1, uint64_t(k + 1), dl);
  return W.hasB[k] ? g_objB[k] : nullptr;
}
MSABI void s_beh1(void* c) { L(kLBeh1, c == g_compBeh[0] ? 1 : c == g_compBeh[1] ? 2 : 3); }
MSABI void s_beh2(void* c, float x1, float x2, uint32_t r9) {
  (void)c;
  L(kLBeh2, fb(x1), fb(x2), r9);
}
MSABI void s_imp(void* c) { L(kLImp, c == nullptr ? 0 : c == g_compImp[0] ? 1 : c == g_compImp[1] ? 2 : 3); }
MSABI bool s_j1(void* sk, uint32_t hash) {
  L(kLJ1, sk != nullptr, hash);
  return W.j1;
}
MSABI void* s_j2(void* sk, void*, uint32_t hash) {
  L(kLJ2, sk != nullptr, hash);
  return g_mat1;
}
MSABI void* s_mul(void* a, uint8_t* out, void* b) {
  L(kLMul, a == g_mat1 ? 1 : a == g_mat2 ? 2 : 0, b != nullptr);
  float p[3];
  JointPos(p);
  std::memcpy(out + 0x30, p, 12);
  return out;
}
MSABI bool s_j3(void* sk, uint32_t hash) {
  L(kLJ3, sk != nullptr, hash);
  return W.j3;
}
MSABI void* s_j4(void* sk, void*, uint32_t hash) {
  L(kLJ4, sk != nullptr, hash);
  return g_mat2;
}
MSABI void s_effect() {
  g_exeEffects = true;
  L(kLEffect);
}

struct PortEnv final : ai::Env {
  bool HasMove(uint32_t) override { return W.hasMove; }
  bool MoveStateIsA(uint32_t, uint32_t) override { std::abort(); }
  uint32_t MoveF2a4(uint32_t) override { std::abort(); }
  uint8_t MoveF2c2(uint32_t) override { std::abort(); }
  bool ClipPlaying(uint32_t) override { std::abort(); }
  bool ClipTime(uint32_t clip, float dt, float* t) override {
    L(kLGraph, 0x48);
    if (!W.hasGraph48) return false;
    L(kLNode, 1, clip);
    if (!W.hasNode) return false;
    float a = dt * 0.1f * get<float>(g_node, 0x404);  // [0x993a0c8] 0.1
    a = a < 0.01f ? a : 0.01f;                        // vminss .rdata 0x5301270
    *t = a + get<float>(g_node, 0x400) * get<float>(g_node, 0x3f4);
    return true;
  }
  std::vector<float> ImpactTimes(uint32_t) override { std::abort(); }
  float ConfigFloat(uint32_t, uint32_t) override { std::abort(); }
  [[noreturn]] void Unhosted(const char* what) override { throw std::runtime_error(what); }

  Obj ImpactData(uint32_t i) override { return RecordData(g_portMgr, i); }
  uint32_t SyncIndex(uint32_t i) override { return get<uint32_t>(g_portMgr, 0x190 + 0x158 * size_t(i)); }
  Obj MoveState(uint32_t, uint32_t hash) override { return StateOf(hash); }
  Obj HeroComponent(uint32_t cls) override {
    L(kLFind, 0, cls);
    return ComponentOf(g_hero, cls);
  }
  Obj HeroActor() override { return g_hero; }
  uint32_t HeroHandle() override { return g_hid; }
  const float* HeroPosition() override { return g_hpos; }
  Obj Resolve(uint32_t h) override { return ActorOf(h); }
  const float* ActorPosition(Obj a) override { return PosOf(a); }
  float StateDt() override { return W.dt; }
  bool ClipFields(uint32_t clip, float* rate, float* time) override {
    L(kLGraph, 0x48);
    if (!W.hasGraph48) return false;
    L(kLNode, 1, clip);
    if (!W.hasNode) return false;
    *rate = get<float>(g_node, 0x404);
    *time = get<float>(g_node, 0x400) * get<float>(g_node, 0x3f4);
    return true;
  }
  bool GraphHandle(uint32_t h) override {
    L(kLGraph, 0x50);
    if (!W.hasGraph50) return false;
    L(kLG351, h);
    return W.g351;
  }
  bool GraphTime(float* t) override {
    L(kLGraph, 0x48);
    if (!W.hasGraph48) return false;
    L(kLLayer, 0);
    *t = W.layerTime;
    return true;
  }
  bool SyncedA(Obj) override {
    L(kLSyncA);
    return W.syncA;
  }
  bool SyncedB(Obj, uint32_t h, uint32_t arg) override {
    L(kLSyncB, h, arg);
    return W.syncB;
  }
  uint32_t SyncedParticipant(Obj, uint32_t idx) override {
    L(kLPart, idx);
    return W.part[idx & 3];
  }
  void SyncedPoint(Obj, uint32_t h, float out[3]) override {
    L(kLPoint, h, 0);
    std::memcpy(out, W.pointv, 12);
  }
  void SyncedOffset(Obj, uint32_t h, const float* pos, const float apos[3], float out[3]) override {
    L(kLOffset, h, pos != nullptr, fb(apos[0]), fb(apos[1]), fb(apos[2]), pos ? fb(pos[0]) : 0, pos ? fb(pos[1]) : 0, pos ? fb(pos[2]) : 0);
    std::memcpy(out, W.offset[h & 1 ? 1 : 0], 12);
  }
  float SyncedWeight(Obj, uint32_t h) override {
    L(kLWeight, h, 0);
    return W.weight;
  }
  void SendAttackFailed(const uint8_t* ev, uint32_t hero, uint32_t target) override {
    L(kLEvent, hero, fnv(ev + 8, ai::kEventSize - 8));
    L(kLEvent, target, fnv(ev + 8, ai::kEventSize - 8));
  }
  void NewRequest(uint8_t* req) override { std::memcpy(req, g_reqInit, ai::kRequestSize); }
  void SetProperty(uint8_t*, uint32_t hash, const void* p, uint32_t size) override {
    uint64_t v = 0;
    std::memcpy(&v, p, size < 8 ? size : 8);
    L(kLProp, hash, size, v);
  }
  void MoveDamage(Obj comp, uint8_t* req, uint32_t move, int32_t code) override {
    L(kLMoveDmg, comp == g_compB3, move, uint32_t(code));
    MoveDamageEffect(req);
  }
  void HitEffect(uint32_t target, const float dir[3], const float pos[3], const float neg[3], uint8_t* req) override {
    L(kLHitFx, target, fb(dir[0]) | fb(dir[1]) << 32, fb(dir[2]), fb(pos[0]) | fb(pos[1]) << 32, fb(pos[2]), fb(neg[0]) | fb(neg[1]) << 32,
      fb(neg[2]), uint64_t(-1) ^ fnv(req + 8, ai::kRequestSize - 8));
  }
  void SendRequest(uint8_t* req, int32_t, int32_t, Obj) override {
    L(kLSend, fnv(req + 8, ai::kRequestSize - 8));
    g_portReqs.emplace_back(req + 8, req + ai::kRequestSize);
  }
  uint32_t JointHash(int32_t j) override { return g_hashes[j & 63]; }
  bool JointPosition(uint32_t hash, float out[3]) override {
    const uint8_t* tf = get<const uint8_t*>(g_hero, 0);
    const bool sk = tf && tf[0x5f] == 0;
    L(kLJ1, sk, hash);
    if (W.j1) {
      L(kLJ2, sk, hash);
      L(kLMul, 1, sk);
      JointPos(out);
      return true;
    }
    L(kLJ3, sk, hash);
    if (!W.j3) return false;
    L(kLJ4, sk, hash);
    L(kLMul, 2, sk);
    JointPos(out);
    return true;
  }
  void Special1157e70(Obj, uint32_t move) override { L(kLSpecial, move); }
  bool TargetVf20A(Obj a) override {
    const int k = ActorIndex(a);
    L(kLTarget, 0, uint64_t(k + 1), 1);
    if (!W.hasA[k]) return false;
    L(kLVf20, 0, fb(0.0f));
    return true;
  }
  bool TargetVf20B(Obj a) override {
    const int k = ActorIndex(a);
    L(kLTarget, 1, uint64_t(k + 1), 1);
    if (!W.hasB[k]) return false;
    L(kLVf20, 1, fb(0.0f));
    return true;
  }
  bool TargetBehavior(Obj a) override {
    const int k = ActorIndex(a);
    L(kLFind, uint64_t(k + 1), 0xc1e3820);
    if (!W.hasBeh[k]) return false;
    L(kLBeh1, k + 1);
    L(kLBeh2, fb(0.0f), fb(float(W.clock)), W.clockBits);
    return true;
  }
  void TargetImpact(Obj a) override {
    const int k = ActorIndex(a);
    L(kLFind, uint64_t(k + 1), 0xc248be0);
    L(kLImp, W.hasImp[k] ? k + 1 : 0);
  }
  const uint8_t* g_portMgr = nullptr;
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"anim_impact_oracle"};
  Rng r(17);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_graph));
  e.patch_jump(0x28cc1a0, reinterpret_cast<const void*>(&s_node));
  e.patch_jump(0x28cc750, reinterpret_cast<const void*>(&s_layer));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_find));
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_resolve));
  e.patch_jump(0x378800, reinterpret_cast<const void*>(&s_apos));
  e.patch_jump(0x29ba730, reinterpret_cast<const void*>(&s_hhandle));
  e.patch_jump(0x29ba760, reinterpret_cast<const void*>(&s_hpos));
  e.patch_jump(0x29ba820, reinterpret_cast<const void*>(&s_dt));
  e.patch_jump(0x29ba890, reinterpret_cast<const void*>(&s_sendev));
  e.patch_jump(0xfbe2c0, reinterpret_cast<const void*>(&s_move));
  e.patch_jump(0x699ec0, reinterpret_cast<const void*>(&s_st1));
  e.patch_jump(0xaf4e20, reinterpret_cast<const void*>(&s_st2));
  e.patch_jump(0xaf4f20, reinterpret_cast<const void*>(&s_st3));
  e.patch_jump(0xaf4ea0, reinterpret_cast<const void*>(&s_st4));
  e.patch_jump(0x36a0d30, reinterpret_cast<const void*>(&s_syncA));
  e.patch_jump(0x36a0db0, reinterpret_cast<const void*>(&s_syncB));
  e.patch_jump(0x36a0940, reinterpret_cast<const void*>(&s_part));
  e.patch_jump(0x36a0c00, reinterpret_cast<const void*>(&s_point));
  e.patch_jump(0x36a09c0, reinterpret_cast<const void*>(&s_offset));
  e.patch_jump(0x36a0970, reinterpret_cast<const void*>(&s_weight));
  e.patch_jump(0x351f100, reinterpret_cast<const void*>(&s_g351));
  e.patch_jump(0x240f990, reinterpret_cast<const void*>(&s_evctor));
  for (uint64_t rva : {0x2412170ull, 0x24116a0ull, 0x240fc00ull, 0x39ef690ull, 0x39ec9d0ull})
    e.patch_jump(rva, reinterpret_cast<const void*>(&s_nop));
  e.patch_jump(0x39ec8b0, reinterpret_cast<const void*>(&s_reqctor));
  e.patch_jump(0x3425e70, reinterpret_cast<const void*>(&s_prop));
  e.patch_jump(0xfb8d00, reinterpret_cast<const void*>(&s_movedmg));
  e.patch_jump(0x3409b40, reinterpret_cast<const void*>(&s_hitfx));
  e.patch_jump(0x39eee10, reinterpret_cast<const void*>(&s_send));
  e.patch_jump(0x1157e70, reinterpret_cast<const void*>(&s_special));
  e.patch_jump(0x42dee0, reinterpret_cast<const void*>(&s_42dee0));
  e.patch_jump(0x5ea5b0, reinterpret_cast<const void*>(&s_5ea5b0));
  e.patch_jump(0x3276d90, reinterpret_cast<const void*>(&s_beh1));
  e.patch_jump(0x3277300, reinterpret_cast<const void*>(&s_beh2));
  e.patch_jump(0x367f680, reinterpret_cast<const void*>(&s_imp));
  e.patch_jump(0x2b16f60, reinterpret_cast<const void*>(&s_j1));
  e.patch_jump(0x2b15fe0, reinterpret_cast<const void*>(&s_j2));
  e.patch_jump(0x31151c0, reinterpret_cast<const void*>(&s_mul));
  e.patch_jump(0x2b16f20, reinterpret_cast<const void*>(&s_j3));
  e.patch_jump(0x2b15dc0, reinterpret_cast<const void*>(&s_j4));
  for (uint64_t rva : {0x342a450ull, 0xaf6870ull, 0xaf6f70ull, 0xaf5510ull}) e.patch_jump(rva, reinterpret_cast<const void*>(&s_effect));

  using FFire = MSABI void (*)(void*, float);
  const auto oFire = o.fn<FFire>(0xaf8cb0);
  // The vtable-less objects the target nudges call through: [obj] is a vtable whose slot 4 (+0x20) is the stub.
  g_vtA[4] = reinterpret_cast<void*>(&s_vf20a);
  g_vtB[4] = reinterpret_cast<void*>(&s_vf20b);
  for (int t = 0; t < 3; t++) {
    put<void*>(g_objA[t], 0, g_vtA);
    put<void*>(g_objB[t], 0, g_vtB);
  }
  put<uint32_t>(g_type, 8, 0xfbceb9c7u);
  put<uint32_t>(g_badType, 8, 0x12345678u);
  e.ref<uint64_t>(0x9ac4838) = reinterpret_cast<uint64_t>(g_jointTable);  // [[0x9ac4838] +0x20] the joint hash table
  put<void*>(g_jointTable, 0x20, g_hashes);
  g_hid = (1u << 20) | 1u;
  for (int t = 0; t < 3; t++) g_tid[t] = (uint32_t(2 + t) << 20) | uint32_t(5 + t);
  put<uint16_t>(g_hero, 8, uint16_t(g_hid >> 20));
  put<uint32_t>(g_hero, 0xc, g_hid & 0xfffff);
  put<void*>(g_hero, 0, g_htf);
  put<uint16_t>(g_hero, 0x88, 1);
  for (int t = 0; t < 3; t++) {
    put<uint16_t>(g_tgt[t], 8, uint16_t(g_tid[t] >> 20));
    put<uint32_t>(g_tgt[t], 0xc, g_tid[t] & 0xfffff);
    put<void*>(g_tgt[t], 0, g_ttf[t]);
    put<uint16_t>(g_tgt[t], 0x88, 1);
  }
  for (float& v : g_defaultPos) v = -1048576.0f;

  PortEnv penv;
  ai::Component comp;
  penv.g_portMgr = comp.data();
  size_t withNoTarget = 0, withImpact = 0, withHit = 0, withFailed = 0, withPending = 0, withEffects = 0, withPortThrow = 0, withSends = 0;
  size_t withJoint = 0, withZero = 0, withLoop = 0;

  for (int i = 0; i < n; i++) {
    std::memset(&W, 0, sizeof W);
    W.hasMove = r.chance(92);
    W.hasGraph48 = r.chance(92);
    W.hasGraph50 = r.chance(70);
    W.hasNode = r.chance(95);
    W.hasSM = r.chance(88);
    W.hasB2 = r.chance(50);
    W.hasB3 = r.chance(80);
    for (int t = 0; t < 3; t++) {
      W.hasBeh[t] = r.chance(50);
      W.hasImp[t] = r.chance(60);
      W.hasA[t] = r.chance(25);
      W.hasB[t] = r.chance(25);
    }
    W.syncA = r.chance(10);
    W.syncB = r.chance(70);
    W.g351 = r.chance(50);
    W.stSynced = r.chance(88);
    W.stSpecial = r.chance(6);
    W.stT2 = r.chance(6);
    W.stC38 = r.chance(40);
    W.j1 = r.chance(50);
    W.j3 = r.chance(50);
    W.weight = r.chance(70) ? r.uni(0.0f, 1.0f) : r.f(2.0f, {0.0f, 1.0f});
    W.layerTime = r.chance(85) ? r.uni(0.0f, 2.0f) : r.f(3.0f);
    W.dt = r.chance(80) ? r.uni(0.0f, 0.1f) : r.f(0.2f);
    W.dmgScale = r.chance(60) ? 1.0f : r.fin(3.0f, {1.0f, 0.0f});
    W.dmgFlags = uint32_t(r.next());
    W.dmgBits = r.chance(50) ? 0 : r.next();
    for (auto& v : W.offset)
      for (float& x : v) x = r.chance(60) ? r.uni(-1.5f, 1.5f) : r.f(3.0f, {0.0f});
    for (float& x : W.pointv) x = r.chance(70) ? r.uni(-1.0f, 1.0f) : r.f(2.0f);
    for (float& x : W.jointpos) x = r.f(5.0f);
    W.clock = float(r.fin(100.0f));
    W.clockBits = uint32_t(r.next());
    for (uint32_t& p : W.part) p = r.chance(75) ? g_tid[r.next() % 3] : (r.chance(50) ? 0u : uint32_t(r.next()));
    e.ref<double>(0xc10e6e0) = double(W.clock);
    e.ref<uint32_t>(0xc10e6f4) = W.clockBits;
    // Actors: positions, transforms.
    for (float& x : g_hpos) x = r.chance(85) ? r.uni(-5.0f, 5.0f) : r.f(10.0f);
    auto fillTf = [&](uint8_t* tf) {
      for (size_t o2 = 0; o2 < 0x100; o2 += 4) put<float>(tf, o2, r.chance(85) ? r.uni(-2.0f, 2.0f) : r.f(4.0f));
      for (size_t a = 0; a < 3; a++) put<float>(tf, 0x70 + 4 * a, r.chance(70) ? r.uni(0.2f, 3.0f) : r.f(4.0f));
      tf[0x5f] = r.chance(85) ? 0 : 1;
    };
    fillTf(g_htf);
    put<void*>(g_hero, 0, r.chance(92) ? g_htf : nullptr);
    for (int t = 0; t < 3; t++) {
      fillTf(g_ttf[t]);
      put<void*>(g_tgt[t], 0, r.chance(92) ? g_ttf[t] : nullptr);
    }
    // The synced manager.
    std::memset(g_sm, 0, sizeof g_sm);
    for (int s = 0; s < 4; s++) {
      put<uint32_t>(g_sm, 0x344 * size_t(s) + 0x4c, r.chance(75) ? g_tid[r.next() % 3] : (r.chance(40) ? 0u : uint32_t(r.next())));
      g_sm[0x344 * size_t(s) + 0x38c] = uint8_t(r.next());
    }
    put<int32_t>(g_sm, 0xba4, r.chance(85) ? 0 : int32_t(r.next() % 3));
    put<int32_t>(g_sm, 0xbbc, r.chance(60) ? 0 : int32_t(r.next() % 3));
    // The clip node.
    std::memset(g_node, 0, sizeof g_node);
    put<float>(g_node, 0x3f4, r.chance(85) ? r.uni(0.5f, 3.0f) : r.f(4.0f));
    put<float>(g_node, 0x400, r.chance(85) ? r.uni(0.0f, 1.0f) : r.f(2.0f));
    put<float>(g_node, 0x404, r.chance(85) ? r.uni(0.5f, 2.0f) : r.f(3.0f));
    // The states' objects.
    for (uint8_t* st : {g_stSynced, g_stSpecial, g_stT2, g_stC38}) std::memset(st, 0, 0x40);
    g_stSynced[0x29] = r.chance(8);
    g_stSynced[0x2a] = r.chance(15);
    put<float>(g_stSpecial, 0x28, r.chance(50) ? -1.0f : -0.0f);
    for (size_t a = 0; a < sizeof g_hashes / 4; a++) g_hashes[a] = uint32_t(r.next());
    // The request's initial image (the constructor's defaults).
    for (size_t b = 0; b < ai::kRequestSize; b += 4) put<uint32_t>(g_reqInit, b, uint32_t(r.next()));
    put<float>(g_reqInit, 0x144, r.chance(70) ? 1.0f : r.fin(3.0f, {1.0f, 0.0f}));
    // The manager.
    for (auto& b : g_m) b = 0;
    put<void*>(g_m, 0x10, g_hero);
    const uint32_t count = r.chance(15) ? 0u : uint32_t(1 + r.next() % 4);
    put<uint32_t>(g_m, 0x1150, count);
    for (uint32_t t = 0; t < 12; t++) put<float>(g_m, 0x1078 + 4 * size_t(t), r.chance(90) ? r.uni(0.0f, 1.5f) : r.f(2.0f, {0.0f}));
    for (uint32_t t = 0; t < count; t++) g_m[0x1138 + t] = r.chance(15);
    put<int32_t>(g_m, 0x115c, int32_t(r.next() % 3));
    for (int t = 0; t < 2; t++) put<uint32_t>(g_m, 0x1154 + 4 * size_t(t), r.chance(85) ? g_tid[r.next() % 3] : uint32_t(r.next()));
    put<uint32_t>(g_m, 0x1160, r.chance(92) ? 0x2a4u : 0u);
    put<int32_t>(g_m, 0x1164, int32_t(r.next() % 4));
    put<int32_t>(g_m, 0x1168, r.chance(80) ? (r.chance(60) ? 2 : (r.chance(50) ? 5 : 6)) : int32_t(r.next() % 9));
    put<uint32_t>(g_m, 0x1170, uint32_t(r.next()));
    put<float>(g_m, 0x1174, r.chance(60) ? r.uni(0.0f, 0.3f) : r.f(0.5f, {0.0f}));
    put<float>(g_m, 0x1178, r.chance(50) ? -1.0f : (r.chance(80) ? r.uni(0.0f, 1.0f) : r.f(2.0f, {0.0f})));
    put<float>(g_m, 0x117c, r.chance(70) ? r.uni(0.1f, 2.0f) : r.f(2.0f, {0.0f, 1e-10f}));
    put<int32_t>(g_m, 0x1180, int32_t(r.next()));
    put<int32_t>(g_m, 0x1184, int32_t(r.next() % 5) - 1);
    uint8_t flags = uint8_t(r.next());
    flags = uint8_t(r.chance(92) ? flags | 0x40 : flags & ~0x40);
    flags = uint8_t(r.chance(85) ? flags | 2 : flags & ~2);
    flags = uint8_t(r.chance(80) ? flags | 4 : flags & ~4);
    g_m[0x1188] = flags;
    for (uint32_t t = 0; t < 12; t++) {
      uint8_t* rec = g_m + 0x58 + size_t(t) * 0x158;
      put<const void*>(rec, 0x148, r.chance(94) ? g_type : g_badType);
      for (size_t b = 0; b < 0xf8; b += 4) put<float>(g_data[t], b, r.chance(80) ? r.uni(-1.0f, 2.0f) : r.f(3.0f, {0.0f}));
      put<float>(g_data[t], 0x28, r.chance(70) ? r.uni(0.0f, 0.2f) : r.f(0.5f, {0.0f}));
      put<float>(g_data[t], 0x38, r.chance(60) ? r.uni(0.0f, 0.3f) : r.f(0.5f, {0.0f}));
      put<int32_t>(g_data[t], 0x40, r.chance(35) ? 0 : int32_t(r.next() % 40));
      put<void*>(rec, 0x140, g_data[t]);
      put<uint32_t>(rec, 0x138, r.chance(97) ? 1u + uint32_t(r.next() % 2) : 0u);
    }
    for (uint32_t t = 0; t < 12; t++) {
      float* p = reinterpret_cast<float*>(g_m + 0x10a8 + 12 * size_t(t));
      if (r.chance(45)) p[0] = p[1] = p[2] = r.chance(10) ? __builtin_bit_cast(float, 0x7fc00000u) : 0.0f;
      else
        for (int a = 0; a < 3; a++) p[a] = r.chance(25) ? (r.chance(30) ? -0.0f : 0.0f) : r.uni(-1.0f, 1.0f);  // also partly zero
    }
    std::memcpy(comp.data(), g_m, ai::kSize);
    const float dt = r.chance(80) ? r.uni(0.0f, 0.05f) : r.f(0.1f);

    g_exeLog.clear();
    g_portLog.clear();
    g_exeReqs.clear();
    g_portReqs.clear();
    g_exeEffects = false;
    g_log = &g_exeLog;
    oFire(g_m, dt);
    g_log = &g_portLog;
    bool threw = false;
    try {
      comp.Fire(dt, penv);
    } catch (const std::runtime_error&) {
      threw = true;
    }
    g_log = &g_exeLog;

    k.eq_u32(threw, g_exeEffects, "not ported iff the original takes the effects of an impact without a sync index", uint64_t(i));
    if (threw) {
      withPortThrow++;
      continue;
    }
    k.eq_bytes({comp.data(), ai::kSize}, {g_m, ai::kSize}, "manager after the fire", uint64_t(i));
    bool same = g_exeLog.size() == g_portLog.size();
    for (size_t j = 0; same && j < g_exeLog.size(); j++) same = g_exeLog[j] == g_portLog[j];
    k.eq_u32(same, 1, "engine calls in order", uint64_t(i));
    if (!same && k.failed < 6) {
      size_t d = 0;
      while (d < g_exeLog.size() && d < g_portLog.size() && g_exeLog[d] == g_portLog[d]) d++;
      std::fprintf(stderr, "case %d: logs differ at %zu (exe %zu, port %zu entries)\n", i, d, g_exeLog.size(), g_portLog.size());
      for (size_t j = d > 3 ? d - 3 : 0; j < d + 3; j++) {
        if (j < g_exeLog.size()) std::fprintf(stderr, "  exe  %zu: %u %llx %llx %llx %llx %llx\n", j, g_exeLog[j].id, (unsigned long long)g_exeLog[j].v[0], (unsigned long long)g_exeLog[j].v[1], (unsigned long long)g_exeLog[j].v[2], (unsigned long long)g_exeLog[j].v[3], (unsigned long long)g_exeLog[j].v[4]);
        if (j < g_portLog.size()) std::fprintf(stderr, "  port %zu: %u %llx %llx %llx %llx %llx\n", j, g_portLog[j].id, (unsigned long long)g_portLog[j].v[0], (unsigned long long)g_portLog[j].v[1], (unsigned long long)g_portLog[j].v[2], (unsigned long long)g_portLog[j].v[3], (unsigned long long)g_portLog[j].v[4]);
      }
    }
    k.eq_u32(uint32_t(g_exeReqs.size()), uint32_t(g_portReqs.size()), "requests sent", uint64_t(i));
    for (size_t j = 0; j < g_exeReqs.size() && j < g_portReqs.size(); j++)
      k.eq_bytes(g_portReqs[j], g_exeReqs[j], "request bytes", uint64_t(i));
    // Coverage.
    bool noTarget = false, impact = false, hit = false, failed = false, pending = false, joint = false, loop = false;
    for (const Log& l : g_exeLog) {
      hit |= l.id == kLSend;
      failed |= l.id == kLEvent;
      joint |= l.id == kLJ1;
      noTarget |= l.id == kLHitFx;
      pending |= l.id == kLLayer;
      loop |= l.id == kLPart;
    }
    impact = get<int32_t>(g_m, 0x1184) != get<int32_t>(comp.data(), 0x1184) || true;
    (void)impact;
    withNoTarget += noTarget;
    withHit += hit;
    withFailed += failed;
    withPending += pending;
    withJoint += joint;
    withLoop += loop;
    withSends += g_exeReqs.size();
    withEffects += g_exeEffects;
    withImpact += get<uint32_t>(g_m, 0x1150) != 0;
    withZero += get<float>(g_m, 0x1178) == -1.0f;
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr,
               "%d cases: hit effects %zu, requests sent %zu, attack-failed events %zu, nearest-impact searches %zu, joint positions %zu, "
               "participant scans %zu, port threw (effects) %zu\n",
               n, withNoTarget, withSends, withFailed, withPending, withJoint, withLoop, withPortThrow);
  (void)withHit;
  (void)withImpact;
  (void)withZero;
  return k.report();
}
