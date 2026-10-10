// Shared parts of the SyncedAnimManager oracles: the original functions of Spider-Man2.exe (mapped by ts::Oracle) run
// next to the port on the same fake game objects. Every engine call the manager makes is a stub (ms_abi, patched over
// the function's entry) that logs its arguments and answers from a per-case stream; the port's SyncedEnv logs and
// answers the same way, so the logs and the final bytes of every object must match.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/synced_anim.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))

namespace sam {

using namespace msm2;
using namespace msm2::syncanim;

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
  uint32_t below(uint32_t n) { return uint32_t(next() % n); }
};
inline float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN,
                            __builtin_bit_cast(float, 0x7fc00001u), __builtin_bit_cast(float, 0xffc00002u),
                            __builtin_bit_cast(float, 0x7fc12345u), __builtin_bit_cast(float, 0xffffffffu)};
  return k[r.next() % 15];
}
// The share (percent) of floats drawn from ext(); a case may raise it.
inline int gSpecialPct = 2;
inline float pick(Rng& r, float lo, float hi) { return r.chance(gSpecialPct) ? ext(r) : r.uni(lo, hi); }
inline Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }
inline Quat quat(Rng& r) {
  if (r.chance(4)) return {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
  Quat q{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (r.chance(10)) return {q.x / n * 0.8f, q.y / n * 0.8f, q.z / n * 0.8f, q.w / n * 0.8f};
  return {q.x / n, q.y / n, q.z / n, q.w / n};
}
inline Mat4 xform(Rng& r, float span) {
  Mat4 m{};
  if (r.chance(3)) {
    for (auto& row : m.r) row = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    return m;
  }
  const Mat3 R = QuatToMat(quat(r));
  for (int i = 0; i < 3; i++) m.r[i] = {R.r[i].x, R.r[i].y, R.r[i].z, 0.0f};
  const Vec3 t = vec(r, span);
  m.r[3] = {t.x, t.y, t.z, 1.0f};
  return m;
}

template <class T> inline T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> inline void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
inline uint64_t img() { return ts::Oracle::get().exe.base; }
inline uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }

// ---- the fake game objects --------------------------------------------------------------------------------------

constexpr int kComps = 8, kOwners = 4, kEnts = 3, kMods = 4, kInsts = 3;

struct World {
  alignas(16) uint8_t mgr[0xcb0];
  alignas(16) uint8_t owner[0x100];       // the manager's owner entity: [0] actor object, +8 u16, +0xc u32, +0x58 list
  alignas(16) uint8_t ents[kEnts][0x100];  // other entities (guests' actors)
  alignas(16) uint8_t actorObj[0x100];    // [owner]: byte +0x5f
  alignas(16) uint8_t comps[kComps][0x100];    // anim components 0x29bd7b0 resolves
  alignas(16) uint8_t gowners[kOwners][0x440]; // graph owner records 0x28b6720 returns
  alignas(16) uint8_t graphs[kOwners][0x10];   // the graphs their +0x50 points at
  alignas(16) uint8_t mods[kMods][0x100];      // anchor modifiers: [0] vtable, +0x50 cache, +0x98 flags
  alignas(16) uint8_t slots[4][0x20];          // the component list's slot array
  alignas(16) uint8_t insts[kInsts][0x440];    // anim instances 0x28cc1a0 returns (floats +0x3f4, +0x400)
  alignas(16) uint8_t thread[0x10];            // what 0x2af4760 returns
  const void* modVt[16];
  const void* mgrVt[16];          // the manager's vtable (+0x50 the participant callback)
  Mat4 modResult[kMods];
};

// Per-case state the stubs and the port env share.
struct Script {
  World* w = nullptr;
  uint64_t seed = 0;
  uint32_t counter[64];
  std::vector<uint8_t> log;
  bool match[4];    // component list slot k holds an anchor modifier
  int slotMod[4];   // which modifier object it is
  int slotCount = 0;
  uint32_t cacheHit = 0;
  void reset() {
    std::memset(counter, 0, sizeof counter);
    log.clear();
  }
  uint64_t ans(int id) {
    uint64_t z = seed ^ (uint64_t(id) * 0xd6e8feb86659fd93ull) ^ (uint64_t(counter[id]++) * 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  template <class T> void put(const T& v) {
    const auto* b = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), b, b + sizeof v);
  }
  void call(int id) { put<uint32_t>(0xca110000u + uint32_t(id)); }
};
inline World gw, gpre, gpost;
inline bool gDump = false;
inline Script& S() {
  static Script s;
  return s;
}

enum Id : int {
  kResolve = 1, kGraphHandle, kLookupOwner, kInstance, kSetTag, kJoint, kSyncFlag, kIterBegin, kIterNext, kModInit,
  kModSolve, kThread, kCurInst, kSetRate, kReleaseGraph, kEntity, kLayerTime, kClipRanges, kCompTag, kFromList, kFromTable, kQuery, kHostPick, kUpdPart, kPlace, kFinish, kOnPart, kLayerDur, kLayerRate, kSetLayerTime,
};

inline uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// Answers shared by the stubs and the port env (one place, so both sides answer alike).
inline void* ResolveAnswer(uint32_t h) {
  World& w = *S().w;
  return (h & 0x100) ? nullptr : w.comps[h & (kComps - 1)];
}
inline const uint8_t* OwnerAnswer(uint32_t h) {
  World& w = *S().w;
  return (h & 3) == 3 ? nullptr : w.gowners[h & 3];
}
inline const uint8_t* InstAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kCurInst);
  return (a & 3) == 0 ? nullptr : s.w->insts[(a >> 8) % kInsts];
}
inline const uint8_t* EntityAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kEntity);
  return (a & 3) == 0 ? nullptr : s.w->ents[(a >> 8) % kEnts];
}
inline float TimeAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kLayerTime);
  if ((a & 31) == 0) return __builtin_bit_cast(float, uint32_t(a >> 8));
  return -0.5f + 2.5f * float((a >> 40) * 0x1p-24);
}
inline Mat4 JointAnswer() {
  Script& s = S();
  Mat4 m;
  uint32_t v[16];
  for (auto& x : v) x = uint32_t(s.ans(kJoint));
  std::memcpy(&m, v, sizeof m);
  return m;
}

// ---- stubs over the original's engine calls --------------------------------------------------------------------

MSABI inline void* s_resolve(const uint32_t* h) {
  Script& s = S();
  s.call(kResolve);
  s.put(*h);
  return ResolveAnswer(*h);
}
MSABI inline uint32_t* s_graphHandle(uint8_t* comp70, uint32_t* out, int zero) {
  Script& s = S();
  s.call(kGraphHandle);
  s.put<uint64_t>(uint64_t(comp70 - 0x70));
  s.put(zero);
  *out = uint32_t(s.ans(kGraphHandle));
  return out;
}
MSABI inline const uint8_t* s_lookupOwner(const void* registry, uint32_t h) {
  Script& s = S();
  s.call(kLookupOwner);
  s.put<uint32_t>(rva(registry));
  s.put(h);
  return OwnerAnswer(h);
}
MSABI inline uint32_t* s_instance(void* comp, uint32_t* out, uint32_t layer, uint8_t one) {
  Script& s = S();
  s.call(kInstance);
  s.put<uint64_t>(uint64_t(comp));
  s.put(layer);
  s.put(one);
  *out = uint32_t(s.ans(kInstance));
  return out;
}
MSABI inline void s_setTag(void* graph, uint32_t hash, uint32_t value) {
  Script& s = S();
  s.call(kSetTag);
  s.put<uint64_t>(uint64_t(graph));
  s.put(hash);
  s.put(value);
}
MSABI inline void* s_joint(const uint8_t* owner, Mat4* out, const void* actor, float t, uint32_t joint, void* thread) {
  Script& s = S();
  s.call(kJoint);
  s.put<uint64_t>(uint64_t(owner));
  s.put<uint64_t>(uint64_t(actor));
  s.put(bits(t));
  s.put(joint);
  s.put<uint64_t>(uint64_t(thread));
  *out = JointAnswer();
  return out;
}
MSABI inline void* s_thread() {
  S().call(kThread);
  return S().w->thread;
}
MSABI inline void s_syncFlag(void* comp, uint32_t v) {
  Script& s = S();
  s.call(kSyncFlag);
  s.put<uint64_t>(uint64_t(comp));
  s.put(v);
}

MSABI inline void* s_fromList(const void* list, const void* cls) {
  Script& s = S();
  s.call(kFromList);
  s.put<uint64_t>(uint64_t(list));
  s.put<uint32_t>(rva(cls));
  const uint64_t a = s.ans(kFromList);
  return (a & 3) == 0 ? nullptr : s.w->comps[(a >> 8) % kComps];
}
MSABI inline void* s_fromTable(const void* table, const void* cls) {
  Script& s = S();
  s.call(kFromTable);
  s.put<uint64_t>(uint64_t(table));
  s.put<uint32_t>(rva(cls));
  const uint64_t a = s.ans(kFromTable);
  return (a & 3) == 0 ? nullptr : s.w->comps[(a >> 8) % kComps];
}
MSABI inline bool s_query(void* comp, uint32_t tag, uint8_t zero) {
  Script& s = S();
  s.call(kQuery);
  s.put<uint64_t>(uint64_t(comp));
  s.put(tag);
  s.put(zero);
  return (s.ans(kQuery) & 1) != 0;
}
MSABI inline void s_hostPick(void* m, uint8_t restart) {
  Script& s = S();
  s.call(kHostPick);
  s.put<uint64_t>(uint64_t(m));
  s.put(restart);
}
MSABI inline void s_updPart(void* m, void* rec) {
  Script& s = S();
  s.call(kUpdPart);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(rec));
}
MSABI inline void s_place(void* m, void* rec) {
  Script& s = S();
  s.call(kPlace);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(rec));
}
MSABI inline void s_finish(void* m, void* rec) {
  Script& s = S();
  s.call(kFinish);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(rec));
}
MSABI inline void s_onPart(void* m, void* rec) {
  Script& s = S();
  s.call(kOnPart);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(rec));
}
MSABI inline float s_layerDur(void* comp, int layer) {
  Script& s = S();
  s.call(kLayerDur);
  s.put<uint64_t>(uint64_t(comp));
  s.put(layer);
  return TimeAnswer() + 0.5f;
}
MSABI inline float s_layerRate(void* comp, int layer) {
  Script& s = S();
  s.call(kLayerRate);
  s.put<uint64_t>(uint64_t(comp));
  s.put(layer);
  const uint64_t a = s.ans(kLayerRate);
  return (a & 15) == 0 ? __builtin_bit_cast(float, uint32_t(a >> 8)) : 0.25f + float((a >> 40) * 0x1p-24) * 2.0f;
}
MSABI inline void s_setLayerTime(void* comp, float t, int zero) {
  Script& s = S();
  s.call(kSetLayerTime);
  s.put<uint64_t>(uint64_t(comp));
  s.put(bits(t));
  s.put(zero);
}
MSABI inline void s_compTag(void* comp, uint32_t hash, uint32_t value) {
  Script& s = S();
  s.call(kCompTag);
  s.put<uint64_t>(uint64_t(comp));
  s.put(hash);
  s.put(value);
}
MSABI inline const uint8_t* s_curInst(void* comp, uint32_t layer) {
  Script& s = S();
  s.call(kCurInst);
  s.put<uint64_t>(uint64_t(comp));
  s.put(layer);
  return InstAnswer();
}
MSABI inline void s_setRate(void* comp, float rate, int zero) {
  Script& s = S();
  s.call(kSetRate);
  s.put<uint64_t>(uint64_t(comp));
  s.put(bits(rate));
  s.put(zero);
}
MSABI inline void s_release(uint8_t* comp70, int zero) {
  Script& s = S();
  s.call(kReleaseGraph);
  s.put<uint64_t>(uint64_t(comp70 - 0x70));
  s.put(zero);
}
MSABI inline const uint8_t* s_entity(const uint32_t* id) {
  Script& s = S();
  s.call(kEntity);
  s.put(*id);
  return EntityAnswer();
}
MSABI inline float s_layerTime(void* comp, int layer) {
  Script& s = S();
  s.call(kLayerTime);
  s.put<uint64_t>(uint64_t(comp));
  s.put(layer);
  return TimeAnswer();
}
MSABI inline void s_clipRanges(void* m, void* rec, uint32_t layer, uint8_t restart) {
  Script& s = S();
  s.call(kClipRanges);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(rec));
  s.put(layer);
  s.put(restart);
}

// The component list walk: slots 0 .. slotCount - 1 hold the modifiers flagged in `match`.
inline void IterScan(ComponentIter* it, int from) {
  Script& s = S();
  for (int k = from; k < s.slotCount; k++) {
    if (s.match[k]) {
      it->index = uint16_t(k);
      it->current = s.w->mods[s.slotMod[k]];
      return;
    }
  }
  it->index = uint16_t(s.slotCount);
  it->current = nullptr;
}
MSABI inline ComponentIter* s_iterBegin(const void* list, ComponentIter* it, const void* cls) {
  Script& s = S();
  s.call(kIterBegin);
  s.put<uint64_t>(uint64_t(list));
  s.put<uint32_t>(rva(cls));
  it->block = static_cast<const uint8_t*>(list);
  it->cls = cls;
  it->current = nullptr;
  it->index = 0;
  it->flag = uint16_t(s.ans(kIterBegin) & 1);
  IterScan(it, 0);
  return it;
}
MSABI inline void s_iterNext(ComponentIter* it) {
  Script& s = S();
  s.call(kIterNext);
  if (it->block != nullptr && it->index < ld<uint16_t>(it->block + 0x18)) IterScan(it, it->index + 1);
}
MSABI inline void s_modInit(void* mod, const void* m, const void* anchor, void* owner) {
  Script& s = S();
  s.call(kModInit);
  s.put<uint64_t>(uint64_t(mod));
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(anchor));
  s.put<uint64_t>(uint64_t(owner));
  uint8_t* mm = static_cast<uint8_t*>(mod);
  mm[0x99] = uint8_t(s.ans(kModInit));  // the init leaves a mark in the modifier
}
inline Mat4 ModAnswer() {
  Script& s = S();
  Mat4 r;
  uint32_t v[16];
  for (auto& x : v) x = uint32_t(s.ans(kModSolve));
  std::memcpy(&r, v, sizeof r);
  if (s.ans(kModSolve) & 1) r.r[3].w = 1.0f;
  return r;
}
MSABI inline Mat4* s_modSolve(void* mod, Mat4* out, float dt, const void* m, const void* anchor, void* owner) {
  Script& s = S();
  s.call(kModSolve);
  s.put<uint64_t>(uint64_t(mod));
  s.put(bits(dt));
  s.put<uint64_t>(uint64_t(m));
  s.put<uint64_t>(uint64_t(anchor));
  s.put<uint64_t>(uint64_t(owner));
  *out = ModAnswer();
  return out;
}

// The same calls as the port's environment.
struct PortEnv : SyncedEnv {
  void* Resolve(const uint32_t* h) override {
    Script& s = S();
    s.call(kResolve);
    s.put(*h);
    return ResolveAnswer(*h);
  }
  uint32_t GraphHandle(void* comp) override {
    Script& s = S();
    s.call(kGraphHandle);
    s.put<uint64_t>(uint64_t(comp));
    s.put<int>(0);
    return uint32_t(s.ans(kGraphHandle));
  }
  const uint8_t* LookupOwner(uint32_t h) override {
    Script& s = S();
    s.call(kLookupOwner);
    s.put<uint32_t>(0xba9da60);
    s.put(h);
    return OwnerAnswer(h);
  }
  uint32_t InstanceHandle(void* comp, uint32_t layer) override {
    Script& s = S();
    s.call(kInstance);
    s.put<uint64_t>(uint64_t(comp));
    s.put(layer);
    s.put<uint8_t>(1);
    return uint32_t(s.ans(kInstance));
  }
  void SetGraphTag(void* graph, uint32_t hash, uint32_t value) override {
    Script& s = S();
    s.call(kSetTag);
    s.put<uint64_t>(uint64_t(graph));
    s.put(hash);
    s.put(value);
  }
  Mat4 JointMatrix(const uint8_t* owner, const void* actor, float t, uint32_t joint) override {
    Script& s = S();
    s.call(kThread);
    s.call(kJoint);
    s.put<uint64_t>(uint64_t(owner));
    s.put<uint64_t>(uint64_t(actor));
    s.put(bits(t));
    s.put(joint);
    s.put<uint64_t>(uint64_t(s.w->thread));
    return JointAnswer();
  }
  void SetSyncFlag(void* comp, uint32_t v) override {
    Script& s = S();
    s.call(kSyncFlag);
    s.put<uint64_t>(uint64_t(comp));
    s.put(v);
  }
  void IterBegin(const void* list, ComponentIter* it, uint32_t cls) override {
    Script& s = S();
    s.call(kIterBegin);
    s.put<uint64_t>(uint64_t(list));
    s.put<uint32_t>(cls);
    it->block = static_cast<const uint8_t*>(list);
    it->cls = nullptr;
    it->current = nullptr;
    it->index = 0;
    it->flag = uint16_t(s.ans(kIterBegin) & 1);
    IterScan(it, 0);
  }
  void IterNext(ComponentIter* it) override {
    Script& s = S();
    s.call(kIterNext);
    if (it->block != nullptr && it->index < ld<uint16_t>(it->block + 0x18)) IterScan(it, it->index + 1);
  }
  void* ComponentFromList(const void* list, uint32_t cls) override {
    Script& s = S();
    s.call(kFromList);
    s.put<uint64_t>(uint64_t(list));
    s.put<uint32_t>(cls);
    const uint64_t a = s.ans(kFromList);
    return (a & 3) == 0 ? nullptr : s.w->comps[(a >> 8) % kComps];
  }
  void* ComponentFromTable(const void* table, uint32_t cls) override {
    Script& s = S();
    s.call(kFromTable);
    s.put<uint64_t>(uint64_t(table));
    s.put<uint32_t>(cls);
    const uint64_t a = s.ans(kFromTable);
    return (a & 3) == 0 ? nullptr : s.w->comps[(a >> 8) % kComps];
  }
  bool QueryTag(void* comp, uint32_t tag) override {
    Script& s = S();
    s.call(kQuery);
    s.put<uint64_t>(uint64_t(comp));
    s.put(tag);
    s.put<uint8_t>(0);
    return (s.ans(kQuery) & 1) != 0;
  }
  void HostPick(SyncedAnimManager& m, bool restart) override {
    Script& s = S();
    s.call(kHostPick);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint8_t>(restart);
  }
  void UpdateParticipant(SyncedAnimManager& m, Participant& rec) override {
    Script& s = S();
    s.call(kUpdPart);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint64_t>(uint64_t(&rec));
  }
  void PlaceGuest(SyncedAnimManager& m, Participant& rec) override {
    Script& s = S();
    s.call(kPlace);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint64_t>(uint64_t(&rec));
  }
  void FinishParticipant(SyncedAnimManager& m, Participant& rec) override {
    Script& s = S();
    s.call(kFinish);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint64_t>(uint64_t(&rec));
  }
  void OnParticipant(SyncedAnimManager& m, Participant& rec) override {
    Script& s = S();
    s.call(kOnPart);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint64_t>(uint64_t(&rec));
  }
  float LayerDuration(void* comp, int layer) override {
    Script& s = S();
    s.call(kLayerDur);
    s.put<uint64_t>(uint64_t(comp));
    s.put(layer);
    return TimeAnswer() + 0.5f;
  }
  float LayerRate(void* comp, int layer) override {
    Script& s = S();
    s.call(kLayerRate);
    s.put<uint64_t>(uint64_t(comp));
    s.put(layer);
    const uint64_t a = s.ans(kLayerRate);
    return (a & 15) == 0 ? __builtin_bit_cast(float, uint32_t(a >> 8)) : 0.25f + float((a >> 40) * 0x1p-24) * 2.0f;
  }
  void SetLayerTime(void* comp, float t) override {
    Script& s = S();
    s.call(kSetLayerTime);
    s.put<uint64_t>(uint64_t(comp));
    s.put(bits(t));
    s.put<int>(0);
  }
  void SetComponentTag(void* comp, uint32_t hash, uint32_t value) override {
    Script& s = S();
    s.call(kCompTag);
    s.put<uint64_t>(uint64_t(comp));
    s.put(hash);
    s.put(value);
  }
  const uint8_t* CurrentInstance(void* comp, uint32_t layer) override {
    Script& s = S();
    s.call(kCurInst);
    s.put<uint64_t>(uint64_t(comp));
    s.put(layer);
    return InstAnswer();
  }
  void SetClipRate(void* comp, float rate) override {
    Script& s = S();
    s.call(kSetRate);
    s.put<uint64_t>(uint64_t(comp));
    s.put(bits(rate));
    s.put<int>(0);
  }
  void ReleaseGraph(void* comp) override {
    Script& s = S();
    s.call(kReleaseGraph);
    s.put<uint64_t>(uint64_t(comp));
    s.put<int>(0);
  }
  const uint8_t* Entity(const uint32_t* id) override {
    Script& s = S();
    s.call(kEntity);
    s.put(*id);
    return EntityAnswer();
  }
  float LayerTime(void* comp, int layer) override {
    Script& s = S();
    s.call(kLayerTime);
    s.put<uint64_t>(uint64_t(comp));
    s.put(layer);
    return TimeAnswer();
  }
  void ClipRanges(SyncedAnimManager& m, Participant& rec, uint32_t layer, bool restart) override {
    Script& s = S();
    s.call(kClipRanges);
    s.put<uint64_t>(uint64_t(&m));
    s.put<uint64_t>(uint64_t(&rec));
    s.put(layer);
    s.put<uint8_t>(restart);
  }
  void ModifierInit(void* mod, const SyncedAnimManager* m, const Mat4* anchor, void* owner) override {
    Script& s = S();
    s.call(kModInit);
    s.put<uint64_t>(uint64_t(mod));
    s.put<uint64_t>(uint64_t(m));
    s.put<uint64_t>(uint64_t(anchor));
    s.put<uint64_t>(uint64_t(owner));
    static_cast<uint8_t*>(mod)[0x99] = uint8_t(s.ans(kModInit));
  }
  const Mat4* ModifierSolve(void* mod, float dt, const SyncedAnimManager* m, const Mat4* anchor, void* owner) override {
    Script& s = S();
    s.call(kModSolve);
    s.put<uint64_t>(uint64_t(mod));
    s.put(bits(dt));
    s.put<uint64_t>(uint64_t(m));
    s.put<uint64_t>(uint64_t(anchor));
    s.put<uint64_t>(uint64_t(owner));
    static Mat4 r;
    r = ModAnswer();
    return &r;
  }
};

// Patches the engine calls the anchor code makes (and Oracle's other patches stay as they are).
inline void patch_engine() {
  auto& e = ts::Oracle::get().exe;
  e.patch_jump(0x29bd7b0, (void*)&s_resolve);
  e.patch_jump(0x28d2480, (void*)&s_graphHandle);
  e.patch_jump(0x28b6720, (void*)&s_lookupOwner);
  e.patch_jump(0x28ce180, (void*)&s_instance);
  e.patch_jump(0x28f3b50, (void*)&s_setTag);
  e.patch_jump(0x28da300, (void*)&s_joint);
  e.patch_jump(0x2af4760, (void*)&s_thread);
  e.patch_jump(0x28cc150, (void*)&s_syncFlag);
  e.patch_jump(0x29be8a0, (void*)&s_iterBegin);
  e.patch_jump(0x29be600, (void*)&s_iterNext);
  e.patch_jump(0x28cc1a0, (void*)&s_curInst);
  e.patch_jump(0x28cc330, (void*)&s_layerDur);
  e.patch_jump(0x28cc700, (void*)&s_layerRate);
  e.patch_jump(0x28ce660, (void*)&s_setLayerTime);
  e.patch_jump(0x29bea20, (void*)&s_fromList);
  e.patch_jump(0x29bd860, (void*)&s_fromTable);
  e.patch_jump(0x28cb870, (void*)&s_query);
  e.patch_jump(0x369ee00, (void*)&s_hostPick);
  e.patch_jump(0x369d6b0, (void*)&s_updPart);
  e.patch_jump(0x36a4db0, (void*)&s_place);
  e.patch_jump(0x36a4530, (void*)&s_finish);
  e.patch_jump(0x28ce990, (void*)&s_compTag);
  e.patch_jump(0x28ce590, (void*)&s_setRate);
  e.patch_jump(0x28d3e60, (void*)&s_release);
  e.patch_jump(0x28a8970, (void*)&s_entity);
  e.patch_jump(0x28cc750, (void*)&s_layerTime);
  e.patch_jump(0x369e430, (void*)&s_clipRanges);
  // .data 0xa019980 holds the identity at run time (the stand-in for a missing Locator)
  float* id = &ts::Oracle::get().exe.ref<float>(0xa019980);
  for (int q = 0; q < 16; q++) id[q] = (q % 5 == 0) ? 1.0f : 0.0f;
}

// The vtable of the fake modifiers (+0x58 init, +0x60 solve).
inline void init_modifier_vtable(World& w) {
  std::memset(w.modVt, 0, sizeof w.modVt);
  w.modVt[0x58 / 8] = (const void*)&s_modInit;
  w.modVt[0x60 / 8] = (const void*)&s_modSolve;
  std::memset(w.mgrVt, 0, sizeof w.mgrVt);
  w.mgrVt[0x50 / 8] = (const void*)&s_onPart;
}

}  // namespace sam
