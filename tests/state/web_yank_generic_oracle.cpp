// Oracle test of HeroStateWebYankGeneric and its Local (port/state/web_yank_generic.cpp, msm2/state_web_yank_generic.h): the processor's vf10 0x12b0940, vf11 0x12b09b0,
// vf13 0x12b0ea0 and the Local's vf10 0x12b22e0, vf11 0x12b2300, vf13 0x12b23c0, vf12 0x12b2490 and batch 0x12b2d70 from Spider-Man2.exe next to the port on random
// instance bytes, worlds and engine answers. Every engine call (and the yank base's ported functions) is a logging stub; 0x12886f0 runs for real. The original runs twice
// with the stack poisoned 0x55 / 0xaa and only the bits both runs agree on are compared (world bytes, return values and call logs).
// Usage: state_web_yank_generic_oracle <recordings> <test set> [cases]   (cases = 8 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_generic.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t {
  kHeroId = 1, kEntity, kFind, kLocEntity, kCfg, kActorPos, kEntPos, kResolve, kBaseInit, kSetProcFlags, kBaseEnter, kBaseSetup, kVfA8, kVfB0, kBaseExit, k1160c30, k1160290, kShotVf,
  k1053810, kAddMarker, k29ba570, k1033770, k10537b0, k9d89b0, k9d87f0, k10395c0, k9c83b0, kLBaseInit, kLBaseEnter, kLBaseExit, kPose50, kPose58, kLock26e90, kIsA, kProcessor,
  kObjClass, k12a78b0, kPhaseTime, kStateTime, k113a470, kPlatform, k12a92d0, k12a8ec0, kVfD8, kFc35d0, kQInit, kQuery, kQResult, kTiming, kVf168, k3471140, kGraphTag, k12a6f60,
  kConsume, k10481a0, k145fcc0, k1460790, kRequest, k1460d00, k1460560, kTrans1, kTrans2, kVf68,
};

struct World {
  alignas(16) uint8_t proc[0x3a0], local[0x3f8], data[0xb4], cache[0x330], actor[0x100], ents[4][0x100], shot[0x40], wamT[0x200], cfg[0x1000], mover[0x800], marker[2][0x200],
      newMarker[2][0x200], c228[0x40], bus[0x20], pose[0x20], lock[0x20], buttons[0x20], camObj[0x20], wam[0x20], hobj[0x20], look[0x20], qres[0x100], posSelf[16], posEnt[4][16],
      c110[0x20], lbuf[2][8], wamU[0x20], graph[0x100], obj[2][0x20];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0, newCount = 0;
  bool hasEnt[4], hasMarker, hasProc, isGeneric, isWhip, hasObj, hasShot, hasWamT, d8, fc35, qOk, hasRes, timingOk, vf168, e3471, isa, req, trans1, trans2, vf68, a6f60;
  uint32_t salt, shotKind, graphTag, req1460560, tphase0, tphase1;
  float tphase[2], tstate, timing[2];
  uint8_t qInit[0x40], reqInit[16], reqBuf[16];
} c;

void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[c.run].insert(c.log[c.run].end(), b, b + n);
}
template <class T> void val(T v) { put_bytes(&v, sizeof v); }
void need(bool ok) {
  if (!ok) std::abort();
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t idOf(const uint8_t* a) { return uint32_t(ld<uint16_t>(a + 8) & 0x7ff) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff); }
int key(const void* p, size_t extra = 0) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  if (b >= c.w.proc && b < c.w.proc + sizeof c.w.proc) return int(b - c.w.proc + extra);
  if (b >= c.w.local && b < c.w.local + sizeof c.w.local) return 0x10000 + int(b - c.w.local + extra);
  if (b >= c.w.data && b < c.w.data + sizeof c.w.data) return 0x20000 + int(b - c.w.data + extra);
  return 0x30000;
}
uint32_t handleFor(uint32_t o) { return (o * 2654435761u) ^ c.salt; }
uint8_t* entityFor(uint32_t h) {
  const uint32_t k = h % 5;
  return k == 0 || !c.hasEnt[k - 1] ? nullptr : c.w.ents[k - 1];
}
int entCode(const void* e) {
  for (int i = 0; i < 4; i++)
    if (e == c.w.ents[i]) return i;
  return e == nullptr ? 8 : 9;
}
uint8_t* markerFor(uint32_t h) { return h % 3 != 0 && c.hasMarker ? c.w.marker[h & 1] : nullptr; }
uint8_t* compFor(uint32_t cls) {
  switch (cls) {
    case 0xad6ec60: return c.hasShot ? c.w.shot : nullptr;
    case 0xb2173d0: return c.hasWamT ? c.w.wamT : nullptr;
    case 0xae3dbd0: return c.hasMarker ? c.w.marker[0] : nullptr;
  }
  need(false);
  return nullptr;
}
int ptrCode(const void* p) {
  if (p == nullptr) return 0;
  if (p == c.w.proc) return 1;
  if (p == c.w.local) return 2;
  if (p == c.w.cache) return 3;
  for (int i = 0; i < 4; i++)
    if (p == c.w.ents[i]) return 4 + i;
  for (int i = 0; i < 2; i++)
    if (p == c.w.marker[i]) return 8 + i;
  for (int i = 0; i < 2; i++)
    if (p == c.w.newMarker[i]) return 10 + i;
  if (p == c.w.obj[0]) return 12;
  if (p == c.w.obj[1]) return 13;
  if (p == c.w.pose) return 14;
  if (p == c.w.lock) return 15;
  if (p == c.w.c228) return 16;
  if (p == c.w.bus) return 17;
  if (p == c.w.look) return 18;
  if (p == c.w.shot) return 19;
  if (p == c.w.hobj) return 20;
  if (p == c.w.qres) return 21;
  return 99;
}

const void* selfVt[0x80] = {};
const void* poseVt[0x20] = {};
const void* hobjVt[0x80] = {};
const void* shotVt[0x80] = {};
const void* procVt[0x80] = {};

// ---- the stubs (the original)
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return val(kHeroId), val(uint8_t(self == c.w.proc)), *out = idOf(c.w.actor), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
void* find(uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  return compFor(r);
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t* out) { return val(kLocEntity), val(key(loc)), *out = handleFor(uint32_t(key(loc)) + 0x55), out; }
MSABI void* s_cfg(void* h) { return val(kCfg), val(uint8_t(h == c.w.cache + 0x1000)), c.w.cfg; }
MSABI const float* s_actorPos(void* self) { return val(kActorPos), val(key(self)), reinterpret_cast<float*>(c.w.posSelf); }
MSABI const float* s_entPos(void* e) { return val(kEntPos), val(entCode(e)), reinterpret_cast<float*>(c.w.posEnt[entCode(e) & 3]); }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), markerFor(*h); }
MSABI void s_baseInit(void* p) { need(p == c.w.proc), val(kBaseInit); }
MSABI void s_setProcFlags(void* p, uint32_t v) { need(p == c.w.proc), val(kSetProcFlags), val(v); }
MSABI void s_baseEnter(void* p, void* data) { need(p == c.w.proc), val(kBaseEnter), put_bytes(data, 0xb4); }
MSABI void s_baseSetup(void* p, void* e, uint32_t kind) { need(p == c.w.proc), val(kBaseSetup), val(entCode(e)), val(uint8_t(kind)); }
MSABI void s_vfA8(void* p) { need(p == c.w.proc), val(kVfA8); }
MSABI void s_vfB0(void* p) { need(p == c.w.proc), val(kVfB0); }
MSABI void s_baseExit(void* p, uint64_t next, uint64_t r8) { need(p == c.w.proc), val(kBaseExit), val(next), val(r8); }
MSABI void s_1160c30(void* look) { val(k1160c30), val(ptrCode(look)); }
MSABI int s_1160290(void* look) { return val(k1160290), val(ptrCode(look)), int(c.salt >> 20) % 7 - 1; }
MSABI int s_shotVf(void* shot) { return val(kShotVf), val(ptrCode(shot)), int(c.shotKind); }
MSABI void s_1053810(void* c228, uint32_t a, uint32_t b, uint32_t cc, uint8_t flag) { val(k1053810), val(ptrCode(c228)), val(a), val(b), val(cc), val(flag); }
MSABI void* s_addMarker(void* e, const void* cls, const void* desc) {
  val(kAddMarker), val(entCode(e)), val(uint32_t(uint64_t(cls) - img())), put_bytes(desc, kWygMarkerDescSize);
  return c.w.newMarker[c.newCount++ & 1];
}
MSABI void s_29ba570(void* m, uint32_t z) { val(k29ba570), val(ptrCode(m)), val(z); }
MSABI void s_1033770(void* o) { val(k1033770), val(ptrCode(o)); }
MSABI void s_10537b0(void* o) { val(k10537b0), val(ptrCode(o)); }
MSABI void* s_9d89b0(void* actor) { return val(k9d89b0), val(uint8_t(actor == c.w.actor)), c.hasObj ? c.w.obj[0] : nullptr; }
MSABI void s_9d87f0(void* o) { val(k9d87f0), val(ptrCode(o)); }
MSABI void* s_10395c0(void* bus) { return val(k10395c0), val(ptrCode(bus)), c.hasObj ? c.w.obj[1] : nullptr; }
MSABI void s_9c83b0(void* o) { val(k9c83b0), val(ptrCode(o)); }
MSABI void s_lBaseInit(void* l) { need(l == c.w.local), val(kLBaseInit); }
MSABI void s_lBaseEnter(void* l, void* data) { need(l == c.w.local), val(kLBaseEnter), put_bytes(data, 0xb4); }
MSABI void s_lBaseExit(void* l, uint64_t next, uint64_t r8) { need(l == c.w.local), val(kLBaseExit), val(next), val(r8); }
MSABI void s_pose50(void* pose, uint32_t a, uint32_t b, float zero) { val(kPose50), val(ptrCode(pose)), val(a), val(b), val(zero); }
MSABI void s_pose58(void* pose, uint32_t a, uint32_t b) { val(kPose58), val(ptrCode(pose)), val(a), val(b); }
MSABI void s_lock26e90(void* lock, uint32_t v) { val(kLock26e90), val(ptrCode(lock)), val(v); }
MSABI bool s_isA(uint64_t cls, const void* info) {
  const uint32_t r = uint32_t(uint64_t(info) - img());
  val(kIsA), val(cls), val(r);
  return r == 0xb2418a0 ? c.isGeneric : r == 0xb2405a0 ? c.isWhip : c.isa;
}
MSABI void* s_processor(void* driver, int idx) { return val(kProcessor), val(driver == c.w.local + 0x48 ? 0 : 1), val(idx), c.hasProc ? c.w.proc : nullptr; }
MSABI uint64_t s_objClass(void* proc) { return val(kObjClass), val(ptrCode(proc)), 0x1000 + (c.salt & 0xff); }
MSABI void s_12a78b0(void* proc, uint8_t v) { val(k12a78b0), val(ptrCode(proc)), val(v); }
MSABI float s_phaseTime(void* l, uint32_t layer) { return need(l == c.w.local), val(kPhaseTime), val(layer), c.tphase[c.tphase0++ & 1]; }
MSABI float s_stateTime(void* l) { return need(l == c.w.local), val(kStateTime), c.tstate; }
MSABI void s_113a470(void* bus, float v) { val(k113a470), val(ptrCode(bus)), val(v); }
MSABI void s_platform(void* l, float dt) { val(kPlatform), val(key(l)), val(dt); }
MSABI void s_12a92d0(void* l) { need(l == c.w.local), val(k12a92d0); }
MSABI void s_12a8ec0(void* l, float v) { need(l == c.w.local), val(k12a8ec0), val(v); }
MSABI bool s_vfD8(void* l) { return need(l == c.w.local), val(kVfD8), c.d8; }
MSABI bool s_fc35d0(void* cam, uint32_t v) { return val(kFc35d0), val(ptrCode(cam)), val(v), c.fc35; }
MSABI void s_fc5590(uint8_t* q) { val(kQInit), std::memcpy(q, c.qInit, 0x40); }
MSABI bool s_fc7740(void* wam, uint8_t* q, uint32_t a, uint32_t b, void* e, uint32_t id, uint64_t z) {
  val(kQuery), val(uint8_t(wam == c.w.wam)), put_bytes(q, 0x40), val(a), val(b), val(entCode(e)), val(id), val(z);
  return c.qOk;
}
MSABI void* s_fbe2c0(uint8_t* q) { return val(kQResult), put_bytes(q, 0x40), c.hasRes ? c.w.qres : nullptr; }
MSABI bool s_fc9250(void* wam, uint8_t* t, uint32_t qid) {
  val(kTiming), val(uint8_t(wam == c.w.wam)), put_bytes(t + 8, 0x20), val(qid);
  if (c.timingOk) std::memcpy(t + 0x2c, &c.timing[0], 4), std::memcpy(t + 0x30, &c.timing[1], 4);
  return c.timingOk;
}
MSABI bool s_vf168(void* hobj, uint8_t* q) { return need(hobj == c.w.hobj), val(kVf168), put_bytes(q, 0x40), c.vf168; }
MSABI bool s_3471140(void* e) { return val(k3471140), val(entCode(e)), c.e3471; }
MSABI uint32_t s_graphTag(void* g, uint32_t hash) { return val(kGraphTag), val(uint8_t(g == c.w.graph + 0x158)), val(hash), c.graphTag; }
MSABI bool s_12a6f60(void* proc, uint32_t z) { return need(proc == c.w.proc), val(k12a6f60), val(z), c.a6f60; }
MSABI void s_consume(void* b, uint32_t hash, float w, uint32_t r9, uint8_t flag) { val(kConsume), val(uint8_t(b == c.w.buttons)), val(hash), val(w), val(r9), val(flag); }
MSABI void* s_10481a0(void* wu, uint8_t a, uint8_t b) { return val(k10481a0), val(uint8_t(wu == c.w.wamU)), val(a), val(b), c.w.ents[c.salt & 3]; }
MSABI void s_145fcc0(uint8_t* buf) { val(k145fcc0), std::memcpy(buf, c.reqInit, 16); }
MSABI void s_1460790(uint8_t* buf, void* cache, float cap, uint32_t dir, void* e) {
  need(cache == c.w.cache);
  val(k1460790), put_bytes(buf, 16), val(cap), val(dir), val(entCode(e));
  std::memcpy(buf, c.reqBuf, 16);
}
MSABI bool s_request(void* hobj, void* e, uint32_t kind, uint32_t flags, void* loc, uint32_t extra) {
  need(hobj == c.w.hobj);
  val(kRequest), val(entCode(e)), val(kind), val(flags), val(key(loc)), val(extra);
  return c.req;
}
MSABI void s_1460d00(void* b, uint32_t v) { val(k1460d00), val(uint8_t(b == c.w.buttons)), val(v); }
MSABI uint32_t s_1460560(void* cache, void* e) { return need(cache == c.w.cache), val(k1460560), val(entCode(e)), c.req1460560; }
MSABI bool s_trans1(void* l, void* at, uint32_t mask, uint64_t z) { return need(at == c.w.local + 0x344), val(kTrans1), val(mask), val(z), c.trans1; }
MSABI bool s_trans2(void* l, void* at, uint32_t mask, uint64_t z) { return need(at == c.w.local + 0x344), val(kTrans2), val(mask), val(z), c.trans2; }
MSABI bool s_vf68(void* hobj, uint8_t dl, uint64_t r8, uint64_t r9, uint8_t s20, uint32_t s28, uint64_t s30, float s38, uint8_t s40, uint8_t s48, uint8_t s50, uint8_t s58, float s60,
                  uint8_t s68) {
  return val(kVf68), val(dl), val(r8), val(r9), val(s20), val(s28), val(s30), val(s38), val(s40), val(s48), val(s50), val(s58), val(s60), val(s68), c.vf68;
}

// ---- the port's environment
struct Port final : WygEnv {
  uint32_t HeroId(const uint8_t* self) override { return val(kHeroId), val(uint8_t(self == c.w.proc)), idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* e, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(e + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(cls);
  }
  uint32_t LocEntityAt(const uint8_t* self, size_t off) override { return val(kLocEntity), val(key(self, off)), handleFor(uint32_t(key(self, off)) + 0x55); }
  const uint8_t* HeroConfig(const uint8_t*) override { return val(kCfg), val(uint8_t(1)), c.w.cfg; }
  Vec3 ActorPosition(const uint8_t* self) override {
    val(kActorPos), val(key(self));
    Vec3 v;
    std::memcpy(&v, c.w.posSelf, 12);
    return v;
  }
  Vec3 EntityPosition(const uint8_t* e) override {
    val(kEntPos), val(entCode(e));
    Vec3 v;
    std::memcpy(&v, c.w.posEnt[entCode(e) & 3], 12);
    return v;
  }
  void* HandleObject(const uint8_t* h) override { return val(kResolve), val(ld<uint32_t>(h)), markerFor(ld<uint32_t>(h)); }
  void BaseInit(uint8_t*) override { val(kBaseInit); }
  void SetProcFlags(uint8_t*, uint32_t v) override { val(kSetProcFlags), val(v); }
  void BaseEnter(uint8_t*, const uint8_t* data) override { val(kBaseEnter), put_bytes(data, 0xb4); }
  void BaseSetup(uint8_t*, const uint8_t* e, uint32_t kind) override { val(kBaseSetup), val(entCode(e)), val(uint8_t(kind)); }
  void SelfVfA8(uint8_t*) override { val(kVfA8); }
  void SelfVfB0(uint8_t*) override { val(kVfB0); }
  void BaseExit(uint8_t*, uint64_t next, uint64_t r8) override { val(kBaseExit), val(next), val(r8); }
  void Call1160c30(const uint8_t* look) override { val(k1160c30), val(ptrCode(look)); }
  int32_t Call1160290(const uint8_t* look) override { return val(k1160290), val(ptrCode(look)), int(c.salt >> 20) % 7 - 1; }
  int32_t ShotVf328(const uint8_t* shot) override { return val(kShotVf), val(ptrCode(shot)), int(c.shotKind); }
  void Call1053810(const uint8_t* c228, uint32_t a, uint32_t b, uint32_t cc, uint8_t flag) override { val(k1053810), val(ptrCode(c228)), val(a), val(b), val(cc), val(flag); }
  uint8_t* AddMarker(const uint8_t* e, const uint8_t* desc) override {
    val(kAddMarker), val(entCode(e)), val(uint32_t(0xae3dbd0)), put_bytes(desc, kWygMarkerDescSize);
    return c.w.newMarker[c.newCount++ & 1];
  }
  void Call29ba570(const uint8_t* m) override { val(k29ba570), val(ptrCode(m)), val(uint32_t(0)); }
  void Call1033770(void* o) override { val(k1033770), val(ptrCode(o)); }
  void Call10537b0(const uint8_t* o) override { val(k10537b0), val(ptrCode(o)); }
  void* Call9d89b0(const uint8_t* actor) override { return val(k9d89b0), val(uint8_t(actor == c.w.actor)), c.hasObj ? c.w.obj[0] : nullptr; }
  void Call9d87f0(void* o) override { val(k9d87f0), val(ptrCode(o)); }
  void* Call10395c0(const uint8_t* bus) override { return val(k10395c0), val(ptrCode(bus)), c.hasObj ? c.w.obj[1] : nullptr; }
  void Call9c83b0(void* o) override { val(k9c83b0), val(ptrCode(o)); }
  void LocalBaseInit(GenericLocal&) override { val(kLBaseInit); }
  void LocalBaseEnter(GenericLocal&, const uint8_t* data) override { val(kLBaseEnter), put_bytes(data, 0xb4); }
  void LocalBaseExit(GenericLocal&, uint64_t next, uint64_t r8) override { val(kLBaseExit), val(next), val(r8); }
  void Pose50(const uint8_t* pose, uint32_t a, uint32_t b) override { val(kPose50), val(ptrCode(pose)), val(a), val(b), val(0.0f); }
  void Pose58(const uint8_t* pose, uint32_t a, uint32_t b) override { val(kPose58), val(ptrCode(pose)), val(a), val(b); }
  void Lock26e90(const uint8_t* lock, uint32_t v) override { val(kLock26e90), val(ptrCode(lock)), val(v); }
  bool IsA(uint64_t cls, uint32_t rva) override {
    val(kIsA), val(cls), val(rva);
    return rva == 0xb2418a0 ? c.isGeneric : rva == 0xb2405a0 ? c.isWhip : c.isa;
  }
  const uint8_t* Processor(GenericLocal&) override { return val(kProcessor), val(0), val(0), c.hasProc ? c.w.proc : nullptr; }
  uint64_t ObjClass(const uint8_t* proc) override { return val(kObjClass), val(ptrCode(proc)), 0x1000 + (c.salt & 0xff); }
  void Call12a78b0(const uint8_t* proc, uint8_t v) override { val(k12a78b0), val(ptrCode(proc)), val(v); }
  float TimeInPhase(GenericLocal&, uint32_t layer) override { return val(kPhaseTime), val(layer), c.tphase[c.tphase1++ & 1]; }
  float TimeInState(GenericLocal&) override { return val(kStateTime), c.tstate; }
  void Call113a470(GenericLocal&, float v) override { val(k113a470), val(ptrCode(c.w.hobj)), val(v); }
  void PlatformStep(GenericLocal& l, float dt) override { val(kPlatform), val(key(l.b)), val(dt); }
  void Call12a92d0(GenericLocal&) override { val(k12a92d0); }
  void Call12a8ec0(GenericLocal&, float v) override { val(k12a8ec0), val(v); }
  bool SelfVfD8(GenericLocal&) override { return val(kVfD8), c.d8; }
  bool Fc35d0(const uint8_t* cam, uint32_t v) override { return val(kFc35d0), val(ptrCode(cam)), val(v), c.fc35; }
  bool WamQuery(const uint8_t* wam, uint8_t* q, const uint8_t* e) override {
    val(kQInit), std::memcpy(q, c.qInit, 0x40);
    val(kQuery), val(uint8_t(wam == c.w.wam)), put_bytes(q, 0x40), val(uint32_t(8)), val(uint32_t(0xf)), val(entCode(e)), val(uint32_t(0xa90)), val(uint64_t(0));
    return c.qOk;
  }
  const uint8_t* QueryResult(uint8_t* q) override { return val(kQResult), put_bytes(q, 0x40), c.hasRes ? c.w.qres : nullptr; }
  bool WamTiming(const uint8_t* wam, uint8_t* t, uint32_t qid) override {
    val(kTiming), val(uint8_t(wam == c.w.wam)), put_bytes(t + 8, 0x20), val(qid);
    if (c.timingOk) std::memcpy(t + 0x2c, &c.timing[0], 4), std::memcpy(t + 0x30, &c.timing[1], 4);
    return c.timingOk;
  }
  bool Vf168(GenericLocal&, uint8_t* q) override { return val(kVf168), put_bytes(q, 0x40), c.vf168; }
  bool Call3471140(const uint8_t* e) override { return val(k3471140), val(entCode(e)), c.e3471; }
  uint32_t GraphTagValue() override { return val(kGraphTag), val(uint8_t(1)), val(uint32_t(0x4548da6)), c.graphTag; }
  bool Call12a6f60(const uint8_t*) override { return val(k12a6f60), val(uint32_t(0)), c.a6f60; }
  void ConsumeW(uint32_t hash, float w, uint32_t r9, uint8_t flag) override { val(kConsume), val(uint8_t(1)), val(hash), val(w), val(r9), val(flag); }
  void* Call10481a0() override { return val(k10481a0), val(uint8_t(1)), val(uint8_t(1)), val(uint8_t(1)), c.w.ents[c.salt & 3]; }
  void Call145fcc0(uint8_t* buf) override { val(k145fcc0), std::memcpy(buf, c.reqInit, 16); }
  void Call1460790(uint8_t* buf, float cap, uint32_t dir, const uint8_t* e) override {
    val(k1460790), put_bytes(buf, 16), val(cap), val(dir), val(entCode(e));
    std::memcpy(buf, c.reqBuf, 16);
  }
  bool Request268(GenericLocal&, const uint8_t* e, uint32_t kind, uint32_t flags, const uint8_t* loc, uint32_t extra) override {
    val(kRequest), val(entCode(e)), val(kind), val(flags), val(key(loc)), val(extra);
    return c.req;
  }
  void Call1460d00(uint32_t v) override { val(k1460d00), val(uint8_t(1)), val(v); }
  uint32_t Call1460560(const uint8_t* e) override { return val(k1460560), val(entCode(e)), c.req1460560; }
  bool Transition1(GenericLocal&, uint32_t mask) override { return val(kTrans1), val(mask), val(uint64_t(0)), c.trans1; }
  bool Transition2(GenericLocal&, uint32_t mask) override { return val(kTrans2), val(mask), val(uint64_t(0)), c.trans2; }
  bool Vf68(GenericLocal&) override {
    val(kVf68), val(uint8_t(1)), val(uint64_t(0)), val(uint64_t(0)), val(uint8_t(0)), val(uint32_t(0xffffffff)), val(uint64_t(0)), val(1.0f), val(uint8_t(0)), val(uint8_t(0)),
        val(uint8_t(0)), val(uint8_t(0)), val(0.0f), val(uint8_t(0));
    return c.vf68;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 8000000;
  ts::Checker k{"state_web_yank_generic_oracle"};
  Rng r(31337);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2},
      {0x11602a0, (const void*)&s_locEntity}, {0x10b7370, (const void*)&s_cfg}, {0x29ba760, (const void*)&s_actorPos}, {0x378800, (const void*)&s_entPos},
      {0x29bd7b0, (const void*)&s_resolve}, {0x12a4ef0, (const void*)&s_baseInit}, {0x119e120, (const void*)&s_setProcFlags}, {0x12a4f70, (const void*)&s_baseEnter},
      {0x12a7530, (const void*)&s_baseSetup}, {0x12a57c0, (const void*)&s_baseExit}, {0x1160c30, (const void*)&s_1160c30}, {0x1160290, (const void*)&s_1160290},
      {0x1053810, (const void*)&s_1053810}, {0x28a42c0, (const void*)&s_addMarker}, {0x29ba570, (const void*)&s_29ba570}, {0x1033770, (const void*)&s_1033770},
      {0x10537b0, (const void*)&s_10537b0}, {0x9d89b0, (const void*)&s_9d89b0}, {0x9d87f0, (const void*)&s_9d87f0}, {0x10395c0, (const void*)&s_10395c0},
      {0x9c83b0, (const void*)&s_9c83b0}, {0x12a79b0, (const void*)&s_lBaseInit}, {0x12a7a40, (const void*)&s_lBaseEnter}, {0x12a7f10, (const void*)&s_lBaseExit},
      {0xf26e90, (const void*)&s_lock26e90}, {0x29ba530, (const void*)&s_isA}, {0x36743a0, (const void*)&s_processor}, {0x12a78b0, (const void*)&s_12a78b0},
      {0x3673d20, (const void*)&s_phaseTime}, {0x3673d70, (const void*)&s_stateTime}, {0x113a470, (const void*)&s_113a470}, {0x12a9050, (const void*)&s_platform},
      {0x12a92d0, (const void*)&s_12a92d0}, {0x12a8ec0, (const void*)&s_12a8ec0}, {0xfc35d0, (const void*)&s_fc35d0}, {0xfc5590, (const void*)&s_fc5590},
      {0xfc7740, (const void*)&s_fc7740}, {0xfbe2c0, (const void*)&s_fbe2c0}, {0xfc9250, (const void*)&s_fc9250}, {0x3471140, (const void*)&s_3471140},
      {0x28f3ac0, (const void*)&s_graphTag}, {0x12a6f60, (const void*)&s_12a6f60}, {0x1056b90, (const void*)&s_consume}, {0x10481a0, (const void*)&s_10481a0},
      {0x145fcc0, (const void*)&s_145fcc0}, {0x1460790, (const void*)&s_1460790}, {0x1460d00, (const void*)&s_1460d00}, {0x1460560, (const void*)&s_1460560},
      {0x11a0420, (const void*)&s_trans1}, {0x119fb80, (const void*)&s_trans2},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  selfVt[0xd8 / 8] = (const void*)&s_vfD8;
  selfVt[0xa8 / 8] = (const void*)&s_vfA8, selfVt[0xb0 / 8] = (const void*)&s_vfB0;
  procVt[0xa8 / 8] = (const void*)&s_vfA8, procVt[0xb0 / 8] = (const void*)&s_vfB0, procVt[0x48 / 8] = (const void*)&s_objClass;
  poseVt[0x50 / 8] = (const void*)&s_pose50, poseVt[0x58 / 8] = (const void*)&s_pose58;
  hobjVt[0x168 / 8] = (const void*)&s_vf168, hobjVt[0x268 / 8] = (const void*)&s_request, hobjVt[0x68 / 8] = (const void*)&s_vf68;
  shotVt[0x328 / 8] = (const void*)&s_shotVf;
  WygGlobals g{};
  g.one = o.exe.ref<float>(0x52f5cb8), g.minusOne = o.exe.ref<float>(0x52f5cbc), g.markerLead = o.exe.ref<float>(0x544e838), g.lineWait = o.exe.ref<float>(0x52f9954);
  g.farDistance = o.exe.ref<float>(0x530cc5c), g.defaultTiming = o.exe.ref<float>(0x5451520), g.defaultSpan = o.exe.ref<float>(0x53678d0), g.half = o.exe.ref<float>(0x52f7df0);
  g.timeCap = o.exe.ref<float>(0x5308774);
  for (int q = 0; q < 16; q++) g.zeroVec[q] = o.exe.ref<uint8_t>(0x53281b0 + q);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x12b0940);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x12b09b0);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t, uint64_t)>(0x12b0ea0);
  auto o_linit = o.fn<MSABI void (*)(void*)>(0x12b22e0);
  auto o_lenter = o.fn<MSABI void (*)(void*, void*)>(0x12b2300);
  auto o_lexit = o.fn<MSABI void (*)(void*, uint64_t, uint64_t)>(0x12b23c0);
  auto o_check = o.fn<MSABI uint8_t (*)(void*)>(0x12b2490);
  auto o_batch = o.fn<MSABI void (*)(void*, int, float)>(0x12b2d70);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"init 0x12b0940", "OnEnter 0x12b09b0", "OnExit 0x12b0ea0", "Local init 0x12b22e0", "Local OnEnter 0x12b2300", "Local OnExit 0x12b23c0",
                                "CheckTransitions 0x12b2490", "batch 0x12b2d70"};
  constexpr int kFns = 8;
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    const int fn = i % kFns;
    uint8_t *p = w.proc, *l = w.local;
    g.noPerkDebug = r.chance(75) ? 1 : 0, g.pullDebug = r.chance(40) ? 1 : 0;
    o.exe.ref<uint8_t>(0x99e8081) = g.noPerkDebug, o.exe.ref<uint8_t>(0xb23f384) = g.pullDebug;
    for (int q = 0; q < 4; q++) c.hasEnt[q] = r.chance(80);
    c.hasMarker = r.chance(75), c.hasProc = r.chance(85), c.isGeneric = fn == 6 || r.chance(70), c.isWhip = r.chance(50), c.hasObj = r.chance(60), c.hasShot = r.chance(50);
    c.hasWamT = r.chance(60), c.d8 = fn != 6 || r.chance(85), c.fc35 = r.chance(60), c.qOk = r.chance(70), c.hasRes = r.chance(75), c.timingOk = r.chance(60);
    c.vf168 = r.chance(40), c.e3471 = r.chance(70), c.isa = r.chance(50), c.req = r.chance(50), c.trans1 = r.chance(40), c.trans2 = r.chance(40), c.vf68 = r.chance(50);
    c.a6f60 = r.chance(65);
    if (fn == 6) c.hasProc = true;
    c.salt = uint32_t(r.next()), c.newCount = 0, c.tphase0 = c.tphase1 = 0;
    c.shotKind = r.chance(50) ? 3 : uint32_t(r.next() % 5);
    c.graphTag = r.chance(30) ? 0x13eb3383u : r.chance(40) ? 0xeef2044bu : uint32_t(r.next());
    c.req1460560 = r.chance(40) ? 0x13 : r.chance(40) ? 0 : uint32_t(r.next() % 0x90);
    // times: equal pairs and values around the thresholds
    for (float& f : c.tphase) f = r.chance(20) ? 0.0f : rf(r);
    c.tstate = rf(r);
    for (float& f : c.timing) f = r.chance(25) ? 0.0f : rf(r);
    for (size_t q = 0; q < 0x40; q++) c.qInit[q] = uint8_t(r.next());
    for (size_t q = 0; q < 16; q++) c.reqInit[q] = uint8_t(r.next()), c.reqBuf[q] = uint8_t(r.next());
    if (r.chance(70)) put<uint32_t>(c.reqBuf + 4, r.chance(50) ? 0x13 : uint32_t(r.next() % 0x90));
    if (r.chance(70)) put<uint32_t>(c.reqBuf, r.chance(50) ? 4 : uint32_t(r.next() % 8));
    if (r.chance(50)) c.reqBuf[0xc] = 0;
    // pointers of the world
    put64(p, procVt), put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache), put64(l, selfVt), put64(l + 0x10, w.actor), put64(l + 0x110, w.hobj), put64(l + 0x128, w.cache);
    put64(w.hobj, hobjVt), put64(w.pose, poseVt), put64(w.shot, shotVt);
    put64(w.cache + 0x50, w.graph), put64(w.cache + 0x60, w.pose), put64(w.cache + 0x68, w.buttons), put64(w.cache + 0xf8, w.mover), put64(w.cache + 0x110, w.bus);
    put64(w.cache + 0x128, w.wamU), put64(w.cache + 0x178, w.cache + 0x1000), put64(w.cache + 0x1a8, w.lock), put64(w.cache + 0x1f8, w.look), put64(w.cache + 0x200, w.camObj);
    put64(w.cache + 0x208, w.wam), put64(w.cache + 0x228, r.chance(70) ? static_cast<void*>(w.c228) : nullptr);
    put64(l + 0x48, l + 0x48);
    for (int q = 0; q < 4; q++) put<uint16_t>(w.ents[q] + 0x88, r.chance(50) ? 0 : uint16_t(r.next() | 1));
    for (int q = 0; q < 2; q++) put<float>(w.marker[q] + 0x11c, r.chance(15) ? g.defaultTiming : rf(r)), w.marker[q][0x158] = uint8_t(r.next() | (r.chance(70) ? 1 : 0));
    // instance bytes
    p[0x31c] = r.chance(50) ? 0x5c : r.chance(50) ? 0x5d : uint8_t(r.next());
    if (r.chance(30)) p[0x31d] = 0x87;
    put<uint32_t>(p + 0x290, uint32_t(r.next() % 5));
    put<uint32_t>(l + 0x340, r.chance(75) ? 1u : uint32_t(r.next() % 4));
    put<uint32_t>(l + 0x3e8, r.chance(30) ? 1u : uint32_t(r.next() % 4));
    l[0x3ec] = r.chance(50) ? 0x5d : r.chance(50) ? 0x5c : uint8_t(r.next());
    l[0x3f1] = uint8_t(r.next());
    l[0x25] = uint8_t(r.next());
    put<uint32_t>(w.data + 0x64, r.chance(60) ? (r.chance(50) ? 0x28320e0eu : r.chance(50) ? 0x2500434u : r.chance(50) ? 0xa037459eu : 0xcebd9429u) : uint32_t(r.next()));
    w.data[0x88] = r.chance(60) ? 0x5c : r.chance(60) ? 0x5d : uint8_t(r.next());
    for (size_t q : {0x348u, 0x350u, 0x360u, 0x36cu}) put<float>(l + q, r.chance(10) ? c.tphase[0] : r.chance(10) ? 0.0f : rf(r));
    put<float>(l + 0x18, rf(r));
    for (int q = 0; q < 3; q++)
      for (int d = 0; d < 3; d++) put<float>(w.posEnt[q] + d * 4, r.chance(8) ? ld<float>(w.posSelf + d * 4) : r.chance(5) ? 0.0f : rf(r));
    for (int d = 0; d < 3; d++) put<float>(w.posSelf + d * 4, rf(r));
    if (r.chance(12)) {  // the hero exactly 7 m (the far distance) from the target along one axis, or on it
      const int axis = int(r.next() % 3);
      for (int d = 0; d < 3; d++) put<float>(w.posSelf + d * 4, ld<float>(w.posEnt[0] + d * 4) + (d == axis ? (r.chance(50) ? 7.0f : -7.0f) : 0.0f));
      for (int q = 1; q < 3; q++) std::memcpy(w.posEnt[q], w.posEnt[0], 12);
    }
    put<float>(w.mover + 0x6dc, r.chance(30) ? 0.0f : rf(r));
    for (size_t q : {0xcc0u, 0xcc4u}) put<int32_t>(w.cfg + q, r.chance(15) ? -1 : int32_t(r.next() % 6));
    for (size_t q : {0xcb8u, 0xcc8u, 0xcccu}) put<float>(w.cfg + q, r.chance(15) ? -1.0f : rf(r));
    put<int32_t>(w.wamT + 0x14c, int32_t(r.next() % 6));
    put<uint32_t>(w.qres + 0xd0, r.chance(60) ? 0x01000000u | uint32_t(r.next()) : uint32_t(r.next()) & 0xfeffffffu);
    // the list for the batch
    put64(w.lbuf[0], l), put64(w.lbuf[1], l);
    const uint64_t next = r.chance(30) ? 0 : uint64_t(r.next());
    const uint64_t r8v = r.next();
    const float dt = rf(r);
    start = w;
    uint8_t retOrig[3] = {};
    auto runOriginal = [&]() -> uint8_t {
      switch (fn) {
        case 0: return o_init(p), 0;
        case 1: return o_enter(p, w.data), 0;
        case 2: return o_exit(p, next, r8v), 0;
        case 3: return o_linit(l), 0;
        case 4: return o_lenter(l, w.data), 0;
        case 5: return o_lexit(l, next, r8v), 0;
        case 6: return o_check(l);
        default: return o_batch(w.lbuf, 1, dt), 0;
      }
    };
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run, c.newCount = 0, c.tphase0 = c.tphase1 = 0;
      poison(run ? 0xaa : 0x55);
      retOrig[run] = runOriginal();
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2, c.newCount = 0, c.tphase0 = c.tphase1 = 0;
    GenericLocal& gl = *reinterpret_cast<GenericLocal*>(l);
    uint8_t got = 0;
    GenericLocal* list[2] = {&gl, &gl};
    switch (fn) {
      case 0: WygInit(p, port); break;
      case 1: WygOnEnter(p, w.data, g, port); break;
      case 2: WygOnExit(p, next, r8v, port); break;
      case 3: WyglInit(gl, port); break;
      case 4: WyglOnEnter(gl, w.data, g, port); break;
      case 5: WyglOnExit(gl, next, r8v, port); break;
      case 6: got = WyglCheckTransitions(gl, g, port); break;
      default: WyglBatchA(list, 1, dt, g, port); break;
    }
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, names[fn], i);
    if (fn == 6) k.eq_u32(got, retOrig[0], names[fn], i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      if (std::getenv("TRACE")) {
        std::fprintf(stderr, "case %d fn %d sizes %zu %zu %zu\n", i, fn, c.log[0].size(), c.log[1].size(), c.log[2].size());
        size_t d0 = 0;
        while (d0 < c.log[0].size() && d0 < c.log[2].size() && c.log[0][d0] == c.log[2][d0]) d0++;
        std::fprintf(stderr, "first differing byte %zu: orig", d0);
        for (size_t q = d0 > 16 ? d0 - 16 : 0; q < d0 + 24 && q < c.log[0].size(); q++) std::fprintf(stderr, " %02x", c.log[0][q]);
        std::fprintf(stderr, "\nport:");
        for (size_t q = d0 > 16 ? d0 - 16 : 0; q < d0 + 24 && q < c.log[2].size(); q++) std::fprintf(stderr, " %02x", c.log[2][q]);
        std::fprintf(stderr, "\n");
        for (int rr : {0, 2}) {
          std::fprintf(stderr, "log %d:", rr);
          for (size_t q = 0; q + 4 <= c.log[rr].size() && q < 1500; q += 4) std::fprintf(stderr, " %08x", ld<uint32_t>(c.log[rr].data() + q));
          std::fprintf(stderr, "\n");
        }
        std::abort();
      }
      k.eq_u32(uint32_t(c.log[2].size()), uint32_t(c.log[0].size()), "call log size", i);
      k.eq_u32(uint32_t(c.log[1].size()), uint32_t(c.log[0].size()), "original deterministic: call log size", i);
    } else {
      std::vector<uint8_t> a0 = c.log[0], pl = c.log[2];
      for (size_t q = 0; q < a0.size(); q++) {
        const uint8_t m = uint8_t(~(c.log[0][q] ^ c.log[1][q]));
        a0[q] &= m, pl[q] &= m;
      }
      if (std::getenv("TRACE") && pl != a0) {
        std::fprintf(stderr, "case %d fn %d\n", i, fn);
        for (size_t q = 0; q + 4 <= a0.size(); q += 4)
          if (ld<uint32_t>(a0.data() + q) != ld<uint32_t>(pl.data() + q)) std::fprintf(stderr, "%03zx orig %08x port %08x\n", q, ld<uint32_t>(a0.data() + q), ld<uint32_t>(pl.data() + q));
        std::abort();
      }
      k.eq_bytes(pl, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
