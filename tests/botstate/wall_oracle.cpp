// Oracle tests of BotStateWallStuck (port/botstate/wall_stuck.cpp, msm2/wall_stuck.h): the original functions from Spider-Man2.exe beside the port on random state objects, actors and callee answers.
// Done: the joint matrix 0x8970c0, the plane 0x8971c0, the directions 0x8960f0, vf7 0x896270, the peel-off 0x897670, the placement 0x898750, the push-off cast 0x898100, 0x898430, the update vf10 0x897b80,
// the warp start 0x897740 and OnEnter 0x896610 (the event vec3 setter 0x2ffddb0 and the mover getter 0x32e90c0 run real beside them).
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
  kFilterIgnoreHandle, kFilterRelease, kCastRay, kCastSweep,
  kBaseOnEnter, kJointRecord, kCompVf48, kIsA, kHrQuery, kHrSet, kHrDir, kGraphSetTag, kGraphTag, kClipKey, kRegistry, kConfigFind, kOfCtor, kOfVf50, kOf309, kOfVf48, kOfVf38, kOf30a, kOfDtor1, kOfDtor2,
  kMoverPos, kAllocEvent, kSetField, kCustomCause, kCauseCtor, kCauseAdd, kCauseDtor, kAnchor, kNotifySlot, kSlotQuery, kNotifyA, kNotifyB, kNotifyC, kVf3387, kConfigFloat, kHandleGet, kJointMatrixAnim, kCreatePatch, kAttach, kVf29bd730, kLeave, kBaseLeave, kPosSource, kPosOf
};

// One case: the fake game objects, the logs of the two sides and the answer stream.
struct Ctx {
  std::vector<uint8_t> log[2];
  Rng answers{0};
  uint64_t seed = 0;
  int slot[2] = {};
  alignas(16) uint8_t s[0x1e0] = {}, vt[0x100] = {}, selfActor[0x100] = {}, selfObject[0x100] = {}, target[0x100] = {}, object[0x400] = {}, skeleton[0x200] = {}, table[0x20] = {}, joints[64 * 8] = {};
  alignas(16) uint8_t owner[0x200] = {}, holder[0x100] = {}, slot180[0x40] = {}, slot1e0[0x40] = {}, slotInner[0x80] = {}, body[0x800] = {}, bodyVt[0x100] = {}, compVt[0x100] = {}, objVt[0x100] = {}, config[0x20] = {}, graphBlob[0x200] = {}, anchorVec[16] = {};
  alignas(16) uint8_t event2[0x200] = {}, event[0x200] = {}, eventPristine[0x200] = {}, event2Pristine[0x200] = {}, bodyPristine[0x800] = {}, comp[3][0x400] = {}, result[3][0x40] = {}, hitActor[0x100] = {}, graph[16] = {}, mover[16] = {}, builder[16] = {};
  uint32_t ids[8] = {}, handles[4] = {};
  Vec3 hits[4] = {};
  float offsetValue = 0;
  alignas(16) uint8_t jointMat[64] = {}, patch[0x100] = {}, patchActor[0x100] = {}, patchObject[0x100] = {};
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
void ptrInState(int who, const void* p) {
  const auto* b = static_cast<const uint8_t*>(p);
  val(who, b >= c.s && b < c.s + sizeof c.s ? int64_t(b - c.s) : int64_t(reinterpret_cast<intptr_t>(b)));
}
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
uint8_t b_releaseClip(int w, uint32_t clip, uint32_t z, float t) { return call(w, kReleaseClip), val(w, clip), val(w, z), val(w, t), uint8_t(chance(70)); }
void* b_mover(int w) {
  call(w, kMover);
  return !c.moverMustExist && chance(25) ? nullptr : c.mover;
}
const uint32_t* b_handleOf(int w, const void* holder, void*) {
  call(w, kHandleOf), val(w, holder);
  uint32_t& h = c.handles[c.slot[w]++ & 3];
  return h = uint32_t(answer()), &h;
}
uint8_t* b_postBus(int w, uint32_t hash, uint32_t handle, uint32_t payload, bool hasPayload, uint32_t one, uint8_t b28, uint64_t q30, uint32_t d38, uint8_t b40, float f48, float f50, uint64_t q58, uint64_t q60) {
  call(w, kPostBus), val(w, hash), val(w, handle), val(w, payload), val(w, hasPayload), val(w, one), val(w, b28), val(w, q30), val(w, d38), val(w, b40), val(w, f48), val(w, f50), val(w, q58), val(w, q60);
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
  return chance(25) ? nullptr : c.comp[(reinterpret_cast<uintptr_t>(h) >> 2) % 3];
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

const uint8_t* b_classToken(int w) { return c.compVt; }
void b_baseOnEnter(int w, const uint8_t* request) { call(w, kBaseOnEnter), bytes(w, request, 0x7c); }
const uint8_t* b_jointRecord(int w, const uint8_t* skeleton, int32_t joint) {
  call(w, kJointRecord), val(w, skeleton), val(w, joint);
  return chance(70) ? c.holder : nullptr;
}
const void* b_compVf48(int w, const uint8_t* comp) { return call(w, kCompVf48), val(w, comp), c.compVt; }
uint8_t b_isA(int w, const void* ci, uint64_t cls) { return call(w, kIsA), val(w, ci), val(w, cls), uint8_t(chance(50)); }
uint32_t b_hrQuery(int w, const uint8_t* comp) { return call(w, kHrQuery), val(w, comp), uint32_t(answer()); }
void b_hrSet(int w, const uint8_t* comp, uint32_t v, uint8_t f) { call(w, kHrSet), val(w, comp), val(w, v), val(w, f); }
void b_hrDir(int w, const uint8_t* comp, const void* dir, uint32_t z) { call(w, kHrDir), val(w, comp), bytes(w, dir, 12), val(w, z); }
void b_graphSetTag(int w, void* g, uint32_t tag, uint32_t v) { call(w, kGraphSetTag), val(w, g), val(w, tag), val(w, v); }
uint32_t b_graphTag(int w, const uint8_t* g, uint32_t tag) {
  call(w, kGraphTag), val(w, g), val(w, tag);
  static const uint32_t k[] = {0x3444af63, 0xfc9d388b, 0xc5de725a, 0};
  return chance(50) ? k[answer() % 4] : uint32_t(answer());
}
const uint32_t* b_clipKey(int w, void* g, uint32_t clip, uint8_t one) {
  call(w, kClipKey), val(w, g), val(w, clip), val(w, one);
  uint32_t& h = c.handles[c.slot[w]++ & 3];
  return h = uint32_t(answer()), &h;
}
const uint8_t* b_registry(int w, uint64_t reg, uint32_t hash) { return call(w, kRegistry), val(w, reg), val(w, hash), chance(70) ? c.holder : nullptr; }
const uint8_t* b_configFind(int w, const uint8_t* actor, const uint8_t* entry, uint32_t hash) {
  call(w, kConfigFind), val(w, actor), val(w, entry), val(w, hash);
  return chance(75) ? c.config : nullptr;
}
float b_ofCtor(int w) { return call(w, kOfCtor), bits(uint32_t(answer())); }
void b_ofVf50(int w) { call(w, kOfVf50); }
void b_of309(int w, const uint8_t* data) { call(w, kOf309), val(w, data); }
uint64_t b_ofVf48(int w) { return call(w, kOfVf48), answer(); }
uint64_t b_ofVf38(int w) { return call(w, kOfVf38), answer(); }
float b_of30a(int w, uint64_t r8, uint64_t r9) { return call(w, kOf30a), val(w, r8), val(w, r9), bits(uint32_t(answer())); }
void b_ofDtor(int w, Id id) { call(w, id); }
const Vec3* b_moverPos(int w, const uint8_t* mover, uint8_t one) {
  call(w, kMoverPos), val(w, mover), val(w, one);
  Vec3& h = c.hits[c.slot[w]++ & 3];
  return h = {bits(uint32_t(answer())), float(answer() % 100) - 50.0f, float(answer() % 100)}, &h;
}
uint8_t* b_allocEvent(int w, uint64_t q, const uint32_t* handle) { return call(w, kAllocEvent), val(w, q), val(w, *handle), c.event2; }
void b_setField(int w, uint8_t* ev, uint32_t hash, const uint8_t* data, uint32_t size) { call(w, kSetField), val(w, ev), val(w, hash), val(w, *data), val(w, size); }
void b_customCause(int w, uint8_t* ev) { call(w, kCustomCause), val(w, ev); }
void b_causeAdd(int w, uint8_t* ev, uint32_t hash) {
  call(w, kCauseCtor);
  call(w, kCauseAdd), val(w, ev), val(w, uint64_t(0x5364ec0)), val(w, uint64_t(1)), val(w, uint64_t(0)), val(w, uint64_t(1)), val(w, uint64_t(0)), val(w, hash), val(w, uint8_t(1));
  call(w, kCauseDtor);
}
const Vec3* b_anchor(int w) { return call(w, kAnchor), reinterpret_cast<const Vec3*>(c.anchorVec); }
void b_notifySlot(int w, const uint8_t* slot, uint32_t z) { call(w, kNotifySlot), val(w, slot), val(w, z); }
const uint8_t* b_slotQuery(int w, const uint8_t* slot, uint32_t z) {
  call(w, kSlotQuery), val(w, slot), val(w, z);
  return chance(75) ? c.slotInner : nullptr;
}
void b_notify(int w, Id id, const void* mover, uint64_t global, uint64_t cb, const void* block, const uint32_t* handle, uint32_t owner) {
  call(w, id), val(w, mover), val(w, global), val(w, cb), bytes(w, static_cast<const uint8_t*>(block) + 8, 12), val(w, handle ? *handle : 0u), val(w, handle != nullptr), val(w, owner);
}
void b_vf3387(int w, uint64_t holder, uint32_t v) { call(w, kVf3387), val(w, holder), val(w, v); }
float b_configFloat(int w, const uint8_t* actor, uint32_t hash, uint32_t z) { return call(w, kConfigFloat), val(w, actor), val(w, hash), val(w, z), chance(20) ? bits(uint32_t(answer())) : float(answer() % 100) * 0.001f; }
void b_handleGet(int w, void* holder, uint32_t* out) { call(w, kHandleGet), val(w, holder), *out = uint32_t(answer()); }

const Mat4* b_animJoint(int w, const uint8_t* obj, uint32_t hash) { return call(w, kJointMatrixAnim), val(w, obj), val(w, hash), reinterpret_cast<const Mat4*>(c.jointMat); }
uint8_t* b_createPatch(int w, uint32_t self, uint32_t damager, const float* sphere, const void* normal, uint32_t target, uint32_t jr, uint32_t second, uint8_t zero) {
  call(w, kCreatePatch), val(w, self), val(w, damager), bytes(w, sphere, 16), ptrInState(w, normal), val(w, target), val(w, jr), val(w, second), val(w, zero);
  return chance(75) ? c.patch : nullptr;
}
void b_attach(int w, const uint8_t* obj, uint8_t second, uint32_t z) { call(w, kAttach), val(w, obj), val(w, second), val(w, z); }
void b_vf29bd730(int w, const uint32_t* v) { call(w, kVf29bd730), val(w, *v); }
void b_leave(int w, const void* a, const void* b2) { call(w, kLeave), ptrInState(w, a), ptrInState(w, b2); }

void b_baseLeave(int w, uint64_t a, uint64_t b2) { call(w, kBaseLeave), val(w, a), val(w, b2); }
const void* b_posSource(int w, const uint8_t* body) { return call(w, kPosSource), val(w, body), chance(70) ? c.graphBlob : nullptr; }
const Vec3* b_posOf(int w, const void* src, const Vec3* anchor, const Vec3* position) {
  call(w, kPosOf), val(w, src), val(w, anchor), bytes(w, position, 12);
  Vec3& h = c.hits[c.slot[w]++ & 3];
  return h = {bits(uint32_t(answer())), float(answer() % 100) - 50.0f, float(answer() % 100)}, &h;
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
MSABI uint8_t s_releaseClip(void*, uint32_t clip, uint32_t z, float t) { return b_releaseClip(1, clip, z, t); }
MSABI void* s_mover(void*) { return b_mover(1); }
MSABI const void* s_handleOf(const void* holder, void* buffer) { return b_handleOf(1, holder, buffer); }
MSABI void* s_postBus(void*, uint32_t hash, uint32_t handle, const uint32_t* payload, uint32_t one, uint8_t b28, uint64_t q30, uint32_t d38, uint8_t b40, float f48, float f50, uint64_t q58, uint64_t q60) {
  return b_postBus(1, hash, handle, payload ? *payload : 0, payload != nullptr, one, b28, q30, d38, b40, f48, f50, q58, q60);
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

MSABI void s_baseOnEnter(void*, const uint8_t* request) { b_baseOnEnter(1, request); }
MSABI const void* s_jointRecord(const uint8_t* sk, int32_t j) { return b_jointRecord(1, sk, j); }
MSABI const void* s_compVf48(const uint8_t* comp) { return b_compVf48(1, comp); }
MSABI uint8_t s_isA(const void* ci, uint64_t cls) { return b_isA(1, ci, cls - exeBase); }
MSABI uint32_t s_hrQuery(const uint8_t* comp) { return b_hrQuery(1, comp); }
MSABI void s_hrSet(const uint8_t* comp, uint32_t v, uint8_t f) { b_hrSet(1, comp, v, f); }
MSABI void s_hrDir(const uint8_t* comp, const void* dir, uint32_t z) { b_hrDir(1, comp, dir, z); }
MSABI void s_graphSetTag(void* g, uint32_t tag, uint32_t v) { b_graphSetTag(1, g, tag, v); }
MSABI uint32_t s_graphTag(const uint8_t* g, uint32_t tag) { return b_graphTag(1, g, tag); }
MSABI const void* s_clipKey(void* g, void*, uint32_t clip, uint8_t one) { return b_clipKey(1, g, clip, one); }
MSABI const void* s_registry(uint64_t reg, uint32_t hash) { return b_registry(1, reg - exeBase, hash); }
MSABI const void* s_configFind(const uint8_t* actor, const uint8_t* entry, uint32_t hash) { return b_configFind(1, actor, entry, hash); }
MSABI void s_ofCtor(uint8_t* obj) {
  put<const void*>(obj, c.objVt);
  put<float>(obj + 0x138, b_ofCtor(1));
}
MSABI void s_ofVf50(void*) { b_ofVf50(1); }
MSABI void s_of309(void*, const uint8_t* data, uint64_t, uint64_t) { b_of309(1, data); }
MSABI uint64_t s_ofVf48(void*) { return b_ofVf48(1); }
MSABI uint64_t s_ofVf38(void*) { return b_ofVf38(1); }
MSABI void s_of30a(uint8_t* obj, void*, uint64_t r8, uint64_t r9) { put<float>(obj + 0x138, b_of30a(1, r8, r9)); }
MSABI void s_ofDtor1(void*) { b_ofDtor(1, kOfDtor1); }
MSABI void s_ofDtor2(void*) { b_ofDtor(1, kOfDtor2); }
MSABI const void* s_moverPos(const uint8_t* mover, void*, uint8_t one) { return b_moverPos(1, mover, one); }
MSABI void* s_allocEvent(uint64_t q, const uint32_t* handle) { return b_allocEvent(1, q - exeBase, handle); }
MSABI void s_setField(uint8_t* ev, uint32_t hash, const uint8_t* data, uint32_t size) { b_setField(1, ev, hash, data, size); }
MSABI void s_customCause(uint8_t* ev) { b_customCause(1, ev); }
MSABI void s_causeCtor(void*) { call(1, kCauseCtor); }
MSABI void s_causeAdd(uint8_t* ev, const uint8_t* obj) {
  call(1, kCauseAdd), val(1, ev), val(1, uint64_t(ld<uint64_t>(obj) - exeBase));
  for (int off : {8, 0x10, 0x18, 0x20}) val(1, ld<uint64_t>(obj + off));
  val(1, ld<uint32_t>(obj + 0x28)), val(1, obj[0x30]);
}
MSABI void s_causeDtor(void*) { call(1, kCauseDtor); }
MSABI const void* s_anchor(void*) { return b_anchor(1); }
MSABI void s_notifySlot(const uint8_t* slot, uint32_t z) { b_notifySlot(1, slot, z); }
MSABI const void* s_slotQuery(const uint8_t* slot, uint32_t z) { return b_slotQuery(1, slot, z); }
MSABI void s_notifyA(const void* m, uint64_t g, const uint8_t* block, uint32_t owner) { b_notify(1, kNotifyA, m, g, ld<uint64_t>(block) - exeBase, block, nullptr, owner); }
MSABI void s_notifyB(const void* m, uint64_t g, const uint8_t* block, uint32_t owner) { b_notify(1, kNotifyB, m, g, ld<uint64_t>(block) - exeBase, block, nullptr, owner); }
MSABI void s_notifyC(const void* m, uint64_t g, const uint8_t* block, const uint32_t* handle, uint32_t owner) { b_notify(1, kNotifyC, m, g, ld<uint64_t>(block) - exeBase, block, handle, owner); }
MSABI void s_vf3387(uint64_t holder, uint32_t v) { b_vf3387(1, holder, v); }
MSABI float s_configFloat(const uint8_t* actor, uint32_t hash, uint32_t z) { return b_configFloat(1, actor, hash, z); }
MSABI void s_handleGet(void* holder, uint32_t* out) { b_handleGet(1, holder, out); }

MSABI const void* s_animJoint(const uint8_t* obj, void*, uint32_t hash) { return b_animJoint(1, obj, hash); }
MSABI void* s_createPatch(uint32_t self, uint32_t damager, const float* sphere, const void* normal, uint32_t target, uint32_t jr, uint32_t second, uint8_t zero) { return b_createPatch(1, self, damager, sphere, normal, target, jr, second, zero); }
MSABI void s_attach(const uint8_t* obj, uint8_t second, uint32_t z) { b_attach(1, obj, second, z); }
MSABI void s_vf29bd730(const uint32_t* v) { b_vf29bd730(1, v); }
MSABI void s_leave(const void* a, const void* b2) { b_leave(1, a, b2); }

MSABI void s_baseLeave(void*, uint64_t a, uint64_t b2) { b_baseLeave(1, a, b2); }
MSABI const void* s_posSource(const uint8_t* body) { return b_posSource(1, body); }
MSABI const void* s_posOf(const void* src, void*, const Vec3* anchor, const Vec3* position) { return b_posOf(1, src, anchor, position); }

struct Port final : WallEnterEnv {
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
  bool ReleaseClip(uint32_t clip, uint32_t z, float t) override { return b_releaseClip(0, clip, z, t) != 0; }
  void* Mover() override { return b_mover(0); }
  const uint32_t* HandleOf(const void* holder, void* buffer) override { return b_handleOf(0, holder, buffer); }
  uint8_t* PostBus(const BusPost& p) override { return b_postBus(0, p.hash, p.handle, p.hasPayload ? p.payload : 0, p.hasPayload, p.one, p.b28, p.q30, p.d38, p.b40, p.f48, p.f50, p.q58, p.q60); }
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
  void BaseOnEnter(const uint8_t* r) override { b_baseOnEnter(0, r); }
  const uint8_t* JointRecord(const uint8_t* sk, int32_t j) override { return b_jointRecord(0, sk, j); }
  const void* ComponentVf48(const uint8_t* comp) override { return b_compVf48(0, comp); }
  bool IsA(const void* ci, uint64_t cls) override { return b_isA(0, ci, cls) != 0; }
  uint32_t HitReactQuery(const uint8_t* comp) override { return b_hrQuery(0, comp); }
  void HitReactSet(const uint8_t* comp, uint32_t v, uint8_t f) override { b_hrSet(0, comp, v, f); }
  void HitReactDirection(const uint8_t* comp, const Vec3* d, uint32_t z) override { b_hrDir(0, comp, d, z); }
  void GraphSetTag(void* g, uint32_t tag, uint32_t v) override { b_graphSetTag(0, g, tag, v); }
  uint32_t GraphTag(const uint8_t* g, uint32_t tag) override { return b_graphTag(0, g, tag); }
  const uint32_t* GraphClipKey(void* g, void*, uint32_t clip, uint8_t one) override { return b_clipKey(0, g, clip, one); }
  const uint8_t* RegistryLookup(uint64_t reg, uint32_t hash) override { return b_registry(0, reg, hash); }
  const uint8_t* ConfigFind(const uint8_t* actor, const uint8_t* entry, uint32_t hash) override { return b_configFind(0, actor, entry, hash); }
  float OffsetEvent(const uint8_t* data) override {  // the callee sequence of the event's life, as the original makes it
    float value = b_ofCtor(0);
    b_ofVf50(0);
    if (data) {
      b_of309(0, data);
      const uint64_t r9 = b_ofVf48(0), r8 = b_ofVf38(0);
      value = b_of30a(0, r8, r9);
    }
    b_ofDtor(0, kOfDtor1), b_ofDtor(0, kOfDtor2);
    return value;
  }
  const Vec3* MoverPosition(uint8_t* mover, Vec3*, uint8_t one) override { return b_moverPos(0, mover, one); }
  uint8_t* AllocEvent(uint64_t q, const uint32_t* h) override { return b_allocEvent(0, q, h); }
  void EventSetField(uint8_t* ev, uint32_t hash, const uint8_t* data, uint32_t size) override { b_setField(0, ev, hash, data, size); }
  void EventCustomCause(uint8_t* ev) override { b_customCause(0, ev); }
  void EventAddOriginalCause(uint8_t* ev, uint32_t hash) override { b_causeAdd(0, ev, hash); }
  const Vec3* BodyAnchor() override { return b_anchor(0); }
  void NotifyOwnerSlot(const uint8_t* slot, uint32_t z) override { b_notifySlot(0, slot, z); }
  const uint8_t* OwnerSlotQuery(const uint8_t* slot, uint32_t z) override { return b_slotQuery(0, slot, z); }
  uint64_t ReadGlobal(uint64_t rva) override { return ts::Oracle::get().exe.ref<uint64_t>(rva); }
  void NotifyMoverA(void* m, uint64_t g, const NotifyBlock& b, uint32_t owner) override { b_notify(0, kNotifyA, m, g, b.callbackRva, &b, nullptr, owner); }
  void NotifyMoverB(void* m, uint64_t g, const NotifyBlock& b, uint32_t owner) override { b_notify(0, kNotifyB, m, g, b.callbackRva, &b, nullptr, owner); }
  void NotifyMoverC(void* m, uint64_t g, const NotifyBlock& b, const uint32_t* h, uint32_t owner) override { b_notify(0, kNotifyC, m, g, b.callbackRva, &b, h, owner); }
  void Vf3387bd0(uint64_t holder, uint32_t v) override { b_vf3387(0, holder, v); }
  float ConfigFloat(const uint8_t* actor, uint32_t hash, uint32_t z) override { return b_configFloat(0, actor, hash, z); }
  void HandleGet(void* holder, uint32_t* out) override { b_handleGet(0, holder, out); }
  void BaseOnLeave(uint64_t a, uint64_t b2) override { b_baseLeave(0, a, b2); }
  const void* PositionSource(const uint8_t* body) override { return b_posSource(0, body); }
  const Vec3* PositionOf(const void* src, Vec3*, const Vec3* anchor, Vec3* position) override { return b_posOf(0, src, anchor, position); }
  const Mat4* AnimJointMatrix(const uint8_t* obj, uint8_t*, uint32_t hash) override { return b_animJoint(0, obj, hash); }
  uint8_t* CreateWebPatch(uint32_t self, uint32_t damager, const float* sphere, const Vec3* normal, uint32_t target, uint32_t jr, uint32_t second, uint8_t zero) override {
    return b_createPatch(0, self, damager, sphere, normal, target, jr, second, zero);
  }
  void AttachObject(const uint8_t* obj, bool second, uint32_t z) override { b_attach(0, obj, second, z); }
  void Vf29bd730(uint32_t* v) override { b_vf29bd730(0, v); }
  void LeaveState(WallStuck* st) override { b_leave(0, st, st); }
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
  fillRandom(r, c.event2Pristine, sizeof c.event2Pristine);
  fillRandom(r, c.owner, sizeof c.owner), fillRandom(r, c.body, sizeof c.body), fillRandom(r, c.holder, sizeof c.holder), fillRandom(r, c.slotInner, sizeof c.slotInner), fillRandom(r, c.config, sizeof c.config);
  put<const void*>(c.owner + 0xe8, r.chance(85) ? c.holder : nullptr), put<const void*>(c.owner + 0xf8, c.body);
  put<const void*>(c.owner + 0x180, r.chance(70) ? c.slot180 : nullptr), put<const void*>(c.owner + 0x1e0, r.chance(70) ? c.slot1e0 : nullptr);
  put<const void*>(c.body, c.bodyVt);
  put<const void*>(c.slotInner, r.chance(70) ? c.holder : nullptr);
  for (auto& comp : c.comp) put<const void*>(comp, c.compVt);
  for (int q = 0; q < 4; ++q) put<float>(c.anchorVec + 4 * q, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
  for (uint64_t g : {0xba4d840ull, 0xba4d850ull, 0xc1405e0ull, 0xc206ff0ull}) ts::Oracle::get().exe.ref<uint64_t>(g) = r.chance(70) ? r.next() : 0;
  fillRandom(r, c.patch, sizeof c.patch), fillRandom(r, c.patchActor, sizeof c.patchActor), fillRandom(r, c.patchObject, sizeof c.patchObject);
  for (int q = 0; q < 16; ++q) put<float>(c.jointMat + 4 * q, r.chance(15) ? pick(r) : r.uni(-3.0f, 3.0f));
  put<const void*>(c.patch + 0x10, c.patchActor), put<const void*>(c.patchActor, r.chance(85) ? c.patchObject : nullptr);
  put<uint16_t>(c.patchActor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
  c.patchObject[0x5f] = r.chance(60) ? 0 : uint8_t(r.next());
  put<const void*>(c.s, c.vt);
  put<const void*>(c.s + 0x40, c.owner);
  if (r.chance(35)) {  // the mover's position at OnEnter: zero in the takes, or odd
    for (uint32_t off : {0x148u, 0x14cu, 0x150u}) put<float>(c.s + off, r.chance(50) ? 0.0f : pick(r));
  }
  if (r.chance(8)) {  // NaNs of different payloads in the mover's position
    static const uint32_t nan[] = {0x7fc00000, 0x7fc00001, 0xffc00002, 0x7fc12345, 0xffffffff};
    for (uint32_t off : {0x148u, 0x14cu, 0x150u}) put<uint32_t>(c.s + off, r.chance(60) ? nan[r.next() % 5] : uint32_t(bits(uint32_t(r.next())) == 0 ? 1 : r.next()));
  }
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
  c.s[0x115] = r.chance(60) ? 0 : uint8_t(r.next());
  put<uint32_t>(c.s + 0xec, r.chance(70) ? uint32_t(r.next() % 3) : uint32_t(r.next()));
  if (r.chance(15)) std::memcpy(c.s + 0x1d0, c.s + 0xe4, 4);  // the probe length equal to the distance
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
                 {0x2bd6dd0, (const void*)&s_filterIgnoreHandle}, {0x2bd6b90, (const void*)&s_filterRelease}, {0x2c00680, (const void*)&s_castRay},      {0x2c00900, (const void*)&s_castSweep},
                 {0x32e8060, (const void*)&s_baseOnEnter},    {0x2afca60, (const void*)&s_jointRecord},      {0x29ba530, (const void*)&s_isA},            {0x69acb0, (const void*)&s_hrQuery},
                 {0x69cb80, (const void*)&s_hrSet},           {0x69cfd0, (const void*)&s_hrDir},             {0x28ce990, (const void*)&s_graphSetTag},    {0x28f3ac0, (const void*)&s_graphTag},
                 {0x28ce180, (const void*)&s_clipKey},        {0x28b6720, (const void*)&s_registry},         {0x3256dd0, (const void*)&s_configFind},     {0x20de720, (const void*)&s_ofCtor},
                 {0x309fe10, (const void*)&s_of309},          {0x30a38f0, (const void*)&s_of30a},            {0x20ed360, (const void*)&s_ofDtor1},        {0x20df990, (const void*)&s_ofDtor2},
                 {0x34097e0, (const void*)&s_allocEvent},     {0x3425e70, (const void*)&s_setField},         {0xbe0b30, (const void*)&s_customCause},     {0x18ecba0, (const void*)&s_causeCtor},
                 {0x3425ec0, (const void*)&s_causeAdd},       {0x18ecbf0, (const void*)&s_causeDtor},        {0x404400, (const void*)&s_anchor},          {0x36a9270, (const void*)&s_notifySlot},
                 {0x3747230, (const void*)&s_slotQuery},      {0x367ac10, (const void*)&s_notifyA},          {0x367ab10, (const void*)&s_notifyB},        {0x367af10, (const void*)&s_notifyC},
                 {0x2b15fe0, (const void*)&s_animJoint}, {0x16cd010, (const void*)&s_createPatch}, {0xa980d0, (const void*)&s_attach}, {0x29bd730, (const void*)&s_vf29bd730}, {0x3675020, (const void*)&s_leave},
                 {0x32e8190, (const void*)&s_baseLeave}, {0x35139d0, (const void*)&s_posSource}, {0x3533ae0, (const void*)&s_posOf},
                 {0x3387bd0, (const void*)&s_vf3387},         {0x3256ed0, (const void*)&s_configFloat},      {0x28d2480, (const void*)&s_handleGet}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // the fake vtable: slot 7 is the real vf7, 20 and 26 are the callee stubs
  put<const void*>(c.vt + 7 * 8, o.fn<const void*>(0x896270));
  put<const void*>(c.vt + 20 * 8, (const void*)&s_moveBody);
  put<const void*>(c.vt + 26 * 8, (const void*)&s_releaseClip);
  for (const auto& kc : kImageConstants) k.eq_u32(kc[1], o.exe.ref<uint32_t>(kc[0]), "a constant of the port against the image", kc[0]);
  put<const void*>(c.bodyVt + 16 * 8, (const void*)&s_moverPos);
  put<const void*>(c.compVt + 9 * 8, (const void*)&s_compVf48);
  put<const void*>(c.objVt + 7 * 8, (const void*)&s_ofVf38), put<const void*>(c.objVt + 9 * 8, (const void*)&s_ofVf48), put<const void*>(c.objVt + 10 * 8, (const void*)&s_ofVf50);
  auto o_onEnter = o.fn<MSABI void (*)(void*, const void*)>(0x896610);
  auto o_leave = o.fn<MSABI void (*)(void*, uint64_t, uint64_t)>(0x897640);
  auto o_refresh = o.fn<MSABI void (*)(void*)>(0x898090);
  auto o_arm = o.fn<MSABI void (*)(void*)>(0x8962d0);
  auto o_late = o.fn<MSABI void (*)(void*)>(0x897d60);
  auto o_startWarp = o.fn<MSABI void (*)(void*)>(0x897740);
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
    std::memcpy(c.bodyPristine, c.body, sizeof c.body);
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
      if (std::getenv("WALL_TRACE")) std::fprintf(stderr, "case %d %s\n", i, what);
      c.moverMustExist = moverMustExist, c.postMustExist = postMustExist;
      uint8_t want[sizeof c.s], wantEvent[sizeof c.event], wantEvent2[sizeof c.event2], wantBody[sizeof c.body];
      uint64_t wantResult = 0, gotResult = 0;
      c.log[0].clear(), c.log[1].clear();
      for (int side = 0; side < 2; ++side) {
        std::memcpy(c.s, pristine, sizeof pristine);
        std::memcpy(c.event, c.eventPristine, sizeof c.event);
        std::memcpy(c.event2, c.event2Pristine, sizeof c.event2);
        std::memcpy(c.body, c.bodyPristine, sizeof c.body);
        c.slot[0] = c.slot[1] = 0;
        c.answers = Rng(c.seed);
        if (side == 0) wantResult = original();
        else gotResult = portCall();
        if (side == 0) std::memcpy(want, c.s, sizeof want), std::memcpy(wantEvent, c.event, sizeof wantEvent), std::memcpy(wantEvent2, c.event2, sizeof wantEvent2), std::memcpy(wantBody, c.body, sizeof wantBody);
      }
      k.eq_bytes(c.log[0], c.log[1], what, i);  // log[0] is the port's (who 0), log[1] the original's (who 1)
      k.eq_bytes({c.s, sizeof c.s}, {want, sizeof want}, what, i);
      k.eq_bytes({c.event, sizeof c.event}, {wantEvent, sizeof wantEvent}, what, i);
      k.eq_bytes({c.event2, sizeof c.event2}, {wantEvent2, sizeof wantEvent2}, what, i);
      k.eq_bytes({c.body, sizeof c.body}, {wantBody, sizeof wantBody}, what, i);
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
    put<const void*>(c.selfActor, c.selfObject);  // the arm checks need the body's rigid object
    for (int q = 0; q < 16; ++q) put<float>(c.selfObject + 0x40 + 4 * q, r.chance(10) ? pick(r) : r.uni(-3.0f, 3.0f));
    if (r.chance(7)) {  // NaNs of different payloads in the object matrix, the joint matrix and the object's local point
      static const uint32_t nan[] = {0x7fc00000, 0x7fc00001, 0xffc00002, 0x7fc12345, 0xffffffff};
      for (int q = 0; q < 16; ++q) {
        if (r.chance(60)) put<uint32_t>(c.selfObject + 4 * q, nan[r.next() % 5]);
        if (r.chance(60)) put<uint32_t>(c.jointMat + 4 * q, nan[r.next() % 5]);
        if (r.chance(60)) put<uint32_t>(c.selfObject + 0x40 + 4 * q, nan[r.next() % 5]);
      }
    }
    c.selfObject[0x5f] = 0;
    run("0x897640 (leave)", false, false, [&] { return o_leave(c.s, c.seed, ~c.seed), 0; }, [&] { return OnLeave(*ws, port, c.seed, ~c.seed), 0; });
    run("0x898090 (refresh position)", false, false, [&] { return o_refresh(c.s), 0; }, [&] { return RefreshPosition(*ws, port), 0; });
    run("0x8962d0 (arm checks)", false, false, [&] { return o_arm(c.s), 0; }, [&] { return IssueArmChecks(*ws, port), 0; });
    run("0x897d60 (late update)", false, false, [&] { return o_late(c.s), 0; }, [&] { return LateUpdate(*ws, port), 0; });
    run("0x897740 (warp start)", false, false, [&] { return o_startWarp(c.s), 0; }, [&] { return StartWarp(*ws, port), 0; });
    {  // OnEnter: a random request (the flags, the kind and the joint vary), the target resolves
      alignas(16) uint8_t request[0x80];
      fillRandom(r, request, sizeof request);
      put<uint32_t>(request + 0x64, r.chance(10) ? uint32_t(r.next()) : uint32_t(5 + r.next() % 5));
      put<int16_t>(request + 0x5c, r.chance(40) ? int16_t(-1) : int16_t(r.next() % 12));
      put<uint32_t>(request + 0x78, uint32_t(r.next() % 32));
      put<uint32_t>(request + 0x60, r.chance(60) ? uint32_t(r.next() % 5) - 1 : uint32_t(r.next()));
      put<uint32_t>(request + 0x34, r.chance(50) ? 0 : uint32_t(r.next()));
      put<uint32_t>(request + 0x30, r.chance(50) ? 0 : uint32_t(r.next()));
      const bool needTarget = ld<int16_t>(request + 0x5c) >= 0;  // a joint in the request dereferences the target
      if (needTarget || r.chance(70)) c.hasEntity = c.hasActor32 = true;
      run("0x896610 (OnEnter)", true, true, [&] { return o_onEnter(c.s, request), 0; }, [&] { return OnEnter(*ws, port, request), 0; });
    }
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
