// Oracle test of the Web Whip's instance virtuals (port/state/web_yank_virtuals.cpp, msm2/state_web_yank_virtuals.h): 0x12a5a50, 0x12a5c10, 0x12a5c90, 0x1298fa0,
// 0x12a6c00, 0x12a6d20, 0x1299360, 0x1299f50 and 0x129a2d0 from Spider-Man2.exe next to the port on random instance bytes, worlds and engine answers. Every engine
// call is a logging stub; the functions that call each other run for real in the original. The original runs twice with the stack poisoned 0x55 / 0xaa and only the
// bits both runs agree on are compared (world bytes, return values and call logs).
// Usage: state_web_yank_virtuals_oracle <recordings> <test set> [cases]   (cases = 9 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_virtuals.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t {
  kHeroId = 1, kEntity, kFind, kLocEntity, kActorPos, kEntPos, kCfg, kLocQuery, kLocHandle, kLocPos, kClipTimes, k11609d0, kRange, kValue, kClipHandle, kClipLookup, k28cc150,
  kAngle, kBaseVf148, k1032fc0, kSwingCfg, kAb3060, kAb3010, kAb30b0, kMiReady, kMiSetF, kMiStart, k323de00, kAddComp, k29ba570, kBe0e90, kBe0df0, kEvCtor, kEvInit, kEvPost, kEvEnd, kPost, kResolve, k1034720,
};

struct World {
  alignas(16) uint8_t proc[0x3a0], cache[0x330], actor[0x100], actorTrans[0x40], graph[0x100], ents[4][0x100], mi[0x40], c1d[0x40], hit[0x40], weaponComp[0x80], newComp[2][0x100],
      cfg[0xe00], clip[3][0x40], postMsg[0x200], ev[0x200], line[2][0x100], posSelf[16], posEnt[4][16], locPos[16], varTgt[8], varSecond[8], lbuf[0x20];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0, newCount = 0;
  uint8_t evPort[0x200];
  bool hasEnt[4], hasMi, hasC1d, hasHit, hasWeapon, miReady, hasClip[3], hasLine, miReady2, hasSwing;
  uint32_t salt;
  int miCalls = 0, locMode = 0;
  float angle, times[2], v11609d0[2], rangeV[4], valueV;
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
int off(const void* p) { return int(reinterpret_cast<const uint8_t*>(p) - c.w.proc); }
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
uint8_t clipCode(const void* clip) {
  for (int i = 0; i < 3; i++)
    if (clip == c.w.clip[i]) return uint8_t(i);
  return clip == nullptr ? 8 : 9;
}
uint8_t compCode(const void* p) { return p == c.w.mi ? 1 : p == c.w.c1d ? 2 : p == c.w.hit ? 3 : p == c.w.weaponComp ? 4 : p == c.w.newComp[0] ? 5 : p == c.w.newComp[1] ? 6 : p ? 9 : 0; }
uint8_t* compFor(uint32_t cls) {
  switch (cls) {
    case 0xae90a30: return c.hasMi ? c.w.mi : nullptr;
    case 0xc1dfe30: return c.hasC1d ? c.w.c1d : nullptr;
    case 0xadf08f0: return c.hasHit ? c.w.hit : nullptr;
    case 0xad92610: return c.hasWeapon ? c.w.weaponComp : nullptr;
  }
  need(false);
  return nullptr;
}
// locMode 1: both line locations hold the target; 2: the first one does (the second normal answers)
uint8_t locQuery(int locOff, uint32_t idx) {
  if (c.locMode == 1 || (c.locMode == 2 && idx == 0)) return 1;
  return uint8_t(((uint32_t(locOff) * 40503u + idx * 7919u) ^ c.salt) >> 5) & 3;
}
uint32_t locHandle(int locOff, uint32_t idx) {
  if (c.locMode == 1 || (c.locMode == 2 && idx == 0)) return ld<uint32_t>(c.w.proc + 0x308);
  return handleFor(uint32_t(locOff) * 3 + idx + 11);
}

// ---- the stubs (the original)
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return val(kHeroId), *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
void* find(uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  return compFor(r);
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t* out) { return val(kLocEntity), val(off(loc)), *out = handleFor(uint32_t(off(loc)) + 0x55), out; }
MSABI const float* s_actorPos(void* self) { return need(self == c.w.proc), val(kActorPos), reinterpret_cast<float*>(c.w.posSelf); }
MSABI const float* s_entPos(void* e) { return val(kEntPos), val(entCode(e)), reinterpret_cast<float*>(c.w.posEnt[entCode(e) & 3]); }
MSABI void* s_cfg(void* h) { return val(kCfg), val(uint8_t(h == c.w.cache + 0x1000)), c.w.cfg; }
MSABI uint8_t s_locQuery(void* loc, uint32_t idx) { return val(kLocQuery), val(off(loc)), val(uint8_t(idx)), locQuery(off(loc), idx & 0xff); }
MSABI uint32_t* s_locHandle(void* loc, uint32_t* out, uint32_t idx) { return val(kLocHandle), val(off(loc)), val(uint8_t(idx)), *out = locHandle(off(loc), idx & 0xff), out; }
MSABI void s_locPos(void* actor, void* loc, float* v) {
  need(actor == c.w.actor);
  val(kLocPos), val(off(loc)), put_bytes(v, 12);
  std::memcpy(v, c.w.locPos, 12);
}
MSABI void s_clipTimes(void* actor, void* clip, float* a, float* b) {
  need(actor == c.w.actor && a == reinterpret_cast<float*>(c.w.proc + 0x294) && b == reinterpret_cast<float*>(c.w.proc + 0x29c));
  val(kClipTimes), val(clipCode(clip)), *a = c.times[0], *b = c.times[1];
}
MSABI void s_11609d0(void* actor, void* clip, float* a, float* b) {
  need(actor == c.w.actor);
  val(k11609d0), val(clipCode(clip));
  *a = c.v11609d0[0], *b = c.v11609d0[1];
}
MSABI float s_range(void* actor, void* clip, uint32_t hash) { return need(actor == c.w.actor), val(kRange), val(clipCode(clip)), val(hash), c.rangeV[clipCode(clip) & 3]; }
MSABI float s_value(void* actor, uint32_t hash, uint32_t z) { return need(actor == c.w.actor), val(kValue), val(hash), val(z), c.valueV; }
MSABI void s_clipHandle(void* g, uint32_t* out, uint32_t cls, uint32_t flag) {
  need(g == c.w.graph);
  val(kClipHandle), val(cls), val(uint8_t(flag));
  *out = handleFor(cls);
}
uint8_t* clipFor(uint32_t h) {
  const uint32_t k = (h >> 7) % 4;
  return k < 3 && c.hasClip[k] ? c.w.clip[k] : nullptr;
}
MSABI void* s_clipLookup(void*, uint32_t h) { return val(kClipLookup), val(h), clipFor(h); }
MSABI void s_28cc150(void* g, uint32_t h) { need(g == c.w.graph), val(k28cc150), val(h); }
MSABI float s_angle(const float* b, const float* a) { return val(kAngle), put_bytes(b, 12), put_bytes(a, 12), c.angle; }
MSABI bool s_miReady(void* mi) { return val(kMiReady), val(compCode(mi)), c.miCalls++ == 0 ? c.miReady : c.miReady2; }
MSABI void s_miSetF(void* mi, float v) { val(kMiSetF), val(compCode(mi)), val(v); }
MSABI void s_miStart(void* mi, void*, uint32_t hero, uint64_t z, float dur, uint32_t cls, uint8_t flag) {
  val(kMiStart), val(compCode(mi)), val(hero), val(z), val(dur), val(cls), val(flag);
}
MSABI void s_323de00(void* c1, uint8_t flag) { val(k323de00), val(compCode(c1)), val(flag); }
MSABI void* s_addComp(void* e, const void* cls, const uint32_t* data) {
  val(kAddComp), val(entCode(e)), val(uint32_t(uint64_t(cls) - img())), val(uint8_t(data != nullptr));
  if (data) put_bytes(data, 8);
  return c.w.newComp[c.newCount++ & 1];
}
MSABI void s_29ba570(void* c1, uint32_t z) { val(k29ba570), val(compCode(c1)), val(z); }
MSABI void s_be0e90(uint32_t id, uint32_t kind, uint32_t hero, const float* dir, const float* pos, const float* neg) {
  val(kBe0e90), val(id), val(kind), val(hero), put_bytes(dir, 12), put_bytes(pos, 12), put_bytes(neg, 12);
}
MSABI void s_be0df0(uint32_t id, uint32_t kind, uint32_t hero) { val(kBe0df0), val(id), val(kind), val(hero); }
MSABI void s_evCtor(uint8_t* ev) { val(kEvCtor), std::memcpy(ev, c.w.ev, 0x190); }
MSABI void s_evInit(uint8_t*) { val(kEvInit); }
MSABI void s_evPost(void*, uint8_t* ev, uint32_t id) { val(kEvPost), val(id), put_bytes(ev, 0x190); }
MSABI void s_evEnd(uint8_t*) { val(kEvEnd); }
MSABI uint8_t* s_post(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(*r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return c.w.postMsg;
}
uint8_t* lineFor(uint32_t h) { return h % 3 != 0 && c.hasLine ? c.w.line[h & 1] : nullptr; }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), lineFor(*h); }
MSABI void s_1034720(void* o) { val(k1034720), val(uint8_t(o == c.w.line[1])); }
MSABI void s_baseVf148(void* p, uint32_t i, uint8_t v) { need(p == c.w.proc), val(kBaseVf148), val(i), val(v); }
MSABI void s_1032fc0(void* o) { val(k1032fc0), val(uint8_t(o == c.w.line[1])); }
MSABI void* s_swingCfg(void* obj) { return val(kSwingCfg), val(uint8_t(obj == c.w.c1d)), c.hasSwing ? c.w.cfg : nullptr; }
MSABI void s_ab3060(void* m, uint32_t id, float v) { val(kAb3060), val(uint8_t(m == c.w.mi)), val(id), val(v); }
MSABI void s_ab3010(void* m, uint32_t id, float v) { val(kAb3010), val(uint8_t(m == c.w.mi)), val(id), val(v); }
MSABI void s_ab30b0(void* m, uint32_t id, uint8_t f) { val(kAb30b0), val(uint8_t(m == c.w.mi)), val(id), val(f); }

// ---- the port's environment
struct Port final : WyvEnv {
  uint32_t HeroId(AndThrowProc&) override { return val(kHeroId), idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* e, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(e + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(cls);
  }
  uint32_t LocEntityAt(size_t o) override { return val(kLocEntity), val(int(o)), handleFor(uint32_t(o) + 0x55); }
  Vec3 ActorPosition(AndThrowProc&) override {
    val(kActorPos);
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
  const uint8_t* ActorTransform(AndThrowProc&) override {
    const uint8_t* t = ld<const uint8_t*>(c.w.actor);
    return t ? t : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
  }
  const uint8_t* HeroConfig(AndThrowProc&) override { return val(kCfg), val(uint8_t(1)), c.w.cfg; }
  uint8_t LocQuery(size_t o, uint8_t idx) override { return val(kLocQuery), val(int(o)), val(idx), locQuery(int(o), idx); }
  uint32_t LocHandle(size_t o, uint8_t idx) override { return val(kLocHandle), val(int(o)), val(idx), locHandle(int(o), idx); }
  Vec3 LocPosition(AndThrowProc&, size_t o, const Vec3& init) override {
    val(kLocPos), val(int(o)), put_bytes(&init, 12);
    Vec3 v;
    std::memcpy(&v, c.w.locPos, 12);
    return v;
  }
  void ClipTimes(AndThrowProc&, const uint8_t* clip, float* a, float* b) override { val(kClipTimes), val(clipCode(clip)), *a = c.times[0], *b = c.times[1]; }
  void Call11609d0(AndThrowProc&, const uint8_t* clip, float* a, float* b) override {
    val(k11609d0), val(clipCode(clip));
    *a = c.v11609d0[0], *b = c.v11609d0[1];
  }
  float ConfigRange(AndThrowProc&, const uint8_t* clip, uint32_t hash) override { return val(kRange), val(clipCode(clip)), val(hash), c.rangeV[clipCode(clip) & 3]; }
  float ConfigValue(AndThrowProc&, uint32_t hash) override { return val(kValue), val(hash), val(uint32_t(0)), c.valueV; }
  uint32_t GraphClipHandle(AndThrowProc&, uint32_t cls) override { return val(kClipHandle), val(cls), val(uint8_t(1)), handleFor(cls); }
  uint8_t* ClipLookup(uint32_t h) override { return val(kClipLookup), val(h), clipFor(h); }
  void GraphCall28cc150(AndThrowProc&, uint32_t h) override { val(k28cc150), val(h); }
  float Angle(const Vec3& a, const Vec3& b) override { return val(kAngle), put_bytes(&a, 12), put_bytes(&b, 12), c.angle; }
  bool MiReady(const uint8_t* mi) override { return val(kMiReady), val(compCode(mi)), c.miCalls++ == 0 ? c.miReady : c.miReady2; }
  void MiSetF(const uint8_t* mi, float v) override { val(kMiSetF), val(compCode(mi)), val(v); }
  void MiStart(const uint8_t* mi, uint32_t hero, float dur, uint32_t cls) override {
    val(kMiStart), val(compCode(mi)), val(hero), val(uint64_t(0)), val(dur), val(cls), val(uint8_t(1));
  }
  void Call323de00(const uint8_t* c1) override { val(k323de00), val(compCode(c1)), val(uint8_t(1)); }
  uint8_t* AddComponent(const uint8_t* e, uint32_t cls, const uint32_t* data, int words) override {
    val(kAddComp), val(entCode(e)), val(cls), val(uint8_t(data != nullptr));
    if (data) put_bytes(data, size_t(words) * 4);
    return c.w.newComp[c.newCount++ & 1];
  }
  void Call29ba570(const uint8_t* c1) override { val(k29ba570), val(compCode(c1)), val(uint32_t(0)); }
  void Call_be0e90(uint32_t id, uint32_t kind, uint32_t hero, const Vec3& dir, const Vec3& pos, const Vec3& neg) override {
    val(kBe0e90), val(id), val(kind), val(hero), put_bytes(&dir, 12), put_bytes(&pos, 12), put_bytes(&neg, 12);
  }
  void Call_be0df0(uint32_t id, uint32_t kind, uint32_t hero) override { val(kBe0df0), val(id), val(kind), val(hero); }
  uint8_t* EventBegin() override {
    val(kEvCtor), val(kEvInit);
    std::memcpy(c.evPort, c.w.ev, 0x200);
    return c.evPort;
  }
  void EventPost(uint8_t* ev, uint32_t id) override { val(kEvPost), val(id), put_bytes(ev, 0x190); }
  void EventEnd(uint8_t*) override { val(kEvEnd); }
  uint8_t* PostMsg(const AtPost& a) override {
    val(kPost), val(a.key), val(a.hero), val(a.hasR9 ? a.r9Value : 0u), val(a.a), val(a.b), val(a.d), val(a.e), val(a.f), val(a.g), val(a.h), val(a.i), val(a.j);
    return c.w.postMsg;
  }
  void* HandleObject(uint32_t h) override { return val(kResolve), val(h), lineFor(h); }
  void Call1034720(void* o) override { val(k1034720), val(uint8_t(o == c.w.line[1])); }
  void BaseVf148(AndThrowProc&, uint32_t i, uint8_t v) override { val(kBaseVf148), val(i), val(v); }
  void Call1032fc0(void* o) override { val(k1032fc0), val(uint8_t(o == c.w.line[1])); }
  const uint8_t* SwingConfig(const uint8_t* obj) override { return val(kSwingCfg), val(uint8_t(obj == c.w.c1d)), c.hasSwing ? c.w.cfg : nullptr; }
  void Call_ab3060(const uint8_t* m, uint32_t id, float v) override { val(kAb3060), val(uint8_t(m == c.w.mi)), val(id), val(v); }
  void Call_ab3010(const uint8_t* m, uint32_t id, float v) override { val(kAb3010), val(uint8_t(m == c.w.mi)), val(id), val(v); }
  void Call_ab30b0(const uint8_t* m, uint32_t id, uint8_t f) override { val(kAb30b0), val(uint8_t(m == c.w.mi)), val(id), val(f); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 9000000;
  ts::Checker k{"state_web_yank_virtuals_oracle"};
  Rng r(4242);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2},
      {0x11602a0, (const void*)&s_locEntity}, {0x29ba760, (const void*)&s_actorPos}, {0x378800, (const void*)&s_entPos}, {0x10b7370, (const void*)&s_cfg},
      {0x1160220, (const void*)&s_locQuery}, {0x1160100, (const void*)&s_locHandle}, {0x1160530, (const void*)&s_locPos}, {0x1160790, (const void*)&s_clipTimes},
      {0x11609d0, (const void*)&s_11609d0}, {0x3257000, (const void*)&s_range}, {0x3256ed0, (const void*)&s_value}, {0x28ce180, (const void*)&s_clipHandle},
      {0x28b6720, (const void*)&s_clipLookup}, {0x28cc150, (const void*)&s_28cc150}, {0x3127b50, (const void*)&s_angle}, {0xafe010, (const void*)&s_miReady},
      {0xaffde0, (const void*)&s_miSetF}, {0xb00530, (const void*)&s_miStart}, {0x323de00, (const void*)&s_323de00}, {0x28a42c0, (const void*)&s_addComp},
      {0x29ba570, (const void*)&s_29ba570}, {0xbe0e90, (const void*)&s_be0e90}, {0xbe0df0, (const void*)&s_be0df0}, {0x212e7d0, (const void*)&s_evCtor},
      {0x2137da0, (const void*)&s_evInit}, {0x2a3f450, (const void*)&s_evPost}, {0x212f360, (const void*)&s_evEnd}, {0x2a3eea0, (const void*)&s_post},
      {0x29bd7b0, (const void*)&s_resolve}, {0x1034720, (const void*)&s_1034720}, {0x12a6cd0, (const void*)&s_baseVf148}, {0x1032fc0, (const void*)&s_1032fc0},
      {0x107dd00, (const void*)&s_swingCfg}, {0xab3060, (const void*)&s_ab3060}, {0xab3010, (const void*)&s_ab3010}, {0xab30b0, (const void*)&s_ab30b0},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  WyvGlobals g{};
  g.toDegrees = o.exe.ref<float>(0x530c2a0), g.deg135 = o.exe.ref<float>(0x5364b60), g.degMinus45 = o.exe.ref<float>(0x5364b64), g.degMinus135 = o.exe.ref<float>(0x5364b68);
  g.deg45 = o.exe.ref<float>(0x531efb4), g.lineTime = o.exe.ref<float>(0x53059a0), g.defaultTime = o.exe.ref<float>(0x544fd1c), g.minusOne = o.exe.ref<float>(0x52f5cbc);
  g.one = o.exe.ref<float>(0x52f5cb8), g.noEvent = o.exe.ref<float>(0x52f96c0), g.defaultRate = o.exe.ref<float>(0x532a1e8), g.epsilon = o.exe.ref<float>(0x52f7dd4);
  g.half = o.exe.ref<float>(0x52f7df0);
  // Radian values whose product with the degree factor lands on or next to the boundaries of VfB8.
  std::vector<float> angles;
  for (float t : {g.deg135, g.degMinus135, g.degMinus45, g.deg45}) {
    float x = t / g.toDegrees;
    for (int q = 0; q < 24; q++) x = std::nextafter(x, -INFINITY);
    for (int q = 0; q < 48; q++, x = std::nextafter(x, INFINITY)) angles.push_back(x);
  }
  auto o_b8 = o.fn<MSABI uint32_t (*)(void*, uint8_t)>(0x12a5a50);
  auto o_c0 = o.fn<MSABI void (*)(void*, void*)>(0x12a5c10);
  auto o_c8b = o.fn<MSABI void (*)(void*, void*)>(0x12a5c90);
  auto o_c8 = o.fn<MSABI void (*)(void*, void*)>(0x1298fa0);
  auto o_140 = o.fn<MSABI void (*)(void*, uint32_t, uint8_t)>(0x12a6c00);
  auto o_150 = o.fn<MSABI void (*)(void*, uint32_t, uint8_t, uint8_t)>(0x12a6d20);
  auto o_f8 = o.fn<MSABI uint8_t (*)(void*, uint32_t)>(0x1299360);
  auto o_hit = o.fn<MSABI uint8_t (*)(void*)>(0x1299f50);
  auto o_dur = o.fn<MSABI float (*)(void*)>(0x129a2d0);
  auto o_148 = o.fn<MSABI void (*)(void*, uint32_t, uint8_t)>(0x1299190);
  auto o_158 = o.fn<MSABI void (*)(void*, void*)>(0x12990f0);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"vfB8 0x12a5a50", "vfC0 0x12a5c10", "base vf25 0x12a5c90", "vfC8 0x1298fa0", "vf140 0x12a6c00", "vf150 0x12a6d20", "vfF8 0x1299360",
                                "weapon hit 0x1299f50", "yank duration 0x129a2d0", "vf148 0x1299190", "vf158 0x12990f0"};
  constexpr int kFns = 11;
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    const int fn = i % kFns;
    uint8_t* p = w.proc;
    const int mode = r.chance(70) ? 4 + int(r.next() % 3) - (r.chance(30) ? 6 : 0) : int(r.next() % 4);
    o.exe.ref<int32_t>(0x99e80d0) = mode;
    g.graphMode = mode;
    for (int q = 0; q < 4; q++) c.hasEnt[q] = r.chance(80);
    c.hasMi = r.chance(75), c.hasC1d = r.chance(60), c.hasHit = r.chance(80), c.hasWeapon = r.chance(40), c.miReady = r.chance(35), c.miReady2 = r.chance(50), c.hasLine = r.chance(70);
    for (int q = 0; q < 3; q++) c.hasClip[q] = r.chance(75);
    c.salt = uint32_t(r.next()), c.newCount = 0, c.miCalls = 0, c.locMode = r.chance(70) ? 0 : 1 + int(r.next() % 2);
    c.angle = r.chance(70) ? angles[r.next() % angles.size()] : r.chance(10) ? NAN : rf(r) * 0.05f;
    for (float& f : c.times) f = r.chance(40) ? -1.0f : rf(r);
    for (float& f : c.v11609d0) f = r.chance(40) ? -1.0f : rf(r);
    for (float& f : c.rangeV) f = rf(r);
    c.valueV = rf(r);
    put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache), put64(w.cache + 0x50, w.graph), put64(w.cache + 0x178, w.cache + 0x1000);
    put64(w.actor, r.chance(70) ? static_cast<void*>(w.actorTrans) : nullptr);
    for (int q = 0; q < 4; q++) put<uint16_t>(w.ents[q] + 0x88, r.chance(50) ? 0 : uint16_t(r.next() | 1));
    put<uint32_t>(p + kAtKind, r.chance(50) ? 0x13 : uint32_t(r.next() % 0x60));
    p[kAtFlags] = uint8_t(r.next()), p[kAtFlags2] = uint8_t(r.next()), p[0x2ec] = uint8_t(r.next() & (r.chance(70) ? 0xfb : 0xff));
    put<uint32_t>(p + 0x308, uint32_t(r.next()));
    // floats of the instance: special values and equal pairs
    for (size_t q : {0x294u, 0x29cu, 0x2a4u, 0x2a8u, 0x2b8u, 0x2bcu, 0x2c0u, 0x320u, 0x324u, 0x328u, 0x32cu, 0x330u, 0x334u, 0x338u, 0x33cu, 0x340u, 0x370u, 0x378u})
      put<float>(p + q, r.chance(8) ? 0.0f : rf(r));
    if (r.chance(15)) put<float>(p + 0x324, ld<float>(p + 0x320)), put<float>(p + 0x334, ld<float>(p + 0x330));
    if (r.chance(15)) put<float>(p + 0x324, ld<float>(p + 0x320) + 0.0001f), put<float>(p + 0x334, ld<float>(p + 0x330) + 0.0001f);
    if (r.chance(10)) put<uint32_t>(p + 0x2d0, 0x47a89bf8);
    if (r.chance(30)) put<float>(p + 0x2b8, 0.0f), put<float>(p + 0x2bc, 0.0f), put<float>(p + 0x2c0, 0.0f);
    if (r.chance(10)) put<float>(p + 0x2bc, NAN);
    for (int q = 0; q < 4; q++)
      for (int d = 0; d < 3; d++) put<float>(w.posEnt[q] + d * 4, r.chance(8) ? ld<float>(w.posSelf + d * 4) : r.chance(5) ? 0.0f : rf(r));
    for (int d = 0; d < 3; d++) put<float>(w.posSelf + d * 4, rf(r));
    for (int d = 0; d < 3; d++) put<float>(w.posEnt[0] + d * 4, r.chance(8) ? ld<float>(w.posSelf + d * 4) : ld<float>(w.posEnt[0] + d * 4));
    // the handle slots (+0x144 + i * 0x50 + a * 4) are nonzero in most cases
    for (int q = 0; q < 6; q++)
      if (r.chance(25)) put<uint32_t>(p + 0x144 + size_t(q) * 4, 0);
    const uint32_t i0 = uint32_t(r.next() % 3), a0 = uint32_t(r.next() % 2), b0 = uint32_t(r.next() % 6);
    const uint8_t v0 = uint8_t(r.next() % 3);
    const uint8_t* tgtEnt = entityFor(ld<uint32_t>(p + 0x308));
    const uint8_t* secEnt = r.chance(60) ? entityFor(uint32_t(r.next())) : nullptr;
    put64(w.varTgt, tgtEnt), put64(w.varSecond, secEnt);
    if (r.chance(60)) put<uint32_t>(w.weaponComp + 0x48, idOf(w.actor));
    put64(w.lbuf, w.varTgt), put64(w.lbuf + 8, p), put64(w.lbuf + 0x10, w.varSecond);
    uint8_t* clip = r.chance(15) ? nullptr : w.clip[r.next() % 3];
    uint8_t* lineArg = r.chance(25) ? nullptr : w.line[1];
    c.hasSwing = r.chance(75);
    put64(w.cache + 0x80, w.c1d), put64(w.cache + 0x2e8, w.mi);
    start = w;
    const float startAngleDummy = 0;
    (void)startAngleDummy;
    uint64_t retOrig[3] = {};
    auto runOriginal = [&]() -> uint64_t {
      switch (fn) {
        case 0: return o_b8(p, v0);
        case 1: return o_c0(p, clip), 0;
        case 2: return o_c8b(p, clip), 0;
        case 3: return o_c8(p, clip), 0;
        case 4: return o_140(p, i0, v0), 0;
        case 5: return o_150(p, i0, uint8_t(a0), uint8_t(b0)), 0;
        case 6: return o_f8(p, i0);
        case 7: return o_hit(w.lbuf);
        case 8: return __builtin_bit_cast(uint32_t, o_dur(p));
        case 9: return o_148(p, i0, v0), 0;
        default: return o_158(p, lineArg), 0;
      }
    };
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run, c.newCount = 0, c.miCalls = 0;
      poison(run ? 0xaa : 0x55);
      retOrig[run] = runOriginal();
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2, c.newCount = 0, c.miCalls = 0;
    AndThrowProc& pp = *reinterpret_cast<AndThrowProc*>(p);
    uint64_t got = 0;
    switch (fn) {
      case 0: got = WebYankBaseVfB8(pp, v0, g, port); break;
      case 1: WebYankBaseVfC0(pp, clip, g, port); break;
      case 2: WebYankBaseVfC8(pp, clip, g, port); break;
      case 3: AtVfC8(pp, clip, g, port); break;
      case 4: WebYankBaseVf140(pp, i0, v0, port); break;
      case 5: WebYankBaseVf150(pp, i0, uint8_t(a0), uint8_t(b0), port); break;
      case 6: got = AtVfF8(pp, i0, g, port); break;
      case 7: got = AtWeaponHit(pp, tgtEnt, secEnt, g, port); break;
      case 8: got = __builtin_bit_cast(uint32_t, AtYankDuration(pp, g, port)); break;
      case 9: AtVf148(pp, i0, v0, port); break;
      default: AtVf158(pp, lineArg, port); break;
    }
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, names[fn], i);
    if (fn == 0 || fn == 6 || fn == 7 || fn == 8) {
      const uint64_t mask = (fn == 0 || fn == 8) ? 0xffffffffull : 0xffull;
      const uint64_t m = ~(retOrig[0] ^ retOrig[1]) & mask;
      k.eq_u32(uint32_t(got & m), uint32_t(retOrig[0] & m), names[fn], i);
    }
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
        std::abort();
      }
      k.eq_bytes(pl, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
