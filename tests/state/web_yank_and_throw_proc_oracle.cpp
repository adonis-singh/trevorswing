// Oracle test of HeroStateWebYankAndThrow's OnEnter 0x1298330, message handler 0x12989c0, batch 0x1299db0 (with 0x129b110 and 0x12a7930) and of the
// yank base's 0x12a4ef0, 0x12a5990, 0x12a57c0, 0x12a76f0 and 0x12a6fe0 (port/state/web_yank_and_throw_proc.cpp, msm2/state_web_yank_and_throw_proc.h):
// the originals from Spider-Man2.exe next to the port on random instance bytes (three instances for the batch), worlds (cache and its objects, target
// components, line events, messages) and engine answers. Every engine call is a logging stub; 0x424bc0 (LinearStep), 0x12a7520-free code and the hero's
// id 0x29ba730 (the same code as the swing oracle's replacement) run for real / are replaced. The original runs twice with the stack poisoned 0x55 / 0xaa
// and only the bits both runs agree on are compared (the handle on the stack of the handler before its initialisation).
// Usage: state_web_yank_and_throw_proc_oracle <recordings> <test set> [cases]   (cases = 13 x the cases of each function)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_web_yank_and_throw_proc.h"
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
  kEntity = 1, kFind, kBaseEnter, kLocSetAtt, kLoc1160180, kLocEntity, k145fe00, kSturdy, kMomentum, kStanceA, kStanceB, kMoverBits, kBaseSetup, kVfA8, kVfB0,
  kLineEvent, kLineQuery, kLineAttach, kRegister, kMsgClass, kLookup, kRead, kPresent, kHandleInit, kHandleId, kBaseMsg, kGraphTime, kGraphRate, k129a670,
  kWamCarry, kButton, kButtonHash, kWamEnd, kWamUserCarry, k11606f0, kVfD0, kVfD8, kVfF0, kVf108, kInitProc, kLookYaw, kLookPitch, kLookDone, kExitBase,
  k12a7180, kVf138, kObjA8, kObj1f8, kGraph28cb, kGraphTag, kRelease, kVf160, kVf148, kObj318, kVf30, kCamOff, kPost, k1032210, kResolve, kVf48, kIsA, kVf158,
  k29ba570, kHeroId, kApply, k1011100, k1010230,
};

constexpr int kProcs = 3;

struct World {
  alignas(16) uint8_t proc[kProcs][0x3a0], cache[0x330], actor[0x100], graph[0x100], entity[0x100], mi[0x318], shot[0x100], wam[0x208], sturdy[0x40], momentum[0x40],
      lineMgr[0x40], lineObj[2][0x80], msg[0x520], postMsg[0x200], data[0xb4], buttons[0x20], objA8[0x20], mover[0x800], cam[0x20], wamUser[0x20], stance[0x20],
      look[0x20], obj318[0x20], clsDummy[2][0x10], fieldTab[0x20], track[0x40];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0;
  const void* selfVt[0x80] = {};
  const void* lineVt[0x20] = {};
  bool hasPickup, hasTrack, hasEntity, hasMi, hasShot, hasWam, hasSturdy, hasMomentum, hasStance, hasGraph, hasObjA8, hasObj1f8, hasObj318, hasMgr, vf160, vf30, isA[2], readOk[8];
  uint32_t locA, locB, v145, salt;
  float gt, gr, fv;
  bool buttons[8];
  uint32_t buttonHash[2];
  uint8_t idxBytes[16];
  uint64_t msgClass;
  bool classMatches;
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
  for (int i = 0; i < kProcs; i++)
    if (p == c.w.proc[i]) return i;
  return -1;
}
const uint8_t* lookupByte(uint32_t hash) { return ((hash * 2654435761u) >> 9 ^ c.salt) % 4 == 0 ? nullptr : &c.idxBytes[hash & 15]; }
uint8_t* resolve(uint32_t h) { return h % 3 != 0 ? c.w.lineObj[h & 1] : nullptr; }
// The message reader: fills the bytes from the field index and answers by the field.
bool fakeRead(uint32_t idx, uint8_t* out, uint32_t size) {
  for (uint32_t i = 0; i < size; i++) out[i] = uint8_t(idx * 31 + i * 7 + 3);
  return c.readOk[idx & 7];
}
uint32_t handleIdOf(const uint8_t* h) { return ld<uint32_t>(h) ^ 0x12345678u; }

// ---- the stubs (the original)
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), *id & 1 && c.hasEntity ? static_cast<void*>(c.w.entity) : nullptr; }
void* find(uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  switch (r) {
    case 0xae90a30: return c.hasMi ? c.w.mi : nullptr;
    case 0xc241da0: return c.hasShot ? c.w.shot : nullptr;
    case 0xb21e790: return c.hasWam ? c.w.wam : nullptr;
    case 0xb6b7610: return c.hasSturdy ? c.w.sturdy : nullptr;
    case 0xb6b8110: return c.hasMomentum ? c.w.momentum : nullptr;
    case 0xad6ec60: return c.hasShot ? c.w.shot : nullptr;
    case 0xaeadbc0: return c.hasPickup ? c.w.mi : nullptr;
    case 0xb21e980: return c.hasMgr ? c.w.lineMgr : nullptr;
    case 0xb21c410: return c.hasTrack ? c.w.track : nullptr;
  }
  need(false);
  return nullptr;
}
MSABI void* s_find1(void*, const void* cls) { return find(1, cls); }
MSABI void* s_find2(void*, const void* cls) { return find(2, cls); }
MSABI void s_baseEnter(void* self, void* data) { need(data == c.w.data), val(kBaseEnter), val(which(self)), put_bytes(data, 0xb4); }
MSABI void s_1161030(void* loc, uint32_t z, uint32_t side) {
  const int off = int(reinterpret_cast<uint8_t*>(loc) - c.w.proc[0]);
  if (off >= 0 && off < kProcs * 0x3a0) val(kLocSetAtt), val(off), val(z), val(uint8_t(side));
  else val(kLineAttach), val(int(reinterpret_cast<uint8_t*>(loc) - reinterpret_cast<uint8_t*>(c.w.lineObj))), val(uint8_t(z)), val(uint8_t(side));
}
MSABI uint32_t* s_loc1160180(void* loc, void*, uint32_t r8) { return val(kLoc1160180), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.proc[0])), val(uint8_t(r8)), &c.locA; }
MSABI uint32_t* s_locEntity(void* loc, void*) { return val(kLocEntity), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.proc[0])), &c.locB; }
MSABI uint32_t* s_145fe00(uint32_t* out, void* actor, uint32_t r8) { need(actor == c.w.actor), val(k145fe00), val(r8), *out = c.v145; return out; }
MSABI void s_sturdy(void* p) { need(p == c.w.sturdy), val(kSturdy); }
MSABI void s_momentum(void* p, uint32_t id) { need(p == c.w.momentum), val(kMomentum), val(id); }
MSABI void s_stanceA(void* s) { need(s == c.w.stance), val(kStanceA); }
MSABI void s_stanceB(void* s, uint32_t m) { need(s == c.w.stance), val(kStanceB), val(m); }
MSABI void s_vfA8(void* self) { val(kVfA8), val(which(self)); }
MSABI void s_vfB0(void* self) { val(kVfB0), val(which(self)); }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), resolve(*h); }
MSABI uint8_t s_lineQuery(void* loc, uint32_t idx) {
  val(kLineQuery), val(int(reinterpret_cast<uint8_t*>(loc) - reinterpret_cast<uint8_t*>(c.w.lineObj))), val(uint8_t(idx));
  return uint8_t(idx * 3 + 1 + c.locA);
}
MSABI void s_register(void* self, uint8_t* d) {
  val(kRegister), val(which(self)), val(uint32_t(ld<uint64_t>(d) - img())), val(ld<uint64_t>(d + 8)), val(ld<uint32_t>(d + 0x10)), val(ld<uint64_t>(d + 0x18)), val(ld<uint64_t>(d + 0x20)),
      val(ld<uint32_t>(d + 0x28));
}
MSABI uint64_t s_msgClass(const char* n) { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
MSABI const uint8_t* s_lookup(const uint8_t* cls16, uint32_t hash) { return val(kLookup), val(uint64_t(cls16) - 0x10), val(hash), lookupByte(hash); }
MSABI bool s_read(uint8_t* msg, uint32_t idx, uint8_t* out, uint32_t size) {
  val(kRead), val(idx), val(size);
  const bool ok = fakeRead(idx, out, size);
  put_bytes(out, size);
  return ok;
}
MSABI void s_handleInit(uint8_t* h) { val(kHandleInit), std::memset(h, 0xee, 8); }
MSABI uint32_t* s_handleId(const uint8_t* h, uint32_t* out) { val(kHandleId), val(ld<uint64_t>(h)), *out = handleIdOf(h); return out; }
MSABI void s_apply(void* self, void* msg, uint32_t flag) { need(msg == c.w.msg), val(kApply), val(which(self)), val(uint8_t(flag)); }
MSABI void s_1011100(void* o) { need(o == c.w.track), val(k1011100); }
MSABI void s_1010230(void* o, uint32_t a, uint32_t b) { need(o == c.w.track), val(k1010230), val(a), val(b); }
MSABI float s_gt(void* g, uint32_t z) { return need(g == c.w.graph), val(kGraphTime), val(z), c.gt; }
MSABI float s_gr(void* g, uint32_t z) { return need(g == c.w.graph), val(kGraphRate), val(z), c.gr; }
MSABI float s_129a670(void* self) { return val(k129a670), val(which(self)), c.fv; }
MSABI void s_wamCarry(void* wam, uint32_t z, float t, float b) { need(wam == c.w.wam), val(kWamCarry), val(z), val(t), val(b); }
MSABI bool s_button(void* cache, uint32_t hash, float a, float b, uint8_t x, uint8_t y) {
  need(cache == c.w.buttons);
  val(kButton), val(hash), val(a), val(b), val(x), val(y);
  return c.buttons[hash % 8];
}
MSABI uint32_t s_buttonHash(void*, uint32_t slot) { return val(kButtonHash), val(slot), c.buttonHash[slot & 1]; }
MSABI void s_wamEnd(void* o) { need(o == c.w.wamUser), val(kWamEnd); }
MSABI void s_wamCarry2(void* o, void* e, uint32_t loc, float v) { need(o == c.w.wamUser), val(kWamUserCarry), val(uint8_t(e == c.w.entity)), val(loc), val(v); }
MSABI uint32_t s_11606f0(void* loc) { return val(k11606f0), val(int(reinterpret_cast<uint8_t*>(loc) - c.w.proc[0])), c.locB * 7u; }
MSABI void s_vfD0(void* self, float dt) { val(kVfD0), val(which(self)), val(dt); }
MSABI void s_vfD8(void* self, float dt) { val(kVfD8), val(which(self)), val(dt); }
MSABI void s_vfF0(void* self) { val(kVfF0), val(which(self)); }
MSABI void s_vf108(void* self) { val(kVf108), val(which(self)); }
MSABI void s_initProc(void* self) { val(kInitProc), val(which(self)); }
MSABI void s_lookYaw(void* o, float lo, float hi) { need(o == c.w.look), val(kLookYaw), val(lo), val(hi); }
MSABI void s_lookPitch(void* o, float lo, float hi) { need(o == c.w.look), val(kLookPitch), val(lo), val(hi); }
MSABI void s_lookDone(void* o) { need(o == c.w.look), val(kLookDone); }
MSABI void s_exitBase(void* self) { val(kExitBase), val(which(self)); }
MSABI void s_vf138(void* self) { val(kVf138), val(which(self)); }
MSABI void s_objA8(void* o, uint32_t m) { need(o == c.w.objA8), val(kObjA8), val(m); }
MSABI void s_1161330(void* o, uint32_t v) { need(o == c.w.look), val(kObj1f8), val(uint8_t(v)); }
MSABI void s_28cb150(void* g, uint32_t z) { need(g == c.w.graph), val(kGraph28cb), val(z); }
MSABI void s_tag(void* g, uint32_t hash, uint32_t v) { need(g == c.w.graph), val(kGraphTag), val(hash), val(v); }
MSABI void s_release(void* h) { val(kRelease), val(int(reinterpret_cast<uint8_t*>(h) - c.w.proc[0])); }
MSABI bool s_vf160(void* self) { return val(kVf160), val(which(self)), c.vf160; }
MSABI void s_vf148(void* self, uint32_t i, uint32_t v) { val(kVf148), val(which(self)), val(i), val(uint8_t(v)); }
MSABI void s_32607f0(void* o) { need(o == c.w.obj318), val(kObj318), val(uint32_t(0)); }
MSABI void s_325e720(void* o, uint32_t hash, uint32_t z) { need(o == c.w.obj318), val(kObj318), val(hash), val(z); }
MSABI bool s_vf30(void* self) { return val(kVf30), val(which(self)), c.vf30; }
MSABI void s_camOff(void* o) { need(o == c.w.cam), val(kCamOff); }
MSABI void* s_post(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(*r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
  return c.w.postMsg;
}
MSABI uint32_t* s_1032210(void* mgr, uint32_t* out, uint32_t idx) { need(mgr == c.w.lineMgr), val(k1032210), val(uint8_t(idx)), *out = c.locA + (idx & 0xff) * 3; return out; }
MSABI void* s_vf48(void* o) { return val(kVf48), val(uint8_t(o == c.w.lineObj[1])), c.w.clsDummy[o == c.w.lineObj[1]]; }
MSABI bool s_isA(void* cls, const void* rva) { return val(kIsA), val(uint8_t(cls == c.w.clsDummy[1])), val(uint32_t(uint64_t(rva) - img())), c.isA[cls == c.w.clsDummy[1]]; }
MSABI void s_vf158(void* self, void* line) { val(kVf158), val(which(self)), val(uint8_t(line == c.w.lineObj[0] ? 1 : line == c.w.lineObj[1] ? 2 : 0)); }
MSABI void s_29ba570(void* mgr, uint32_t z) { need(mgr == c.w.lineMgr), val(k29ba570), val(z); }

// ---- the port's environment
struct Port final : AtProcEnv {
  uint32_t HeroId() override { return idOf(c.w.actor); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), id & 1 && c.hasEntity ? c.w.entity : nullptr; }
  const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(a + 0x88) > 0 ? 1 : 2)), val(cls);
    switch (cls) {
      case 0xae90a30: return c.hasMi ? c.w.mi : nullptr;
      case 0xc241da0: return c.hasShot ? c.w.shot : nullptr;
      case 0xb21e790: return c.hasWam ? c.w.wam : nullptr;
      case 0xb6b7610: return c.hasSturdy ? c.w.sturdy : nullptr;
      case 0xb6b8110: return c.hasMomentum ? c.w.momentum : nullptr;
      case 0xad6ec60: return c.hasShot ? c.w.shot : nullptr;
      case 0xaeadbc0: return c.hasPickup ? c.w.mi : nullptr;
      case 0xb21e980: return c.hasMgr ? c.w.lineMgr : nullptr;
      case 0xb21c410: return c.hasTrack ? c.w.track : nullptr;
    }
    need(false);
    return nullptr;
  }
  uint64_t MessageClass(const char* n) override { return val(kMsgClass), put_bytes(n, std::strlen(n) + 1), strId(n); }
  uint8_t* Graph() override { return c.hasGraph ? c.w.graph : nullptr; }
  void GraphTag(uint32_t hash, uint32_t v) override { val(kGraphTag), val(hash), val(v); }
  bool HasStance() override { return c.hasStance; }
  void ReleaseHandle(size_t off) override { val(kRelease), val(int(off)); }
  bool Vf6() override { return val(kVf30), val(0), c.vf30; }
  void CombatCameraOff() override { val(kCamOff); }
  // unused members of AndThrowEnv
  void BaseInit() override { need(false); }
  void BaseVf21() override { need(false); }
  uint32_t PerkYank(const uint8_t*, bool) override { need(false); return 0; }
  uint32_t PerkThrow(const uint8_t*, bool) override { need(false); return 0; }
  float PerkRate(const uint8_t*) override { need(false); return 0; }
  float PerkSpeed(const uint8_t*) override { need(false); return 0; }
  const uint8_t* HeroConfig() override { need(false); return nullptr; }
  uint8_t* PostMessage(uint32_t, uint32_t) override { need(false); return nullptr; }
  void Call12a76f0() override { need(false); }
  void Call12a6fe0() override { need(false); }
  void TailVf110() override { need(false); }
  void TailVf118() override { need(false); }
  void Tail129aa50() override { need(false); }
  void BaseExit(uint64_t) override { need(false); }
  bool HasPose() override { need(false); return false; }
  void PoseCall(uint32_t, uint32_t) override { need(false); }
  void SturdyOff(const uint8_t*) override { need(false); }
  const uint8_t* Cache228() override { need(false); return nullptr; }
  void Call10537b0() override { need(false); }
  const uint8_t* Call2be4170() override { need(false); return nullptr; }
  void Call2bd7490(const uint8_t*, uint32_t) override { need(false); }
  void StanceClear() override { need(false); }
  bool HasMover() override { need(false); return false; }
  void MoverClearBits(uint32_t) override { need(false); }
  void LocalBaseInit() override { need(false); }
  void Init420(uint8_t*) override { need(false); }
  bool ObjVf700() override { need(false); return false; }
  bool ObjVfC8(float) override { need(false); return false; }
  bool Call108ac00() override { need(false); return false; }
  bool ObjVfF8() override { need(false); return false; }
  uint32_t SelfVf88() override { need(false); return 0; }
  uint8_t SelfVf80() override { need(false); return 0; }
  bool ObjVf2a8(uint8_t, uint32_t, float) override { need(false); return false; }
  bool ObjVfB0() override { need(false); return false; }
  bool Transitions() override { need(false); return false; }
  void GraphTagUnused() {}
  // AtProcEnv
  void BaseEnter(const uint8_t* data) override { val(kBaseEnter), val(0), put_bytes(data, 0xb4); }
  void LocSetAttached(uint8_t side) override { val(kLocSetAtt), val(0x100), val(uint32_t(0)), val(side); }
  uint32_t LocId1160180() override { return val(kLoc1160180), val(0x100), val(uint8_t(1)), c.locA; }
  uint32_t LocEntity() override { return val(kLocEntity), val(0x100), c.locB; }
  uint32_t Call145fe00() override { return val(k145fe00), val(uint32_t(2)), c.v145; }
  void SturdyOn(const uint8_t*) override { val(kSturdy); }
  void MomentumOn(const uint8_t*, uint32_t t) override { val(kMomentum), val(t); }
  void StanceSet() override { val(kStanceA), val(kStanceB), val(uint32_t(0x200000)); }
  void MoverSetBits(uint32_t bits) override { put<uint32_t>(c.w.mover + 0x77c, ld<uint32_t>(c.w.mover + 0x77c) | bits); }
  void SelfVfA8() override { val(kVfA8), val(0); }
  void SelfVfB0() override { val(kVfB0), val(0); }
  uint8_t* LineEvent(size_t off) override {
    uint32_t h = ld<uint32_t>(c.w.proc[0] + off);
    val(kResolve), val(h);
    return resolve(h);
  }
  uint8_t LineEventQuery(uint8_t* loc, uint8_t idx) override {
    val(kLineQuery), val(int(loc - reinterpret_cast<uint8_t*>(c.w.lineObj[0]))), val(idx);
    return uint8_t(idx * 3 + 1 + c.locA);
  }
  void LineEventAttach(uint8_t* loc, uint8_t idx, uint8_t side) override { val(kLineAttach), val(int(loc - reinterpret_cast<uint8_t*>(c.w.lineObj[0]))), val(idx), val(side); }
  void RegisterHandler(uint32_t fn, uint64_t key) override {
    val(kRegister), val(0), val(fn), val(uint64_t(0)), val(uint32_t(0)), val(key), val(uint64_t(0)), val(uint32_t(0x10101));
  }
  uint64_t MsgClassOf(const void* msg) override { return ld<uint64_t>(static_cast<const uint8_t*>(msg)); }
  bool MsgLookup(const void* msg, uint32_t hash, uint32_t* idx) override {
    const uint8_t* p = lookupByte(hash);
    val(kLookup), val(ld<uint64_t>(static_cast<const uint8_t*>(msg))), val(hash);
    if (p) *idx = *p;
    return p != nullptr;
  }
  bool MsgRead(const void*, uint32_t idx, void* out, uint32_t size) override {
    val(kRead), val(idx), val(size);
    const bool ok = fakeRead(idx, static_cast<uint8_t*>(out), size);
    put_bytes(out, size);
    return ok;
  }
  bool MsgPresent(const void* msg, int32_t idx) override { return static_cast<const uint8_t*>(msg)[0x410 + idx] != 0; }
  void HandleInit(uint8_t* h) override { val(kHandleInit), std::memset(h, 0xee, 8); }
  uint32_t HandleId(const uint8_t* h) override { return val(kHandleId), val(ld<uint64_t>(h)), handleIdOf(h); }
  void StateMessageApply(AndThrowProc& p, const void*, uint8_t flag) override { val(kApply), val(which(p.b)), val(flag); }
  float GraphTime() override { return val(kGraphTime), val(uint32_t(0)), c.gt; }
  float GraphRate() override { return val(kGraphRate), val(uint32_t(0)), c.gr; }
  float Call129a670(AndThrowProc& p) override { return val(k129a670), val(which(p.b)), c.fv; }
  void WamCarry(const uint8_t*, float t, float b) override { val(kWamCarry), val(uint32_t(0)), val(t), val(b); }
  bool ButtonDown(uint32_t hash) override {
    val(kButton), val(hash), val(0.0f), val(-1.0f), val(uint8_t(1)), val(uint8_t(0));
    return c.buttons[hash % 8];
  }
  uint32_t ButtonHash(uint32_t slot) override { return val(kButtonHash), val(slot), c.buttonHash[slot & 1]; }
  void WamUserEnd() override { val(kWamEnd); }
  void WamUserCarry(const uint8_t* e, uint32_t loc, float v) override { val(kWamUserCarry), val(uint8_t(e == c.w.entity)), val(loc), val(v); }
  uint32_t LocId11606f0(AndThrowProc& p) override { return val(k11606f0), val(int(p.b - c.w.proc[0]) + 0x100), c.locB * 7u; }
  void SelfVfD0(AndThrowProc& p, float dt) override { val(kVfD0), val(which(p.b)), val(dt); }
  void SelfVfD8(AndThrowProc& p, float dt) override { val(kVfD8), val(which(p.b)), val(dt); }
  void SelfVfF0(AndThrowProc& p) override { val(kVfF0), val(which(p.b)); }
  void SelfVf108(AndThrowProc& p) override { val(kVf108), val(which(p.b)); }
  void InitProcessor() override { val(kInitProc), val(0); }
  void LookYaw(float lo, float hi) override { val(kLookYaw), val(lo), val(hi); }
  void LookPitch(float lo, float hi) override { val(kLookPitch), val(lo), val(hi); }
  void LookDone() override { val(kLookDone); }
  void ExitBase() override { val(kExitBase), val(0); }
  uint32_t LocEntityAt(size_t off) override { return val(kLocEntity), val(int(off)), c.locB; }
  void Call1011100(const uint8_t*) override { val(k1011100); }
  void Call1010230(const uint8_t*, uint32_t a, uint32_t b) override { val(k1010230), val(a), val(b); }
  void SelfVf138() override { val(kVf138), val(0); }
  bool HasObjA8() override { return c.hasObjA8; }
  void ObjA8Vf58(uint32_t m) override { val(kObjA8), val(m); }
  bool HasObj1f8() override { return c.hasObj1f8; }
  void Obj1f8Call1161330(uint8_t v) override { val(kObj1f8), val(v); }
  bool HasObj318() override { return c.hasObj318; }
  void Obj318End() override { val(kObj318), val(uint32_t(0)), val(kObj318), val(uint32_t(0x6c8e2082)), val(uint32_t(0)), val(kObj318), val(uint32_t(0x96811de1)), val(uint32_t(0)); }
  bool SelfVf160() override { return val(kVf160), val(0), c.vf160; }
  void SelfVf148(uint32_t i, uint8_t v) override { val(kVf148), val(0), val(i), val(v); }
  void GraphCall28cb150() override { val(kGraph28cb), val(uint32_t(0)); }
  uint8_t* PostBaseMessage(uint32_t key, uint32_t hero) override {
    val(kPost), val(key), val(hero), val(hero), val(uint32_t(1)), val(uint8_t(0)), val(uint64_t(0)), val(uint32_t(0)), val(uint8_t(0)), val(0.0f), val(0.0f), val(uint64_t(0)),
        val(uint64_t(0));
    return c.w.postMsg;
  }
  uint32_t LineEventHandle(const uint8_t*, uint8_t idx) override { return val(k1032210), val(idx), c.locA + uint32_t(idx) * 3; }
  bool HandleResolves(uint32_t h) override { val(kResolve), val(h); return resolve(h) != nullptr; }
  const void* HandleObject(uint32_t h) override { val(kResolve), val(h); return resolve(h); }
  const void* ObjClass(const void* o) override { val(kVf48), val(uint8_t(o == c.w.lineObj[1])); return c.w.clsDummy[o == c.w.lineObj[1]]; }
  bool IsA(const void* cls, uint32_t rva) override { val(kIsA), val(uint8_t(cls == c.w.clsDummy[1])), val(rva); return c.isA[cls == c.w.clsDummy[1]]; }
  void SelfVf158(const void* line) override { val(kVf158), val(0), val(uint8_t(line == c.w.lineObj[0] ? 1 : line == c.w.lineObj[1] ? 2 : 0)); }
  void Call29ba570(const uint8_t*) override { val(k29ba570), val(uint32_t(0)); }
};

__attribute__((noinline)) void poison(uint8_t v) {
  volatile uint8_t buf[0x3000];
  for (auto& b : buf) b = v;
  asm volatile("" ::"r"(buf) : "memory");
}
float rpos(Rng& r) { return float(int(r.next() % 4001) - 2000) * 0.01f; }
float rf(Rng& r) {
  switch (r.next() % 16) {
    case 0: return 0.0f;
    case 1: return -0.0f;
    case 2: return __builtin_bit_cast(float, uint32_t(0x7fc00000u | (r.next() & 0x3fffff)));
    case 3: return r.chance(50) ? INFINITY : -INFINITY;
    case 4: return 1e-5f * float(int(r.next() % 2001) - 1000);
    default: return rpos(r);
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 13000000;
  ts::Checker k{"state_web_yank_and_throw_proc_oracle"};
  Rng r(4711);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2},
      {0x12a4f70, (const void*)&s_baseEnter}, {0x1161030, (const void*)&s_1161030}, {0x1160180, (const void*)&s_loc1160180}, {0x11602a0, (const void*)&s_locEntity},
      {0x145fe00, (const void*)&s_145fe00}, {0x1595e50, (const void*)&s_sturdy}, {0x1598cc0, (const void*)&s_momentum}, {0xfbbe60, (const void*)&s_stanceA},
      {0xfb8c80, (const void*)&s_stanceB}, {0x29bd7b0, (const void*)&s_resolve}, {0x1160220, (const void*)&s_lineQuery},
      {0x29b9ef0, (const void*)&s_register}, {0x3505f00, (const void*)&s_msgClass}, {0x3093b20, (const void*)&s_lookup}, {0x35051c0, (const void*)&s_read},
      {0x34d2b30, (const void*)&s_handleInit}, {0x34d2e50, (const void*)&s_handleId}, {0x3674ba0, (const void*)&s_apply}, {0x1011100, (const void*)&s_1011100}, {0x1010230, (const void*)&s_1010230}, {0x28cc750, (const void*)&s_gt},
      {0x28cc700, (const void*)&s_gr}, {0x129a670, (const void*)&s_129a670}, {0x102f710, (const void*)&s_wamCarry}, {0x1056430, (const void*)&s_button},
      {0x381260, (const void*)&s_buttonHash}, {0x1047870, (const void*)&s_wamEnd}, {0x1047b30, (const void*)&s_wamCarry2}, {0x11606f0, (const void*)&s_11606f0},
      {0x119deb0, (const void*)&s_initProc}, {0x1160dd0, (const void*)&s_lookYaw}, {0x1160da0, (const void*)&s_lookPitch}, {0x1160dc0, (const void*)&s_lookDone},
      {0x3674a80, (const void*)&s_exitBase}, {0x1161330, (const void*)&s_1161330}, {0x28cb150, (const void*)&s_28cb150},
      {0x28ce990, (const void*)&s_tag}, {0x29bd730, (const void*)&s_release}, {0x32607f0, (const void*)&s_32607f0}, {0x325e720, (const void*)&s_325e720},
      {0x103c0f0, (const void*)&s_camOff}, {0x2a3eea0, (const void*)&s_post}, {0x1032210, (const void*)&s_1032210}, {0x29ba530, (const void*)&s_isA},
      {0x29ba570, (const void*)&s_29ba570},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.selfVt[0x30 / 8] = (const void*)&s_vf30, c.selfVt[0xa8 / 8] = (const void*)&s_vfA8, c.selfVt[0xb0 / 8] = (const void*)&s_vfB0, c.selfVt[0xd0 / 8] = (const void*)&s_vfD0;
  c.selfVt[0xd8 / 8] = (const void*)&s_vfD8, c.selfVt[0xf0 / 8] = (const void*)&s_vfF0, c.selfVt[0x108 / 8] = (const void*)&s_vf108, c.selfVt[0x138 / 8] = (const void*)&s_vf138;
  c.selfVt[0x148 / 8] = (const void*)&s_vf148, c.selfVt[0x158 / 8] = (const void*)&s_vf158, c.selfVt[0x160 / 8] = (const void*)&s_vf160;
  c.lineVt[0x48 / 8] = (const void*)&s_vf48;
  const void* a8Vt[0x20] = {};
  a8Vt[0x58 / 8] = (const void*)&s_objA8;
  AtProcGlobals g{};
  g.one = o.exe.ref<float>(0x52f5cb8), g.minusOne = o.exe.ref<float>(0x52f5cbc), g.quarterPi2 = o.exe.ref<float>(0x52f8518), g.carryScale = o.exe.ref<float>(0x5326004);
  g.minus180 = o.exe.ref<float>(0x5367d98), g.plus180 = o.exe.ref<float>(0x531efbc), g.minus90 = o.exe.ref<float>(0x531efdc), g.plus90 = o.exe.ref<float>(0x531efb8);
  g.handlerKey = o.exe.ref<uint64_t>(0xba4dab8);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x1298330);
  auto o_msg = o.fn<MSABI void (*)(void*, void*)>(0x12989c0);
  auto o_batch = o.fn<MSABI void (*)(void*, int, float)>(0x1299db0);
  auto o_step = o.fn<MSABI void (*)(void*, float)>(0x129b110);
  auto o_base = o.fn<MSABI void (*)(void*, float)>(0x12a7930);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x12a4ef0);
  auto o_look = o.fn<MSABI void (*)(void*)>(0x12a5990);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x12a57c0);
  auto o_emsg = o.fn<MSABI void (*)(void*)>(0x12a76f0);
  auto o_elines = o.fn<MSABI void (*)(void*)>(0x12a6fe0);
  auto o_bmsg = o.fn<MSABI void (*)(void*, void*)>(0x12a5930);
  auto o_bsetup = o.fn<MSABI void (*)(void*, void*, uint32_t)>(0x12a7530);
  auto o_blines = o.fn<MSABI void (*)(void*)>(0x12a7180);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"OnEnter 0x1298330", "vf15 0x12989c0", "batch 0x1299db0", "step 0x129b110", "step 0x12a7930",
                                "base init 0x12a4ef0", "base look 0x12a5990", "base exit 0x12a57c0", "entry 0x12a76f0", "entry 0x12a6fe0", "base msg 0x12a5930", "base setup 0x12a7530", "base lines 0x12a7180"};
  const uint64_t actionClass = strId("HeroStateWebYankAndThrowTargetAction");
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    for (int pi = 0; pi < kProcs; pi++) {
      uint8_t* p = w.proc[pi];
      put64(p, c.selfVt), put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache);
      p[0x25] = uint8_t(r.chance(60) ? 1 : r.next());
      put<float>(p + 0x18, r.chance(70) ? 1.0f : rpos(r));
      for (size_t off : {0x348u, 0x358u, 0x35cu, 0x360u, 0x374u}) put<float>(p + off, r.chance(85) ? float(int(r.next() % 600) - 100) * 0.01f : rf(r));
      if (r.chance(50)) put<uint32_t>(p + 0x290, uint32_t(r.next() % 4));
      else put<uint32_t>(p + 0x290, 0);
      p[0x2fc] = r.chance(85) ? uint8_t(r.next() % 4) : uint8_t(r.next());
      if (r.chance(40)) put<uint32_t>(p + 0x398, 0x13);
      if (r.chance(30)) put<uint32_t>(p + 0x144, 0);
      if (r.chance(30)) put<uint32_t>(p + 0x148, 0);
    }
    put<uint16_t>(w.actor + 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(w.entity + 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(w.mi + 0x88, r.chance(50) ? 0 : 1);
    c.hasTrack = r.chance(60), c.hasPickup = r.chance(40), c.salt = uint32_t(r.next()), c.hasEntity = r.chance(85), c.hasMi = r.chance(70), c.hasShot = r.chance(40), c.hasWam = r.chance(70), c.hasSturdy = r.chance(50), c.hasMomentum = r.chance(50);
    c.hasStance = r.chance(60), c.hasGraph = (i % 13 == 7) ? r.chance(80) : true, c.hasObjA8 = r.chance(60), c.hasObj1f8 = r.chance(60), c.hasObj318 = r.chance(60), c.hasMgr = r.chance(75);
    c.vf160 = r.chance(40), c.vf30 = r.chance(50), c.isA[0] = r.chance(60), c.isA[1] = r.chance(60);
    for (bool& b : c.readOk) b = r.chance(70);
    for (bool& b : c.buttons) b = r.chance(25);
    c.buttonHash[0] = uint32_t(r.next()), c.buttonHash[1] = uint32_t(r.next());
    c.locA = uint32_t(r.next()), c.locB = uint32_t(r.next()), c.v145 = uint32_t(r.next());
    c.gt = r.chance(80) ? float(int(r.next() % 600) - 100) * 0.01f : rf(r), c.gr = r.chance(80) ? rpos(r) : rf(r), c.fv = r.chance(80) ? rpos(r) : rf(r);
    for (uint8_t& b : c.idxBytes) b = uint8_t(r.next());
    put64(w.cache + 0x50, c.hasGraph ? static_cast<void*>(w.graph) : nullptr);
    put64(w.cache + 0x68, w.buttons);
    put64(w.cache + 0xa8, c.hasObjA8 ? static_cast<void*>(w.objA8) : nullptr);
    put64(w.objA8, a8Vt);
    put64(w.cache + 0xf8, w.mover);
    put64(w.cache + 0x110, w.cam);
    put64(w.cache + 0x128, w.wamUser);
    put64(w.cache + 0x1f0, c.hasStance ? static_cast<void*>(w.stance) : nullptr);
    put64(w.cache + 0x1f8, c.hasObj1f8 ? static_cast<void*>(w.look) : nullptr);
    put64(w.cache + 0x318, c.hasObj318 ? static_cast<void*>(w.obj318) : nullptr);
    if (!c.hasObj1f8) {  // 0x12a5990 reads [cache+0x1f8] unchecked
      put64(w.cache + 0x1f8, w.look);
      c.hasObj1f8 = true;
    }
    put64(w.lineObj[0], c.lineVt), put64(w.lineObj[1], c.lineVt);
    if (r.chance(60)) w.mi[0x2a9] = 0;
    put<uint32_t>(w.mi + 0x80, r.chance(70) ? uint32_t(r.next() % 4) : uint32_t(r.next()));
    put<uint32_t>(w.mi + 0x254, uint32_t(r.next()) | (r.chance(50) ? 1u : 0u));
    if (r.chance(50)) put<uint32_t>(w.data + 0x80, 0x13);
    if (r.chance(40)) put<uint32_t>(w.data + 0x64, 0x28320e0e);
    // the handler's message
    c.msgClass = r.chance(55) ? actionClass : r.next();
    put<uint64_t>(w.msg, c.msgClass);
    for (int q = 0; q < 0x120; q++) w.msg[0x40f + q] = r.chance(60);
    start = w;
    const int fn = i % 13;
    static const uint32_t kinds[] = {0x13, 0xd, 0x5c, 8, 0x12, 0};
    const uint32_t setupKind = r.chance(70) ? kinds[r.next() % 6] : uint32_t(r.next());
    uint8_t* setupEntity = r.chance(85) ? w.entity : nullptr;
    const int count = 1 + int(r.next() % 3);
    const float dt = r.chance(80) ? rpos(r) * 0.02f : rf(r);
    uint8_t* olist[kProcs + 1] = {w.proc[0], w.proc[1], w.proc[2], w.proc[0]};
    auto runOriginal = [&]() {
      switch (fn) {
        case 0: o_enter(w.proc[0], w.data); break;
        case 1: o_msg(w.proc[0], w.msg); break;
        case 2: o_batch(olist, count, dt); break;
        case 3: o_step(w.proc[0], dt); break;
        case 4: o_base(w.proc[0], dt); break;
        case 5: o_init(w.proc[0]); break;
        case 6: o_look(w.proc[0]); break;
        case 7: o_exit(w.proc[0]); break;
        case 8: o_emsg(w.proc[0]); break;
        case 9: o_elines(w.proc[0]); break;
        case 10: o_bmsg(w.proc[0], w.msg); break;
        case 11: o_bsetup(w.proc[0], setupEntity, setupKind); break;
        case 12: o_blines(w.proc[0]); break;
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
    AndThrowProc* wp[kProcs];
    for (int pi = 0; pi < kProcs; pi++) wp[pi] = reinterpret_cast<AndThrowProc*>(w.proc[pi]);
    switch (fn) {
      case 0: AtOnEnter(*wp[0], w.data, g, port); break;
      case 1: AtHandleMessage(*wp[0], w.msg, g, port); break;
      case 2: AtBatch(wp, count, dt, g, port); break;
      case 3: AtProcStep(*wp[0], dt, g, port); break;
      case 4: AtBaseStep(*wp[0], dt, port); break;
      case 5: WebYankBaseInit(*wp[0], port); break;
      case 6: WebYankBaseLook(*wp[0], g, port); break;
      case 7: WebYankBaseExit(*wp[0], port); break;
      case 8: WebYankEntryMessage(*wp[0], port); break;
      case 9: WebYankEntryLines(*wp[0], port); break;
      case 10: WebYankBaseMessage(*wp[0], w.msg, port); break;
      case 11: WebYankBaseSetup(*wp[0], setupEntity, setupKind, port); break;
      case 12: WebYankBaseLines(*wp[0], port); break;
    }
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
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
        std::fprintf(stderr, "case %d fn %d\n", i, fn);
        for (size_t q = 0; q + 4 <= a0.size(); q += 4)
          std::fprintf(stderr, "%03zx orig %08x port %08x%s\n", q, ld<uint32_t>(a0.data() + q), ld<uint32_t>(p.data() + q), ld<uint32_t>(a0.data() + q) != ld<uint32_t>(p.data() + q) ? "  <<<" : "");
        std::abort();
      }
      k.eq_bytes(p, a0, "engine calls", i);
    }
    taken += !c.log[0].empty();
  }
  std::fprintf(stderr, "%d cases, %d with engine calls\n", n, taken);
  return k.report();
}
