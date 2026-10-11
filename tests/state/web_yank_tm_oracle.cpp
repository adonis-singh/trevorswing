// Oracle test of HTM +0x268 0x110d4b0 (the web yank request; port/state/web_yank_tm.cpp, msm2/state_web_yank.h) and HTM
// +0x480 0x1120e60 (the synced throw request; port/state/synced_throw_tm.cpp, 0x34d2ae0 and the state machine's request
// logging stubs, 0x12769a0 real, the same poisoned double run): the
// original from Spider-Man2.exe next to the port on random TM words, target actors, reaction answers and request results.
// The data constructors (0x12b5220, 0x1299ea0, 0x129dc20, 0x1296500, 0x12b3690, 0x12b2110, 0x12769a0 on 0x12a6ee0,
// 0x119e0f0, TransitionData_InitBase 0x3674cd0), 0x29ba730 (the hero's id; the swing oracle's stub is replaced by the same code), 0x381260 and the location's leaf calls
// (0x34d2b30, 0x1160d50, 0x1161130) and 0x696fa0 / 0x697120 (the reaction record tests) run for real. Logging stubs: the
// component lookups 0x29bd860 / 0x29bea20, 0xfb9650, 0x69b000, the DamagePacket calls (0x39ec800, 0x39ef460, 0xbe01e0,
// 0x69a3d0, 0x39eed40, 0x39ec9b0), 0x69bec0, Health vf +0x50, 0x11610d0, 0x1161030, 0x115f9b0, 0x696af0, 0x69ae40,
// 0x696ba0, the descriptors' vf +0x40, 0x34d2b10, the mover's vf +0x80, the state machine's request and
// 0x1056b90. Compares the result and the call log with the requests' data bytes. The original's data live on its stack:
// it runs twice with the stack poisoned 0x55 / 0xaa and only the bits both runs agree on are compared (the bytes the
// constructors leave unwritten).
// Usage: state_web_yank_tm_oracle <recordings> <test set> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "msm2/state_web_yank.h"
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
  kStance = 1, kFind, kResolve, kPktNew, kPktVf10, kPktKind, kPktTry, kPktVf12, kPktDtor, kKindOk, kHealthVf50, kLocNew,
  kAttach, kLocCopy, kInfoNew, kInfoFill, kInfoDone, kDescHas, kMover, kHandle, kRequest, kConsume, kHandleOfId,
};

struct Ctx {
  std::vector<uint8_t> log[3];
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, sm[0x1000] = {}, owner[0x100] = {}, target[0x100] = {},
                      hitReact[0x400] = {}, health[0x200] = {}, descA[0x100] = {}, descB[0x100] = {}, mover[0x20] = {},
                      held[0x20] = {}, givenLoc[0x40] = {}, portLoc[0x40] = {}, comp1f0[0x10] = {}, bcache[0x20] = {};
  const void* tmVt[0x100] = {};
  const void* smVt[0x20] = {};
  const void* moverVt[0x40] = {};
  const void* healthVt[0x40] = {};
  const void* descVt[0x20] = {};
  // answers
  bool hasHitReact, hasHealth, healthDown, accepts, kindOk, infoFill;
  uint32_t stanceV, resolveSlot, resolveRet, descSeed;
  int32_t reqIdx;
  bool reqRes[16];
  uint32_t infoA, infoB;  // 0 none, 1 descA, 2 descB
  float vec[3];
  int run;  // logs: 0 / 1 the original's two poisoned runs, 2 the port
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
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
uint32_t idOf(const uint8_t* a) {
  return uint32_t(ld<uint16_t>(a + 8) & 0x7ff) << 20 | (ld<uint32_t>(a + 0xc) & 0xfffff);
}
const uint8_t* descPtr(uint32_t w) { return w == 1 ? c.descA : w == 2 ? c.descB : nullptr; }
uint32_t descWhich(const void* p) { return p == c.descA ? 1 : p == c.descB ? 2 : 0; }

constexpr uint32_t kHitReactCls = 0xadf08f0, kHealthCls = 0xc21e6b0;
uint64_t compFor(uint32_t cls) {
  return cls == kHitReactCls ? (c.hasHitReact ? uint64_t(c.hitReact) : 0) : cls == kHealthCls ? (c.hasHealth ? uint64_t(c.health) : 0) : 0;
}

// A request's data with the bytes the constructors leave to the stack (padding, partial flag bytes, which also hold
// the earlier requests' data of the same call) cleared.
void logRequest(uint32_t cls, const uint8_t* d) {
  std::vector<uint8_t> b(d, d + d[4]);
  for (size_t i = 0x1d; i < 0x21; i++) b[i] = 0;
  // The location's last two bytes (+0x3e / +0x3f) are garbage in the copy.
  switch (cls) {
    case kClsWebYankStruggle: b[0x61] = b[0x62] = 0; break;
    case kClsWebYankAndThrow: b[0x23] = b[0x62] = b[0x63] = b[0x78] = b[0x79] = b[0x7a] = b[0x7b] = 0, b[0xb0] &= 1, b[0xb1] = b[0xb2] = b[0xb3] = 0; break;
    case kClsWebYankAndThrowDown: b[0x23] = b[0x62] = b[0x63] = b[0x78] = b[0x79] = b[0x7a] = b[0x7b] = 0, b[0x90] &= 0x0f, b[0x91] = b[0x92] = b[0x93] = 0; break;
    case kClsWebYankAirSlam:
    case kClsWebYankLiftAndSlam: b[0x23] = b[0x62] = b[0x63] = b[0x78] = b[0x79] = b[0x7a] = b[0x7b] = 0, b[0x7e] = b[0x7f] = 0; break;
    case kClsWebYankGeneric: b[0x23] = b[0x62] = b[0x63] = b[0x78] = b[0x79] = b[0x7a] = b[0x7b] = 0, b[0x8e] = b[0x8f] = 0; break;
    case kClsSyncedThrow: b[0x23] = 0, b[0x4c] &= 1, b[0x4d] = b[0x4e] = b[0x4f] = 0; break;
    default: need(false);
  }
  val(kRequest), val(cls), val(d[4]);
  put_bytes(b.data(), b.size());
}

// ---- the original's callees (logging stubs)
// 0x29ba730 (the hero's id into *out) as the exe has it: the swing oracle's stub replaced it for the Physics tests.
MSABI uint32_t* s_heroId(uint8_t* tm, uint32_t* out) { return *out = idOf(ld<const uint8_t*>(tm + 0x10)), out; }
MSABI uint32_t s_stance(void* comp) { return need(comp == c.comp1f0), val(kStance), c.stanceV; }
MSABI void* s_find1(void* actorPlus80, const void* cls) {
  need(actorPlus80 == c.target + 0x80);
  val(kFind), val(uint32_t(1)), val(rva(cls));
  return (void*)compFor(rva(cls));
}
MSABI void* s_find2(void* actorPlus58, const void* cls) {
  need(actorPlus58 == c.target + 0x58);
  val(kFind), val(uint32_t(2)), val(rva(cls));
  return (void*)compFor(rva(cls));
}
MSABI uint32_t s_resolve(void* comp, void* hero, uint32_t bit2, uint32_t* slot) {
  need(comp == c.hitReact && hero == c.owner);
  val(kResolve), val(bit2);
  *slot = c.resolveSlot;
  return c.resolveRet;
}
MSABI void* s_pktNew(void* p) { return std::memset(p, 0, 0x2a0), val(kPktNew), p; }
MSABI void s_pktVf10(void*) { val(kPktVf10); }
MSABI void s_pktKind(void* p, uint32_t kind) {
  (void)p;
  val(kPktKind), val(kind);
}
MSABI bool s_pktTry(void* comp, uint64_t a, uint64_t b, const uint8_t* pkt, uint32_t stack) {
  need(comp == c.hitReact);
  val(kPktTry), val(a), val(b), val(ld<uint64_t>(pkt + 8)), val(ld<uint64_t>(pkt + 0x18)), val(ld<uint32_t>(pkt + 0x138));
  val(stack);
  return c.accepts;
}
MSABI void s_pktVf12(void*) { val(kPktVf12); }
MSABI void s_pktDtor(void*) { val(kPktDtor); }
MSABI bool s_kindOk(void* comp, uint32_t key, uint32_t kind) {
  need(comp == c.hitReact);
  val(kKindOk), val(key), val(kind);
  return c.kindOk;
}
MSABI bool s_healthVf50(void* h) { return need(h == c.health), val(kHealthVf50), c.healthDown; }
MSABI void s_locNew(uint8_t* loc, uint32_t id) {
  val(kLocNew), val(id);
  put<uint64_t>(loc, 0x1111000000000000ull | id);
  put<uint32_t>(loc + 8, id);
  put<uint32_t>(loc + 0x10, 0);
  put<uint32_t>(loc + 0x28, 0);
}
MSABI void s_attach(void*, uint32_t zero, uint32_t side) { val(kAttach), val(zero), val(uint8_t(side)); }
MSABI void s_locCopy(uint8_t* dst, const uint8_t* src) {
  val(kLocCopy), val(uint8_t(src == c.givenLoc));
  std::memcpy(dst, src, 0x40);
}
MSABI void* s_infoNew(uint8_t* info) {
  val(kInfoNew);
  put<uint64_t>(info + 0x298, 0), info[0x2b0] = 0, put<uint64_t>(info + 0x2b8, 0), put<uint64_t>(info + 0x2c8, 0);
  return info;
}
MSABI bool s_infoFill(void* comp, uint8_t* info, uint32_t kind, uint32_t key) {
  need(comp == c.hitReact);
  val(kInfoFill), val(kind), val(key);
  put64(info + 0x2b8, descPtr(c.infoA)), put64(info + 0x2c8, descPtr(c.infoB));
  return c.infoFill;
}
MSABI void s_infoDone(void*) { val(kInfoDone); }
bool descHas(const void* d, uint32_t hash) { return ((hash ^ c.descSeed) * 0x9e3779b1u >> (d == c.descA ? 7 : 11)) % 3 != 0; }
MSABI bool s_descHas(void* d, uint32_t hash) { return val(kDescHas), val(descWhich(d)), val(hash), descHas(d, hash); }
MSABI float* s_mover(void* m, uint8_t* buf, uint8_t flag) {
  need(m == c.mover);
  (void)buf;
  val(kMover), val(flag);
  return c.vec;
}
MSABI void* s_handle(uint64_t* out, const uint8_t* actor) {
  need(actor == c.target);
  val(kHandle);
  *out = 0x2200000000ull | idOf(actor);
  return out;
}
MSABI bool s_request(void* sm, const void* cls, const uint8_t* d) {
  need(sm == c.sm);
  logRequest(rva(cls), d);
  return c.reqRes[c.reqIdx++ & 15];
}
MSABI void s_consume(void* bc, uint32_t key, float x, uint32_t r9, uint8_t stack) {
  need(bc == c.bcache);
  val(kConsume), val(key), val(x), val(r9), val(stack);
}

MSABI uint64_t* s_handleOfId(uint64_t* out, const uint32_t* id) {
  val(kHandleOfId), val(*id);
  *out = 0x3300000000ull | *id;
  return out;
}

// ---- the port's env
struct SyncedPort final : SyncedThrowTmEnv {
  std::map<uint32_t, int> requests;
  uint64_t HandleOfId(uint32_t id) override { return val(kHandleOfId), val(id), 0x3300000000ull | id; }
  bool Request(uint32_t cls, const uint8_t* d) override {
    ++requests[cls];
    logRequest(cls, d);
    return c.reqRes[c.reqIdx++ & 15];
  }
};
struct Port final : WebYankEnv {
  std::map<uint32_t, int> requests;  // the port's requests by ClassInfo RVA
  ts::Oracle& o = ts::Oracle::get();
  uint32_t Stance() override { return val(kStance), c.stanceV; }
  uint32_t ButtonHash(uint32_t slot) override {
    return o.fn<MSABI uint32_t (*)(void*, uint32_t)>(0x381260)(reinterpret_cast<void*>(img() + 0xac3d400), slot);
  }
  uint64_t FindComponent(const uint8_t* actor, uint32_t cls) override {
    need(actor == c.target);
    val(kFind), val(uint32_t(ld<uint16_t>(actor + 0x88) > 0 ? 1 : 2)), val(cls);
    return compFor(cls);
  }
  uint32_t ResolveKind(uint64_t, bool bit2, uint32_t* slot) override {
    val(kResolve), val(uint32_t(bit2));
    *slot = c.resolveSlot;
    return c.resolveRet;
  }
  bool PacketAccepts(uint64_t, uint32_t kind, uint32_t key) override {
    val(kPktNew), val(kPktVf10), val(kPktKind), val(kind), val(kPktTry), val(uint64_t(0)), val(uint64_t(0)),
        val(uint64_t(0x200)), val(uint64_t(0x200)), val(key), val(uint32_t(0)), val(kPktVf12), val(kPktDtor);
    return c.accepts;
  }
  bool KindOk(uint64_t, uint32_t key, uint32_t kind) override {
    val(kKindOk), val(key), val(kind);
    return c.kindOk;
  }
  bool HealthDown(uint64_t) override { return val(kHealthVf50), c.healthDown; }
  uint8_t HealthFlags(uint64_t) override { return c.health[0x100]; }
  void LocNew(uint32_t id) override {
    std::memset(c.portLoc, 0, 0x40);
    o.fn<MSABI void* (*)(void*)>(0x34d2b30)(c.portLoc);
    put<uint32_t>(c.portLoc + 8, 0), put<uint32_t>(c.portLoc + 0x10, 0), put<uint32_t>(c.portLoc + 0x28, 0);
    o.fn<MSABI void (*)(void*)>(0x1160d50)(c.portLoc);
    s_locNewKeep(id);
    o.fn<MSABI void (*)(void*, uint8_t)>(0x1161130)(c.portLoc, 0);
  }
  void s_locNewKeep(uint32_t id) { s_locNew(c.portLoc, id); }
  void LocSetAttached(uint32_t side) override { val(kAttach), val(uint32_t(0)), val(uint8_t(side)); }
  void LocCopy(uint8_t dst[0x40], bool given) override {
    val(kLocCopy), val(uint8_t(given));
    std::memcpy(dst, given ? c.givenLoc : c.portLoc, 0x40);
  }
  void InfoNew() override { val(kInfoNew); }
  bool InfoFill(uint64_t, uint32_t kind, uint32_t key, WebYankInfo* info) override {
    val(kInfoFill), val(kind), val(key);
    info->desc2b8 = descPtr(c.infoA), info->desc2c8 = descPtr(c.infoB);
    return c.infoFill;
  }
  void InfoDone() override { val(kInfoDone); }
  bool DescHas(const uint8_t* d, uint32_t hash) override { return val(kDescHas), val(descWhich(d)), val(hash), descHas(d, hash); }
  bool HasHeld() override { return ld<uint64_t>(c.cache + 0x1c0) != 0; }
  Vec3 MoverVec() override { return val(kMover), val(uint8_t(1)), Vec3{c.vec[0], c.vec[1], c.vec[2]}; }
  uint64_t EntityHandle(const uint8_t* actor) override { return val(kHandle), 0x2200000000ull | idOf(actor); }
  bool Request(uint32_t cls, const uint8_t* d) override {
    ++requests[cls];
    logRequest(cls, d);
    return c.reqRes[c.reqIdx++ & 15];
  }
  bool MachineLocked() override { return c.sm[0xe38] != 0; }
  void Consume(uint32_t key) override { val(kConsume), val(key), val(0.0f), val(uint32_t(0)), val(uint8_t(0)); }
};

__attribute__((noinline)) void poison(uint8_t v) {
  volatile uint8_t buf[0x2000];
  for (auto& b : buf) b = v;
  asm volatile("" ::"r"(buf) : "memory");
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_web_yank_tm_oracle"};
  Rng r(33);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29ba730, (const void*)&s_heroId}, {0xfb9650, (const void*)&s_stance},      {0x29bd860, (const void*)&s_find1},   {0x29bea20, (const void*)&s_find2},
      {0x69b000, (const void*)&s_resolve},     {0x39ec800, (const void*)&s_pktNew},  {0x39ef460, (const void*)&s_pktVf10},
      {0xbe01e0, (const void*)&s_pktKind},     {0x69a3d0, (const void*)&s_pktTry},   {0x39eed40, (const void*)&s_pktVf12},
      {0x39ec9b0, (const void*)&s_pktDtor},    {0x69bec0, (const void*)&s_kindOk},   {0x11610d0, (const void*)&s_locNew},
      {0x1161030, (const void*)&s_attach},     {0x115f9b0, (const void*)&s_locCopy}, {0x696af0, (const void*)&s_infoNew},
      {0x69ae40, (const void*)&s_infoFill},    {0x696ba0, (const void*)&s_infoDone}, {0x34d2b10, (const void*)&s_handle}, {0x34d2ae0, (const void*)&s_handleOfId},     {0x1056b90, (const void*)&s_consume},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.smVt[0x50 / 8] = (const void*)&s_request;
  c.moverVt[0x80 / 8] = (const void*)&s_mover;
  c.healthVt[0x50 / 8] = (const void*)&s_healthVf50;
  c.descVt[0x40 / 8] = (const void*)&s_descHas;
  put64(c.sm, c.smVt);
  put64(c.mover, c.moverVt);
  put64(c.health, c.healthVt);
  put64(c.descA, c.descVt);
  put64(c.descB, c.descVt);
  put64(c.tm + 0x10, c.owner);
  put64(c.tm + 0x50, c.sm);
  put64(c.tm + 0x60, c.bcache);
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x1f0, c.comp1f0);

  // the data constructors' type ids (set at startup in the game) and the struggle switch
  WebYankGlobals g{};
  struct Id { uint32_t rva; uint32_t* to; } ids[] = {
      {0xb241d6c, &g.idStruggle}, {0xb24008c, &g.idAndThrow}, {0xb2401cc, &g.idAndThrowDown}, {0xb23fccc, &g.idAirSlam},
      {0xb241b2c, &g.idLiftAndSlam}, {0xb24191c, &g.idGeneric}, {0xb23e38c, &g.idSyncedThrow}};
  uint32_t idv = 0x31000000;
  for (auto& i : ids) *i.to = (o.exe.ref<uint32_t>(i.rva) = idv += 0x111);
  uint8_t& f80b8 = o.exe.ref<uint8_t>(0x99e80b8);
  // .data 0xac3d400 + 0x224: two slots; the first matches 7 or neither
  o.exe.ref<uint32_t>(0xac3d400 + 0x224) = 7;

  auto o_tm = o.fn<MSABI bool (*)(void*, const void*, int32_t, uint32_t, const void*, uint32_t)>(0x110d4b0);
  static const int32_t kinds[] = {-1, -1, 0x5c, 0x26, 0x12, 0x13, 0x1d, 9, 0x8d, 0x5d, 0x5b, 0xd, 0x11, 0xa, 0x1, 0x25, 0x1c};
  static const uint32_t resolveKinds[] = {0x5c, 0x26, 0x12, 0x13, 0x1d, 9, 0x8d, 0x5d, 0x5b, 0xd, 0x11, 0xa, 0xa, 0x1, 0x25};
  Port port;
  SyncedPort sport;
  auto o_480 = o.fn<MSABI bool (*)(void*, const void*)>(0x1120e60);
  uint8_t object[0x100] = {};
  int taken2 = 0;
  int taken = 0, refused = 0;
  for (int i = 0; i < n; ++i) {
    // fake world
    f80b8 = r.chance(40) ? 0 : uint8_t(1 + r.next() % 3);
    g.f80b8 = f80b8;
    put<uint32_t>(c.tm + 0x7c4, r.chance(15) ? (1u << 17 | uint32_t(r.next())) : r.chance(25) ? (1u << 18 | uint32_t(r.next() & ~(1u << 17))) : uint32_t(r.next() & ~(3u << 17)));
    for (int w = 0; w < 3; w++) put<uint32_t>(c.tm + 0x784 + 4 * w, uint32_t(r.next()));
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.owner + w, r.next()), put<uint64_t>(c.target + w, r.next());
    put64(c.owner, nullptr);
    put<uint16_t>(c.target + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.next() % 5));
    c.sm[0xe38] = r.chance(30);
    put64(c.cache + 0x1c0, r.chance(20) ? c.held : nullptr);
    for (int w = 0; w < 0x20; w += 8) put<uint64_t>(c.givenLoc + w, r.next());
    for (auto& v : c.vec) { uint32_t u = uint32_t(r.next()); std::memcpy(&v, &u, 4); }
    for (int d = 0; d < 2; d++) {
      uint8_t* desc = d ? c.descB : c.descA;
      for (int w = 8; w < 0x100; w += 4) put<uint32_t>(desc + w, r.chance(15) ? 0 : uint32_t(r.next()));
    }
    c.health[0x100] = uint8_t(r.next());
    c.hasHitReact = r.chance(90), c.hasHealth = r.chance(80), c.healthDown = r.chance(12);
    c.accepts = r.chance(70), c.kindOk = r.chance(80), c.infoFill = r.chance(70);
    c.stanceV = uint32_t(r.next());
    c.resolveSlot = uint32_t(resolveKinds[r.next() % 15]);
    c.resolveRet = r.chance(80) ? c.resolveSlot : uint32_t(resolveKinds[r.next() % 15]);
    c.infoA = uint32_t(r.next() % 3), c.infoB = uint32_t(r.next() % 3);
    c.descSeed = uint32_t(r.next());
    for (auto& b : c.reqRes) b = r.chance(50);
    for (auto& l : c.log) l.clear();

    int32_t kind = kinds[r.next() % 17];
    if (r.chance(10)) kind = int32_t(r.next());
    uint32_t flags = r.chance(5) ? uint32_t(r.next()) : uint32_t(r.next() & 0xff);
    const bool given = r.chance(30);
    const uint32_t byteArg = uint32_t(r.next());
    const bool noTarget = r.chance(3);
    const uint8_t* tgt = noTarget ? nullptr : c.target;

    bool want[2];
    for (int run = 0; run < 2; run++) {
      c.run = run, c.reqIdx = 0;
      poison(run ? 0xaa : 0x55);
      want[run] = o_tm(c.tm, tgt, kind, flags, given ? c.givenLoc : nullptr, byteArg);
    }
    c.run = 2, c.reqIdx = 0;
    WebYankTm t{ld<uint32_t>(c.tm + 0x7c4), {ld<uint32_t>(c.tm + 0x784), ld<uint32_t>(c.tm + 0x788), ld<uint32_t>(c.tm + 0x78c)}};
    WebYankArgs a{kind, flags, given, uint8_t(byteArg)};
    const bool got = TransitionWebYank(t, c.owner, tgt, a, g, port);
    k.eq_u32(want[0], want[1], "original is deterministic", i);
    k.eq_u32(got, want[0], "0x110d4b0 result", i);
    if (c.log[0].size() != c.log[1].size() || c.log[0].size() != c.log[2].size()) {
      k.eq_u32(uint32_t(c.log[2].size()), uint32_t(c.log[0].size()), "0x110d4b0 call log size", i);
    } else {
      std::vector<uint8_t> a0 = c.log[0], p = c.log[2];
      for (size_t q = 0; q < a0.size(); q++) {
        const uint8_t m = uint8_t(~(c.log[0][q] ^ c.log[1][q]));
        a0[q] &= m, p[q] &= m;
      }
      k.eq_bytes(a0, p, "0x110d4b0 calls", i);
    }
    taken += want[0];
    refused += c.log[0].empty();

    // HTM +0x480 on the same fake world: the target's physics object is random, null or with a scale 0 / negative / NaN
    for (auto& l : c.log) l.clear();
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(object + w, r.next());
    static const uint32_t scales[] = {0x00000000, 0x80000000, 0x7fc00000, 0xbf800000, 0x3f800000, 0x40490fdb};
    if (r.chance(40)) put<uint32_t>(object + 0x78, scales[r.next() % 6]);
    put64(c.target, r.chance(15) ? nullptr : object);
    const uint8_t* t2 = r.chance(5) ? nullptr : c.target;
    bool w2[2];
    for (int run = 0; run < 2; run++) {
      c.run = run, c.reqIdx = 0;
      poison(run ? 0xaa : 0x55);
      w2[run] = o_480(c.tm, t2);
    }
    c.run = 2, c.reqIdx = 0;
    const uint8_t* obj = t2 ? ld<const uint8_t*>(t2) : nullptr;
    const bool g2 = TransitionSyncedThrow(t2, obj, g.idSyncedThrow, sport);
    k.eq_u32(g2, w2[0], "0x1120e60 result", i);
    if (c.log[0].size() != c.log[2].size()) {
      k.eq_u32(uint32_t(c.log[2].size()), uint32_t(c.log[0].size()), "0x1120e60 call log size", i);
    } else {
      std::vector<uint8_t> a0 = c.log[0], p = c.log[2];
      for (size_t q = 0; q < a0.size(); q++) {
        const uint8_t m = uint8_t(~(c.log[0][q] ^ c.log[1][q]));
        a0[q] &= m, p[q] &= m;
      }
      k.eq_bytes(a0, p, "0x1120e60 calls", i);
    }
    taken2 += w2[0];
  }
  std::fprintf(stderr, "0x1120e60: %d taken, %d synced throw requests\n", taken2, sport.requests[kClsSyncedThrow]);
  std::fprintf(stderr, "%d cases: %d taken, %d without any call; requests struggle %d andThrow %d down %d airSlam %d lift %d generic %d synced %d\n",
               n, taken, refused, port.requests[kClsWebYankStruggle], port.requests[kClsWebYankAndThrow],
               port.requests[kClsWebYankAndThrowDown], port.requests[kClsWebYankAirSlam],
               port.requests[kClsWebYankLiftAndSlam], port.requests[kClsWebYankGeneric], port.requests[kClsSyncedThrow]);
  return k.report();
}
