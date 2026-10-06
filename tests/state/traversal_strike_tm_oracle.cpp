// Oracle test of HTM +0x4f0 0x1122670 (TransitionTraversalStrike) and +0x4f8 0x11227d0 (TransitionStrikeMelee)
// (port/state/traversal_strike_tm.cpp): originals next to the port, every engine call a logging stub. Compares the
// results and the call logs (the requested transition data with +0x1d..+0x20, which MSM2 leaves as the stack had
// them, cleared; the WAM query blocks).
// Usage: state_traversal_strike_tm_oracle <recordings> <test set> [cases]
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

enum Call : uint32_t { kQInit = 1, kQuery, kHandleOf, kComp, kRequest, kHeroPos, kMove, kResolve, kColl140, kCollFlag, kCollEntry, kTm168 };

constexpr int kTargets = 3;
struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0x800], sm[0x10], cache[0x400], actor[kTargets + 1][0x100], comps[kTargets + 1][2][0x200],
      move[0x80], coll[0x10], collObj[0x10], collEnt[0x100], qFill[0x90];
  const void* tmVt[0x40] = {};
  const void* smVt[0x20] = {};
  bool hasComp[kTargets + 1][2], queryOk, moveOk, collObjOk, collFlag, collEntOk, tmRes, reqRes;
  int resolve[8];
  Vec3 heroPos;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void need(bool ok, int line) {
  if (!ok) {
    std::fprintf(stderr, "need failed at line %d\n", line);
    std::abort();
  }
}
#define NEED(x) need(x, __LINE__)
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }
int actorIndex(const void* a) {
  if (!a) return -1;
  for (int i = 0; i <= kTargets; i++)
    if (a == c.actor[i]) return i;
  NEED(false);
  return -2;
}
int slot(uint32_t cls) { return cls == 0xb23f190 ? 0 : cls == 0xc24ffc0 ? 1 : (NEED(false), 0); }
uint32_t actorId(const uint8_t* a) {
  uint16_t w;
  uint32_t d;
  std::memcpy(&w, a + 8, 2), std::memcpy(&d, a + 0xc, 4);
  return (w & 0x7ffu) << 20 | (d & 0xfffff);
}
void dataLog(int who, const uint8_t* d) {
  uint8_t b[0x31];
  std::memcpy(b, d, sizeof b);
  for (int i = 0x1d; i < 0x21; i++) b[i] = 0;
  put_bytes(who, b, sizeof b);
}

#define S() MSABI
S() void* s_qInit(uint8_t* q) { val(1, kQInit), std::memset(q, 0, 0x90); return q; }
S() bool s_query(void* o, uint8_t* q, uint32_t a, uint32_t b, void* t, uint32_t f, uint64_t z) {
  NEED(o == c.cache + 0x40 && a == 1 && b == 2 && f == 0x20 && z == 0);
  val(1, kQuery), val(1, actorIndex(t));
  std::memcpy(q, c.qFill, 0x90);
  return c.queryOk;
}
S() uint64_t* s_handleOf(uint64_t* out, const uint32_t* id) { val(1, kHandleOf), val(1, *id); *out = 0x5000 + *id; return out; }
void* comp(int a, const void* cls) {
  val(1, kComp), val(1, a), val(1, rva(cls));
  return c.hasComp[a][slot(rva(cls))] ? c.comps[a][slot(rva(cls))] : nullptr;
}
S() void* s_compA(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x58), cls); }
S() void* s_compB(uint8_t* p, const void* cls) { return comp(actorIndex(p - 0x80), cls); }
S() bool s_request(void* sm, const void* cls, const uint8_t* d) {
  NEED(sm == c.sm), val(1, kRequest), val(1, rva(cls)), dataLog(1, d);
  return c.reqRes;
}
static float gHp[3];
S() float* s_heroPos(void* tm) { NEED(tm == c.tm), val(1, kHeroPos); gHp[0] = c.heroPos.x, gHp[1] = c.heroPos.y, gHp[2] = c.heroPos.z; return gHp; }
S() void* s_move(const uint32_t* m) { return val(1, kMove), val(1, *m), c.moveOk ? (void*)c.move : nullptr; }
S() void* s_resolve(const uint32_t* id) { val(1, kResolve), val(1, *id); return *id < 8 && c.resolve[*id] >= 0 ? c.actor[c.resolve[*id]] : nullptr; }
S() void* s_coll140(void* o, uint32_t id, int32_t m1) { NEED(o == c.coll && m1 == -1), val(1, kColl140), val(1, id); return c.collObjOk ? (void*)c.collObj : nullptr; }
S() bool s_collFlag(void* o) { return NEED(o == c.collObj), val(1, kCollFlag), c.collFlag; }
S() void* s_collEntry(void* o, uint32_t id, int32_t m1) { NEED(o == c.coll + 8 && m1 == -1), val(1, kCollEntry), val(1, id); return c.collEntOk ? (void*)c.collEnt : nullptr; }
S() bool s_tm168(void* tm, const uint8_t* q) { NEED(tm == c.tm), val(1, kTm168), put_bytes(1, q, 0x90); return c.tmRes; }

struct Port final : TraversalStrikeTmEnv {
  void QueryInit(uint8_t q[0x90]) override { val(0, kQInit), std::memset(q, 0, 0x90); }
  bool WamQuery(uint8_t q[0x90], uint64_t t) override {
    val(0, kQuery), val(0, actorIndex((void*)t));
    std::memcpy(q, c.qFill, 0x90);
    return c.queryOk;
  }
  uint64_t TargetHandle(uint32_t id) override { return val(0, kHandleOf), val(0, id), 0x5000ull + id; }
  uint32_t ActorId(uint64_t a) override { return actorId(reinterpret_cast<const uint8_t*>(a)); }
  const uint8_t* HeroComp(uint32_t cls) override { return ActorComp(uint64_t(c.actor[0]), cls); }
  const uint8_t* ActorComp(uint64_t a, uint32_t cls) override {
    const int i = actorIndex((void*)a);
    val(0, kComp), val(0, i), val(0, cls);
    return c.hasComp[i][slot(cls)] ? c.comps[i][slot(cls)] : nullptr;
  }
  bool RequestState(uint32_t cls, const uint8_t* d) override { return val(0, kRequest), val(0, cls), dataLog(0, d), c.reqRes; }
  uint32_t TmF7c0() override { uint32_t v; std::memcpy(&v, c.tm + 0x7c0, 4); return v; }
  Vec3 HeroPosition() override { return val(0, kHeroPos), c.heroPos; }
  bool MoveExists(uint32_t m) override { return val(0, kMove), val(0, m), c.moveOk; }
  int32_t MoveTargetCount(uint32_t) override { int32_t v; std::memcpy(&v, c.move + 0x68, 4); return v; }
  uint32_t MoveTarget0(uint32_t) override { uint32_t v; std::memcpy(&v, c.move + 0x60, 4); return v; }
  uint64_t Resolve(uint32_t id) override { return val(0, kResolve), val(0, id), uint64_t(id < 8 && c.resolve[id] >= 0 ? c.actor[c.resolve[id]] : nullptr); }
  const uint8_t* Coll140(uint32_t id) override { return val(0, kColl140), val(0, id), c.collObjOk ? c.collObj : nullptr; }
  bool Coll140Flag(const uint8_t*) override { return val(0, kCollFlag), c.collFlag; }
  const uint8_t* CollEntry(uint32_t id) override { return val(0, kCollEntry), val(0, id), c.collEntOk ? c.collEnt : nullptr; }
  bool TmVf168(const uint8_t q[0x90]) override { return val(0, kTm168), put_bytes(0, q, 0x90), c.tmRes; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_traversal_strike_tm_oracle"};
  Rng r(37);
  const std::pair<uint32_t, const void*> patches[] = {
      {0xfc5590, (const void*)&s_qInit},     {0xfc7740, (const void*)&s_query},     {0x34d2ae0, (const void*)&s_handleOf},
      {0x29bea20, (const void*)&s_compA},    {0x29bd860, (const void*)&s_compB},    {0x29ba760, (const void*)&s_heroPos},
      {0xfbe2c0, (const void*)&s_move},      {0x28a8970, (const void*)&s_resolve},  {0x33d9820, (const void*)&s_coll140},
      {0x33d9950, (const void*)&s_collFlag}, {0x10d2f20, (const void*)&s_collEntry},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.tmVt[0x168 / 8] = (const void*)&s_tm168;
  c.smVt[0x50 / 8] = (const void*)&s_request;
  put64(c.tm, c.tmVt), put64(c.sm, c.smVt);
  put64(c.tm + 0x10, c.actor[0]), put64(c.tm + 0x50, c.sm), put64(c.tm + 0x658, c.cache);
  put64(c.cache + 0x208, c.cache + 0x40), put64(c.cache + 0x140, c.coll), put64(c.cache + 0x130, c.coll + 8);
  const TraversalStrikeIds ids{o.exe.ref<uint32_t>(0xb23f96c), o.exe.ref<uint32_t>(0xb2585fc)};
  using F40 = MSABI bool (*)(void*, void*);
  using F48 = MSABI bool (*)(void*, uint32_t, const float*, float);
  auto o_4f0 = o.fn<F40>(0x1122670);
  auto o_4f8 = o.fn<F48>(0x11227d0);
  int trues[2] = {}, counts[2] = {};
  for (int i = 0; i < n; ++i) {
    put<uint32_t>(c.tm + 0x7c0, r.chance(80) ? 0 : uint32_t(r.next()));
    for (int a = 0; a <= kTargets; a++) {
      put<uint16_t>(c.actor[a] + 0x88, r.chance(50) ? 0 : 2);
      put<uint16_t>(c.actor[a] + 8, uint16_t(r.next())), put<uint32_t>(c.actor[a] + 0xc, uint32_t(r.next()));
      for (int s = 0; s < 2; s++) {
        c.hasComp[a][s] = r.chance(50);
        for (auto& b : c.comps[a][s]) b = uint8_t(r.next());
      }
    }
    for (auto& id : c.resolve) id = r.chance(30) ? -1 : int(1 + r.next() % kTargets);
    for (auto& b : c.qFill) b = uint8_t(r.next());
    put<int32_t>(c.qFill + 0x14, int32_t(r.next() % 4) - 1);
    for (auto& b : c.move) b = uint8_t(r.next());
    put<int32_t>(c.move + 0x68, int32_t(r.next() % 4) - 1), put<uint32_t>(c.move + 0x60, uint32_t(r.next() % 10));
    for (auto& b : c.collEnt) b = uint8_t(r.chance(60) ? 0 : 1);
    c.queryOk = r.chance(70), c.moveOk = r.chance(70), c.collObjOk = r.chance(50), c.collFlag = r.chance(50);
    c.collEntOk = r.chance(60), c.tmRes = r.chance(50), c.reqRes = r.chance(50);
    c.heroPos = {pick(r, -10, 10), pick(r, -10, 10), pick(r, -10, 10)};
    const int which = int(r.next() % 2);
    counts[which]++;
    uint64_t target = r.chance(15) ? 0 : uint64_t(c.actor[1 + r.next() % kTargets]);
    const uint32_t follow = r.chance(10) ? 0 : uint32_t(r.next() % 10);
    Vec3 aim{c.heroPos.x + pick(r, -4, 4), c.heroPos.y + pick(r, -4, 4), c.heroPos.z + pick(r, -4, 4)};
    float range = r.chance(20) ? -1.0f : pick(r, 0, 5);
    if (r.chance(5)) aim = {c.heroPos.x + 3.0f, c.heroPos.y, c.heroPos.z}, range = r.chance(50) ? -1.0f : 3.0f;
    for (auto& l : c.log) l.clear();
    bool want = which == 0 ? o_4f0(c.tm, (void*)target) : o_4f8(c.tm, follow, &aim.x, range);
    Port e;
    bool got = which == 0 ? TransitionTraversalStrike(target, ids, e) : TransitionStrikeMelee(follow, aim, range, e);
    k.eq_bytes(c.log[0], c.log[1], which == 0 ? "+0x4f0 calls" : "+0x4f8 calls", i);
    k.eq_u32(got, want, "result", i);
    trues[which] += want;
  }
  std::fprintf(stderr, "+0x4f0: %d cases, %d true; +0x4f8: %d cases, %d true\n", counts[0], trues[0], counts[1], trues[1]);
  return k.report();
}
