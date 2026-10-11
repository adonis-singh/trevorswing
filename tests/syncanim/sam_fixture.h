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

constexpr int kComps = 8, kOwners = 4, kEnts = 3, kMods = 4, kInsts = 3, kEvents = 20;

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
  alignas(16) uint8_t events[kEvents][0x20];   // the clip event list the stubs of 0x3256630 / 0x28d7820 hand out
  alignas(16) uint8_t evdefs[kEvents][0x10];   // the event definitions their tagged words point to (+4 the type hash)
  alignas(16) uint8_t evdata[4][0x40];         // what a deserialized SetAnchorType event's +0x148 points to
  alignas(16) uint8_t evtype[4][0x10];         // and its +0x150 (+8 the type tag 0xc5cfc249 when it is the right one)
  alignas(16) uint8_t prius[0x80];             // a guest Prius for 0x369cf80
  alignas(16) uint8_t entries[8][0x18];        // its entries
  alignas(16) uint8_t evobj[0x200];            // a SetAnchorType event object for 0x36a1ef0 itself
  alignas(16) uint8_t misc[4][0x10];           // what 0x3f68c0 / 0x3f5ba0 / 0x3f6410 / 0x3675360 return (dword +0xc is read)
  alignas(16) float vecOut[2][4];              // what 0x29ba760 and 0x8a2e70 return pointers to
  const void* modVt[16];
  const void* mgrVt[16];          // the manager's vtable (+0x50 the participant callback)
  Mat4 modResult[kMods];
};

// Per-case state the stubs and the port env share.
struct Script {
  World* w = nullptr;
  uint64_t seed = 0;
  uint32_t counter[128];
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
  kModSolve, kThread, kCurInst, kSetRate, kReleaseGraph, kEntity, kLayerTime, kCompTag, kFromList, kFromTable, kQuery, kLayerDur, kLayerRate, kSetLayerTime,
  kBegin, kEvents_, kPose, kCtor, kEvVf50, kEvVf48, kEvVf38, kDeser, kDtorA, kDtorB, kHints, kEvFill, kAppend, kEntryAt, kActorM, kPlatQ, kPlatP, kPlatD, kRange, kRoot,
  kStateDt, kActorPos, kFromListB, kFaa950, kE28a5370, kAfa230, kE9d9a60, kE3f6410, kE3675360, kE3675a90, kE3f68c0, kE3f5ba0, kE3674f80, kE8a2e70, kE354cbb0, kE3f8490,
  kGuestEntry, kLocJoint, kHandler, kIgnored,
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
  if ((a & 3) == 0) return nullptr;
  const uint64_t k = (a >> 8) % (kEnts + 1);
  return k == kEnts ? s.w->owner : s.w->ents[k];  // now and then the manager's own owner entity (the host's)
}
inline float TimeAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kLayerTime);
  if ((a & 31) == 0) return __builtin_bit_cast(float, uint32_t(a >> 8));
  if ((a & 0x3e0) == 0) return 0.05f;  // the exact boundary 0x36a1ef0 tests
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
MSABI inline void s_release(uint8_t* comp70, uint8_t flag) {
  Script& s = S();
  s.call(kReleaseGraph);
  s.put<uint64_t>(uint64_t(comp70 - 0x70));
  s.put(flag);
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

// ---- the clip events: the list the engine's config hands out, the reflection objects, the root pose -----------------------
// (the stubs and the port env make the same answers through these helpers)
inline EventList EventsAnswer(int id) {
  Script& s = S();
  const uint64_t a = s.ans(id);
  const uint64_t n = (a & 7) == 0 ? 0 : (a >> 8) % (kEvents + 1);
  return {s.w->events[0], n};
}
// An event object as the constructor / deserializer leave it: fields +0x138 .. +0x160 (the manager reads kind, mode, host and
// the two pointers of a SetAnchorType event). cls: 0 impact, 1 SetAnchorType.
inline void FillEvent(uint8_t* obj, int cls) {
  Script& s = S();
  World& w = *s.w;
  for (int o = 0x138; o < 0x160; o += 4) put<uint32_t>(obj + o, uint32_t(s.ans(kEvFill)));
  const uint64_t a = s.ans(kEvFill);
  put<uint32_t>(obj + 0x138, (a & 15) == 0 ? uint32_t(a >> 8) : uint32_t((a >> 8) & 3));
  if (cls == 1) {
    put<uint32_t>(obj + 0x13c, uint32_t((a >> 16) % 9));
    put<uint32_t>(obj + 0x140, (a & 0x1f0) == 0 ? uint32_t(a >> 24) : uint32_t((a >> 24) & 3));
    put<uint64_t>(obj + 0x148, uint64_t(w.evdata[(a >> 32) & 3]));  // always valid: the exe reads it unchecked
    put<uint64_t>(obj + 0x150, (a & 0x70000) == 0 ? 0 : uint64_t(w.evtype[(a >> 40) & 3]));
  }
}
inline void PoseAnswer(uint8_t* out) {
  Script& s = S();
  for (int o = 0; o < 0x40; o += 4) put<uint32_t>(out + o, uint32_t(s.ans(kPose)));
}
inline const void* gEvVt[3][16];

MSABI inline void* s_begin(EventList* out, const uint8_t* ent, const uint8_t* owner, float a4, float a5) {
  Script& s = S();
  s.call(kBegin);
  s.put<uint64_t>(uint64_t(ent));
  s.put<uint64_t>(uint64_t(owner));
  s.put(bits(a4));
  s.put(bits(a5));
  *out = EventsAnswer(kBegin);
  return out;
}
MSABI inline uint32_t s_events(const uint8_t* owner, const uint8_t** out, uint64_t r8v, float a4, float limit, uint32_t hash) {
  Script& s = S();
  s.call(kEvents_);
  s.put<uint64_t>(uint64_t(owner));
  s.put(r8v);
  s.put(bits(a4));
  s.put(bits(limit));
  s.put(hash);
  const EventList l = EventsAnswer(kEvents_);
  *out = l.data;
  return uint32_t(l.count);
}
MSABI inline void* s_pose(const uint8_t* owner, uint8_t* out, float a3, float t, uint64_t a5) {
  Script& s = S();
  s.call(kPose);
  s.put<uint64_t>(uint64_t(owner));
  s.put(bits(a3));
  s.put(bits(t));
  s.put(a5);
  PoseAnswer(out);
  return out;
}
template <int Cls> MSABI inline void* s_ctor(uint8_t* obj) {
  Script& s = S();
  s.call(kCtor);
  s.put<uint32_t>(Cls);
  put<uint64_t>(obj, uint64_t(gEvVt[Cls]));
  FillEvent(obj, Cls);
  return obj;
}
MSABI inline void s_evVf50(void*) { S().call(kEvVf50); }
MSABI inline uint64_t s_evVf48(void*) {
  S().call(kEvVf48);
  return S().ans(kEvVf48);
}
MSABI inline uint64_t s_evVf38(void*) {
  S().call(kEvVf38);
  return S().ans(kEvVf38);
}
MSABI inline uint32_t s_deser(uint8_t* obj, const uint8_t* reader, uint64_t r8v, uint64_t r9v) {
  Script& s = S();
  s.call(kDeser);
  s.put(ld<uint64_t>(reader));
  s.put(ld<uint64_t>(reader + 8));
  s.put(ld<uint32_t>(reader + 0x10));
  s.put(r8v);
  s.put(r9v);
  const uint64_t vt = ld<uint64_t>(obj);
  FillEvent(obj, vt == uint64_t(gEvVt[1]) ? 1 : 0);
  return 0;
}
template <int Cls> MSABI inline void s_dtorA(void*) {
  S().call(kDtorA);
  S().put<uint32_t>(Cls);
}
template <int Cls> MSABI inline void s_dtorB(void*) {
  S().call(kDtorB);
  S().put<uint32_t>(Cls);
}
MSABI inline uint32_t s_append(void* prius) {
  Script& s = S();
  s.call(kAppend);
  s.put<uint64_t>(uint64_t(prius));
  return uint32_t(s.ans(kAppend) % 8);
}
MSABI inline uint8_t* s_entryAt(void* prius, uint32_t index) {
  Script& s = S();
  s.call(kEntryAt);
  s.put<uint64_t>(uint64_t(prius));
  s.put(index);
  return s.w->entries[index % 8];
}
// 0x29ba730(component, &out): the owner entity's participant id (the swing oracle's library patches it with a stub; this is the leaf's own
// disassembly: movzx ecx, [owner+8]; mov eax, [owner+0xc]; and 0x7ff / 0xfffff; shl 20; or). No log: the port computes it (EntityView::ParticipantId).
MSABI inline uint32_t* s_ownerId(const uint8_t* comp, uint32_t* out) {
  const uint8_t* owner = ld<const uint8_t*>(comp + 0x10);
  *out = (uint32_t(ld<uint16_t>(owner + 8)) & 0x7ffu) << 20 | (ld<uint32_t>(owner + 0xc) & 0xfffffu);
  return out;
}
// ---- the creation's engine calls (init.cpp) --------------------------------------------------------------------------
MSABI inline const uint8_t* s_guestEntry(const void* prius, uint32_t index) {
  Script& s = S();
  s.call(kGuestEntry);
  s.put<uint64_t>(uint64_t(prius));
  s.put(index);
  return s.w->entries[index % 8];
}
inline void LocationAnswer(uint8_t* loc) {
  Script& s = S();
  for (int o = 0; o < 0x28; o += 4) put<uint32_t>(loc + o, uint32_t(s.ans(kLocJoint)));
}
MSABI inline void s_locJoint(uint8_t* loc, const uint8_t* obj, uint32_t sub, const void*, const void*) {
  Script& s = S();
  s.call(kLocJoint);
  s.put<uint64_t>(uint64_t(loc));
  s.put<uint64_t>(uint64_t(obj));
  s.put(sub);
  LocationAnswer(loc);
}
// 0x29b9ef0(manager, registration {handler +0, type +0x18, id +0x20, flags +0x28})
MSABI inline void s_handler(const void* m, const uint8_t* reg) {
  Script& s = S();
  s.call(kHandler);
  s.put<uint64_t>(uint64_t(m));
  s.put<uint32_t>(rva(ld<const void*>(reg)));
  s.put<uint64_t>(ld<uint64_t>(reg + 0x20));
  s.put<uint32_t>(ld<uint32_t>(reg + 0x28));
}
MSABI inline bool s_ignored(const uint8_t* ev) {
  Script& s = S();
  s.call(kIgnored);
  s.put<uint64_t>(uint64_t(ev));
  return (s.ans(kIgnored) & 3) == 0;
}
// ---- the participant update's engine calls ---------------------------------------------------------------------------
inline Mat4 ActorMatrixAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kActorM);
  if ((a & 7) != 0) {  // most answers are real transforms
    Rng r(a);
    return xform(r, 3);
  }
  uint32_t v[16];
  for (auto& x : v) x = uint32_t(s.ans(kActorM));
  Mat4 m;
  std::memcpy(&m, v, sizeof m);
  return m;
}
inline Vec3 Vec3Answer(int id) {
  Script& s = S();
  const uint32_t a = uint32_t(s.ans(id)), b = uint32_t(s.ans(id)), c = uint32_t(s.ans(id));
  return {__builtin_bit_cast(float, a), __builtin_bit_cast(float, b), __builtin_bit_cast(float, c)};
}
inline float RangeAnswer() {
  Script& s = S();
  const uint64_t a = s.ans(kRange);
  if ((a & 7) == 0) return -1.0f;
  if ((a & 15) == 1) return __builtin_bit_cast(float, uint32_t(a >> 8));
  if ((a & 15) == 2) return ld<float>(s.w->mgr + 0x4c + 0x344 * ((a >> 8) % 3) + 0x330);  // a participant's clip time: the equality
  return -0.2f + 1.7f * float((a >> 40) * 0x1p-24);
}
inline void RootAnswer(uint8_t* block) {
  Script& s = S();
  for (int o = 0; o < 0x78; o += 4) put<uint32_t>(block + o, uint32_t(s.ans(kRoot)));
}
MSABI inline Mat4* s_actorMatrix(const uint8_t* ent, Mat4* out) {
  Script& s = S();
  s.call(kActorM);
  s.put<uint64_t>(uint64_t(ent));
  *out = ActorMatrixAnswer();
  return out;
}
MSABI inline bool s_platQuery(const void*, Vec3* out) {
  Script& s = S();
  s.call(kPlatQ);
  const bool ok = (s.ans(kPlatQ) & 1) != 0;
  if (ok) *out = Vec3Answer(kPlatQ);
  return ok;
}
MSABI inline Vec3* s_platPoint(void* comp, Vec3* out, const Vec3* p) {
  Script& s = S();
  s.call(kPlatP);
  s.put<uint64_t>(uint64_t(comp));
  s.put(*p);
  *out = Vec3Answer(kPlatP);
  return out;
}
MSABI inline Vec3* s_platDir(void* comp, Vec3* out, const Vec3* p, const Vec3* d) {
  Script& s = S();
  s.call(kPlatD);
  s.put<uint64_t>(uint64_t(comp));
  s.put(*p);
  s.put(*d);
  *out = Vec3Answer(kPlatD);
  return out;
}
MSABI inline float s_range(const uint8_t* ent, const uint8_t* owner, uint32_t hash) {
  Script& s = S();
  s.call(kRange);
  s.put<uint64_t>(uint64_t(ent));
  s.put<uint64_t>(uint64_t(owner));
  s.put(hash);
  return RangeAnswer();
}
MSABI inline void s_rootDelta(void* comp, uint8_t* block, float t0, float t1) {
  Script& s = S();
  s.call(kRoot);
  s.put<uint64_t>(uint64_t(comp));
  s.put(bits(t0));
  s.put(bits(t1));
  RootAnswer(block);
}
MSABI inline void s_hints(void* m) {
  S().call(kHints);
  S().put<uint64_t>(uint64_t(m));
}

// ---- the engine calls of SyncedAnimManagerGame's vf10 / vf11 / vf12 --------------------------------------------------------
inline float AnyFloat(int id, float lo, float hi) {
  Script& s = S();
  const uint64_t a = s.ans(id);
  Rng r(a);
  return (a & 15) == 0 ? ext(r) : lo + (hi - lo) * float((a >> 40) * 0x1p-24);
}
inline Vec3 AnyVec(int id, float m) {
  Script& s = S();
  const uint64_t a = s.ans(id);
  Rng r(a);
  const int keep = gSpecialPct;
  gSpecialPct = 6;
  const Vec3 v = vec(r, m);
  gSpecialPct = keep;
  return v;
}
inline void* CompOrNull(int id) {
  Script& s = S();
  const uint64_t a = s.ans(id);
  return (a & 3) == 0 ? nullptr : s.w->comps[(a >> 8) % kComps];
}
inline uint8_t* MiscPtr(int slot) { return S().w->misc[slot]; }

MSABI inline float s_stateDt(const void* m) {
  Script& s = S();
  s.call(kStateDt);
  s.put<uint64_t>(uint64_t(m));
  return AnyFloat(kStateDt, 0.0f, 0.1f);
}
MSABI inline const float* s_actorPos(const void* m) {
  Script& s = S();
  s.call(kActorPos);
  s.put<uint64_t>(uint64_t(m));
  const Vec3 v = AnyVec(kActorPos, 5);
  std::memcpy(s.w->vecOut[0], &v, sizeof v);
  return s.w->vecOut[0];
}
MSABI inline void* s_fromListB(const void* list, const void* cls) {
  Script& s = S();
  s.call(kFromListB);
  s.put<uint64_t>(uint64_t(list));
  s.put<uint32_t>(rva(cls));
  return CompOrNull(kFromListB);
}
MSABI inline bool s_faa950(void* comp, float* out) {
  Script& s = S();
  s.call(kFaa950);
  s.put<uint64_t>(uint64_t(comp));
  const bool ok = (s.ans(kFaa950) & 1) != 0;
  if (ok) *out = AnyFloat(kFaa950, -2.0f, 2.0f);
  return ok;
}
MSABI inline float s_e28a5370(const uint8_t* ent) {
  Script& s = S();
  s.call(kE28a5370);
  s.put<uint64_t>(uint64_t(ent));
  return AnyFloat(kE28a5370, 0.0f, 1.0f);
}
MSABI inline void* s_afa230(void* comp, Vec3* out, float f, const Vec3* in) {
  Script& s = S();
  s.call(kAfa230);
  s.put<uint64_t>(uint64_t(comp));
  s.put(bits(f));
  s.put(*in);
  *out = AnyVec(kAfa230, 2);
  return out;
}
MSABI inline void* s_e9d9a60(void* comp, Vec3* out) {
  Script& s = S();
  s.call(kE9d9a60);
  s.put<uint64_t>(uint64_t(comp));
  const uint64_t a = s.ans(kE9d9a60);
  Rng r(a);
  // now and then (nearly) zero: under the 1e-4 test
  *out = (a & 7) == 0 ? Vec3{r.chance(50) ? 0.0f : r.chance(50) ? 9e-5f : 1e-4f, r.chance(50) ? 0.0f : 1e-4f, r.chance(50) ? 0.0f : -9e-5f} : AnyVec(kE9d9a60, 1);
  return out;
}
MSABI inline void* s_e3f6410() {
  S().call(kE3f6410);
  return MiscPtr(2);
}
MSABI inline void* s_e3675360() {
  S().call(kE3675360);
  return MiscPtr(3);
}
MSABI inline void* s_e3675a90(void* comp, void* key, uint64_t zero) {
  Script& s = S();
  s.call(kE3675a90);
  s.put<uint64_t>(uint64_t(comp));
  s.put<uint64_t>(uint64_t(key));
  s.put(zero);
  return CompOrNull(kE3675a90);
}
MSABI inline const uint8_t* s_e3f68c0() {
  S().call(kE3f68c0);
  return MiscPtr(0);
}
MSABI inline const uint8_t* s_e3f5ba0() {
  S().call(kE3f5ba0);
  return MiscPtr(1);
}
MSABI inline bool s_e3674f80(void* comp, uint32_t v) {
  Script& s = S();
  s.call(kE3674f80);
  s.put<uint64_t>(uint64_t(comp));
  s.put(v);
  return (s.ans(kE3674f80) & 1) != 0;
}
MSABI inline const float* s_e8a2e70(void* comp, void*) {
  Script& s = S();
  s.call(kE8a2e70);
  s.put<uint64_t>(uint64_t(comp));
  const Vec3 v = AnyVec(kE8a2e70, 2);
  std::memcpy(s.w->vecOut[1], &v, sizeof v);
  return s.w->vecOut[1];
}
MSABI inline void s_e354cbb0(void* comp, uint64_t* out) {
  Script& s = S();
  s.call(kE354cbb0);
  s.put<uint64_t>(uint64_t(comp));
  *out = s.ans(kE354cbb0);
}
MSABI inline void* s_e3f8490(Vec3* out, const Vec3* a, const Vec3* b, uint64_t x, uint32_t y) {
  Script& s = S();
  s.call(kE3f8490);
  s.put(*a);
  s.put(*b);
  s.put(x);
  s.put(y);
  *out = AnyVec(kE3f8490, 2);
  return out;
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
  uint32_t GraphHandle(void* comp, int slot) override {
    Script& s = S();
    s.call(kGraphHandle);
    s.put<uint64_t>(uint64_t(comp));
    s.put<int>(slot);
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
  void ReleaseGraph(void* comp, uint8_t flag) override {
    Script& s = S();
    s.call(kReleaseGraph);
    s.put<uint64_t>(uint64_t(comp));
    s.put(flag);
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
  EventList ConfigBegin(const uint8_t* ent, const uint8_t* owner, float limit) override {
    Script& s = S();
    s.call(kBegin);
    s.put<uint64_t>(uint64_t(ent));
    s.put<uint64_t>(uint64_t(owner));
    s.put(bits(0.0f));
    s.put(bits(limit));
    return EventsAnswer(kBegin);
  }
  uint32_t EventsOfType(const uint8_t* owner, const uint8_t** out, const uint8_t* actorObject, float limit, uint32_t hash) override {
    Script& s = S();
    s.call(kEvents_);
    s.put<uint64_t>(uint64_t(owner));
    s.put<uint64_t>(actorObject != nullptr ? ld<uint64_t>(actorObject + 0x80) : 0);
    s.put(bits(0.0f));
    s.put(bits(limit));
    s.put(hash);
    const EventList l = EventsAnswer(kEvents_);
    *out = l.data;
    return uint32_t(l.count);
  }
  alignas(16) uint8_t evbuf[0x200] = {};
  const uint8_t* EventBegin(EventClass cls, const uint8_t* payload) override {
    Script& s = S();
    const int c = int(cls);
    s.call(kCtor);
    s.put<uint32_t>(c);
    FillEvent(evbuf, c);
    s.call(kEvVf50);
    if (payload != nullptr) {
      s.call(kEvVf48);
      const uint64_t r9v = s.ans(kEvVf48);
      s.call(kEvVf38);
      const uint64_t r8v = s.ans(kEvVf38);
      s.call(kDeser);
      s.put<uint64_t>(uint64_t(payload));
      s.put<uint64_t>(0);
      s.put<uint32_t>(0);
      s.put(r8v);
      s.put(r9v);
      FillEvent(evbuf, c);
    }
    return evbuf;
  }
  void EventEnd(EventClass cls, const uint8_t*) override {
    Script& s = S();
    s.call(kDtorA);
    s.put<uint32_t>(uint32_t(cls));
    s.call(kDtorB);
    s.put<uint32_t>(uint32_t(cls));
  }
  void SamplePose(const uint8_t* owner, float t, uint8_t* out) override {
    Script& s = S();
    s.call(kPose);
    s.put<uint64_t>(uint64_t(owner));
    s.put(bits(0.0f));
    s.put(bits(t));
    s.put<uint64_t>(0);
    PoseAnswer(out);
  }
  Mat4 ActorMatrix(const uint8_t* ent) override {
    Script& s = S();
    s.call(kActorM);
    s.put<uint64_t>(uint64_t(ent));
    return ActorMatrixAnswer();
  }
  bool PlatformQuery(Vec3* out) override {
    Script& s = S();
    s.call(kPlatQ);
    const bool ok = (s.ans(kPlatQ) & 1) != 0;
    if (ok) *out = Vec3Answer(kPlatQ);
    return ok;
  }
  Vec3 PlatformPoint(void* comp, const Vec3& p) override {
    Script& s = S();
    s.call(kPlatP);
    s.put<uint64_t>(uint64_t(comp));
    s.put(p);
    return Vec3Answer(kPlatP);
  }
  Vec3 PlatformDir(void* comp, const Vec3& p, const Vec3& d) override {
    Script& s = S();
    s.call(kPlatD);
    s.put<uint64_t>(uint64_t(comp));
    s.put(p);
    s.put(d);
    return Vec3Answer(kPlatD);
  }
  float ConfigRange(const uint8_t* ent, const uint8_t* owner, uint32_t hash) override {
    Script& s = S();
    s.call(kRange);
    s.put<uint64_t>(uint64_t(ent));
    s.put<uint64_t>(uint64_t(owner));
    s.put(hash);
    return RangeAnswer();
  }
  void RootDelta(void* comp, uint8_t* block, float t0, float t1) override {
    Script& s = S();
    s.call(kRoot);
    s.put<uint64_t>(uint64_t(comp));
    s.put(bits(t0));
    s.put(bits(t1));
    RootAnswer(block);
  }
  uint8_t* AppendEntry(void* prius) override {
    Script& s = S();
    s.call(kAppend);
    s.put<uint64_t>(uint64_t(prius));
    const uint32_t index = uint32_t(s.ans(kAppend) % 8);
    s.call(kEntryAt);
    s.put<uint64_t>(uint64_t(prius));
    s.put(index);
    return s.w->entries[index % 8];
  }
  const uint8_t* GuestEntry(const void* prius, uint32_t index) override {
    Script& s = S();
    s.call(kGuestEntry);
    s.put<uint64_t>(uint64_t(prius));
    s.put(index);
    return s.w->entries[index % 8];
  }
  void LocationJoint(uint8_t* loc, const uint8_t* obj, uint32_t sub) override {
    Script& s = S();
    s.call(kLocJoint);
    s.put<uint64_t>(uint64_t(loc));
    s.put<uint64_t>(uint64_t(obj));
    s.put(sub);
    LocationAnswer(loc);
  }
  void AddHandler(uint32_t handlerRva, uint32_t id, uint32_t flags) override {
    Script& s = S();
    s.call(kHandler);
    s.put<uint64_t>(uint64_t(s.w->mgr));
    s.put<uint32_t>(handlerRva);
    s.put<uint64_t>(id);
    s.put<uint32_t>(flags);
  }
  bool EventIgnored(const uint8_t* ev) override {
    Script& s = S();
    s.call(kIgnored);
    s.put<uint64_t>(uint64_t(ev));
    return (s.ans(kIgnored) & 3) == 0;
  }
  float StateDt(const SyncedAnimManager& m) override {
    Script& s = S();
    s.call(kStateDt);
    s.put<uint64_t>(uint64_t(&m));
    return AnyFloat(kStateDt, 0.0f, 0.1f);
  }
  Vec3 ActorPosition(const SyncedAnimManager& m) override {
    Script& s = S();
    s.call(kActorPos);
    s.put<uint64_t>(uint64_t(&m));
    const Vec3 v = AnyVec(kActorPos, 5);
    std::memcpy(s.w->vecOut[0], &v, sizeof v);  // the exe's stub hands out a pointer into the world: same bytes
    return v;
  }
  void* ComponentFromListB(const void* list, uint32_t cls) override {
    Script& s = S();
    s.call(kFromListB);
    s.put<uint64_t>(uint64_t(list));
    s.put<uint32_t>(cls);
    return CompOrNull(kFromListB);
  }
  bool Faa950(void* comp, float* out) override {
    Script& s = S();
    s.call(kFaa950);
    s.put<uint64_t>(uint64_t(comp));
    const bool ok = (s.ans(kFaa950) & 1) != 0;
    if (ok) *out = AnyFloat(kFaa950, -2.0f, 2.0f);
    return ok;
  }
  float E28a5370(const uint8_t* ent) override {
    Script& s = S();
    s.call(kE28a5370);
    s.put<uint64_t>(uint64_t(ent));
    return AnyFloat(kE28a5370, 0.0f, 1.0f);
  }
  Vec3 Afa230(void* comp, float f, const Vec3& in) override {
    Script& s = S();
    s.call(kAfa230);
    s.put<uint64_t>(uint64_t(comp));
    s.put(bits(f));
    s.put(in);
    return AnyVec(kAfa230, 2);
  }
  Vec3 E9d9a60(void* comp) override {
    Script& s = S();
    s.call(kE9d9a60);
    s.put<uint64_t>(uint64_t(comp));
    const uint64_t a = s.ans(kE9d9a60);
    Rng r(a);
    return (a & 7) == 0 ? Vec3{r.chance(50) ? 0.0f : r.chance(50) ? 9e-5f : 1e-4f, r.chance(50) ? 0.0f : 1e-4f, r.chance(50) ? 0.0f : -9e-5f} : AnyVec(kE9d9a60, 1);
  }
  void* E3f6410() override {
    S().call(kE3f6410);
    return MiscPtr(2);
  }
  void* E3675360() override {
    S().call(kE3675360);
    return MiscPtr(3);
  }
  void* E3675a90(void* comp, void* key) override {
    Script& s = S();
    s.call(kE3675a90);
    s.put<uint64_t>(uint64_t(comp));
    s.put<uint64_t>(uint64_t(key));
    s.put<uint64_t>(0);
    return CompOrNull(kE3675a90);
  }
  const uint8_t* E3f68c0() override {
    S().call(kE3f68c0);
    return MiscPtr(0);
  }
  const uint8_t* E3f5ba0() override {
    S().call(kE3f5ba0);
    return MiscPtr(1);
  }
  bool E3674f80(void* comp, uint32_t v) override {
    Script& s = S();
    s.call(kE3674f80);
    s.put<uint64_t>(uint64_t(comp));
    s.put(v);
    return (s.ans(kE3674f80) & 1) != 0;
  }
  Vec3 E8a2e70(void* comp) override {
    Script& s = S();
    s.call(kE8a2e70);
    s.put<uint64_t>(uint64_t(comp));
    const Vec3 v = AnyVec(kE8a2e70, 2);
    std::memcpy(s.w->vecOut[1], &v, sizeof v);
    return v;
  }
  uint64_t E354cbb0(void* comp) override {
    Script& s = S();
    s.call(kE354cbb0);
    s.put<uint64_t>(uint64_t(comp));
    return s.ans(kE354cbb0);
  }
  Vec3 E3f8490(const Vec3& a, const Vec3& b, uint64_t x, uint32_t y) override {
    Script& s = S();
    s.call(kE3f8490);
    s.put(a);
    s.put(b);
    s.put(x);
    s.put(y);
    return AnyVec(kE3f8490, 2);
  }
  void OrientationHints(SyncedAnimManager& m) override {
    S().call(kHints);
    S().put<uint64_t>(uint64_t(&m));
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
  e.patch_jump(0x3967b0, (void*)&s_actorMatrix);
  e.patch_jump(0x2afa210, (void*)&s_platQuery);
  e.patch_jump(0x3533c10, (void*)&s_platPoint);
  e.patch_jump(0x3533ae0, (void*)&s_platDir);
  e.patch_jump(0x3257000, (void*)&s_range);
  e.patch_jump(0x28cbd60, (void*)&s_rootDelta);
  e.patch_jump(0x28ce990, (void*)&s_compTag);
  e.patch_jump(0x28ce590, (void*)&s_setRate);
  e.patch_jump(0x28d3e60, (void*)&s_release);
  e.patch_jump(0x28a8970, (void*)&s_entity);
  e.patch_jump(0x28cc750, (void*)&s_layerTime);
  e.patch_jump(0x3256630, (void*)&s_begin);
  e.patch_jump(0x28d7820, (void*)&s_events);
  e.patch_jump(0x28d79e0, (void*)&s_pose);
  e.patch_jump(0x3a79670, (void*)&s_ctor<0>);
  e.patch_jump(0x3a797d0, (void*)&s_ctor<1>);
  e.patch_jump(0x30a38f0, (void*)&s_deser);
  e.patch_jump(0x3a7afd0, (void*)&s_dtorA<0>);
  e.patch_jump(0x3a798f0, (void*)&s_dtorB<0>);
  e.patch_jump(0x3a7b0a0, (void*)&s_dtorA<1>);
  e.patch_jump(0x3a79970, (void*)&s_dtorB<1>);
  e.patch_jump(0x36a1160, (void*)&s_hints);
  e.patch_jump(0x29ba820, (void*)&s_stateDt);
  e.patch_jump(0x29ba760, (void*)&s_actorPos);
  e.patch_jump(0x29becd0, (void*)&s_fromListB);
  e.patch_jump(0xfaa950, (void*)&s_faa950);
  e.patch_jump(0x28a5370, (void*)&s_e28a5370);
  e.patch_jump(0xafa230, (void*)&s_afa230);
  e.patch_jump(0x9d9a60, (void*)&s_e9d9a60);
  e.patch_jump(0x3f6410, (void*)&s_e3f6410);
  e.patch_jump(0x3675360, (void*)&s_e3675360);
  e.patch_jump(0x3675a90, (void*)&s_e3675a90);
  e.patch_jump(0x3f68c0, (void*)&s_e3f68c0);
  e.patch_jump(0x3f5ba0, (void*)&s_e3f5ba0);
  e.patch_jump(0x3674f80, (void*)&s_e3674f80);
  e.patch_jump(0x8a2e70, (void*)&s_e8a2e70);
  e.patch_jump(0x354cbb0, (void*)&s_e354cbb0);
  e.patch_jump(0x3f8490, (void*)&s_e3f8490);
  e.patch_jump(0x38d0920, (void*)&s_append);
  e.patch_jump(0x38d0c60, (void*)&s_entryAt);
  e.patch_jump(0x38d0c80, (void*)&s_guestEntry);
  e.patch_jump(0x29ba730, (void*)&s_ownerId);
  e.patch_jump(0x2afa600, (void*)&s_locJoint);
  e.patch_jump(0x29b9ef0, (void*)&s_handler);
  e.patch_jump(0x32582c0, (void*)&s_ignored);
  for (auto& vt : gEvVt) {
    vt[0x38 / 8] = (const void*)&s_evVf38;
    vt[0x48 / 8] = (const void*)&s_evVf48;
    vt[0x50 / 8] = (const void*)&s_evVf50;
  }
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
  // SyncedAnimManagerGame's vf10 / vf11 / vf12: the exe's own functions
  w.mgrVt[0x50 / 8] = reinterpret_cast<const void*>(img() + 0x16ec2b0);
  w.mgrVt[0x58 / 8] = reinterpret_cast<const void*>(img() + 0x16ec510);
  w.mgrVt[0x60 / 8] = reinterpret_cast<const void*>(img() + 0x16ec580);
}

}  // namespace sam
