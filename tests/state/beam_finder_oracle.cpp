// Oracle test of Hero::BeamPathFinder (port/state/beam_finder.cpp): Inputs 0xf96a30, Entry 0xf95670, Distances
// 0xf937b0, Issue 0xf94030, Hop 0xf96cc0, Results 0xf953f0, the results pass 0xf96510, the refresh 0xf97800, the
// activate 0xf95290 and the queries 0xf93c60 / 0xf93d70 / 0xf97850, with AngleBetween 0x31272c0 and Normalize
// 0x38a3d0 native. The exe runs on a fake finder, actor, cache, ledge entities and hunter list; its engine calls
// (the stick, AvailableLength, the LedgeRef operations, NextLedge, MoveRef, the curve queries, the component and
// entity lookups, the collision issue and take) go to stubs that answer from one fake ledge world (answers hashed
// from the arguments) and append to a call log; the port's env does the same. Per case and function: a random
// finder; the finder bytes, the logs and the results must match. Needs the game files.
//
//   state_beam_finder_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam_finder.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("");
      default: return uni(-range, range);
    }
  }
};

Vec3 unit(Rng& r) {
  const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{1, 0, 0};
}
Vec3 dir(Rng& r) {
  switch (r.next() % 12) {
    case 0: return {0.0f, 0.0f, 0.0f};
    case 1: return {r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f)};
    case 2: return {r.any(1), r.any(1), r.any(1)};
    case 3:
    case 4:
    case 5: {
      const float a = r.uni(0.0f, 6.2831853f);
      return {std::cos(a), 0.0f, std::sin(a)};
    }
    default: return unit(r);
  }
}

enum Id {
  kStick = 1, kAvail, kResolveC, kComp, kMacro, kAssign, kRefresh, kSetRef, kClear, kMoveRef, kNext, kReach,
  kEntity, kEntityHandle, kSame, kPoint, kSeg, kPointWorld, kClosest, kList, kPos, kCapsule, kSweep, kTake
};
struct Call {
  int id;
  uint32_t a, b;
  float f;
  bool operator==(const Call& o) const { return id == o.id && a == o.a && b == o.b && !std::memcmp(&f, &o.f, 4); }
};
std::vector<Call> g_log;
void log(int id, uint32_t a = 0, uint32_t b = 0, float f = 0.0f) { g_log.push_back({id, a, b, f}); }
void need(bool ok) {
  if (!ok) std::abort();
}
uint32_t hash(const void* p, size_t n) {
  uint32_t h = 2166136261u;
  for (size_t i = 0; i < n; i++) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619u;
  return h;
}
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

// ---- the fake world -------------------------------------------------------------------------------------------
constexpr int kEnts = 7;  // entity handles 1..6
alignas(16) uint8_t g_fin[0x240], g_actor[0x100], g_cache[0x100], g_mover[0x80], g_macro[0x10], g_local[0x2b0],
    g_localComp[0x40], g_hunter[0x10], g_mat[0x40], g_ref[0x44], g_out[0x44], g_res[0x40];
alignas(16) uint8_t g_ent[kEnts][0x100], g_xf[kEnts][0xc0], g_pathComp[kEnts][0x80];
ledge::Entry g_list[16];
void* g_macroVt[0x10];
const void* g_class[3];  // ClassInfo 0xb237e90 (BeamMove Local), 0xb215790 (hunter), 0xb1f8b70 (LedgePath)

struct World {
  uint64_t seed;
  bool exists[kEnts], comp[kEnts];
  bool hasLocal, hasLocalComp, macro, next[2];
  uint32_t localHandle, n;
  float mag;
  Vec3 stick, pos;
  int connected[kEnts], nConnected;
  uint32_t handle;  // next collision handle
} g_w;

uint64_t mix(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}
uint64_t key(uint64_t a, uint64_t b = 0, uint64_t c = 0) { return mix(g_w.seed ^ mix(a * 3 + 1) ^ mix(b * 5 + 2) ^ mix(c * 7 + 3)); }
float uf(uint64_t k, int i, float a, float b) { return a + (b - a) * float((mix(k + uint64_t(i)) >> 40) * 0x1p-24); }
Vec3 near(uint64_t k, float s, float sy) { return {uf(k, 0, -s, s), uf(k, 1, -sy, sy), uf(k, 2, -s, s)}; }
Vec3 udir(uint64_t k) {
  if (mix(k + 9) % 4 == 0) {
    const float a = uf(k, 3, 0.0f, 6.2831853f);
    return {std::cos(a), 0.0f, std::sin(a)};
  }
  const Vec3 v{uf(k, 3, -1, 1), uf(k, 4, -1, 1), uf(k, 5, -1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

void refreshEntry(ledge::Entry& e) {
  const uint64_t k = key(e.handle, bits(e.t), e.flag);
  e.point = near(k, 2.0f, 0.4f);
  e.tangent = udir(k);
  e.side = {e.tangent.z, 0.0f, -e.tangent.x};
  if (mix(k) % 500 == 0) e.point.y = std::nanf("");
}
int entOf(const void* p) {
  for (int i = 1; i < kEnts; i++)
    if (p == g_ent[i]) return i;
  return -1;
}
int xfOf(const void* p) {
  for (int i = 1; i < kEnts; i++)
    if (p == g_xf[i]) return i;
  return -1;
}
uint8_t* resolveEntity(uint64_t h) { return h > 0 && h < kEnts && g_w.exists[h] ? g_ent[h] : nullptr; }
const ledge::CurveXform* pathOf(uint64_t h) {
  const uint8_t* e = resolveEntity(h);
  if (!e) return nullptr;
  const uint8_t* x = *reinterpret_cast<uint8_t* const*>(e);
  if (!x || x[0x5f] != 4) return nullptr;
  return reinterpret_cast<const ledge::CurveXform*>(x);
}
uint64_t entityHandle(int i) { return uint64_t(i) * 0x1000 + 0x77; }
uint32_t vhash(const Vec3* v) { return v ? hash(v, 12) : 0xdeadu; }
// Some paths double every other control point (zero-length segments).
Vec3 controlPoint(int x, int32_t i) {
  const bool doubled = mix(key(x, 10)) % 4 == 0;
  return near(key(x, uint32_t(doubled ? i & ~1 : i), 11), 2.0f, 0.3f);
}
float segParam(int x, float s) {
  const uint64_t k = key(x, bits(s), 12);
  return mix(k) % 50 == 0 ? std::nanf("") : uf(k, 0, 0.0f, 1.0f);
}
Vec3 pointWorld(int x, float t) {
  const uint64_t k = key(x, bits(t), 13);
  Vec3 p = near(k, 2.0f, 0.4f);
  if (mix(k) % 40 == 0) p.z = std::nanf("");
  return p;
}
Vec3 closest(int x, const Vec3& p, float* t) {
  const uint64_t k = key(x, hash(&p, 12), 14);
  *t = mix(k) % 10 == 0 ? 0.5f : uf(k, 7, 0.0f, 1.0f);
  return near(k, 1.5f, 0.3f);
}
void avail(const ledge::Entry& ref, int dir, float* a, float* first) {
  const uint64_t k = key(hash(&ref, 0x44), uint32_t(dir), 15);
  switch (mix(k) % 6) {
    case 0: *a = 5.0f; break;  // first not written
    case 1: *a = uf(k, 0, 0.0f, 5.0f), *first = *a; break;
    case 2: *a = uf(k, 0, 0.0f, 0.3f), *first = *a * 0.5f; break;
    default: *a = uf(k, 0, 0.5f, 5.0f), *first = uf(k, 1, 0.0f, *a); break;
  }
}
bool nextLedge(const ledge::Entry& ref, int dir, ledge::Entry* out) {
  if (!g_w.next[dir] || !g_w.nConnected) return false;
  const uint64_t k = key(hash(&ref, 0x44), uint32_t(dir), 16);
  std::memset(out, 0, sizeof *out);
  out->handle = uint64_t(g_w.connected[mix(k) % uint64_t(g_w.nConnected)]);
  out->t = uf(k, 0, 0.0f, 1.0f);
  out->flag = uint8_t(mix(k + 1) & 1);
  refreshEntry(*out);
  return true;
}
bool takeHit(uint32_t h, Vec3* hit) {
  const uint64_t k = key(h, 17);
  *hit = near(k, 3.0f, 1.0f);
  return mix(k) % 10 < 4;
}
float moveRef(ledge::Entry& e, float dist) {
  e.t = float(sf(e.t) + sf(dist) * sf(0.05f));
  refreshEntry(e);
  return dist;
}

// ---- stubs ----------------------------------------------------------------------------------------------------
MSABI Vec3* s_stick(Vec3* out, const void* actor, float* mag, float* ang, uint8_t realign, float window, float dz,
                    const Vec3* up, uint32_t hx, uint32_t hy, uint8_t noOverride, uint8_t snap, uint32_t halve) {
  need(actor == g_actor && !ang && realign == 1 && window == 0.02f && dz == 0.0f && !up && hx == 0x4453c00 &&
       hy == 0x73420c96 && !noOverride && snap == 1 && !halve);
  log(kStick);
  *mag = g_w.mag;
  *out = g_w.stick;
  return out;
}
template <int Dir>
MSABI bool s_avail(const ledge::Entry* ref, const uint64_t* q, float d, uint8_t dynamic, float* a, float maxAngle,
                   float* first, uint8_t anyLoop) {
  need(ref == reinterpret_cast<const ledge::Entry*>(g_ref) && *q == 0x80 && d == 5.0f && !dynamic &&
       maxAngle == FloatFromBits(0x3f490fdb) && anyLoop == 1);
  log(kAvail, Dir, hash(ref, 0x44));
  avail(*ref, Dir, a, first);
  return true;
}
MSABI const uint8_t* s_resolveComp(const uint32_t* h) {
  log(kResolveC, *h);
  return g_w.hasLocal && *h == g_w.localHandle ? g_local : nullptr;
}
MSABI const uint8_t* s_comp(const uint8_t* container, const void* cls) {
  int owner;
  if (container == g_actor + 0x80 || container == g_actor + 0x58)
    owner = 0;
  else {
    owner = entOf(container - 0x80);
    if (owner < 0) owner = entOf(container - 0x58);
    need(owner > 0);
  }
  int c = 0;
  while (c < 3 && g_class[c] != cls) c++;
  need(c < 3);
  log(kComp, uint32_t(c), uint32_t(owner));
  if (c == 0) return g_w.hasLocalComp ? g_localComp : nullptr;
  if (c == 1) return g_hunter;
  return g_w.comp[owner] ? g_pathComp[owner] : nullptr;
}
MSABI bool s_macroVf(const void* self, uint32_t flag) {
  need(self == g_macro && flag == 0x100000);
  log(kMacro);
  return g_w.macro;
}
MSABI ledge::Entry* s_assign(ledge::Entry* dst, const ledge::Entry* src) {
  log(kAssign, hash(src, 0x44));
  std::memmove(dst, src, sizeof *dst);
  reinterpret_cast<uint8_t*>(dst)[0] = 0;
  refreshEntry(*dst);
  return dst;
}
MSABI void s_refresh(ledge::Entry* e) {
  log(kRefresh, hash(e, 0x44));
  refreshEntry(*e);
}
MSABI void s_setRef(ledge::Entry* e, uint64_t h, float t, uint8_t flag, const Vec3* extra) {
  need(!extra);
  log(kSetRef, uint32_t(h ^ h >> 32), flag, t);
  e->handle = h;
  e->t = t;
  e->flag = flag;
  e->extra = {0, 0, 0};
  refreshEntry(*e);
}
MSABI void s_clear(ledge::Entry* e) {
  log(kClear, hash(e, 0x44));
  std::memset(e, 0, 0x41);
}
MSABI float s_moveRef(ledge::Entry* e, const uint64_t* q, float dist, uint8_t dynamic, const Vec3* d, float maxAngle) {
  need(*q == 0 && dynamic == 1);
  log(kMoveRef, hash(e, 0x44) ^ vhash(d), bits(maxAngle), dist);
  return moveRef(*e, dist);
}
template <int Dir>
MSABI bool s_next(const ledge::Entry* ref, const uint64_t* q, uint8_t dynamic, ledge::Entry* out, int32_t* outDir,
                  const Vec3* d, float maxAngle) {
  need(ref == reinterpret_cast<const ledge::Entry*>(g_ref) && *q == 0x80 && dynamic == 1 &&
       maxAngle == FloatFromBits(0x40490fdb));
  log(kNext, Dir, uint32_t(*outDir) ^ vhash(d));
  if (!nextLedge(*ref, Dir, out)) return false;
  *outDir = 1 - Dir;
  return true;
}
MSABI bool s_reach(const ledge::Entry* ref, const uint64_t* q, uint64_t h, float radius, uint8_t a, uint64_t b) {
  need(ref == reinterpret_cast<const ledge::Entry*>(g_ref) && *q == 0 && radius == 8.0f && a == 1 && !b);
  log(kReach, uint32_t(h));
  return mix(key(h, 18)) % 5 == 0;
}
MSABI uint8_t* s_entity(const uint64_t* h) {
  log(kEntity, uint32_t(*h ^ *h >> 32));
  return resolveEntity(*h);
}
MSABI uint64_t* s_entityHandle(uint64_t* out, const uint8_t* ent) {
  const int i = entOf(ent);
  need(i > 0);
  log(kEntityHandle, uint32_t(i));
  *out = entityHandle(i);
  return out;
}
MSABI bool s_same(const uint64_t* a, const uint64_t* b) {
  log(kSame, uint32_t(*a), uint32_t(*b));
  return *a == *b;
}
MSABI Vec3* s_point(const uint8_t* x, Vec3* out, int32_t i) {
  const int xi = xfOf(x);
  need(xi > 0);
  log(kPoint, uint32_t(xi), uint32_t(i));
  *out = controlPoint(xi, i);
  return out;
}
MSABI float s_seg(const uint8_t* curve, float s) {
  const int xi = xfOf(curve - 0x80);
  need(xi > 0);
  log(kSeg, uint32_t(xi), bits(s));
  return segParam(xi, s);
}
MSABI Vec3* s_pointWorld(const uint8_t* x, Vec3* out, float t) {
  const int xi = xfOf(x);
  need(xi > 0);
  log(kPointWorld, uint32_t(xi), bits(t));
  *out = pointWorld(xi, t);
  return out;
}
MSABI Vec3* s_closest(const uint8_t* x, Vec3* out, const Vec3* p, float* t, float* dist, int32_t iters) {
  const int xi = xfOf(x);
  need(xi > 0 && !dist && iters == 8);
  log(kClosest, uint32_t(xi), hash(p, 12));
  *out = closest(xi, *p, t);
  return out;
}
MSABI const ledge::Entry* s_list(const void* hunter, int32_t list, uint32_t* n) {
  need(hunter == g_hunter && list == 6);
  log(kList);
  *n = g_w.n;
  return g_list;
}
MSABI void* s_entryCtor(void* e) { return e; }
MSABI const Vec3* s_pos(const void* f) {
  need(f == g_fin);
  log(kPos);
  return &g_w.pos;
}
MSABI void* s_filter(void* req, int32_t kind) {
  need(kind == 3);
  return req;
}
MSABI void s_filterNo(void*, uint64_t v) { need(v == 0); }
MSABI void s_filterActor(void*, const void* actor) { need(actor == g_actor); }
MSABI void s_filterEnd(void*) {}
MSABI uint32_t* s_capsule(const void*, uint32_t* h, const void*, const Vec3* a, const Vec3* b, float radius,
                          const Vec3* move, uint8_t mode, const void*) {
  need(mode == 2);
  log(kCapsule, hash(a, 12) ^ hash(b, 12) * 3 ^ hash(move, 12) * 5, 0, radius);
  *h = g_w.handle++;
  return h;
}
MSABI uint32_t* s_sweep(const void*, uint32_t* h, const void*, const Vec3* from, const Vec3* to, float radius,
                        uint8_t mode, const void*) {
  need(mode == 2);
  log(kSweep, hash(from, 12) ^ hash(to, 12) * 3, 0, radius);
  *h = g_w.handle++;
  return h;
}
MSABI const uint8_t* s_take(uint32_t* h) {
  log(kTake, *h);
  Vec3 hit;
  const bool any = takeHit(*h, &hit);
  *h = 0xffff;
  if (!any) return nullptr;
  std::memcpy(g_res, &hit, 12);
  return g_res;
}
MSABI const Vec3* s_hitPos(const uint8_t* res, int32_t i) {
  need(res == g_res && i == 0);
  return reinterpret_cast<const Vec3*>(res);
}

// ---- the port's env -------------------------------------------------------------------------------------------
struct PortEnv final : BeamFinderEnv {
  Mat4 ActorMatrix() override {
    const Mat4* m = *reinterpret_cast<const Mat4* const*>(g_actor);
    return m ? *m : *reinterpret_cast<const Mat4*>(ts::Oracle::get().exe.at(0xa019980));
  }
  Vec3 Stick(float* mag) override {
    log(kStick);
    *mag = g_w.mag;
    return g_w.stick;
  }
  void AvailableLength(const ledge::Entry& ref, int d, float* a, float* first) override {
    log(kAvail, uint32_t(d), hash(&ref, 0x44));
    avail(ref, d, a, first);
  }
  const float* MoverRadius() override {
    const uint8_t* m = *reinterpret_cast<uint8_t* const*>(g_cache + 0xf8);
    return m ? reinterpret_cast<const float*>(m + 0x78) : nullptr;
  }
  bool MoveLocalByHandle(uint32_t h, uint8_t* f2ad) override {
    log(kResolveC, h);
    if (!g_w.hasLocal || h != g_w.localHandle) return false;
    *f2ad = g_local[0x2ad];
    return true;
  }
  uint32_t ActorMoveLocal() override {
    log(kComp, 0, 0);
    if (!g_w.hasLocalComp) return 0;
    uint32_t h;
    std::memcpy(&h, g_localComp + 0x1c, 4);
    return h;
  }
  bool MacroState(bool* holds) override {
    if (!*reinterpret_cast<void* const*>(g_cache + 0xa8)) return false;
    log(kMacro);
    *holds = g_w.macro;
    return true;
  }
  void Assign(ledge::Entry& dst, const ledge::Entry& src) override { s_assign(&dst, &src); }
  void Refresh(ledge::Entry& e) override { s_refresh(&e); }
  void SetRef(ledge::Entry& e, uint64_t h, float t, bool flag) override { s_setRef(&e, h, t, flag, nullptr); }
  void Clear(ledge::Entry& e) override { s_clear(&e); }
  void MoveRef(ledge::Entry& e, float dist, const Vec3* d, float maxAngle) override {
    log(kMoveRef, hash(&e, 0x44) ^ vhash(d), bits(maxAngle), dist);
    moveRef(e, dist);
  }
  bool NextLedge(const ledge::Entry& ref, int d, ledge::Entry* out, int32_t* outDir, const Vec3* dirOverride) override {
    log(kNext, uint32_t(d), uint32_t(*outDir) ^ vhash(dirOverride));
    if (!nextLedge(ref, d, out)) return false;
    *outDir = 1 - d;
    return true;
  }
  bool Reaches(const ledge::Entry&, uint64_t h) override {
    log(kReach, uint32_t(h));
    return mix(key(h, 18)) % 5 == 0;
  }
  const ledge::CurveXform* Path(uint64_t h) override {
    log(kEntity, uint32_t(h ^ h >> 32));
    return pathOf(h);
  }
  uint64_t EntityHandle(uint64_t h) override {
    const int i = entOf(resolveEntity(h));
    need(i > 0);
    log(kEntityHandle, uint32_t(i));
    return entityHandle(i);
  }
  bool SameEntity(uint64_t a, uint64_t b) override {
    log(kSame, uint32_t(a), uint32_t(b));
    return a == b;
  }
  bool PathFlags(uint64_t h, uint64_t* flags) override {
    log(kEntity, uint32_t(h ^ h >> 32));
    const uint8_t* e = resolveEntity(h);
    if (!e) return false;
    const int i = entOf(e);
    log(kComp, 2, uint32_t(i));
    if (!g_w.comp[i]) return false;
    std::memcpy(flags, g_pathComp[i] + 0x78, 8);
    return true;
  }
  Vec3 ControlPoint(const ledge::CurveXform& x, int32_t i) override {
    const int xi = xfOf(&x);
    log(kPoint, uint32_t(xi), uint32_t(i));
    return controlPoint(xi, i);
  }
  float SegmentParam(const ledge::CurveXform& x, float s) override {
    const int xi = xfOf(&x);
    log(kSeg, uint32_t(xi), bits(s));
    return segParam(xi, s);
  }
  Vec3 PointWorld(const ledge::CurveXform& x, float t) override {
    const int xi = xfOf(&x);
    log(kPointWorld, uint32_t(xi), bits(t));
    return pointWorld(xi, t);
  }
  Vec3 Closest(const ledge::CurveXform& x, const Vec3& p, float* t) override {
    const int xi = xfOf(&x);
    log(kClosest, uint32_t(xi), hash(&p, 12));
    return closest(xi, p, t);
  }
  const ledge::Entry* HunterList(uint32_t* n) override {
    log(kComp, 1, 0);
    log(kList);
    *n = g_w.n;
    return g_list;
  }
  Vec3 ActorPosition() override {
    log(kPos);
    return g_w.pos;
  }
  uint32_t Capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override {
    log(kCapsule, hash(&a, 12) ^ hash(&b, 12) * 3 ^ hash(&move, 12) * 5, 0, radius);
    return g_w.handle++;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    log(kSweep, hash(&from, 12) ^ hash(&to, 12) * 3, 0, radius);
    return g_w.handle++;
  }
  bool Take(uint32_t& h, Vec3* hit) override {
    log(kTake, h);
    const bool any = takeHit(h, hit);
    h = 0xffff;
    return any;
  }
};

// ---- random states --------------------------------------------------------------------------------------------
float len5(Rng& r) {
  switch (r.next() % 10) {
    case 0: return r.any(5);
    case 1: return 5.0f;
    case 2: return r.uni(3.9f, 4.1f);
    case 3: return r.chance(30) ? 0.25f : r.uni(0.0f, 0.3f);
    default: return r.uni(0.0f, 5.0f);
  }
}

void randomWorld(Rng& r) {
  g_w.seed = r.next();
  g_w.nConnected = 0;
  for (int i = 1; i < kEnts; i++) {
    g_w.exists[i] = r.chance(92);
    g_w.comp[i] = r.chance(85);
    for (uint8_t& b : g_xf[i]) b = uint8_t(r.next());
    g_xf[i][0x5f] = r.chance(90) ? 4 : 3;
    ledge::Curve& c = reinterpret_cast<ledge::CurveXform*>(g_xf[i])->curve;
    c.ctype = int8_t(r.chance(60) ? 2 : r.next() % 2);
    c.npts = uint16_t(r.chance(10) ? 2 : 2 + r.next() % 7);
    c.flags = uint8_t(r.next());
    put(g_ent[i], r.chance(95) ? g_xf[i] : nullptr);
    const uint16_t list = r.chance(50) ? 0 : 1;
    std::memcpy(g_ent[i] + 0x88, &list, 2);
    uint64_t flags = r.next();
    if (r.chance(70)) flags |= 0x80;
    if (r.chance(70)) flags &= ~0x10000ull;
    std::memcpy(g_pathComp[i] + 0x78, &flags, 8);
    if (pathOf(uint64_t(i))) g_w.connected[g_w.nConnected++] = i;
  }
  g_w.hasLocal = r.chance(50);
  g_w.hasLocalComp = r.chance(70);
  g_w.localHandle = uint32_t(r.next() % 4);
  const uint32_t compHandle = r.chance(70) ? g_w.localHandle : g_w.localHandle + 1;
  std::memcpy(g_localComp + 0x1c, &compHandle, 4);
  g_local[0x2ad] = uint8_t(r.next());
  g_w.macro = r.chance(80);
  put(g_cache + 0xa8, r.chance(90) ? g_macro : nullptr);
  put(g_cache + 0xf8, r.chance(90) ? g_mover : nullptr);
  const float radius = r.chance(5) ? r.any(1) : r.uni(0.2f, 0.5f);
  std::memcpy(g_mover + 0x78, &radius, 4);
  g_w.next[0] = r.chance(60);
  g_w.next[1] = r.chance(60);
  g_w.mag = r.chance(5) ? r.any(1) : r.chance(10) ? 0.005f : r.uni(0.0f, 1.0f);
  g_w.stick = dir(r);
  g_w.pos = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  g_w.handle = uint32_t(r.next() % 1000) * 16;
  const uint16_t list = r.chance(50) ? 0 : 1;
  std::memcpy(g_actor + 0x88, &list, 2);
}

// Hunter list 6 around the perch point.
void randomList(Rng& r, const Vec3& P) {
  for (int i = 0; i < 16; i++) {
    for (int b = 0; b < 0x44; b++) reinterpret_cast<uint8_t*>(&g_list[i])[b] = uint8_t(r.next());
    ledge::Entry& e = g_list[i];
    e.handle = uint64_t(1 + r.next() % 6);
    e.point = {P.x + r.uni(-3, 3), P.y + (r.chance(5) ? (r.chance(50) ? 0.5f : -0.5f) : r.uni(-0.7f, 0.7f)),
               P.z + r.uni(-3, 3)};
    e.tangent = dir(r);
    e.t = r.uni(0.0f, 1.0f);
  }
  g_w.n = uint32_t(r.chance(20) ? 0 : r.next() % 17);
}

void randomEntry(Rng& r, ledge::Entry& e) {
  for (int b = 0; b < 0x44; b++) reinterpret_cast<uint8_t*>(&e)[b] = uint8_t(r.next());
  e.point = {r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)};
  if (r.chance(2)) e.point.x = std::nanf("");
  e.tangent = dir(r);
  e.handle = uint64_t(r.chance(5) ? 0 : 1 + r.next() % 6);
  e.t = r.chance(3)    ? std::nanf("")
        : r.chance(5)  ? r.any(1)
        : r.chance(10) ? (r.chance(50) ? 1.0f : r.chance(50) ? 0.0f : r.uni(1.0f, 1.2f))
        : r.chance(20) ? (r.chance(50) ? r.uni(0.95f, 1.0f) : r.uni(0.0f, 0.05f))
                       : r.uni(0, 1);
  e.flag = r.chance(50) ? 0 : 1;
}

void randomFinder(Rng& r, BeamPathFinder& F) {
  for (uint8_t& b : g_fin) b = uint8_t(r.next());
  put(g_fin + 0x10, g_actor);
  put(g_fin + 0x48, g_cache);
  F.ref = reinterpret_cast<const ledge::Entry*>(g_ref);
  const Vec3 P = F.ref->point;
  for (int i = 0; i < 4; i++) {
    F.ahead[i] = {P.x + r.uni(-1, 1) * float(i + 1), P.y + r.uni(-0.5f, 0.5f), P.z + r.uni(-1, 1) * float(i + 1)};
    F.behind[i] = {P.x + r.uni(-1, 1) * float(i + 1), P.y + r.uni(-0.5f, 0.5f), P.z + r.uni(-1, 1) * float(i + 1)};
  }
  if (r.chance(3)) F.ahead[r.next() % 4].z = std::nanf("");
  F.aheadHit = {P.x + r.uni(-3, 3), P.y, P.z + r.uni(-3, 3)};
  F.behindHit = {P.x + r.uni(-3, 3), P.y, P.z + r.uni(-3, 3)};
  F.forwardHit = {P.x + r.uni(-3, 3), P.y, P.z + r.uni(-3, 3)};
  for (int i = 0; i < 3; i++) {
    F.aheadBlocked[i] = r.chance(25);
    F.behindBlocked[i] = r.chance(25);
  }
  F.forwardBlocked = r.chance(50);
  F.issued = r.chance(70);
  F.hopFound = r.chance(50);
  F.hopClear = r.chance(50);
  F.hopPending = r.chance(50);
  F.hopT = r.uni(0, 1);
  F.hopDist = r.chance(5) ? r.any(3) : r.uni(-0.1f, 3.0f);
  F.hopHandle = 1 + r.next() % 6;
  for (int i = 0; i < 4; i++)
    F.actor.r[i] = i == 3 ? Vec4{r.uni(-1, 1), r.uni(-0.5f, 0.5f), r.uni(-1, 1), 1.0f}
                          : Vec4{dir(r).x, dir(r).y, dir(r).z, 0.0f};
  F.stick = dir(r);
  F.stickMag = r.chance(5) ? r.any(1) : r.chance(10) ? (r.chance(50) ? 0.01f : 0.005f) : r.uni(0.0f, 1.0f);
  F.radius = r.chance(5) ? r.any(1) : r.uni(0.2f, 0.5f);
  F.forward = r.chance(50);
  F.sideAhead = len5(r);
  F.sideBehind = len5(r);
  F.availAhead = len5(r);
  F.availBehind = len5(r);
  F.bendAhead = r.chance(30) ? F.availAhead - r.uni(0.0f, 0.2f) : len5(r);
  F.bendBehind = r.chance(30) ? F.availBehind - r.uni(0.0f, 0.2f) : len5(r);
  F.distAhead = len5(r);
  F.distBehind = len5(r);
  F.distForward = r.chance(10) ? 1e30f : r.chance(10) ? 1.9f : len5(r);
  F.entryDist = r.chance(5) ? r.any(3) : r.uni(0.0f, 3.0f);
  F.entryAligned = r.chance(50);
  F.entryFound = r.chance(50);
  F.active = r.chance(80);
  F.moveLocal = r.chance(50) ? g_w.localHandle : uint32_t(r.next() % 4);
  put(g_actor, r.chance(90) ? g_mat : nullptr);
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 300000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  need(o.exe.ref<uint8_t>(0xb223da7) == 0);
  o.exe.patch_jump(0x144e060, (const void*)&s_stick);
  o.exe.patch_jump(0xfa9740, (const void*)&s_avail<0>);
  o.exe.patch_jump(0xfa9610, (const void*)&s_avail<1>);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_resolveComp);
  o.exe.patch_jump(0x29bd860, (const void*)&s_comp);
  o.exe.patch_jump(0x29bea20, (const void*)&s_comp);
  o.exe.patch_jump(0xfa5260, (const void*)&s_assign);
  o.exe.patch_jump(0xfaa060, (const void*)&s_refresh);
  o.exe.patch_jump(0xfaa0a0, (const void*)&s_setRef);
  o.exe.patch_jump(0xfa5de0, (const void*)&s_clear);
  o.exe.patch_jump(0xfa54e0, (const void*)&s_moveRef);
  o.exe.patch_jump(0xfa8f60, (const void*)&s_next<0>);
  o.exe.patch_jump(0xfa8fb0, (const void*)&s_next<1>);
  o.exe.patch_jump(0xfa9840, (const void*)&s_reach);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_entity);
  o.exe.patch_jump(0x34d2b10, (const void*)&s_entityHandle);
  o.exe.patch_jump(0x34d2b50, (const void*)&s_same);
  o.exe.patch_jump(0x795640, (const void*)&s_point);
  o.exe.patch_jump(0x3109860, (const void*)&s_seg);
  o.exe.patch_jump(0x394bc0, (const void*)&s_pointWorld);
  o.exe.patch_jump(0x29e7250, (const void*)&s_closest);
  o.exe.patch_jump(0xfa1840, (const void*)&s_list);
  o.exe.patch_jump(0xfa5480, (const void*)&s_entryCtor);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_filter);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_filterNo);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_filterActor);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_filterEnd);
  o.exe.patch_jump(0x2c007d0, (const void*)&s_capsule);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2beea10, (const void*)&s_take);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hitPos);
  g_class[0] = o.exe.at(0xb237e90);
  g_class[1] = o.exe.at(0xb215790);
  g_class[2] = o.exe.at(0xb1f8b70);
  g_macroVt[0x60 / 8] = (void*)&s_macroVf;
  put(g_macro, g_macroVt);
  const Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(o.exe.at(0xa019980), &identity, sizeof identity);

  using Fn = MSABI void (*)(void*);
  const auto inputsFn = o.fn<Fn>(0xf96a30);
  const auto entryFn = o.fn<Fn>(0xf95670);
  const auto distFn = o.fn<Fn>(0xf937b0);
  const auto issueFn = o.fn<Fn>(0xf94030);
  const auto hopFn = o.fn<Fn>(0xf96cc0);
  const auto resultsFn = o.fn<Fn>(0xf953f0);
  const auto passFn = o.fn<Fn>(0xf96510);
  const auto refreshFn = o.fn<Fn>(0xf97800);
  const auto activateFn = o.fn<MSABI void (*)(void*, const void*)>(0xf95290);
  const auto hopTargetFn = o.fn<MSABI bool (*)(void*, void*, float)>(0xf93c60);
  const auto aheadFn = o.fn<MSABI const void* (*)(const void*, float, uint8_t)>(0xf93d70);
  const auto pastEndFn = o.fn<MSABI bool (*)(const void*)>(0xf97850);

  BeamPathFinder& F = *reinterpret_cast<BeamPathFinder*>(g_fin);
  PortEnv env;
  Rng r(1);
  long failed = 0, found = 0, aligned = 0, hops = 0, blocked = 0, bendA = 0, nexts = 0, targets = 0, aheads = 0,
       pastEnds = 0, runs[12] = {};
  const char* names[12] = {"inputs", "entry", "distances", "issue", "hop", "results", "pass", "refresh", "activate",
                           "hopTarget", "ahead", "pastEnd"};
  for (long n = 0; n < cases; n++) {
    randomWorld(r);
    randomEntry(r, *reinterpret_cast<ledge::Entry*>(g_ref));
    randomList(r, reinterpret_cast<const ledge::Entry*>(g_ref)->point);
    for (uint8_t& b : g_mat) b = uint8_t(r.next());
    for (int i = 0; i < 4; i++) reinterpret_cast<Mat4*>(g_mat)->r[i] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
    const int fn = int(r.next() % 12);
    randomFinder(r, F);
    if ((fn == 2 || fn == 6) && r.chance(10)) F.ref = nullptr;
    const float dist = r.chance(5) ? r.any(3) : r.chance(10) ? (fn == 9 ? F.hopDist : F.entryDist) : r.uni(0.0f, 3.0f);
    const bool strict = r.chance(50);
    for (uint8_t& b : g_out) b = uint8_t(r.next());
    uint8_t start[0x240], startOut[0x44];
    std::memcpy(start, g_fin, sizeof start);
    std::memcpy(startOut, g_out, sizeof startOut);
    const World w0 = g_w;
    uint64_t exeRet = 0, portRet = 0;

    g_log.clear();
    switch (fn) {
      case 0: inputsFn(g_fin); break;
      case 1: entryFn(g_fin); break;
      case 2: distFn(g_fin); break;
      case 3: issueFn(g_fin); break;
      case 4: hopFn(g_fin); break;
      case 5: resultsFn(g_fin); break;
      case 6: passFn(g_fin); break;
      case 7: refreshFn(g_fin); break;
      case 8: activateFn(g_fin, g_ref); break;
      case 9: exeRet = hopTargetFn(g_fin, g_out, dist); break;
      case 10: exeRet = uint64_t(uintptr_t(aheadFn(g_fin, dist, strict))); break;
      case 11: exeRet = pastEndFn(g_fin); break;
    }
    const std::vector<Call> exeLog = g_log;
    uint8_t exeFin[0x240], exeOut[0x44];
    std::memcpy(exeFin, g_fin, sizeof exeFin);
    std::memcpy(exeOut, g_out, sizeof exeOut);

    std::memcpy(g_fin, start, sizeof start);
    std::memcpy(g_out, startOut, sizeof startOut);
    g_w = w0;
    g_log.clear();
    switch (fn) {
      case 0: BeamFinderInputs(F, env); break;
      case 1: BeamFinderEntry(F, env); break;
      case 2: BeamFinderDistances(F); break;
      case 3: BeamFinderIssue(F, env); break;
      case 4: BeamFinderHop(F, env); break;
      case 5: BeamFinderResults(F, env); break;
      case 6: BeamFinderResultsPass(F, env); break;
      case 7: BeamFinderUpdate(F, env); break;
      case 8: BeamFinderActivate(F, reinterpret_cast<const ledge::Entry*>(g_ref), env); break;
      case 9: portRet = BeamFinderHopTarget(F, *reinterpret_cast<ledge::Entry*>(g_out), dist, env); break;
      case 10: portRet = uint64_t(uintptr_t(BeamFinderAhead(F, dist, strict))); break;
      case 11: portRet = BeamFinderPastEnd(F); break;
    }
    runs[fn]++;
    if (g_log != exeLog || std::memcmp(exeFin, g_fin, sizeof exeFin) || std::memcmp(exeOut, g_out, sizeof exeOut) ||
        exeRet != portRet) {
      if (failed++ < 8) {
        std::fprintf(stderr, "case %ld %s: %zu vs %zu calls, ret %llx/%llx;", n, names[fn], exeLog.size(),
                     g_log.size(), (unsigned long long)exeRet, (unsigned long long)portRet);
        for (size_t i = 0; i < std::min(exeLog.size(), g_log.size()); i++)
          if (!(exeLog[i] == g_log[i])) {
            std::fprintf(stderr, " call %zu: id %d/%d a %x/%x b %x/%x f %g/%g;", i, exeLog[i].id, g_log[i].id,
                         exeLog[i].a, g_log[i].a, exeLog[i].b, g_log[i].b, exeLog[i].f, g_log[i].f);
            break;
          }
        int shown = 0;
        for (size_t i = 0; i < sizeof exeFin && shown < 24; i++)
          if (exeFin[i] != g_fin[i]) {
            std::fprintf(stderr, " +0x%zx %02x/%02x", i, exeFin[i], g_fin[i]);
            shown++;
          }
        std::fprintf(stderr, "\n");
      }
    }
    found += (fn == 1 || fn == 7) && F.entryFound;
    aligned += (fn == 1 || fn == 7) && F.entryAligned;
    hops += (fn == 4 || fn == 7) && F.hopFound;
    blocked += (fn == 5 || fn == 6) && (F.aheadBlocked[1] || F.behindBlocked[2] || F.forwardBlocked);
    bendA += (fn == 3 || fn == 7) && !(F.bendAhead >= 4.0f) && !(F.bendAhead + 0.1f >= F.availAhead);
    nexts += (fn == 1 || fn == 7) && F.entryFound && F.entry.handle != F.ref->handle;
    targets += fn == 9 && portRet;
    aheads += fn == 10 && portRet;
    pastEnds += fn == 11 && portRet;
  }
  std::printf("beam finder: %ld cases, %ld failed; runs", cases, failed);
  for (int i = 0; i < 12; i++) std::printf(" %s %ld", names[i], runs[i]);
  std::printf("; entry found %ld (aligned %ld, other path %ld), hops %ld, blocked %ld, bend ahead %ld, hop targets "
              "%ld, ahead %ld, past end %ld\n",
              found, aligned, nexts, hops, blocked, bendA, targets, aheads, pastEnds);
  return failed ? 1 : 0;
}
