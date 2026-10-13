// Oracle test of HeroStateWebYankBaseLocal's vf10 0x12a79b0, vf11 0x12a7a40 and vf13 0x12a7f10 (port/state/web_yank_local_base.cpp,
// msm2/state_web_yank_local_base.h): the originals from Spider-Man2.exe next to the port on random instance bytes, worlds and engine answers. Every engine
// call is a logging stub. The original runs twice with the stack poisoned 0x55 / 0xaa and only the bits both runs agree on are compared (world bytes and call
// logs). The entity's transform record is always present: without it the original reads a thread-local static (gs:[0x58]), which does not exist in this
// process (the port uses the static's value, -1048576, for it: not exercised).
// Usage: state_web_yank_local_base_oracle <recordings> <test set> [cases]   (cases = 3 x the cases of each function)
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_local_base.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t {
  kInitDriver = 1, kInitObj, kMsgClass, kDriverEnter, kLocCopy, kLocTempA, kLocTempB, kLocSetA, kLocSetB, kLocEntity, kEntity, kActorPos, kAfa480, kAfa4a0, kLockHold,
  kLockRelease, kDriverExit, kHeroId, kPost,
};

struct World {
  alignas(16) uint8_t local[0x438], data[0xb4], cache[0x330], actor[0x100], actorTrans[0x40], entity[0x100], entTrans[0x40], pos[16], o160[0x100], o188[0x100], o1b8[0x100],
      o208[0x100], lock[0x20];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0;
  bool hasEntity;
  uint32_t salt;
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
// an offset into the Local, or into the data block (marked by 0x10000), or a code for the other objects
int off(const void* p) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  if (b >= c.w.local && b < c.w.local + sizeof c.w.local) return int(b - c.w.local);
  if (b >= c.w.data && b < c.w.data + sizeof c.w.data) return 0x10000 + int(b - c.w.data);
  return -1;
}
uint32_t handleFor(uint32_t o) { return (o * 2654435761u) ^ c.salt; }
uint8_t* entityFor(uint32_t id) { return id & 1 && c.hasEntity ? c.w.entity : nullptr; }

MSABI void s_initDriver(void* self) { need(self == c.w.local), val(kInitDriver); }
MSABI void s_initObj(void* o) { val(kInitObj), val(off(o)); }
MSABI uint64_t s_msgClass(const char* n) {
  uint64_t h = 1469598103934665603ull;
  val(kMsgClass), put_bytes(n, std::strlen(n) + 1);
  for (const char* s = n; *s; ++s) h = (h ^ uint8_t(*s)) * 1099511628211ull;
  return h;
}
MSABI void s_driverEnter(void* self, void* data) { need(self == c.w.local), val(kDriverEnter), put_bytes(data, 0xb4); }
MSABI void s_locCopy(void* dst, void* src) { val(kLocCopy), val(off(dst)), val(off(src)); }
MSABI void s_locTempA(void*) { val(kLocTempA); }
MSABI void s_locTempB(void*) { val(kLocTempB); }
MSABI void s_locSetA(void* loc, uint32_t v) { val(kLocSetA), val(off(loc)), val(v); }
MSABI void s_locSetB(void* loc, uint32_t v) { val(kLocSetB), val(off(loc)), val(uint8_t(v)); }
MSABI uint32_t* s_locEntity(void* loc, uint32_t*) {
  static uint32_t r;
  return val(kLocEntity), val(off(loc)), r = handleFor(uint32_t(off(loc))), &r;
}
MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
MSABI const float* s_actorPos(void* self) { return need(self == c.w.local), val(kActorPos), reinterpret_cast<float*>(c.w.pos); }
MSABI void s_afa480(void* a) { need(a == c.w.actor), val(kAfa480); }
MSABI void s_afa4a0(void* a) { need(a == c.w.actor), val(kAfa4a0); }
MSABI void s_lockHold(void* lock, void* ent, uint32_t m, float f4, float f5, uint32_t six) {
  need(lock == c.w.lock && ent == c.w.entity);
  val(kLockHold), val(m), val(f4), val(f5), val(six);
}
MSABI void s_lockRelease(void* lock, uint32_t z) { need(lock == c.w.lock), val(kLockRelease), val(z); }
MSABI void s_driverExit(void* self) { need(self == c.w.local), val(kDriverExit); }
MSABI uint32_t* s_heroId(uint8_t* self, uint32_t* out) { return val(kHeroId), *out = idOf(ld<const uint8_t*>(self + 0x10)), out; }
MSABI void s_post(void*, uint32_t key, uint32_t hero, const uint32_t* r9, uint32_t a, uint8_t b, uint64_t d, uint32_t e, uint8_t f, float g, float h, uint64_t i, uint64_t j) {
  val(kPost), val(key), val(hero), val(*r9), val(a), val(b), val(d), val(e), val(f), val(g), val(h), val(i), val(j);
}

struct Port final : WylEnv {
  void InitDriver(AndThrowLocal&) override { val(kInitDriver); }
  void InitObject(uint8_t* o) override { val(kInitObj), val(off(o)); }
  uint64_t MessageClass(const char* n) override { return s_msgClass(n); }
  void DriverEnter(AndThrowLocal&, const uint8_t* data) override { val(kDriverEnter), put_bytes(data, 0xb4); }
  void LocCopy(uint8_t* dst, const uint8_t* src) override { val(kLocCopy), val(off(dst)), val(off(src)); }
  void LocTemp() override { val(kLocTempA), val(kLocTempB); }
  void LocSetA(uint8_t* loc, uint32_t v) override { val(kLocSetA), val(off(loc)), val(v); }
  void LocSetB(uint8_t* loc, uint8_t v) override { val(kLocSetB), val(off(loc)), val(v); }
  uint32_t LocEntityAt(size_t o) override { return val(kLocEntity), val(int(o)), handleFor(uint32_t(o)); }
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* Transform(const uint8_t* e) override { return ld<const uint8_t*>(e); }
  Vec3 ActorPosition(AndThrowLocal&) override {
    val(kActorPos);
    Vec3 v;
    std::memcpy(&v, c.w.pos, 12);
    return v;
  }
  const uint8_t* ActorTransform(AndThrowLocal&) override {
    const uint8_t* t = ld<const uint8_t*>(c.w.actor);
    return t ? t : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
  }
  uint8_t* WamObj208() override { return ld<uint8_t*>(c.w.cache + 0x208); }
  uint8_t* Obj188() override { return ld<uint8_t*>(c.w.cache + 0x188); }
  uint8_t* Obj160() override { return ld<uint8_t*>(c.w.cache + 0x160); }
  uint8_t* Obj1b8() override { return ld<uint8_t*>(c.w.cache + 0x1b8); }
  void Call_afa480(AndThrowLocal&) override { val(kAfa480); }
  void Call_afa4a0(AndThrowLocal&) override { val(kAfa4a0); }
  void LockHold(const uint8_t*) override { val(kLockHold), val(uint32_t(0x10000)), val(-1.0f), val(-1.0f), val(uint32_t(4)); }
  bool HasLock() override { return ld<const uint8_t*>(c.w.cache + 0x1a8) != nullptr; }
  void LockRelease() override { val(kLockRelease), val(uint32_t(0)); }
  void DriverExit(AndThrowLocal&) override { val(kDriverExit); }
  uint32_t HeroId(AndThrowLocal&) override { return val(kHeroId), idOf(c.w.actor); }
  void PostEntityMessage(uint32_t hero, uint32_t id) override {
    val(kPost), val(uint32_t(0x620097db)), val(hero), val(id), val(uint32_t(1)), val(uint8_t(0)), val(uint64_t(0)), val(uint32_t(0)), val(uint8_t(0)), val(0.0f), val(0.0f),
        val(uint64_t(0)), val(uint64_t(0));
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 3000000;
  ts::Checker k{"state_web_yank_local_base_oracle"};
  Rng r(77);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119f2a0, (const void*)&s_initDriver}, {0x1465bc0, (const void*)&s_initObj}, {0x3505f00, (const void*)&s_msgClass}, {0x3678b70, (const void*)&s_driverEnter},
      {0x115f9b0, (const void*)&s_locCopy}, {0x34d2b30, (const void*)&s_locTempA}, {0x1160d50, (const void*)&s_locTempB}, {0x11610d0, (const void*)&s_locSetA},
      {0x1161130, (const void*)&s_locSetB}, {0x11602a0, (const void*)&s_locEntity}, {0x28a8970, (const void*)&s_entity}, {0x29ba760, (const void*)&s_actorPos},
      {0xafa480, (const void*)&s_afa480}, {0xafa4a0, (const void*)&s_afa4a0}, {0xf272a0, (const void*)&s_lockHold}, {0xf26f10, (const void*)&s_lockRelease},
      {0x119f330, (const void*)&s_driverExit}, {0x29ba730, (const void*)&s_heroId}, {0x2a3f080, (const void*)&s_post},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x12a79b0);
  auto o_enter = o.fn<MSABI void (*)(void*, void*)>(0x12a7a40);
  auto o_exit = o.fn<MSABI void (*)(void*)>(0x12a7f10);
  static Port port;
  static World start, want[2];
  static const char* names[] = {"init 0x12a79b0", "OnEnter 0x12a7a40", "OnExit 0x12a7f10"};
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    const int fn = i % 3;
    uint8_t* l = w.local;
    c.hasEntity = r.chance(85), c.salt = uint32_t(r.next());
    put64(l + 0x10, w.actor), put64(l + 0x128, w.cache);
    put64(w.actor, r.chance(70) ? static_cast<void*>(w.actorTrans) : nullptr);
    put<uint16_t>(w.entity + 0x8, uint16_t(r.next())), put<uint32_t>(w.entity + 0xc, uint32_t(r.next()));
    put64(w.entity, w.entTrans);
    for (size_t q : {0x30u, 0x34u, 0x38u}) put<float>(w.entTrans + q, r.chance(25) ? 0.0f : rf(r));
    for (int q = 0; q < 3; q++) put<float>(w.pos + q * 4, r.chance(15) ? ld<float>(w.entTrans + 0x30 + q * 4) : rf(r));
    const bool nulls = fn == 2;  // the exit tests the cache's objects, the entry does not
    put64(w.cache + 0x160, nulls && r.chance(30) ? nullptr : static_cast<void*>(w.o160));
    put64(w.cache + 0x188, nulls && r.chance(30) ? nullptr : static_cast<void*>(w.o188));
    put64(w.cache + 0x1a8, nulls && r.chance(30) ? nullptr : static_cast<void*>(w.lock));
    put64(w.cache + 0x1b8, nulls && r.chance(30) ? nullptr : static_cast<void*>(w.o1b8));
    put64(w.cache + 0x208, nulls && r.chance(30) ? nullptr : static_cast<void*>(w.o208));
    l[0x380] = uint8_t(r.next() & 1), l[0x382] = uint8_t(r.next() & 1);
    put<uint32_t>(l + 0x340, uint32_t(r.next() % 9));  // the Local holds at most 8 locations (the entry makes data +0x7c + 1 of them)
    w.data[0x7c] = uint8_t(r.next() % 9);  // the entry copies at most 7 more locations (the loop stops at 7)
    start = w;
    auto runOriginal = [&]() {
      switch (fn) {
        case 0: o_init(l); break;
        case 1: o_enter(l, w.data); break;
        case 2: o_exit(l); break;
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
    AndThrowLocal& wl = *reinterpret_cast<AndThrowLocal*>(w.local);
    switch (fn) {
      case 0: WylInit(wl, port); break;
      case 1: WylOnEnter(wl, w.data, port); break;
      case 2: WylOnExit(wl, port); break;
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
