// Oracle test of HeroStateWebYankAndThrow's phase machine (0x12991d0, 0x1299820, 0x1299860, 0x1299c90, 0x129aa50, 0x129be90, 0x129ab90, 0x129b420,
// 0x129ae30, 0x129b9d0) and the yank base's 0x12a5e70, 0x12a6070, 0x12a6310, 0x12a6780, 0x12a6a30 (port/state/web_yank_and_throw_phase.cpp): the originals
// from Spider-Man2.exe next to the port on random instance bytes, worlds and engine answers. Every engine call is a logging stub; the functions that
// call each other (the dispatcher and the phase starts) run for real in the original. 0x3676910 / 0x3676890 (the StateValue), 0x3113c10, 0x3126910 and
// 0x3128ae0 run for real (the clock 0x34588b0 is the stub). The original runs twice with the stack poisoned 0x55 / 0xaa and only the bits both runs agree
// on are compared (world bytes and call logs).
// Usage: state_web_yank_and_throw_phase_oracle <recordings> <test set> [cases]   (cases = 20 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_yank_and_throw_phase.h"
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
  bool chance(int pct) { return int(next() % 100) < pct; }
};

enum Call : uint32_t {
  kEntity = 1, kFind, kCfg, kGraphTime, kGraphRate, kGraphLen, kGraphClip, kSetRate, kSetTime, kReset, kTag, kReady, kRequest, kHandle, kClipLookup, kRange, kValue, kCtor, kEvents,
  k11609d0, kPhaseTime, kStateTime, kPressed, kConsume, kButtonHash, kPost, kBus, k1161800, k12a7180, k145a610, k1053810, k1053990, kPoseA, kPoseB, kRelease, k2bd6bc0,
  k609b20, k609a40, kAffda0, kAffd00, k129a0f0, k129a670, kWamCarry, kWamValue, kPerkClip, kPerkRate, kCfgEntry, k298d3f0, kC37030, kObjHas, kObjFlags, kObjFind, kAddComp,
  k1033900, k1034080, k1032080, k1032f00, kResolve, kProgress, kSelfPos, kEntPos, kLocEntity, kClock, kHeroId, kF0Vf68,
  kVf30, kVfB8, kVfC0, kVfC8, kVfE0, kVfE8, kVfF8, kVf100, kVf120, kVf138, kVf140, kVf148, kVf150, kVf158,
};

struct World {
  alignas(16) uint8_t proc[0x3a0], cache[0x330], actor[0x100], graph[0x100], entity[0x100], mi[0x318], wam[0x208], perk[0x40], c4[0x80], pk[0x40], shot[0x40], pickup[0x40],
      comp[0x40], vfo[0x100], postMsg[0x200], cfg[0xe00], cfgEntries[8][0x10], clip[3][0x500], clipL[0x500], pose[0x20], bus[0x20], buttons[0x20], o130[0x20], o138[0x20], c228[0x40],
      look[0x20], f0obj[0x20], mgr[3][0x80], posSelf[16], posEnt[16], line[2][0x80], pickupInfo[0x20], regObj[0x20], minfo[0x20];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0, mgrCount = 0;
  const void* selfVt[0x80] = {};
  const void* poseVt[0x20] = {};
  const void* f0Vt[0x20] = {};
  bool hasEntity, hasMi, hasWam, hasPerk, hasC4, hasPk, hasShot, hasPickup, hasComp, hasPose, hasC228, hasClipL, hasLine, hasObj, vf30, vfE0, vfF8, ready, objHas,
      pressed[8], clipOk[3];
  uint32_t salt, objFlags, perkClip;
  float gt[2], gr, glen, rangeV[10], valueV, wamV, perkRate, tphase, tstate, clock, progress, v11609d0[2];
  uint32_t buttonHash;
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
int off(const void* p) { return int(reinterpret_cast<const uint8_t*>(p) - c.w.proc); }
uint32_t handleFor(uint32_t cls) { return (cls * 2654435761u) ^ c.salt; }
uint8_t* clipFor(uint32_t h) {
  const uint32_t k = (h >> 7) % 4;
  return k < 3 && c.clipOk[k] ? c.w.clip[k] : nullptr;
}
uint8_t* clipLFor(uint32_t cls) { return ((cls * 40503u) ^ c.salt) % 3 != 0 && c.hasClipL ? c.w.clipL : nullptr; }
uint8_t* entityFor(uint32_t id) { return id & 1 && c.hasEntity ? c.w.entity : nullptr; }
uint8_t* compFor(uint32_t cls) {
  switch (cls) {
    case 0xb21e790: return c.hasWam ? c.w.wam : nullptr;
    case 0xae90a30: return c.hasMi ? c.w.mi : nullptr;
    case 0xb6b9bf0: return c.hasPerk ? c.w.perk : nullptr;
    case 0xb23fe80: return c.hasC4 ? c.w.c4 : nullptr;
    case 0xad96c60: return c.hasPk ? c.w.pk : nullptr;
    case 0xad6ec60: return c.hasShot ? c.w.shot : nullptr;
    case 0xaeadbc0: return c.hasPickup ? c.w.pickup : nullptr;
    case 0xc1e40c0: return c.hasComp ? c.w.comp : nullptr;
  }
  need(false);
  return nullptr;
}
uint8_t clipId(const void* clip) { return clip == c.w.clipL ? 9 : clip == nullptr ? 8 : clip == c.w.clip[0] ? 0 : clip == c.w.clip[1] ? 1 : 2; }
uint8_t* lineFor(uint32_t h) { return h % 3 != 0 && c.hasLine ? c.w.line[h & 1] : nullptr; }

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
MSABI void* s_cfg(void* h) { return val(kCfg), val(uint8_t(h == c.w.cache + 0x1000)), c.w.cfg; }
MSABI float s_gtime(void* g, uint32_t layer) { return need(g == c.w.graph), val(kGraphTime), val(layer), c.gt[layer & 1]; }
MSABI float s_grate(void* g, uint32_t layer) { return need(g == c.w.graph), val(kGraphRate), val(layer), c.gr; }
MSABI float s_glen(void* g, uint32_t layer) { return need(g == c.w.graph), val(kGraphLen), val(layer), c.glen; }
MSABI void* s_gclip(void* g, uint32_t cls) { return need(g == c.w.graph), val(kGraphClip), val(cls), clipLFor(cls); }
MSABI void s_setrate(void* g, float rate, uint32_t flag) { need(g == c.w.graph), val(kSetRate), val(rate), val(uint8_t(flag)); }
MSABI void s_settime(void* g, float t, uint32_t layer) { need(g == c.w.graph), val(kSetTime), val(t), val(layer); }
MSABI void s_reset(void* g, uint32_t z) { need(g == c.w.graph), val(kReset), val(z); }
MSABI void s_tag(void* g, uint32_t hash, uint32_t v) { need(g == c.w.graph), val(kTag), val(hash), val(v); }
MSABI bool s_ready(void* g) { return need(g == c.w.graph), val(kReady), c.ready; }
MSABI uint32_t* s_request(void* g, uint32_t* out, uint32_t cls, uint32_t z, float rate, uint64_t q) {
  need(g == c.w.graph);
  val(kRequest), val(cls), val(z), val(rate), val(q);
  *out = handleFor(cls);
  return out;
}
MSABI uint32_t* s_handle(void* g70, uint32_t* out, uint32_t z) { return need(g70 == c.w.graph + 0x70), val(kHandle), val(z), *out = handleFor(0x7777), out; }
MSABI void* s_cliplookup(void* reg, uint32_t h) { return need(reg == (void*)(img() + 0xba9da60)), val(kClipLookup), val(h), clipFor(h); }
MSABI float s_range(void* actor, void* clip, uint32_t hash) {
  need(actor == c.w.actor);
  val(kRange), val(clipId(clip)), val(hash);
  return c.rangeV[clipId(clip)];
}
MSABI float s_value(void* actor, uint32_t hash, uint32_t z) { return need(actor == c.w.actor), val(kValue), val(hash), val(z), hash == 0xa166aa82 ? c.valueV : c.valueV * 0.5f; }
MSABI void s_ctor(uint8_t* buf) { val(kCtor), std::memset(buf, 0, 0x108); }
MSABI void s_events(void* actor, uint8_t* buf) {
  need(actor == c.w.actor);
  val(kEvents), val(ld<uint32_t>(buf)), val(ld<uint32_t>(buf + 4)), put_bytes(buf + 8, 0x20);
}
MSABI void s_11609d0(void* actor, void* clip, float* a, float* b) {
  need(actor == c.w.actor);
  val(k11609d0), val(clipId(clip));
  *a = c.v11609d0[0], *b = c.v11609d0[1];
}
MSABI float s_tphase(void*, uint32_t layer) { return val(kPhaseTime), val(layer), c.tphase; }
MSABI float s_tstate(void*) { return val(kStateTime), c.tstate; }
MSABI bool s_pressed(void* cache, uint32_t hash, float window, uint64_t z, uint8_t flag) {
  need(cache == c.w.buttons);
  val(kPressed), val(hash), val(window), val(z), val(flag);
  return c.pressed[hash % 8];
}
MSABI void s_consume(void* cache, uint32_t hash, float window, uint64_t z, uint8_t flag) {
  need(cache == c.w.buttons);
  val(kConsume), val(hash), val(window), val(z), val(flag);
}
MSABI uint32_t s_buttonHash(void*, uint32_t slot) { return val(kButtonHash), val(slot), c.buttonHash; }
MSABI void* s_post(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(uint8_t(0)), val(key), val(hero), val(uint8_t(r9 != nullptr)), val(r9 ? *r9 : 0u), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return c.w.postMsg;
}
MSABI void* s_postAlt(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i) {
  val(kPost), val(uint8_t(1)), val(key), val(hero), val(uint8_t(r9 != nullptr)), val(r9 ? *r9 : 0u), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(uint64_t(0));
  return c.w.postMsg;
}
MSABI void s_bus(void* o) { need(o == c.w.bus), val(kBus); }
MSABI void s_1161800(void* o, void*, void* loc) { need(o == c.w.look), val(k1161800), val(off(loc)); }
MSABI void s_12a7180(void* self) { need(self == c.w.proc), val(k12a7180); }
MSABI void s_145a610(void* actor, uint32_t code, void* e) { need(actor == c.w.actor), val(k145a610), val(code), val(uint8_t(e != nullptr)); }
MSABI void s_1053810(void* o, uint32_t a, uint32_t b, uint32_t cc, uint8_t flag) { need(o == c.w.c228), val(k1053810), val(a), val(b), val(cc), val(flag); }
MSABI void s_1053990(void* o) { need(o == c.w.c228), val(k1053990); }
MSABI void s_poseA(void* o, uint32_t a, uint32_t b, float z) { need(o == c.w.pose), val(kPoseA), val(a), val(b), val(z); }
MSABI void s_poseB(void* o, uint32_t a, uint32_t b) { need(o == c.w.pose), val(kPoseB), val(a), val(b); }
MSABI void s_release(void* h) { val(kRelease), val(off(h)); }
MSABI void* s_2be4170(void* actor) { return need(actor == c.w.actor), c.w.regObj; }
MSABI void s_2bd6bc0(void* o, void* e) { need(o == c.w.regObj), val(k2bd6bc0), val(uint8_t(e == c.w.entity)); }
MSABI void s_609b20(void* o, uint32_t a, uint32_t z) { need(o == c.w.pk), val(k609b20), val(a), val(z); }
MSABI void s_609a40(void* o, void* v, uint32_t z) { need(o == c.w.pk), val(k609a40), val(off(v)), val(z); }
MSABI void s_affda0(void* mi, uint32_t a, uint32_t b) { need(mi == c.w.mi), val(kAffda0), val(a), val(b); }
MSABI void s_affd00(void* mi, const float* q) { need(mi == c.w.mi), val(kAffd00), put_bytes(q, 12); }
MSABI void s_129a0f0(void* p) { need(p == c.w.proc), val(k129a0f0); }
MSABI float s_129a670(void* p) { return need(p == c.w.proc), val(k129a670), 0.0f; }
MSABI void s_wamCarry(void* wam, uint32_t z, float t, float b) { need(wam == c.w.wam), val(kWamCarry), val(z), val(t), val(b); }
MSABI float s_wamValue(void* wam) { return need(wam == c.w.wam), val(kWamValue), c.wamV; }
MSABI uint32_t s_perkClip(void* perk, uint32_t air) { return need(perk == c.w.perk), val(kPerkClip), val(uint8_t(air)), c.perkClip; }
MSABI float s_perkRate(void* perk) { return need(perk == c.w.perk), val(kPerkRate), c.perkRate; }
MSABI void* s_cfgEntry(void* arr, uint32_t i) { return need(arr == c.w.cfg + 0xd08), val(kCfgEntry), val(i), c.w.cfgEntries[i & 7]; }
MSABI void s_298d3f0(uint32_t id) { val(k298d3f0), val(id); }
MSABI void* s_c37030(void* pk) { return need(pk == c.w.pickup), val(kC37030), c.w.pickupInfo; }
MSABI bool s_objHas(void* o, uint32_t id) { return need(o == c.w.o138), val(kObjHas), val(id), c.objHas; }
MSABI uint32_t s_objFlags(void* o, uint32_t id) { return need(o == c.w.o138), val(kObjFlags), val(id), c.objFlags; }
MSABI void* s_objFind(void* o, uint32_t id, uint32_t m1) { return need(o == c.w.o130), val(kObjFind), val(id), val(m1), c.hasObj ? c.w.minfo : nullptr; }
MSABI void* s_addComp(void* actor, const void* cls, const uint8_t* buf) {
  need(actor == c.w.actor);
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kAddComp), val(r), val(uint8_t(buf != nullptr));
  if (buf) put_bytes(buf, 0x10);
  return r == 0xb21e980 ? c.w.mgr[2] : c.w.mgr[c.mgrCount++ & 1];
}
MSABI void s_1033900(void* mgr, void* loc) { val(k1033900), val(int(reinterpret_cast<uint8_t*>(mgr) - c.w.mgr[0])), val(off(loc)); }
MSABI void s_1034080(void* mgr, uint32_t mode) { val(k1034080), val(int(reinterpret_cast<uint8_t*>(mgr) - c.w.mgr[0])), val(uint8_t(mode)); }
MSABI void s_1032080(uint8_t* buf) { val(k1032080), std::memset(buf, 0, 0x10); }
MSABI void s_1032f00(void* mgr, void* loc) { val(k1032f00), val(int(reinterpret_cast<uint8_t*>(mgr) - c.w.mgr[0])), val(off(loc)); }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), lineFor(*h); }
MSABI float s_progress(void* o) { return val(kProgress), val(uint8_t(o == c.w.line[1])), c.progress; }
MSABI const float* s_selfPos(void* self) { return need(self == c.w.proc), val(kSelfPos), reinterpret_cast<float*>(c.w.posSelf); }
MSABI const float* s_entPos(void* e) { return need(e == c.w.entity), val(kEntPos), reinterpret_cast<float*>(c.w.posEnt); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t*) {
  static uint32_t r;
  return val(kLocEntity), val(off(loc)), r = handleFor(uint32_t(off(loc)) + 0x55), &r;
}
MSABI float s_clock() { return val(kClock), c.clock; }
// virtuals of the instance
MSABI bool s_vf30(void*) { return val(kVf30), c.vf30; }
MSABI uint32_t s_vfB8(void*, uint32_t v) { return val(kVfB8), val(uint8_t(v)), 0x1234abcdu + (v & 0xff); }
MSABI void s_vfC0(void*, void* clip) { val(kVfC0), val(clipId(clip)); }
MSABI void s_vfC8(void*, uint32_t v) { val(kVfC8), val(v); }
MSABI bool s_vfE0(void*, void* o) { return need(o == c.w.minfo), val(kVfE0), c.vfE0; }
MSABI void s_vfE8(void*) { val(kVfE8); }
MSABI bool s_vfF8(void*, uint32_t i) { return val(kVfF8), val(i), c.vfF8 ^ (i & 1); }
MSABI void s_vf100(void*, uint32_t a, uint32_t b) { val(kVf100), val(uint8_t(a)), val(uint8_t(b)); }
MSABI void s_vf120(void*) { val(kVf120); }
MSABI void s_vf138(void*) { val(kVf138); }
MSABI void s_vf140(void*, uint32_t i, uint32_t v) { val(kVf140), val(i), val(uint8_t(v)); }
MSABI void s_vf148(void*, uint32_t i, uint32_t v) { val(kVf148), val(i), val(uint8_t(v)); }
MSABI void s_vf150(void*, uint32_t i, uint32_t a, uint32_t b) { val(kVf150), val(i), val(uint8_t(a)), val(uint8_t(b)); }
MSABI void s_vf158(void*, void* mgr) { val(kVf158), val(int(reinterpret_cast<uint8_t*>(mgr) - c.w.mgr[0])); }
MSABI void s_f0Vf68(void*) { val(kF0Vf68); }

// ---- the port's environment
struct Port final : AtPhaseEnv {
  uint32_t HeroId() override { return val(kHeroId), idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* e, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(e + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(cls);
  }
  const uint8_t* HeroConfig() override { return val(kCfg), val(uint8_t(1)), c.w.cfg; }
  uint8_t* Graph() override { return c.w.graph; }
  float StateClock(const uint8_t*) override { return val(kClock), c.clock; }
  Vec3 SelfPosition() override {
    val(kSelfPos);
    Vec3 v;
    std::memcpy(&v, c.w.posSelf, 12);
    return v;
  }
  Vec3 EntityPosition(const uint8_t*) override {
    val(kEntPos);
    Vec3 v;
    std::memcpy(&v, c.w.posEnt, 12);
    return v;
  }
  uint32_t LocEntityAt(size_t o) override { return val(kLocEntity), val(int(o)), handleFor(uint32_t(o) + 0x55); }
  float GraphTime(uint32_t l) override { return val(kGraphTime), val(l), c.gt[l & 1]; }
  float GraphRate(uint32_t l) override { return val(kGraphRate), val(l), c.gr; }
  float GraphLength(uint32_t l) override { return val(kGraphLen), val(l), c.glen; }
  const uint8_t* GraphClip(uint32_t cls) override { return val(kGraphClip), val(cls), clipLFor(cls); }
  void GraphSetRate(float r, uint8_t f) override { val(kSetRate), val(r), val(f); }
  void GraphSetTime(float t, uint32_t l) override { val(kSetTime), val(t), val(l); }
  void GraphReset() override { val(kReset), val(uint32_t(0)); }
  void GraphTag(uint32_t h, uint32_t v) override { val(kTag), val(h), val(v); }
  bool GraphReady() override { return val(kReady), c.ready; }
  uint32_t GraphRequest(uint32_t cls, float rate) override {
    val(kRequest), val(cls), val(uint32_t(0)), val(rate), val(uint64_t(0));
    return handleFor(cls);
  }
  uint32_t GraphHandle() override { return val(kHandle), val(uint32_t(0)), handleFor(0x7777); }
  uint8_t* ClipLookup(uint32_t h) override { return val(kClipLookup), val(h), clipFor(h); }
  float ConfigRange(const uint8_t* clip, uint32_t hash) override {
    val(kRange), val(clipId(clip)), val(hash);
    return c.rangeV[clipId(clip)];
  }
  float ConfigValue(uint32_t hash) override { return val(kValue), val(hash), val(uint32_t(0)), hash == 0xa166aa82 ? c.valueV : c.valueV * 0.5f; }
  void ClipEvents(const uint8_t* clip, uint32_t cls, float f2ac) override {
    val(kCtor);
    uint8_t entry[0x20] = {};
    std::memcpy(entry + 0xc - 0, &clip[0x400], 4);  // entry +0xc
    std::memcpy(entry + 0x10, &f2ac, 4);
    // the code writes the entry at buf + 8: +0 zero, +8 zero, +0xc the clip's length, +0x10 f2ac (the buffer was zeroed by the constructor)
    val(kEvents), val(cls), val(uint32_t(1)), put_bytes(entry, 0x20);
  }
  void Call11609d0(const uint8_t* clip, float* a, float* b) override {
    val(k11609d0), val(clipId(clip));
    *a = c.v11609d0[0], *b = c.v11609d0[1];
  }
  float TimeInPhase(uint32_t l) override { return val(kPhaseTime), val(l), c.tphase; }
  float TimeInState() override { return val(kStateTime), c.tstate; }
  bool Pressed(uint32_t hash, float window, uint8_t flag) override {
    val(kPressed), val(hash), val(window), val(uint64_t(0)), val(flag);
    return c.pressed[hash % 8];
  }
  void Consume(uint32_t hash, uint8_t flag) override { val(kConsume), val(hash), val(0.0f), val(uint64_t(0)), val(flag); }
  uint32_t ButtonHash(uint32_t slot) override { return val(kButtonHash), val(slot), c.buttonHash; }
  uint8_t* PostMsg(const AtPost& a) override {
    val(kPost), val(uint8_t(a.alt)), val(a.key), val(a.hero), val(uint8_t(a.hasR9)), val(a.hasR9 ? a.r9Value : 0u), val(a.a), val(a.b), val(a.d), val(a.e), val(a.f), val(a.g),
        val(a.h), val(a.i), val(a.alt ? uint64_t(0) : a.j);
    return c.w.postMsg;
  }
  void EventBus() override { val(kBus); }
  void CacheObjF0Vf68() override { val(kF0Vf68); }
  void Call1161800() override { val(k1161800), val(0x100); }
  void Lines12a7180() override { val(k12a7180); }
  void Call145a610(uint32_t code, const uint8_t* e) override { val(k145a610), val(code), val(uint8_t(e != nullptr)); }
  uint8_t* Cache228() override { return c.hasC228 ? c.w.c228 : nullptr; }
  void Call1053810(const uint8_t*, uint32_t a, uint32_t b, uint32_t cc, uint8_t flag) override { val(k1053810), val(a), val(b), val(cc), val(flag); }
  void Call1053990(const uint8_t*) override { val(k1053990); }
  bool HasPose() override { return c.hasPose; }
  void Pose50(uint32_t a, uint32_t b) override { val(kPoseA), val(a), val(b), val(0.0f); }
  void Pose58(uint32_t a, uint32_t b) override { val(kPoseB), val(a), val(b); }
  void ReleaseHandle(size_t o) override { val(kRelease), val(int(o)); }
  void Call2bd6bc0(const uint8_t* e) override { val(k2bd6bc0), val(uint8_t(e == c.w.entity)); }
  void Call609b20(const uint8_t*, uint32_t a) override { val(k609b20), val(a), val(uint32_t(0)); }
  void Call609a40(const uint8_t*, const uint8_t* v) override { val(k609a40), val(off(v)), val(uint32_t(0)); }
  void CallAffda0(const uint8_t*, uint32_t a, uint32_t b) override { val(kAffda0), val(a), val(b); }
  void CallAffd00(const uint8_t*, const Vec3& d) override { val(kAffd00), put_bytes(&d, 12); }
  void Call129a0f0() override { val(k129a0f0); }
  void Call129a670() override { val(k129a670); }
  void WamCarry(const uint8_t*, float t, float b) override { val(kWamCarry), val(uint32_t(0)), val(t), val(b); }
  float WamValue(const uint8_t*) override { return val(kWamValue), c.wamV; }
  uint32_t PerkClip(const uint8_t*, uint8_t air) override { return val(kPerkClip), val(air), c.perkClip; }
  float PerkRate(const uint8_t*) override { return val(kPerkRate), c.perkRate; }
  const uint8_t* ConfigEntry(const uint8_t*, uint32_t i) override { return val(kCfgEntry), val(i), c.w.cfgEntries[i & 7]; }
  void Call298d3f0(uint32_t id) override { val(k298d3f0), val(id); }
  const uint8_t* Call37030(const uint8_t*) override { return val(kC37030), c.w.pickupInfo; }
  bool ObjHas(uint32_t id) override { return val(kObjHas), val(id), c.objHas; }
  uint8_t ObjFlags(uint32_t id) override { return val(kObjFlags), val(id), uint8_t(c.objFlags); }
  const uint8_t* ObjFind(uint32_t id) override { return val(kObjFind), val(id), val(uint32_t(0xffffffff)), c.hasObj ? c.w.minfo : nullptr; }
  uint8_t* AddLineMgr(size_t locOffset, uint8_t mode) override {
    uint8_t* m = c.w.mgr[c.mgrCount++ & 1];
    val(kAddComp), val(uint32_t(0xb21ea90)), val(uint8_t(0));
    val(k1033900), val(int(m - c.w.mgr[0])), val(int(locOffset));
    val(k1034080), val(int(m - c.w.mgr[0])), val(mode);
    return m;
  }
  uint8_t* AddIntroMgr() override {
    val(k1032080);
    uint8_t buf[0x10] = {};
    buf[0xd] = buf[0xe] = 1;
    val(kAddComp), val(uint32_t(0xb21e980)), val(uint8_t(1)), put_bytes(buf, 0x10);
    val(k1032f00), val(int(c.w.mgr[2] - c.w.mgr[0])), val(0x100);
    return c.w.mgr[2];
  }
  void* HandleObject(uint32_t h) override { return val(kResolve), val(h), lineFor(h); }
  float LineProgress(const void* o) override { return val(kProgress), val(uint8_t(o == c.w.line[1])), c.progress; }
  bool SelfVf30(AndThrowProc&) override { return val(kVf30), c.vf30; }
  uint32_t SelfVfB8(AndThrowProc&, uint8_t v) override { return val(kVfB8), val(v), 0x1234abcdu + v; }
  void SelfVfC0(AndThrowProc&, const uint8_t* clip) override { val(kVfC0), val(clipId(clip)); }
  void SelfVfC8(AndThrowProc&, uint32_t v) override { val(kVfC8), val(v); }
  bool SelfVfE0(AndThrowProc&, const uint8_t*) override { return val(kVfE0), c.vfE0; }
  void SelfVfE8(AndThrowProc&) override { val(kVfE8); }
  bool SelfVfF8(AndThrowProc&, uint32_t i) override { return val(kVfF8), val(i), c.vfF8 ^ bool(i & 1); }
  void SelfVf100(AndThrowProc&, uint8_t a, uint8_t b) override { val(kVf100), val(a), val(b); }
  void SelfVf120(AndThrowProc&) override { val(kVf120); }
  void SelfVf138(AndThrowProc&) override { val(kVf138); }
  void SelfVf140(AndThrowProc&, uint32_t i, uint8_t v) override { val(kVf140), val(i), val(v); }
  void SelfVf148(AndThrowProc&, uint32_t i, uint8_t v) override { val(kVf148), val(i), val(v); }
  void SelfVf150(AndThrowProc&, uint32_t i, uint8_t a, uint8_t b) override { val(kVf150), val(i), val(a), val(b); }
  void SelfVf158(AndThrowProc&, const uint8_t* mgr) override { val(kVf158), val(int(mgr - c.w.mgr[0])); }
};

__attribute__((noinline)) void poison(uint8_t v) {
  volatile uint8_t buf[0x3000];
  for (auto& b : buf) b = v;
  asm volatile("" ::"r"(buf) : "memory");
}
float rpos(Rng& r) { return float(int(r.next() % 4001) - 2000) * 0.01f; }
float rf(Rng& r) {
  switch (r.next() % 20) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return __builtin_bit_cast(float, uint32_t(0x7fc00000u | (r.next() & 0x3fffff)));
    case 3: return r.chance(50) ? INFINITY : -INFINITY;
    case 4: return 1e-5f * float(int(r.next() % 2001) - 1000);
    case 5: case 6: case 7: case 8: {  // a small set so that equalities occur
      static const float set[] = {0.0f, 1.0f, -1.0f, 0.5f, 0.25f, 0.2f, 2.0f, 0.125f, 0.001f, 0.0001f, 4.0f, 0.4f};
      return set[r.next() % 12];
    }
    default: return rpos(r);
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 20000000;
  ts::Checker k{"state_web_yank_and_throw_phase_oracle"};
  Rng r(2026);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2},
      {0x10b7370, (const void*)&s_cfg}, {0x28cc750, (const void*)&s_gtime}, {0x28cc700, (const void*)&s_grate}, {0x28cc330, (const void*)&s_glen},
      {0x28cc1a0, (const void*)&s_gclip}, {0x28ce590, (const void*)&s_setrate}, {0x28ce660, (const void*)&s_settime}, {0x28cb150, (const void*)&s_reset},
      {0x28ce990, (const void*)&s_tag}, {0x28cd810, (const void*)&s_ready}, {0x28c7080, (const void*)&s_request}, {0x28d2480, (const void*)&s_handle},
      {0x28b6720, (const void*)&s_cliplookup}, {0x3257000, (const void*)&s_range}, {0x3256ed0, (const void*)&s_value}, {0xfc5430, (const void*)&s_ctor},
      {0x3b5da0, (const void*)&s_events}, {0x11609d0, (const void*)&s_11609d0}, {0x3673d20, (const void*)&s_tphase}, {0x3673d70, (const void*)&s_tstate},
      {0x1056720, (const void*)&s_pressed}, {0x1056b90, (const void*)&s_consume}, {0x381260, (const void*)&s_buttonHash}, {0x2a3eea0, (const void*)&s_post},
      {0x2a3eba0, (const void*)&s_postAlt}, {0x103a110, (const void*)&s_bus}, {0x1161800, (const void*)&s_1161800}, {0x12a7180, (const void*)&s_12a7180},
      {0x145a610, (const void*)&s_145a610}, {0x1053810, (const void*)&s_1053810}, {0x1053990, (const void*)&s_1053990}, {0x29bd730, (const void*)&s_release},
      {0x2be4170, (const void*)&s_2be4170}, {0x2bd6bc0, (const void*)&s_2bd6bc0}, {0x609b20, (const void*)&s_609b20}, {0x609a40, (const void*)&s_609a40},
      {0xaffda0, (const void*)&s_affda0}, {0xaffd00, (const void*)&s_affd00}, {0x129a0f0, (const void*)&s_129a0f0}, {0x129a670, (const void*)&s_129a670},
      {0x102f710, (const void*)&s_wamCarry}, {0x102e770, (const void*)&s_wamValue}, {0x15a08d0, (const void*)&s_perkClip}, {0x15a0890, (const void*)&s_perkRate},
      {0x1f487a0, (const void*)&s_cfgEntry}, {0x298d3f0, (const void*)&s_298d3f0}, {0xc37030, (const void*)&s_c37030}, {0x10de410, (const void*)&s_objHas},
      {0x10ddde0, (const void*)&s_objFlags}, {0x10d2f20, (const void*)&s_objFind}, {0x28a42c0, (const void*)&s_addComp}, {0x1033900, (const void*)&s_1033900},
      {0x1034080, (const void*)&s_1034080}, {0x1032080, (const void*)&s_1032080}, {0x1032f00, (const void*)&s_1032f00}, {0x29bd7b0, (const void*)&s_resolve},
      {0x10338e0, (const void*)&s_progress}, {0x29ba760, (const void*)&s_selfPos}, {0x378800, (const void*)&s_entPos}, {0x11602a0, (const void*)&s_locEntity},
      {0x34588b0, (const void*)&s_clock},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  auto setVt = [](const void** vt, const void* real120) {
    vt[0x30 / 8] = (const void*)&s_vf30, vt[0xb8 / 8] = (const void*)&s_vfB8, vt[0xc0 / 8] = (const void*)&s_vfC0, vt[0xc8 / 8] = (const void*)&s_vfC8;
    vt[0xe0 / 8] = (const void*)&s_vfE0, vt[0xe8 / 8] = (const void*)&s_vfE8, vt[0xf8 / 8] = (const void*)&s_vfF8, vt[0x100 / 8] = (const void*)&s_vf100;
    vt[0x120 / 8] = real120, vt[0x138 / 8] = (const void*)&s_vf138, vt[0x140 / 8] = (const void*)&s_vf140, vt[0x148 / 8] = (const void*)&s_vf148;
    vt[0x150 / 8] = (const void*)&s_vf150, vt[0x158 / 8] = (const void*)&s_vf158;
  };
  static const void* vtStub[0x80] = {};
  static const void* vtReal[0x80] = {};
  setVt(vtStub, (const void*)&s_vf120);
  setVt(vtReal, (const void*)(o.exe.base + 0x1299c90));
  vtReal[0x118 / 8] = (const void*)(o.exe.base + 0x1299860);
  c.poseVt[0x50 / 8] = (const void*)&s_poseA, c.poseVt[0x58 / 8] = (const void*)&s_poseB;
  c.f0Vt[0x68 / 8] = (const void*)&s_f0Vf68;
  AtPhaseGlobals g{};
  g.one = o.exe.ref<float>(0x52f5cb8), g.minusOne = o.exe.ref<float>(0x52f5cbc), g.hundred = o.exe.ref<float>(0x52f82c8), g.nearSq = o.exe.ref<float>(0x52f959c);
  g.introCap = o.exe.ref<float>(0x99e80a0), g.rateMin = o.exe.ref<float>(0x52fc0c4), g.rateMax = o.exe.ref<float>(0x52f9ddc), g.spinRate = o.exe.ref<float>(0x99e80a4);
  g.wamThreshold = o.exe.ref<float>(0x536721c), g.pressWindow = o.exe.ref<float>(0x53059a0), g.defaultThrow = o.exe.ref<float>(0x5308774);
  g.defaultF374 = o.exe.ref<float>(0x52f8510), g.twoPi = o.exe.ref<float>(0x5308778), g.epsilon = o.exe.ref<float>(0x52f7dd4), g.half = o.exe.ref<float>(0x52f7df0);
  g.pitchBias = o.exe.ref<float>(0x534cb54), g.halfPi = o.exe.ref<float>(0x52f8518), g.noEvent = o.exe.ref<float>(0x52f96c0), g.lineEps = o.exe.ref<float>(0x52fcc00);
  auto o_phase = o.fn<MSABI void (*)(void*, float)>(0x12991d0);
  auto o_reset = o.fn<MSABI void (*)(void*)>(0x1299820);
  auto o_yank = o.fn<MSABI void (*)(void*)>(0x1299860);
  auto o_end = o.fn<MSABI void (*)(void*)>(0x1299c90);
  auto o_intro = o.fn<MSABI void (*)(void*)>(0x129aa50);
  auto o_ystep = o.fn<MSABI void (*)(void*, float)>(0x129be90);
  auto o_bspin = o.fn<MSABI void (*)(void*)>(0x129ab90);
  auto o_sstep = o.fn<MSABI void (*)(void*, float)>(0x129b420);
  auto o_bthrow = o.fn<MSABI void (*)(void*)>(0x129ae30);
  auto o_tstep = o.fn<MSABI void (*)(void*)>(0x129b9d0);
  auto o_d8 = o.fn<MSABI void (*)(void*, float)>(0x12a5e70);
  auto o_f0 = o.fn<MSABI void (*)(void*)>(0x12a6070);
  auto o_108 = o.fn<MSABI void (*)(void*)>(0x12a6310);
  auto o_34 = o.fn<MSABI void (*)(void*)>(0x12a6780);
  auto o_36 = o.fn<MSABI void (*)(void*)>(0x12a6a30);
  auto o_e0 = o.fn<MSABI bool (*)(void*, void*)>(0x12a6040);
  auto o_e8 = o.fn<MSABI void (*)(void*)>(0x12a6060);
  auto o_100 = o.fn<MSABI void (*)(void*, uint32_t)>(0x1299810);
  auto o_138 = o.fn<MSABI void (*)(void*)>(0x12a6bc0);
  auto o_148 = o.fn<MSABI void (*)(void*, uint32_t, uint32_t)>(0x12a6cd0);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"phase step 0x12991d0", "reset 0x1299820", "begin yank 0x1299860", "end 0x1299c90", "start intro 0x129aa50", "yank step 0x129be90",
                                "begin spin 0x129ab90", "spin step 0x129b420", "begin throw 0x129ae30", "throw step 0x129b9d0", "base vf27 0x12a5e70", "base vf30 0x12a6070",
                                "base vf33 0x12a6310", "base vf34 0x12a6780", "base vf36 0x12a6a30", "base vf28 0x12a6040", "base vf29 0x12a6060", "vf32 0x1299810",
                                "base vf39 0x12a6bc0", "base vf41 0x12a6cd0"};
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    uint8_t* p = w.proc;
    const int fn = i % 20;
    g.noPerkDebug = r.chance(8) ? 1 : 0;
    o.exe.ref<uint8_t>(0x99e8081) = g.noPerkDebug;
    c.hasEntity = r.chance(85), c.hasMi = r.chance(70), c.hasWam = r.chance(70), c.hasPerk = r.chance(60), c.hasC4 = r.chance(60), c.hasPk = r.chance(60), c.hasShot = r.chance(40);
    c.hasPickup = r.chance(50), c.hasComp = r.chance(50), c.hasPose = r.chance(70), c.hasC228 = r.chance(60), c.hasClipL = r.chance(70), c.hasLine = r.chance(75), c.hasObj = r.chance(70);
    c.vf30 = r.chance(50), c.vfE0 = r.chance(50), c.vfF8 = r.chance(50), c.ready = r.chance(60), c.objHas = r.chance(70);
    c.salt = uint32_t(r.next()), c.objFlags = r.chance(50) ? uint32_t(r.next() & 0x22) : uint32_t(r.next()), c.perkClip = r.chance(60) ? uint32_t(r.next()) : 0;
    for (bool& b : c.pressed) b = r.chance(25);
    for (bool& b : c.clipOk) b = r.chance(80);
    c.buttonHash = uint32_t(r.next());
    c.gt[0] = rf(r), c.gt[1] = rf(r), c.gr = rf(r), c.glen = r.chance(10) ? rf(r) : float(1 + r.next() % 40) * 0.1f;
    for (float& f : c.rangeV) f = rf(r);
    c.valueV = rf(r), c.wamV = r.chance(50) ? 0.125f : rf(r), c.perkRate = rf(r), c.tphase = rf(r), c.tstate = r.chance(30) ? 0.0f : rf(r);
    c.clock = rf(r), c.progress = r.chance(50) ? 0.001f : rf(r), c.v11609d0[0] = rf(r), c.v11609d0[1] = rf(r);
    // the instance
    put64(p, (fn == 12 || fn == 16 || fn == 17) ? vtStub : vtReal), put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache);
    put<uint32_t>(p + 0x1c, uint32_t(r.next()));
    put<uint32_t>(p + 0x290, uint32_t(r.next() % 4));
    if (r.chance(10)) put<uint32_t>(p + 0x290, r.chance(50) ? 0u : uint32_t(r.next()) % 7);
    p[0x2fc] = r.chance(85) ? uint8_t(r.next() % 6) : uint8_t(r.next());
    p[0x2fe] |= 2;
    if (fn == 0 && r.chance(60)) p[0x2fc] = uint8_t(r.next() % 6);
    for (size_t o2 : {0x294u, 0x29cu, 0x2a4u, 0x2a8u, 0x2acu, 0x2b0u, 0x2e4u, 0x344u, 0x348u, 0x34cu, 0x358u, 0x360u, 0x364u, 0x368u, 0x370u, 0x374u, 0x37cu, 0x390u, 0x394u})
      if (r.chance(85)) put<float>(p + o2, rf(r));
    for (size_t o2 : {0x294u, 0x29cu, 0x2a4u, 0x2a8u})
      if (r.chance(15)) put<float>(p + o2, -1.0f);
    for (size_t o2 : {0x2a4u, 0x2a8u})
      if (r.chance(10)) put<uint32_t>(p + o2, 0x7149f2ca);
    if (r.chance(50)) put<uint32_t>(p + 0x398, 0x13);
    if (r.chance(70)) put<uint32_t>(p + 0x38c, uint32_t(r.next() % 4));
    if (r.chance(15)) put<float>(p + 0x34c, c.gt[0]);
    if (r.chance(40)) {
      put<float>(p + 0x314, r.chance(30) ? 0.0f : rf(r)), put<float>(p + 0x318, rf(r)), put<float>(p + 0x31c, r.chance(30) ? 0.0f : rf(r));
    }
    if (r.chance(60)) p[0x2e0] = uint8_t(r.next() % 4);
    for (size_t o2 : {0x2d0u, 0x2d4u, 0x2d8u, 0x2dcu, 0x354u, 0x384u, 0x388u, 0x308u, 0x30cu})
      if (r.chance(30)) put<uint32_t>(p + o2, o2 >= 0x308 ? uint32_t(r.next()) | (r.chance(70) ? 1u : 0u) : r.chance(50) ? 0u : uint32_t(r.next()));
    if (r.chance(60)) put<uint32_t>(p + 0x308, uint32_t(r.next()) | 1u);
    for (int li = 0; li < 4; li++)
      for (size_t o2 : {0x14cu, 0x14du, 0x14eu, 0x14fu}) p[o2 + size_t(li) * 0x50] = r.chance(35) ? 1 : 0;
    // the cache and the rest of the world
    put64(w.cache + 0x50, w.graph);
    put64(w.cache + 0x60, c.hasPose ? static_cast<void*>(w.pose) : nullptr);
    put64(w.cache + 0x68, w.buttons);
    put64(w.cache + 0x110, w.bus);
    put64(w.cache + 0x130, w.o130);
    put64(w.cache + 0x138, w.o138);
    put64(w.cache + 0x178, w.cache + 0x1000);
    put64(w.cache + 0x1f8, w.look);
    put64(w.cache + 0x228, c.hasC228 ? static_cast<void*>(w.c228) : nullptr);
    put64(w.cache + 0xf0, w.f0obj);
    put64(w.pose, c.poseVt), put64(w.f0obj, c.f0Vt);
    w.graph[0xa0] = r.chance(50), w.graph[0xa8] = r.chance(50);
    put<uint16_t>(w.actor + 0x88, r.chance(50) ? 0 : 1), put<uint16_t>(w.entity + 0x88, r.chance(50) ? 0 : 1);
    for (size_t q : {0x95u, 0xb5u, 0xd5u})
      if (r.chance(60)) w.vfo[q] = 0;
    if (r.chance(60)) w.mi[0x189] = 0;
    if (r.chance(60)) w.c4[0x4e] = 0;
    if (r.chance(60)) w.pickupInfo[0xa] = 0;
    put<uint32_t>(w.cfg + 0xd38, r.chance(80) ? uint32_t(r.next() % 6) : uint32_t(r.next()));
    for (float* f : {reinterpret_cast<float*>(w.cfg + 0xd14), reinterpret_cast<float*>(w.cfg + 0xd18), reinterpret_cast<float*>(w.cfg + 0xd1c), reinterpret_cast<float*>(w.cfg + 0xd28)})
      if (r.chance(85)) *f = rf(r);
    put<uint32_t>(w.cfg + 0xd24, r.chance(70) ? uint32_t(r.next() % 4) : uint32_t(r.next()));
    for (int q = 0; q < 8; q++) put<float>(w.cfgEntries[q] + 8, rf(r));
    for (int q = 0; q < 3; q++) {
      for (size_t o2 : {0x3f0u, 0x3f4u, 0x400u, 0x404u}) put<float>(w.clip[q] + o2, rf(r));
      w.clip[q][0x1e] = uint8_t(r.next() % 4);
    }
    for (size_t o2 : {0x3f0u, 0x3f4u, 0x400u, 0x404u}) put<float>(w.clipL + o2, rf(r));
    for (int q = 0; q < 3; q++) put<float>(w.posSelf + q * 4, rf(r)), put<float>(w.posEnt + q * 4, r.chance(30) ? *reinterpret_cast<float*>(w.posSelf + q * 4) : rf(r));
    if (r.chance(50)) p[0x2c8] = 0;
    const bool zeroRate = fn == 7 && r.chance(8);
    if (zeroRate) {  // the spin step's new rate ((dt * speed - rest) + dt * speed) / dt is exactly 0: dt 0.25, speed 1, rest 0.5, no release, no end
      c.hasEntity = true;
      put<uint32_t>(p + 0x308, ld<uint32_t>(p + 0x308) | 1u);
      w.graph[0xa0] = 0;
      p[0x39d] &= 0xfc, p[0x39c] |= 0x80;
      put<uint32_t>(w.cfg + 0xd24, 100);
      put<float>(w.cfg + 0xd28, 1.0f), put<float>(p + 0x394, 0.0f), put<float>(p + 0x364, 1.0f);
      put<uint32_t>(p + 0x38c, 0);
      for (bool& b : c.pressed) b = false;
      for (bool& b : c.clipOk) b = true;
      while (clipFor(handleFor(0x7777)) == nullptr) c.salt++;
      for (int q = 0; q < 3; q++) put<float>(w.clip[q] + 0x400, 1.0f), put<float>(w.clip[q] + 0x3f0, 0.5f);
    }
    start = w;
    const float dt = zeroRate ? 0.25f : r.chance(80) ? rpos(r) * 0.02f : rf(r);
    auto runOriginal = [&]() {
      switch (fn) {
        case 0: o_phase(p, dt); break;
        case 1: o_reset(p); break;
        case 2: o_yank(p); break;
        case 3: o_end(p); break;
        case 4: o_intro(p); break;
        case 5: o_ystep(p, dt); break;
        case 6: o_bspin(p); break;
        case 7: o_sstep(p, dt); break;
        case 8: o_bthrow(p); break;
        case 9: o_tstep(p); break;
        case 10: o_d8(p, dt); break;
        case 11: o_f0(p); break;
        case 12: o_108(p); break;
        case 13: o_34(p); break;
        case 14: o_36(p); break;
        case 15: val(uint8_t(o_e0(p, w.vfo))); break;
        case 16: o_e8(p); break;
        case 17: o_100(p, p[0x2c8]); break;
        case 18: o_138(p); break;
        case 19: o_148(p, uint32_t(p[0x2c9] % 5), p[0x2ca]); break;
      }
    };
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run;
      c.mgrCount = 0;
      poison(run ? 0xaa : 0x55);
      runOriginal();
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2;
    c.mgrCount = 0;
    AndThrowProc& wp = *reinterpret_cast<AndThrowProc*>(w.proc);
    switch (fn) {
      case 0: AtPhaseStep(wp, dt, g, port); break;
      case 1: AtResetPhase(wp, g, port); break;
      case 2: AtBeginYank(wp, g, port); break;
      case 3: AtEnd(wp, g, port); break;
      case 4: AtStartIntro(wp, g, port); break;
      case 5: AtYankStep(wp, dt, g, port); break;
      case 6: AtBeginSpin(wp, g, port); break;
      case 7: AtSpinStep(wp, dt, g, port); break;
      case 8: AtBeginThrow(wp, g, port); break;
      case 9: AtThrowStep(wp, g, port); break;
      case 10: WebYankBaseVfD8(wp, port); break;
      case 11: WebYankBaseVfF0(wp, g, port); break;
      case 12: WebYankBaseVf108(wp, g, port); break;
      case 13: WebYankBaseVf34(wp, g, port); break;
      case 14: WebYankBaseVf36(wp, g, port); break;
      case 15: val(uint8_t(WebYankBaseVfE0(w.vfo))); break;
      case 16: WebYankBaseVfE8(wp, port); break;
      case 17: WebYankBaseVf100(wp, p[0x2c8], port); break;
      case 18: WebYankBaseVf138(wp, port); break;
      case 19: WebYankBaseVf148(wp, uint32_t(p[0x2c9] % 5), p[0x2ca], port); break;
    }
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, names[fn], i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      if (std::getenv("TRACE")) {
        std::fprintf(stderr, "case %d fn %d sizes %zu %zu %zu\n", i, fn, c.log[0].size(), c.log[1].size(), c.log[2].size());
        for (int rr : {0, 2}) {
          std::fprintf(stderr, "log %d:", rr);
          for (size_t q = 0; q + 4 <= c.log[rr].size(); q += 4) std::fprintf(stderr, " %08x", ld<uint32_t>(c.log[rr].data() + q));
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
          std::fprintf(stderr, "%03zx orig %08x port %08x%s\n", q, ld<uint32_t>(a0.data() + q), ld<uint32_t>(pl.data() + q), ld<uint32_t>(a0.data() + q) != ld<uint32_t>(pl.data() + q) ? "  <<<" : "");
        std::abort();
      }
      k.eq_bytes(pl, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
