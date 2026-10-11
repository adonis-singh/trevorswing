// Oracle test of HeroStateWebYankGeneric's instance virtuals and the yank base functions it shares (port/state/web_yank_generic_virtuals.cpp,
// msm2/state_web_yank_generic_virtuals.h): 0x12b0fb0, 0x12b10c0, 0x12b1160 (with the base's 0x12a5a10), 0x12b1780, 0x12b1700, 0x12b1730, 0x12b17c0, 0x12b1c90,
// 0x12b11a0, 0x12b1ce0 (with the base's 0x12a6910), 0x12b11f0, 0x12b1cc0, 0x12b1520, 0x12b1cb0, 0x12a5d60 and 0x12a6f60 from Spider-Man2.exe next to the port on
// random instance bytes, worlds and engine answers. Every engine call (and the ported base functions) is a logging stub; the object's own virtuals are stubs in
// its vtable; 0xfc5430, 0x3129560 and the vtable-less helpers run for real. The original runs twice with the stack poisoned 0x55 / 0xaa and only the bits both
// runs agree on are compared (world bytes, return values and call logs).
// Usage: state_web_yank_generic_virtuals_oracle <recordings> <test set> [cases]   (cases = 18 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_generic_virtuals.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t {
  kHeroId = 1, kEntity, kFind, kLocEntity, kCfg, kActorPos, kEntPos, kResolve, kSelf30, kSelfB8, kSelfC8, kSelf110, kSelf118, kSelf120, kSelf128, kBaseLook, kBaseB8, kBaseVf34,
  kBaseVf150, kBaseLines, kEntryMsg, kEntryLines, kGraphTag, kGraphReq, kGraphHandle, kClipLookup, kClipRange, kNearEnd, kStateSet, kEventBus, kLookUpdate, kHitInit,
  kHitPost, kSink, kPostTrans, kGroupSet, k1053990, kAttack, kAttack2, kAttackMove, kAttackCustom, kPostEea0, kPostF080, k145a610, kAddComp, kF18880, kListSend,
  kSwingCfg, kAb3060, kAb3010, kAb30b0, kLineDir, kScopeBegin, kScopeToken, kScopeEnd, kClipEvent, kMarkerVec,
};

struct World {
  alignas(16) uint8_t proc[0x340], cache[0x400], actor[0x100], ents[4][0x100], clip[2][0x420], ev[2][0x180], atk[0x80], mgr[0x100], marker[2][0x100], comp[0x100], line[0x100],
      cfg[0x1000], tr[0x100], swing[0xc00], look[0x40], bus[0x100], sink[0x40], graph[0x100], c228[0x40], hobj[4][0x100], msgEnt[0x20], posSelf[16], posEnt[4][16], objX[0x40];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0, evCount = 0;
  bool hasEnt[4], hasClip[2], hasComp, hasHobj[4], hasSwing, self30, nearEnd, hasTr, hasMarker;
  uint32_t salt, selfB8, baseB8, handleV, hashV;
  float rangeV, tickV;
  uint8_t msgInit[0x5c];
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
  return 0x30000;
}
uint32_t handleFor(uint32_t o) { return ((o * 2654435761u) ^ c.salt) & 0x7fffffffu; }
uint8_t* entityFor(uint32_t h) {
  const uint32_t k = h % 5;
  return k == 0 || !c.hasEnt[k - 1] ? nullptr : c.w.ents[k - 1];
}
uint8_t* clipFor(uint32_t h) { return h % 3 == 0 || !c.hasClip[h & 1] ? nullptr : c.w.clip[h & 1]; }
uint8_t* hobjFor(uint32_t h) { return h % 5 == 0 || !c.hasHobj[h & 3] ? nullptr : c.w.hobj[h & 3]; }
int entCode(const void* e) {
  for (int i = 0; i < 4; i++)
    if (e == c.w.ents[i]) return i;
  return e == nullptr ? 8 : 9;
}
int ptrCode(const void* p) {
  if (p == nullptr) return 0;
  if (p == c.w.proc) return 1;
  if (p == c.w.cache) return 2;
  if (p == c.w.actor) return 3;
  for (int i = 0; i < 4; i++)
    if (p == c.w.ents[i]) return 4 + i;
  for (int i = 0; i < 2; i++)
    if (p == c.w.ev[i]) return 8 + i;
  for (int i = 0; i < 2; i++)
    if (p == c.w.clip[i]) return 10 + i;
  for (int i = 0; i < 2; i++)
    if (p == c.w.marker[i]) return 12 + i;
  if (p == c.w.atk) return 14;
  if (p == c.w.mgr) return 15;
  if (p == c.w.comp) return 16;
  if (p == c.w.line) return 17;
  if (p == c.w.tr) return 18;
  if (p == c.w.swing) return 19;
  if (p == c.w.look) return 20;
  if (p == c.w.bus) return 21;
  if (p == c.w.sink) return 22;
  if (p == c.w.graph) return 23;
  if (p == c.w.c228) return 24;
  for (int i = 0; i < 4; i++)
    if (p == c.w.hobj[i]) return 25 + i;
  if (p == c.w.cfg) return 29;
  if (p == c.w.objX) return 30;
  return 99;
}
uint8_t* evFor() { return c.w.ev[c.evCount++ & 1]; }
const uint8_t* basisAddr() { return reinterpret_cast<const uint8_t*>(img() + 0xa019980); }

const void* procVt[0x80] = {};

// ---- the stubs (the original)
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return val(kHeroId), val(uint8_t(self == c.w.proc)), *out = idOf(c.w.actor), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
void* find(uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  return c.hasComp ? c.w.comp : nullptr;
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t* out) { return val(kLocEntity), val(key(loc)), *out = handleFor(uint32_t(key(loc)) + 0x55), out; }
MSABI void* s_cfg(void* h) { return val(kCfg), val(uint8_t(h == c.w.cache + 0x3f0)), c.w.cfg; }  // [cache+0x178] points at cache + 0x3f0
MSABI const float* s_actorPos(void* self) { return val(kActorPos), val(key(self)), reinterpret_cast<float*>(c.w.posSelf); }
MSABI const float* s_entPos(void* e) { return val(kEntPos), val(entCode(e)), reinterpret_cast<float*>(c.w.posEnt[entCode(e) & 3]); }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), hobjFor(*h); }
MSABI bool s_self30(void* p) { return need(p == c.w.proc), val(kSelf30), c.self30; }
MSABI uint32_t s_selfB8(void* p, uint8_t v) { return need(p == c.w.proc), val(kSelfB8), val(v), c.selfB8; }
MSABI void s_selfC8(void* p, void* clip) { need(p == c.w.proc), val(kSelfC8), val(ptrCode(clip)); }
MSABI void s_self110(void* p) { need(p == c.w.proc), val(kSelf110); }
MSABI void s_self118(void* p) { need(p == c.w.proc), val(kSelf118); }
MSABI void s_self120(void* p) { need(p == c.w.proc), val(kSelf120); }
MSABI void s_self128(void* p, void* clip) { need(p == c.w.proc), val(kSelf128), val(ptrCode(clip)); }
MSABI void s_baseLook(void* p) { need(p == c.w.proc), val(kBaseLook); }
MSABI uint32_t s_baseB8(void* p, uint8_t v) { return need(p == c.w.proc), val(kBaseB8), val(v), c.baseB8; }
MSABI void s_baseVf34(void* p) { need(p == c.w.proc), val(kBaseVf34); }
MSABI void s_baseVf150(void* p, uint32_t i, uint8_t a, uint8_t b) { need(p == c.w.proc), val(kBaseVf150), val(i), val(a), val(b); }
MSABI void s_baseLines(void* p) { need(p == c.w.proc), val(kBaseLines); }
MSABI void s_entryMsg(void* p) { need(p == c.w.proc), val(kEntryMsg); }
MSABI void s_entryLines(void* p) { need(p == c.w.proc), val(kEntryLines); }
MSABI void s_graphTag(void* g, uint32_t hash, uint32_t v) { val(kGraphTag), val(ptrCode(g)), val(hash), val(v); }
MSABI uint32_t* s_graphReq(void* g, uint32_t* out, uint32_t cls, uint32_t z, float rate, uint64_t z2) {
  val(kGraphReq), val(ptrCode(g)), val(cls), val(z), val(rate), val(z2);
  return *out = c.handleV, out;
}
MSABI uint32_t* s_graphHandle(void* g, uint32_t* out, uint32_t z) { return val(kGraphHandle), val(ptrCode(static_cast<uint8_t*>(g) - 0x70)), val(z), *out = c.handleV, out; }
MSABI void* s_clipLookup(void*, uint32_t h) { return val(kClipLookup), val(h), clipFor(h); }
MSABI float s_clipRange(void* actor, void* clip, uint32_t hash) { return val(kClipRange), val(ptrCode(actor)), val(ptrCode(clip)), val(hash), hash == 0x3bff28c9 ? c.tickV : c.rangeV; }
MSABI bool s_nearEnd(void* self, float t, uint32_t layer) { return need(self == c.w.proc), val(kNearEnd), val(t), val(layer), c.nearEnd; }
MSABI void s_stateSet(void* sv, uint8_t v) { val(kStateSet), val(key(sv)), val(v); }
MSABI void s_eventBus(void* bus) { val(kEventBus), val(ptrCode(bus)); }
MSABI void s_lookUpdate(void* look, float dt, void* locs) { val(kLookUpdate), val(ptrCode(look)), val(dt), val(key(locs)); }
MSABI void s_hitInit(uint8_t* msg) { val(kHitInit), std::memcpy(msg, c.msgInit, sizeof c.msgInit); }
MSABI void s_hitPost(void* sink, uint8_t* msg) { val(kHitPost), val(ptrCode(sink)), put_bytes(msg, 0x5c); }
MSABI void* s_sink(void* bus) { return val(kSink), val(ptrCode(bus)), c.w.sink; }
MSABI void s_postTrans(void* sink, uint32_t hash, uint8_t* st) {
  val(kPostTrans), val(ptrCode(sink)), val(hash), val(ld<uint32_t>(st)), val(ld<uint64_t>(st + 4)), val(st[0xc]);
  put_bytes(ld<const char*>(st + 0x10), std::strlen(ld<const char*>(st + 0x10)) + 1);
}
MSABI void s_groupSet(void* sink, uint32_t v) { val(kGroupSet), val(ptrCode(sink)), val(v); }
MSABI void s_1053990(void* o) { val(k1053990), val(ptrCode(o)); }
MSABI uint8_t* s_attack(uint32_t id, uint32_t kind, uint32_t hero, const float* dir, const float* pos, const float* neg) {
  val(kAttack), val(id), val(kind), val(hero), put_bytes(dir, 12), put_bytes(pos, 12), put_bytes(neg, 12);
  return c.w.atk;
}
MSABI uint8_t* s_attack2(uint32_t id, uint32_t kind, uint32_t hero) { return val(kAttack2), val(id), val(kind), val(hero), evFor(); }
MSABI void s_attackMove(void* a, uint32_t v) { val(kAttackMove), val(ptrCode(a)), val(v); }
MSABI void s_attackCustom(void* a, const uint8_t* o) {
  val(kAttackCustom), val(ptrCode(a)), val(uint8_t(ld<uint64_t>(o) == img() + 0x538d988)), val(ld<uint64_t>(o + 8)), val(ld<uint64_t>(o + 0x10)), val(ld<uint64_t>(o + 0x18)),
      val(ld<uint64_t>(o + 0x20)), val(ld<uint32_t>(o + 0x28));
}
MSABI uint8_t* s_post(void*, uint32_t key_, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j,
                      uint32_t which) {
  val(which), val(key_), val(hero), val(uint8_t(r9 != nullptr)), val(r9 ? *r9 : 0u), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return evFor();
}
MSABI uint8_t* s_postEea0(void* x, uint32_t k, uint32_t hr, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  return s_post(x, k, hr, r9, a, b, d, e, f, g, h, i, j, kPostEea0);
}
MSABI uint8_t* s_postF080(void* x, uint32_t k, uint32_t hr, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  return s_post(x, k, hr, r9, a, b, d, e, f, g, h, i, j, kPostF080);
}
MSABI void s_145a610(void* actor, uint32_t code, void* e) { val(k145a610), val(ptrCode(actor)), val(code), val(entCode(e)); }
MSABI void* s_addComp(void* e, const void* cls, void* data) {
  val(kAddComp), val(ptrCode(e)), val(uint32_t(uint64_t(cls) - img())), val(uint8_t(data == nullptr));
  return c.w.mgr;
}
MSABI void s_f18880(void* m, uint32_t id) { val(kF18880), val(ptrCode(m)), val(id); }
MSABI void s_listSend(void* actor, uint8_t* list) {
  val(kListSend), val(ptrCode(actor));
  put_bytes(list, sizeof(WgList::b));
}
MSABI void* s_swingCfg(void* obj) { return val(kSwingCfg), val(ptrCode(obj)), c.hasSwing ? c.w.swing : nullptr; }
MSABI void s_ab3060(void* m, uint32_t id, float v) { val(kAb3060), val(ptrCode(m)), val(id), val(v); }
MSABI void s_ab3010(void* m, uint32_t id, float v) { val(kAb3010), val(ptrCode(m)), val(id), val(v); }
MSABI void s_ab30b0(void* m, uint32_t id, uint8_t f) { val(kAb30b0), val(ptrCode(m)), val(id), val(f); }
MSABI void s_lineDir(void* line, const float* v) { val(kLineDir), val(ptrCode(line)), put_bytes(v, 12); }
MSABI void s_scopeBegin(void*) { val(kScopeBegin); }
MSABI uint64_t s_scopeToken() { return val(kScopeToken), 0x1234abcd00000000ull | c.salt; }
MSABI void s_scopeEnd(void*) { val(kScopeEnd); }
MSABI void s_clipEvent(void* clip, const uint8_t* axes, void* tr, float range, uint32_t hash, uint64_t token) {
  val(kClipEvent), val(ptrCode(clip)), put_bytes(axes, 64), val(ptrCode(tr)), val(range), val(hash), val(token);
}
MSABI void s_markerVec(void* m, const float* v) { val(kMarkerVec), val(ptrCode(m)), put_bytes(v, 12); }

// ---- the port's environment
struct Port final : WgvEnv {
  WgvGlobals g{};
  uint32_t HeroId(const uint8_t* self) override { return val(kHeroId), val(uint8_t(self == c.w.proc)), idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* e, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(e + 0x88) > 0 ? 1 : 2)), val(cls);
    return c.hasComp ? c.w.comp : nullptr;
  }
  uint32_t LocEntityAt(const uint8_t* self, size_t off) override { return val(kLocEntity), val(key(self, off)), handleFor(uint32_t(key(self, off)) + 0x55); }
  const uint8_t* HeroConfig(const uint8_t* cache) override { return val(kCfg), val(uint8_t(cache == c.w.cache)), c.w.cfg; }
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
  const uint8_t* ActorMatrix(const uint8_t*) override { return ld<const uint8_t*>(c.w.actor); }
  const uint8_t* ActorBasis(const uint8_t*) override { return ld<const uint8_t*>(c.w.actor) ? ld<const uint8_t*>(c.w.actor) : basisAddr(); }
  void* HandleObject(const uint8_t* h) override { return val(kResolve), val(ld<uint32_t>(h)), hobjFor(ld<uint32_t>(h)); }
  bool SelfVf30(uint8_t*) override { return val(kSelf30), c.self30; }
  uint32_t SelfVfB8(uint8_t*, uint8_t v) override { return val(kSelfB8), val(v), c.selfB8; }
  void SelfVfC8(uint8_t*, const uint8_t* clip) override { val(kSelfC8), val(ptrCode(clip)); }
  void SelfVf110(uint8_t*) override { val(kSelf110); }
  void SelfVf118(uint8_t*) override { val(kSelf118); }
  void SelfVf120(uint8_t*) override { val(kSelf120); }
  void SelfVf128(uint8_t*, const uint8_t* clip) override { val(kSelf128), val(ptrCode(clip)); }
  void BaseLook(uint8_t*) override { val(kBaseLook); }
  uint32_t BaseVfB8(uint8_t*, uint8_t v) override { return val(kBaseB8), val(v), c.baseB8; }
  void BaseVf34(uint8_t*) override { val(kBaseVf34); }
  void BaseVf35(uint8_t* p) override { WebYankBaseVf35(p, g, *this); }
  void BaseVf150(uint8_t*, uint32_t i, uint8_t a, uint8_t b) override { val(kBaseVf150), val(i), val(a), val(b); }
  void BaseLines(uint8_t*) override { val(kBaseLines); }
  void EntryMessage(uint8_t*) override { val(kEntryMsg); }
  void EntryLines(uint8_t*) override { val(kEntryLines); }
  void GraphTag(const uint8_t* gr, uint32_t hash, uint32_t v) override { val(kGraphTag), val(ptrCode(gr)), val(hash), val(v); }
  uint32_t GraphRequest(const uint8_t* gr, uint32_t cls, float rate) override {
    val(kGraphReq), val(ptrCode(gr)), val(cls), val(uint32_t(0)), val(rate), val(uint64_t(0));
    return c.handleV;
  }
  uint32_t GraphHandle(const uint8_t* gr) override { return val(kGraphHandle), val(ptrCode(gr)), val(uint32_t(0)), c.handleV; }
  const uint8_t* ClipLookup(uint32_t h) override { return val(kClipLookup), val(h), clipFor(h); }
  float ClipRange(const uint8_t* actor, const uint8_t* clip, uint32_t hash) override {
    val(kClipRange), val(ptrCode(actor)), val(ptrCode(clip)), val(hash);
    return hash == 0x3bff28c9 ? c.tickV : c.rangeV;
  }
  bool AnimNearEnd(uint8_t*, float t, uint32_t layer) override { return val(kNearEnd), val(t), val(layer), c.nearEnd; }
  void StateSet(uint8_t* sv, uint8_t v) override { val(kStateSet), val(key(sv)), val(v); }
  void EventBus(const uint8_t* bus) override { val(kEventBus), val(ptrCode(bus)); }
  void LookUpdate(const uint8_t* look, uint8_t* locs, float dt) override { val(kLookUpdate), val(ptrCode(look)), val(dt), val(key(locs)); }
  void HitPauseInit(uint8_t* msg) override { val(kHitInit), std::memcpy(msg, c.msgInit, sizeof c.msgInit); }
  void HitPausePost(void* sink, const uint8_t* msg) override { val(kHitPost), val(ptrCode(sink)), put_bytes(msg, 0x5c); }
  void* Sink(const uint8_t* bus) override { return val(kSink), val(ptrCode(bus)), c.w.sink; }
  void PostTransition(void* sink, uint32_t hash, uint32_t hero, const char* name) override {
    val(kPostTrans), val(ptrCode(sink)), val(hash), val(hero), val(uint64_t(4)), val(uint8_t(0));
    put_bytes(name, std::strlen(name) + 1);
  }
  void GroupSet(void* sink, uint32_t v) override { val(kGroupSet), val(ptrCode(sink)), val(v); }
  void Call1053990(const uint8_t* o) override { val(k1053990), val(ptrCode(o)); }
  uint8_t* AttackBegin(uint32_t id, uint32_t kind, uint32_t hero, const Vec3& dir, const Vec3& pos, const Vec3& neg) override {
    val(kAttack), val(id), val(kind), val(hero), put_bytes(&dir, 12), put_bytes(&pos, 12), put_bytes(&neg, 12);
    return c.w.atk;
  }
  uint8_t* AttackBegin2(uint32_t id, uint32_t kind, uint32_t hero) override { return val(kAttack2), val(id), val(kind), val(hero), evFor(); }
  void AttackSetMove(uint8_t* a, uint32_t v) override { val(kAttackMove), val(ptrCode(a)), val(v); }
  void AttackCustom(uint8_t* a, uint64_t w1, uint64_t w2, uint64_t w3, uint64_t w4, uint32_t w5) override {
    val(kAttackCustom), val(ptrCode(a)), val(uint8_t(1)), val(w1), val(w2), val(w3), val(w4), val(w5);
  }
  uint8_t* post(const AtPost& a, uint32_t which) {
    val(which), val(a.key), val(a.hero), val(uint8_t(a.hasR9)), val(a.hasR9 ? a.r9Value : 0u), val(a.a), val(a.b), val(a.d), val(a.e), val(a.f), val(a.g), val(a.h), val(a.i), val(a.j);
    return evFor();
  }
  uint8_t* PostEventEea0(const AtPost& a) override { return post(a, kPostEea0); }
  uint8_t* PostEventF080(const AtPost& a) override { return post(a, kPostF080); }
  void Call145a610(const uint8_t* actor, uint32_t code, const uint8_t* e) override { val(k145a610), val(ptrCode(actor)), val(code), val(entCode(e)); }
  uint8_t* AddComponent(const uint8_t* e, uint32_t cls) override { return val(kAddComp), val(ptrCode(e)), val(cls), val(uint8_t(1)), c.w.mgr; }
  void Call_f18880(uint8_t* m, uint32_t id) override { val(kF18880), val(ptrCode(m)), val(id); }
  void ListSend(const uint8_t* actor, const WgList& l) override {
    val(kListSend), val(ptrCode(actor)), put_bytes(l.b, sizeof l.b);
  }
  const uint8_t* SwingConfig(const uint8_t* obj) override { return val(kSwingCfg), val(ptrCode(obj)), c.hasSwing ? c.w.swing : nullptr; }
  void Call_ab3060(const uint8_t* m, uint32_t id, float v) override { val(kAb3060), val(ptrCode(m)), val(id), val(v); }
  void Call_ab3010(const uint8_t* m, uint32_t id, float v) override { val(kAb3010), val(ptrCode(m)), val(id), val(v); }
  void Call_ab30b0(const uint8_t* m, uint32_t id, uint8_t f) override { val(kAb30b0), val(ptrCode(m)), val(id), val(f); }
  void LineSetDir(const uint8_t* line, const Vec3& v) override { val(kLineDir), val(ptrCode(line)), put_bytes(&v, 12); }
  void ScopeBegin() override { val(kScopeBegin); }
  uint64_t ScopeToken() override { return val(kScopeToken), 0x1234abcd00000000ull | c.salt; }
  void ScopeEnd() override { val(kScopeEnd); }
  void ClipEventCall(const uint8_t* clip, const uint8_t* axes, const uint8_t* tr, float range, uint32_t hash, uint64_t token) override {
    val(kClipEvent), val(ptrCode(clip)), put_bytes(axes, 64), val(ptrCode(tr)), val(range), val(hash), val(token);
  }
  void MarkerSetVec(const uint8_t* m, const Vec3& v) override { val(kMarkerVec), val(ptrCode(m)), put_bytes(&v, 12); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 18000000;
  ts::Checker k{"state_web_yank_generic_virtuals_oracle"};
  Rng r(777);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2},
      {0x11602a0, (const void*)&s_locEntity}, {0x10b7370, (const void*)&s_cfg}, {0x29ba760, (const void*)&s_actorPos}, {0x378800, (const void*)&s_entPos},
      {0x29bd7b0, (const void*)&s_resolve}, {0x12a5990, (const void*)&s_baseLook}, {0x12a5a50, (const void*)&s_baseB8}, {0x12a6780, (const void*)&s_baseVf34},
      {0x12a6d20, (const void*)&s_baseVf150}, {0x12a7180, (const void*)&s_baseLines}, {0x12a76f0, (const void*)&s_entryMsg}, {0x12a6fe0, (const void*)&s_entryLines},
      {0x28ce990, (const void*)&s_graphTag}, {0x28c7080, (const void*)&s_graphReq}, {0x28d2480, (const void*)&s_graphHandle}, {0x28b6720, (const void*)&s_clipLookup},
      {0x3257000, (const void*)&s_clipRange}, {0x3673e50, (const void*)&s_nearEnd}, {0x3676910, (const void*)&s_stateSet}, {0x103a110, (const void*)&s_eventBus},
      {0x1161800, (const void*)&s_lookUpdate}, {0x9d7660, (const void*)&s_hitInit}, {0x9d9390, (const void*)&s_hitPost}, {0x10395c0, (const void*)&s_sink},
      {0x9cc870, (const void*)&s_postTrans}, {0x9ce460, (const void*)&s_groupSet}, {0x1053990, (const void*)&s_1053990}, {0xbe0e90, (const void*)&s_attack},
      {0xbe0df0, (const void*)&s_attack2}, {0xbe0110, (const void*)&s_attackMove}, {0x3425ec0, (const void*)&s_attackCustom}, {0x2a3eea0, (const void*)&s_postEea0},
      {0x2a3f080, (const void*)&s_postF080}, {0x145a610, (const void*)&s_145a610}, {0x28a42c0, (const void*)&s_addComp}, {0xf18880, (const void*)&s_f18880},
      {0x3b5da0, (const void*)&s_listSend}, {0x107dd00, (const void*)&s_swingCfg}, {0xab3060, (const void*)&s_ab3060}, {0xab3010, (const void*)&s_ab3010},
      {0xab30b0, (const void*)&s_ab30b0}, {0x10337c0, (const void*)&s_lineDir}, {0x2af35f0, (const void*)&s_scopeBegin}, {0x2af4760, (const void*)&s_scopeToken},
      {0x2af3660, (const void*)&s_scopeEnd}, {0x28da620, (const void*)&s_clipEvent}, {0x8a4470, (const void*)&s_markerVec},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  procVt[0x30 / 8] = (const void*)&s_self30, procVt[0xb8 / 8] = (const void*)&s_selfB8, procVt[0xc8 / 8] = (const void*)&s_selfC8, procVt[0x110 / 8] = (const void*)&s_self110;
  procVt[0x118 / 8] = (const void*)&s_self118, procVt[0x120 / 8] = (const void*)&s_self120, procVt[0x128 / 8] = (const void*)&s_self128;
  static Port port;
  WgvGlobals& g = port.g;
  g.one = o.exe.ref<float>(0x52f5cb8), g.minusOne = o.exe.ref<float>(0x52f5cbc), g.lineWait = o.exe.ref<float>(0x52f9954), g.negDegToRad = o.exe.ref<float>(0x531efc4);
  g.degToRad = o.exe.ref<float>(0x52f850c), g.quarter = o.exe.ref<float>(0x52f8510), g.halfPi = o.exe.ref<float>(0x52f8518), g.negHalfPi = o.exe.ref<float>(0x52f8520);
  g.pointThree = o.exe.ref<float>(0x52f7dec), g.half = o.exe.ref<float>(0x52f7df0);
  for (int q = 0; q < 32; q++) g.axes[q] = o.exe.ref<uint8_t>(0x52f7e20 + q), g.axes[32 + q] = o.exe.ref<uint8_t>(0x52f7e40 + q);
  auto o_vf20 = o.fn<MSABI void (*)(void*, void*)>(0x12b0fb0);
  auto o_vf21 = o.fn<MSABI void (*)(void*)>(0x12b10c0);
  auto o_vf22 = o.fn<MSABI void (*)(void*)>(0x12b1160);
  auto o_b22 = o.fn<MSABI void (*)(void*)>(0x12a5a10);
  auto o_vfB8 = o.fn<MSABI uint32_t (*)(void*, uint8_t)>(0x12b1780);
  auto o_vfE0 = o.fn<MSABI uint8_t (*)(void*, void*)>(0x12b1700);
  auto o_vfE8 = o.fn<MSABI void (*)(void*)>(0x12b1730);
  auto o_vfF8 = o.fn<MSABI uint8_t (*)(void*, uint32_t)>(0x12b17c0);
  auto o_vf100 = o.fn<MSABI void (*)(void*, uint8_t)>(0x12b1c90);
  auto o_vf110 = o.fn<MSABI void (*)(void*)>(0x12b11a0);
  auto o_vf118 = o.fn<MSABI void (*)(void*)>(0x12b1ce0);
  auto o_vf128 = o.fn<MSABI void (*)(void*, void*)>(0x12b11f0);
  auto o_vf150 = o.fn<MSABI void (*)(void*, uint32_t, uint8_t, uint8_t)>(0x12b1cc0);
  auto o_vf158 = o.fn<MSABI void (*)(void*, void*)>(0x12b1520);
  auto o_vf160 = o.fn<MSABI uint8_t (*)(void*)>(0x12b1cb0);
  auto o_vfD0 = o.fn<MSABI void (*)(void*, float)>(0x12a5d60);
  auto o_b35 = o.fn<MSABI void (*)(void*)>(0x12a6910);
  auto o_lines = o.fn<MSABI uint8_t (*)(void*, uint32_t)>(0x12a6f60);
  static World start, want[2];
  static const char* names[] = {"vf20 0x12b0fb0", "vf21 0x12b10c0", "vf22 0x12b1160", "base vf22 0x12a5a10", "vf23 0x12b1780", "vf28 0x12b1700", "vf29 0x12b1730", "vf31 0x12b17c0",
                                "vf32 0x12b1c90", "vf34 0x12b11a0", "vf35 0x12b1ce0", "vf37 0x12b11f0", "vf42 0x12b1cc0", "vf43 0x12b1520", "vf44 0x12b1cb0", "base vf26 0x12a5d60",
                                "base vf35 0x12a6910", "lines 0x12a6f60"};
  constexpr int kFns = 18;
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    const int fn = i % kFns;
    uint8_t* p = w.proc;
    g.noPerkDebug = r.chance(60) ? 1 : 0;
    o.exe.ref<uint8_t>(0x99e8081) = g.noPerkDebug;
    for (int q = 0; q < 4; q++) c.hasEnt[q] = r.chance(80), c.hasHobj[q] = r.chance(70);
    for (int q = 0; q < 2; q++) c.hasClip[q] = r.chance(75);
    c.hasComp = r.chance(70), c.hasSwing = r.chance(70), c.self30 = r.chance(60), c.nearEnd = r.chance(50), c.hasMarker = r.chance(75);
    c.salt = uint32_t(r.next()), c.evCount = 0;
    c.selfB8 = uint32_t(r.next()), c.baseB8 = uint32_t(r.next()), c.handleV = uint32_t(r.next());
    c.rangeV = r.chance(25) ? -rf(r) : rf(r), c.tickV = rf(r);
    for (size_t q = 0; q < sizeof c.msgInit; q++) c.msgInit[q] = uint8_t(r.next());
    // pointers of the world
    put64(p, procVt), put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache);
    put64(w.cache + 0x50, w.graph), put64(w.cache + 0x80, w.objX), put64(w.cache + 0x110, w.bus), put64(w.cache + 0x178, w.cache + 0x3f0), put64(w.cache + 0x1f8, w.look);
    put64(w.cache + 0x228, w.c228), put64(w.cache + 0x2e8, w.mgr), put64(w.cache + 0x308, r.chance(50) ? static_cast<void*>(w.mgr) : nullptr);
    put64(w.actor, r.chance(70) ? static_cast<void*>(w.tr) : nullptr);
    if (r.chance(15)) w.tr[0x5f] = 0;
    for (int q = 0; q < 4; q++) put<uint16_t>(w.ents[q] + 0x88, r.chance(50) ? 0 : uint16_t(r.next() | 1));
    // instance bytes
    put<uint32_t>(p + 0x290, uint32_t(r.next() % 5));
    for (int q = 0; q < 5; q++) {
      const uint64_t t = r.next() % 10;
      p[0x31c + q] = t < 3 ? 0x5d : t < 5 ? 0x5c : t < 7 ? 0x87 : t == 7 ? 0xd : t == 8 ? 0x11 : uint8_t(r.next());
    }
    if (r.chance(60)) put<uint32_t>(p + 0x328, uint32_t(r.next() % 4));
    if (r.chance(25)) put<uint32_t>(p + 0x2f0, 1);
    if (r.chance(40)) put<uint32_t>(p + 0x2e8, 0x1d2e1462u);
    if (r.chance(40)) put<uint32_t>(p + 0x300, 0), put<uint32_t>(p + 0x304, 0);
    for (size_t q : {0x2a4u, 0x2a8u, 0x2b0u, 0x2b4u}) put<float>(p + q, rf(r));
    for (size_t q : {0xbf4u, 0xbfcu, 0xc54u, 0xc5cu, 0xc6cu, 0xc74u, 0xcbcu}) put<float>(w.cfg + q, rf(r));
    for (int q = 0; q < 2; q++) put<float>(w.clip[q] + 0x400, rf(r));
    put<float>(w.tr + 0x78, r.chance(60) ? 1.0f : rf(r));
    for (size_t q : {0x20u, 0x28u}) put<float>(w.tr + q, rf(r));
    for (size_t q : {0xb70u, 0xb74u}) put<float>(w.swing + q, rf(r));
    w.comp[0xd8] = r.chance(60) ? 2 : uint8_t(r.next());
    for (int q = 0; q < 4; q++) put<uint32_t>(w.hobj[q] + 0xb8, r.chance(65) ? 1u : uint32_t(r.next() % 3));
    for (int q = 0; q < 3; q++)
      for (int d = 0; d < 3; d++) put<float>(w.posEnt[q] + d * 4, r.chance(8) ? ld<float>(w.posSelf + d * 4) : r.chance(5) ? 0.0f : rf(r));
    for (int d = 0; d < 3; d++) put<float>(w.posSelf + d * 4, rf(r));
    for (int d = 0; d < 3; d++)
      if (r.chance(10)) put<float>(w.posEnt[0] + d * 4, ld<float>(w.posSelf + d * 4));
    // the message of vf20: the id of one of the locations (60 %)
    {
      const uint32_t id = r.chance(60) ? handleFor(uint32_t(0x100 + (r.next() % 5) * 0x50 + 0x55)) : uint32_t(r.next()) & 0x7fffffffu;
      put<uint16_t>(w.msgEnt + 8, uint16_t((ld<uint16_t>(w.msgEnt + 8) & 0xf800) | (id >> 20)));
      put<uint32_t>(w.msgEnt + 0xc, (ld<uint32_t>(w.msgEnt + 0xc) & 0xfff00000u) | (id & 0xfffff));
    }
    const uint32_t li = uint32_t(r.next() % 5);
    const uint8_t aa = uint8_t(r.next() % 3), bb = r.chance(50) ? 2 : uint8_t(r.next() % 4);
    const float dt = rf(r);
    uint8_t flag = uint8_t(r.next() & 1);
    start = w;
    uint32_t retOrig[3] = {};
    auto runOriginal = [&]() -> uint32_t {
      switch (fn) {
        case 0: return o_vf20(p, c.hasMarker ? w.msgEnt : nullptr), 0;
        case 1: return o_vf21(p), 0;
        case 2: return o_vf22(p), 0;
        case 3: return o_b22(p), 0;
        case 4: return o_vfB8(p, flag);
        case 5: return o_vfE0(p, w.objX);
        case 6: return o_vfE8(p), 0;
        case 7: return o_vfF8(p, li);
        case 8: return o_vf100(p, flag), 0;
        case 9: return o_vf110(p), 0;
        case 10: return o_vf118(p), 0;
        case 11: return o_vf128(p, c.hasClip[0] ? w.clip[0] : nullptr), 0;
        case 12: return o_vf150(p, li, aa, bb), 0;
        case 13: return o_vf158(p, c.hasClip[1] ? w.line : nullptr), 0;
        case 14: return o_vf160(p);
        case 15: return o_vfD0(p, dt), 0;
        case 16: return o_b35(p), 0;
        default: return o_lines(p, li);
      }
    };
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run, c.evCount = 0;
      poison(run ? 0xaa : 0x55);
      retOrig[run] = runOriginal();
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2, c.evCount = 0;
    uint32_t got = 0;
    poison(0x33);  // the port's uninitialised locals are not the previous case's leftovers
    switch (fn) {
      case 0: WgVf20(p, c.hasMarker ? w.msgEnt : nullptr, port); break;
      case 1: WgVf21(p, port); break;
      case 2: WgVf22(p, g, port); break;
      case 3: WebYankBaseVf22(p, port); break;
      case 4: got = WgVfB8(p, flag, port); break;
      case 5: got = WgVfE0(p, w.objX, g); break;
      case 6: WgVfE8(p, g, port); break;
      case 7: got = WgVfF8(p, li, g, port); break;
      case 8: WgVf100(p, flag); break;
      case 9: WgVf110(p, port); break;
      case 10: WgVf118(p, g, port); break;
      case 11: WgVf128(p, c.hasClip[0] ? w.clip[0] : nullptr, g, port); break;
      case 12: WgVf150(p, li, aa, bb, port); break;
      case 13: WgVf158(p, c.hasClip[1] ? w.line : nullptr, g, port); break;
      case 14: got = WgVf160(p); break;
      case 15: WebYankBaseVfD0(p, dt, g, port); break;
      case 16: WebYankBaseVf35(p, g, port); break;
      default: got = WebYankLinesReached(p, li, port); break;
    }
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, names[fn], i);
    if (fn == 4) k.eq_u32(got, retOrig[0], names[fn], i);
    if (fn == 5 || fn == 7 || fn == 14 || fn == 17) k.eq_u32(got & 0xff, retOrig[0] & 0xff, names[fn], i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      if (std::getenv("TRACE")) {
        std::fprintf(stderr, "case %d fn %d sizes %zu %zu %zu\n", i, fn, c.log[0].size(), c.log[1].size(), c.log[2].size());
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
        for (int rr : {0, 2}) {
          std::fprintf(stderr, "log %d:", rr);
          for (size_t q = 0; q + 4 <= c.log[rr].size() && q < 400; q += 4) std::fprintf(stderr, " %08x", ld<uint32_t>(c.log[rr].data() + q));
          std::fprintf(stderr, "\n");
        }
        std::abort();
      }
      k.eq_bytes(pl, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
