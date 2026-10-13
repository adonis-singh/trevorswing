// Oracle test of the Web Whip's fly back modifier (port/state/web_yank_flyback_mod.cpp, msm2/state_web_yank_flyback_mod.h): 0x129a0f0 from Spider-Man2.exe next to the port on
// random instance bytes, spin entries, components and engine answers. Every engine call is a logging stub. The original runs twice with the stack poisoned 0x55 / 0xaa and only
// the bits both runs agree on are compared (world bytes and call logs).
// Usage: state_web_yank_flyback_mod_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "at_oracle_util.h"
#include "msm2/state_web_yank_flyback_mod.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;
using namespace atorc;

#define MSABI __attribute__((ms_abi))

namespace {

enum Call : uint32_t { kEntity = 1, kFind, kCfg, kEntry, kDestroy, kAdd, kPerk };

struct World {
  alignas(16) uint8_t proc[0x3a0], cache[0x330], actor[0x100], ent[0x100], forced[0x80], oldMod[0x80], perk[0x40], newComp[0x80], cfg[0xe00], elems[16][0x18], cfgToken[8];
};
struct Ctx {
  World w;
  std::vector<uint8_t> log[3];
  int run = 0;
  bool hasEnt, hasForced, hasOld, hasPerk;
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
uint32_t handleFor(uint32_t) { return 0; }
uint8_t* entityFor(uint32_t id) { return (id & 0xf) == 0xf || !c.hasEnt ? nullptr : c.w.ent; }
uint8_t compCode(const void* p) { return p == c.w.forced ? 1 : p == c.w.oldMod ? 2 : p == c.w.perk ? 3 : p == c.w.newComp ? 4 : p ? 9 : 0; }
int actorCode(const void* a) { return a == c.w.ent ? 1 : a == c.w.actor ? 2 : a ? 9 : 0; }
uint8_t* compFor(const void* actor, uint32_t cls) {
  switch (cls) {
    case 0xb23fe80: return actor == c.w.ent && c.hasForced ? c.w.forced : nullptr;
    case 0xb2624b0: return actor == c.w.ent && c.hasOld ? c.w.oldMod : nullptr;
    case 0xb6b9cf0: return actor == c.w.actor && c.hasPerk ? c.w.perk : nullptr;
  }
  need(false);
  return nullptr;
}

MSABI void* s_entity(const uint32_t* id) { return val(kEntity), val(*id), entityFor(*id); }
void* find(const uint8_t* actor, uint32_t path, const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - img());
  val(kFind), val(actorCode(actor)), val(path), val(r);
  return compFor(actor, r);
}
MSABI void* s_find1(void* a, const void* cls) { return find(static_cast<uint8_t*>(a) - 0x80, 1, cls); }
MSABI void* s_find2(void* a, const void* cls) { return find(static_cast<uint8_t*>(a) - 0x58, 2, cls); }
MSABI void* s_cfg(void* h) { return val(kCfg), val(uint8_t(h == c.w.cfgToken)), c.w.cfg; }
MSABI void* s_entry(void* list, uint32_t idx) {
  need(list == c.w.cfg + 0xd08);
  val(kEntry), val(idx);
  need(idx < 16);
  return c.w.elems[idx];
}
MSABI void s_destroy(void* comp, uint32_t z) { val(kDestroy), val(compCode(comp)), val(z); }
MSABI void* s_add(void* e, const void* cls, const void* data) {
  val(kAdd), val(actorCode(e)), val(uint32_t(uint64_t(cls) - img())), val(uint8_t(data != nullptr));
  return c.w.newComp;
}
MSABI float s_perk(void* perk) { return val(kPerk), val(compCode(perk)), ld<float>(static_cast<uint8_t*>(perk) + 8); }

struct Port final : FlybackModEnv {
  const uint8_t* Entity(uint32_t id) override { return val(kEntity), val(id), entityFor(id); }
  const uint8_t* FindComp(const uint8_t* a, uint32_t cls) override {
    val(kFind), val(actorCode(a)), val(uint32_t(ld<uint16_t>(a + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(a, cls);
  }
  const uint8_t* HeroConfig(const AndThrowProc&) override { return val(kCfg), val(uint8_t(1)), c.w.cfg; }
  const uint8_t* SpinEntry(const uint8_t* cfg, uint32_t idx) override {
    need(cfg == c.w.cfg);
    val(kEntry), val(idx);
    need(idx < 16);
    return c.w.elems[idx];
  }
  void Destroy(const uint8_t* comp) override { val(kDestroy), val(compCode(comp)), val(uint32_t(0)); }
  uint8_t* AddComponent(const uint8_t* e, uint32_t cls) override { return val(kAdd), val(actorCode(e)), val(cls), val(uint8_t(0)), c.w.newComp; }
  float PerkValue(const uint8_t* perk) override { return val(kPerk), val(compCode(perk)), ld<float>(perk + 8); }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_web_yank_flyback_mod_oracle"};
  Rng r(2024);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x28a8970, (const void*)&s_entity}, {0x29bd860, (const void*)&s_find1}, {0x29bea20, (const void*)&s_find2}, {0x10b7370, (const void*)&s_cfg},
      {0x1f487a0, (const void*)&s_entry}, {0x29ba570, (const void*)&s_destroy}, {0x28a42c0, (const void*)&s_add}, {0x15a0cb0, (const void*)&s_perk},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  auto orig = o.fn<MSABI void (*)(void*)>(0x129a0f0);
  static Port port;
  static World start, want[2];
  int taken = 0;
  for (int i = 0; i < n; ++i) {
    World& w = c.w;
    for (size_t q = 0; q < sizeof(World); q += 8) put<uint64_t>(reinterpret_cast<uint8_t*>(&w) + q, r.next());
    c.hasEnt = r.chance(85), c.hasForced = r.chance(40), c.hasOld = r.chance(45), c.hasPerk = r.chance(60), c.salt = uint32_t(r.next());
    uint8_t* p = w.proc;
    put64(p + 0x10, w.actor), put64(p + 0xf0, w.cache), put64(w.cache + 0x178, w.cfgToken);
    put<uint32_t>(p + 0x308, uint32_t(r.next()));
    put<uint16_t>(w.ent + 0x88, r.chance(50) ? 0 : uint16_t(r.next() | 1)), put<uint16_t>(w.actor + 0x88, r.chance(50) ? 0 : uint16_t(r.next() | 1));
    w.forced[0x4d] = r.chance(35) ? 0 : uint8_t(r.next());
    put<uint32_t>(w.cfg + 0xd38, r.chance(8) ? 0 : uint32_t(r.next() % (r.chance(25) ? 16 : 6)) + (r.chance(15) ? 0 : 1));
    put<uint32_t>(p + 0x38c, r.chance(15) ? 0 : uint32_t(r.next() % (r.chance(30) ? 20 : 8)));
    put<float>(p + 0x390, rf(r));
    p[0x39d] = uint8_t(r.next());
    for (auto& e : w.elems) {
      put<float>(e + 0xc, rf(r)), put<float>(e + 0x10, rf(r));
      if (r.chance(10)) put<float>(e + 0xc, ld<float>(e + 0x10));
    }
    put<float>(w.perk + 8, rf(r));
    start = w;
    uint8_t* req[1] = {p};
    for (int run = 0; run < 2; run++) {
      std::memcpy(&w, &start, sizeof w);
      c.log[run].clear();
      c.run = run;
      poison(run ? 0xaa : 0x55);
      orig(req[0]);
      std::memcpy(&want[run], &w, sizeof w);
    }
    std::memcpy(&w, &start, sizeof w);
    c.log[2].clear();
    c.run = 2;
    FlybackModFromSpin(*reinterpret_cast<AndThrowProc*>(p), port);
    std::vector<uint8_t> a(sizeof(World)), b(sizeof(World));
    const uint8_t *w0 = reinterpret_cast<const uint8_t*>(&want[0]), *w1 = reinterpret_cast<const uint8_t*>(&want[1]), *wpb = reinterpret_cast<const uint8_t*>(&w);
    for (size_t q = 0; q < sizeof(World); q++) {
      const uint8_t m = uint8_t(~(w0[q] ^ w1[q]));
      a[q] = w0[q] & m, b[q] = wpb[q] & m;
    }
    k.eq_bytes(b, a, "fly back modifier 0x129a0f0", i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      k.eq_u32(uint32_t(c.log[2].size()), uint32_t(c.log[0].size()), "call log size", i);
      k.eq_u32(uint32_t(c.log[1].size()), uint32_t(c.log[0].size()), "original deterministic: call log size", i);
    } else {
      std::vector<uint8_t> a0 = c.log[0], pl = c.log[2];
      for (size_t q = 0; q < a0.size(); q++) {
        const uint8_t m = uint8_t(~(c.log[0][q] ^ c.log[1][q]));
        a0[q] &= m, pl[q] &= m;
      }
      k.eq_bytes(pl, a0, "engine calls", i);
    }
    taken += std::memcmp(want[0].newComp + 0x48, start.newComp + 0x48, 8) != 0;
  }
  std::fprintf(stderr, "%d cases, %d reach the component\n", n, taken);
  return k.report();
}
