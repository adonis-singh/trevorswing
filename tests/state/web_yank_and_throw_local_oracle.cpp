// Oracle test of HeroStateWebYankAndThrowLocal's OnEnter 0x12a28c0, OnExit 0x12a2c60, update 0x12a3070, the batches 0x12a3920 / 0x12a3ae0 and their
// steps 0x12a9050 / 0x12a91e0 (port/state/web_yank_and_throw_local.cpp, msm2/state_web_yank_and_throw_local.h): the originals from Spider-Man2.exe
// next to the port on random instance bytes (three instances for the batches), worlds (actor matrix, cache and its objects, target components,
// positions, graph answers) and engine answers. Every engine call is a logging stub; 0x3676910 / 0x3676890 (the StateValue set and age, with the
// time source 0x34588b0 stubbed), 0x12a7520, 0x38a3d0, 0x31297d0, 0x3129560 and 0x3126ed0 run for real, the hero's id 0x29ba730 is replaced by the
// same code. The original runs twice with the stack poisoned 0x55 / 0xaa (it reads stack it never wrote: the z of the vector it hands the ceiling
// cushion in the first branch): only the bits both runs agree on are compared, in the logs and in the world bytes.
// Usage: state_web_yank_and_throw_local_oracle <recordings> <test set> [cases]   (cases = 7 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_yank_and_throw_local.h"
#include "oracle.h"

namespace msm2::state {
struct AtMsg {
  uint64_t cls;
  uint64_t pad;
};
}  // namespace msm2::state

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
  bool chance(int pct) { return int(next() % 100) < pct; }
};

enum Call : uint32_t {
  kEntity = 1, kFind, kLocalBaseEnter, kLocalBaseExit, kLocSetAtt, kLoc1160180, kLocEntity, kAfa480, kF271f0, kF26ea0, k104a980, k1047b20, kSink, kPost9cc,
  kAfa4a0, kFxStart, kFxStop, kCamA, kCamB, kWamA, kWamB, kWamC, kLockEnd, kProcessor, kRelease, k129a0f0, kPos, kLaunch, k14595b0, kDeinit, kGraphTime,
  kGraphRate, kMotion, kFacing, k129a670, kFaa950, kAfa230, kF0cb50, k119fa30, kMsgInit, kLookup, kField, kSend, kSendA, kTarget, kKeepAlive, kDriverUpdate,
  kSince, kInState, kPlat, kMsgClass, kClock, kVf98, kVfA0, kVfA8, kVfB0, kHeroId,
};

constexpr int kLocals = 3;

struct World {
  alignas(16) uint8_t local[kLocals][0x438], proc[0x3a0], base[0x3a0], cache[0x300], actor[0x100], graph[0x100], wam[0x208], melee[0x318], rider[0x100],
      air[0x100], cushion[0x100], entity[0x100], data[0xb4], bus[0x20], camObj[0x20], wamObj[0x20], lockObj[0x20], sink[0x20], outMsg[0x20];
  float mat[16];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0;
  const void* selfVt[0x80] = {};
  // answers
  bool hasEntity, hasWam, hasMelee, hasAir, hasCushion, hasProc, hasMat, hasBus, hasCam, hasWamObj, hasLock, hasSink, boostRet, hasBase, hasPaired;
  uint32_t locA, locB;
  float gt, gr, motion[8], fv, boost, tsm, tis, clock, plat[3], cush[3], hero[3], tgt[3];
  uint8_t idxBytes[16];
  uint64_t outCls;
} c;

void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[c.run].insert(c.log[c.run].end(), b, b + n);
}
template <class T> void val(T v) { put_bytes(&v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t idOf(const uint8_t* a) { return uint32_t(ld<uint16_t>(a + 8) & 0x7ff) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff); }
uint64_t strId(const char* s) {
  uint64_t h = 1469598103934665603ull;
  for (; *s; ++s) h = (h ^ uint8_t(*s)) * 1099511628211ull;
  return h;
}
int which(const void* p) {
  for (int i = 0; i < kLocals; i++)
    if (p == c.w.local[i]) return i;
  return -1;
}
const uint8_t* lookupByte(uint32_t hash) { return hash % 7 == 0 ? nullptr : &c.idxBytes[hash & 15]; }
const float* exeMatrix() { return reinterpret_cast<const float*>(img() + 0xa019980); }
const void* matrixNow() { return c.hasMat ? c.w.mat : exeMatrix(); }

// ---- the stubs (the original)
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), *id & 1 && c.hasEntity ? static_cast<void*>(c.w.entity) : nullptr; }
void* find(uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  switch (r) {
    case 0xb240010: return c.hasProc ? c.w.proc : nullptr;
    case 0xb2404b0: return c.hasBase ? c.w.base : nullptr;
    case 0xc22cdf0: return c.w.rider;
    case 0xb21e790: return c.hasWam ? c.w.wam : nullptr;
    case 0xae90a30: return c.hasMelee ? c.w.melee : nullptr;
    case 0xb215ce0: return c.hasAir ? c.w.air : nullptr;
    case 0xae90720: return c.hasCushion ? c.w.cushion : nullptr;
  }
  need(false);
  return nullptr;
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI void s_localBaseEnter(void* self, void* data) { need(data == c.w.data), val(kLocalBaseEnter), val(which(self)), put_bytes(data, 0xb4); }
MSABI void s_localBaseExit(void* self) { val(kLocalBaseExit), val(which(self)); }
MSABI void s_locSetAtt(void* loc, uint32_t z, uint32_t side) { val(kLocSetAtt), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.local[0])), val(z), val(uint8_t(side)); }
MSABI uint32_t* s_loc1160180(void* loc, void*, uint32_t r8) { return val(kLoc1160180), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.local[0])), val(uint8_t(r8)), &c.locA; }
MSABI uint32_t* s_locEntity(void* loc, void*) { return val(kLocEntity), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.local[0])), &c.locB; }
MSABI void s_afa480(void* actor) { need(actor == c.w.actor), val(kAfa480); }
MSABI void s_f271f0(void* o, float v) { need(o == (c.hasLock ? c.w.lockObj : nullptr)), val(kF271f0), val(uint8_t(o != nullptr)), val(v); }
MSABI void s_f26ea0(void* o, uint32_t m) { need(o == (c.hasLock ? c.w.lockObj : nullptr)), val(kF26ea0), val(uint8_t(o != nullptr)), val(m); }
MSABI void s_104a980(void* o, uint32_t v) { need(o == (c.hasWamObj ? c.w.wamObj : nullptr)), val(k104a980), val(uint8_t(o != nullptr)), val(v); }
MSABI void s_1047b20(void* o, uint32_t v) { need(o == (c.hasWamObj ? c.w.wamObj : nullptr)), val(k1047b20), val(uint8_t(o != nullptr)), val(v); }
MSABI void* s_sink(void* o) { return need(o == (c.hasBus ? c.w.bus : nullptr)), val(kSink), val(uint8_t(o != nullptr)), c.hasSink ? static_cast<void*>(c.w.sink) : nullptr; }
MSABI void s_9cc870(void* sink, uint32_t hash, uint8_t* st) {
  val(kPost9cc), val(uint64_t(sink)), val(hash), val(ld<uint32_t>(st)), val(ld<uint64_t>(st + 4)), val(st[0xc]);
  put_bytes(ld<const char*>(st + 0x10), std::strlen(ld<const char*>(st + 0x10)) + 1);
}
MSABI void s_afa4a0(void* actor) { need(actor == c.w.actor), val(kAfa4a0); }
MSABI void s_17f98f0(void*, void* actor, uint32_t r8) { need(actor == c.w.actor), val(kFxStart), val(r8); }
MSABI void s_17f7f60(void*, void* actor, uint32_t r8, float z) { need(actor == c.w.actor), val(kFxStop), val(r8), val(z); }
MSABI void s_10dab70(void* o) { need(o == c.w.camObj), val(kCamA); }
MSABI void s_10e3490(void* o) { need(o == c.w.camObj), val(kCamB); }
MSABI void s_1047850(void* o) { need(o == (c.hasWamObj ? c.w.wamObj : nullptr)), val(kWamA), val(uint8_t(o != nullptr)); }
MSABI void s_10478d0(void* o) { need(o == (c.hasWamObj ? c.w.wamObj : nullptr)), val(kWamB), val(uint8_t(o != nullptr)); }
MSABI void s_1047870(void* o) { need(o == (c.hasWamObj ? c.w.wamObj : nullptr)), val(kWamC), val(uint8_t(o != nullptr)); }
MSABI void s_f26f10(void* o, uint32_t z) { need(o == c.w.lockObj), val(kLockEnd), val(z); }
MSABI void* s_processor(void* self) { return val(kProcessor), val(which(self)), c.hasPaired ? static_cast<void*>(c.w.proc) : nullptr; }
MSABI void s_release(void* h) { val(kRelease), val(int(reinterpret_cast<uint8_t*>(h) - c.w.local[0])); }
MSABI void s_129a0f0(void* p) { need(p == c.w.proc), val(k129a0f0); }
MSABI const float* s_pos(void* o) { return val(kPos), val(uint8_t(which(o) >= 0 ? 0 : 1)), (which(o) >= 0 ? c.hero : c.tgt); }
MSABI void s_launch(void* mi, uint32_t id, uint32_t r8, uint32_t r9, const float* a, const float* b, uint8_t z, uint64_t q) {
  need(mi == c.w.melee);
  val(kLaunch), val(id), val(r8), val(r9), put_bytes(a, 12), put_bytes(b, 12), val(z), val(q);
}
MSABI void s_14595b0(uint32_t h, float v) { val(k14595b0), val(h), val(v); }
MSABI void s_9c86b0(void* sink, uint8_t* st) {
  val(kDeinit), val(uint64_t(sink)), val(ld<uint32_t>(st)), val(ld<uint64_t>(st + 4)), val(ld<uint16_t>(st + 0xc));
  put_bytes(ld<const char*>(st + 0x10), std::strlen(ld<const char*>(st + 0x10)) + 1);
}
MSABI float s_gt(void* g, uint32_t z) { return need(g == c.w.graph), val(kGraphTime), val(z), c.gt; }
MSABI float s_gr(void* g, uint32_t z) { return need(g == c.w.graph), val(kGraphRate), val(z), c.gr; }
MSABI void s_motion(void* g, uint8_t* out) {
  need(g == c.w.graph);
  val(kMotion);
  std::memset(out, 0, 0x20);
  std::memcpy(out + 4, c.motion, 28);  // quat at +4, delta at +0x14
}
MSABI void s_facing(void* g, const float* v, const uint8_t* d) {
  need(g == c.w.graph);
  val(kFacing), put_bytes(v, 12), put_bytes(d, 0x18), val(d[0x18]), val(d[0x19]), val(d[0x1a]);
}
MSABI float s_129a670(void* p) { return need(p == c.w.proc), val(k129a670), c.fv; }
MSABI bool s_faa950(void* p, float* out) { return need(p == c.w.air), val(kFaa950), val(*out), *out = c.boost, c.boostRet; }
MSABI const float* s_afa230(void* p, const float* in, float dt, const float* v) {
  need(p == c.w.cushion);
  val(kAfa230), put_bytes(in, 12), val(dt), put_bytes(v, 12);
  return c.cush;
}
MSABI void s_f0cb50(void* actor, const float* v) { need(actor == c.w.actor), val(kF0cb50), put_bytes(v, 12); }
MSABI void s_119fa30(void* self, uint8_t* msg, const float* a, const float* b) { val(k119fa30), val(which(self)), val(ld<uint64_t>(msg)), put_bytes(a, 12), put_bytes(b, 12); }
MSABI void s_msgInit(void*, uint32_t a, uint32_t b) { val(kMsgInit), val(a), val(b); }
MSABI const uint8_t* s_lookup(const uint8_t* cls16, uint32_t hash) { return val(kLookup), val(uint64_t(cls16) - 0x10), val(hash), lookupByte(hash); }
MSABI void s_field(void*, uint32_t idx, const void* v, uint32_t n) { val(kField), val(idx), val(n), put_bytes(v, n); }
MSABI void s_send(void* self, uint8_t* msg) { val(kSend), val(which(self)), val(ld<uint64_t>(msg)); }
MSABI void s_sendA(void* self, uint8_t* msg) { val(kSendA), val(which(self)), val(ld<uint64_t>(msg)); }
MSABI void s_target(uint8_t* msg, void* actor, uint32_t r8) { need(actor == c.w.actor), val(kTarget), val(ld<uint64_t>(msg)), val(r8); }
MSABI void s_keepAlive(void* self, uint8_t* msg, float t) { val(kKeepAlive), val(which(self)), val(ld<uint64_t>(msg)), val(t); }
MSABI void s_driverUpdate(void* self, const void* cls, uint32_t r8, float dt) { val(kDriverUpdate), val(which(self)), val(uint32_t(uint64_t(cls) - img())), val(r8), val(dt); }
MSABI float s_since(void* self) { return val(kSince), val(which(self)), c.tsm; }
MSABI float s_inState(void* self) { return val(kInState), val(which(self)), c.tis; }
MSABI float* s_plat(void* rider, float* out, const float* pos, const float* prev) {
  need(rider == c.w.rider);
  val(kPlat), put_bytes(pos, 12), put_bytes(prev, 12);
  std::memcpy(out, c.plat, 12);
  return out;
}
MSABI uint64_t s_msgClass(const char* n) { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
MSABI float s_clock() { return val(kClock), c.clock; }
MSABI void s_vf98(void* self, uint32_t v) { val(kVf98), val(which(self)), val(uint8_t(v)); }
MSABI void s_vfA0(void* self) { val(kVfA0), val(which(self)); }
MSABI void s_vfA8(void* self) { val(kVfA8), val(which(self)); }
MSABI void s_vfB0(void* self, float dt, uint8_t* msg) { val(kVfB0), val(which(self)), val(dt), val(ld<uint64_t>(msg)); }

// ---- the port's environment
struct Port final : AtRunEnv {
  AtMsg pool[8];
  int used = 0;
  // AndThrowEnv (only what the Local path uses)
  uint32_t HeroId() override { return idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), id & 1 && c.hasEntity ? c.w.entity : nullptr; }
  const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(a + 0x88) > 0 ? 1 : 2)), val(cls);
    switch (cls) {
      case 0xb240010: return c.hasProc ? c.w.proc : nullptr;
      case 0xb2404b0: return c.hasBase ? c.w.base : nullptr;
      case 0xc22cdf0: return c.w.rider;
      case 0xb21e790: return c.hasWam ? c.w.wam : nullptr;
      case 0xae90a30: return c.hasMelee ? c.w.melee : nullptr;
      case 0xb215ce0: return c.hasAir ? c.w.air : nullptr;
      case 0xae90720: return c.hasCushion ? c.w.cushion : nullptr;
    }
    need(false);
    return nullptr;
  }
  void BaseInit() override { need(false); }
  void BaseVf21() override { need(false); }
  uint32_t PerkYank(const uint8_t*, bool) override { need(false); return 0; }
  uint32_t PerkThrow(const uint8_t*, bool) override { need(false); return 0; }
  float PerkRate(const uint8_t*) override { need(false); return 0; }
  float PerkSpeed(const uint8_t*) override { need(false); return 0; }
  const uint8_t* HeroConfig() override { need(false); return nullptr; }
  uint8_t* Graph() override { need(false); return nullptr; }
  void GraphTag(uint32_t, uint32_t) override { need(false); }
  uint8_t* PostMessage(uint32_t, uint32_t) override { need(false); return nullptr; }
  void Call12a76f0() override { need(false); }
  void Call12a6fe0() override { need(false); }
  void TailVf110() override { need(false); }
  void TailVf118() override { need(false); }
  void Tail129aa50() override { need(false); }
  void BaseExit(uint64_t) override { need(false); }
  bool HasPose() override { need(false); return false; }
  void PoseCall(uint32_t, uint32_t) override { need(false); }
  void ReleaseHandle(size_t) override { need(false); }
  void SturdyOff(const uint8_t*) override { need(false); }
  const uint8_t* Cache228() override { need(false); return nullptr; }
  void Call10537b0() override { need(false); }
  const uint8_t* Call2be4170() override { need(false); return nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t) override { need(false); }
  bool Vf6() override { need(false); return false; }
  void CombatCameraOff() override { need(false); }
  bool HasStance() override { need(false); return false; }
  void StanceClear() override { need(false); }
  bool HasMover() override { need(false); return false; }
  void MoverClearBits(uint32_t) override { need(false); }
  void LocalBaseInit() override { need(false); }
  void Init420(uint8_t*) override { need(false); }
  uint64_t MessageClass(const char* n) override { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
  bool ObjVf700() override { need(false); return false; }
  bool ObjVfC8(float) override { need(false); return false; }
  bool Call108ac00() override { need(false); return false; }
  bool ObjVfF8() override { need(false); return false; }
  uint32_t SelfVf88() override { need(false); return 0; }
  uint8_t SelfVf80() override { need(false); return 0; }
  bool ObjVf2a8(uint8_t, uint32_t, float) override { need(false); return false; }
  bool ObjVfB0() override { need(false); return false; }
  bool Transitions() override { need(false); return false; }
  // AtRunEnv
  float StateClock(const uint8_t*) override { return val(kClock), c.clock; }
  const float* ActorMatrix() override { return static_cast<const float*>(matrixNow()); }
  Vec3 ActorPosition(AndThrowLocal&) override { return val(kPos), val(uint8_t(0)), Vec3{c.hero[0], c.hero[1], c.hero[2]}; }
  AtMsg* MsgNew(uint64_t cls) override {
    AtMsg* m = &pool[used++];
    m->cls = cls;
    val(kMsgInit), val(uint32_t(0)), val(uint32_t(0x20));
    return m;
  }
  void MsgField(AtMsg* m, uint32_t hash, const void* v, uint32_t n) override {
    const uint8_t* p = lookupByte(hash);
    val(kLookup), val(m->cls), val(hash);
    val(kField), val(p ? uint32_t(*p) : 0xffffffffu), val(n), put_bytes(v, n);
  }
  void MsgSend(AndThrowLocal& l, AtMsg* m) override { val(kSend), val(which(l.b)), val(m->cls); }
  void MsgSendA(AndThrowLocal& l, AtMsg* m) override { val(kSendA), val(which(l.b)), val(m->cls); }
  void MsgTarget(AndThrowLocal&, AtMsg* m) override { val(kTarget), val(m->cls), val(uint32_t(0)); }
  void MsgKeepAlive(AndThrowLocal& l, AtMsg* m, float t) override { val(kKeepAlive), val(which(l.b)), val(m->cls), val(t); }
  void DriverUpdate(AndThrowLocal& l, float dt) override { val(kDriverUpdate), val(which(l.b)), val(uint32_t(0xb2405a0)), val(uint32_t(3)), val(dt); }
  float TimeSinceMessage(AndThrowLocal& l) override { return val(kSince), val(which(l.b)), c.tsm; }
  float TimeInState(AndThrowLocal& l) override { return val(kInState), val(which(l.b)), c.tis; }
  void SelfVf98(AndThrowLocal& l, bool v) override { val(kVf98), val(which(l.b)), val(uint8_t(v)); }
  void SelfVfA0(AndThrowLocal& l) override { val(kVfA0), val(which(l.b)); }
  void SelfVfA8(AndThrowLocal& l) override { val(kVfA8), val(which(l.b)); }
  void SelfVfB0(AndThrowLocal& l, float dt, AtMsg* m) override { val(kVfB0), val(which(l.b)), val(dt), val(m->cls); }
  void FxStop(AndThrowLocal&) override { val(kFxStop), val(uint32_t(8)), val(0.0f); }
  void FxStart(AndThrowLocal&) override { val(kFxStart), val(uint32_t(8)); }
  void WamRelease() override { val(kWamB), val(uint8_t(c.hasWamObj)), val(kWamA), val(uint8_t(c.hasWamObj)); }
  Vec3 PlatformPos(const uint8_t*, const Vec3& pos, const Vec3& prev) override {
    val(kPlat), put_bytes(&pos, 12), put_bytes(&prev, 12);
    return {c.plat[0], c.plat[1], c.plat[2]};
  }
  void LocalBaseEnter(AndThrowLocal& l, const uint8_t* data) override { val(kLocalBaseEnter), val(which(l.b)), put_bytes(data, 0xb4); }
  void LocSetAttached(AndThrowLocal&, uint8_t side) override { val(kLocSetAtt), val(0x140), val(uint32_t(0)), val(side); }
  uint32_t LocId1160180(AndThrowLocal&) override { return val(kLoc1160180), val(0x140), val(uint8_t(1)), c.locA; }
  uint32_t LocEntity(AndThrowLocal&) override { return val(kLocEntity), val(0x140), c.locB; }
  void Call_afa480(AndThrowLocal&) override { val(kAfa480); }
  void Lock271f0(float v) override { val(kF271f0), val(uint8_t(c.hasLock)), val(v); }
  void Lock26ea0(uint32_t m) override { val(kF26ea0), val(uint8_t(c.hasLock)), val(m); }
  void Wam104a980(uint32_t v) override { val(k104a980), val(uint8_t(c.hasWamObj)), val(v); }
  void Wam1047b20(uint32_t v) override { val(k1047b20), val(uint8_t(c.hasWamObj)), val(v); }
  uint64_t EventSink() override { return val(kSink), val(uint8_t(c.hasBus)), c.hasSink ? uint64_t(c.w.sink) : 0; }
  bool HasEventBus() override { return c.hasBus; }
  void PostTransition(uint64_t sink, uint32_t hash, uint32_t heroId, const char* name) override {
    val(kPost9cc), val(sink), val(hash), val(heroId), val(uint64_t(4)), val(uint8_t(0));
    put_bytes(name, std::strlen(name) + 1);
  }
  void LocalBaseExit(AndThrowLocal& l) override { val(kLocalBaseExit), val(which(l.b)); }
  void Call_afa4a0(AndThrowLocal&) override { val(kAfa4a0); }
  bool HasCamObj() override { return c.hasCam; }
  void CamEnd() override { val(kCamA), val(kCamB); }
  bool HasWam() override { return c.hasWamObj; }
  void WamEnd() override { val(kWamA), val(uint8_t(c.hasWamObj)), val(kWamB), val(uint8_t(c.hasWamObj)), val(kWamC), val(uint8_t(c.hasWamObj)); }
  bool HasLock() override { return c.hasLock; }
  void LockEnd() override { val(kLockEnd), val(uint32_t(0)); }
  const uint8_t* Processor(AndThrowLocal& l) override { return val(kProcessor), val(which(l.b)), c.hasPaired ? c.w.proc : nullptr; }
  void ReleaseLocalHandle(size_t off) override { val(kRelease), val(int(off)); }
  void ProcCall129a0f0(const uint8_t*) override { val(k129a0f0); }
  Vec3 ComponentPosition(const uint8_t*) override { return val(kPos), val(uint8_t(1)), Vec3{c.tgt[0], c.tgt[1], c.tgt[2]}; }
  void Launch(const uint8_t*, uint32_t id, const Vec3& a, const Vec3& b) override {
    val(kLaunch), val(id), val(uint32_t(0)), val(uint32_t(0xffffffffu)), put_bytes(&a, 12), put_bytes(&b, 12), val(uint8_t(0)), val(uint64_t(0));
  }
  void Call14595b0(uint32_t h, float v) override { val(k14595b0), val(h), val(v); }
  void PostDeinit(uint64_t sink, uint32_t heroId, const char* name) override {
    val(kDeinit), val(sink), val(heroId), val(uint64_t(4)), val(uint16_t(0x101));
    put_bytes(name, std::strlen(name) + 1);
  }
  float GraphTime() override { return val(kGraphTime), val(uint32_t(0)), c.gt; }
  float GraphRate() override { return val(kGraphRate), val(uint32_t(0)), c.gr; }
  AtGraphMotion GraphMotion() override {
    val(kMotion);
    AtGraphMotion m{};
    std::memcpy(reinterpret_cast<uint8_t*>(&m) + 4, c.motion, 28);
    return m;
  }
  void GraphFacing(const Vec3& v, const AtFacingDesc& d) override {
    val(kFacing), put_bytes(&v, 12);
    put_bytes(&d, 0x18);
    val(d.sign), val(d.zero), val(d.one);
  }
  float ProcCall129a670(const uint8_t*) override { return val(k129a670), c.fv; }
  bool AirCombatBoost(const uint8_t*, float* out) override { val(kFaa950), val(*out); return *out = c.boost, c.boostRet; }
  Vec3 Cushion(const uint8_t*, const Vec3& in, float dt, const Vec3& v) override {
    val(kAfa230), put_bytes(&in, 12), val(dt), put_bytes(&v, 12);
    return {c.cush[0], c.cush[1], c.cush[2]};
  }
  void MoveActor(const Vec3& v) override { val(kF0cb50), put_bytes(&v, 12); }
  void BaseUpdate(AndThrowLocal& l, AtMsg* m, const Vec3& a, const Vec3& b) override { val(k119fa30), val(which(l.b)), val(m->cls), put_bytes(&a, 12), put_bytes(&b, 12); }
};

__attribute__((noinline)) void poison(uint8_t v) {
  volatile uint8_t buf[0x3000];
  for (auto& b : buf) b = v;
  asm volatile("" ::"r"(buf) : "memory");
}

float rf(Rng& r, bool nan = true) {
  switch (r.next() % 20) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return nan ? __builtin_bit_cast(float, uint32_t(0x7fc00000u | (r.next() & 0x3fffff))) : 1.0f;
    case 3: return r.chance(50) ? INFINITY : -INFINITY;
    case 4: return float(int(r.next() % 200000) - 100000) * 1e3f;
    case 5: return float(int(r.next() % 2001) - 1000) * 1e-5f;
    default: return float(int(r.next() % 4001) - 2000) * 0.01f;
  }
}
float rpos(Rng& r) { return float(int(r.next() % 4001) - 2000) * 0.01f; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 7000000;
  ts::Checker k{"state_web_yank_and_throw_local_oracle"};
  Rng r(2026);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId},   {0x28a8970, (const void*)&s_entity},    {0x29bd860, (const void*)&s_find1},    {0x29bea20, (const void*)&s_find2},
      {0x12a7a40, (const void*)&s_localBaseEnter}, {0x12a7f10, (const void*)&s_localBaseExit}, {0x1161030, (const void*)&s_locSetAtt},
      {0x1160180, (const void*)&s_loc1160180}, {0x11602a0, (const void*)&s_locEntity}, {0xafa480, (const void*)&s_afa480}, {0xf271f0, (const void*)&s_f271f0},
      {0xf26ea0, (const void*)&s_f26ea0},    {0x104a980, (const void*)&s_104a980},   {0x1047b20, (const void*)&s_1047b20},  {0x10395c0, (const void*)&s_sink},
      {0x9cc870, (const void*)&s_9cc870},    {0xafa4a0, (const void*)&s_afa4a0},     {0x17f98f0, (const void*)&s_17f98f0},  {0x17f7f60, (const void*)&s_17f7f60},
      {0x10dab70, (const void*)&s_10dab70},  {0x10e3490, (const void*)&s_10e3490},   {0x1047850, (const void*)&s_1047850},  {0x10478d0, (const void*)&s_10478d0},
      {0x1047870, (const void*)&s_1047870},  {0xf26f10, (const void*)&s_f26f10},     {0x119f3f0, (const void*)&s_processor}, {0x29bd730, (const void*)&s_release},
      {0x129a0f0, (const void*)&s_129a0f0},  {0x29ba760, (const void*)&s_pos},       {0xafea50, (const void*)&s_launch},    {0x14595b0, (const void*)&s_14595b0},
      {0x9c86b0, (const void*)&s_9c86b0},    {0x28cc750, (const void*)&s_gt},        {0x28cc700, (const void*)&s_gr},       {0x425ee0, (const void*)&s_motion},
      {0x28c8f30, (const void*)&s_facing},   {0x129a670, (const void*)&s_129a670},   {0xfaa950, (const void*)&s_faa950},     {0xafa230, (const void*)&s_afa230},
      {0xf0cb50, (const void*)&s_f0cb50},    {0x119fa30, (const void*)&s_119fa30},   {0x3133b60, (const void*)&s_msgInit},  {0x3093b20, (const void*)&s_lookup},
      {0x3505730, (const void*)&s_field},    {0x3678e20, (const void*)&s_send},      {0x3678bf0, (const void*)&s_sendA},    {0x3536d00, (const void*)&s_target},
      {0x3678d40, (const void*)&s_keepAlive}, {0x29ba030, (const void*)&s_driverUpdate}, {0x3678de0, (const void*)&s_since}, {0x3673d70, (const void*)&s_inState},
      {0x3533ae0, (const void*)&s_plat},     {0x3505f00, (const void*)&s_msgClass},  {0x34588b0, (const void*)&s_clock},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.selfVt[0x98 / 8] = (const void*)&s_vf98, c.selfVt[0xa0 / 8] = (const void*)&s_vfA0, c.selfVt[0xa8 / 8] = (const void*)&s_vfA8, c.selfVt[0xb0 / 8] = (const void*)&s_vfB0;
  AtRunGlobals g{};
  g.one = o.exe.ref<float>(0x52f5cb8), g.minusOne = o.exe.ref<float>(0x52f5cbc), g.minusZero = o.exe.ref<float>(0x531efc0), g.effectDelay = o.exe.ref<float>(0x5367be0);
  g.sinceMessage = o.exe.ref<float>(0x52f7de8), g.keepAliveTime = o.exe.ref<float>(0x52f9954), g.facingScale = o.exe.ref<float>(0x534d6a0);
  g.noEvent = o.exe.ref<float>(0x52f96c0), g.minRemain = o.exe.ref<float>(0x52f7dd4), g.nearSq = o.exe.ref<float>(0x5326b18), g.pushSpeed = o.exe.ref<float>(0x52f7e00);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x12a28c0);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x12a2c60);
  auto o_update = o.fn<MSABI void (*)(void*, float, void*)>(0x12a3070);
  auto o_batchA = o.fn<MSABI void (*)(void*, int, float)>(0x12a3920);
  auto o_batchB = o.fn<MSABI void (*)(void*, int, float)>(0x12a3ae0);
  auto o_plat = o.fn<MSABI void (*)(void*, float)>(0x12a9050);
  auto o_keep = o.fn<MSABI void (*)(void*, float)>(0x12a91e0);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"OnEnter 0x12a28c0", "OnExit 0x12a2c60", "update 0x12a3070", "batch 0x12a3920", "batch 0x12a3ae0", "step 0x12a9050", "step 0x12a91e0"};
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    for (int li = 0; li < kLocals; li++) {
      uint8_t* l = w.local[li];
      put64(l, c.selfVt), put64(l + 0x10, w.actor), put64(l + 0x128, w.cache);
      l[0x25] = uint8_t(r.chance(60) ? 1 : r.next());
    }
    for (int li = 0; li < kLocals; li++) {
      uint8_t* l = w.local[li];
      put<float>(l + 0x18, r.chance(70) ? 1.0f : rpos(r));
      l[0x412] |= 2, l[0x422] |= 2;
      l[kAtlPhase] = r.chance(80) ? uint8_t(r.next() % 7) : (r.chance(50) ? uint8_t(0xff - r.next() % 3) : uint8_t(r.next()));
      for (size_t off : {0x37cu, 0x388u, 0x38cu, 0x390u, 0x394u, 0x398u, 0x39cu}) put<float>(l + off, rf(r));
      if (r.chance(30)) put<float>(l + 0x388, 0.0f), put<float>(l + 0x38c, 0.0f), put<float>(l + 0x390, 0.0f);
      l[0x381] = r.chance(30);
      l[kAtlFlags] = uint8_t(r.next());
      put<uint32_t>(l + kAtlTargetHandle, uint32_t(r.next()) | (r.chance(80) ? 1u : 0u));
    }
    // the world
    c.hasMat = r.chance(75);
    put64(w.actor, c.hasMat ? static_cast<void*>(w.mat) : nullptr);
    put<uint16_t>(w.actor + 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(w.entity + 0x88, r.chance(50) ? 0 : 1);
    for (float& f : w.mat) f = rf(r, r.chance(20));
    if (r.chance(60)) {  // a plausible rotation most of the time
      for (float& f : w.mat) f = rpos(r) * 0.1f;
    }
    put64(w.cache + 0x50, w.graph);
    c.hasBus = r.chance(70), c.hasCam = r.chance(60), c.hasWamObj = r.chance(60), c.hasLock = r.chance(60), c.hasSink = r.chance(70);
    put64(w.cache + 0x110, c.hasBus ? static_cast<void*>(w.bus) : nullptr);
    put64(w.cache + 0x138, c.hasCam ? static_cast<void*>(w.camObj) : nullptr);
    put64(w.cache + 0x128, c.hasWamObj ? static_cast<void*>(w.wamObj) : nullptr);
    put64(w.cache + 0x1a8, c.hasLock ? static_cast<void*>(w.lockObj) : nullptr);
    c.hasEntity = r.chance(80), c.hasWam = r.chance(70), c.hasMelee = r.chance(75), c.hasAir = r.chance(60), c.hasCushion = r.chance(60), c.hasProc = true /* the original reads the processor unchecked */, c.hasPaired = r.chance(85),
    c.hasBase = true;  // the original reads +0x2ec of it unchecked
    c.boostRet = r.chance(60);
    c.locA = uint32_t(r.next()), c.locB = r.chance(30) ? c.locA : uint32_t(r.next());
    c.gt = r.chance(80) ? float(int(r.next() % 600) - 100) * 0.01f : rf(r), c.gr = r.chance(80) ? rpos(r) : rf(r);
    c.fv = r.chance(80) ? rpos(r) : rf(r), c.boost = rf(r), c.tsm = r.chance(50) ? 0.05f : rpos(r), c.tis = r.chance(40) ? 0.0f : rf(r), c.clock = rf(r);
    for (float& f : c.motion) f = rf(r);
    for (int q = 0; q < 3; q++) c.plat[q] = rf(r), c.cush[q] = rf(r), c.hero[q] = rf(r), c.tgt[q] = r.chance(40) ? c.hero[q] + rpos(r) * 0.03f : rf(r);
    for (uint8_t& b : c.idxBytes) b = uint8_t(r.next());
    c.outCls = r.next();
    put<uint64_t>(w.outMsg, c.outCls);
    if (r.chance(4)) c.tsm = g.sinceMessage;  // the boundary of the keep-alive window
    if (r.chance(4)) {  // phase 4 with the spin ending exactly minRemain after the graph time
      w.local[0][kAtlPhase] = 4;
      put<float>(w.local[0] + 0x37c, g.minRemain), c.gt = 0.0f;
      put<float>(w.local[0] + 0x388, 1.0f);
      w.proc[0x39c] &= 0xfe;
    }
    // components
    put<uint32_t>(w.entity + 0x10, uint32_t(r.next()));
    const bool nearBoundary = r.chance(5);
    if (nearBoundary) {  // the push-away test with the squared distance exactly nearSq (1.5 along x: (0 + 2.25) + 0 in float)
      c.hero[0] = 2.0f, c.hero[1] = 1.0f, c.hero[2] = 3.0f;
      c.hasEntity = c.hasWam = true;
      put<uint32_t>(w.local[0] + kAtlTargetHandle, ld<uint32_t>(w.local[0] + kAtlTargetHandle) | 1u);
      put<float>(w.wam + 0xd0, 0.5f), put<float>(w.wam + 0xd4, 1.0f), put<float>(w.wam + 0xd8, 3.0f);
      need(g.nearSq == 2.25f);
    } else if (r.chance(30)) put<float>(w.wam + 0xd0, c.hero[0] + rpos(r) * 0.01f), put<float>(w.wam + 0xd4, c.hero[1] + rpos(r) * 0.01f), put<float>(w.wam + 0xd8, c.hero[2] + rpos(r) * 0.01f);
    for (size_t off : {0xd0u, 0xd4u, 0xd8u, 0x178u, 0x17cu, 0x180u}) {
      if (r.chance(60) && !(nearBoundary && off < 0xe0)) put<float>(w.wam + off, rf(r));
    }
    put<float>(w.air + 0xdc, r.chance(50) ? 0.5f : rf(r));
    if (r.chance(50)) put<uint32_t>(w.melee + 0x208, idOf(w.actor));
    if (r.chance(30)) w.melee[0x2a9] = 0;
    if (r.chance(60)) w.proc[0x39c] &= uint8_t(r.next()), w.proc[0x39c] |= r.chance(50) ? 0x10 : 0;
    w.proc[0x2fc] = r.chance(85) ? uint8_t(r.next() % 7) : uint8_t(r.next());
    if (r.chance(30)) w.proc[0x39c] &= 0xfe;
    // data
    if (r.chance(50)) put<uint32_t>(w.data + 0x80, 0x13);
    if (r.chance(40)) put<uint32_t>(w.data + 0x64, 0x28320e0e);
    // initial state; fix the Local that the single functions run on
    start = w;
    const int fn = i % 7;
    int count = 1 + int(r.next() % 3);
    AndThrowLocal* list[kLocals + 1] = {};
    uint8_t* olist[kLocals + 1] = {w.local[0], w.local[1], w.local[2], w.local[0]};
    const float dt = r.chance(80) ? rpos(r) * 0.02f : rf(r);
    auto runOriginal = [&]() {
      switch (fn) {
        case 0: o_enter(w.local[0], w.data); break;
        case 1: o_exit(w.local[0]); break;
        case 2: o_update(w.local[0], dt, w.outMsg); break;
        case 3: o_batchA(olist, count, dt); break;
        case 4: o_batchB(olist, count, dt); break;
        case 5: o_plat(w.local[0], dt); break;
        case 6: o_keep(w.local[0], dt); break;
      }
    };
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run;
      poison(run ? 0xaa : 0x55);
      runOriginal();
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2;
    port.used = 0;
    // the port runs on the world's instances (the env compares by address)
    AndThrowLocal* wl[kLocals];
    for (int li = 0; li < kLocals; li++) wl[li] = reinterpret_cast<AndThrowLocal*>(w.local[li]);
    for (int li = 0; li < kLocals; li++) list[li] = wl[li];
    AtMsg* outm = reinterpret_cast<AtMsg*>(w.outMsg);
    switch (fn) {
      case 0: AtlOnEnter(*wl[0], w.data, g, port); break;
      case 1: AtlOnExit(*wl[0], g, port); break;
      case 2: AtlUpdate(*wl[0], dt, outm, g, port); break;
      case 3: AtlBatchA(list, count, dt, g, port); break;
      case 4: AtlBatchB(list, count, dt, g, port); break;
      case 5: AtlPlatformStep(*wl[0], dt, port); break;
      case 6: AtlKeepAliveStep(*wl[0], dt, g, port); break;
    }
    // compare the world bytes both original runs agree on
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wp = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wp[q] & m;
    }
    k.eq_bytes(b, a, names[fn], i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      k.eq_u32(uint32_t(c.log[2].size()), uint32_t(c.log[0].size()), "call log size", i);
      k.eq_u32(uint32_t(c.log[1].size()), uint32_t(c.log[0].size()), "original deterministic: call log size", i);
    } else {
      std::vector<uint8_t> a0 = c.log[0], p = c.log[2];
      for (size_t q = 0; q < a0.size(); q++) {
        const uint8_t m = uint8_t(~(c.log[0][q] ^ c.log[1][q]));
        a0[q] &= m, p[q] &= m;
      }
      if (std::getenv("TRACE") && p != a0) {
        std::fprintf(stderr, "case %d fn %d phase %d flags %02x hasWam %d hasMat %d\n", i, fn, int8_t(start.local[0][kAtlPhase]), start.local[0][kAtlFlags], c.hasWam, c.hasMat);
        for (size_t q = 0; q + 4 <= a0.size(); q += 4)
          std::fprintf(stderr, "%03zx orig %08x port %08x%s\n", q, ld<uint32_t>(a0.data() + q), ld<uint32_t>(p.data() + q), ld<uint32_t>(a0.data() + q) != ld<uint32_t>(p.data() + q) ? "  <<<" : "");
        std::fprintf(stderr, "hero %g %g %g wam %g %g %g\n", c.hero[0], c.hero[1], c.hero[2], ld<float>(start.wam + 0xd0), ld<float>(start.wam + 0xd4), ld<float>(start.wam + 0xd8));
        std::abort();
      }
      k.eq_bytes(p, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
