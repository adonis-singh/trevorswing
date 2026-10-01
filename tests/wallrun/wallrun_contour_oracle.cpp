// Oracle test of the wall probe's ledge contour searches (port/wallprobe/contour.cpp): the original functions
// from Spider-Man2.exe and the port on random ledge scenes, comparing outputs, the probe bytes and the call logs.
//   0xf9ede0 LedgePathHunter query (mask test 0xfa3490, flag test 0xf9b220, next segment 0xfa18c0, control
//     points 0x795640 / 0x310dc40, 0x30d4560, 0x30d4880 and 0x3109860 real; LedgeRef ctor 0xfa5480, assignment
//     0xfa5260, refresh 0xfaa060, EntityHandle_Resolve and the component lookup 0x29becd0 stubbed)
//   0xfa18c0 directly
//   0xf52650 IssueLedgeTest (0x34d2e50, the collision params calls and Coll_IssueSweep / Coll_IssueRay stubbed)
//   0xf50320 the contour search (BasisFromDirectionPos, the query and 0xf52650 real; 0xfa51b0 and the walkers
//     0xfa9000 / 0xfa90f0 / 0xfa54e0 stubbed)
//   0xf55ff0 the three contours (defaults 0xfa29b0 real, 0x29ba130 stubbed)
// The stubbed LedgeRef calls are one deterministic fake (the ref's point on the piecewise linear path at t)
// that both sides call. A second pass runs the same functions on the LS LedgePaths
// (<recordings dir>/../gta/ledgepaths/gta_ledgepaths.tslp) with the hero on a wall below a roof edge: the exe
// reads the LS curves, the port runs on the host's ContourWorld (gta/plugin/src/msm2host/contour.cpp), and the
// stubbed LedgeRef, walker and entity id calls of both sides go to that host world. Needs the game files.
// Usage: wallrun_contour_oracle <recordings dir> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "contour.h"
#include "ledgeworld.h"
#include "msm2/launch_gather.h"
#include "msm2/wallprobe_contour.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallprobe;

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

float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
float maybe(Rng& r, float v, int pct = 3) { return r.chance(pct) ? ext(r) : v; }
Vec3 ext3(Rng& r, Vec3 v, int pct = 3) {
  if (r.chance(pct)) (&v.x)[r.next() % 3] = ext(r);
  return v;
}

enum Call : uint32_t { kAssign, kRefresh, kFromHit, kWalk, kWalkOn, kEntityId, kSweep, kRay };

constexpr int kEnts = 6;
constexpr size_t kHunterSize = 0x4c8b0;
constexpr uint32_t kBufOff = 0x4c8a8, kCountOff = 0x4c860, kEntryOff = 0x60;

struct FakeEnt {
  alignas(16) uint8_t obj[0x100];  // +0 the curve transform, +0x58 component list
  alignas(16) uint8_t lp[0x100];   // LedgePath component: +0x1c platform, +0x78 flags, +0x87 type
  alignas(16) ledge::CurveXform x;
  std::vector<Vec3> pts;
  uint64_t handle;
  bool hasLp;
};

struct Ctx {
  std::vector<uint8_t> log[2];
  FakeEnt ent[kEnts];
  int nent = 0;
  alignas(16) uint8_t hunter[kHunterSize];
  alignas(16) uint8_t cache[0x300], mover[0x100], actor[0x10];
  alignas(16) Mat4 actorM;
  bool hasActorM = true;
  bool ssOk = false, ssUndef = false;
  uint32_t nextReq = 0;
  const uint8_t* base = nullptr;
} c;

// LS pass: the host world both sides call, and the exe's entity per path (+0 the curve transform, +0x58 the
// component list).
msm2host::HostContourWorld* g_host = nullptr;
struct LsObj {
  alignas(16) uint8_t b[0x60];
};
std::vector<LsObj> g_objs;
void* ls_obj(uint64_t handle) { return g_objs[handle - 1].b; }
uint64_t ls_handle(uint64_t p) {
  const uint64_t b = uint64_t(g_objs.data());
  return p >= b && p < b + g_objs.size() * sizeof(LsObj) ? (p - b) / sizeof(LsObj) + 1 : p;
}

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
template <class T>
std::span<const uint8_t> bytes(const T& v) {
  return {reinterpret_cast<const uint8_t*>(&v), sizeof v};
}
template <class T>
T get(const void* at, size_t off = 0) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(at) + off, sizeof v);
  return v;
}
template <class T>
void put(void* at, size_t off, T v) {
  std::memcpy(static_cast<uint8_t*>(at) + off, &v, sizeof v);
}

FakeEnt* by_handle(uint64_t h) {
  for (int i = 0; i < c.nent; i++)
    if (c.ent[i].handle == h) return &c.ent[i];
  return nullptr;
}
FakeEnt* by_obj(uint64_t p) {
  for (int i = 0; i < c.nent; i++)
    if (uint64_t(c.ent[i].obj) == p) return &c.ent[i];
  return nullptr;
}

// LedgeRef refresh: point at t on the path through the world control points, tangent along the segment, side
// across it (reversed with the flag).
void fake_refresh(ledge::Entry& e) {
  FakeEnt* f = by_handle(e.handle);
  if (!f) return;
  const uint32_t n = f->x.curve.npts, segs = (f->x.curve.flags & 1) ? n : n - 1;
  const float x = e.t * float(segs);
  const uint32_t seg = x >= 0.0f ? std::min(uint32_t(std::min(x, 1e6f)), segs - 1) : 0;
  const float u = x - float(seg);
  const Vec3 p0 = launch::ControlPointWorld(f->x, int32_t(seg)), p1 = launch::ControlPointWorld(f->x, int32_t(seg + 1));
  e.point = {p0.x + (p1.x - p0.x) * u, p0.y + (p1.y - p0.y) * u, p0.z + (p1.z - p0.z) * u};
  e.tangent = Norm({p1.x - p0.x, p1.y - p0.y, p1.z - p0.z});
  const float k = e.flag ? -1.0f : 1.0f;
  e.side = Norm({-e.tangent.z * k, 0.0f, e.tangent.x * k});
}
bool fake_walk(ledge::Entry& e, int dir, float dist, float* walked) {
  const float nt = e.t + (dir ? 0.2f : -0.2f) * dist;
  const bool ok = nt >= 0.0f && nt <= 1.0f;
  e.t = ok ? nt : nt < 0.0f ? 0.0f : 1.0f;
  *walked = ok ? dist : dist * 0.375f;
  fake_refresh(e);
  return ok;
}
void fake_walk_on(ledge::Entry& e, float dist) {
  e.t = e.t + dist * 0.05f;
  fake_refresh(e);
}
void fake_from_hit(ledge::Entry& e, const LedgeHit& h) {
  std::memset(&e, 0, sizeof e);
  const FakeEnt* f = by_obj(h.entity);
  e.handle = f ? f->handle : 0;
  e.t = h.t;
  e.flag = h.flag;
  fake_refresh(e);
}
uint32_t fake_entity_id(uint64_t h) { return by_handle(h) ? uint32_t(h * 0x9e3779b1u) : 0; }

void log_entry(int who, const ledge::Entry& e) { val(who, e.handle), val(who, e.t), val(who, e.flag); }
void log_hit(int who, const LedgeHit& h) { put_bytes(who, &h, 0x25); }

// ---- exe stubs ----
MSABI void* s_resolve(const uint64_t* h) {
  if (g_host) {
    const uint64_t e = g_host->resolve(*h);
    return e ? ls_obj(e) : nullptr;
  }
  FakeEnt* f = by_handle(*h);
  return f ? f->obj : nullptr;
}
MSABI void* s_comp(uint8_t* list, const uint8_t* cls) {
  if (g_host) {
    const uint64_t e = ls_handle(uint64_t(list - 0x58));
    if (cls == c.base + 0xb1f8b70) return const_cast<uint8_t*>(g_host->ledgePath(e));
    if (cls == c.base + 0xb215af0 && !g_host->guide(e)) return nullptr;
    std::abort();
  }
  FakeEnt* f = by_obj(uint64_t(list - 0x58));
  if (!f) std::abort();
  if (cls == c.base + 0xb1f8b70) return f->hasLp ? f->lp : nullptr;
  if (cls == c.base + 0xb215af0) return nullptr;
  std::abort();
}
MSABI ledge::Entry* s_entry_init(ledge::Entry* e) {
  c.ssOk = false;
  std::memset(e, 0, sizeof *e);
  return e;
}
// The query's 0x30d4880 call goes through here: the original reads its parameter slot uninitialized when the
// first snap of a call has no closest points.
using SegSeg = MSABI bool (*)(Vec3*, Vec3*, float*, float*, const Vec3*, const Vec3*, const Vec3*, const Vec3*);
SegSeg g_segseg;
MSABI bool s_segseg(Vec3* oa, Vec3* ob, float* sa, float* sb, const Vec3* a0, const Vec3* a1, const Vec3* b0,
                    const Vec3* b1) {
  const bool ok = g_segseg(oa, ob, sa, sb, a0, a1, b0, b1);
  if (ok) c.ssOk = true;
  else if (!c.ssOk) c.ssUndef = true;
  return ok;
}
MSABI ledge::Entry* s_assign(ledge::Entry* d, const ledge::Entry* s) {
  call(1, kAssign), log_entry(1, *s);
  if (g_host) g_host->assign(*d, *s);
  else std::memcpy(d, s, sizeof *d);
  return d;
}
MSABI void s_refresh(ledge::Entry* e) {
  call(1, kRefresh), log_entry(1, *e);
  if (g_host) g_host->refresh(*e);
  else fake_refresh(*e);
}
MSABI void s_from_hit(ledge::Entry* e, const LedgeHit* h) {
  LedgeHit t = *h;
  if (g_host) t.entity = ls_handle(t.entity);
  call(1, kFromHit), log_hit(1, t);
  if (g_host) g_host->from_hit(*e, t);
  else fake_from_hit(*e, t);
}
MSABI bool walk_exe(int dir, ledge::Entry* e, const uint64_t* one, float dist, uint8_t b, float* walked, uint64_t z,
                    float pi, uint64_t z2, uint64_t z3) {
  (void)z2, (void)z3;
  if (*one != 1 || b != 1 || z || pi != 3.14159274f) std::abort();
  call(1, kWalk), val(1, dir), log_entry(1, *e), val(1, dist), val(1, *walked);
  return g_host ? g_host->walk(*e, dir, dist, walked) : fake_walk(*e, dir, dist, walked);
}
MSABI bool s_walk0(ledge::Entry* e, const uint64_t* one, float dist, uint8_t b, float* walked, uint64_t z, float pi,
                   uint64_t z2, uint64_t z3) {
  return walk_exe(0, e, one, dist, b, walked, z, pi, z2, z3);
}
MSABI bool s_walk1(ledge::Entry* e, const uint64_t* one, float dist, uint8_t b, float* walked, uint64_t z, float pi,
                   uint64_t z2, uint64_t z3) {
  return walk_exe(1, e, one, dist, b, walked, z, pi, z2, z3);
}
MSABI void s_walk_on(ledge::Entry* e, const uint64_t* one, float dist, uint8_t b, uint64_t z, float pi) {
  if (*one != 1 || b != 1 || z || pi != 3.14159274f) std::abort();
  call(1, kWalkOn), log_entry(1, *e), val(1, dist);
  if (g_host) g_host->walk_on(*e, dist);
  else fake_walk_on(*e, dist);
}
MSABI uint32_t* s_entity_id(const uint64_t* h, uint32_t* out) {
  call(1, kEntityId), val(1, *h);
  *out = g_host ? g_host->entity_id(*h) : fake_entity_id(*h);
  return out;
}
MSABI uint8_t* s_params_init(uint8_t* p, uint32_t preset) {
  std::memset(p, 0, 0x18);
  p[0xc] = uint8_t(preset);
  return p;
}
MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
MSABI uint32_t* s_sweep(void*, uint32_t* out, const uint8_t* params, const Vec3* from, const Vec3* to, float radius,
                        uint8_t two) {
  if (two != 2) std::abort();
  call(1, kSweep), val(1, *from), val(1, *to), val(1, radius), val(1, params[0xc]);
  *out = c.nextReq++;
  return out;
}
MSABI uint32_t* s_ray(void*, uint32_t* out, const uint8_t* params, const Vec3* from, const Vec3* to, uint8_t arg,
                      uint8_t two) {
  if (two != 2) std::abort();
  call(1, kRay), val(1, *from), val(1, *to), val(1, params[0xc]), val(1, arg);
  *out = c.nextReq++;
  return out;
}

// ---- port side ----
struct PortContour final : ContourWorld {
  const ledge::Entry* list(int l, int* n) override {
    const int32_t buf = get<int32_t>(c.hunter, kBufOff);
    *n = get<int32_t>(c.hunter, kCountOff + (l + buf * 9) * 4);
    return reinterpret_cast<const ledge::Entry*>(c.hunter + kEntryOff + size_t(l + buf * 9) * 256 * 0x44);
  }
  bool hasHunter() override { return get<uint64_t>(c.cache, 0x270) != 0; }
  uint64_t resolve(uint64_t h) override { return uint64_t(s_resolve(&h)); }
  const ledge::CurveXform* xform(uint64_t e) override {
    const auto* x = get<const ledge::CurveXform*>(reinterpret_cast<const void*>(e));
    return x && reinterpret_cast<const uint8_t*>(x)[0x5f] == 4 ? x : nullptr;
  }
  const uint8_t* ledgePath(uint64_t e) override {
    return static_cast<const uint8_t*>(s_comp(reinterpret_cast<uint8_t*>(e) + 0x58, c.base + 0xb1f8b70));
  }
  bool guide(uint64_t e) override { return s_comp(reinterpret_cast<uint8_t*>(e) + 0x58, c.base + 0xb215af0); }
  void assign(ledge::Entry& d, const ledge::Entry& s) override {
    call(0, kAssign), log_entry(0, s);
    d = s;
  }
  void refresh(ledge::Entry& e) override { call(0, kRefresh), log_entry(0, e), fake_refresh(e); }
  void from_hit(ledge::Entry& e, const LedgeHit& h) override {
    call(0, kFromHit), log_hit(0, h), fake_from_hit(e, h);
  }
  bool walk(ledge::Entry& e, int dir, float dist, float* walked) override {
    call(0, kWalk), val(0, dir), log_entry(0, e), val(0, dist), val(0, *walked);
    return fake_walk(e, dir, dist, walked);
  }
  void walk_on(ledge::Entry& e, float dist) override {
    call(0, kWalkOn), log_entry(0, e), val(0, dist);
    fake_walk_on(e, dist);
  }
  uint32_t entity_id(uint64_t h) override {
    call(0, kEntityId), val(0, h);
    return fake_entity_id(h);
  }
  float mover_height() override { return get<float>(c.mover, 0x70); }
  float wall_top_dy() override { return get<float>(c.base, 0x99c1904); }
};

// LS pass: the host world, with the calls the exe stubs log.
struct PortHost final : ContourWorld {
  const ledge::Entry* list(int l, int* n) override { return g_host->list(l, n); }
  bool hasHunter() override { return g_host->hasHunter(); }
  uint64_t resolve(uint64_t h) override { return g_host->resolve(h); }
  const ledge::CurveXform* xform(uint64_t e) override { return g_host->xform(e); }
  const uint8_t* ledgePath(uint64_t e) override { return g_host->ledgePath(e); }
  bool guide(uint64_t e) override { return g_host->guide(e); }
  void assign(ledge::Entry& d, const ledge::Entry& s) override {
    call(0, kAssign), log_entry(0, s);
    g_host->assign(d, s);
  }
  void refresh(ledge::Entry& e) override { call(0, kRefresh), log_entry(0, e), g_host->refresh(e); }
  void from_hit(ledge::Entry& e, const LedgeHit& h) override {
    call(0, kFromHit), log_hit(0, h), g_host->from_hit(e, h);
  }
  bool walk(ledge::Entry& e, int dir, float dist, float* walked) override {
    call(0, kWalk), val(0, dir), log_entry(0, e), val(0, dist), val(0, *walked);
    return g_host->walk(e, dir, dist, walked);
  }
  void walk_on(ledge::Entry& e, float dist) override {
    call(0, kWalkOn), log_entry(0, e), val(0, dist);
    g_host->walk_on(e, dist);
  }
  uint32_t entity_id(uint64_t h) override {
    call(0, kEntityId), val(0, h);
    return g_host->entity_id(h);
  }
  float mover_height() override { return g_host->mover_height(); }
  float wall_top_dy() override { return g_host->wall_top_dy(); }
};

struct PortWorld final : World {
  Vec3 actorPosition() override {
    return c.hasActorM ? Vec3{c.actorM.r[3].x, c.actorM.r[3].y, c.actorM.r[3].z} : Vec3{0, 0, 0};
  }
  float moverRadius() override { return get<float>(c.mover, 0x78); }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f, uint8_t arg) override {
    if (f.addMask || f.maxHits != 1 || f.exclude) std::abort();
    call(0, kRay), val(0, from), val(0, to), val(0, f.preset), val(0, arg);
    return c.nextReq++;
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const Filter& f) override {
    if (f.addMask || f.maxHits != 1 || f.exclude) std::abort();
    call(0, kSweep), val(0, from), val(0, to), val(0, radius), val(0, f.preset);
    return c.nextReq++;
  }
  [[noreturn]] static void no() { std::abort(); }
  const uint8_t* heroConfig() override { no(); }
  uint32_t capsule(const Vec3&, const Vec3&, float, const Vec3&, const Filter&) override { no(); }
  HitList* result(uint32_t&) override { no(); }
  uint32_t entity(uint32_t) override { no(); }
  Vec3 lane(const Vec3&, float) override { no(); }
  bool live(uint32_t) override { no(); }
  HitList* sweepNow(const Vec3&, const Vec3&, float, const Filter&) override { no(); }
  Vec3 platformPoint(uint32_t, const Vec3&) override { no(); }
  uint32_t entityKey(uint32_t) override { no(); }
  bool contourPlatform(uint32_t) override { no(); }
  uint32_t createShape(const Vec3&) override { no(); }
  bool shapeLive(uint32_t) override { no(); }
  uint32_t shapeCast(uint32_t, const Mat4&, const Filter&) override { no(); }
  void crawlCylinders(const Vec3&, std::vector<CrawlCylinder>&) override { no(); }
};

// ---- scenes ----
Vec3 flat_unit(Rng& r) {
  const float a = r.uni(-3.14159f, 3.14159f);
  return {std::cos(a), 0.0f, std::sin(a)};
}

// Ledges around `center`; `face` is the wall normal (out of the wall), the paths run across it.
void make_scene(Rng& r, const Vec3& center, const Vec3& face) {
  c.nent = 1 + int(r.next() % kEnts);
  for (int i = 0; i < c.nent; i++) {
    FakeEnt& f = c.ent[i];
    std::memset(f.obj, 0, sizeof f.obj);
    std::memset(f.lp, 0, sizeof f.lp);
    f.x = {};
    const Vec3 along = r.chance(70) ? Vec3{-face.z, 0.0f, face.x} : flat_unit(r);
    const Vec3 up = {0, 1, 0};
    const Vec3 fwd = {-along.z, 0.0f, along.x};
    const Vec3 at = {center.x + r.uni(-1.5f, 1.5f) * along.x - face.x * r.uni(-0.5f, 1.5f),
                     center.y + r.uni(-1.0f, 6.0f),
                     center.z + r.uni(-1.5f, 1.5f) * along.z - face.z * r.uni(-0.5f, 1.5f)};
    f.x.m = {{{along.x, along.y, along.z, 0}, {up.x, up.y, up.z, 0}, {fwd.x, fwd.y, fwd.z, 0}, {at.x, at.y, at.z, 1}}};
    f.x.f5c = 0x04000000;
    const uint32_t n = 2 + uint32_t(r.next() % 5);
    f.pts.resize(n);
    float px = -r.uni(0.0f, 3.0f);
    for (uint32_t k = 0; k < n; k++) {
      f.pts[k] = {px, r.chance(30) ? r.uni(-0.6f, 0.6f) : 0.0f, r.chance(30) ? r.uni(-0.5f, 0.5f) : 0.0f};
      px += r.uni(0.2f, 2.5f);
    }
    f.x.curve.pts = f.pts.data();
    f.x.curve.npts = uint16_t(n);
    f.x.curve.flags = r.chance(10) ? 1 : 0;
    const uint64_t xp = uint64_t(&f.x);
    std::memcpy(f.obj, &xp, 8);
    f.handle = (uint64_t(i + 1) << 40) | (r.next() & 0xffffffffffull);
    f.hasLp = !r.chance(5);
    uint64_t flags = 0;
    for (int b : {0, 0, 1, 2, 3, 10, 23, 27})
      if (r.chance(b == 0 ? 60 : 20)) flags |= 1ull << b;
    if (r.chance(5)) flags = r.next();
    put(f.lp, 0x78, flags);
    put(f.lp, 0x1c, uint32_t(r.next()));
    f.lp[0x87] = r.chance(15) ? 4 : uint8_t(r.next() % 4);
  }
  std::memset(c.hunter, 0, kHunterSize);
  const int32_t buf = int32_t(r.next() % 2);
  put(c.hunter, kBufOff, buf);
  for (int l = 0; l < 9; l++) {
    const int cnt = (l == 1 || l == 4 || l == 7 || r.chance(20)) ? int(r.next() % 10) : 0;
    put(c.hunter, kCountOff + (l + buf * 9) * 4, cnt);
    auto* es = reinterpret_cast<ledge::Entry*>(c.hunter + kEntryOff + size_t(l + buf * 9) * 256 * 0x44);
    for (int k = 0; k < cnt; k++) {
      ledge::Entry& e = es[k];
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof e]>(e)) b = uint8_t(r.next());
      e.handle = r.chance(8) ? r.next() : c.ent[r.next() % c.nent].handle;
      e.t = maybe(r, r.uni(0.0f, 1.0f), 2);
      e.flag = r.chance(30);
      e.extra = {0, 0, 0};
      fake_refresh(e);
    }
  }
}

LedgeQuery random_query(Rng& r, const Vec3& P, const Vec3& face) {
  LedgeQuery q = default_query();
  if (r.chance(50)) {
    const Vec3 fwd = Norm({-face.x + r.uni(-0.3f, 0.3f), r.uni(-0.2f, 0.2f), -face.z + r.uni(-0.3f, 0.3f)});
    q.basis = BasisFromDirPos(P, fwd, {0, 1, 0});
  } else {
    q.basis.r[3] = {P.x, P.y, P.z, 1};
  }
  if (r.chance(5)) (&q.basis.r[0].x)[r.next() % 16] = ext(r);
  q.include = r.chance(40) ? 0 : r.chance(70) ? 1 : (r.next() & 0x880040full);
  q.exclude = r.chance(60) ? 0 : r.chance(50) ? 0x8000000 : (r.next() & 0x880040full);
  q.includeMode = int32_t(r.next() % 4);
  q.excludeMode = int32_t(r.next() % 4);
  q.skipEntity = r.chance(10) ? uint64_t(c.ent[r.next() % c.nent].obj) : 0;
  q.keepT = r.chance(50), q.snapBehind = r.chance(50), q.flipBit3 = r.chance(30);
  q.flipByForward = r.chance(50), q.flat = r.chance(50);
  q.maxAhead = maybe(r, r.chance(30) ? 1e30f : r.uni(0.05f, 4.0f));
  q.maxBehind = maybe(r, r.uni(0.0f, 4.0f));
  q.maxLateral = maybe(r, r.chance(30) ? 1e30f : r.uni(0.1f, 3.0f));
  q.align0 = maybe(r, r.uni(-0.5f, 0.5f)), q.align1 = r.chance(10) ? q.align0 : maybe(r, r.uni(-0.5f, 0.5f));
  q.fwd0 = maybe(r, r.uni(0.0f, 1.0f)), q.fwd1 = r.chance(10) ? q.fwd0 : maybe(r, r.uni(0.5f, 3.0f));
  q.minFacing = maybe(r, r.uni(-1.0f, 0.5f));
  q.minDy = maybe(r, r.chance(30) ? -1e30f : r.uni(-2.0f, 1.0f));
  q.minDyBehind = r.chance(50) ? -1e30f : maybe(r, r.uni(-2.0f, 1.0f));
  q.maxDy = maybe(r, r.uni(0.5f, 10.0f));
  q.side0 = r.chance(40) ? 1e30f : maybe(r, r.uni(0.1f, 2.0f));
  q.side1 = maybe(r, r.uni(0.1f, 2.0f));
  q.face0 = maybe(r, r.uni(0.0f, 0.5f)), q.face1 = r.chance(10) ? q.face0 : maybe(r, r.uni(0.5f, 1.0f));
  return q;
}

void make_probe(Rng& r, WallContourProbe& p, const Vec3& A, const Vec3& face) {
  for (auto& b : reinterpret_cast<uint8_t(&)[sizeof p]>(p)) b = uint8_t(r.next());
  const uint64_t actor = uint64_t(c.actor), cache = uint64_t(c.cache);
  std::memcpy(p._component + 0x10, &actor, 8);
  p.cache = cache;
  const float tilt = r.chance(30) ? r.uni(-1.0f, 1.0f) : 0.0f;
  p.up = ext3(r, Norm({face.x * tilt, 1.0f, face.z * tilt}));
  if (r.chance(20)) p.up.y = r.uni(0.3f, 0.5f);
  p.normal = ext3(r, face);
  p.active = r.chance(90);
  for (Contour& k : p.contour) {
    if (r.chance(40)) put(&k.search, 0x28, Vec3{0, 0, 0});
    else if (r.chance(50)) put(&k.search, 0x28, ext3(r, {A.x + r.uni(-1, 1), A.y + r.uni(0, 3), A.z + r.uni(-1, 1)}));
    reinterpret_cast<uint8_t*>(&k.search)[0x8c] = r.chance(50) ? 0 : uint8_t(r.next());
    reinterpret_cast<uint8_t*>(&k.search)[0x8d] = r.chance(50) ? 0 : uint8_t(r.next());
  }
}

void set_actor(Rng& r, const Vec3& A) {
  c.hasActorM = !r.chance(3);
  for (auto& v : c.actorM.r) v = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  c.actorM.r[3] = {A.x, A.y, A.z, 1};
  const uint64_t m = c.hasActorM ? uint64_t(&c.actorM) : 0;
  std::memcpy(c.actor, &m, 8);
  put(c.mover, 0x78, maybe(r, r.uni(0.2f, 0.5f)));
  put(c.mover, 0x70, maybe(r, r.uni(0.5f, 1.5f)));
  const uint64_t hunter = r.chance(3) ? 0 : uint64_t(c.hunter);
  put(c.cache, 0x270, hunter);
}

void clear_logs() {
  c.log[0].clear(), c.log[1].clear();
}

struct Exe {
  MSABI bool (*query)(void*, int, const LedgeQuery*, LedgeHit*, const uint64_t*, uint32_t);
  MSABI bool (*next)(const void*, SegmentStep*, ledge::Entry*, const Vec3*);
  MSABI void (*issue)(void*, ContourSearch*, const ledge::Entry*, const uint8_t*, uint8_t);
  MSABI void (*search)(void*, Contour*, int, LedgeQuery*, uint8_t, uint8_t);
  MSABI void (*contours)(void*);
};

struct LsScene {
  Vec3 A, face;  // hero position, wall normal (out of the wall)
  ledge::Entry edge;
  bool alongSide;  // face = +edge.side
};

// The hero on a wall below a roof edge point, its hunter's lists for that position, copied into the exe's
// hunter (buffer 0).
LsScene ls_scene(Rng& r, ledge::Hunter& h, tslp::LedgeWorld& w, const std::vector<uint32_t>& edges) {
  LsScene s;
  s.edge = {};
  ledge::SetRef(s.edge, edges[r.next() % edges.size()] + 1, r.uni(0.0f, 1.0f), 0, nullptr, w);
  s.alongSide = r.chance(50);
  const float k = s.alongSide ? 1.0f : -1.0f;
  s.face = {s.edge.side.x * k, 0.0f, s.edge.side.z * k};
  const float d = r.uni(0.2f, 1.0f), along = r.uni(-1.0f, 1.0f), below = r.uni(-0.5f, 7.0f);
  s.A = {s.edge.point.x + s.face.x * d + s.edge.tangent.x * along, s.edge.point.y - below,
         s.edge.point.z + s.face.z * d + s.edge.tangent.z * along};
  ledge::HunterFrame(h, s.A, {-s.face.x, 0.0f, -s.face.z}, w, w);
  std::memset(c.hunter + kCountOff, 0, 18 * 4);
  put(c.hunter, kBufOff, int32_t(0));
  for (int l = 0; l < ledge::kLists; l++) {
    put(c.hunter, kCountOff + l * 4, h.count[l]);
    std::memcpy(c.hunter + kEntryOff + size_t(l) * 256 * 0x44, h.lists[l], size_t(h.count[l]) * sizeof(ledge::Entry));
  }
  return s;
}

void run_ls(ts::Checker& k, const Exe& x, int n, const std::string& path, float& wallTop) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    std::exit(2);
  }
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld w(file.data());
  msm2host::HostContourWorld host(w, 0.86f);
  static ledge::Hunter hunter;
  ledge::InitHunter(hunter, {}, {3.0f, 1.0f, 0.1f, 12.0f});
  host.setHunter(&hunter);
  const tslp::View& v = w.view();
  g_objs.assign(v.header->path_count, LsObj{});
  std::vector<uint32_t> edges;
  for (uint32_t i = 0; i < v.header->path_count; i++) {
    const ledge::CurveXform* xp = &w.xform(i);
    std::memcpy(g_objs[i].b, &xp, 8);
    if (v.paths[i].perch_type == 3) edges.push_back(i);
  }
  g_host = &host;
  k.eq_bytes(bytes(host.wall_top_dy()), bytes(wallTop), "0x99c1904", 0);
  put(c.mover, 0x70, host.mover_height()), put(c.mover, 0x78, 0.4f);
  PortHost ph;
  PortWorld pw;
  Rng r(11);
  int n_hit = 0, n_next = 0, n_undef = 0, n_pending = 0, n_contour[3] = {}, n_list[3] = {}, n_side[2][2] = {};
  for (int i = 0; i < n; ++i) {
    const LsScene s = ls_scene(r, hunter, w, edges);
    const Vec3 A = s.A, face = s.face;
    c.hasActorM = true;
    c.actorM.r[3] = {A.x, A.y, A.z, 1};
    const uint64_t m = uint64_t(&c.actorM);
    std::memcpy(c.actor, &m, 8);
    put(c.cache, 0x270, uint64_t(c.hunter));
    host.setHunter(&hunter);
    for (int j = 0; j < 3; j++) n_list[j] += hunter.count[1 + 3 * j] > 0;

    // 0xf9ede0.
    {
      LedgeQuery qa = random_query(r, {A.x, A.y + r.uni(-0.5f, 2.0f), A.z}, face);
      const int list = r.chance(80) ? int(1 + 3 * (r.next() % 3)) : int(r.next() % 9);
      int cnt;
      const ledge::Entry* es = host.list(list, &cnt);
      if (cnt && r.chance(15)) {
        const ledge::Entry& e = es[r.next() % cnt];
        qa.basis.r[3] = {e.point.x, e.point.y, e.point.z, 1};
        if (r.chance(50)) qa.fwd0 = qa.fwd1 = 0.0f;
        if (r.chance(50)) qa.maxBehind = 0.0f;
        if (r.chance(50)) qa.align0 = qa.align1 = 0.0f;
      }
      LedgeQuery qb = qa;
      qa.skipEntity = qb.skipEntity = 0;
      if (cnt && r.chance(10)) {
        const uint64_t h = es[r.next() % cnt].handle;
        qa.skipEntity = uint64_t(ls_obj(h)), qb.skipEntity = h;
      }
      uint64_t ska[4], skb[4];
      const uint32_t nskip = uint32_t(r.next() % 5);
      for (int j = 0; j < 4; j++) {
        skb[j] = cnt && r.chance(70) ? es[r.next() % cnt].handle : 1 + r.next() % g_objs.size();
        ska[j] = uint64_t(ls_obj(skb[j]));
      }
      LedgeHit ha, hb;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof ha]>(ha)) b = uint8_t(r.next());
      hb = ha;
      clear_logs();
      c.ssUndef = false;
      const bool ra = x.query(c.hunter, list, &qa, &ha, ska, nskip);
      const bool rb = query(qb, list, ph, skb, nskip, &hb);
      ha.entity = ls_handle(ha.entity);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_u32(rb, ra, "LS 0xf9ede0 result", i);
        k.eq_bytes(bytes(hb), bytes(ha), "LS 0xf9ede0 hit", i);
        k.eq_bytes(c.log[0], c.log[1], "LS 0xf9ede0 calls", i);
      }
      n_hit += ra;
    }
    // 0xfa18c0.
    {
      int cnt;
      const ledge::Entry* es = host.list(4, &cnt);
      const uint64_t h = cnt && r.chance(50) ? es[r.next() % cnt].handle : s.edge.handle;
      const ledge::CurveXform& xf = *host.xform(h);
      const uint32_t nn = xf.curve.npts, segs = (xf.curve.flags & 1) ? nn : nn - 1;
      SegmentStep sa{};
      sa.base = uint32_t(r.next() % segs);
      sa.back = uint32_t(r.next() % 3), sa.ahead = uint32_t(r.next() % 3);
      sa.seg = uint32_t(r.next());
      SegmentStep sb = sa;
      ledge::Entry ea{};
      ledge::SetRef(ea, h, r.uni(0, 1), uint8_t(r.chance(50)), nullptr, w);
      ledge::Entry eb = ea;
      const Vec3 P = {A.x + r.uni(-3, 3), A.y + r.uni(-1, 4), A.z + r.uni(-3, 3)};
      clear_logs();
      const bool ra = x.next(ls_obj(h), &sa, &ea, &P);
      const bool rb = next_segment(xf, sb, eb, P, ph);
      k.eq_u32(rb, ra, "LS 0xfa18c0 result", i);
      k.eq_bytes(bytes(sb), bytes(sa), "LS 0xfa18c0 step", i);
      k.eq_bytes(bytes(eb), bytes(ea), "LS 0xfa18c0 entry", i);
      k.eq_bytes(c.log[0], c.log[1], "LS 0xfa18c0 calls", i);
      n_next += ra;
    }
    // 0xf52650.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      pb = pa;
      const ledge::Entry e = s.edge;
      const uint8_t* lp = host.ledgePath(e.handle);
      const int ci = int(r.next() % 3);
      clear_logs();
      c.nextReq = 100;
      x.issue(&pa, &pa.contour[ci].search, &e, lp, uint8_t(r.next()));
      c.nextReq = 100;
      issue_ledge_test(pb, pw, ph, pb.contour[ci].search, e, lp);
      k.eq_bytes(bytes(pb), bytes(pa), "LS 0xf52650 probe", i);
      k.eq_bytes(c.log[0], c.log[1], "LS 0xf52650 calls", i);
    }
    // 0xf50320.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      pb = pa;
      LedgeQuery qa = random_query(r, A, face), qb;
      qa.skipEntity = 0;
      if (r.chance(50)) {
        qa.maxAhead = r.uni(0.1f, 3.0f), qa.maxBehind = r.uni(0.5f, 3.0f), qa.maxLateral = r.uni(0.2f, 1.0f);
        qa.minDy = 0.0f, qa.maxDy = r.uni(2.0f, 24.0f), qa.include = r.chance(50), qa.exclude = 0;
      }
      qb = qa;
      const int list = r.chance(80) ? int(1 + 3 * (r.next() % 3)) : int(r.next() % 9);
      const bool multi = r.chance(50);
      const int ci = int(r.next() % 3);
      pa.contour[ci].search.pending = pb.contour[ci].search.pending = 0;
      clear_logs();
      c.nextReq = 100;
      c.ssUndef = false;
      x.search(&pa, &pa.contour[ci], list, &qa, multi, uint8_t(r.next()));
      c.nextReq = 100;
      search_contour(pb, pw, ph, pb.contour[ci], list, qb, multi);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_bytes(bytes(pb), bytes(pa), "LS 0xf50320 probe", i);
        k.eq_bytes(bytes(qb), bytes(qa), "LS 0xf50320 query", i);
        k.eq_bytes(c.log[0], c.log[1], "LS 0xf50320 calls", i);
      }
      n_pending += pa.contour[ci].search.pending;
    }
    // 0xf55ff0.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      for (Contour& kk : pa.contour) kk.search.pending = 0;
      pb = pa;
      const bool has = !r.chance(3);
      put(c.cache, 0x270, has ? uint64_t(c.hunter) : 0);
      host.setHunter(has ? &hunter : nullptr);
      clear_logs();
      c.nextReq = 100;
      c.ssUndef = false;
      x.contours(&pa);
      c.nextReq = 100;
      issue_contours(pb, pw, ph);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_bytes(bytes(pb), bytes(pa), "LS 0xf55ff0 probe", i);
        k.eq_bytes(c.log[0], c.log[1], "LS 0xf55ff0 calls", i);
      }
      for (int j = 0; j < 3; j++) n_contour[j] += pa.contour[j].search.pending;
      if (has && pa.active) n_side[s.alongSide][0]++, n_side[s.alongSide][1] += pa.contour[1].search.pending;
    }
  }
  g_host = nullptr;
  std::fprintf(stderr,
               "LS (%zu roof edges of %u paths): lists 1 / 4 / 7 non-empty %d / %d / %d; 0xf9ede0: %d hits; "
               "0xfa18c0: %d steps; 0xf50320: %d pending; 0xf55ff0: pending %d / %d / %d; %d skipped\n",
               edges.size(), v.header->path_count, n_list[0], n_list[1], n_list[2], n_hit, n_next, n_pending,
               n_contour[0], n_contour[1], n_contour[2], n_undef);
  std::fprintf(stderr, "LS contour 1 pending with the wall normal = +side: %d of %d, = -side: %d of %d\n", n_side[1][1],
               n_side[1][0], n_side[0][1], n_side[0][0]);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"wallrun_contour_oracle"};
  Rng r(7);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x34d2d20, (const void*)&s_resolve},     {0x29becd0, (const void*)&s_comp},
      {0xfa5480, (const void*)&s_entry_init},   {0xfa5260, (const void*)&s_assign},
      {0xfaa060, (const void*)&s_refresh},      {0xfa51b0, (const void*)&s_from_hit},
      {0xfa9000, (const void*)&s_walk0},        {0xfa90f0, (const void*)&s_walk1},
      {0xfa54e0, (const void*)&s_walk_on},      {0x34d2e50, (const void*)&s_entity_id},
      {0x2bcdee0, (const void*)&s_params_init}, {0x2be4170, (const void*)&stub_zero},
      {0x2bd6cd0, (const void*)&stub_void},     {0x2bd6bc0, (const void*)&stub_void},
      {0x2bd6b90, (const void*)&stub_void},     {0x2c00900, (const void*)&s_sweep},
      {0x2c006d0, (const void*)&s_ray},         {0x29ba130, (const void*)&stub_void},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  {
    // movabs rax, s_segseg; jmp rax in int3 padding after the query, and the call at 0xf9fb54 pointed at it.
    g_segseg = o.fn<SegSeg>(0x30d4880);
    uint64_t pad = 0xf9ff50;
    auto padding = [&](uint64_t rva) {
      for (int j = 0; j < 16; j++)
        if (o.exe.at(rva)[j] != 0xcc) return false;
      return true;
    };
    while (!padding(pad)) pad++;
    uint8_t* t = o.exe.at(pad);
    const uint64_t fn = uint64_t(&s_segseg);
    t[0] = 0x48, t[1] = 0xb8, t[10] = 0xff, t[11] = 0xe0;
    std::memcpy(t + 2, &fn, 8);
    uint8_t* site = o.exe.at(0xf9fb54);
    if (site[0] != 0xe8) std::abort();
    const int32_t rel = int32_t(int64_t(pad) - int64_t(0xf9fb54 + 5));
    std::memcpy(site + 1, &rel, 4);
  }
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const float wallTop = o.exe.ref<float>(0x99c1904);
  {
    const uint64_t mover = uint64_t(c.mover);
    put(c.cache, 0xf8, mover);
  }

  auto o_query = o.fn<MSABI bool (*)(void*, int, const LedgeQuery*, LedgeHit*, const uint64_t*, uint32_t)>(0xf9ede0);
  auto o_next = o.fn<MSABI bool (*)(const void*, SegmentStep*, ledge::Entry*, const Vec3*)>(0xfa18c0);
  auto o_issue = o.fn<MSABI void (*)(void*, ContourSearch*, const ledge::Entry*, const uint8_t*, uint8_t)>(0xf52650);
  auto o_search = o.fn<MSABI void (*)(void*, Contour*, int, LedgeQuery*, uint8_t, uint8_t)>(0xf50320);
  auto o_contours = o.fn<MSABI void (*)(void*)>(0xf55ff0);

  PortContour pc;
  PortWorld pw;
  int n_hit = 0, n_skip = 0, n_undef = 0, n_next = 0, n_pending = 0, n_issue = 0, n_contour[3] = {}, n_retry = 0;
  for (int i = 0; i < n; ++i) {
    const Vec3 A = {r.uni(-50, 50), r.uni(0, 30), r.uni(-50, 50)};
    const Vec3 face = flat_unit(r);
    make_scene(r, A, face);
    set_actor(r, A);
    o.exe.ref<float>(0x99c1904) = r.chance(80) ? wallTop : maybe(r, r.uni(1.0f, 10.0f), 20);

    // 0xf9ede0.
    {
      LedgeQuery q = random_query(r, ext3(r, {A.x, A.y + r.uni(-0.5f, 2.0f), A.z}, 2), face);
      const int list = r.chance(80) ? int(1 + 3 * (r.next() % 3)) : int(r.next() % 9);
      // The query point on a ledge point: zero offsets meet the limits and ramp ends exactly.
      if (int cnt; r.chance(15) && (pc.list(list, &cnt), cnt > 0)) {
        int nl;
        const ledge::Entry& e = pc.list(list, &nl)[r.next() % nl];
        q.basis.r[3] = {e.point.x, e.point.y, e.point.z, 1};
        if (r.chance(50)) q.fwd0 = q.fwd1 = 0.0f;
        else if (r.chance(50)) q.fwd0 = -0.75e-4f, q.fwd1 = 0.75e-4f;
        if (r.chance(50)) q.maxBehind = 0.0f;
        if (r.chance(30)) q.maxDy = 0.0f;
        if (r.chance(50)) q.align0 = q.align1 = 0.0f;
      }
      uint64_t skip[4];
      uint32_t nskip = uint32_t(r.next() % 5);
      for (auto& s : skip) s = r.chance(70) ? uint64_t(c.ent[r.next() % c.nent].obj) : r.next();
      const uint64_t* sp = r.chance(10) ? nullptr : skip;
      if (sp && nskip) n_skip++;
      LedgeHit ha, hb;
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof ha]>(ha)) b = uint8_t(r.next());
      hb = ha;
      clear_logs();
      c.ssUndef = false;
      const bool ra = o_query(c.hunter, list, &q, &ha, sp, nskip);
      const bool rb = query(q, list, pc, sp, nskip, &hb);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_u32(rb, ra, "0xf9ede0 result", i);
        k.eq_bytes(bytes(hb), bytes(ha), "0xf9ede0 hit", i);
        k.eq_bytes(c.log[0], c.log[1], "0xf9ede0 calls", i);
      }
      n_hit += ra;
    }
    // 0xfa18c0.
    {
      const FakeEnt& f = c.ent[r.next() % c.nent];
      const uint32_t nn = f.x.curve.npts, segs = (f.x.curve.flags & 1) ? nn : nn - 1;
      SegmentStep sa{};
      sa.base = uint32_t(r.next() % segs);
      sa.back = uint32_t(r.next() % 3), sa.ahead = uint32_t(r.next() % 3);
      if (r.chance(5)) sa.ahead = uint32_t(r.next());
      sa.seg = uint32_t(r.next());
      sa.p0 = {r.uni(-1, 1), 0, 0}, sa.p1 = {0, r.uni(-1, 1), 0};
      SegmentStep sb = sa;
      ledge::Entry ea{};
      ea.handle = f.handle, ea.t = r.uni(0, 1), ea.flag = r.chance(50);
      fake_refresh(ea);
      ledge::Entry eb = ea;
      const Vec3 P = ext3(r, {A.x + r.uni(-3, 3), A.y + r.uni(-1, 4), A.z + r.uni(-3, 3)});
      const void* obj = f.obj;
      clear_logs();
      const bool ra = o_next(obj, &sa, &ea, &P);
      const bool rb = next_segment(f.x, sb, eb, P, pc);
      k.eq_u32(rb, ra, "0xfa18c0 result", i);
      k.eq_bytes(bytes(sb), bytes(sa), "0xfa18c0 step", i);
      k.eq_bytes(bytes(eb), bytes(ea), "0xfa18c0 entry", i);
      k.eq_bytes(c.log[0], c.log[1], "0xfa18c0 calls", i);
      n_next += ra;
    }
    // 0xf52650.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      pb = pa;
      const FakeEnt& f = c.ent[r.next() % c.nent];
      ledge::Entry e{};
      for (auto& b : reinterpret_cast<uint8_t(&)[sizeof e]>(e)) b = uint8_t(r.next());
      e.handle = r.chance(10) ? r.next() : f.handle;
      e.t = r.uni(0, 1);
      e.flag = r.chance(50);
      fake_refresh(e);
      e.point = ext3(r, e.point), e.side = ext3(r, e.side);
      const int ci = int(r.next() % 3);
      clear_logs();
      c.nextReq = 100;
      o_issue(&pa, &pa.contour[ci].search, &e, f.lp, uint8_t(r.next()));
      c.nextReq = 100;
      issue_ledge_test(pb, pw, pc, pb.contour[ci].search, e, f.lp);
      k.eq_bytes(bytes(pb), bytes(pa), "0xf52650 probe", i);
      k.eq_bytes(c.log[0], c.log[1], "0xf52650 calls", i);
    }
    // 0xf50320.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      pb = pa;
      LedgeQuery qa = random_query(r, A, face), qb;
      if (r.chance(50)) {
        qa.maxAhead = r.uni(0.1f, 3.0f), qa.maxBehind = r.uni(0.5f, 3.0f), qa.maxLateral = r.uni(0.2f, 1.0f);
        qa.minDy = 0.0f, qa.maxDy = r.uni(2.0f, 24.0f), qa.include = r.chance(50), qa.exclude = 0;
      }
      qb = qa;
      const int list = r.chance(80) ? int(1 + 3 * (r.next() % 3)) : int(r.next() % 9);
      const bool multi = r.chance(50);
      const int ci = int(r.next() % 3);
      pa.contour[ci].search.pending = pb.contour[ci].search.pending = 0;
      clear_logs();
      c.nextReq = 100;
      c.ssUndef = false;
      o_search(&pa, &pa.contour[ci], list, &qa, multi, uint8_t(r.next()));
      c.nextReq = 100;
      search_contour(pb, pw, pc, pb.contour[ci], list, qb, multi);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_bytes(bytes(pb), bytes(pa), "0xf50320 probe", i);
        k.eq_bytes(bytes(qb), bytes(qa), "0xf50320 query", i);
        k.eq_bytes(c.log[0], c.log[1], "0xf50320 calls", i);
      }
      n_pending += pa.contour[ci].search.pending;
    }
    // 0xf55ff0.
    {
      alignas(16) static WallContourProbe pa, pb;
      make_probe(r, pa, A, face);
      for (Contour& kk : pa.contour) kk.search.pending = 0;
      pb = pa;
      clear_logs();
      c.nextReq = 100;
      c.ssUndef = false;
      o_contours(&pa);
      c.nextReq = 100;
      issue_contours(pb, pw, pc);
      if (c.ssUndef) {
        n_undef++;
      } else {
        k.eq_bytes(bytes(pb), bytes(pa), "0xf55ff0 probe", i);
        k.eq_bytes(c.log[0], c.log[1], "0xf55ff0 calls", i);
      }
      for (int j = 0; j < 3; j++) n_contour[j] += pa.contour[j].search.pending;
      n_retry += pa.active && pa.contour[2].search.maxDist == 0.5f;
      n_issue += c.log[1].size() > 0;
    }
  }
  std::fprintf(stderr, "0xf9ede0: %d hits (%d with a skip list); 0xfa18c0: %d steps; %d skipped (0x30d4880 slot undefined)\n",
               n_hit, n_skip, n_next, n_undef);
  std::fprintf(stderr, "0xf50320: %d pending; 0xf55ff0: pending %d / %d / %d, %d retries, %d with calls\n", n_pending,
               n_contour[0], n_contour[1], n_contour[2], n_retry, n_issue);
  float& wallTopSlot = o.exe.ref<float>(0x99c1904);
  wallTopSlot = wallTop;
  run_ls(k, {o_query, o_next, o_issue, o_search, o_contours}, n / 5,
         std::string(argv[1]) + "/../gta/ledgepaths/gta_ledgepaths.tslp", wallTopSlot);
  return k.report();
}
