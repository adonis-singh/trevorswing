// Oracle test of the HeroTransitionManager's melee transitions (port/state/melee_transition.cpp,
// msm2/melee_transition.h): +0x168 0x1108c30 (every HeroStateType branch, with and without targets), +0x170 0x1108b50
// and +0x148 0x11083e0. The originals run from Spider-Man2.exe with the transition data constructors (0x1248d40 and
// its subclasses, 0x119e0f0, 0x123bd30, 0x123d010, 0x127f9f0, 0x124d2f0 / 0x124d8a0, 0x1243f30 on JumpData_Ctor),
// JumpData_SetDirection / SetType, Normalize, LinearStep, 0x107ddc0 and 0xfc8c30 running for real; the WAM move lookup
// 0xfbe2c0, 0xf1f570, 0xfb9650, 0x28a8970, the component lookups 0x29bd860 / 0x29bea20, 0xfdde50, 0xfddcd0,
// 0xf19de0, 0xfb55c0, 0x10c8cf0, EntityHandle_FromEntity, 0xfc5590 / 0xfc7740, 0x28cc750, the HeroStateType's
// virtuals, the state machine's request and the TM virtuals are logging stubs. Random queries, moves, HeroStateTypes,
// targets, TM words and movers; compares results, call logs (with the requests' data bytes), the move, TM +0xb60 /
// +0xb74 and [cache+0x1f0] +0x128. Needs the game files.
// Usage: state_melee_transition_oracle <recordings> <test set> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

#include "msm2/melee_transition.h"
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
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float m) { return {pick(r, -m, m), pick(r, -m, m), pick(r, -m, m)}; }
Vec3 unitXZ(Rng& r) { return Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}); }

enum Call : uint32_t {
  kMove = 1, kBusy, kStance, kActor, kComp, kFlag, kSub, kHash, kIsA, kInterest, kOnGround, kHeld, kHandle, kRequest,
  kTmVf, kQuery, kGraphTime, kAttack,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, mover[0x780] = {}, comp1f0[0x200] = {}, comp80[0x80] = {},
                      holder[0x600] = {}, cfg[0x800] = {}, move[0x1c0] = {}, action[0x300] = {}, hstObj[0x80] = {},
                      sm[0x20] = {}, busyObj[0x10] = {}, hero[0x10] = {}, actor[0x90] = {}, comp[0x200] = {},
                      subObj[0x40] = {}, throwObj[0x10] = {}, bot[0x10] = {}, picker[0x340] = {}, graph[0x10] = {};
  const void* smVt[0x20] = {};
  const void* hstVt[0x20] = {};
  const void* tmVt[0x100] = {};
  bool hasMove, busy, reqResult, hasActor, hasComp, flag, hasSub, isA, interest, hasThrowBot, tmResult, query,
      attack;
  uint8_t onGround;
  uint32_t stance, hash, sub;
  int requests;
  uint64_t botHandle;
  float graphTime;
  uint8_t queryFill[0x90];
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }

// The requests' data with the bytes their constructors leave unwritten cleared.
const std::map<uint32_t, uint32_t> kDataSize = {
    {0xb23ea10, 0x44}, {0xb23a450, 0x3b}, {0xb23a570, 0x30}, {0xb23c1c0, 0x3f}, {0xb23bfc0, 0x3f},
    {0xb23c3e0, 0x3f}, {0xb23b4d0, 0x3f}, {0xb23c5d0, 0x3f}, {0xb23b2c0, 0x67}, {0xb23ada0, 0xbb}};
void logData(int who, uint32_t cls, const uint8_t* d) {
  std::vector<uint8_t> b(d, d + kDataSize.at(cls));
  for (size_t i = 0x1d; i < 0x21; i++) b[i] = 0;
  if (cls == 0xb23ea10) {
    b[0x23] = 0;
    b[0x40] &= 3;
    b[0x41] = b[0x42] = b[0x43] = 0;
  } else if (cls == 0xb23a570) {
    b[0x23] = b[0x2e] = b[0x2f] = 0;
  } else if (cls == 0xb23ada0) {
    b[0x23] = b[0x93] = b[0x9b] = 0;
    b[0x9a] &= 3;  // JumpData_Ctor clears bits 0, 1 only
  }
  val(who, kRequest), val(who, cls), put_bytes(who, b.data(), b.size());
}

// ---- the original's callees
MSABI void* s_move(const uint8_t* q) {
  val(1, kMove), val(1, ld<uint32_t>(q));
  return c.hasMove ? c.move : nullptr;
}
MSABI void* s_busy(void* o) {
  need(o == c.busyObj);
  val(1, kBusy);
  return c.busy ? c.busyObj : nullptr;
}
MSABI uint32_t s_stance(void* comp) {
  need(comp == c.comp1f0);
  val(1, kStance);
  return c.stance;
}
MSABI void* s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  return c.hasActor ? c.actor : nullptr;
}
void* comp(const void* cls) {
  const uint32_t k = uint32_t(uint64_t(cls) - img());
  val(1, kComp), val(1, k);
  return k == 0xb2173d0 && c.hasComp ? c.comp : nullptr;
}
MSABI void* s_compA(const uint8_t* p, const void* cls) { return need(p == c.actor + 0x58), comp(cls); }
MSABI void* s_compB(const uint8_t* p, const void* cls) { return need(p == c.actor + 0x80), comp(cls); }
MSABI bool s_flag(const void* o) { return need(o == c.comp), val(1, kFlag), c.flag; }
MSABI void* s_sub(const void* o, const void* hero, uint32_t move) {
  need(o == c.comp && hero == c.hero);
  val(1, kSub), val(1, move);
  return c.hasSub ? c.subObj : nullptr;
}
MSABI uint32_t s_hash(const void* o) { return need(o == c.hstObj), val(1, kHash), c.hash; }
MSABI bool s_isA(const void* o, uint32_t h) { return need(o == c.hstObj), val(1, kIsA), val(1, h), c.isA; }
MSABI bool s_interest(const void* a, uint32_t mask) {
  need(a == c.actor);
  val(1, kInterest), val(1, mask);
  return c.interest;
}
MSABI uint8_t s_onGround(const void* a) { return need(a == c.actor), val(1, kOnGround), c.onGround; }
MSABI void* s_held(const void* o) {
  need(o == c.throwObj);
  val(1, kHeld);
  return c.hasThrowBot ? c.bot : nullptr;
}
MSABI uint64_t* s_handle(uint64_t* out, const void* e) {
  need(e == c.bot);
  val(1, kHandle);
  *out = c.botHandle;
  return out;
}
MSABI bool s_request(void* sm, const void* cls, const uint8_t* data) {
  need(sm == c.sm);
  c.requests++;
  logData(1, uint32_t(uint64_t(cls) - img()), data);
  return c.reqResult;
}
template <int Slot>
MSABI bool s_tmVf(void* tm, const uint8_t* q) {
  need(tm == c.tm);
  val(1, kTmVf), val(1, Slot), put_bytes(1, q, 0x90);
  return c.tmResult;
}
// 0x1108b50's
MSABI void* s_attackInit(uint8_t* q) {
  std::memset(q, 0xcd, 0x90);
  return q;
}
MSABI bool s_attackQuery(void* p, uint8_t* q, uint64_t a3, uint64_t a4, uint64_t a5, uint32_t a6, uint64_t a7) {
  need(p == c.picker && a3 == 0 && a4 == 0 && a5 == 0 && a6 == 0 && a7 == 0);
  val(1, kQuery);
  std::memcpy(q, c.queryFill, 0x90);
  return c.query;
}
// 0x11083e0's
MSABI float s_graphTime(const void* g, uint32_t a) { return need(g == c.graph && a == 0), val(1, kGraphTime), c.graphTime; }
MSABI bool s_attack(void* tm, const void* target, uint8_t one, uint64_t zero) {
  need(tm == c.tm && target == c.actor && one == 1 && zero == 0);
  val(1, kAttack);
  return c.attack;
}

// ---- the port's env
struct Port final : MeleeTransitionEnv {
  WamMove* Move(const WamAttack& q) override {
    val(0, kMove), val(0, q.move);
    return c.hasMove ? reinterpret_cast<WamMove*>(c.move) : nullptr;
  }
  bool Busy() override { return val(0, kBusy), c.busy; }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
  void SetUserF128(uint32_t v) override { put(c.comp1f0 + 0x128, v); }
  bool TargetActor(uint32_t t) override { return val(0, kActor), val(0, t), c.hasActor; }
  bool WamTarget(uint32_t) override { return val(0, kComp), val(0, 0xb2173d0u), c.hasComp; }
  bool WamTargetFlag(uint32_t) override { return val(0, kFlag), c.flag; }
  bool WamTargetSub(uint32_t, uint32_t move, uint32_t* sub) override {
    val(0, kSub), val(0, move);
    if (!c.hasSub) return false;
    *sub = c.sub;
    return true;
  }
  uint32_t StateTypeHash(const WamMove&) override { return val(0, kHash), c.hash; }
  const MeleeAirStateType* AirStateType(const WamMove&) override {
    val(0, kIsA), val(0, 0xa8b625e1u);
    return c.isA ? reinterpret_cast<const MeleeAirStateType*>(c.hstObj) : nullptr;
  }
  bool ActionF1f2(const WamMove&) override { return c.action[0x1f2] != 0; }
  bool TargetInterest(uint32_t) override { return val(0, kInterest), val(0, 1u), c.interest; }
  uint8_t TargetOnGround(uint32_t) override { return val(0, kOnGround), c.onGround; }
  uint32_t Stance() override { return val(0, kStance), c.stance; }
  const AirMotionMover& Mover() override { return *reinterpret_cast<const AirMotionMover*>(c.mover); }
  const float* KeepConfig() override { return reinterpret_cast<const float*>(c.cfg + 0x780); }
  bool HasThrow() override { return ld<uint64_t>(c.cache + 0x1c0) != 0; }
  bool HeldBot(uint64_t* h) override {
    val(0, kHeld);
    if (!c.hasThrowBot) return false;
    val(0, kHandle);
    *h = c.botHandle;
    return true;
  }
  bool req(uint32_t cls, const void* d) {
    logData(0, cls, static_cast<const uint8_t*>(d));
    return c.reqResult;
  }
  bool RequestThrowHeldBot(const ThrowHeldBotData& d) override { return req(0xb23ea10, &d); }
  bool RequestGroundPound(const GroundPoundData& d) override { return req(0xb23a450, &d); }
  bool RequestGroundPoundLand(const GroundPoundLandData& d) override { return req(0xb23a570, &d); }
  bool RequestSyncedToPerch(const MeleeData& d) override { return req(0xb23c1c0, &d); }
  bool RequestSynced(const MeleeData& d) override { return req(0xb23bfc0, &d); }
  bool RequestTweakSync(const MeleeData& d) override { return req(0xb23c3e0, &d); }
  bool RequestIronWhiplash(const MeleeData& d) override { return req(0xb23b4d0, &d); }
  bool RequestUnsynced(const MeleeData& d) override { return req(0xb23c5d0, &d); }
  bool RequestIntoCollision(const MeleeIntoCollisionData& d) override { return req(0xb23b2c0, &d); }
  bool RequestMeleeAir(const MeleeAirData& d) override { return req(0xb23ada0, &d); }
  bool vf(int slot, const WamAttack& q) {
    val(0, kTmVf), val(0, slot), put_bytes(0, &q, 0x90);
    return c.tmResult;
  }
  bool VaultIntro(const WamAttack& q) override { return vf(0x180, q); }
  bool Pivot(const WamAttack& q) override { return vf(0x188, q); }
  bool WebLineFire(const WamAttack& q) override { return vf(0x190, q); }
  bool WebStrikeIntro(const WamAttack& q) override { return vf(0x198, q); }
  bool SymbioteStrike(const WamAttack& q) override { return vf(0x1a8, q); }
  bool JumpMelee(const WamAttack& q) override { return vf(0x1b0, q); }
};

struct AttackPort final : MeleeAttackEnv {
  bool Busy() override { return val(0, kBusy), c.busy; }
  bool Query(WamAttack& q) override {
    std::memset(&q, 0xcd, sizeof q);
    if (!ld<uint64_t>(c.cache + 0x208)) return false;
    val(0, kQuery);
    std::memcpy(&q, c.queryFill, sizeof q);
    return c.query;
  }
  bool Move(const WamAttack& q) override { return val(0, kMove), val(0, q.move), c.hasMove; }
  bool Melee(const WamAttack& q) override {
    val(0, kTmVf), val(0, 0x168), put_bytes(0, &q, 0x90);
    return c.tmResult;
  }
};

struct TargetPort final : MeleeTargetEnv {
  bool LockOn(float* f08) override {
    if (!ld<uint32_t>(c.picker + 0x2f8)) return false;
    *f08 = ld<float>(c.picker + 0x300);
    return true;
  }
  float GraphTime() override { return val(0, kGraphTime), c.graphTime; }
  bool Attack() override { return val(0, kAttack), c.attack; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_melee_transition_oracle"};
  Rng r(7);

  const std::pair<uint32_t, const void*> patches[] = {
      {0xfbe2c0, (const void*)&s_move},       {0xf1f570, (const void*)&s_busy},     {0xfb9650, (const void*)&s_stance},
      {0x28a8970, (const void*)&s_actor},     {0x29bea20, (const void*)&s_compA},   {0x29bd860, (const void*)&s_compB},
      {0xfdde50, (const void*)&s_flag},       {0xfddcd0, (const void*)&s_sub},      {0xf19de0, (const void*)&s_interest},
      {0xfb55c0, (const void*)&s_onGround},   {0x10c8cf0, (const void*)&s_held},    {0x34d2ea0, (const void*)&s_handle},
      {0xfc5590, (const void*)&s_attackInit}, {0xfc7740, (const void*)&s_attackQuery},
      {0x28cc750, (const void*)&s_graphTime},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.smVt[0x50 / 8] = (const void*)&s_request;
  c.hstVt[0x8 / 8] = (const void*)&s_hash;
  c.hstVt[0x40 / 8] = (const void*)&s_isA;
  c.tmVt[0x140 / 8] = (const void*)&s_attack;
  c.tmVt[0x168 / 8] = (const void*)&s_tmVf<0x168>;
  c.tmVt[0x180 / 8] = (const void*)&s_tmVf<0x180>;
  c.tmVt[0x188 / 8] = (const void*)&s_tmVf<0x188>;
  c.tmVt[0x190 / 8] = (const void*)&s_tmVf<0x190>;
  c.tmVt[0x198 / 8] = (const void*)&s_tmVf<0x198>;
  c.tmVt[0x1a8 / 8] = (const void*)&s_tmVf<0x1a8>;
  c.tmVt[0x1b0 / 8] = (const void*)&s_tmVf<0x1b0>;
  put64(c.tm, c.tmVt);
  put64(c.sm, c.smVt);
  put64(c.hstObj, c.hstVt);
  put64(c.tm + 0x10, c.hero);
  put64(c.tm + 0x50, c.sm);
  put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x2d8, c.busyObj);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x1f0, c.comp1f0);
  put64(c.cache + 0x80, c.comp80);
  put64(c.cache + 0x50, c.graph);
  put64(c.comp80 + 0x48, c.holder);
  put64(c.holder + 0x558, c.cfg);
  put64(c.move + 0x90, c.action);
  put64(c.action + 0x258, c.hstObj);

  MeleeTransitionGlobals g;
  const std::pair<uint32_t, uint32_t*> ids[] = {
      {0xb23c03c, &g.synced},       {0xb23c23c, &g.syncedToPerch},   {0xb23c45c, &g.tweakSync},
      {0xb23b54c, &g.ironWhiplash}, {0xb23c64c, &g.unsynced},        {0xb23b33c, &g.intoCollision},
      {0xb23a4cc, &g.groundPound},  {0xb23a5ec, &g.groundPoundLand}, {0xb23ea8c, &g.throwHeldBot},
      {0xb23ae1c, &g.meleeAir}};
  for (auto [rva, p] : ids) *p = o.exe.ref<uint32_t>(rva) = uint32_t(r.next());
  uint32_t& frame = o.exe.ref<uint32_t>(0xc10e708);
  static const uint32_t kHashes[] = {
      kWamStateThrowHeldBot, kWamStateGroundPound, kWamStateSyncedToPerch, kWamStateSynced,   kWamStateVaultIntro,
      kWamStateSymbioteStrike, kWamStateWebLineFire, kWamStateJump,        kWamStateTweakSync, kWamStateAir,
      kWamStateIronWhiplash, kWamStateIntoCollision, kWamStateWebStrikeIntro, kWamStateGroundPoundLand,
      kWamStatePivot,        kWamStateUnsynced,      0xd2d90fac,            0x12345678};

  // ---- 0x1108c30
  auto o_melee = o.fn<MSABI bool (*)(void*, const void*)>(0x1108c30);
  std::map<uint32_t, int> byHash, reqByHash;
  int nTarget = 0, nAirTarget = 0, nDirFill = 0;
  for (int i = 0; i < n; ++i) {
    put<uint32_t>(c.tm + 0x7c0, r.chance(75) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0x7c4, r.chance(70) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0x7c8, r.chance(75) ? 0 : uint32_t(r.next()));
    const Vec3 facing = unitXZ(r), stick = unitXZ(r);
    put(c.tm + 0x700, facing);
    put(c.tm + 0x760, stick);
    put<float>(c.tm + 0x7d4, r.chance(40) ? 0.0f : r.chance(5) ? 0.01f : pick(r, 0, 1));
    for (int w = 0; w < 3; w++) put<uint32_t>(c.tm + 0x784 + 4 * w, uint32_t(r.next()));
    put<uint32_t>(c.tm + 0xb60, 0xdeadbeef);
    frame = uint32_t(r.next());
    for (int w = 0; w < 0x1c0; w += 4) put<uint32_t>(c.move + w, uint32_t(r.next()));
    put64(c.move + 0x90, c.action);
    const Vec3 mdir = r.chance(50) ? Vec3{0, 0, 0} : r.chance(5) ? Vec3{NAN, 0, 0} : unitXZ(r);
    put(c.move + 0x14, mdir);
    put<uint32_t>(c.move + 0xd0, r.chance(70) ? 4u : uint32_t(r.next()));
    c.move[0x1b8] = r.chance(80) ? 0 : uint8_t(r.next());
    c.action[0x1f2] = r.chance(50) ? 0 : uint8_t(r.next());
    MeleeAirStateType hst{};
    hst.keepMomentum = r.chance(70);
    hst.rateScaleToSpeed = r.chance(15);
    hst.maxInitialSpeed = r.chance(50) ? -1.0f : pick(r, 0, 20);
    std::memcpy(c.hstObj + 0x28, reinterpret_cast<const uint8_t*>(&hst) + 0x28, 0x70 - 0x28);
    put<float>(c.cfg + 0x780, pick(r, 0, 40));
    put<float>(c.cfg + 0x784, pick(r, 0, 40));
    put<float>(c.cfg + 0x788, r.chance(20) ? -1.0f : pick(r, 0, 5));
    AirMotionMover& mv = *reinterpret_cast<AirMotionMover*>(c.mover);
    mv.pos = vec(r, 100);
    const Vec3 step = r.chance(10) ? Vec3{0, 0, 0} : vec(r, 0.6f);
    mv.prevPos = {mv.pos.x - step.x, mv.pos.y - step.y, mv.pos.z - step.z};
    mv.platDisp = r.chance(80) ? Vec3{0, 0, 0} : vec(r, 0.05f);
    mv.dt = r.chance(5) ? ext(r) : r.chance(50) ? 1.0f / 60 : r.uni(0, 0.05f);
    put<float>(c.mover + 0x6dc, pick(r, -2, 2));
    WamAttack q;
    for (int w = 0; w < 0x90; w += 4) put<uint32_t>(reinterpret_cast<uint8_t*>(&q) + w, uint32_t(r.next()));
    q.targetCount = r.chance(50) ? 0 : int32_t(r.next() % 4) - 1;
    if (r.chance(20)) std::memset(q.f18, 0, 4);
    c.hasMove = r.chance(95), c.busy = r.chance(5), c.reqResult = r.chance(80), c.tmResult = r.chance(60);
    c.hasActor = r.chance(80), c.hasComp = r.chance(80), c.flag = r.chance(50), c.hasSub = r.chance(60);
    c.sub = uint32_t(r.next()), put<uint32_t>(c.subObj + 0x1c, c.sub);
    c.interest = r.chance(50), c.onGround = uint8_t(r.chance(50)), c.hasThrowBot = r.chance(80);
    c.botHandle = r.next(), c.stance = uint32_t(r.next()), c.isA = true;
    c.hash = kHashes[r.next() % (sizeof kHashes / sizeof kHashes[0])];
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 3);
    put64(c.cache + 0x1c0, r.chance(85) ? c.throwObj : nullptr);
    put<uint32_t>(c.comp1f0 + 0x128, 0x12345678);
    const bool nullQuery = r.chance(1);

    uint8_t moveStart[0x1c0];
    std::memcpy(moveStart, c.move, sizeof moveStart);
    for (auto& l : c.log) l.clear();
    c.requests = 0;
    const bool want = o_melee(c.tm, nullQuery ? nullptr : &q);
    const uint32_t wantB60 = ld<uint32_t>(c.tm + 0xb60), want128 = ld<uint32_t>(c.comp1f0 + 0x128);
    uint8_t moveWant[0x1c0];
    std::memcpy(moveWant, c.move, sizeof moveWant);
    std::memcpy(c.move, moveStart, sizeof moveStart);
    put<uint32_t>(c.comp1f0 + 0x128, 0x12345678);

    MeleeTm t{ld<uint32_t>(c.tm + 0x7c0), ld<uint32_t>(c.tm + 0x7c4), ld<uint32_t>(c.tm + 0x7c8), facing, stick,
              ld<float>(c.tm + 0x7d4), {}};
    std::memcpy(t.f784, c.tm + 0x784, 12);
    uint32_t b60 = 0xdeadbeef;
    Port port;
    const bool got = TransitionMelee(nullQuery ? nullptr : &q, t, frame, b60, g, port);
    k.eq_u32(got, want, "0x1108c30 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1108c30 calls", i);
    k.eq_u32(b60, wantB60, "0x1108c30 TM +0xb60", i);
    k.eq_u32(ld<uint32_t>(c.comp1f0 + 0x128), want128, "0x1108c30 [cache+0x1f0] +0x128", i);
    k.eq_bytes({c.move, sizeof moveWant}, {moveWant, sizeof moveWant}, "0x1108c30 move", i);
    if (getenv("DBG") && c.log[0] != c.log[1]) {
      std::fprintf(stderr, "case %d hash %08x\n", i, c.hash);
      for (int w = 0; w < 2; w++) {
        for (size_t b = 0; b < c.log[w].size(); b++) std::fprintf(stderr, "%02x", c.log[w][b]);
        std::fprintf(stderr, "\n");
      }
    }
    const bool requested = c.requests != 0;
    byHash[c.hash]++;
    reqByHash[c.hash] += requested;
    nTarget += q.targetCount >= 1 && c.hasActor && !nullQuery;
    nAirTarget += c.hash == kWamStateAir && requested && q.targetCount >= 1 && c.hasActor;
    nDirFill += !nullQuery && c.hasMove && std::memcmp(moveWant + 0x14, moveStart + 0x14, 12) != 0;
  }
  std::fprintf(stderr, "0x1108c30: %d cases, %d with a target actor, %d direction fills; Air requests with a target %d\n",
               n, nTarget, nDirFill, nAirTarget);
  for (auto [h, cnt] : byHash) std::fprintf(stderr, "  %08x: %d cases, %d requests\n", h, cnt, reqByHash[h]);

  // ---- 0x1108b50
  auto o_attack = o.fn<MSABI bool (*)(void*)>(0x1108b50);
  int attacks = 0;
  for (int i = 0; i < n / 4; ++i) {
    put<uint32_t>(c.tm + 0x7c0, r.chance(70) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.tm + 0xb60, 0xdeadbeef);
    put<uint32_t>(c.tm + 0xb74, 0xdeadbeef);
    frame = uint32_t(r.next());
    put64(c.cache + 0x208, r.chance(90) ? c.picker : nullptr);
    for (auto& b : c.queryFill) b = uint8_t(r.next());
    c.busy = r.chance(10), c.query = r.chance(70), c.hasMove = r.chance(80), c.tmResult = r.chance(50);
    for (auto& l : c.log) l.clear();
    const bool want = o_attack(c.tm);
    const uint32_t wB60 = ld<uint32_t>(c.tm + 0xb60), wB74 = ld<uint32_t>(c.tm + 0xb74);
    uint32_t b60 = 0xdeadbeef, b74 = 0xdeadbeef;
    AttackPort ap;
    const bool got = TmMeleeAttack(ld<uint32_t>(c.tm + 0x7c0), frame, b60, b74, ap);
    k.eq_u32(got, want, "0x1108b50 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1108b50 calls", i);
    k.eq_u32(b60, wB60, "0x1108b50 TM +0xb60", i);
    k.eq_u32(b74, wB74, "0x1108b50 TM +0xb74", i);
    attacks += want;
  }
  std::fprintf(stderr, "0x1108b50: %d cases, %d true\n", n / 4, attacks);

  // ---- 0x11083e0
  using TargetFn = MSABI bool (*)(void*, const void*, const void*, float, uint8_t, uint8_t*);
  auto o_target = o.fn<TargetFn>(0x11083e0);
  put64(c.cache + 0x208, c.picker);
  auto tval = [&](void) { return r.chance(10) ? ext(r) : r.uni(-0.5f, 2.5f); };
  int targets = 0, outs = 0;
  for (int i = 0; i < n; ++i) {
    put<uint32_t>(c.picker + 0x2f8, r.chance(30) ? 0 : uint32_t(r.next()));
    put<float>(c.picker + 0x300, tval());
    TransitionWindow w;
    for (auto& s : w.start) s = tval();
    w.end = tval(), w.lockFrom = tval(), w.lockTo = tval(), w.combo = tval();
    w.mask = uint32_t(r.next());
    const float time = r.chance(30) ? -1.0f : tval();
    const uint8_t impact = uint8_t(r.chance(50));
    const bool target = r.chance(80);
    c.graphTime = tval(), c.attack = r.chance(50);
    uint8_t outW = 0x55, outG = 0x55;
    for (auto& l : c.log) l.clear();
    const bool want = o_target(c.tm, target ? c.actor : nullptr, &w, time, impact, &outW);
    TargetPort tp;
    const bool got = TmMeleeTarget(target, w, time, impact, &outG, tp);
    k.eq_u32(got, want, "0x11083e0 result", i);
    k.eq_u32(outG, outW, "0x11083e0 out", i);
    k.eq_bytes(c.log[0], c.log[1], "0x11083e0 calls", i);
    targets += want;
    outs += outW;
  }
  std::fprintf(stderr, "0x11083e0: %d cases, %d true, %d out set\n", n, targets, outs);
  return k.report();
}
