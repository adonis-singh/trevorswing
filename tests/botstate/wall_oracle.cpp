// Oracle tests of BotStateWallStuck (port/botstate/wall_stuck.cpp, msm2/wall_stuck.h): the original functions from Spider-Man2.exe beside the port on random state objects, actors and callee answers.
// Done: the joint matrix 0x8970c0, the plane 0x8971c0, the directions 0x8960f0, vf7 0x896270, the peel-off 0x897670, the placement 0x898750, the push-off cast 0x898100, 0x898430 and the update vf10 0x897b80.
// Mat4_Mul 0x31151c0 and the vtable slot 7 run real; every other callee (WallEnv in the header) is a logging stub answering from the case's random stream, the same answers for the original and the port.
// The logs (callee, arguments by bits, the bytes behind pointers the callee reads) and the state, event and filter bytes are compared. Needs the game files. Usage: botstate_wall_oracle <recordings> <test set> [cases]
#include <bit>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_stuck.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::botstate;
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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
};
float bits(uint32_t b) { return std::bit_cast<float>(b); }
float pick(Rng& r) {
  static const uint32_t k[] = {0x0, 0x80000000, 0x3f800000, 0xbf800000, 0x7f800000, 0xff800000, 0x7fc00000, 0x7fc00001, 0xffc00002, 0x7f7fffff, 0x1, 0x3c23d70a, 0x38d1b717, 0x3e800000, 0x3eb33333, 0x3d4ccccd};
  switch (r.next() % 5) {
    case 0: return bits(k[r.next() % (sizeof k / sizeof *k)]);
    case 1: return r.uni(-1e-3f, 1e-3f);
    case 2: return r.uni(-2.0f, 2.0f);
    default: return r.uni(-100.0f, 100.0f);
  }
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void fillRandom(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}

enum Id : uint32_t {
  kResolveEntity = 1, kResolve32, kGraph, kGraphRequest, kGraphBlend, kWarpQuery, kWarpTime, kWarpDone, kMoveBody, kReleaseClip, kMover, kHandleOf, kPostBus, kEventBuilder, kFillContact, kSetTracked,
  kComponent, kCollResult, kCollValid, kCollHitPos, kCollHitId, kCollHitCount, kCollHitActor, kCompTable, kCompList, kFilterInit, kFilterGroupOf, kFilterAddGroup, kFilterIgnoreActor, kFilterSetMode,
  kFilterIgnoreHandle, kFilterRelease, kCastRay, kCastSweep
};

// One case: the fake game objects, the logs of the two sides and the answer stream.
struct Ctx {
  std::vector<uint8_t> log[2];
  Rng answers{0};
  uint64_t seed = 0;
  int slot[2] = {};
  alignas(16) uint8_t s[0x1e0] = {}, vt[0x100] = {}, selfActor[0x100] = {}, selfObject[0x100] = {}, target[0x100] = {}, object[0x400] = {}, skeleton[0x200] = {}, table[0x20] = {}, joints[64 * 8] = {};
  alignas(16) uint8_t event[0x200] = {}, eventPristine[0x200] = {}, comp[3][0x400] = {}, result[3][0x40] = {}, hitActor[0x100] = {}, graph[16] = {}, mover[16] = {}, builder[16] = {};
  uint32_t ids[8] = {}, handles[4] = {};
  Vec3 hits[4] = {};
  bool hasEntity = true, hasActor32 = true, moverMustExist = false, postMustExist = false;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void bytes(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
void call(int who, Id id) { val(who, uint32_t(id)); }
uint64_t answer() { return c.answers.next(); }
bool chance(int pct) { return int(answer() % 100) < pct; }
// A pointer into the state is logged by its offset, any other fake object by its address (equal for both sides).
void ptrInState(int who, const void* p) { val(who, int64_t(static_cast<const uint8_t*>(p) - c.s)); }
void fillFrom(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; ++i) p[i] = uint8_t(answer());
}
void mixFilter(uint8_t* f, uint64_t tag, uint64_t v) {
  uint64_t h = tag * 0x9e3779b97f4a7c15ull ^ v;
  for (int i = 0; i < 0x20; ++i) f[i] ^= uint8_t((h = h * 6364136223846793005ull + 1442695040888963407ull) >> 56);
}

// ---- the callees: one function per callee, shared by the original's stubs and the port's WallEnv ----
const uint8_t* b_entity(int w, const void* h) {
  call(w, kResolveEntity), val(w, ld<uint64_t>(static_cast<const uint8_t*>(h)));
  return c.hasEntity ? c.target : nullptr;
}
const uint8_t* b_actor32(int w, const void* h) {
  call(w, kResolve32), val(w, ld<uint32_t>(static_cast<const uint8_t*>(h)));
  return c.hasActor32 ? c.target : nullptr;
}
void* b_graph(int w) { return call(w, kGraph), c.graph; }
void b_graphRequest(int w, void* g, uint32_t clip, uint32_t z, float blend, uint64_t z2) {
  call(w, kGraphRequest), val(w, g), val(w, clip), val(w, z), val(w, blend), val(w, z2);
}
void b_graphBlend(int w, void* g, float v, uint32_t z) { call(w, kGraphBlend), val(w, g), val(w, v), val(w, z); }
void b_warpQuery(int w, void* g, uint8_t* a, uint8_t* b, uint64_t z, const void* args) {
  call(w, kWarpQuery), val(w, g), val(w, z), bytes(w, args, sizeof(WarpArgs));
  fillFrom(a, 12), fillFrom(b, 12);
}
float b_warpTime(int w, void* g, uint32_t z) {
  call(w, kWarpTime), val(w, g), val(w, z);
  return chance(30) ? bits(uint32_t(answer())) : float(answer() % 4000) * 0.001f;
}
uint8_t b_warpDone(int w, void* g, float t, uint32_t z) { return call(w, kWarpDone), val(w, g), val(w, t), val(w, z), uint8_t(chance(15) ? answer() : 0); }
void b_moveBody(int w, const uint8_t* p, const uint8_t* d, const uint8_t* u, float dt) {
  call(w, kMoveBody), bytes(w, p, 12), bytes(w, d, 12), bytes(w, u, 12), val(w, dt);
}
void b_releaseClip(int w, uint32_t clip, uint32_t z, float t) { call(w, kReleaseClip), val(w, clip), val(w, z), val(w, t); }
void* b_mover(int w) {
  call(w, kMover);
  return !c.moverMustExist && chance(25) ? nullptr : c.mover;
}
const uint32_t* b_handleOf(int w, const void* holder, void*) {
  call(w, kHandleOf), val(w, holder);
  uint32_t& h = c.handles[c.slot[w]++ & 3];
  return h = uint32_t(answer()), &h;
}
uint8_t* b_postBus(int w, uint32_t hash, uint32_t handle, uint32_t payload, uint32_t one, uint8_t b28, uint64_t q30, uint32_t d38, uint8_t b40, float f48, float f50, uint64_t q58, uint64_t q60) {
  call(w, kPostBus), val(w, hash), val(w, handle), val(w, payload), val(w, one), val(w, b28), val(w, q30), val(w, d38), val(w, b40), val(w, f48), val(w, f50), val(w, q58), val(w, q60);
  return !c.postMustExist && chance(20) ? nullptr : c.event;
}
void* b_builder(int w) { return call(w, kEventBuilder), c.builder; }
void b_fillContact(int w, void* b, uint8_t* ev, const void* n, const void* p, const void* u, uint32_t k) {
  call(w, kFillContact), val(w, b), val(w, ev), ptrInState(w, n), ptrInState(w, p), ptrInState(w, u), val(w, k);
  if (ev) fillFrom(ev + 0x100, 0x20);
}
void b_setTracked(int w, uint8_t* var, uint8_t v) {
  call(w, kSetTracked), ptrInState(w, var), val(w, v);
  var[0] = v;
}
const uint8_t* b_component(int w, const void* h) {
  call(w, kComponent), ptrInState(w, h);
  return chance(25) ? nullptr : c.comp[(static_cast<const uint8_t*>(h) - c.s - 0x100) / 4 % 3];
}
const uint8_t* resultOf(const void* h) { return c.result[(static_cast<const uint8_t*>(h) - c.s - 0x116) / 4 % 3]; }
const uint8_t* b_collResult(int w, const void* h) {
  call(w, kCollResult), ptrInState(w, h);
  return chance(20) ? nullptr : resultOf(h);
}
uint8_t b_collValid(int w, const void* h) { return call(w, kCollValid), ptrInState(w, h), uint8_t(chance(80) ? 1 + answer() % 3 : 0); }
const Vec3* b_collHitPos(int w, const uint8_t* r, uint32_t i) {
  call(w, kCollHitPos), val(w, r), val(w, i);
  Vec3& h = c.hits[c.slot[w]++ & 3];
  const uint8_t* axisBase = c.s + (chance(50) ? 0x1a0 : 0x1ac);
  const Vec3 pt = ld<Vec3>(c.s + 0x194), ax = ld<Vec3>(axisBase);
  if (chance(30)) {  // on the 0.25 gate, within a few ulps
    const float d = std::bit_cast<float>(uint32_t(0x3e800000 + int(answer() % 7) - 3)) * (chance(50) ? 1.0f : -1.0f);
    h = {pt.x + ax.x * d, pt.y + ax.y * d, pt.z + ax.z * d};
  } else if (chance(70)) {
    const float d = float(int(answer() % 9) - 4) * 0.1f;
    h = {pt.x + ax.x * d, pt.y + ax.y * d, pt.z + ax.z * d};
  } else {
    h = {bits(uint32_t(answer())), bits(uint32_t(answer())), float(answer() % 100)};
  }
  return &h;
}
const uint32_t* b_collHitId(int w, const uint8_t* r, uint32_t i) {
  call(w, kCollHitId), val(w, r), val(w, i);
  return &c.ids[answer() % 5];
}
int32_t b_collHitCount(int w, const uint8_t* r) { return call(w, kCollHitCount), val(w, r), int32_t(answer() % 11) - 1; }
const uint8_t* b_collHitActor(int w, const uint8_t* r, uint32_t i) {
  call(w, kCollHitActor), val(w, r), val(w, i);
  return chance(15) ? nullptr : c.hitActor;
}
const uint8_t* b_compTable(int w, const uint8_t* t, uint64_t cls) { return call(w, kCompTable), val(w, t), val(w, cls), chance(45) ? nullptr : c.comp[0]; }
const uint8_t* b_compList(int w, const uint8_t* t, uint64_t cls) { return call(w, kCompList), val(w, t), val(w, cls), chance(45) ? nullptr : c.comp[1]; }
void b_filterInit(int w, uint8_t* f, uint32_t v) { call(w, kFilterInit), val(w, v), fillFrom(f, 0x20); }
uint64_t b_filterGroupOf(int w, const uint8_t* a) { return call(w, kFilterGroupOf), val(w, a), answer(); }
void b_filterAddGroup(int w, uint8_t* f, uint64_t g) { call(w, kFilterAddGroup), val(w, g), mixFilter(f, 1, g); }
void b_filterIgnoreActor(int w, uint8_t* f, const uint8_t* a) { call(w, kFilterIgnoreActor), val(w, a), mixFilter(f, 2, uint64_t(a)); }
void b_filterSetMode(int w, uint8_t* f, uint32_t m) { call(w, kFilterSetMode), val(w, m), mixFilter(f, 3, m); }
void b_filterIgnoreHandle(int w, uint8_t* f, uint32_t h) { call(w, kFilterIgnoreHandle), val(w, h), mixFilter(f, 4, h); }
void b_filterRelease(int w, const uint8_t* f) { call(w, kFilterRelease), bytes(w, f, 0x20); }
const uint8_t* b_cast(int w, Id id, uint8_t* out, const uint8_t* f, const uint8_t* from, const uint8_t* to, float radius, uint8_t mode, const char* src) {
  call(w, id), bytes(w, f, 0x20), bytes(w, from, 12);
  if (to) bytes(w, to, 12);
  val(w, radius), val(w, mode), bytes(w, src, std::strlen(src) + 1);
  put<uint32_t>(out, uint32_t(answer()));  // the cast writes the query handle into the caller's buffer and returns it
  return out;
}

// The original's stubs (ms_abi; the second argument of the ones with a vtable slot is `this`).
MSABI void* s_entity(void* h, uint64_t) { return const_cast<uint8_t*>(b_entity(1, h)); }
MSABI void* s_actor32(void* h) { return const_cast<uint8_t*>(b_actor32(1, h)); }
MSABI void* s_graph(void*) { return b_graph(1); }
MSABI void s_graphRequest(void* g, void*, uint32_t clip, uint32_t z, float blend, uint64_t z2) { b_graphRequest(1, g, clip, z, blend, z2); }
MSABI void s_graphBlend(void* g, float v, uint32_t z) { b_graphBlend(1, g, v, z); }
MSABI void s_warpQuery(void* g, void* a, void* b, uint64_t z, const void* args) { b_warpQuery(1, g, static_cast<uint8_t*>(a), static_cast<uint8_t*>(b), z, args); }
MSABI float s_warpTime(void* g, uint32_t z) { return b_warpTime(1, g, z); }
MSABI uint8_t s_warpDone(void* g, float t, uint32_t z) { return b_warpDone(1, g, t, z); }
MSABI void s_moveBody(void*, const uint8_t* p, const uint8_t* d, const uint8_t* u, float dt) { b_moveBody(1, p, d, u, dt); }
MSABI uint8_t s_releaseClip(void*, uint32_t clip, uint32_t z, float t) { return b_releaseClip(1, clip, z, t), 0; }
MSABI void* s_mover(void*) { return b_mover(1); }
MSABI const void* s_handleOf(const void* holder, void* buffer) { return b_handleOf(1, holder, buffer); }
MSABI void* s_postBus(void*, uint32_t hash, uint32_t handle, const uint32_t* payload, uint32_t one, uint8_t b28, uint64_t q30, uint32_t d38, uint8_t b40, float f48, float f50, uint64_t q58, uint64_t q60) {
  return b_postBus(1, hash, handle, *payload, one, b28, q30, d38, b40, f48, f50, q58, q60);
}
MSABI void* s_builder(void*) { return b_builder(1); }
MSABI void s_fillContact(void* b, uint8_t* ev, const void* n, const void* p, const void* u, uint32_t k) { b_fillContact(1, b, ev, n, p, u, k); }
MSABI void s_setTracked(uint8_t* var, uint8_t v) { b_setTracked(1, var, v); }
MSABI const void* s_component(const void* h) { return b_component(1, h); }
MSABI const void* s_collResult(const void* h) { return b_collResult(1, h); }
MSABI uint8_t s_collValid(const void* h) { return b_collValid(1, h); }
MSABI const void* s_collHitPos(const uint8_t* r, uint32_t i) { return b_collHitPos(1, r, i); }
MSABI const void* s_collHitId(const uint8_t* r, uint32_t i) { return b_collHitId(1, r, i); }
MSABI int32_t s_collHitCount(const uint8_t* r) { return b_collHitCount(1, r); }
MSABI const void* s_collHitActor(const uint8_t* r, uint32_t i) { return b_collHitActor(1, r, i); }
uint64_t exeBase;
MSABI const void* s_compTable(const uint8_t* t, uint64_t cls) { return b_compTable(1, t, cls - exeBase); }
MSABI const void* s_compList(const uint8_t* t, uint64_t cls) { return b_compList(1, t, cls - exeBase); }
MSABI void s_filterInit(uint8_t* f, uint32_t v) { b_filterInit(1, f, v); }
MSABI uint64_t s_filterGroupOf(const uint8_t* a) { return b_filterGroupOf(1, a); }
MSABI void s_filterAddGroup(uint8_t* f, uint64_t g) { b_filterAddGroup(1, f, g); }
MSABI void s_filterIgnoreActor(uint8_t* f, const uint8_t* a) { b_filterIgnoreActor(1, f, a); }
MSABI void s_filterSetMode(uint8_t* f, uint32_t m) { b_filterSetMode(1, f, m); }
MSABI void s_filterIgnoreHandle(uint8_t* f, uint32_t h) { b_filterIgnoreHandle(1, f, h); }
MSABI void s_filterRelease(const uint8_t* f) { b_filterRelease(1, f); }
MSABI const void* s_castRay(void*, uint8_t* out, const uint8_t* f, const uint8_t* from, float radius, uint8_t mode, const char* src) { return b_cast(1, kCastRay, out, f, from, nullptr, radius, mode, src); }
MSABI const void* s_castSweep(void*, uint8_t* out, const uint8_t* f, const uint8_t* from, const uint8_t* to, float radius, uint8_t mode, const char* src) {
  return b_cast(1, kCastSweep, out, f, from, to, radius, mode, src);
}

struct Port final : WallEnv {
  const uint8_t* ResolveEntity(const uint64_t* h) override { return b_entity(0, h); }
  const uint8_t* ResolveActor32(const uint32_t* h) override { return b_actor32(0, h); }
  void* AnimGraph() override { return b_graph(0); }
  void AnimGraphRequest(void* g, uint32_t clip, uint32_t z, float blend, uint64_t z2) override { b_graphRequest(0, g, clip, z, blend, z2); }
  void AnimGraphBlend(void* g, float v, uint32_t z) override { b_graphBlend(0, g, v, z); }
  void WarpQuery(void* g, Vec3* a, Vec3* b, uint64_t z, const WarpArgs& args) override { b_warpQuery(0, g, reinterpret_cast<uint8_t*>(a), reinterpret_cast<uint8_t*>(b), z, &args); }
  float WarpTime(void* g, uint32_t z) override { return b_warpTime(0, g, z); }
  bool WarpDone(void* g, float t, uint32_t z) override { return b_warpDone(0, g, t, z) != 0; }
  void MoveBody(const Vec3* p, const Vec3* d, const Vec3* u, float dt) override {
    b_moveBody(0, reinterpret_cast<const uint8_t*>(p), reinterpret_cast<const uint8_t*>(d), reinterpret_cast<const uint8_t*>(u), dt);
  }
  void ReleaseClip(uint32_t clip, uint32_t z, float t) override { b_releaseClip(0, clip, z, t); }
  void* Mover() override { return b_mover(0); }
  const uint32_t* HandleOf(const void* holder, void* buffer) override { return b_handleOf(0, holder, buffer); }
  uint8_t* PostBus(const BusPost& p) override { return b_postBus(0, p.hash, p.handle, p.payload, p.one, p.b28, p.q30, p.d38, p.b40, p.f48, p.f50, p.q58, p.q60); }
  void* EventBuilder() override { return b_builder(0); }
  void FillContactEvent(void* b, uint8_t* ev, const Vec3* n, const Vec3* p, const Vec3* u, uint32_t k) override { b_fillContact(0, b, ev, n, p, u, k); }
  void SetTracked(uint8_t* var, uint8_t v) override { b_setTracked(0, var, v); }
  const uint8_t* Component(const uint32_t* h) override { return b_component(0, h); }
  const uint8_t* CollResult(const uint8_t* h) override { return b_collResult(0, h); }
  bool CollValid(const uint8_t* h) override { return b_collValid(0, h) != 0; }
  const Vec3* CollHitPosition(const uint8_t* r, uint32_t i) override { return b_collHitPos(0, r, i); }
  const uint32_t* CollHitId(const uint8_t* r, uint32_t i) override { return b_collHitId(0, r, i); }
  int32_t CollHitCount(const uint8_t* r) override { return b_collHitCount(0, r); }
  const uint8_t* CollHitActor(const uint8_t* r, uint32_t i) override { return b_collHitActor(0, r, i); }
  const uint8_t* ComponentByTable(const uint8_t* t, uint64_t cls) override { return b_compTable(0, t, cls); }
  const uint8_t* ComponentByList(const uint8_t* t, uint64_t cls) override { return b_compList(0, t, cls); }
  void FilterInit(uint8_t* f, uint32_t v) override { b_filterInit(0, f, v); }
  uint64_t FilterGroupOf(const uint8_t* a) override { return b_filterGroupOf(0, a); }
  void FilterAddGroup(uint8_t* f, uint64_t g) override { b_filterAddGroup(0, f, g); }
  void FilterIgnoreActor(uint8_t* f, const uint8_t* a) override { b_filterIgnoreActor(0, f, a); }
  void FilterSetMode(uint8_t* f, uint32_t m) override { b_filterSetMode(0, f, m); }
  void FilterIgnoreHandle(uint8_t* f, uint32_t h) override { b_filterIgnoreHandle(0, f, h); }
  void FilterRelease(uint8_t* f) override { b_filterRelease(0, f); }
  const uint8_t* CastRay(uint8_t* out, const uint8_t* f, const Vec3* from, float radius, uint8_t mode, const char* src) override {
    return b_cast(0, kCastRay, out, f, reinterpret_cast<const uint8_t*>(from), nullptr, radius, mode, src);
  }
  const uint8_t* CastSweep(uint8_t* out, const uint8_t* f, const Vec3* from, const Vec3* to, float radius, uint8_t mode, const char* src) override {
    return b_cast(0, kCastSweep, out, f, reinterpret_cast<const uint8_t*>(from), reinterpret_cast<const uint8_t*>(to), radius, mode, src);
  }
};

void randomCase(Rng& r) {
  fillRandom(r, c.s, sizeof c.s);
  for (auto* p : {c.selfActor, c.selfObject, c.target, c.object, c.hitActor}) fillRandom(r, p, 0x100);
  fillRandom(r, c.object + 0x100, 0x300);
  fillRandom(r, c.joints, sizeof c.joints);
  fillRandom(r, c.eventPristine, sizeof c.eventPristine);
  for (auto& comp : c.comp) fillRandom(r, &comp[0], 0x400);
  for (auto& res : c.result) fillRandom(r, &res[0], 0x40);
  for (auto& id : c.ids) id = uint32_t(r.next() % 5);
  for (int q = 0; q < 16; ++q) put<float>(c.object + 4 * q, r.chance(20) ? pick(r) : r.uni(-3.0f, 3.0f));
  for (int q = 0; q < 128; ++q) put<float>(c.joints + 4 * q, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
  for (int q = 0; q < 16; ++q) put<float>(c.selfObject + 4 * q, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
  c.object[0x5f] = r.chance(80) ? 0 : uint8_t(r.next());
  put<uint16_t>(c.table + 2, uint16_t(r.next() % 8));
  put<const void*>(c.target, r.chance(90) ? c.object : nullptr);
  put<const void*>(c.selfActor, r.chance(92) ? c.selfObject : nullptr);
  put<const void*>(c.object + 0x80, c.skeleton);
  put<const void*>(c.object + 0xd8, c.joints);
  put<const void*>(c.skeleton + 0x138, r.chance(90) ? c.table : nullptr);
  c.target[0x10] = r.chance(60) ? uint8_t(r.next() | 1) : uint8_t(r.next() & ~1u);
  for (auto& res : c.result) put<uint16_t>(&res[0xa], uint16_t(r.chance(10) ? r.next() : r.next() % 11));
  for (auto& comp : c.comp) {
    put<uint16_t>(&comp[0x3d6], r.chance(60) ? uint16_t(r.next() % 9) : uint16_t(r.next()));
    put<uint32_t>(&comp[0x290], r.chance(40) ? 0 : uint32_t(r.next()));
    comp[0x4c] = r.chance(50) ? 0 : uint8_t(r.next());
  }
  put<uint16_t>(c.hitActor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
  c.hasEntity = r.chance(80), c.hasActor32 = r.chance(80);
  put<const void*>(c.s, c.vt);
  put<const void*>(c.s + 0x18, c.selfActor);
  if (r.chance(25)) put<uint64_t>(c.s + 0x9c, 0);
  if (r.chance(15)) put<uint32_t>(c.s + 0xa4, 0);
  put<int16_t>(c.s + 0xd4, r.chance(30) ? int16_t(-1 - int(r.next() % 3)) : int16_t(r.next() % 10));
  for (uint32_t off : {0xb0u, 0xb4u, 0xb8u, 0xbcu, 0xc0u, 0xc4u, 0xc8u, 0xccu, 0xd0u}) put<float>(c.s + off, r.chance(20) ? pick(r) : r.uni(-50.0f, 50.0f));
  for (uint32_t off : {0x10cu, 0x110u, 0x1d0u, 0x1d4u}) put<float>(c.s + off, r.chance(30) ? pick(r) : r.uni(0.0f, 2.0f));
  put<float>(c.s + 0x1d8, r.chance(40) ? 0.165f : r.chance(20) ? 0.1f : pick(r));
  if (r.chance(10)) for (uint32_t off : {0xbcu, 0xc0u, 0xc4u}) put<float>(c.s + off, r.uni(-1e-6f, 1e-6f));
  for (uint32_t off = 0x154; off < 0x194; off += 4) put<float>(c.s + off, r.chance(20) ? pick(r) : r.uni(-3.0f, 3.0f));
  for (uint32_t off = 0x194; off < 0x1b8; off += 4) put<float>(c.s + off, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
  put<uint32_t>(c.s + 0xdc, r.chance(30) ? 8 : uint32_t(5 + r.next() % 5));
  put<uint32_t>(c.s + 0x1bc, r.chance(30) ? 0x3444af63u : r.chance(40) ? 0xfc9d388bu : uint32_t(r.next()));
  put<uint32_t>(c.s + 0xd8, r.chance(60) ? uint32_t(-1) : uint32_t(r.next()));
  c.s[0xf4] = r.chance(40) ? 0 : r.chance(60) ? 1 : uint8_t(r.next());
  c.s[0x114] = r.chance(30) ? uint8_t(r.next()) : 0;
  c.s[0x1b8] = r.chance(70) ? 0 : uint8_t(r.next());
  c.s[0x145] = r.chance(50) ? 0 : uint8_t(r.next());
  c.s[0x144] = c.s[0x145] == 0 ? 0 : uint8_t(r.next() % 9);
  for (uint32_t off = 0x124; off < 0x144; off += 4) put<uint32_t>(c.s + off, uint32_t(r.next() % 5));
  if (r.chance(8)) {  // the pivot on the target: kind 8, offset 0, the world point at the object's translation
    put<uint32_t>(c.s + 0xdc, 8), put<float>(c.s + 0x1d8, 0.0f);
    std::memcpy(c.s + 0x194, c.selfObject + 0x30, 12);
    for (uint32_t off : {0x1a0u, 0x1a4u, 0x1a8u}) put<float>(c.s + off, r.uni(-1.0f, 1.0f));
  }
  if (r.chance(40)) put<uint32_t>(c.s + 0x1c8, 0);
  if (r.chance(40)) put<uint32_t>(c.s + 0x1c4, 0);
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  exeBase = o.exe.base;
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"botstate_wall_oracle"};
  Rng r(7);
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(&o.exe.ref<uint8_t>(0xa019980), identity, sizeof identity);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0x34d2d20, (const void*)&s_entity},         {0x28a8970, (const void*)&s_actor32},          {0x32e9030, (const void*)&s_graph},          {0x28c7080, (const void*)&s_graphRequest},
                 {0x28ce590, (const void*)&s_graphBlend},     {0x28c7f70, (const void*)&s_warpQuery},        {0x28cc750, (const void*)&s_warpTime},       {0x28cb900, (const void*)&s_warpDone},
                 {0x36751d0, (const void*)&s_mover},          {0x29ba730, (const void*)&s_handleOf},         {0x2a3eea0, (const void*)&s_postBus},        {0x32e9040, (const void*)&s_builder},
                 {0x3f3ed0, (const void*)&s_fillContact},     {0x3676910, (const void*)&s_setTracked},       {0x29bd7b0, (const void*)&s_component},      {0x2beea10, (const void*)&s_collResult},
                 {0x2beead0, (const void*)&s_collValid},      {0x2bf1a40, (const void*)&s_collHitPos},       {0x2bf1a00, (const void*)&s_collHitId},      {0x2bf18b0, (const void*)&s_collHitCount},
                 {0x2bf1720, (const void*)&s_collHitActor},   {0x29bd860, (const void*)&s_compTable},        {0x29bea20, (const void*)&s_compList},       {0x2bcdee0, (const void*)&s_filterInit},
                 {0x2be4170, (const void*)&s_filterGroupOf},  {0x2bd6cd0, (const void*)&s_filterAddGroup},   {0x2bd6bc0, (const void*)&s_filterIgnoreActor}, {0x2bce250, (const void*)&s_filterSetMode},
                 {0x2bd6dd0, (const void*)&s_filterIgnoreHandle}, {0x2bd6b90, (const void*)&s_filterRelease}, {0x2c00680, (const void*)&s_castRay},      {0x2c00900, (const void*)&s_castSweep}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // the fake vtable: slot 7 is the real vf7, 20 and 26 are the callee stubs
  put<const void*>(c.vt + 7 * 8, o.fn<const void*>(0x896270));
  put<const void*>(c.vt + 20 * 8, (const void*)&s_moveBody);
  put<const void*>(c.vt + 26 * 8, (const void*)&s_releaseClip);
  auto o_matrix = o.fn<MSABI void (*)(void*)>(0x8970c0);
  auto o_plane = o.fn<MSABI void (*)(void*)>(0x8971c0);
  auto o_dirs = o.fn<MSABI void (*)(void*, void*, void*)>(0x8960f0);
  auto o_vf7 = o.fn<MSABI uint8_t (*)(void*)>(0x896270);
  auto o_peelOff = o.fn<MSABI void (*)(void*)>(0x897670);
  auto o_placement = o.fn<MSABI void (*)(void*, float)>(0x898750);
  auto o_pushOff = o.fn<MSABI void (*)(void*, const void*, const void*)>(0x898100);
  auto o_peeled = o.fn<MSABI void (*)(void*, float)>(0x898430);
  auto o_update = o.fn<MSABI void (*)(void*, float)>(0x897b80);
  static Port port;
  auto* ws = reinterpret_cast<WallStuck*>(c.s);
  for (int i = 0; i < n; ++i) {
    randomCase(r);
    c.seed = r.next();
    uint8_t pristine[sizeof c.s];
    std::memcpy(pristine, c.s, sizeof pristine);
    const float dt = r.chance(10) ? pick(r) : r.uni(0.0f, 0.1f);
    const Vec3 from = r.chance(30) ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{pick(r), pick(r), pick(r)};
    Vec3 to = r.chance(35) ? from : Vec3{pick(r), pick(r), pick(r)};
    if (r.chance(20)) to.x = from.x + 0.00005f;
    if (r.chance(30)) {  // one component on the 0.0001 gate, within an ulp
      const float gate = std::bit_cast<float>(uint32_t(0x38d1b717 + int(r.next() % 3) - 1)) * (r.chance(50) ? 1.0f : -1.0f);
      to = from;
      (&to.x)[r.next() % 3] += gate;
    }
    // one function on the same state and the same answers, original then port: compares the logs, the state, the event buffer
    const auto run = [&](const char* what, bool moverMustExist, bool postMustExist, auto&& original, auto&& portCall) {
      c.moverMustExist = moverMustExist, c.postMustExist = postMustExist;
      uint8_t want[sizeof c.s], wantEvent[sizeof c.event];
      uint64_t wantResult = 0, gotResult = 0;
      c.log[0].clear(), c.log[1].clear();
      for (int side = 0; side < 2; ++side) {
        std::memcpy(c.s, pristine, sizeof pristine);
        std::memcpy(c.event, c.eventPristine, sizeof c.event);
        c.slot[0] = c.slot[1] = 0;
        c.answers = Rng(c.seed);
        if (side == 0) wantResult = original();
        else gotResult = portCall();
        if (side == 0) std::memcpy(want, c.s, sizeof want), std::memcpy(wantEvent, c.event, sizeof wantEvent);
      }
      k.eq_bytes(c.log[0], c.log[1], what, i);  // log[0] is the port's (who 0), log[1] the original's (who 1)
      k.eq_bytes({c.s, sizeof c.s}, {want, sizeof want}, what, i);
      k.eq_bytes({c.event, sizeof c.event}, {wantEvent, sizeof wantEvent}, what, i);
      k.eq_u32(uint32_t(gotResult), uint32_t(wantResult), what, i);
    };
    run("0x8970c0 (joint matrix)", false, false, [&] { return o_matrix(c.s), 0; }, [&] { return UpdateJointMatrix(*ws, port), 0; });
    run("0x8971c0 (plane)", false, false, [&] { return o_plane(c.s), 0; }, [&] { return TransformPlane(*ws), 0; });
    run("0x896270 (vf7)", false, false, [&] { return o_vf7(c.s); }, [&] { return Inactive(*ws, port); });
    run("0x897670 (peel-off)", false, false, [&] { return o_peelOff(c.s), 0; }, [&] { return PeelOff(*ws, port), 0; });
    run("0x898750 (placement)", true, true, [&] { return o_placement(c.s, dt), 0; }, [&] { return Placement(*ws, port, dt), 0; });
    run("0x898100 (push-off cast)", false, false, [&] { return o_pushOff(c.s, &from, &to), 0; }, [&] { return UpdatePushOffTest(*ws, port, from, to), 0; });
    run("0x898430 (peeled)", false, false, [&] { return o_peeled(c.s, dt), 0; }, [&] { return Peeled(*ws, port, dt), 0; });
    run("0x897b80 (update)", true, true, [&] { return o_update(c.s, dt), 0; }, [&] { return Update(*ws, port, dt), 0; });
    {
      Vec3 a1{}, a2{}, b1{}, b2{};
      alignas(16) uint8_t out1[16] = {}, out2[16] = {};
      o_dirs(c.s, out1, out2);
      std::memcpy(&a1, out1, 12), std::memcpy(&a2, out2, 12);
      Directions(*ws, b1, b2);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&a1), 12}, {reinterpret_cast<uint8_t*>(&b1), 12}, "0x8960f0 out1", i);
      k.eq_bytes({reinterpret_cast<uint8_t*>(&a2), 12}, {reinterpret_cast<uint8_t*>(&b2), 12}, "0x8960f0 out2", i);
    }
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
