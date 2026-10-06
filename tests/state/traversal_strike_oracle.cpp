// Oracle test of HeroStateTraversalStrikeFlight and its Local (port/state/traversal_strike.cpp,
// msm2/state_traversal_strike.h): processor OnEnter 0x13c37d0, OnExit 0x13c38e0, batch A 0x13c39e0, batch B 0x13c3ab0;
// Local OnEnter 0x13c3c00, CheckTransitions 0x1294950, OnExit 0x13c3c10, batch 0x13c3dd0, with the HeroStateWebRushToMelee
// code they reach (0x128f2f0, 0x128fa30, 0x128fd80, 0x1290440, 0x12904c0, 0x12905e0, 0x1290730, 0x1290a70, 0x1290ca0,
// 0x12912e0, 0x1292260, 0x1292ae0, 0x1293f30, 0x12943b0, 0x1294780, 0x1294810, 0x12956f0) and the math library running
// for real next to the port, through the real vtables 0x5466c98 / 0x5466d78; every engine call is a logging stub.
// Compares the state's bytes, the messages, the objects it writes and the call logs.
// Usage: state_traversal_strike_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_traversal_strike.h"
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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }

enum Call : uint32_t {
  kStOnEnter = 1, kProcExit, kLocOnEnter, kLocOnExit, kProcFlags, kDrv, kTis, kTip, kDt, kProc, kIsA, kResolve, kIdOf,
  kHeroPos, kPos, kComp, kMove, kWamIsA, kFollow, kFbd600, kCfg, kMStart, kMEnd, kEvent, kEventTo, kEvVec, kDmgCtor,
  kDmgInit, kDmgFill, kDmgSend, kImpulse, kDmgDtor1, kDmgDtor2, kStrikeEnd, kC228, kC228End, kC1f0Flag, kAdjust,
  kC2e8, kC2e8End, kC230, kActorSet, kActor351, kActorFbb, kComp1013, kLock50, kUnlock58, kF0a, kF0b, kC1a0T,
  kC1a0B, kC1a0End, kTag, kReq, kClipEv, kGDur, kGTime, kGRate, kFS1, kFS2, kFS3, kFS4, kFS5, kHandle, kHPoint,
  kSPoint, kFdd, kAfa600, kAfa210, kFdde, kOnPl, kPPoint, kPVec, kMVel, kQ1, kQ2, kQ3, kQ4, kSweep, kQ5, kLock,
  kUnlock, kInAllows, kFn108, kPush, kDilEnd, kCamA, kCamB, kCamRel1, kCamRel2, kF9d8, kF9d8b, kC110a, kC110b,
  kC110c, kC250, kRumble, kFallCtor, kTm,
};

constexpr int kTargets = 3;
constexpr uint32_t kCls[8] = {0xc22cdf0, 0xad99bb0, 0xb2173d0, 0xadf08f0, 0xc22b320, 0xb21c650, 0xb215ee0, 0xb6ba0f0};
int compSlot(uint32_t cls) {
  for (int i = 0; i < 8; i++)
    if (kCls[i] == cls) return i;
  std::fprintf(stderr, "component %x\n", cls);
  std::abort();
}

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x490], local[0x150], tm[0x10], cache[0x400], cfg[0x1000], mover[0x800],
      actor[kTargets + 1][0x100], xf[kTargets + 1][0x80], comps[kTargets + 1][8][0x500], moveRec[8][0x100],
      m98[8][0x20], m90[0x300], wam[0x40], msgs[8][0x160], imp[0x180], c1f0[0x200], c160[0x100], c108[0x1000],
      c110[0x10], c1a8[0x10], c60[0x10], c300[0x10], cA8[0x10], cF0[0x10], c1a0[0x10], c228[0x10], c2e8[0x10],
      c230[0x10], c250[0x10], entry[0x400], clip[0x10], hobj[0x40], fddRec[0x40], f9d8[0x10], c110obj[0x10],
      graph[0x10];
  const void* tmVt[0x120] = {};
  const void* wamVt[0x10] = {};
  const void* c60Vt[0x20] = {};
  const void* c300Vt[0x20] = {};
  const void* cA8Vt[0x20] = {};
  const void* hobjVt[0x20] = {};
  bool hasComp[kTargets + 1][8], xfNull[kTargets + 1], moveOk[8], wamIsA, impOk, entryOk, syncOk, handleOk, fddOk,
      adds, onPl, inAllows, fn108, f9d8Ok, c110Ok, tmRes[16], qr[kTargets + 1];
  int resolve[8];
  uint32_t idOfH, follow, lockH, c1a0b, sweepH;
  float tis, tip, dt, gdur, gtime, clipEv;
  Vec3 heroPos, pos[kTargets + 1], spoint[kTargets + 1], bone, hOff, pOff, sync;
  int msgN;
  uint8_t* next;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void vec3(int who, const Vec3& v) { put_bytes(who, &v, 12); }
void need(bool ok, int line) {
  if (!ok) {
    std::fprintf(stderr, "need failed at line %d\n", line);
    std::abort();
  }
}
#define NEED(x) need(x, __LINE__)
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
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
int actorIndex(const void* a) {
  if (!a) return -1;
  for (int i = 0; i <= kTargets; i++)
    if (a == c.actor[i]) return i;
  NEED(false);
  return -2;
}
// a component block: (actor << 4) | slot
uint32_t compId(const void* p) {
  for (int a = 0; a <= kTargets; a++)
    for (int s = 0; s < 8; s++)
      if (p == c.comps[a][s]) return uint32_t(a << 4 | s);
  NEED(false);
  return 0;
}
uint8_t* resolveH(uint64_t h) { return h < 8 && c.resolve[h] >= 0 ? c.actor[c.resolve[h]] : nullptr; }
void me(void* d) { NEED(d == c.proc || d == c.local); }
Vec3 v3(const float* p) { return {p[0], p[1], p[2]}; }
uint8_t* moveRec(uint32_t m) { return c.moveOk[m & 7] ? c.moveRec[m & 7] : nullptr; }
uint32_t moveIdx(const void* rec) {
  for (int i = 0; i < 8; i++)
    if (rec == c.moveRec[i]) return uint32_t(i);
  NEED(false);
  return 0;
}
uint32_t xfKind(const void* x) {
  if (!x) return 9;
  for (int i = 0; i <= kTargets; i++)
    if (x == c.xf[i]) return uint32_t(i);
  NEED(false);
  return 8;
}

#define S() MSABI
S() void s_stOnEnter(void* d) { me(d), val(1, kStOnEnter); }
S() void s_procExit(void* d) { me(d), val(1, kProcExit); }
S() void s_locOnEnter(void* d) { me(d), val(1, kLocOnEnter); }
S() void s_locOnExit(void* d) { me(d), val(1, kLocOnExit); }
S() void s_procFlags(void* d, uint32_t f) { me(d), val(1, kProcFlags), val(1, f); }
S() void s_drv(void* d, void* ci, uint32_t idx, float dt) { me(d), val(1, kDrv), val(1, rva(ci)), val(1, idx), val(1, bits(dt)); }
S() float s_tis(void* d) { return me(d), val(1, kTis), c.tis; }
S() float s_tip(void* d, uint32_t z) { return me(d), NEED(z == 0), val(1, kTip), c.tip; }
S() float s_dt(void* d) { return me(d), val(1, kDt), c.dt; }
S() void* s_proc(void* d) { return NEED(d == c.local), val(1, kProc), (void*)c.proc; }
S() bool s_isA(const void* ci, const void* cls) { return val(1, kIsA), val(1, rva(cls)), ci == cls; }
S() void* s_resolve(const uint64_t* h) { return val(1, kResolve), val(1, *h), resolveH(*h); }
S() uint32_t* s_idOf(const uint64_t* h, uint32_t* out) {
  val(1, kIdOf), val(1, *h);
  *out = c.idOfH ^ uint32_t(*h);
  return out;
}
S() uint32_t* s_heroId(void* d, uint32_t* out) {
  me(d);
  *out = 0x1234;
  return out;
}
static float gHp[3];
S() float* s_heroPos(void* d) {
  me(d), val(1, kHeroPos);
  gHp[0] = c.heroPos.x, gHp[1] = c.heroPos.y, gHp[2] = c.heroPos.z;
  return gHp;
}
S() float* s_pos(void* a) {
  const int i = actorIndex(a);
  val(1, kPos), val(1, i);
  return &c.pos[i].x;
}
void* comp(int a, const void* cls) {
  const uint32_t k = rva(cls);
  val(1, kComp), val(1, a), val(1, k);
  return c.hasComp[a][compSlot(k)] ? c.comps[a][compSlot(k)] : nullptr;
}
S() void* s_compA(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x58), cls); }
S() void* s_compB(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x80), cls); }
S() void* s_move(const uint32_t* m) { return val(1, kMove), val(1, *m), (void*)moveRec(*m); }
S() bool s_wamIsA(void* w, uint32_t type) { return NEED(w == c.wam), val(1, kWamIsA), val(1, type), c.wamIsA; }
S() uint32_t* s_follow(void* o, uint32_t* out, uint32_t m) {
  NEED(o == c.cfg + 0x50), val(1, kFollow), val(1, m);
  *out = c.follow;
  return out;
}
S() void s_fbd600(void* rec) { val(1, kFbd600), val(1, moveIdx(rec)); }
S() void* s_cfg(void* o) { return NEED(o == c.cfg + 0x40), val(1, kCfg), (void*)c.cfg; }
S() void s_mStart(void* o, uint32_t m, uint32_t five) { NEED(o == c.cfg + 0x40 && five == 5), val(1, kMStart), val(1, m); }
S() void s_mEnd(void* o) { NEED(o == c.cfg + 0x40), val(1, kMEnd); }
uint8_t* nextMsg() {
  NEED(c.msgN < 8);
  return c.msgs[c.msgN++];
}
S() void* s_event(void* sys, uint32_t hash, uint32_t hero, const uint32_t* id) {
  NEED(rva(sys) == 0xbb51c20 && hero == 0x1234);
  val(1, kEvent), val(1, hash), val(1, *id);
  return nextMsg();
}
S() void* s_eventTo(void* sys, uint32_t hash, uint32_t hero, const uint32_t* to) {
  NEED(rva(sys) == 0xbb51c20 && hero == 0x1234);
  val(1, kEventTo), val(1, hash), val(1, *to);
  return nextMsg();
}
S() void s_evVec(uint8_t* field, const float* v) {
  val(1, kEvVec), put_bytes(1, v, 12);
  std::memcpy(field, v, 12);
}
S() void s_dmgCtor(uint8_t* p) { val(1, kDmgCtor), std::memset(p, 0, 0x2a0); }
S() void s_dmgInit(void*) { val(1, kDmgInit); }
S() void s_dmgFill(void* o, uint32_t m, uint32_t one, void*, uint32_t z) {
  NEED(o == ld<void*>(c.cache + 0x1f0) && one == 1 && (z & 0xff) == 0), val(1, kDmgFill), val(1, m);
}
S() void s_dmgSend(void* comp, uint32_t hero, const uint8_t* p) {
  NEED(hero == 0x1234);
  val(1, kDmgSend), val(1, compId(comp)), val(1, ld<uint64_t>(p + 8)), val(1, ld<uint64_t>(p + 0x18));
  val(1, ld<uint32_t>(p + 0x1e0)), val(1, p[0x298]);
}
S() void* s_impulse(uint32_t tid, uint32_t k, uint32_t hero, const float* dir, const float* z1, const float* z2) {
  NEED(k == 0x1f && hero == 0x1234 && z1[0] == 0 && z2[2] == 0);
  val(1, kImpulse), val(1, tid), put_bytes(1, dir, 12);
  return c.impOk ? (void*)c.imp : nullptr;
}
S() void s_dmgDtor1(void*) { val(1, kDmgDtor1); }
S() void s_dmgDtor2(void*) { val(1, kDmgDtor2); }
S() void s_strikeEnd(void* comp, uint32_t hero, uint32_t m) {
  NEED(hero == 0x1234), val(1, kStrikeEnd), val(1, compId(comp)), val(1, m);
}
S() void s_c228(void* o, uint32_t five, uint32_t id, uint32_t b, uint32_t z) {
  NEED(o == ld<void*>(c.cache + 0x228) && five == 5 && (z & 0xff) == 0), val(1, kC228), val(1, id), val(1, b);
}
S() void s_c228End(void* o) { NEED(o && o == ld<void*>(c.cache + 0x228)), val(1, kC228End); }
S() void s_c1f0Flag(void* o, uint32_t f) { NEED(o == ld<void*>(c.cache + 0x1f0)), val(1, kC1f0Flag), val(1, f); }
S() void s_adjust(void* o, void* t, float* d, uint32_t m, uint32_t one) {
  NEED(o == ld<void*>(c.cache + 0x1f0) && (one & 0xff) == 1);
  val(1, kAdjust), val(1, actorIndex(t)), put_bytes(1, d, 12), val(1, m);
  d[0] *= 0.5f, d[1] += 0.25f;
}
S() void s_c2e8(void* o, uint32_t* a, uint32_t* b) {
  NEED(o == ld<void*>(c.cache + 0x2e8)), val(1, kC2e8);
  *a = 0x111, *b = 0x222;
}
S() void s_c2e8End(void* o, uint32_t* h, uint64_t z1, uint64_t z2) {
  NEED(o == ld<void*>(c.cache + 0x2e8) && z1 == 0 && z2 == 0);
  val(1, kC2e8End), val(1, uint32_t((uint8_t*)h - c.proc)), val(1, *h);
}
S() void s_c230(void* o, uint32_t v) { NEED(o && o == ld<void*>(c.cache + 0x230)), val(1, kC230), val(1, v); }
S() void s_actorSet(void* a, float v) { NEED(a == c.actor[0]), val(1, kActorSet), val(1, bits(v)); }
S() void s_actor351(void* a) { NEED(a == c.actor[0]), val(1, kActor351); }
S() void s_actorFbb(void* a, uint32_t f) { NEED(a == c.actor[0]), val(1, kActorFbb), val(1, f); }
S() void s_comp1013(void* p) { val(1, kComp1013), val(1, compId(p)); }
S() uint32_t s_lock50(void* o, uint32_t v) { NEED(o == c.cA8), val(1, kLock50), val(1, v); return c.lockH; }
S() void s_unlock58(void* o, uint32_t h) { NEED(o == c.cA8), val(1, kUnlock58), val(1, h); }
S() void s_f0a(void* o) { NEED(o == c.cF0), val(1, kF0a); }
S() void s_f0b(void* o) { NEED(o == c.cF0), val(1, kF0b); }
S() void s_c1a0T(void* o, void* t, uint32_t two) { NEED(o == c.c1a0 && two == 2), val(1, kC1a0T), val(1, actorIndex(t)); }
S() uint8_t s_c1a0B(void* o) { NEED(o == c.c1a0), val(1, kC1a0B); return uint8_t(c.c1a0b); }
S() void s_c1a0End(void* o) { NEED(o == c.c1a0), val(1, kC1a0End); }
S() void s_tag(void* g, uint32_t tag, uint32_t v) { NEED(g == c.graph), val(1, kTag), val(1, tag), val(1, v); }
S() void s_req(void* g, void*, uint32_t cls, uint32_t z, float blend, uint64_t z2) {
  NEED(g == c.graph && z == 0 && z2 == 0), val(1, kReq), val(1, cls), val(1, bits(blend));
}
S() float s_clipEv(void* a, uint32_t key, uint32_t z) { NEED(a == c.actor[0] && z == 0), val(1, kClipEv), val(1, key); return c.clipEv; }
S() float s_gdur(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGDur), c.gdur; }
S() float s_gtime(void* g, uint32_t z) { return NEED(g == c.graph && z == 0), val(1, kGTime), c.gtime; }
S() void s_grate(void* g, float r, uint32_t z) { NEED(g == c.graph && z == 0), val(1, kGRate), val(1, bits(r)); }
S() void s_fs1(void* g, uint32_t* h, uint32_t cls, uint8_t one) {
  NEED(g == c.graph && one == 1), val(1, kFS1), val(1, cls);
  *h = 0x77;
}
S() void* s_fs2(void* reg, uint32_t h) { NEED(rva(reg) == 0xba9da60), val(1, kFS2), val(1, h); return c.entryOk ? c.entry : nullptr; }
S() void s_fs3(void* clip, uint32_t a, uint32_t b) {
  NEED(a == 0x7e41973b && b == 0x3b482ae0);
  val(1, kFS3), val(1, clip == c.entry + 0x58 ? 1u : clip == c.clip ? 2u : 0u);
}
S() uint64_t s_fs4() { return val(1, kFS4), 0x55ull; }
S() bool s_fs5(void* e, uint8_t* out, void* skel, float z, uint32_t key, uint64_t x) {
  NEED(e == c.entry && z == 0.0f && key == 0xbc899af4 && x == 0x55);
  val(1, kFS5), val(1, xfKind(skel));
  if (c.syncOk) std::memcpy(out + 0x30, &c.sync, 12);
  return c.syncOk;
}
S() void* s_handle(const uint32_t* h) { return val(1, kHandle), val(1, *h), c.handleOk ? (void*)c.hobj : nullptr; }
S() float* s_hpoint(void* o, float* out, const float* p, int32_t m1) {
  NEED(o == c.hobj && m1 == -1), val(1, kHPoint), put_bytes(1, p, 12);
  out[0] = p[0] + c.hOff.x, out[1] = p[1] + c.hOff.y, out[2] = p[2] + c.hOff.z;
  return out;
}
S() float* s_spoint(void* comp, float* out) {
  val(1, kSPoint), val(1, compId(comp));
  const Vec3& s = c.spoint[compId(comp) >> 4];
  out[0] = s.x, out[1] = s.y, out[2] = s.z;
  return out;
}
S() void* s_fdd(void* comp, void* hero, uint32_t follow) {
  NEED(hero == c.actor[0]), val(1, kFdd), val(1, compId(comp)), val(1, follow);
  return c.fddOk ? c.fddRec : nullptr;
}
S() void s_afa600(void*, void* xf, uint32_t bone, const void* s1, const void* s2) {
  NEED(rva(s1) == 0x52fa863 && s1 == s2), val(1, kAfa600), val(1, xfKind(xf)), val(1, bone);
}
S() void s_afa210(void*, float* out) {
  val(1, kAfa210), put_bytes(1, out, 12);
  out[0] = c.bone.x, out[1] = c.bone.y, out[2] = c.bone.z;
}
S() bool s_fdde(void* comp) { return val(1, kFdde), val(1, compId(comp)), c.adds; }
S() bool s_onPl(void* t, uint8_t one) { return NEED(one == 1), val(1, kOnPl), val(1, actorIndex(t)), c.onPl; }
S() float* s_ppoint(void* comp, float* out, const float* p) {
  val(1, kPPoint), val(1, comp == c.cfg + 0x300 ? 0x99u : compId(comp)), put_bytes(1, p, 12);
  out[0] = p[0] + c.pOff.x, out[1] = p[1] + c.pOff.y, out[2] = p[2] + c.pOff.z;
  return out;
}
S() float* s_pvec(void* comp, float* out, const float* at, const float* v) {
  NEED(comp == c.cfg + 0x300), val(1, kPVec), put_bytes(1, at, 12), put_bytes(1, v, 12);
  out[0] = v[0] + c.pOff.y, out[1] = v[1] - c.pOff.x, out[2] = v[2] + c.pOff.z;
  return out;
}
S() float* s_mvel(uint8_t* m, float* out) {
  val(1, kMVel), val(1, m == c.mover + 0x2bc ? 0x99u : compId(m - 0x2bc));
  std::memcpy(out, m + 0x40, 12);
  return out;
}
S() void s_q1(void*, uint32_t three) { NEED(three == 3), val(1, kQ1); }
S() void* s_q2(void* a) { val(1, kQ2), val(1, actorIndex(a)); return c.qr[actorIndex(a)] ? c.actor[actorIndex(a)] + 0x40 : nullptr; }
S() void s_q3(void*, uint8_t* r) { val(1, kQ3), val(1, uint32_t(r - c.actor[0])); }
S() void s_q4(void*, void* a) { val(1, kQ4), val(1, actorIndex(a)); }
static uint32_t gSweep;
S() uint32_t* s_sweep(void* sys, uint32_t* h, void*, const float* a, const float* b, float r, uint8_t two, const char* site) {
  NEED(sys == ld<void*>((const uint8_t*)img() + 0x9f57530) && two == 2);
  val(1, kSweep), put_bytes(1, a, 12), put_bytes(1, b, 12), val(1, bits(r));
  val(1, std::strstr(site, "Descent") ? 1u : 0u);
  *h = gSweep++;
  return h;
}
S() void s_q5(void*) { val(1, kQ5); }
S() void s_lock(void* o, void* t, uint32_t a, float b, float d, uint32_t e) {
  NEED(o == ld<void*>(c.cache + 0x1a8) && a == 0x10000 && b == -1.0f && d == -1.0f && (e & 0xff) == 4), val(1, kLock), val(1, actorIndex(t));
}
S() void s_unlock(void* o, uint32_t z) { NEED(o == c.c1a8 && z == 0), val(1, kUnlock); }
S() bool s_inAllows(void* o, uint32_t ctx) { return NEED(o == c.c60), val(1, kInAllows), val(1, ctx), c.inAllows; }
S() bool s_fn108() { return val(1, kFn108), c.fn108; }
S() void s_push(void* comp, void* t, const float* p) { val(1, kPush), val(1, compId(comp)), val(1, actorIndex(t)), put_bytes(1, p, 12); }
S() void s_dilEnd(void* o, uint32_t z) { NEED(rva(o) == 0x9f97420 && z == 0), val(1, kDilEnd); }
S() void s_camA(uint8_t* p, uint8_t one) { NEED(p == c.c108 + 0x3a8 && one == 1), val(1, kCamA); }
S() void s_camB(uint8_t* p) { NEED(p == c.c108 + 0xfa0), val(1, kCamB); }
S() void s_camRel1(void* p, uint8_t a, uint8_t b, uint8_t z) { NEED(p == c.c108 && a == 1 && b == 1 && z == 0), val(1, kCamRel1); }
S() void s_camRel2(void* p, float m1) { NEED(p == c.c108 && m1 == -1.0f), val(1, kCamRel2); }
S() void* s_f9d8(void* a) { return NEED(a == c.actor[0]), val(1, kF9d8), c.f9d8Ok ? (void*)c.f9d8 : nullptr; }
S() void s_f9d8b(void* o) { NEED(o == c.f9d8), val(1, kF9d8b); }
S() void s_c110a(void* o) { NEED(o == c.c110), val(1, kC110a); }
S() void* s_c110b(void* o) { return NEED(o == c.c110), val(1, kC110b), c.c110Ok ? (void*)c.c110obj : nullptr; }
S() void s_c110c(void* o, float z) { NEED(o == c.c110obj && z == 0.0f), val(1, kC110c); }
S() void s_c250(void* o) { NEED(o == c.c250), val(1, kC250); }
S() void s_rumble(void* o, uint32_t a, float b) { NEED(o == c.c300 && a == 0xb && b == -1.0f), val(1, kRumble); }
S() void s_fallCtor(uint8_t* r) { val(1, kFallCtor), std::memset(r, 0, 0x60); }
S() bool s_tm6f8(void* tm, uint32_t a, uint32_t b) { NEED(tm == c.tm), val(1, kTm), val(1, 0x6f8u), val(1, a), val(1, b); return c.tmRes[0]; }
S() bool s_tm700(void* tm, uint32_t a, uint32_t b, const uint8_t* d) {
  NEED(tm == c.tm && a == 0 && b == 0), val(1, kTm), val(1, 0x700u), put_bytes(1, d, 0x1b);
  return c.tmRes[1];
}
S() bool s_tm668(void* tm, float a, uint8_t b, float d, uint8_t e) {
  NEED(tm == c.tm && a == -1.0f && b == 1 && d == -0.9f && e == 0), val(1, kTm), val(1, 0x668u);
  return c.tmRes[2];
}
S() bool s_tmC8(void* tm, float a, uint32_t b, uint32_t d) {
  NEED(tm == c.tm && a == 0.2f && b == 0 && d == 0x800), val(1, kTm), val(1, 0xc8u);
  return c.tmRes[3];
}
S() bool s_tm140(void* tm, void* t, uint8_t a, uint8_t b) {
  NEED(tm == c.tm && a == 1 && b == 0), val(1, kTm), val(1, 0x140u), val(1, actorIndex(t));
  return c.tmRes[4];
}
S() bool s_tm788(void* tm, void* t) { NEED(tm == c.tm), val(1, kTm), val(1, 0x788u), val(1, actorIndex(t)); return c.tmRes[5]; }
S() bool s_tmF8(void* tm, uint32_t z) { NEED(tm == c.tm && z == 0), val(1, kTm), val(1, 0xf8u); return c.tmRes[6]; }
S() bool s_tm4f8(void* tm, uint32_t follow, const float* aim, float range) {
  NEED(tm == c.tm), val(1, kTm), val(1, 0x4f8u), val(1, follow), put_bytes(1, aim, 12), val(1, bits(range));
  return c.tmRes[7];
}
S() bool s_tmB0(void* tm, const float* z, uint8_t one, const uint8_t* req) {
  NEED(tm == c.tm && z[0] == 0 && z[1] == 0 && z[2] == 0 && one == 1);
  val(1, kTm), val(1, 0xb0u), val(1, ld<uint32_t>(req + 0x58));
  return c.tmRes[8];
}
S() bool s_tm68(void* tm, uint8_t a, uint64_t b, uint64_t d, uint8_t e, int32_t f, uint64_t g, float h) {
  NEED(tm == c.tm && a == 1 && b == 0 && d == 0 && e == 0 && f == -1 && g == 0 && h == 1.0f);
  val(1, kTm), val(1, 0x68u);
  return c.tmRes[9];
}

// ---- the port's engine
struct Port final : TraversalStrikeEngine {
  int idx(uint64_t a) { return actorIndex(reinterpret_cast<void*>(a)); }
  void StateOnEnter() override { val(0, kStOnEnter); }
  void ProcessorBaseOnExit() override { val(0, kProcExit); }
  void LocalOnEnter() override { val(0, kLocOnEnter); }
  void LocalOnExit() override { val(0, kLocOnExit); }
  void SetProcFlags(uint32_t f) override { val(0, kProcFlags), val(0, f); }
  void DriverUpdate(uint32_t cls, float dt) override { val(0, kDrv), val(0, cls), val(0, 0u), val(0, bits(dt)); }
  float TimeInState() override { return val(0, kTis), c.tis; }
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  float StateDt() override { return val(0, kDt), c.dt; }
  uint32_t Base1c() override { return ld<uint32_t>(c.proc + 0x1c); }
  float TimeScale() override { return ld<float>(c.proc + 0x18); }
  uint8_t BaseFlags25() override { return c.proc[0x25]; }
  WebRushProc* Processor() override { return val(0, kProc), reinterpret_cast<WebRushProc*>(c.proc); }
  bool NextIs(uint32_t cls) override { return val(0, kIsA), val(0, cls), c.next == (uint8_t*)img() + cls; }
  bool HasNext() override { return c.next != nullptr; }
  uint64_t ResolveHandle(uint64_t h) override { return val(0, kResolve), val(0, h), uint64_t(resolveH(h)); }
  uint32_t IdOfHandle(uint64_t h) override { return val(0, kIdOf), val(0, h), c.idOfH ^ uint32_t(h); }
  uint32_t ActorId(uint64_t a) override {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(a);
    return (ld<uint16_t>(p + 8) & 0x7ffu) << 20 | (ld<uint32_t>(p + 0xc) & 0xfffff);
  }
  Vec3 HeroPosition() override { return val(0, kHeroPos), c.heroPos; }
  Vec3 ActorPosition(uint64_t a) override { return val(0, kPos), val(0, idx(a)), c.pos[idx(a)]; }
  const uint8_t* HeroXform() override { return c.xfNull[0] ? nullptr : c.xf[0]; }
  const uint8_t* ActorXform(uint64_t a) override { return c.xfNull[idx(a)] ? nullptr : c.xf[idx(a)]; }
  bool MoveExists(uint32_t m) override { return val(0, kMove), val(0, m), moveRec(m) != nullptr; }
  uint32_t MoveFlags(uint32_t m) override { return ld<uint32_t>(moveRec(m) + 0xd0); }
  uint32_t MoveVariety(uint32_t m) override { return ld<uint32_t>(c.m98[m & 7] + 0x14); }
  const uint8_t* MoveWamData(uint32_t, uint32_t type) override {
    val(0, kWamIsA), val(0, type);
    return c.wamIsA ? c.wam : nullptr;
  }
  uint32_t FollowMove(uint32_t m) override { return val(0, kFollow), val(0, m), c.follow; }
  void MoveFbd600(uint32_t m) override { val(0, kFbd600), val(0, m & 7); }
  const uint8_t* MeleeConfig() override { return val(0, kCfg), c.cfg; }
  void MeleeMoveStart(uint32_t m) override { val(0, kMStart), val(0, m); }
  bool MeleeManager() override { return true; }
  void MeleeMoveEnd() override { val(0, kMEnd); }
  uint8_t* HeroEvent(uint32_t hash) override { return val(0, kEvent), val(0, hash), val(0, 0x1234u), nextMsg(); }
  uint8_t* TargetEvent(uint32_t hash, uint32_t to) override { return val(0, kEventTo), val(0, hash), val(0, to), nextMsg(); }
  void EventVec(uint8_t* field, const Vec3& v) override { val(0, kEvVec), vec3(0, v), std::memcpy(field, &v, 12); }
  void StrikeDamage(const uint8_t* comp, uint32_t move, uint32_t tid) override {
    val(0, kDmgCtor), val(0, kDmgInit), val(0, kDmgFill), val(0, move);
    val(0, kDmgSend), val(0, compId(comp)), val(0, 0x200000000ull), val(0, 0x200000000ull), val(0, tid), val(0, uint8_t(1));
  }
  uint8_t* StrikeImpulse(uint32_t tid, const Vec3& d) override {
    val(0, kImpulse), val(0, tid), vec3(0, d);
    return c.impOk ? c.imp : nullptr;
  }
  void StrikeDamageEnd() override { val(0, kDmgDtor1), val(0, kDmgDtor2); }
  void StrikeEnd(const uint8_t* comp, uint32_t m) override { val(0, kStrikeEnd), val(0, compId(comp)), val(0, m); }
  const uint8_t* ActorComp(uint64_t a, uint32_t cls) override {
    val(0, kComp), val(0, idx(a)), val(0, cls);
    return c.hasComp[idx(a)][compSlot(cls)] ? c.comps[idx(a)][compSlot(cls)] : nullptr;
  }
  const uint8_t* HeroComp(uint32_t cls) override { return ActorComp(uint64_t(c.actor[0]), cls); }
  uint8_t* HeroCompMut(uint32_t cls) override { return const_cast<uint8_t*>(HeroComp(cls)); }
  void Combat228Start(uint32_t id, uint32_t b) override { val(0, kC228), val(0, id), val(0, b); }
  void Combat228End() override {
    if (ld<void*>(c.cache + 0x228)) val(0, kC228End);
  }
  void Cache1f0Flag(uint32_t f) override { val(0, kC1f0Flag), val(0, f); }
  void AdjustDir(uint64_t t, Vec3* d, uint32_t m) override {
    val(0, kAdjust), val(0, idx(t)), vec3(0, *d), val(0, m);
    d->x *= 0.5f, d->y += 0.25f;
  }
  bool Cache1f0() override { return ld<void*>(c.cache + 0x1f0) != nullptr; }
  void Cache1f0Dist(float d) override { put<float>(c.c1f0 + 0x108, d); }
  void Cache2e8Begin(uint32_t* a, uint32_t* b) override { val(0, kC2e8), *a = 0x111, *b = 0x222; }
  bool Cache2e8() override { return ld<void*>(c.cache + 0x2e8) != nullptr; }
  void Cache2e8End(uint32_t* h) override { val(0, kC2e8End), val(0, uint32_t((uint8_t*)h - pb)), val(0, *h); }
  void Cache230(uint32_t v) override {
    if (ld<void*>(c.cache + 0x230)) val(0, kC230), val(0, v);
  }
  uint8_t* Mover() override { return ld<uint8_t*>(c.cache + 0xf8); }
  void ActorSet3520520(float v) override { val(0, kActorSet), val(0, bits(v)); }
  void Actor351fd90() override { val(0, kActor351); }
  void ActorFbb030(uint32_t f) override { val(0, kActorFbb), val(0, f); }
  void Comp1013280(const uint8_t* p) override { val(0, kComp1013), val(0, compId(p)); }
  void Cache160(uint8_t v) override { c.c160[0x94] = v; }
  bool Cache160Exists() override { return ld<void*>(c.cache + 0x160) != nullptr; }
  uint32_t CacheA8Lock(uint32_t v) override { return val(0, kLock50), val(0, v), c.lockH; }
  bool CacheA8() override { return ld<void*>(c.cache + 0xa8) != nullptr; }
  void CacheA8Unlock(uint32_t h) override { val(0, kUnlock58), val(0, h); }
  void CacheF0End() override {
    if (ld<void*>(c.cache + 0xf0)) val(0, kF0a), val(0, kF0b);
  }
  bool Cache1a0() override { return ld<void*>(c.cache + 0x1a0) != nullptr; }
  void Cache1a0Target(uint64_t t) override { val(0, kC1a0T), val(0, idx(t)); }
  uint8_t Cache1a0Byte() override { return val(0, kC1a0B), uint8_t(c.c1a0b); }
  void Cache1a0End() override { val(0, kC1a0End); }
  void GraphTag(uint32_t tag, uint32_t v) override { val(0, kTag), val(0, tag), val(0, v); }
  void GraphRequest(uint32_t cls, float blend) override { val(0, kReq), val(0, cls), val(0, bits(blend)); }
  float ClipEvent(uint32_t key) override { return val(0, kClipEv), val(0, key), c.clipEv; }
  float GraphDuration() override { return val(0, kGDur), c.gdur; }
  float GraphTime() override { return val(0, kGTime), c.gtime; }
  void GraphRate(float r) override { val(0, kGRate), val(0, bits(r)); }
  int FollowSync(uint32_t cls, Vec3* out) override {
    val(0, kFS1), val(0, cls), val(0, kFS2), val(0, 0x77u);
    if (!c.entryOk) return 0;
    const bool inl = (ld<uint32_t>(c.entry + 4) & 0x2000000) || c.entry[0x36c];
    val(0, kFS3), val(0, inl ? 1u : 2u), val(0, kFS4);
    const uint8_t* x = c.xfNull[0] ? nullptr : c.xf[0];
    val(0, kFS5), val(0, x && x[0x5f] == 0 ? 0u : 9u);
    if (!c.syncOk) return 1;
    *out = c.sync;
    return 2;
  }
  uint32_t PlatformId(const uint8_t* comp) override {
    val(0, kHandle), val(0, ld<uint32_t>(comp + 0x8c));
    return c.handleOk ? ld<uint32_t>(c.hobj + 0x1c) : 0;
  }
  Vec3 StrikePoint(const uint8_t* comp) override { return val(0, kSPoint), val(0, compId(comp)), c.spoint[compId(comp) >> 4]; }
  bool AnchorBone(const uint8_t* comp, uint64_t t, uint32_t follow, Vec3* o) override {
    val(0, kFdd), val(0, compId(comp)), val(0, follow);
    if (!c.fddOk) return false;
    val(0, kAfa600), val(0, xfKind(ActorXform(t))), val(0, ld<uint32_t>(c.fddRec + 0x1c));
    val(0, kAfa210), vec3(0, {0, 0, 0});
    *o = c.bone;
    return true;
  }
  bool AnchorAdds(const uint8_t* comp) override { return val(0, kFdde), val(0, compId(comp)), c.adds; }
  Vec3 AnchorOffset(const uint8_t* comp) override { return v3(reinterpret_cast<const float*>(comp + 0x120)); }
  bool OnPlatform(uint64_t t) override { return val(0, kOnPl), val(0, idx(t)), c.onPl; }
  Vec3 PlatformPoint(const uint8_t* comp, const Vec3& p) override {
    val(0, kPPoint), val(0, comp == c.cfg + 0x300 ? 0x99u : compId(comp)), vec3(0, p);
    return {p.x + c.pOff.x, p.y + c.pOff.y, p.z + c.pOff.z};
  }
  Vec3 PlatformVector(const uint8_t*, const Vec3& at, const Vec3& v) override {
    val(0, kPVec), vec3(0, at), vec3(0, v);
    return {v.x + c.pOff.y, v.y - c.pOff.x, v.z + c.pOff.z};
  }
  uint8_t* Handle(uint32_t h) override { return val(0, kHandle), val(0, h), c.handleOk ? c.hobj : nullptr; }
  Vec3 HandlePoint(uint8_t*, const Vec3& p) override {
    val(0, kHPoint), vec3(0, p);
    return {p.x + c.hOff.x, p.y + c.hOff.y, p.z + c.hOff.z};
  }
  const uint8_t* HeroPlatform() override { return ld<const uint8_t*>(c.cache + 0x100); }
  Vec3 MoverVelocity(const uint8_t* m) override {
    val(0, kMVel), val(0, m == c.mover ? 0x99u : compId(m));
    return v3(reinterpret_cast<const float*>(m + 0x2bc + 0x40));
  }
  void SweepFilterHero() override {
    val(0, kQ1), val(0, kQ2), val(0, 0);
    if (c.qr[0]) val(0, kQ3), val(0, 0x40u);
    else val(0, kQ3), val(0, uint32_t(0 - (uint64_t)c.actor[0]));
    val(0, kQ4), val(0, 0);
  }
  void SweepFilterTarget(uint64_t t) override {
    val(0, kQ4), val(0, idx(t)), val(0, kQ2), val(0, idx(t));
    if (c.qr[idx(t)]) val(0, kQ3), val(0, uint32_t(c.actor[idx(t)] + 0x40 - c.actor[0]));
  }
  uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r, uint32_t site) override {
    val(0, kSweep), vec3(0, a), vec3(0, b), val(0, bits(r)), val(0, site);
    return gSweep++;
  }
  void SweepFilterEnd() override { val(0, kQ5); }
  void LockTarget(uint64_t t) override { val(0, kLock), val(0, idx(t)); }
  void Unlock() override {
    if (ld<void*>(c.cache + 0x1a8)) val(0, kUnlock);
  }
  bool InputAllows(uint32_t ctx) override { return val(0, kInAllows), val(0, ctx), c.inAllows; }
  bool Cache1c0() override { return ld<void*>(c.cache + 0x1c0) != nullptr; }
  bool Global99e7880() override { return ts::Oracle::get().exe.ref<uint8_t>(0x99e7880) != 0; }
  bool Global99e7881() override { return ts::Oracle::get().exe.ref<uint8_t>(0x99e7881) != 0; }
  bool Fn108ac00() override { return val(0, kFn108), c.fn108; }
  void HeroPush(const uint8_t* comp, uint64_t t, const Vec3& p) override {
    val(0, kPush), val(0, compId(comp)), val(0, idx(t)), vec3(0, p);
  }
  void DilationEnd() override { val(0, kDilEnd); }
  void CameraExit() override {
    if (ld<void*>(c.cache + 0x108)) val(0, kCamA), val(0, kCamB);
  }
  void CameraRelease() override {
    if (ld<void*>(c.cache + 0x108)) val(0, kCamRel1), val(0, kCamRel2);
  }
  void Focus9d8() override {
    val(0, kF9d8);
    if (c.f9d8Ok) val(0, kF9d8b);
  }
  void Cache110End() override {
    if (!ld<void*>(c.cache + 0x110)) return;
    val(0, kC110a), val(0, kC110b);
    if (c.c110Ok) val(0, kC110c);
  }
  void Cache250End() override {
    if (ld<void*>(c.cache + 0x250)) val(0, kC250);
  }
  void Rumble300() override { val(0, kRumble); }
  bool TmVf6f8(uint32_t a, uint32_t b) override { return val(0, kTm), val(0, 0x6f8u), val(0, a), val(0, b), c.tmRes[0]; }
  bool TmVf700() override {
    val(0, kTm), val(0, 0x700u);
    uint8_t d[0x1b] = {};
    put_bytes(0, d, sizeof d);
    return c.tmRes[1];
  }
  bool TmVf668() override { return val(0, kTm), val(0, 0x668u), c.tmRes[2]; }
  bool TmVfC8() override { return val(0, kTm), val(0, 0xc8u), c.tmRes[3]; }
  bool TmVf140(uint64_t t) override { return val(0, kTm), val(0, 0x140u), val(0, idx(t)), c.tmRes[4]; }
  bool TmVf788(uint64_t t) override { return val(0, kTm), val(0, 0x788u), val(0, idx(t)), c.tmRes[5]; }
  bool TmVfF8() override { return val(0, kTm), val(0, 0xf8u), c.tmRes[6]; }
  bool TmVf4f8(uint32_t follow, const Vec3& aim, float range) override {
    return val(0, kTm), val(0, 0x4f8u), val(0, follow), vec3(0, aim), val(0, bits(range)), c.tmRes[7];
  }
  void FallRequestCtor() override { val(0, kFallCtor); }
  bool TmVfB0() override { return val(0, kTm), val(0, 0xb0u), val(0, 0x12u), c.tmRes[8]; }
  bool TmVf68() override { return val(0, kTm), val(0, 0x68u), c.tmRes[9]; }
  uint8_t* pb = nullptr;  // the port's processor (Cache2e8End's offsets)
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_traversal_strike_oracle"};
  Rng r(31);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673ab0, (const void*)&s_stOnEnter}, {0x3674a80, (const void*)&s_procExit},  {0x3678b70, (const void*)&s_locOnEnter},
      {0x119f330, (const void*)&s_locOnExit}, {0x119e120, (const void*)&s_procFlags}, {0x29ba030, (const void*)&s_drv},
      {0x3673d70, (const void*)&s_tis},       {0x3673d20, (const void*)&s_tip},       {0x29ba820, (const void*)&s_dt},
      {0x119f3f0, (const void*)&s_proc},      {0x29ba530, (const void*)&s_isA},       {0x34d2d20, (const void*)&s_resolve},
      {0x34d2e50, (const void*)&s_idOf},      {0x29ba730, (const void*)&s_heroId},    {0x29ba760, (const void*)&s_heroPos},
      {0x378800, (const void*)&s_pos},        {0x29bea20, (const void*)&s_compA},     {0x29bd860, (const void*)&s_compB},
      {0xfbe2c0, (const void*)&s_move},       {0xfc8c70, (const void*)&s_follow},     {0xfbd600, (const void*)&s_fbd600},
      {0x10b7370, (const void*)&s_cfg},       {0x10b87a0, (const void*)&s_mStart},    {0x10b81f0, (const void*)&s_mEnd},
      {0x2a3eea0, (const void*)&s_event},     {0x2a3f080, (const void*)&s_eventTo},   {0x2ffddb0, (const void*)&s_evVec},
      {0x39ec800, (const void*)&s_dmgCtor},   {0x39ef460, (const void*)&s_dmgInit},   {0xfb8d00, (const void*)&s_dmgFill},
      {0x69bdc0, (const void*)&s_dmgSend},    {0xbe0e90, (const void*)&s_impulse},    {0x39eed40, (const void*)&s_dmgDtor1},
      {0x39ec9b0, (const void*)&s_dmgDtor2},  {0x69bd40, (const void*)&s_strikeEnd},  {0x1053810, (const void*)&s_c228},
      {0x10537b0, (const void*)&s_c228End},   {0xfb8c80, (const void*)&s_c1f0Flag},   {0xfbb590, (const void*)&s_adjust},
      {0x10ebfb0, (const void*)&s_c2e8},      {0xab25e0, (const void*)&s_c2e8End},    {0xb633e0, (const void*)&s_c230},
      {0x3520520, (const void*)&s_actorSet},  {0x351fd90, (const void*)&s_actor351},  {0xfbb030, (const void*)&s_actorFbb},
      {0x1013280, (const void*)&s_comp1013},  {0x10ba7e0, (const void*)&s_f0a},       {0x10ba8e0, (const void*)&s_f0b},
      {0x10f8ca0, (const void*)&s_c1a0T},     {0x10f8170, (const void*)&s_c1a0B},     {0x10f9020, (const void*)&s_c1a0End},
      {0x28ce990, (const void*)&s_tag},       {0x28c7080, (const void*)&s_req},       {0x3256ed0, (const void*)&s_clipEv},
      {0x28cc330, (const void*)&s_gdur},      {0x28cc750, (const void*)&s_gtime},     {0x28ce590, (const void*)&s_grate},
      {0x28ce180, (const void*)&s_fs1},       {0x28b6720, (const void*)&s_fs2},       {0x28f3b50, (const void*)&s_fs3},
      {0x2af4760, (const void*)&s_fs4},       {0x28da300, (const void*)&s_fs5},       {0x29bd7b0, (const void*)&s_handle},
      {0x62e3e0, (const void*)&s_spoint},     {0xfddcd0, (const void*)&s_fdd},        {0x2afa600, (const void*)&s_afa600},
      {0x2afa210, (const void*)&s_afa210},    {0xfdde50, (const void*)&s_fdde},       {0xf19e40, (const void*)&s_onPl},
      {0x3533c10, (const void*)&s_ppoint},    {0x3533ae0, (const void*)&s_pvec},      {0x4b0540, (const void*)&s_mvel},
      {0x2bcdee0, (const void*)&s_q1},        {0x2be4170, (const void*)&s_q2},        {0x2bd6cd0, (const void*)&s_q3},
      {0x2bd6bc0, (const void*)&s_q4},        {0x2c00900, (const void*)&s_sweep},     {0x2bd6b90, (const void*)&s_q5},
      {0xf272a0, (const void*)&s_lock},       {0xf26f10, (const void*)&s_unlock},     {0x108ac00, (const void*)&s_fn108},
      {0x15a1a40, (const void*)&s_push},      {0x2daf240, (const void*)&s_dilEnd},    {0xf7bfc0, (const void*)&s_camA},
      {0xf79850, (const void*)&s_camB},       {0x1060870, (const void*)&s_camRel1},   {0x105c660, (const void*)&s_camRel2},
      {0x9d89b0, (const void*)&s_f9d8},       {0x9d87e0, (const void*)&s_f9d8b},      {0x10390a0, (const void*)&s_c110a},
      {0x1039690, (const void*)&s_c110b},     {0x9d6ce0, (const void*)&s_c110c},      {0xf2edc0, (const void*)&s_c250},
      {0x1134e30, (const void*)&s_fallCtor},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.tmVt[0x6f8 / 8] = (const void*)&s_tm6f8;
  c.tmVt[0x700 / 8] = (const void*)&s_tm700;
  c.tmVt[0x668 / 8] = (const void*)&s_tm668;
  c.tmVt[0xc8 / 8] = (const void*)&s_tmC8;
  c.tmVt[0x140 / 8] = (const void*)&s_tm140;
  c.tmVt[0x788 / 8] = (const void*)&s_tm788;
  c.tmVt[0xf8 / 8] = (const void*)&s_tmF8;
  c.tmVt[0x4f8 / 8] = (const void*)&s_tm4f8;
  c.tmVt[0xb0 / 8] = (const void*)&s_tmB0;
  c.tmVt[0x68 / 8] = (const void*)&s_tm68;
  c.wamVt[0x40 / 8] = (const void*)&s_wamIsA;
  c.c60Vt[0x70 / 8] = (const void*)&s_inAllows;
  c.c300Vt[0x58 / 8] = (const void*)&s_rumble;
  c.cA8Vt[0x50 / 8] = (const void*)&s_lock50;
  c.cA8Vt[0x58 / 8] = (const void*)&s_unlock58;
  c.hobjVt[0x50 / 8] = (const void*)&s_hpoint;
  put64(c.tm, c.tmVt), put64(c.wam, c.wamVt), put64(c.c60, c.c60Vt), put64(c.c300, c.c300Vt);
  put64(c.cA8, c.cA8Vt), put64(c.hobj, c.hobjVt);
  // 0xa019980 holds the identity at run time
  {
    float* id = &o.exe.ref<float>(0xa019980);
    for (int q = 0; q < 16; q++) id[q] = (q % 5 == 0) ? 1.0f : 0.0f;
  }
  uint8_t& g80 = o.exe.ref<uint8_t>(0x99e7880);
  uint8_t& g81 = o.exe.ref<uint8_t>(0x99e7881);
  using FD = MSABI void (*)(void*, const void*);
  using FB = MSABI bool (*)(void*);
  using FL = MSABI void (*)(void**, int, float);
  auto o_enter = o.fn<FD>(0x13c37d0);
  auto o_exit = o.fn<FD>(0x13c38e0);
  auto o_a = o.fn<FL>(0x13c39e0);
  auto o_b = o.fn<FL>(0x13c3ab0);
  auto o_lenter = o.fn<FD>(0x13c3c00);
  auto o_check = o.fn<FB>(0x1294950);
  auto o_lexit = o.fn<FD>(0x13c3c10);
  auto o_lb = o.fn<FL>(0x13c3dd0);
  const char* names[] = {"OnEnter", "OnExit", "batch A", "batch B", "Local OnEnter", "CheckTransitions", "Local OnExit",
                         "Local batch"};
  int counts[8] = {}, trues = 0;
  static const uint32_t kNext[] = {0, 0xb23b0c0, 0xb23ada0, 0xb23c3e0, 0xb258680};
  for (int i = 0; i < n; ++i) {
    // the processor and the Local
    for (size_t w = 0x100; w < sizeof c.proc; w += 4) put<float>(c.proc + w, pick(r, -3, 6));
    put<uint32_t>(c.proc + 0x100, uint32_t(r.next() % 8));
    put<uint64_t>(c.proc + 0x104, r.chance(90) ? r.next() % 8 : r.next());
    put<uint32_t>(c.proc + 0x13c, uint32_t(r.next() % 8));
    put<uint32_t>(c.proc + 0x1a4, r.chance(50) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.proc + 0x1a8, uint32_t(r.next())), put<uint32_t>(c.proc + 0x1ac, uint32_t(r.next()));
    c.proc[0x1b4] = uint8_t(r.next()), c.proc[0x1b5] = uint8_t(r.next());
    std::memset(c.proc, 0, 0x100);
    put64(c.proc, (const void*)(img() + 0x5466c98));
    put64(c.proc + 0x10, c.actor[0]);
    put64(c.proc + 0xf0, c.cache);
    put<float>(c.proc + 0x18, r.chance(80) ? 1.0f : pick(r, 0, 2));
    put<uint32_t>(c.proc + 0x1c, uint32_t(r.next()));
    c.proc[0x25] = r.chance(85) ? 1 : uint8_t(r.next() % 4);
    for (size_t w = 0x140; w < sizeof c.local; w += 4) put<uint32_t>(c.local + w, uint32_t(r.next()));
    put<uint32_t>(c.local + 0x140, r.chance(20) ? 0 : uint32_t(r.next() % 8));
    put<uint64_t>(c.local + 0x144, r.next() % 8);
    c.local[0x14c] = r.chance(30), c.local[0x14e] = r.chance(50);
    std::memset(c.local, 0, 0x140);
    put64(c.local, (const void*)(img() + 0x5466d78));
    put64(c.local + 0x10, c.actor[0]);
    put64(c.local + 0x110, c.tm);
    put64(c.local + 0x128, c.cache);
    put<float>(c.local + 0x18, ld<float>(c.proc + 0x18));
    c.local[0x25] = c.proc[0x25];
    // the world
    std::memset(c.cache, 0, sizeof c.cache);
    put64(c.cache + 0x50, c.graph), put64(c.cache + 0x60, c.c60), put64(c.cache + 0xf8, r.chance(95) ? c.mover : nullptr);
    put64(c.cache + 0x178, c.cfg + 0x40), put64(c.cache + 0x208, c.cfg + 0x50), put64(c.cache + 0x1f0, r.chance(90) ? c.c1f0 : nullptr);
    put64(c.cache + 0x228, r.chance(80) ? c.c228 : nullptr), put64(c.cache + 0x2e8, r.chance(85) ? c.c2e8 : nullptr);
    put64(c.cache + 0x230, r.chance(50) ? c.c230 : nullptr), put64(c.cache + 0x160, r.chance(90) ? c.c160 : nullptr);
    put64(c.cache + 0xa8, r.chance(85) ? c.cA8 : nullptr), put64(c.cache + 0xf0, r.chance(60) ? c.cF0 : nullptr);
    put64(c.cache + 0x1a0, r.chance(50) ? c.c1a0 : nullptr), put64(c.cache + 0x100, r.chance(30) ? c.cfg + 0x300 : nullptr);
    put64(c.cache + 0x1a8, r.chance(80) ? c.c1a8 : nullptr), put64(c.cache + 0x1c0, r.chance(40) ? c.cfg : nullptr);
    put64(c.cache + 0x108, r.chance(80) ? c.c108 : nullptr), put64(c.cache + 0x110, r.chance(70) ? c.c110 : nullptr);
    put64(c.cache + 0x250, r.chance(50) ? c.c250 : nullptr), put64(c.cache + 0x300, c.c300);
    for (size_t w = 0xa00; w < 0xc00; w += 4) put<float>(c.cfg + w, pick(r, -1, 12));
    for (size_t w = 0; w < sizeof c.mover; w += 4) put<float>(c.mover + w, pick(r, -3, 3));
    c.mover[0x1a8] = r.chance(70);
    put<float>(c.mover + 0x2bc + 0x194, pick(r, -0.2f, 2));
    for (int a = 0; a <= kTargets; a++) {
      for (size_t w = 0; w < 0x80; w += 4) put<float>(c.xf[a] + w, pick(r, -1, 1));
      put<float>(c.xf[a] + 0x78, pick(r, -0.5f, 2));
      c.xf[a][0x5f] = r.chance(70) ? 0 : 1;
      c.xfNull[a] = r.chance(10);
      put64(c.actor[a], c.xfNull[a] ? nullptr : c.xf[a]);
      put<uint16_t>(c.actor[a] + 0x88, r.chance(50) ? 0 : 2);
      put<uint16_t>(c.actor[a] + 8, uint16_t(a + 1 + (r.next() % 3) * 0x800)), put<uint32_t>(c.actor[a] + 0xc, uint32_t(r.next()));
      c.pos[a] = vec(r, 30), c.spoint[a] = vec(r, 30);
      for (int s = 0; s < 8; s++) {
        c.hasComp[a][s] = r.chance(45);
        for (size_t w = 0; w < 0x500; w += 4) put<float>(c.comps[a][s] + w, pick(r, -3, 3));
        put<uint32_t>(c.comps[a][s] + 0x8c, uint32_t(r.next() % 16));
      }
      c.qr[a] = r.chance(70);
    }
    c.hasComp[0][6] = r.chance(70);
    for (auto& id : c.resolve) id = r.chance(25) ? -1 : int(1 + r.next() % kTargets);
    for (int m = 0; m < 8; m++) {
      c.moveOk[m] = r.chance(80);
      for (size_t w = 0; w < sizeof c.moveRec[m]; w += 4) put<uint32_t>(c.moveRec[m] + w, uint32_t(r.next()));
      put64(c.moveRec[m] + 0x90, c.m90), put64(c.moveRec[m] + 0x98, c.m98[m]);
      put<uint32_t>(c.m98[m] + 0x14, 0x100u + uint32_t(m));
    }
    put64(c.m90 + 0x258, c.wam);
    put<float>(c.wam + 0x30, pick(r, -1, 4)), put<float>(c.wam + 0x34, pick(r, -1, 3));
    c.wamIsA = r.chance(90), c.impOk = r.chance(70), c.entryOk = r.chance(70), c.syncOk = r.chance(70);
    c.handleOk = r.chance(60), c.fddOk = r.chance(70), c.adds = r.chance(50), c.onPl = r.chance(20);
    c.inAllows = r.chance(50), c.fn108 = r.chance(50), c.f9d8Ok = r.chance(50), c.c110Ok = r.chance(50);
    for (auto& b : c.tmRes) b = r.chance(20);
    g80 = r.chance(30), g81 = r.chance(70);
    put<uint32_t>(c.entry + 4, uint32_t(r.next())), c.entry[0x36c] = r.chance(30);
    put64(c.entry + 0x50, c.clip);
    put<uint32_t>(c.hobj + 0x1c, uint32_t(r.next()));
    put<uint32_t>(c.fddRec + 0x1c, uint32_t(r.next() % 64));
    c.idOfH = uint32_t(r.next()), c.follow = uint32_t(r.next() % 8), c.lockH = uint32_t(r.next()), c.c1a0b = uint32_t(r.next());
    c.tis = pick(r, -0.1f, 2), c.tip = pick(r, -0.1f, 2), c.dt = pick(r, 0, 0.05f);
    c.gdur = pick(r, 0, 2), c.gtime = pick(r, 0, 2), c.clipEv = pick(r, -1, 1);
    c.heroPos = vec(r, 30), c.bone = vec(r, 2), c.hOff = vec(r, 1), c.pOff = vec(r, 1), c.sync = vec(r, 3);
    c.next = r.chance(20) ? nullptr : (uint8_t*)img() + kNext[r.next() % 5];
    // boundary-equal sampling
    if (r.chance(5)) c.tis = 0.3f;
    if (r.chance(5)) c.tis = 0.15f;
    if (r.chance(5)) c.tis = ld<float>(c.proc + 0x174);
    if (r.chance(5)) c.heroPos = c.pos[r.next() % (kTargets + 1)];
    if (r.chance(8)) {  // the hero straight above / below the processor's target
      const uint64_t h = ld<uint64_t>(c.proc + 0x104);
      if (h < 8 && c.resolve[h] >= 0) c.heroPos.x = c.pos[c.resolve[h]].x, c.heroPos.z = c.pos[c.resolve[h]].z;
    }
    if (r.chance(8)) {  // the strike point 1.5 m from the aim (CheckTransitions' 2.25 m^2)
      const Vec3 aim{float(r.next() % 5), 2.0f, -3.0f};
      put(c.proc + 0x124, aim);
      for (auto& sp : c.spoint) sp = {aim.x + 1.5f, aim.y, aim.z};
      c.proc[0x1b4] |= 2;
    }
    // one entry
    const int which = int(r.next() % 8);
    if (which == 0) {  // MSM2 dereferences these on enter
      put64(c.cache + 0xf8, c.mover), put64(c.cache + 0x160, c.c160), put64(c.cache + 0xa8, c.cA8), c.wamIsA = true;
    }
    if (which == 3 || which == 5) put64(c.cache + 0xf8, c.mover);
    counts[which]++;
    WebRushData d{};
    for (auto& b : d.bytes) b = uint8_t(r.next());
    put<uint64_t>(d.bytes + 0x23, r.chance(90) ? r.next() % 8 : r.next());
    put<uint32_t>(d.bytes + 0x2b, uint32_t(r.next() % 8));
    if (which == 0) c.moveOk[d.bytes[0x2b] & 7] = true;
    if (which == 0 && r.chance(15)) {  // the hero straight above / below the strike's target (the impulse's 0 distance)
      const uint64_t h = ld<uint64_t>(d.bytes + 0x23);
      if (h < 8 && c.resolve[h] >= 0) c.heroPos.x = c.pos[c.resolve[h]].x, c.heroPos.z = c.pos[c.resolve[h]].z;
    }
    const float dt = r.chance(5) ? ext(r) : r.uni(0, 0.05f);
    WebRushProc pp;
    WebRushLocal pl;
    std::memcpy(&pp, c.proc, sizeof pp);
    std::memcpy(&pl, c.local, sizeof pl);
    alignas(16) uint8_t moverB[0x800], c1f0B[0x200], c160B[0x100], impB[0x180], heroCompB[0x500];
    std::memcpy(moverB, c.mover, sizeof moverB), std::memcpy(c1f0B, c.c1f0, sizeof c1f0B);
    std::memcpy(c160B, c.c160, sizeof c160B), std::memcpy(impB, c.imp, sizeof impB);
    std::memcpy(heroCompB, c.comps[0][6], sizeof heroCompB);
    for (auto& l : c.log) l.clear();
    std::memset(c.msgs, 0, sizeof c.msgs);
    c.msgN = 0;
    gSweep = 0x100;
    bool want = false;
    void* plist[1] = {c.proc};
    void* llist[1] = {c.local};
    switch (which) {
      case 0: o_enter(c.proc, d.bytes); break;
      case 1: o_exit(c.proc, c.next); break;
      case 2: o_a(plist, 1, dt); break;
      case 3: o_b(plist, 1, dt); break;
      case 4: o_lenter(c.local, d.bytes); break;
      case 5: want = o_check(c.local); break;
      case 6: o_lexit(c.local, c.next); break;
      case 7: o_lb(llist, 1, dt); break;
    }
    alignas(16) uint8_t wantProc[0x490], wantLocal[0x150], msgsW[8][0x160], moverW[0x800], c1f0W[0x200], c160W[0x100],
        impW[0x180], heroCompW[0x500];
    std::memcpy(wantProc, c.proc, sizeof wantProc), std::memcpy(wantLocal, c.local, sizeof wantLocal);
    std::memcpy(msgsW, c.msgs, sizeof msgsW), std::memcpy(moverW, c.mover, sizeof moverW);
    std::memcpy(c1f0W, c.c1f0, sizeof c1f0W), std::memcpy(c160W, c.c160, sizeof c160W);
    std::memcpy(impW, c.imp, sizeof impW), std::memcpy(heroCompW, c.comps[0][6], sizeof heroCompW);
    std::memcpy(c.proc, &pp, sizeof pp);  // the port's Processor() reads the processor in place
    std::memcpy(c.mover, moverB, sizeof moverB), std::memcpy(c.c1f0, c1f0B, sizeof c1f0B);
    std::memcpy(c.c160, c160B, sizeof c160B), std::memcpy(c.imp, impB, sizeof impB);
    std::memcpy(c.comps[0][6], heroCompB, sizeof heroCompB);
    std::memset(c.msgs, 0, sizeof c.msgs);
    c.msgN = 0;
    gSweep = 0x100;
    Port e;
    WebRushProc& port = *reinterpret_cast<WebRushProc*>(c.proc);
    e.pb = c.proc;
    bool got = false;
    switch (which) {
      case 0: TsfOnEnter(port, d, e); break;
      case 1: TsfOnExit(port, e); break;
      case 2: TsfBatchA(port, dt, e); break;
      case 3: TsfBatchB(port, dt, e); break;
      case 4: TsflOnEnter(pl, d, e); break;
      case 5: got = TsflCheckTransitions(pl, e); break;
      case 6: TsflOnExit(pl, e); break;
      case 7: TsflBatch(pl, dt, e); break;
    }
    k.eq_bytes({c.proc + 0x100, 0x390}, {wantProc + 0x100, 0x390}, names[which], i);
    k.eq_bytes({reinterpret_cast<uint8_t*>(&pl) + 0x140, 0x10}, {wantLocal + 0x140, 0x10}, "Local", i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);
    k.eq_u32(got, want, "result", i);
    k.eq_bytes({&c.msgs[0][0], sizeof c.msgs}, {&msgsW[0][0], sizeof msgsW}, "messages", i);
    k.eq_bytes({c.mover, sizeof c.mover}, {moverW, sizeof moverW}, "mover", i);
    k.eq_bytes({c.c1f0, sizeof c.c1f0}, {c1f0W, sizeof c1f0W}, "cache 0x1f0", i);
    k.eq_bytes({c.c160, sizeof c.c160}, {c160W, sizeof c160W}, "cache 0x160", i);
    k.eq_bytes({c.imp, sizeof c.imp}, {impW, sizeof impW}, "impulse", i);
    k.eq_bytes({c.comps[0][6], 0x500}, {heroCompW, 0x500}, "hero 0xb215ee0", i);
    trues += want;
    if (getenv("DBG") && (c.log[0] != c.log[1] || std::memcmp(c.proc + 0x100, wantProc + 0x100, 0x390)) && k.failed < 8) {
      std::fprintf(stderr, "case %d %s\n", i, names[which]);
      for (int w = 0; w < 2; w++) {
        std::vector<uint8_t>& l = c.log[w];
        for (size_t q = 0; q < l.size(); q++) std::fprintf(stderr, "%02x", l[q]);
        std::fprintf(stderr, "\n");
      }
      for (int q = 0x100; q < 0x490; q += 4)
        if (std::memcmp(c.proc + q, wantProc + q, 4))
          std::fprintf(stderr, "  +%03x got %08x want %08x\n", q, ld<uint32_t>(c.proc + q), ld<uint32_t>(wantProc + q));
    }
  }
  for (int w = 0; w < 8; w++) std::fprintf(stderr, "%s: %d cases\n", names[w], counts[w]);
  std::fprintf(stderr, "CheckTransitions true: %d\n", trues);
  return k.report();
}
