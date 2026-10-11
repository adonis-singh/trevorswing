// Oracle test of HeroStateWebYankBase's OnEnter 0x12a4f70 (port/state/web_yank_base_enter.cpp, msm2/state_web_yank_base_enter.h): the original from Spider-Man2.exe next to
// the port on random instance bytes, data, worlds and engine answers. Every engine call is a logging stub. The original runs twice with the stack poisoned 0x55 / 0xaa and only
// the bits both runs agree on are compared (world bytes and call logs). The target's transform record is always present: without it the original reads a thread-local static
// (gs:[0x58]), which does not exist in this process (the port uses the static's value, -1048576).
// Usage: state_web_yank_base_enter_oracle <recordings> <test set> [cases]   (cases = 3 x the cases of each function: OnEnter and its two registered handlers)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_base_enter.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t {
  kOnEnter = 1, kLocCopy, kLocTempA, kLocTempB, kLocSetA, kLocSetB, kLocEntity, kEntity, kFind, kActorPos, kLineList, kLineDone, kC10, kC40, kResolve, kA8, kSetF5c8, kHeroId, kPost,
  kShotA, kShotB, kShotAdd, kShotC, kShotD, kTrackSet, kHeroTrack, kObj318A, kObj318B, kFbb0a0, kFall, kFallB, kRegister, kShotE, kMsgReact, kLineSet,
};

struct World {
  alignas(16) uint8_t proc[0x3a0], data[0xb4], cache[0x330], actor[0x100], actorTrans[0x40], entity[0x100], entTrans[0x40], pos[16], look[0x20], objA8[0x20], mover[0x800], o318[0x20],
      track[0x40], trackHero[0x40], shot[0x40], c24[0x80], lineObj[2][0x100], c10[2][0x20], shotComp[0x40], fallObj[0x20], fb[0x40], msg[0x200];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0;
  const void* a8Vt[0x20] = {};
  bool hasEntity, hasShot, hasTrack, hasHeroTrack, hasC24, hasLine, hasObj318;
  uint32_t salt;
  int count;
  uint32_t lh[2];
  uint8_t c40[2];
  bool msgReact;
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
int off(const void* p) { return int(static_cast<const uint8_t*>(p) - c.w.proc); }  // into the instance; -0x... elsewhere: only compared as numbers
uint32_t handleFor(uint32_t o) { return (o * 2654435761u) ^ c.salt; }
uint8_t* entityFor(uint32_t id) { return id & 1 && c.hasEntity ? c.w.entity : nullptr; }
uint8_t* lineFor(uint32_t h) { return h % 3 != 0 && c.hasLine ? c.w.lineObj[h & 1] : nullptr; }
uint8_t* compFor(uint32_t cls, bool hero) {
  switch (cls) {
    case 0xad6ec60: return c.hasShot ? c.w.shot : nullptr;
    case 0xb21c410: return c.hasTrack ? c.w.track : nullptr;
    case 0xc24ffc0: return c.hasC24 ? c.w.c24 : nullptr;
    case 0xb21c650: return hero && c.hasHeroTrack ? c.w.trackHero : nullptr;
  }
  need(false);
  return nullptr;
}

MSABI void s_onEnter(void* self, void* data) { need(self == c.w.proc && data == c.w.data), val(kOnEnter), put_bytes(data, 0xb4); }
MSABI void s_locCopy(void* dst, void* src) { val(kLocCopy), val(off(dst)), val(src == c.w.data + 0x24 ? int(0x10000) : off(src)); }
MSABI void s_locTempA(void*) { val(kLocTempA); }
MSABI void s_locTempB(void*) { val(kLocTempB); }
MSABI void s_locSetA(void* loc, uint32_t v) { val(kLocSetA), val(off(loc)), val(v); }
MSABI void s_locSetB(void* loc, uint32_t v) { val(kLocSetB), val(off(loc)), val(uint8_t(v)); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t*) {
  static uint32_t r;
  return val(kLocEntity), val(off(loc)), r = handleFor(uint32_t(off(loc))), &r;
}
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
void* find(uint32_t path, const void* cls, const void* owner) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(path), val(r);
  return compFor(r, owner == c.w.actor);
}
MSABI void* s_find1(void* o, const void* cls) { return find(1, cls, o == c.w.actor + 0x80 ? c.w.actor : o); }
MSABI void* s_find2(void* o, const void* cls) { return find(2, cls, o == c.w.actor + 0x58 ? c.w.actor : o); }
MSABI const float* s_actorPos(void* self) { return need(self == c.w.proc), val(kActorPos), reinterpret_cast<float*>(c.w.pos); }
MSABI void s_lineList(void* o, uint32_t* out) {
  need(o == c.w.look);
  val(kLineList);
  out[0] = c.lh[0], out[1] = c.lh[1], out[2] = uint32_t(c.count);
}
MSABI void s_lineDone(void* o) { need(o == c.w.look), val(kLineDone); }
MSABI void* s_c10(void* o, uint32_t i) { return need(o == c.w.look), val(kC10), val(i), c.w.c10[i & 1]; }
MSABI uint32_t s_c40(void* o, uint32_t a, uint32_t b) { return need(o == c.w.look), val(kC40), val(a), val(uint8_t(b)), c.c40[b & 1]; }
MSABI void* s_resolve(const uint32_t* h) { return val(kResolve), val(*h), lineFor(*h); }
MSABI void s_a8(void* o, uint32_t m) { need(o == c.w.objA8), val(kA8), val(m); }
MSABI void s_setF5c8(void* m, float a, float b, float cc) { need(m == c.w.mover), val(kSetF5c8), val(a), val(b), val(cc); }
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return val(kHeroId), *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void s_post(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(*r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
}
// the damage component: the descriptor is built by 0x3b2d190 / 0x3b39360, completed by the code and handed to 0x28a42c0 (its bytes are logged there)
MSABI void s_shotA(uint8_t* d) { val(kShotA), std::memset(d, 0x11, 0x50); }
MSABI void s_shotB(uint8_t* d) { val(kShotB), std::memset(d + 0x8, 0x22, 0x20); }
MSABI void* s_addComp(void* ent, const void* cls, const uint8_t* d) {
  need(ent == c.w.entity && uint32_t(uint64_t(cls) - img()) == 0xc2164f0);
  val(kShotAdd), put_bytes(d, 0x54);
  return c.w.shotComp;
}
MSABI void s_shotC(uint8_t* d) { val(kShotC), (void)d; }
MSABI void s_shotD(uint8_t* d) { val(kShotD), (void)d; }
MSABI void s_trackSet(void* t, uint32_t v) { need(t == c.w.track), val(kTrackSet), val(v); }
MSABI void s_heroTrack(void* t) { need(t == c.w.trackHero), val(kHeroTrack); }
MSABI void s_obj318A(void* o) { need(o == c.w.o318), val(kObj318A); }
MSABI void s_obj318B(void* o, uint32_t hash, uint32_t r8, uint32_t r9, uint8_t b, float f1, float f2, uint32_t z) {
  need(o == c.w.o318);
  val(kObj318B), val(hash), val(r8), val(uint8_t(r9)), val(b), val(f1), val(f2), val(z);  // r9 is set as r9b only
}
MSABI void s_fbb0a0(void* o) { need(o == c.w.fb), val(kFbb0a0); }
MSABI void s_fall(void* t, uint32_t a, uint32_t b, uint32_t cc) { need(t == c.w.fallObj), val(kFall), val(a), val(b), val(cc); }
MSABI void s_fallB(void* t) { need(t == c.w.fallObj), val(kFallB); }
MSABI void s_register(void* self, uint8_t* d) {
  need(self == c.w.proc);
  val(kRegister), val(uint32_t(ld<uint64_t>(d) - img())), val(ld<uint64_t>(d + 8)), val(ld<uint32_t>(d + 0x10)), val(ld<uint64_t>(d + 0x18)), val(ld<uint64_t>(d + 0x20)),
      val(ld<uint32_t>(d + 0x28));
}
MSABI void s_stateEnter(void* self, void* data) { s_onEnter(self, data); }
MSABI bool s_msgReact(void* msg) { return need(msg == c.w.msg), val(kMsgReact), c.msgReact; }
MSABI void s_lineSet(void* o, uint32_t v) { val(kLineSet), val(uint8_t(o == c.w.lineObj[1])), val(uint8_t(v)); }

struct Port final : WybEnv {
  void StateOnEnter(AndThrowProc&, const uint8_t* data) override { val(kOnEnter), put_bytes(data, 0xb4); }
  void LocCopy(uint8_t* dst, const uint8_t* src) override { val(kLocCopy), val(off(dst)), val(src == c.w.data + 0x24 ? int(0x10000) : off(src)); }
  void LocTemp() override { val(kLocTempA), val(kLocTempB); }
  void LocSetA(uint8_t* loc, uint32_t v) override { val(kLocSetA), val(off(loc)), val(v); }
  void LocSetB(uint8_t* loc, uint8_t v) override { val(kLocSetB), val(off(loc)), val(v); }
  uint32_t LocEntityAt(size_t o) override { return val(kLocEntity), val(int(o)), handleFor(uint32_t(o)); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* e, uint32_t cls) override {
    val(kFind), val(uint32_t(ld<uint16_t>(e + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(cls, e == c.w.actor);
  }
  const uint8_t* Transform(const uint8_t* e) override { return ld<const uint8_t*>(e); }
  Vec3 ActorPosition(AndThrowProc&) override {
    val(kActorPos);
    Vec3 v;
    std::memcpy(&v, c.w.pos, 12);
    return v;
  }
  const uint8_t* ActorTransform(AndThrowProc&) override {
    const uint8_t* t = ld<const uint8_t*>(c.w.actor);
    return t ? t : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
  }
  void LineList(WybLineList& out) override {
    val(kLineList), val(kLineDone);
    out.handle[0] = c.lh[0], out.handle[1] = c.lh[1], out.count = c.count;
  }
  const uint8_t* ObjC10(uint32_t i) override { return val(kC10), val(i), c.w.c10[i & 1]; }
  uint8_t ObjC40(uint32_t a, uint32_t b) override { return val(kC40), val(a), val(uint8_t(b)), c.c40[b & 1]; }
  const uint8_t* HandleObject(uint32_t h) override { return val(kResolve), val(h), lineFor(h); }
  void ObjA8Vf50(uint32_t m) override { val(kA8), val(m); }
  void MoverSetF5c8(float a, float b, float cc) override { val(kSetF5c8), val(a), val(b), val(cc); }
  uint32_t HeroId(AndThrowProc&) override { return val(kHeroId), idOf(c.w.actor); }
  void PostEntityMessage(uint32_t hero, uint32_t id) override {
    val(kPost), val(uint32_t(0xf465e05f)), val(hero), val(id), val(uint32_t(1)), val(uint8_t(0)), val(uint64_t(0)), val(uint32_t(0)), val(uint8_t(0)), val(0.0f), val(0.0f),
        val(uint64_t(0)), val(uint64_t(0));
  }
  uint32_t AddShotComponent(const uint8_t*) override {
    // the descriptor as the code leaves it after 0x3b2d190 / 0x3b39360: bytes 0x11 / 0x22 from the stubs, then flags |= 4 at +8 and +0x18 (qwords) and the float 1.0 at +0x50
    uint8_t d[0x58];
    std::memset(d, 0x11, 0x50);
    std::memset(d + 0x8, 0x22, 0x20);
    val(kShotA), val(kShotB);
    put<uint64_t>(d + 8, ld<uint64_t>(d + 8) | 4), put<uint64_t>(d + 0x18, ld<uint64_t>(d + 0x18) | 4), put<float>(d + 0x50, 1.0f);
    val(kShotAdd), put_bytes(d, 0x54);
    val(kShotC), val(kShotD);
    return ld<uint32_t>(c.w.shotComp + 0x1c);
  }
  void TrackerSet(const uint8_t*, uint32_t v) override { val(kTrackSet), val(v); }
  void HeroTrackingOn(const uint8_t*) override { val(kHeroTrack); }
  float MoverF6dc() override { return ld<float>(c.w.mover + 0x6dc); }
  bool HasObj318() override { return c.hasObj318; }
  void Obj318Enter(float delay) override {
    val(kObj318A);
    val(kObj318B), val(uint32_t(0x6c8e2082)), val(uint32_t(1)), val(uint8_t(1)), val(uint8_t(0)), val(delay), val(delay), val(uint32_t(0));
    val(kObj318B), val(uint32_t(0x96811de1)), val(uint32_t(1)), val(uint8_t(1)), val(uint8_t(0)), val(delay), val(delay), val(uint32_t(0));
  }
  void Call_fbb0a0() override { val(kFbb0a0); }
  void TrackerFallMode() override { val(kFall), val(uint32_t(0)), val(uint32_t(0)), val(uint32_t(0)), val(kFallB); }
  void RegisterHandler(uint32_t fn, uint64_t key) override {
    val(kRegister), val(fn), val(uint64_t(0)), val(uint32_t(0)), val(key), val(uint64_t(0)), val(uint32_t(0x10101));
  }
  bool MsgIsReact(const uint8_t*) override { return val(kMsgReact), c.msgReact; }
  void LineEventSet(const void* o, uint8_t v) override { val(kLineSet), val(uint8_t(o == c.w.lineObj[1])), val(v); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 2000000;
  ts::Checker k{"state_web_yank_base_enter_oracle"};
  Rng r(31);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)&s_stateEnter}, {0x115f9b0, (const void*)&s_locCopy}, {0x34d2b30, (const void*)&s_locTempA}, {0x1160d50, (const void*)&s_locTempB},
      {0x11610d0, (const void*)&s_locSetA}, {0x1161130, (const void*)&s_locSetB}, {0x11602a0, (const void*)&s_locEntity}, {0x28a8970, (const void*)&s_entity},
      {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2}, {0x29ba760, (const void*)&s_actorPos}, {0x1160240, (const void*)&s_lineList},
      {0x115f8b0, (const void*)&s_lineDone}, {0x1160c10, (const void*)&s_c10}, {0x1160c40, (const void*)&s_c40}, {0x29bd7b0, (const void*)&s_resolve},
      {0x3514e50, (const void*)&s_setF5c8}, {0x29ba730, (const void*)&s_heroId}, {0x2a3f080, (const void*)&s_post}, {0x3b2d190, (const void*)&s_shotA},
      {0x3b39360, (const void*)&s_shotB}, {0x28a42c0, (const void*)&s_addComp}, {0x3b36b60, (const void*)&s_shotC}, {0x3b2e580, (const void*)&s_shotD},
      {0x1010720, (const void*)&s_trackSet}, {0x1013280, (const void*)&s_heroTrack}, {0x3260850, (const void*)&s_obj318A}, {0x325e780, (const void*)&s_obj318B},
      {0xfbb0a0, (const void*)&s_fbb0a0}, {0xf329f0, (const void*)&s_fall}, {0xf32b40, (const void*)&s_fallB}, {0x29b9ef0, (const void*)&s_register}, {0x3258280, (const void*)&s_msgReact}, {0x10352c0, (const void*)&s_lineSet},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.a8Vt[0x50 / 8] = (const void*)&s_a8;
  WybGlobals g{};
  g.minusTen = o.exe.ref<float>(0x532ae04), g.fourPi = o.exe.ref<float>(0x53655e0), g.shotDelay = o.exe.ref<float>(0x52fa0d8);
  o.exe.ref<uint64_t>(0xba45ee0) = 0x1111aaaa2222bbbbull, o.exe.ref<uint64_t>(0xba802f8) = 0x3333cccc4444ddddull;  // set at startup in the game
  g.key1 = o.exe.ref<uint64_t>(0xba45ee0), g.key2 = o.exe.ref<uint64_t>(0xba802f8);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x12a4f70);
  auto o_react = o.fn<MSABI void (*)(void*, void*)>(0x12a73d0);
  auto o_line = o.fn<MSABI void (*)(void*, void*)>(0x12a7420);
  static Port port;
  static World start, want[2];
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    uint8_t* p = w.proc;
    c.hasEntity = r.chance(85), c.hasShot = r.chance(50), c.hasTrack = r.chance(60), c.hasHeroTrack = r.chance(60), c.hasC24 = r.chance(60), c.hasLine = r.chance(75), c.hasObj318 = r.chance(60);
    c.salt = uint32_t(r.next()), c.count = r.chance(25) ? 0 : int(r.next() % 3), c.lh[0] = uint32_t(r.next()), c.lh[1] = uint32_t(r.next());
    c.c40[0] = uint8_t(r.next() & 3), c.c40[1] = uint8_t(r.next() & 3);
    put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache);
    put64(w.cache + 0x1f8, w.look), put64(w.cache + 0xa8, w.objA8), put64(w.cache + 0xf8, w.mover), put64(w.cache + 0x318, c.hasObj318 ? static_cast<void*>(w.o318) : nullptr);
    put64(w.cache + 0x1f0, w.fb), put64(w.cache + 0x250, w.fallObj), put64(w.objA8, c.a8Vt);
    put64(w.actor, r.chance(70) ? static_cast<void*>(w.actorTrans) : nullptr);
    put<uint16_t>(w.actor + 0x88, r.chance(50) ? 0 : 1), put<uint16_t>(w.entity + 0x88, r.chance(50) ? 0 : 1);
    put<uint16_t>(w.entity + 0x8, uint16_t(r.next())), put<uint32_t>(w.entity + 0xc, uint32_t(r.next()));
    put64(w.entity, w.entTrans);
    for (size_t q : {0x30u, 0x34u, 0x38u}) put<float>(w.entTrans + q, r.chance(25) ? 0.0f : rf(r));
    for (int q = 0; q < 3; q++) put<float>(w.pos + q * 4, r.chance(15) ? ld<float>(w.entTrans + 0x30 + q * 4) : rf(r));
    put<float>(w.mover + 0x6dc, r.chance(50) ? 0.0f : rf(r));
    for (int q = 0; q < 2; q++) put<int32_t>(w.lineObj[q] + 0xb8, r.chance(60) ? 1 : int32_t(r.next()));
    put<uint32_t>(w.shotComp + 0x1c, uint32_t(r.next()));
    w.data[0x7c] = uint8_t(r.next() % 7);  // the entry copies at most 4 more locations; the array holds 7 lines
    if (r.chance(30)) w.c24[0x4c] &= 0x7f;
    if (r.chance(30)) put<uint32_t>(w.data + 0x64, 0);
    if (r.chance(50)) put<uint32_t>(p + 0x140, 0), put<uint32_t>(p + 0x190, 0), put<uint32_t>(p + 0x1e0, 0), put<uint32_t>(p + 0x230, 0), put<uint32_t>(p + 0x280, 0);
    put<uint32_t>(p + 0x290, uint32_t(r.next() % 6));
    c.msgReact = r.chance(50);
    put<uint32_t>(w.msg + 0x138, r.chance(80) ? uint32_t(r.next() % 3) : uint32_t(r.next()));
    const int fn = i % 3;
    start = w;
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run;
      poison(run ? 0xaa : 0x55);
      if (fn == 0) o_enter(p, w.data);
      else if (fn == 1) o_react(p, w.msg);
      else o_line(p, w.msg);
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2;
    AndThrowProc& wp = *reinterpret_cast<AndThrowProc*>(w.proc);
    if (fn == 0) WebYankBaseOnEnter(wp, w.data, g, port);
    else if (fn == 1) WebYankBaseOnReact(wp, w.msg, port);
    else WebYankBaseOnLineEvent(wp, w.msg, port);
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, fn == 0 ? "OnEnter 0x12a4f70" : fn == 1 ? "handler 0x12a73d0" : "handler 0x12a7420", i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      if (std::getenv("TRACE")) {
        std::fprintf(stderr, "case %d sizes %zu %zu %zu\n", i, c.log[0].size(), c.log[1].size(), c.log[2].size());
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
        std::fprintf(stderr, "case %d\n", i);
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
