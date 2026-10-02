// Oracle test of the WallContourProbe port (port/wallprobe, docs/re/wall-probe.md): runs the original probe
// functions from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the
// port on the same component bytes and compares the whole component and every collision request. Calls that
// leave the probe code (tests/wallprobe/sites.inc) go to test stubs: collision requests and results to one
// deterministic world whose hit lists use the engine's layout (the engine's hit accessors and hit sort run
// natively on them), actor position and hero config to test values. Pure math helpers run natively; any other
// target aborts with its address. States are random, built to reach every branch. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <unordered_map>
#include <memory>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallhunter.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallprobe;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
  *(int*)RVA(0xaabb8b0) = 6;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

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

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

// ---- Collision world shared by the original (through the stubs) and the port --------------------------

struct Op {
  char kind;  // 'r' ray, 's' sweep, 'i' immediate sweep, 'c' capsule, 'x' shape cast, 'n' shape create
  uint32_t handle;
  uint8_t preset, arg, flags14;
  uint16_t mask, maxHits;
  uint32_t exclude;  // actor handle left out of the request, 0xffffffff: none
  float v[10];  // from, to, radius, capsule move
  uint32_t shape = 0;
  Mat4 xf{};  // shape cast placement, shape create scale
};

constexpr uint16_t kPresetMask[16] = {0x11, 0x22, 0x33, 0x0013, 0x44, 0x55, 0x66, 0x77,
                                      0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xffff};

struct TestWorld final : World {
  uint32_t seed = 0, next = 0;
  int hitPct = 75;
  float radius = 0.4f;
  Vec3 pos{}, center{}, wallN{}, laneDir{};
  uint8_t config[0x100]{};
  std::vector<Op> ops;
  std::deque<std::vector<Hit>> hitStore;
  std::deque<HitList> lists;
  uint64_t hits = 0, multi = 0;
  // Coherent mode: hits of a recorded request lie along it near `base`, mostly flagged as walls.
  bool coherent = false;
  float base = 2.0f, baseUp = 2.0f;  // hit distance along mostly horizontal / mostly vertical requests
  int livePct = 90, flagPct = 85, normalPct = 80;
  std::unordered_map<uint32_t, std::pair<Vec3, Vec3>> geom;
  std::vector<uint32_t> none;  // handles without hits
  std::unordered_map<uint32_t, Vec3> fixedPos;  // handles whose hits are all at one point

  void reset(uint32_t s) {
    seed = s, next = 0;
    ops.clear();
    hitStore.clear();
    lists.clear();
  }
  uint32_t add(char kind, const Vec3& from, const Vec3& to, float radius, uint8_t preset, uint16_t mask,
               uint16_t maxHits, uint8_t flags14, uint8_t arg, uint32_t exclude, const Vec3& move = {}) {
    const uint32_t h = ((seed + next++) & 0xfff) | 0x10000;
    geom[h] = {from, to};
    ops.push_back({kind, h, preset, arg, flags14, mask, maxHits, exclude,
                   {from.x, from.y, from.z, to.x, to.y, to.z, radius, move.x, move.y, move.z}});
    return h;
  }
  bool is_live(uint32_t h) const {
    return (h & 0xffff) != kNoProbe && (h >> 16) != 0 && Rng(uint64_t(seed) << 32 | h ^ 0x5bd1e995).chance(livePct);
  }
  HitList* lookup(uint32_t& handle) {
    const uint32_t h = handle;
    handle = kNoProbe;
    Rng r(Rng(uint64_t(seed) << 32 | h).next());
    if (!is_live(h) || !r.chance(hitPct)) return nullptr;
    for (uint32_t x : none)
      if (x == h) return nullptr;
    const int n = r.chance(50) ? 1 : int(r.next() % 6) + 1;
    std::vector<Hit>& v = hitStore.emplace_back(n);
    for (Hit& x : v) {
      std::memset(&x, 0, sizeof x);
      x.t = r.chance(3) ? NAN : r.uni(0.0f, 1.0f);
      if (r.chance(10) && &x != &v[0]) x.t = v[0].t;
      x.flags = uint32_t(r.next()) & 0x3ff;
      x.entity = uint32_t(r.next());
      const float a = r.uni(-3.2f, 3.2f), b = r.uni(-1.5f, 1.5f);
      x.normal = {std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
      if (r.chance(50)) {
        const float k = r.chance(50) ? 0.03f : 0.3f;
        const float e = r.chance(50) ? 0.0f : r.uni(-k, k);
        x.normal = {wallN.x + r.uni(-k, k), wallN.y + e, wallN.z + r.uni(-k, k)};
      }
      if (r.chance(2)) x.normal = {};
      if (r.chance(1)) x.normal.x = NAN;
      x.pos = {center.x + r.uni(-3, 3), center.y + r.uni(-3, 6), center.z + r.uni(-3, 3)};
      if (r.chance(30) && &x != &v[0]) x.pos = {v[0].pos.x + r.uni(-0.4f, 0.4f), v[0].pos.y + r.uni(-0.4f, 0.4f),
                                                 v[0].pos.z + r.uni(-0.4f, 0.4f)};
      x.part = int16_t(r.next());
      const auto g = geom.find(h);
      if (coherent && g != geom.end()) {
        const Vec3 &a = g->second.first, &b = g->second.second;
        const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
        const float l = std::sqrt(dx * dx + dy * dy + dz * dz);
        const float b0 = std::fabs(dy) > 0.7f * l ? baseUp : base;
        const float d = (b0 + (r.chance(80) ? r.uni(-0.6f, 0.6f) : r.uni(-3.0f, 3.0f))) / (l > 0 ? l : 1.0f);
        x.pos = {a.x + dx * d, a.y + dy * d, a.z + dz * d};
        if (r.chance(flagPct)) x.flags |= 0x280;
        if (r.chance(normalPct)) {
          const float k = r.chance(70) ? 0.01f : 0.1f;
          x.normal = {wallN.x + r.uni(-k, k), wallN.y + r.uni(-k, k), wallN.z + r.uni(-k, k)};
        }
      }
    }
    if (const auto f = fixedPos.find(h); f != fixedPos.end())
      for (Hit& x : v) x.pos = f->second;
    hits++;
    if (n > 1) multi++;
    return &lists.emplace_back(HitList{v.data(), 0, uint16_t(n)});
  }

  Vec3 actorPosition() override { return pos; }
  const uint8_t* heroConfig() override { return config; }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f, uint8_t arg) override {
    return add('r', from, to, 0.0f, f.preset, mask_of(f), f.maxHits, 4, arg, exclude_of(f));
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const Filter& f) override {
    return add('s', from, to, radius, f.preset, mask_of(f), f.maxHits, 4, 0, exclude_of(f));
  }
  uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move, const Filter& f) override {
    return add('c', a, b, radius, f.preset, mask_of(f), f.maxHits, 4, 0, exclude_of(f), move);
  }
  HitList* result(uint32_t& h) override { return lookup(h); }
  uint32_t entity(uint32_t handle) override { return entity_id(handle); }
  bool live(uint32_t h) override { return is_live(h); }
  HitList* sweepNow(const Vec3& from, const Vec3& to, float radius, const Filter& f) override {
    uint32_t h = add('i', from, to, radius, f.preset, mask_of(f), f.maxHits, 4, 0, exclude_of(f));
    return lookup(h);
  }
  float moverRadius() override { return radius; }
  Vec3 lane(const Vec3&, float) override { return laneDir; }
  Vec3 platformPoint(uint32_t platform, const Vec3& p) override {
    return resolves(platform) ? platform_map(platform, p) : p;
  }
  uint32_t entityKey(uint32_t handle) override {
    uint8_t rec[0x10];
    if (!entity_record(handle, rec)) return 0;
    uint16_t a;
    uint32_t b;
    std::memcpy(&a, rec + 8, 2), std::memcpy(&b, rec + 0xc, 4);
    return uint32_t(a & 0x7ff) << 20 | (b & 0xfffff);
  }
  bool contourPlatform(uint32_t handle) override { return resolves(handle) && (actor_word78(handle) >> 19 & 1); }
  uint32_t createShape(const Vec3& s) override {
    Mat4 m{};
    m.r[0].x = s.x, m.r[1].y = s.y, m.r[2].z = s.z, m.r[3].w = 1.0f;
    return add_shape(m);
  }
  bool shapeLive(uint32_t shape) override { return shape_found(shape); }
  uint32_t shapeCast(uint32_t shape, const Mat4& xf, const Filter& f) override {
    return add_cast(shape, xf, f.preset, mask_of(f), f.maxHits, 4, exclude_of(f));
  }
  uint32_t add_shape(const Mat4& scale) {
    const uint32_t h = 0x5a000000u | ((seed + next++) & 0xffffff);
    ops.push_back({'n', h, 0, 0, 0, 0, 0, 0, {}, 0, scale});
    return h;
  }
  uint32_t add_cast(uint32_t shape, const Mat4& xf, uint8_t preset, uint16_t mask, uint16_t maxHits, uint8_t flags14,
                    uint32_t exclude) {
    const Vec3 p = {xf.r[3].x, xf.r[3].y, xf.r[3].z};
    const uint32_t h = add('x', p, p, 0.0f, preset, mask, maxHits, flags14, 0, exclude);
    ops.back().shape = shape, ops.back().xf = xf;
    return h;
  }
  // 0x2cf5d60 stand-in: a shape handle that is not a multiple of 3 exists (the callers check the generation byte).
  static bool shape_found(uint32_t h) { return h % 3 != 0; }
  // Ledge path list entries behind the 0xfa1840 stubs; `point` is the path's closest point.
  struct Cylinder {
    bool resolves, path, path4, comp;
    uint16_t a;
    uint32_t b;
    float radius;
    uint8_t flags;
    Mat3 rows;
    Vec3 point, dir;
  };
  std::vector<Cylinder> cylinders;
  void crawlCylinders(const Vec3&, std::vector<CrawlCylinder>& out) override {
    for (const Cylinder& c : cylinders)
      if (c.resolves && c.path && c.path4 && c.comp)
        out.push_back({uint32_t(c.a & 0x7ff) << 20 | (c.b & 0xfffff), c.radius, c.flags, c.rows, c.point, c.dir});
  }
  // +0x78 of the fake actor 0x29bd7b0 returns for a handle.
  static uint32_t actor_word78(uint32_t handle) { return handle * 0x9e3779b1u; }
  // 0x2bf1720 stand-in: a record for handles with a generation byte that are not multiples of 11.
  static bool entity_record(uint32_t handle, uint8_t* rec) {
    if (!(handle >> 24) || handle % 11 == 0) return false;
    std::memset(rec, 0xee, 0x10);
    const uint16_t a = uint16_t(handle * 0x9e37u >> 7);
    const uint32_t b = handle * 0x85ebca6bu;
    std::memcpy(rec + 8, &a, 2), std::memcpy(rec + 0xc, &b, 4);
    return true;
  }
  // 0x3525f20 stand-in: a shift and scale that depend on the handle.
  static Vec3 platform_map(uint32_t platform, const Vec3& p) {
    const float k = float(platform & 0xff) * 0.0625f;
    return {p.x * 0.5f + k, p.y - k, p.z + 2.0f * k};
  }
  static uint32_t entity_id(uint32_t handle) { return handle % 7 == 0 ? 0 : handle * 0x9e3779b1u; }
  // 0x29bd7b0: an actor handle resolves when it has a generation byte and is not a multiple of 5.
  static bool resolves(uint32_t handle) { return handle >> 24 && handle % 5 != 0; }
  static uint32_t exclude_of(const Filter& f) { return f.exclude && resolves(f.exclude) ? f.exclude : 0xffffffffu; }

  static uint16_t mask_of(const Filter& f) {
    uint16_t m = kPresetMask[f.preset];
    if (!f.addMask) return m;
    return uint16_t((m == 0xffff ? 0 : m) | f.addMask);
  }
};

TestWorld* g_world;

// Collision params (0x18 bytes) as the stubbed 0x2bcdee0 leaves them: +0 exclusion list, +4 hit limit, +6 preset
// mask, +0xc preset (a table value in MSM2; the probe code does not touch it), +0x14 flags.
MSABI void* s_params_init(uint8_t* p, uint32_t preset) {
  std::memset(p, 0, 0x18);
  const uint32_t none = 0xffffffff;
  std::memcpy(p, &none, 4);
  const uint16_t one = 1, mask = kPresetMask[preset & 15];
  std::memcpy(p + 4, &one, 2);
  std::memcpy(p + 6, &mask, 2);
  p[0x14] = 5;
  p[0xc] = uint8_t(preset);
  return p;
}
uint16_t u16_at(const uint8_t* p) {
  uint16_t v;
  std::memcpy(&v, p, 2);
  return v;
}
uint32_t u32_at(const uint8_t* p) {
  uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
MSABI uint32_t* s_ray(void*, uint32_t* out, const uint8_t* params, const float* from, const float* to, uint8_t arg) {
  *out = g_world->add('r', {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, 0.0f, params[0xc], u16_at(params + 6),
                      u16_at(params + 4), params[0x14], arg, u32_at(params));
  return out;
}
MSABI uint32_t* s_sweep(void*, uint32_t* out, const uint8_t* params, const float* from, const float* to,
                        float radius) {
  *out = g_world->add('s', {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, radius, params[0xc],
                      u16_at(params + 6), u16_at(params + 4), params[0x14], 0, u32_at(params));
  return out;
}
MSABI uint32_t* s_capsule(void*, uint32_t* out, const uint8_t* params, const float* a, const float* b, float radius,
                          const float* move) {
  *out = g_world->add('c', {a[0], a[1], a[2]}, {b[0], b[1], b[2]}, radius, params[0xc], u16_at(params + 6),
                      u16_at(params + 4), params[0x14], 0, u32_at(params), {move[0], move[1], move[2]});
  return out;
}
MSABI void* s_result(uint32_t* h) { return g_world->lookup(*h); }
MSABI uint32_t* s_entity(const HitList* r, uint32_t* out, int i) {
  const uint32_t h = r->hits[i].entity;
  *out = h >> 24 ? TestWorld::entity_id(h & 0xffffff) : 0;
  return out;
}
MSABI bool s_live(const uint32_t* h) { return g_world->is_live(*h); }
alignas(16) uint8_t g_records[8][0x10];
uint32_t g_recordNext;
MSABI const uint8_t* s_entity_record(const HitList* r, int i) {
  uint8_t* rec = g_records[g_recordNext++ & 7];
  return TestWorld::entity_record(r->hits[i].entity, rec) ? rec : nullptr;
}
MSABI void* s_sweep_now(void*, const uint8_t* params, const float* from, const float* to, float radius) {
  uint32_t h = g_world->add('i', {from[0], from[1], from[2]}, {to[0], to[1], to[2]}, radius, params[0xc],
                            u16_at(params + 6), u16_at(params + 4), params[0x14], 0, u32_at(params));
  return g_world->lookup(h);
}
MSABI const Vec3* s_actor_pos(void*) { return &g_world->pos; }
// Fake actors for 0x29bd7b0: the handle at +0; 0x2bd6cd0 gets actor + 0x3bc and records the handle in params +0.
alignas(16) uint8_t g_actors[8][0x400];
uint32_t g_actorNext;
MSABI void* s_resolve(const uint32_t* h) {
  if (!TestWorld::resolves(*h)) return nullptr;
  uint8_t* a = g_actors[g_actorNext++ & 7];
  std::memcpy(a, h, 4);
  const uint32_t m = TestWorld::actor_word78(*h);
  std::memcpy(a + 0x78, &m, 4);
  return a;
}
MSABI void s_exclude(uint8_t* params, const uint8_t* collider) {
  if (collider) std::memcpy(params, collider - 0x3bc, 4);
}
MSABI Vec3* s_lane(Vec3* out, void*, const Vec3*, float, uint8_t, uint8_t) {
  *out = g_world->laneDir;
  return out;
}
MSABI const uint8_t* s_config(void*) { return g_world->config - 0; }

// WallHunter per-frame inputs: what the engine stubs and fake objects return.
HunterInput g_in;
HunterPose g_pose;
bool g_graph;
uint32_t g_graphVar;
MSABI Vec3* s_platform(const uint8_t* actor, Vec3* out, const Vec3* p) {
  *out = TestWorld::platform_map(u32_at(actor), *p);
  return out;
}
MSABI uint32_t s_graph_var(void*, uint32_t hash) {
  if (hash != 0x6341694) std::abort();
  return g_graphVar;
}
// Component lookups 0x29bea20(actor+0x58, class) / 0x29bd860(actor+0x80, class).
alignas(16) uint8_t g_component[0x40];
MSABI void* s_component(void*, uint64_t cls) {
  bool has = false;
  switch (cls - 0x140000000) {
    case 0xb25dba0: has = g_in.fallReact; break;
    case 0xb259a80: has = g_in.ventTransitionWall; break;
    case 0xb25cba0: has = g_in.zipToVent; break;
    case 0xb25a3d0: has = g_in.wallCrawlEnter; break;
    default: std::abort();
  }
  return has ? g_component : nullptr;
}
MSABI Mat4* s_crawl_frame(void*, Mat4* out) {
  *out = g_pose.crawl;
  return out;
}
MSABI Vec3* s_stick(Vec3* out, void*, float* mag, float* ang, uint8_t realign, float window, float deadzone,
                    const Vec3* up, uint32_t hx, uint32_t hy, uint8_t noOverride, uint8_t snap, uint32_t halve) {
  if (ang || realign != 1 || window != 0.02f || deadzone != 0.0f || up->y != 1.0f || hx != 0x4453c00 ||
      hy != 0x73420c96 || noOverride || snap != 1 || halve)
    std::abort();
  *mag = g_in.stickMag;
  *out = g_in.stick;
  return out;
}
MSABI uint8_t s_24d0(void*) { return g_in.x24d0; }
MSABI uint8_t s_24d1(void*) { return g_in.x24d1; }
// Virtual calls: MoverStandard vf 0x80 (velocity), [cache+0x108] vf 0x80 (transform), HeroMacroState vf 0x60.
MSABI Vec3* s_mover_vel(void*, Vec3* out, uint8_t which) {
  *out = which ? g_in.vel1 : g_in.vel;
  return out;
}
MSABI Mat4* s_anim(void*, Mat4* out) {
  *out = g_in.anim;
  return out;
}
MSABI uint8_t s_macro(void*, uint32_t bits) {
  switch (bits) {
    case 0x4000: return g_in.state4000;
    case 0x10000: return g_in.state10000;
    case 4: return g_in.state4;
    case 0x40000: return g_in.state40000;
  }
  std::abort();
}
// Clearance shape: [cache+0x80] (null without g_shapeOwner), its config record 6 (+8 the radius), the shape
// object 0x2cf5d60 returns (the handle at +0).
bool g_shapeOwner;
alignas(16) uint8_t g_shapeCfg[0x10];
alignas(16) uint8_t g_shapeObj[0x40];
MSABI const uint8_t* s_shape_cfg(const uint8_t* owner, uint32_t id) {
  if (owner != g_shapeCfg || id != 6) std::abort();
  if (!g_in.hasShapeConfig) return nullptr;
  std::memcpy(g_shapeCfg + 8, &g_in.shapeConfig, 4);
  return g_shapeCfg;
}
MSABI void* s_shape(const uint32_t* h, uint32_t index) {
  if (index != (*h & 0xffffff)) std::abort();
  if (!TestWorld::shape_found(*h)) return nullptr;
  std::memcpy(g_shapeObj, h, 4);
  return g_shapeObj;
}
MSABI uint32_t* s_shape_new(void*, uint32_t* out, const void* model, const Mat4* scale, uint8_t) {
  if ((uint64_t)model != RVA(0xb1f4cc0)) std::abort();
  *out = g_world->add_shape(*scale);
  return out;
}
MSABI uint32_t* s_shape_cast(void*, uint32_t* out, const uint8_t* params, const uint8_t* shape, uint32_t zero,
                             const Mat4* xf, const Vec3* to, uint8_t two) {
  if (zero || two != 2 || std::memcmp(to, &xf->r[3], 12)) std::abort();
  *out = g_world->add_cast(u32_at(shape), *xf, params[0xc], u16_at(params + 6), u16_at(params + 4), params[0x14],
                           u32_at(params));
  return out;
}
// Ledge path list [cache+0x270] 0xfa1840(_, 5, &count): 0x44-byte records, actor handle (index + 1) at +0x34.
// 0x34d2d20 gives entity i ([+0] path object, +8 / +0xc the key words), 0x29becd0(entity + 0x58, 0xb1f8d50) its
// crawl cylinder component (+0xa0 radius, +0xb0 flags), 0x29e7250 / 0x310f410 the path's closest point and
// direction (the parameter t passed between them is the index + 0.5).
constexpr size_t kCylinders = 8;
alignas(16) uint8_t g_cylList[0x10];
alignas(16) uint8_t g_cylRecords[kCylinders][0x44];
alignas(16) uint8_t g_cylEntity[kCylinders][0x80];
alignas(16) uint8_t g_cylPath[kCylinders][0x100];
alignas(16) uint8_t g_cylComp[kCylinders][0xc0];
template <size_t N>
size_t cyl_index(const uint8_t (&arr)[kCylinders][N], const uint8_t* p) {
  const size_t i = size_t(p - arr[0]) / N;
  if (p < arr[0] || p != arr[i] || i >= g_world->cylinders.size()) std::abort();
  return i;
}
MSABI const uint8_t* s_cyl_list(const uint8_t* list, uint32_t type, uint32_t* count) {
  if (list != g_cylList || type != 5 || *count) std::abort();
  const auto& cs = g_world->cylinders;
  *count = uint32_t(cs.size());
  for (size_t i = 0; i < cs.size(); i++) {
    const TestWorld::Cylinder& c = cs[i];
    std::memset(g_cylRecords[i], 0xcd, 0x44);
    const uint64_t handle = i + 1;
    std::memcpy(g_cylRecords[i] + 0x34, &handle, 8);
    const uint64_t path = c.path ? (uint64_t)g_cylPath[i] : 0;
    std::memcpy(g_cylEntity[i], &path, 8);
    std::memcpy(g_cylEntity[i] + 8, &c.a, 2), std::memcpy(g_cylEntity[i] + 0xc, &c.b, 4);
    std::memset(g_cylPath[i], 0xcd, 0x100);
    for (int j = 0; j < 3; j++) std::memcpy(g_cylPath[i] + 0x10 * j, &c.rows.r[j], 12);
    g_cylPath[i][0x5f] = c.path4 ? 4 : 3;
    std::memcpy(g_cylComp[i] + 0xa0, &c.radius, 4);
    g_cylComp[i][0xb0] = c.flags;
  }
  return g_cylRecords[0];
}
MSABI void* s_cyl_entity(const uint64_t* h) {
  const uint64_t i = *h - 1;
  if (i >= g_world->cylinders.size()) std::abort();
  return g_world->cylinders[i].resolves ? g_cylEntity[i] : nullptr;
}
MSABI void* s_cyl_comp(const uint8_t* holder, uint64_t cls) {
  if (cls != RVA(0xb1f8d50)) std::abort();
  const size_t i = cyl_index(g_cylEntity, holder - 0x58);
  return g_world->cylinders[i].comp ? g_cylComp[i] : nullptr;
}
MSABI Vec3* s_cyl_closest(const uint8_t* path, Vec3* out, const Vec3*, float* t, uint64_t zero, uint32_t eight) {
  const size_t i = cyl_index(g_cylPath, path);
  if (zero || eight != 8 || *t != 0.0f) std::abort();
  *out = g_world->cylinders[i].point;
  *t = float(i) + 0.5f;
  return out;
}
MSABI Vec3* s_cyl_dir(const uint8_t* path80, Vec3* out, float t) {
  const size_t i = cyl_index(g_cylPath, path80 - 0x80);
  if (t != float(i) + 0.5f) std::abort();
  *out = g_world->cylinders[i].dir;
  return out;
}

uint64_t g_bad_target;
MSABI void s_unknown() {
  std::fprintf(stderr, "probe code called an unstubbed engine function\n");
  std::abort();
}

// ---- Call patching ------------------------------------------------------------------------------------

struct Site {
  uint64_t site, target;
  int jmp, size;
};
const Site kSites[] = {
#include "sites.inc"
    // Probe-internal call left out of the port: the wall state update (host input).
    {0xf563a2, 0xf56fe0, 0, 5},
    // wall_top 0xf50bd0 (SwingCam's reader of the probe): its hero config call.
    {0xf50bea, 0x107dd60, 0, 5},
};

void patch_sites() {
  const std::map<uint64_t, void*> stubs = {
      {0x2c006d0, (void*)&s_ray},        {0x2c00900, (void*)&s_sweep},     {0x2beea10, (void*)&s_result},     {0x2bf17e0, (void*)&s_entity},
      {0x2beead0, (void*)&s_live},       {0x1423c00, (void*)&s_lane},       {0x2c007d0, (void*)&s_capsule},       {0x2c00950, (void*)&s_sweep_now},
      {0x29ba760, (void*)&s_actor_pos},  {0x107dd60, (void*)&s_config},    {0x2bcdee0, (void*)&s_params_init},
      {0x2be4170, (void*)&stub_zero},    {0x2bd6cd0, (void*)&s_exclude},   {0x2bd6bc0, (void*)&stub_void},
      {0x2bd6b90, (void*)&stub_void},    {0x29ba130, (void*)&stub_void},   {0xf56fe0, (void*)&stub_void},
      {0x29bd7b0, (void*)&s_resolve},
      // WallHunter per-frame update.
      {0x3525f20, (void*)&s_platform},   {0x28cc260, (void*)&s_graph_var}, {0x29bea20, (void*)&s_component},
      {0x29bd860, (void*)&s_component},  {0x13e21d0, (void*)&s_crawl_frame}, {0x144e060, (void*)&s_stick},
      {0x1098170, (void*)&s_24d0},       {0x10981e0, (void*)&s_24d1},
      {0xfa1840, (void*)&s_cyl_list},    {0x34d2d20, (void*)&s_cyl_entity}, {0x29becd0, (void*)&s_cyl_comp},
      {0x29e7250, (void*)&s_cyl_closest}, {0x310f410, (void*)&s_cyl_dir},
      // Clearance shape: resolve, config, create (desc init 0x2b122f0, matrix class 0x3116f10, object 0x2cf61a0
      // and its activation, registration 0x2c0c780 belong to World::createShape), cast.
      {0x2cf5d60, (void*)&s_shape},      {0x107c610, (void*)&s_shape_cfg}, {0x2ce6290, (void*)&s_shape_new},
      {0x2b122f0, (void*)&stub_void},    {0x3116f10, (void*)&stub_zero},   {0x2cf61a0, (void*)&stub_zero},
      {0x2c0c780, (void*)&stub_void},    {0x2c00760, (void*)&s_shape_cast},
      {0x2bf1720, (void*)&s_entity_record},
      // Constructor 0xf5d640 and vf0 0xf5d140: component base init and the cache lookup (no cache).
      {0x2d695d0, (void*)&stub_void},    {0xf230a0, (void*)&stub_zero},
  };
  const uint64_t native[] = {0x2bf1a40, 0x2bf1960, 0x2bf18b0, 0x2bf1880, 0x2bf1920, 0x2bf1b90, 0x2bce250,
                             0x506fc05, 0x506fc95 /* sinf */, 0x3129880, 0x42a120,  0x424bc0,  0x38a3d0,  0x31297d0,
                             0x3124020, 0x311dad0, 0x3113c10, 0x31272c0 /* AngleBetween */,
                             0x31235c0 /* QuatFromAxisAngle */, 0x311dec0, 0x3127690, 0x144eba0};
  const size_t pageBytes = 0x8000;
  uint8_t* page = (uint8_t*)mmap((void*)(g_exe.base - 0x20000), pageBytes, PROT_READ | PROT_WRITE | PROT_EXEC,
                                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (page != (uint8_t*)(g_exe.base - 0x20000)) {
    std::perror("trampoline mmap");
    std::abort();
  }
  size_t used = 0;
  for (const Site& s : kSites) {
    bool nat = false;
    for (uint64_t n : native) nat |= n == s.target;
    if (nat) continue;
    auto it = stubs.find(s.target);
    void* target = it == stubs.end() ? (void*)&s_unknown : it->second;
    uint8_t* t = page + used;
    used += 32;
    // mov rax, target ; jmp rax (the unknown stub also gets the RVA in r11 for the debugger).
    t[0] = 0x49, t[1] = 0xbb;
    std::memcpy(t + 2, &s.target, 8);
    t[10] = 0x48, t[11] = 0xb8;
    std::memcpy(t + 12, &target, 8);
    t[20] = 0xff, t[21] = 0xe0;
    uint8_t* p = (uint8_t*)RVA(s.site);
    if (s.size != 5 || (p[0] != 0xe8 && p[0] != 0xe9)) {
      std::fprintf(stderr, "site %llx: unexpected encoding\n", (unsigned long long)s.site);
      std::abort();
    }
    const int32_t rel = int32_t((uint64_t)t - (uint64_t)(p + 5));
    std::memcpy(p + 1, &rel, 4);
  }
}

// ---- Engine objects the probe reads ---------------------------------------------------------------------

struct Fakes {
  alignas(16) uint8_t cache[0x400]{};
  alignas(16) uint8_t actor[0x100]{};
  alignas(16) uint8_t mover[0x800]{};
  alignas(16) uint8_t tracker[0x800]{};
  void* moverVt[0x20]{};
  void* animVt[0x20]{};
  void* macroVt[0x20]{};
  void* anim = animVt;
  void* macro = macroVt;
  uint8_t graph[0x10]{};
};
Fakes* g_fakes;

template <class T>
void put(uint8_t* base, size_t off, const T& v) {
  std::memcpy(base + off, &v, sizeof v);
}

// The WallHunter's cache and actor as 0xf64410 / 0xf5d3c0 read them, from g_in.
void wire_hunter(WallHunter& h) {
  Fakes& f = *g_fakes;
  h.cache = (uint64_t)f.cache;
  f.moverVt[0x80 / 8] = (void*)&s_mover_vel;
  f.animVt[0x80 / 8] = (void*)&s_anim;
  f.macroVt[0x60 / 8] = (void*)&s_macro;
  put(f.mover, 0, (uint64_t)f.moverVt);
  put(f.cache, 0xf8, (uint64_t)f.mover);
  put(f.cache, 0x108, g_in.hasAnim ? (uint64_t)&f.anim : uint64_t(0));
  put(f.cache, 0x250, (uint64_t)f.tracker);
  put(f.cache, 0x2c8, (uint64_t)f.graph);
  put(f.cache, 0xa8, (uint64_t)&f.macro);
  put(f.cache, 0x50, g_graph ? (uint64_t)f.graph : uint64_t(0));
  put(f.cache, 0x80, g_shapeOwner ? (uint64_t)g_shapeCfg : uint64_t(0));
  put(f.cache, 0x270, (uint64_t)g_cylList);
  put(f.actor, 0, (uint64_t)&g_in.actor);
  put(f.actor, 0x88, uint16_t(0));
  put(f.mover, 0x75c, g_in.platform);
  put(f.mover, 0x716, g_in.moveMode);
  put(f.mover, 0x461, g_in.groundValid);
  put(f.mover, 0x448, g_in.groundHeight);
  put(f.mover, 0x2a0, g_in.groundFlags);
  put(f.tracker, 0x104, g_in.tracker104);
  put(f.tracker, 0x110, g_in.tracker110);
  put(f.tracker, 0x76f, g_in.tracker76f);
}

void wire(WallContourProbe& p) {
  const uint64_t actor = (uint64_t)g_fakes->actor, cache = (uint64_t)g_fakes->cache;
  std::memcpy(p._component + 0x10, &actor, 8);
  p.cache = cache;
  const uint64_t mover = (uint64_t)g_fakes->mover;
  std::memcpy(g_fakes->cache + 0xf8, &mover, 8);
}

// ---- Random states --------------------------------------------------------------------------------------

float rfloat(Rng& r, float lo, float hi) {
  if (r.chance(1)) return NAN;
  if (r.chance(2)) return 0.0f;
  return r.uni(lo, hi);
}

Vec3 rdir(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f), b = r.chance(50) ? 0.0f : r.uni(-1.5f, 1.5f);
  return {std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
}

void random_state(Rng& r, WallContourProbe& p) {
  uint8_t* b = reinterpret_cast<uint8_t*>(&p);
  for (size_t i = 0x50; i + 4 <= sizeof p; i += 4) {
    const float f = r.uni(-4.0f, 4.0f);
    std::memcpy(b + i, &f, 4);
  }
  p.up = r.chance(70) ? Vec3{0.0f, 1.0f, 0.0f} : rdir(r);
  p.rawNormal = rdir(r);
  const Vec3 n = rdir(r);
  p.normal = {n.x, 0.0f, n.z};
  p.offset = r.chance(60) ? Vec3{} : Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  p.wallDir = r.chance(50) ? Vec3{-p.normal.x, -p.normal.y, -p.normal.z} : rdir(r);
  for (TapRay* col : {p.tap, p.tap2})
    for (int i = 0; i < 24; i++) {
      col[i].handle = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
      col[i].pending = uint8_t(r.chance(70));
      col[i].dir = rdir(r);
    }
  p.clearRaw = rfloat(r, -1.0f, 4.0f);
  p.heightBase = r.uni(0.0f, 1.0f);
  p.height = r.uni(1.0f, 2.0f);
  p.radius = r.uni(0.2f, 0.6f);
  p.clearance = rfloat(r, -0.5f, 3.0f);
  p.clearTimer = r.uni(0.0f, 0.2f);
  p.wallTime = r.uni(0.0f, 0.5f);
  p.wallTimeOn = uint8_t(r.chance(50));
  p.clearPending = uint8_t(r.chance(80));
  p.clearFirst = uint8_t(r.chance(20));
  for (uint32_t& h : p.clearHandle) h = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  p.valid = uint8_t(r.chance(70));
  p.wallNormal = rdir(r);
  if (r.chance(40)) {
    p.wallNormal = {p.normal.x, r.chance(10) ? r.uni(-0.15f, 0.05f) : r.uni(-0.1f, 0.0f), p.normal.z};
    for (TapHit& h : p.tap2Hit) {
      h.hit = uint8_t(!r.chance(3));
      const float e = r.chance(70) ? 0.01f : 0.2f;
      h.normal = {p.wallNormal.x + r.uni(-e, e), p.wallNormal.y + r.uni(-e, e), p.wallNormal.z + r.uni(-e, e)};
    }
  }
}

void random_fan(Rng& r, Fan& f, const Vec3& n) {
  uint8_t* b = reinterpret_cast<uint8_t*>(&f);
  for (size_t i = 0; i + 4 <= sizeof f; i += 4) {
    const float x = r.uni(-4.0f, 4.0f);
    std::memcpy(b + i, &x, 4);
  }
  for (FanRay& q : f.ray) {
    q.handle = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
    q.start = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
    q.end = r.chance(5) ? q.start : Vec3{q.start.x + r.uni(-8, 8), q.start.y + r.uni(-8, 8), q.start.z + r.uni(-8, 8)};
    const float e = r.chance(60) ? 0.03f : 0.6f;
    q.flat = {n.x + r.uni(-e, e), 0.0f, n.z + r.uni(-e, e)};
    q.normal = {n.x + r.uni(-e, e), n.y + r.uni(-e, e), n.z + r.uni(-e, e)};
    q.dist = r.chance(20) ? 100.0f : r.uni(0.0f, 8.0f);
    q.hit = uint8_t(r.chance(60)), q.wall = uint8_t(r.chance(60));
    q.flag9 = uint8_t(r.chance(50)), q.solid = uint8_t(r.chance(50));
  }
  f.range = r.chance(20) ? 0.0f : r.uni(1.0f, 10.0f);
  f.minDist = r.chance(30) ? 1e30f : r.uni(0.0f, 10.0f);
  f.sweepsOnly = uint8_t(r.chance(30));
}

void random_hunt(Rng& r, WallContourProbe& p, const TestWorld& w) {
  JumpHunt& h = p.hunt;
  for (uint32_t& x : h.handle) x = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  for (uint32_t& x : h.ladder) x = r.chance(5) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  h.pending = uint8_t(r.chance(85));
  h.ladderPending = uint8_t(r.chance(80));
  h.clear = uint8_t(r.chance(70));
  h.miss = uint8_t(r.chance(20));
  h.range = r.chance(10) ? 1e30f : r.chance(5) ? 7.92f : r.uni(-1.0f, 10.0f);
  h.dir = r.chance(80) ? p.up : rdir(r);
  h.point = {w.center.x + r.uni(-3, 3), w.center.y + r.uni(-3, 6), w.center.z + r.uni(-3, 3)};
  h.point2 = {w.pos.x + r.uni(-2, 2), w.pos.y + r.uni(-2, 2), w.pos.z + r.uni(-2, 2)};
  h.normal2 = rdir(r);
  const Vec3& n = p.normal;
  for (TapHit& t : p.tapHit) {
    t.hit = uint8_t(!r.chance(10));
    t.up = r.uni(-1.0f, 8.0f);
    const float d = r.uni(-1.5f, 2.5f);
    t.pos = {w.pos.x - p.offset.x + n.x * d, w.pos.y - p.offset.y + r.uni(0.0f, 6.0f), w.pos.z - p.offset.z + n.z * d};
  }
  if (r.chance(50))
    for (int i = 0; i < 24; i++) p.tapHit[i].up = float(i) * 0.33f + r.uni(-0.05f, 0.05f);
}

void random_world(Rng& r, TestWorld& w) {
  w.pos = {r.uni(-500, 500), r.uni(-5, 200), r.uni(-500, 500)};
  w.center = {w.pos.x + r.uni(-2, 2), w.pos.y + r.uni(-2, 4), w.pos.z + r.uni(-2, 2)};
  float c[5] = {r.uni(0.5f, 1.0f), r.uni(1.5f, 2.0f), r.uni(1.0f, 3.0f), r.uni(1.0f, 3.0f), r.uni(-90.0f, 90.0f)};
  if (r.chance(2)) c[4] = NAN;
  std::memcpy(w.config + 0xb0, c, sizeof c);
  w.hitPct = r.chance(20) ? 100 : int(r.next() % 101);
  w.radius = r.chance(3) ? NAN : r.uni(0.2f, 0.6f);
  w.laneDir = r.chance(10) ? Vec3{0.0f, 1.0f, 0.0f} : rdir(r);
}

// ---- Comparison -----------------------------------------------------------------------------------------

void compare_state(ts::Checker& k, const WallContourProbe& a, const WallContourProbe& b, const char* what,
                   uint64_t i) {
  const uint8_t* pa = reinterpret_cast<const uint8_t*>(&a);
  const uint8_t* pb = reinterpret_cast<const uint8_t*>(&b);
  if (std::getenv("WALLPROBE_DEBUG") && std::memcmp(pa + 0x48, pb + 0x48, sizeof a - 0x48)) {
    static int shown = 0;
    for (size_t o = 0x48; o < sizeof a && shown < 20; o += 4)
      if (std::memcmp(pa + o, pb + o, 4)) {
        uint32_t x, y;
        std::memcpy(&x, pa + o, 4), std::memcpy(&y, pb + o, 4);
        std::printf("%s case %llu +0x%zx orig %08x port %08x\n", what, (unsigned long long)i, o, x, y);
        shown++;
      }
  }
  k.eq_bytes(span_of(pb + 0x48, sizeof b - 0x48), span_of(pa + 0x48, sizeof a - 0x48), what, i);
}

void compare_ops(ts::Checker& k, const std::vector<Op>& a, const std::vector<Op>& b, const char* what, uint64_t i) {
  k.eq_u32(uint32_t(b.size()), uint32_t(a.size()), what, i);
  for (size_t j = 0; j < a.size() && j < b.size(); j++) {
    const Op &x = a[j], &y = b[j];
    k.eq_u32(uint32_t(y.kind) << 24 | y.preset << 16 | y.arg << 8 | y.flags14,
             uint32_t(x.kind) << 24 | x.preset << 16 | x.arg << 8 | x.flags14, what, i);
    k.eq_u32(uint32_t(y.mask) << 16 | y.maxHits, uint32_t(x.mask) << 16 | x.maxHits, what, i);
    k.eq_u32(y.handle, x.handle, what, i);
    k.eq_u32(y.exclude, x.exclude, what, i);
    k.eq_bytes(span_of(y.v, sizeof y.v), span_of(x.v, sizeof x.v), what, i);
    k.eq_u32(y.shape, x.shape, what, i);
    k.eq_bytes(span_of(&y.xf, sizeof y.xf), span_of(&x.xf, sizeof x.xf), what, i);
    static int shown = 0;
    if (std::getenv("WALLPROBE_DEBUG") && shown < 6 && std::memcmp(x.v, y.v, sizeof x.v)) {
      shown++;
      std::printf("%s case %llu op %zu: orig", what, (unsigned long long)i, j);
      for (float f : x.v) std::printf(" %a", f);
      std::printf("\n   port");
      for (float f : y.v) std::printf(" %a", f);
      std::printf("\n");
    }
  }
}

struct Stats {
  uint64_t cases = 0, rays = 0, sweeps = 0, hits = 0, multi = 0, ledgeTrue = 0, ledgeMoved = 0, contourOk = 0,
           contourOk2 = 0, leapTrue = 0;
};

using Fn = MSABI void (*)(void*);

struct Runner {
  std::unique_ptr<WallContourProbe> a = std::make_unique<WallContourProbe>(),
                                    b = std::make_unique<WallContourProbe>();
  TestWorld wa, wb;
  Stats st;
  float dt = 1.0f / 30;

  // Runs the original at `rva` on a copy of `in` and `port` on another, with identical worlds.
  template <class F>
  void run(ts::Checker& k, const WallContourProbe& in, const TestWorld& w, uint32_t seed, uint64_t rva, F port,
           const char* what, uint64_t i) {
    run_with(k, in, w, seed, [&](WallContourProbe* q) {
      if (rva == 0xf56700)
        ((MSABI void (*)(void*, float))RVA(rva))(q, dt);
      else
        ((Fn)RVA(rva))(q);
    }, port, what, i);
  }

  template <class O, class F>
  void run_with(ts::Checker& k, const WallContourProbe& in, const TestWorld& w, uint32_t seed, O orig, F port,
                const char* what, uint64_t i) {
    *a = in, *b = in;
    wire(*a), wire(*b);
    for (TestWorld* x : {&wa, &wb}) {
      x->pos = w.pos, x->center = w.center, x->hitPct = w.hitPct, x->wallN = w.wallN, x->radius = w.radius;
      x->laneDir = w.laneDir, x->coherent = w.coherent, x->base = w.base, x->baseUp = w.baseUp, x->geom = w.geom, x->none = w.none;
      x->fixedPos = w.fixedPos;
      x->livePct = w.livePct, x->flagPct = w.flagPct, x->normalPct = w.normalPct;
      std::memcpy(x->config, w.config, sizeof x->config);
      x->reset(seed);
      x->hits = x->multi = 0;
    }
    g_world = &wa;
    std::memcpy(g_fakes->mover + 0x78, &w.radius, 4);
    orig(a.get());
    port(*b, wb);
    if (std::getenv("WALLPROBE_DEBUG") && std::memcmp(&a->tapBase, &b->tapBase, 12)) {
      float c[5];
      std::memcpy(c, w.config + 0xb0, sizeof c);
      std::printf("case %llu up.y %a clearRaw %a heightBase %a config %a %a %a %a %a sin %a\n",
                  (unsigned long long)i, in.up.y, in.clearRaw, in.heightBase, c[0], c[1], c[2], c[3], c[4],
                  crt_sinf(c[4] * 0.0174532924f));
    }
    compare_state(k, *a, *b, what, i);
    compare_ops(k, wa.ops, wb.ops, what, i);
    st.cases++;
    for (const Op& o : wa.ops) (o.kind == 'r' ? st.rays : st.sweeps)++;
    st.hits += wa.hits, st.multi += wa.multi;
  }
};

int test_random(Runner& run) {
  ts::Checker k{"random"};
  Rng r(91);
  auto p = std::make_unique<WallContourProbe>();
  TestWorld w;
  for (uint64_t i = 0; i < 20000; i++) {
    random_state(r, *p);
    random_world(r, w);
    w.wallN = p->normal;
    run.run(k, *p, w, uint32_t(r.next()), 0xf53160, [](WallContourProbe& q, World& x) { issue_taps(q, x); },
            "issue taps 0xf53160", i);
    run.run(k, *p, w, uint32_t(r.next()), 0xf55ae0, [](WallContourProbe& q, World& x) { collect_taps(q, x); },
            "collect taps 0xf55ae0", i);
    run.run(k, *p, w, uint32_t(r.next()), 0xf51430, [](WallContourProbe& q, World& x) { issue_ground(q, x); },
            "issue ground 0xf51430", i);
    p->wallPending = uint8_t(r.chance(85));
    if (r.chance(10)) p->wallDir = {};
    run.run(k, *p, w, uint32_t(r.next()), 0xf53b60, [](WallContourProbe& q, World& x) { collect_ground(q, x); },
            "collect ground 0xf53b60", i);
    run.run(k, *p, w, uint32_t(r.next()), 0xf50f40, [](WallContourProbe& q, World& x) { issue_body(q, x); },
            "issue body 0xf50f40", i);
    {
      const Vec3 n = r.chance(50) ? Vec3{p->normal.x, 0.0f, p->normal.z} : rdir(r);
      random_fan(r, p->fanA, n);
      TestWorld wf = w;
      wf.wallN = n;
      const Vec3 dir = r.chance(50) ? Vec3{-n.x, -n.y, -n.z} : rdir(r);
      const Vec3 o = {w.pos.x + r.uni(-1, 1), w.pos.y + r.uni(-1, 1), w.pos.z + r.uni(-1, 1)};
      const bool raised = r.chance(30), single = r.chance(30);
      const Filter flt = {uint8_t(r.chance(50) ? 3 : 0xf), uint16_t(r.chance(50) ? 0 : 0x280), 1};
      run.run_with(k, *p, wf, uint32_t(r.next()), [&](WallContourProbe* q) {
        alignas(16) uint8_t params[0x18];
        s_params_init(params, flt.preset);
        params[0x14] = 4;
        const uint16_t mask = TestWorld::mask_of(flt);
        std::memcpy(params + 6, &mask, 2);
        ((MSABI void (*)(void*, const Vec3*, const Vec3*, void*, uint8_t, uint8_t, uint8_t))RVA(0xf62af0))(
            &q->fanA, &dir, &o, params, raised, single, 0);
      }, [&](WallContourProbe& q, World& x) { issue_fan(q.fanA, x, dir, o, flt, raised, single); },
      "issue fan 0xf62af0", i);
      random_fan(r, p->fanA, n);
      if (r.chance(80)) std::memset(&p->fanA, 0, sizeof p->fanA);
      {
        TestWorld wi = wf;
        wi.reset(uint32_t(r.next()));
        issue_fan(p->fanA, wi, dir, o, flt, raised, single);
        wf.geom = wi.geom;
      }
      wf.coherent = r.chance(70);
      wf.base = r.uni(0.3f, 6.0f);
      if (wf.coherent) wf.hitPct = r.chance(50) ? 100 : 95;
      const float limit = r.chance(70) ? 0.0f : r.uni(0.0f, 6.0f);
      run.run_with(k, *p, wf, uint32_t(r.next()), [&](WallContourProbe* q) {
        ((MSABI void (*)(void*, float))RVA(0xf5e8c0))(&q->fanA, limit);
      }, [&](WallContourProbe& q, World& x) { collect_fan(q.fanA, x, limit); }, "collect fan 0xf5e8c0", i);
      run.run(k, *p, w, uint32_t(r.next()), 0xf51b20, [](WallContourProbe& q, World& x) { issue_lane_fan(q, x); },
              "lane fan 0xf51b20", i);
    }
    {
      random_hunt(r, *p, w);
      TestWorld wh = w;
      wh.wallN = p->normal;
      run.run(k, *p, wh, uint32_t(r.next()), 0xf51da0, [](WallContourProbe& q, World& x) { issue_jump_hunt(q, x); },
              "issue jump hunt 0xf51da0", i);
      {
        TestWorld wi = wh;
        wi.reset(uint32_t(r.next()));
        p->hunt.miss = 0, p->hunt.clear = 1;
        issue_jump_hunt(*p, wi);
        wh.geom = wi.geom;
      }
      {
        const JumpHunt issued = p->hunt;
        random_hunt(r, *p, w);
        std::memcpy(p->hunt.handle, issued.handle, sizeof issued.handle);
        std::memcpy(p->hunt.ladder, issued.ladder, sizeof issued.ladder);
        p->hunt.start = issued.start, p->hunt.dir = issued.dir;
      }
      p->hunt.pending = uint8_t(r.chance(95));
      p->hunt.ladderPending = uint8_t(r.chance(90));
      wh.coherent = r.chance(80);
      wh.base = r.uni(0.3f, 4.0f);
      wh.baseUp = r.uni(0.3f, 10.0f);
      if (wh.coherent) wh.hitPct = 97;
      if (r.chance(50)) wh.livePct = 100;
      if (r.chance(50)) wh.flagPct = 100;
      if (r.chance(5)) p->hunt.dir = {};
      if (r.chance(60)) wh.none = {p->hunt.handle[1], p->hunt.handle[2]};
      const uint32_t seed = uint32_t(r.next());
      {
        auto q = std::make_unique<WallContourProbe>(*p);
        TestWorld wd = wh;
        wd.reset(seed);
        wd.coherent = wh.coherent;
        collect_jump_hunt(*q, wd);
        const float e = r.chance(80) ? 0.3f : 2.0f;
        p->hunt.point = {q->hunt.point.x + r.uni(-e, e), q->hunt.point.y + r.uni(-e, e), q->hunt.point.z + r.uni(-e, e)};
        p->hunt.range = q->hunt.range + r.uni(-2.5f, 2.5f);
      }
      run.run(k, *p, wh, seed, 0xf547e0, [](WallContourProbe& q, World& x) { collect_jump_hunt(q, x); },
              "collect jump hunt 0xf547e0", i);
    }
    {
      p->active = uint8_t(r.chance(85));
      run.run(k, *p, w, uint32_t(r.next()), 0xf56370, [](WallContourProbe& q, World& x) { issue_frame(q, x); },
              "issue frame 0xf56370", i);
      TestWorld wc = w;
      if (r.chance(60)) {
        TestWorld wi = w;
        wi.reset(uint32_t(r.next()));
        p->active = 1;
        p->hunt.miss = 0, p->hunt.clear = 1;
        issue_frame(*p, wi);
        wc.geom = wi.geom;
        wc.coherent = r.chance(80);
        wc.base = r.uni(0.3f, 7.0f);
        wc.baseUp = r.uni(0.3f, 10.0f);
        if (wc.coherent) wc.hitPct = 97;
        if (r.chance(50)) wc.livePct = 100;
        if (r.chance(50)) wc.flagPct = 100;
        p->capPending = uint8_t(r.chance(90));
        p->upPending = uint8_t(r.chance(90));
        if (r.chance(50)) p->tap[0].pending = 0;
      }
      const uint32_t seed = uint32_t(r.next());
      if (!p->tap[0].pending && r.chance(80)) {
        auto q = std::make_unique<WallContourProbe>(*p);
        TestWorld wd = wc;
        wd.reset(seed);
        collect_all(*q, wd);
        const Fan& f = q->fanA;
        const float top = f.point.y - w.pos.y;
        for (int j = 0; j < 24; j++) {
          TapHit& t = p->tap2Hit[j];
          t.up = top - 7.0f + float(j) * (14.0f / 24.0f) + r.uni(-0.2f, 0.2f);
          t.hit = uint8_t(!r.chance(5));
          t.flags = r.chance(90) ? 0x80u : uint32_t(r.next() & 0x37f);
          t.dist = r.chance(90) ? r.uni(0.0f, 5.0f) : r.uni(5.0f, 6.0f);
          t.hit = uint8_t(!r.chance(15));
          const float o = r.chance(t.hit ? 90 : 30) ? r.uni(-0.5f, 0.98f) : r.uni(1.0f, 2.0f);
          t.pos = {f.point.x + f.normal.x * o, f.point.y + r.uni(-3, 3), f.point.z + f.normal.z * o};
        }
      }
      for (Contour& c : p->contour) {
        c.result.ok = uint8_t(r.chance(60));
        c.result.id = uint32_t(r.next() & 3);
        c.result.pos.y = w.pos.y + r.uni(-1.0f, 7.0f);
      }
      run.run(k, *p, wc, seed, 0xf4fd90, [](WallContourProbe& q, World& x) { collect_all(q, x); },
              "collect all 0xf4fd90", i);
      {
        const int ci = int(r.next() % 3);
        ContourSearch& s = p->contour[ci].search;
        s.pending = uint8_t(r.chance(90));
        s.platform = uint32_t(r.next());
        if (r.chance(30)) s.platform &= 0xffffff;
        s.noPlatform = uint8_t(r.chance(40)), s.needGap = uint8_t(r.chance(50)), s.x90 = uint8_t(r.chance(20));
        s.pos = {w.pos.x + r.uni(-1, 1), w.pos.y + r.uni(-1, 1), w.pos.z + r.uni(-1, 1)};
        s.dir = r.chance(5) ? Vec3{} : rdir(r);
        if (r.chance(2)) s.dir.y = NAN;
        s.maxDist = r.chance(40) ? 0.0f : r.chance(10) ? -1.0f : r.chance(5) ? NAN : r.uni(0.5f, 6.0f);
        for (int o = 0; o < 0x44; o += 4) {
          uint32_t h = uint32_t(r.next());
          if (r.chance(10)) h |= 0xffff;
          std::memcpy(s.req + o, &h, 4);
        }
        TestWorld wk = w;
        wk.hitPct = r.chance(50) ? 100 : r.chance(50) ? 90 : 50;
        if (r.chance(60)) wk.livePct = 100;
        if (r.chance(60)) {
          // A wall in front of the search: blockers and sides mostly dead, ladder ray k hits at base +- noise
          // along -dir, height 2 + 0.75 k; some ladder rays dead.
          wk.coherent = true, wk.livePct = 100, wk.hitPct = 100;
          wk.base = wk.baseUp = r.uni(0.3f, 6.0f);
          if (r.chance(70)) {
            const float a = r.uni(-3.2f, 3.2f);
            s.dir = {std::cos(a), 0.0f, std::sin(a)};
          }
          s.maxDist = r.chance(60) ? wk.base + r.uni(0.7f, 3.0f) : r.chance(50) ? wk.base + r.uni(-0.7f, 0.7f) : 0.0f;
          const uint32_t dead = 0xffff;
          uint8_t* sb = reinterpret_cast<uint8_t*>(&s);
          for (int o : {0x36, 0x3a, 0x3e})
            if (r.chance(80)) std::memcpy(sb + o, &dead, 4);
          for (int o : {0x42, 0x46})
            if (r.chance(60)) std::memcpy(sb + o, &dead, 4);
          const uint32_t gapFrom = r.chance(40) ? 8 : r.chance(60) ? 6 + uint32_t(r.next() % 2) : uint32_t(r.next() % 8);
          for (uint32_t kk = 0; kk < 8; kk++) {
            uint32_t h = uint32_t(r.next()) | 0x10000u;
            if ((h & 0xffff) == 0xffff) h ^= 1;
            if (kk >= gapFrom && r.chance(80)) h |= 0xffff;
            const Vec3 a = {s.pos.x, s.pos.y + 2.0f + 0.75f * float(kk), s.pos.z};
            wk.geom[h] = {a, {a.x - s.dir.x * 10.0f, a.y - s.dir.y * 10.0f, a.z - s.dir.z * 10.0f}};
            std::memcpy(sb + 0x5a + 4 * kk, &h, 4);
          }
          const float cfgMax = wk.base + r.uni(0.7f, 3.0f);
          std::memcpy(wk.config + 0xc8, &cfgMax, 4);
          if (r.chance(40)) {
            // Exact distances: search at the origin along +x, so a hit at x = -t is at distance t exactly; t is
            // one of the ledge test's boundaries (1, maxDist, 0.66 * the first gap height) or NaN.
            s.pos = {0.0f, s.pos.y, 0.0f};
            s.dir = {1.0f, 0.0f, 0.0f};
            const float maxEff = s.maxDist > 0.0f ? s.maxDist : cfgMax;
            const float gapAt = r.chance(50) ? 6.5f : 7.25f;
            for (uint32_t kk = 0; kk < 8; kk++) {
              uint32_t h;
              std::memcpy(&h, sb + 0x5a + 4 * kk, 4);
              const float opts[5] = {1.0f, maxEff, gapAt * 0.66f, wk.base, r.uni(1.0f, 5.0f)};
              float t = opts[r.next() % 5];
              if (r.chance(3)) t = NAN;
              wk.fixedPos[h] = {-t, s.pos.y + 2.0f + 0.75f * float(kk), 0.0f};
            }
          }
        }
        const uint8_t readPos = uint8_t(r.chance(50));
        run.run_with(k, *p, wk, uint32_t(r.next()), [&](WallContourProbe* q) {
          ((MSABI void (*)(void*, void*, void*, uint8_t))RVA(0xf55640))(q, &q->contour[ci].search,
                                                                       &q->contour[ci].result, readPos);
        }, [&](WallContourProbe& q, World& x) { collect_contour(q, x, ci); }, "collect contour 0xf55640", i);
        run.st.contourOk += run.a->contour[ci].result.ok && s.pending;
        run.st.contourOk2 += run.a->contour[ci].result.ok2 && s.pending;
      }

      if (r.chance(80)) p->tap[0].pending = 0;
      if (r.chance(70)) {
        const float step = r.chance(80) ? r.uni(0.0f, 0.3f) : r.uni(0.0f, 1.0f);
        for (int j = 0; j < 9; j++) {
          TapHit& t = p->tapHit[j];
          t.hit = uint8_t(!r.chance(4));
          t.flags = r.chance(90) ? 0x6bfu : uint32_t(r.next() & 0x3ff);
          t.up = float(j) * 0.33f - 0.5f + r.uni(-0.1f, 0.1f);
          if (r.chance(2)) t.up = NAN;
          t.dist = r.chance(90) ? float(j) * step * (r.chance(50) ? 1.0f : -1.0f) + r.uni(-0.05f, 0.05f)
                                : r.uni(-3.0f, 3.0f);
          if (r.chance(1)) t.dist = NAN;
          t.pos = {w.pos.x + r.uni(-1, 1), w.pos.y + t.up, w.pos.z + r.uni(-1, 1)};
        }
        p->capHit = uint8_t(r.chance(70));
        p->capDist = r.chance(10) ? NAN : r.uni(-0.5f, 3.0f);
        p->valid = uint8_t(r.chance(70));
        p->wallFlags[0] = r.chance(70) ? 0x6bfu : uint32_t(r.next() & 0x3ff);
        const float lim = p->capHit ? p->capDist : 1e30f;
        if (r.chance(10)) p->tapHit[r.next() % 9].up = lim - 0.01f;
        if (r.chance(10)) p->tapHit[r.next() % 9].up = lim - 0.4f;
      }
      struct Ledge {
        Vec3 out;
        uint32_t ok;
      } la, lb;
      for (Ledge* l : {&la, &lb}) std::memset(l, 0xcd, sizeof *l);
      run.run_with(k, *p, wc, seed, [&](WallContourProbe* q) {
        la.ok = ((MSABI uint8_t (*)(void*, Vec3*))RVA(0xf509c0))(q, &la.out);
      }, [&](WallContourProbe& q, World& x) { lb.ok = ledge_point(q, x, lb.out); }, "ledge point 0xf509c0", i);
      k.eq_bytes(span_of(&lb, sizeof lb), span_of(&la, sizeof la), "ledge point outputs", i);
      run.st.ledgeTrue += la.ok;
      run.st.ledgeMoved += std::memcmp(&la.out, &run.a->point, 12) != 0;
      // The 30 m reach limit on both sides, NaN, and fan A's ok flag.
      p->capHit = uint8_t(r.chance(50));
      const int pick = int(r.next() % 4);
      p->capDist = pick == 0 ? 30.0f : pick == 1 ? std::nextafter(30.0f, 0.0f) : pick == 2 ? NAN : r.uni(0.0f, 60.0f);
      p->fanA.okA = uint8_t(r.chance(60));
      struct Leap {
        Vec3 point, normal;
        uint32_t entity, ok;
      } ta, tb;
      for (Leap* l : {&ta, &tb}) std::memset(l, 0xcd, sizeof *l);
      run.run_with(k, *p, wc, seed, [&](WallContourProbe* q) {
        ta.ok = ((MSABI uint8_t (*)(void*, Vec3*, Vec3*, uint32_t*))RVA(0xf50c70))(q, &ta.point, &ta.normal,
                                                                                  &ta.entity);
      }, [&](WallContourProbe& q, World& x) { tb.ok = leap_target(q, x, tb.point, tb.normal, tb.entity); },
          "leap target 0xf50c70", i);
      k.eq_bytes(span_of(&tb, sizeof tb), span_of(&ta, sizeof ta), "leap target outputs", i);
      run.st.leapTrue += ta.ok;
    }
    {
      Vec3 n = r.chance(70) ? rdir(r) : r.chance(30) ? Vec3{} : r.chance(50) ? Vec3{-0.0f, 1.0f, 0.0f} : rdir(r);
      if (r.chance(3)) n.x = NAN;
      const Vec3 off = r.chance(50) ? Vec3{} : rdir(r);
      const bool timed = r.chance(50);
      run.run_with(k, *p, w, 0, [&](WallContourProbe* q) {
        ((MSABI void (*)(void*, void*, const Vec3*, const Vec3*, uint8_t))RVA(0xf55f30))(q, nullptr, &n, &off, timed);
      }, [&](WallContourProbe& q, World&) { set_wall_normal(q, n, off, timed); }, "wall normal 0xf55f30", i);
    }
    {
      // Column 2 dist steps around the drop limit -(config +0xb0 + +0xc8), misses and NaNs.
      float c8 = r.chance(10) ? 0.0f : r.uni(0.0f, 2.0f), b0;
      std::memcpy(&b0, w.config + 0xb0, 4);
      const float lim = b0 + c8;
      float d = 0.0f;
      const bool pass = r.chance(20);  // every tap within the limit: 1e30
      for (TapHit& t : p->tap2Hit) {
        t.hit = uint8_t(pass || !r.chance(3));
        t.start.y = r.uni(-5.0f, 40.0f);
        const int pick = pass ? (r.chance(50) ? 3 : 5) : int(r.next() % 6);
        d = pick == 0 ? d - lim : pick == 1 ? d - lim - 1e-4f : pick == 2 ? d - lim * r.uni(0.0f, 0.99f)
            : pick == 3 ? d + r.uni(0.0f, 1.0f) : pick == 4 ? (r.chance(10) ? NAN : r.uni(-3.0f, 3.0f)) : d;
        t.dist = d;
      }
      uint8_t old[4];
      std::memcpy(old, w.config + 0xc8, 4);
      std::memcpy(w.config + 0xc8, &c8, 4);
      float ta, tb;
      run.run_with(k, *p, w, 0, [&](WallContourProbe* q) { ta = ((MSABI float (*)(void*))RVA(0xf50bd0))(q); },
                   [&](WallContourProbe& q, World& x) { tb = wall_top(q, x.heroConfig()); }, "wall top 0xf50bd0", i);
      k.eq_bytes(span_of(&tb, 4), span_of(&ta, 4), "wall top", i);
      std::memcpy(w.config + 0xc8, old, 4);
    }
    run.dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.1f);
    if (r.chance(5)) p->clearTimer = 0.1f - run.dt;
    run.run(k, *p, w, uint32_t(r.next()), 0xf56700,
            [&](WallContourProbe& q, World& x) { update_clearance(q, x, run.dt); }, "clearance 0xf56700", i);
    run.run(k, *p, w, uint32_t(r.next()), 0xf535b0, [](WallContourProbe& q, World&) { reset(q); },
            "reset 0xf535b0", i);
  }
  std::printf("random: %llu cases, %llu rays, %llu sweeps, %llu results with hits (%llu with several); ledge point "
              "%llu true, %llu moved up the taps; contour collect ok %llu, ok2 %llu; leap target %llu true\n",
              (unsigned long long)run.st.cases, (unsigned long long)run.st.rays, (unsigned long long)run.st.sweeps,
              (unsigned long long)run.st.hits, (unsigned long long)run.st.multi, (unsigned long long)run.st.ledgeTrue,
              (unsigned long long)run.st.ledgeMoved, (unsigned long long)run.st.contourOk,
              (unsigned long long)run.st.contourOk2, (unsigned long long)run.st.leapTrue);
  return k.report();
}

// ---- WallHunter ------------------------------------------------------------------------------------------

float fbits(Rng& r, float lo, float hi) { return r.chance(1) ? NAN : r.uni(lo, hi); }

// Fans around one wall: mostly pointing into it from near the hero, with normals near the wall's.
void random_hunter(Rng& r, WallHunter& h, const TestWorld& w) {
  uint8_t* b = reinterpret_cast<uint8_t*>(&h);
  for (size_t i = 0x50; i + 4 <= sizeof h; i += 4) {
    const float f = r.uni(-4.0f, 4.0f);
    std::memcpy(b + i, &f, 4);
  }
  const float a = r.uni(-3.2f, 3.2f);
  const Vec3 n = {std::cos(a), 0.0f, std::sin(a)}, t = {-n.z, 0.0f, n.x};
  const Vec3 p = {w.pos.x, w.pos.y + (r.chance(50) ? 1.01f : 0.0f), w.pos.z};
  for (Fan& f : h.fan) {
    random_fan(r, f, n);
    const float e = r.chance(60) ? 0.05f : 0.5f;
    f.dir = r.chance(75) ? Vec3{-n.x + r.uni(-e, e), r.uni(-e, e), -n.z + r.uni(-e, e)} : rdir(r);
    if (r.chance(3)) f.dir = {0.0f, 1.0f, 0.0f};
    f.okA = uint8_t(r.chance(75));
    f.dist = fbits(r, 0.0f, 4.0f);
    const float d = r.uni(0.0f, 3.0f), l = r.chance(70) ? r.uni(-1.0f, 1.0f) : r.uni(-4.0f, 4.0f);
    f.point = {p.x - n.x * d + t.x * l, p.y + r.uni(-2.0f, 2.0f), p.z - n.z * d + t.z * l};
    const float k = r.chance(70) ? 0.05f : 0.6f;
    f.normal = r.chance(85) ? Vec3{n.x + r.uni(-k, k), r.uni(-k, k), n.z + r.uni(-k, k)} : rdir(r);
    f.minDist = r.chance(20) ? 1e30f : fbits(r, 0.0f, 10.0f);
  }
  random_fan(r, h.fan7, n);
  const Vec3 sd = r.chance(70) ? Vec3{-n.x, 0.0f, -n.z} : rdir(r);
  for (FanRay* q : {&h.side, h.sideA, h.sideA + 1, h.sideA + 2, h.sideA + 3, h.sideB, h.sideB + 1, h.sideB + 2,
                    h.sideB + 3}) {
    q->handle = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
    q->start = {p.x + r.uni(-0.5f, 0.5f), p.y + r.uni(-0.5f, 0.5f), p.z + r.uni(-0.5f, 0.5f)};
    const float len = r.chance(3) ? 0.0f : r.uni(1.0f, 6.0f);
    q->end = {q->start.x + sd.x * len, q->start.y + sd.y * len, q->start.z + sd.z * len};
    const float e = r.chance(60) ? 0.1f : 1.0f;
    q->flat = {n.x + r.uni(-e, e), 0.0f, n.z + r.uni(-e, e)};
    q->along = fbits(r, 0.0f, 10.0f);
    q->dist = r.chance(10) ? 100.0f : fbits(r, 0.0f, 10.0f);
  }
  if (r.chance(10))
    for (FanRay& q : h.sideA) q.along = h.side.dist;
  if (r.chance(10))
    for (FanRay& q : h.sideB) q.along = h.side.dist;
  h.fansPending = uint8_t(r.chance(40));
  h.fan7Pending = uint8_t(r.chance(40));
  h.sidePending = uint8_t(r.chance(40));
  h.sideDone = uint8_t(r.chance(70));
  for (uint32_t& x : h.clearHandle) x = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  h.clearPending = uint8_t(r.chance(60));
  h.clear = uint8_t(r.chance(60));
  h.crawl = uint8_t(r.chance(25));
  h.state4 = uint8_t(r.chance(20));
  h.useOverride = uint8_t(r.chance(20));
  h.frameOverride.r[3] = {w.pos.x + r.uni(-1, 1), w.pos.y + r.uni(-1, 1), w.pos.z + r.uni(-1, 1), 1.0f};
  h.exclude = r.chance(30) ? 0u : uint32_t(r.next());
  h.platform = r.chance(50) ? 0u : uint32_t(r.next());
  h.shapeIssued = uint8_t(r.chance(60));
  h.shapeHits = uint8_t(r.next() % 6);
  for (FanRay& q : h.shapeRay) {
    q.handle = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
    q.start = {p.x + r.uni(-0.5f, 0.5f), p.y + r.uni(-0.5f, 0.5f), p.z + r.uni(-0.5f, 0.5f)};
    const float len = r.chance(3) ? 0.0f : r.uni(0.5f, 2.0f);
    q.end = {q.start.x - n.x * len, q.start.y, q.start.z - n.z * len};
  }
  for (uint32_t& c : h.shapeCast) c = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  const float e = r.chance(70) ? 0.1f : 0.8f;
  h.crawlNormal = r.chance(85) ? Vec3{n.x + r.uni(-e, e), r.uni(-e, e), n.z + r.uni(-e, e)} : rdir(r);
  if (r.chance(2)) h.crawlNormal.x = NAN;
  h.crawlPoint = {p.x - n.x * r.uni(0.0f, 1.0f), p.y + r.uni(-1.0f, 2.0f), p.z - n.z * r.uni(0.0f, 1.0f)};
  h.shape = r.chance(15) ? 0u : uint32_t(r.next()) & (r.chance(10) ? 0xffffffu : 0xffffffffu);
  h.shapeRadius = r.chance(3) ? NAN : r.uni(0.05f, 0.6f);
  h.shapeOn = uint8_t(r.chance(70));
}

struct HunterRunner {
  std::unique_ptr<WallHunter> a = std::make_unique<WallHunter>(), b = std::make_unique<WallHunter>();
  TestWorld wa, wb;
  Stats st;

  // `orig` / `port` return a 32-bit result that is compared along with the component and the requests.
  template <class O, class F>
  void run(ts::Checker& k, const WallHunter& in, const TestWorld& w, uint32_t seed, O orig, F port,
           const char* what, uint64_t i) {
    *a = in, *b = in;
    const uint64_t actor = (uint64_t)g_fakes->actor;
    std::memcpy(a->_component + 0x10, &actor, 8), std::memcpy(b->_component + 0x10, &actor, 8);
    for (TestWorld* x : {&wa, &wb}) {
      *x = w;
      x->reset(seed);
      x->hits = x->multi = 0;
    }
    g_world = &wa;
    const uint32_t ra = orig(a.get());
    const uint32_t rb = port(*b, wb);
    k.eq_u32(rb, ra, what, i);
    const uint8_t* pa = reinterpret_cast<const uint8_t*>(a.get());
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(b.get());
    if (std::getenv("WALLPROBE_DEBUG") && std::memcmp(pa + 0x48, pb + 0x48, sizeof *a - 0x48)) {
      static int shown = 0;
      for (size_t o = 0x48; o < sizeof *a && shown < 20; o += 4)
        if (std::memcmp(pa + o, pb + o, 4)) {
          uint32_t x, y;
          std::memcpy(&x, pa + o, 4), std::memcpy(&y, pb + o, 4);
          std::printf("%s case %llu +0x%zx orig %08x port %08x\n", what, (unsigned long long)i, o, x, y);
          shown++;
        }
    }
    k.eq_bytes(span_of(pb + 0x48, sizeof *b - 0x48), span_of(pa + 0x48, sizeof *a - 0x48), what, i);
    compare_ops(k, wa.ops, wb.ops, what, i);
    st.cases++;
    for (const Op& o : wa.ops) (o.kind == 'r' ? st.rays : st.sweeps)++;
    st.hits += wa.hits, st.multi += wa.multi;
  }
};

int test_hunter() {
  ts::Checker k{"hunter"};
  Rng r(17);
  HunterRunner run;
  auto h = std::make_unique<WallHunter>();
  TestWorld w;
  uint64_t chosen = 0, swept = 0, sideFalse = 0;
  for (uint64_t i = 0; i < 40000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    TestWorld wf = w;
    if (r.chance(50)) {
      wf.coherent = true, wf.hitPct = 100, wf.flagPct = 100, wf.livePct = 100, wf.base = r.uni(0.1f, 0.4f);
      const Vec3& n = h->fan[0].ray[2].normal;
      wf.wallN = {n.x, 0.0f, n.z};
      for (const Fan& f : h->fan)
        for (const FanRay& q : f.ray) wf.geom[q.handle] = {q.start, q.end};
    }
    run.run(k, *h, wf, uint32_t(r.next()), [](WallHunter* q) { ((Fn)RVA(0xf63a60))(q); return 0u; },
            [](WallHunter& q, World& x) { collect_fans(q, x); return 0u; }, "collect fans 0xf63a60", i);
    run.run(k, *h, w, uint32_t(r.next()), [](WallHunter* q) { ((Fn)RVA(0xf639a0))(q); return 0u; },
            [](WallHunter& q, World& x) { collect_clear(q, x); return 0u; }, "collect clear 0xf639a0", i);
    run.run(k, *h, w, uint32_t(r.next()), [](WallHunter* q) { ((Fn)RVA(0xf63da0))(q); return 0u; },
            [](WallHunter& q, World& x) { collect_side(q, x); return 0u; }, "collect side 0xf63da0", i);
    const Vec3 q = r.chance(50) ? h->fan[r.next() % 7].point
                                : Vec3{w.pos.x + r.uni(-4, 4), w.pos.y + r.uni(-2, 2), w.pos.z + r.uni(-4, 4)};
    run.run(k, *h, w, 0, [&](WallHunter* x) {
      return uint32_t(((MSABI uint8_t (*)(void*, const Vec3*))RVA(0xf64790))(x, &q));
    }, [&](WallHunter& x, World&) {
      const bool ok = side_ok(x, q);
      sideFalse += !ok;
      return uint32_t(ok);
    }, "side check 0xf64790", i);

    TestWorld wq = w;
    wq.coherent = r.chance(50);
    wq.base = r.uni(0.2f, 4.0f);
    if (wq.coherent) wq.hitPct = r.chance(50) ? 100 : 90;
    const float a0 = r.uni(-3.2f, 3.2f);
    const Vec3 into = {-h->fan[0].normal.x, 0.0f, -h->fan[0].normal.z};
    const Vec3 dir = r.chance(60) ? into : r.chance(80) ? Vec3{std::cos(a0), 0.0f, std::sin(a0)} : rdir(r);
    const float s = r.chance(30) ? 0.0f : r.chance(50) ? r.uni(0.0f, 0.01f) : r.uni(0.0f, 20.0f);
    const Vec3 vd = r.chance(50) ? dir : rdir(r);
    const Vec3 vel = {vd.x * s, r.uni(-5.0f, 5.0f), vd.z * s};
    const float range = r.chance(10) ? -1.0f : r.chance(3) ? NAN : r.uni(0.5f, 4.0f);
    const bool force = r.chance(30);
    if (r.chance(20)) h->fan[r.next() % 7].dist = range;
    struct Out {
      Vec3 point, normal;
      uint32_t entity;
    };
    Out oa, ob;
    for (Out* o : {&oa, &ob}) std::memset(o, 0xcd, sizeof *o);
    run.run(k, *h, wq, uint32_t(r.next()), [&](WallHunter* x) {
      using Test = MSABI uint8_t (*)(void*, Vec3*, Vec3*, uint32_t*, const Vec3*, const Vec3*, float, uint8_t);
      return uint32_t(((Test)RVA(0xf60490))(x, &oa.point, &oa.normal, &oa.entity, &dir, &vel, range, force));
    }, [&](WallHunter& x, World& y) {
      AttachHit hit;
      std::memcpy(&hit.point, &ob.point, 12), std::memcpy(&hit.normal, &ob.normal, 12);
      hit.entity = ob.entity;
      const bool ok = attach_test(x, y, hit, dir, vel, range, force);
      ob = {hit.point, hit.normal, hit.entity};
      return uint32_t(ok);
    }, "attach test 0xf60490", i);
    k.eq_bytes(span_of(&ob, sizeof ob), span_of(&oa, sizeof oa), "attach test outputs", i);
    for (const Op& o : run.wa.ops) chosen += o.kind == 'i';
    swept += std::memcmp(&oa.normal, "\xcd\xcd\xcd\xcd", 4) != 0;
  }
  std::printf("hunter: %llu cases, %llu rays, %llu sweeps, %llu results with hits; attach test: %llu final sweeps, "
              "%llu hits; side check false %llu\n",
              (unsigned long long)run.st.cases, (unsigned long long)run.st.rays, (unsigned long long)run.st.sweeps,
              (unsigned long long)run.st.hits, (unsigned long long)chosen, (unsigned long long)swept,
              (unsigned long long)sideFalse);
  return k.report();
}

// Actor transform rows right, up, forward, position; the tilt reaches lying on a wall.
Mat4 random_frame(Rng& r, const Vec3& p) {
  const float yaw = r.uni(-3.2f, 3.2f);
  const float tilt = r.chance(60) ? 0.0f : r.chance(50) ? r.uni(-0.3f, 0.3f) : r.uni(-1.6f, 1.6f);
  const float sy = std::sin(yaw), cy = std::cos(yaw), st = std::sin(tilt), ct = std::cos(tilt);
  Mat4 m;
  m.r[0] = {cy, 0.0f, -sy, 0.0f};
  m.r[1] = {-sy * st, ct, -cy * st, 0.0f};
  m.r[2] = {sy * ct, st, cy * ct, 0.0f};
  m.r[3] = {p.x + r.uni(-0.5f, 0.5f), p.y + r.uni(-0.5f, 0.5f), p.z + r.uni(-0.5f, 0.5f), 1.0f};
  if (r.chance(3)) {
    m.r[1] = {1.0f, -0.0f, 0.0f, 0.0f};
    m.r[3] = {-0.0f, -0.0f, -0.0f, 1.0f};
  }
  if (r.chance(2)) m.r[1].y = NAN;
  if (r.chance(2)) m.r[1].z = NAN;
  if (r.chance(1)) m.r[1].x = NAN;
  if (r.chance(2)) m.r[2].x = NAN;
  return m;
}

Vec3 random_vel(Rng& r) {
  const int k = int(r.next() % 5);
  const float s = k == 0   ? 0.0f
                  : k == 1 ? r.uni(0.0f, 0.002f)
                  : k == 2 ? r.uni(0.0f, 3.0f)
                  : k == 3 ? r.uni(0.0f, 20.0f)
                           : 2.0f + r.uni(-2e-6f, 2e-6f);
  const float a = r.uni(-3.2f, 3.2f);
  Vec3 v = {std::cos(a) * s, r.uni(-6.0f, 6.0f), std::sin(a) * s};
  if (r.chance(5)) v.x = 0.0f;
  if (r.chance(5)) v.z = 0.0f;
  if (r.chance(1)) v.z = NAN;
  if (r.chance(1)) v.x = NAN;
  return v;
}

void random_inputs(Rng& r, WallHunter& h, const TestWorld& w) {
  HunterInput& in = g_in;
  in.actor = random_frame(r, w.pos);
  in.hasAnim = r.chance(70);
  in.anim = random_frame(r, w.pos);
  in.stick = rdir(r);
  const int k = int(r.next() % 5);
  in.stickMag = k == 0 ? 0.0f : k == 1 ? 0.00005f : k == 2 ? 0.0001f : k == 3 ? r.uni(0.0f, 1.0f) : NAN;
  in.vel = random_vel(r);
  in.vel1 = r.chance(30) ? in.vel : random_vel(r);
  in.platform = r.chance(50) ? 0u : uint32_t(r.next());
  in.moveMode = uint8_t(r.next() % 3);
  in.groundValid = uint8_t(r.chance(70));
  const int g = int(r.next() % 5);
  in.groundHeight = g == 0 ? 4.0f : g == 1 ? 15.0f : g == 2 ? NAN : r.uni(0.0f, 20.0f);
  in.groundFlags = uint32_t(r.next()) & (r.chance(50) ? 0x280u : 0xffffffffu);
  in.tracker104 = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
  in.tracker110 = {r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
  in.tracker76f = uint8_t(r.next());
  in.x24d0 = r.chance(50), in.x24d1 = r.chance(50);
  in.state4000 = r.chance(30), in.state10000 = r.chance(30), in.state4 = r.chance(25), in.state40000 = r.chance(25);
  in.fallReact = r.chance(40), in.ventTransitionWall = r.chance(15), in.zipToVent = r.chance(15);
  in.wallCrawlEnter = r.chance(20);
  g_shapeOwner = r.chance(85);
  in.hasShapeConfig = g_shapeOwner && r.chance(85);
  in.shapeConfig = r.chance(3) ? NAN : r.uni(0.05f, 0.6f);
  g_graph = r.chance(70);
  g_graphVar = r.chance(50) ? 0x248b72beu : uint32_t(r.next());
  g_pose.narrow = g_graph && g_graphVar == 0x248b72be;
  g_pose.hasCrawl = in.wallCrawlEnter;
  g_pose.crawl = random_frame(r, w.pos);

  h.frame = random_frame(r, w.pos);
  h.frameOverride = random_frame(r, w.pos);
  h.vel = random_vel(r);
  h.velDir = rdir(r);
  h.wanted = rdir(r);
  h.tracker104 = in.tracker104;
  h.wantedOverride = {};
  if (r.chance(30)) h.wantedOverride = rdir(r);
  if (r.chance(5)) h.wantedOverride = {-0.0f, 0.0f, -0.0f};
  if (r.chance(3)) h.wantedOverride = {NAN, 0.0f, 0.0f};
  h.useDir = uint8_t(r.chance(20));
  h.dirAngle = r.uni(-180.0f, 180.0f), h.dir2Angle = r.uni(-180.0f, 180.0f), h.dir2Scale = r.uni(0.0f, 3.0f);
  h.fan7Standing = uint8_t(r.chance(40));
  h.on = uint8_t(r.chance(95));
  h.sideOn = uint8_t(r.chance(70));
  h.fallReact = uint8_t(r.chance(50));
  h.state10000 = uint8_t(r.chance(30));
  h.fan7On = uint8_t(r.chance(60));
  h.fan7.range = r.chance(50) ? 0.0f : r.uni(0.0f, 15.0f);
  wire_hunter(h);
}

// Ledge path cylinders around the hunter frame: offsets from the path mostly across it (along the frame's up or
// sideways), within reach of the radius about half the time.
Vec3 near_pos(const WallHunter& h) {
  return {h.frame.r[3].x, h.state40000 ? h.frame.r[3].y + 2.0f : h.frame.r[3].y, h.frame.r[3].z};
}
Vec3 near_up(const WallHunter& h) {
  return h.state40000 ? Vec3{0.0f, -1.0f, 0.0f} : Vec3{h.frame.r[1].x, h.frame.r[1].y, h.frame.r[1].z};
}
Vec3 axpy(const Vec3& p, float a, const Vec3& x) { return {p.x + a * x.x, p.y + a * x.y, p.z + a * x.z}; }
Vec3 cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 world_dir(const TestWorld::Cylinder& c) {
  const Vec3& t = c.dir;
  const Vec3* R = c.rows.r;
  return {t.x * R[0].x + t.y * R[1].x + t.z * R[2].x, t.x * R[0].y + t.y * R[1].y + t.z * R[2].y,
          t.x * R[0].z + t.y * R[1].z + t.z * R[2].z};
}

TestWorld::Cylinder random_cylinder(Rng& r, const WallHunter& h) {
  const Vec3 up = near_up(h);
  TestWorld::Cylinder c{};
  c.resolves = r.chance(92), c.path = r.chance(92), c.path4 = r.chance(92), c.comp = r.chance(92);
  c.a = uint16_t(r.next()), c.b = uint32_t(r.next());
  c.radius = r.chance(3) ? NAN : r.uni(0.1f, 1.5f);
  const uint8_t fl[] = {0, 2, 0x40, 0x42, uint8_t(r.next())};
  c.flags = fl[r.next() % 5];
  const Mat4 m = random_frame(r, {});
  for (int j = 0; j < 3; j++) c.rows.r[j] = {m.r[j].x, m.r[j].y, m.r[j].z};
  if (r.chance(30)) c.rows = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  c.dir = r.chance(5) ? Vec3{} : rdir(r);
  if (r.chance(1)) (&c.dir.x)[r.next() % 3] = r.chance(50) ? INFINITY : -INFINITY;
  const Vec3 D = world_dir(c);
  const Vec3 x = r.chance(40) ? up : cross(D, rdir(r));
  const float a = r.chance(60) ? r.uni(-0.25f, 0.25f) : r.uni(-2.0f, 2.0f);
  const float b = (r.chance(50) ? 1.0f : -1.0f) * r.uni(0.0f, 2.0f * (c.radius == c.radius ? c.radius : 1.0f));
  const float e = r.chance(50) ? 0.0f : r.uni(-0.4f, 0.4f);
  Vec3 off = axpy(axpy(axpy({}, a, D), b, x), e, up);
  if (r.chance(3)) off = {};
  if (r.chance(1)) off.y = NAN;
  if (r.chance(1)) (&off.x)[r.next() % 3] = r.chance(50) ? INFINITY : -INFINITY;
  if (r.chance(1)) {
    c.dir = {}, c.flags = 0x40, c.radius = 3e30f;
    off = axpy({}, r.uni(1e29f, 2e30f), up);
  }
  c.point = axpy(near_pos(h), -1.0f, off);
  return c;
}

void random_cylinders(Rng& r, TestWorld& w, const WallHunter& h) {
  w.cylinders.clear();
  const size_t n = r.chance(15) ? 0 : 1 + r.next() % kCylinders;
  for (size_t i = 0; i < n; i++) w.cylinders.push_back(random_cylinder(r, h));
}

int test_frame() {
  ts::Checker k{"hunter frame"};
  Rng r(23);
  HunterRunner run;
  auto h = std::make_unique<WallHunter>();
  TestWorld w;
  uint64_t crawl = 0, fan7 = 0, side = 0, shapeCollects = 0, shapeHits = 0, shapeCasts = 0, shapeIssues = 0,
           creates = 0, nearFound = 0, frameNear = 0;
  using Collect = MSABI void (*)(void*, float);
  for (uint64_t i = 0; i < 40000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    random_inputs(r, *h, w);
    random_cylinders(r, w, *h);
    TestWorld wf = w;
    if (r.chance(50)) {
      wf.coherent = true, wf.hitPct = 100, wf.flagPct = 100, wf.livePct = 100, wf.base = r.uni(0.1f, 0.4f);
      const Vec3& n = h->fan7.ray[2].normal;
      wf.wallN = {n.x, 0.0f, n.z};
      for (const Fan* f : {&h->fan[0], &h->fan[3], &h->fan7})
        for (const FanRay& q : f->ray) wf.geom[q.handle] = {q.start, q.end};
      for (const FanRay& q : h->shapeRay) wf.geom[q.handle] = {q.start, q.end};
      wf.none.clear();
      for (uint32_t c : h->shapeCast)
        if (r.chance(60)) wf.none.push_back(c);
    }
    run.run(k, *h, wf, uint32_t(r.next()), [](WallHunter* q) { ((Collect)RVA(0xf64410))(q, 0.016f); return 0u; },
            [](WallHunter& q, World& x) { collect_frame(q, x, g_in); return 0u; }, "collect frame 0xf64410", i);
    shapeCollects += h->shapeIssued;
    frameNear += run.a->nearCylinder != 0;
    shapeHits += h->shapeIssued ? run.a->shapeHits : 0;
    using Issue = MSABI void (*)(void**, uint32_t, float);
    run.run(k, *h, w, uint32_t(r.next()), [](WallHunter* q) {
      q->_component[0x25] = 1;
      void* list[1] = {q};
      ((Issue)RVA(0xf5d3c0))(list, 1, 0.016f);
      return 0u;
    }, [](WallHunter& q, World& x) { issue_frame(q, x, g_pose); return 0u; }, "issue frame 0xf5d3c0", i);
    crawl += h->on && h->crawl;
    fan7 += h->on && h->fan7On;
    side += run.a->sidePending && !h->sidePending;
    for (const Op& o : run.wa.ops) shapeCasts += o.kind == 'x';

    const int sn = int(r.next() % 12);
    const float c = r.uni(-1.0f, 1.0f);
    const Vec3 special[] = {{1, 0, 0}, {0, 0, -1}, {0.6f, 0, 0.8f}, {c, c, c}, {c, 0.5f, c}, {0, 1, 0},
                            {0, -0.8f, 0.6f}, {0.5f, 0.75f, 0.5f}, {NAN, 0, 1}, {0, 0, 0}, {-0.0f, 0.2f, 0.0f}};
    if (sn < 11) h->crawlNormal = special[sn];
    if (r.chance(10)) h->crawlPoint.y = -0.0f, h->crawlNormal.y = -0.0f;
    run.run(k, *h, w, uint32_t(r.next()), [](WallHunter* q) { ((Fn)RVA(0xf61460))(q); return 0u; },
            [](WallHunter& q, World& x) { issue_shape(q, x); return 0u; }, "shape issue 0xf61460", i);
    for (const Op& o : run.wa.ops) shapeIssues += o.kind == 'x';

    for (int j = 0; j < 3; j++) {
      if (r.chance(20)) h->frame.r[3].y = -0.0f;
      random_cylinders(r, w, *h);
      run.run(k, *h, w, 0, [](WallHunter* q) { ((Fn)RVA(0xf5e050))(q); return q->nearCylinder; },
              [](WallHunter& q, World& x) { nearest_crawl_cylinder(q, x); return q.nearCylinder; },
              "nearest crawl cylinder 0xf5e050", i);
      nearFound += run.a->nearCylinder != 0;
    }
  }
  for (uint64_t i = 0; i < 4000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    random_inputs(r, *h, w);
    if (r.chance(50)) h->shape &= 0xffffff;
    run.run(k, *h, w, uint32_t(r.next()), [](WallHunter* q) { ((Collect)RVA(0xf64410))(q, 0.016f); return 0u; },
            [](WallHunter& q, World& x) { collect_frame(q, x, g_in); return 0u; }, "shape create 0xf64410", i);
    for (const Op& o : run.wa.ops) creates += o.kind == 'n';
  }
  std::printf("hunter frame: %llu cases, %llu rays, %llu sweeps, %llu results with hits; issues: %llu crawl, "
              "%llu fan 7, %llu side; %llu shape collects with %llu clear casts; %llu frame shape casts, %llu direct "
              "shape issue casts, %llu shape creates; near cylinder found in %llu frames, %llu direct\n",
              (unsigned long long)run.st.cases, (unsigned long long)run.st.rays, (unsigned long long)run.st.sweeps,
              (unsigned long long)run.st.hits, (unsigned long long)crawl, (unsigned long long)fan7,
              (unsigned long long)side, (unsigned long long)shapeCollects, (unsigned long long)shapeHits,
              (unsigned long long)shapeCasts, (unsigned long long)shapeIssues, (unsigned long long)creates,
              (unsigned long long)frameNear, (unsigned long long)nearFound);
  return k.report();
}

// 0xf5e050 at its thresholds: one parameter of the cylinders (radius; offset along the path, along up, up against
// a fixed sideways offset; a second cylinder's distance) is bisected with the exe's result to the adjacent floats
// where the selection changes, and both are compared.
int test_near_bounds() {
  ts::Checker k{"near cylinder bounds"};
  Rng r(37);
  HunterRunner run;
  auto h = std::make_unique<WallHunter>(), s = std::make_unique<WallHunter>();
  TestWorld w;
  uint64_t found[5] = {}, tried[5] = {};
  for (uint64_t i = 0; i < 25000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    random_inputs(r, *h, w);
    const int kind = int(i % 5);
    TestWorld::Cylinder c = random_cylinder(r, *h), c2{};
    c.resolves = c.path = c.path4 = c.comp = true;
    const Vec3 P = near_pos(*h), up = near_up(*h), side = cross(up, rdir(r));
    if (kind == 1 || kind == 2) c.radius = r.chance(50) ? 10.0f : c.radius;
    if (kind == 3 || kind == 4) c.dir = {}, c.radius = 1e3f, c.flags = r.chance(50) ? 0x40 : 0x42;
    const float sgn = c.flags & 2 ? -1.0f : 1.0f;
    float lo = 0.0f, hi = kind == 0 ? 4.0f : kind == 1 ? 1.0f : kind == 2 ? 1.5f : 3.0f;
    if (kind == 4) {
      const float d0 = r.uni(0.2f, 3.0f);
      c.point = axpy(P, -sgn * d0, axpy(up, r.uni(-0.5f, 0.5f), side));
      c2 = c, c2.b = c.b ^ 1;
      c2.point = axpy(P, -sgn, axpy(up, r.uni(-0.5f, 0.5f), cross(up, rdir(r))));
      lo = 0.3f * d0, hi = 3.0f * d0;
    }
    auto set = [&](float x) {
      w.cylinders.assign(1, c);
      TestWorld::Cylinder& a = w.cylinders[0];
      switch (kind) {
        case 0: a.radius = x; break;
        case 1: a.point = axpy(c.point, -x, world_dir(c)); break;
        case 2: a.point = axpy(c.point, -x, up); break;
        case 3: a.point = axpy(axpy(P, -sgn * x, up), -1.0f, side); break;
        case 4: {
          TestWorld::Cylinder b = c2;
          b.point = axpy(P, x, axpy(c2.point, -1.0f, P));
          w.cylinders.push_back(b);
          break;
        }
      }
    };
    auto orig = [&](float x) {
      set(x);
      *s = *h;
      g_world = &w;
      ((Fn)RVA(0xf5e050))(s.get());
      return s->nearCylinder;
    };
    tried[kind]++;
    const uint32_t flo = orig(lo);
    if (flo == orig(hi)) continue;
    uint32_t blo = std::bit_cast<uint32_t>(lo), bhi = std::bit_cast<uint32_t>(hi);
    while (bhi - blo > 1) {
      const uint32_t mid = blo + (bhi - blo) / 2;
      (orig(std::bit_cast<float>(mid)) == flo ? blo : bhi) = mid;
    }
    for (uint32_t b : {blo, bhi}) {
      set(std::bit_cast<float>(b));
      run.run(k, *h, w, 0, [](WallHunter* q) { ((Fn)RVA(0xf5e050))(q); return q->nearCylinder; },
              [](WallHunter& q, World& x) { nearest_crawl_cylinder(q, x); return q.nearCylinder; },
              "near cylinder bound 0xf5e050", i);
    }
    found[kind]++;
  }
  std::printf("near cylinder bounds: radius %llu/%llu, along the path %llu/%llu, along up %llu/%llu, facing "
              "%llu/%llu, nearer of two %llu/%llu\n",
              (unsigned long long)found[0], (unsigned long long)tried[0], (unsigned long long)found[1],
              (unsigned long long)tried[1], (unsigned long long)found[2], (unsigned long long)tried[2],
              (unsigned long long)found[3], (unsigned long long)tried[3], (unsigned long long)found[4],
              (unsigned long long)tried[4]);
  return k.report();
}

// Constructor 0xf5d640 and activation vf0 0xf5d140 on random bytes; compared past the component header (the
// activation also writes the cache pointer +0x48, which the port leaves to the host).
int test_lifecycle() {
  ts::Checker k{"hunter init"};
  Rng r(31);
  auto a = std::make_unique<WallHunter>(), b = std::make_unique<WallHunter>();
  auto fill = [&] {
    uint8_t* p = reinterpret_cast<uint8_t*>(a.get());
    for (size_t o = 0; o < sizeof *a; o++) p[o] = uint8_t(r.next());
    const uint64_t actor = (uint64_t)g_fakes->actor;
    std::memcpy(a->_component + 0x10, &actor, 8);
    *b = *a;
  };
  for (uint64_t i = 0; i < 2000; i++) {
    fill();
    ((Fn)RVA(0xf5d640))(a.get());
    init_hunter(*b);
    k.eq_bytes(span_of(b->_component + 0x48, sizeof *b - 0x48), span_of(a->_component + 0x48, sizeof *a - 0x48),
               "constructor 0xf5d640", i);
    fill();
    ((Fn)RVA(0xf5d140))(a.get());
    activate_hunter(*b);
    k.eq_bytes(span_of(b->_component + 0x50, sizeof *b - 0x50), span_of(a->_component + 0x50, sizeof *a - 0x50),
               "activation 0xf5d140", i);
  }
  for (uint64_t i = 0; i < 2000; i++) {
    fill();
    a->useDir = b->useDir = uint8_t(r.chance(50));
    using Get = MSABI uint8_t (*)(void*, Vec3*);
    for (int which = 0; which < 2; which++) {
      Vec3 oa, ob;
      std::memset(&oa, 0xcd, 12), std::memset(&ob, 0xcd, 12);
      const uint32_t ra = ((Get)RVA(which ? 0xf5f170 : 0xf5f140))(a.get(), &oa);
      const uint32_t rb = which ? hunter_dir2(*b, ob) : hunter_dir(*b, ob);
      k.eq_u32(rb, ra, which ? "dir2 0xf5f170" : "dir 0xf5f140", i);
      k.eq_bytes(span_of(&ob, 12), span_of(&oa, 12), which ? "dir2 0xf5f170 out" : "dir 0xf5f140 out", i);
    }
    for (Fan& f : a->fan) {
      if (r.chance(70)) f.dir = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
      if (r.chance(20)) f.minDist = 1e30f;
    }
    *b = *a;
    const Vec3 dir = r.chance(90) ? Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)} : Vec3{0.0f, 0.0f, 0.0f};
    using Clear = MSABI float (*)(void*, const Vec3*);
    k.eq_f32(hunter_clearance(*b, dir), ((Clear)RVA(0xf5f1a0))(a.get(), &dir), "clearance 0xf5f1a0", i);
  }
  std::printf("hunter init: 2000 constructor, 2000 activation, 2000 getter and 2000 clearance cases\n");
  return k.report();
}

int test_crawl() {
  ts::Checker k{"crawl attach"};
  Rng r(29);
  HunterRunner run;
  auto h = std::make_unique<WallHunter>();
  TestWorld w;
  uint64_t attached = 0, valid = 0, sweeps = 0;
  for (uint64_t i = 0; i < 40000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    TestWorld wq = w;
    if (r.chance(60)) wq.coherent = true, wq.hitPct = r.chance(50) ? 100 : 90, wq.flagPct = r.chance(50) ? 95 : 70;
    const Vec3 origin = {w.pos.x + r.uni(-1, 1), w.pos.y + r.uni(-1, 2), w.pos.z + r.uni(-1, 1)};
    const Vec3 dir = r.chance(3) ? Vec3{NAN, 0.0f, 1.0f} : rdir(r);
    const float range = r.chance(5) ? -1.0f : r.chance(5) ? 0.0f : r.chance(2) ? NAN : r.uni(0.1f, 3.0f);
    struct Out {
      Vec3 point;
      uint32_t entity;
    };
    Out oa, ob;
    for (Out* o : {&oa, &ob}) std::memset(o, 0xcd, sizeof *o);
    run.run(k, *h, wq, uint32_t(r.next()), [&](WallHunter* x) {
      using Test = MSABI uint8_t (*)(void*, Vec3*, uint32_t*, const Vec3*, const Vec3*, float);
      return uint32_t(((Test)RVA(0xf60c40))(x, &oa.point, &oa.entity, &origin, &dir, range));
    }, [&](WallHunter& x, World& y) {
      return uint32_t(crawl_attach_test(x, y, ob.point, ob.entity, origin, dir, range));
    }, "crawl attach test 0xf60c40", i);
    k.eq_bytes(span_of(&ob, sizeof ob), span_of(&oa, sizeof oa), "crawl attach test outputs", i);
    attached += std::memcmp(&oa.entity, "\xcd\xcd\xcd\xcd", 4) != 0;

    const Vec3 pos = {w.pos.x + r.uni(-1, 1), w.pos.y + r.uni(-1, 2), w.pos.z + r.uni(-1, 1)};
    Vec3 off = r.chance(10) ? Vec3{} : Vec3{r.uni(-1, 1), r.uni(-0.5f, 0.5f), r.uni(-1, 1)};
    if (r.chance(2)) off.y = NAN;
    if (r.chance(3)) off = {-0.0f, -0.0f, -0.0f};
    TestWorld wv = w;
    if (r.chance(70)) wv.coherent = true, wv.hitPct = 100, wv.flagPct = r.chance(50) ? 97 : 80;
    run.run(k, *h, wv, uint32_t(r.next()), [&](WallHunter* x) {
      using Test = MSABI uint8_t (*)(void*, const Vec3*, const Vec3*);
      return uint32_t(((Test)RVA(0xf64b70))(x, &pos, &off));
    }, [&](WallHunter& x, World& y) {
      const bool ok = validate_crawl_point(x, y, pos, off);
      valid += ok;
      return uint32_t(ok);
    }, "validate crawl point 0xf64b70", i);
    sweeps += run.wa.ops.size();
  }
  std::printf("crawl attach: %llu cases, %llu attached, %llu valid points, %llu validate sweeps\n",
              (unsigned long long)run.st.cases, (unsigned long long)attached, (unsigned long long)valid,
              (unsigned long long)sweeps);
  return k.report();
}

// 0xf5fd80 called directly (the per-frame update passes needShape 0, range 2).
int test_surface() {
  ts::Checker k{"crawl surface"};
  Rng r(31);
  HunterRunner run;
  auto h = std::make_unique<WallHunter>();
  TestWorld w;
  uint64_t found = 0, attempts = 0, fan7 = 0;
  for (uint64_t i = 0; i < 40000; i++) {
    random_world(r, w);
    random_hunter(r, *h, w);
    random_inputs(r, *h, w);
    for (Fan& f : h->fan) f.okB = uint8_t(r.chance(60));
    h->fan7Pending = uint8_t(r.chance(60));
    TestWorld wq = w;
    if (r.chance(70)) {
      wq.coherent = true, wq.hitPct = r.chance(50) ? 100 : 90, wq.flagPct = r.chance(50) ? 100 : 70;
      wq.livePct = r.chance(50) ? 100 : 90, wq.base = r.uni(0.1f, 3.0f), wq.normalPct = r.chance(70) ? 100 : 80;
      const Vec3& n = h->fan7.ray[2].normal;
      wq.wallN = {n.x, 0.0f, n.z};
      for (const FanRay& q : h->fan7.ray) wq.geom[q.handle] = {q.start, q.end};
      for (const FanRay& q : h->shapeRay) wq.geom[q.handle] = {q.start, q.end};
      wq.none.clear();
      for (uint32_t c : h->shapeCast)
        if (r.chance(60)) wq.none.push_back(c);
    }
    const bool needShape = r.chance(30);
    const float range = r.chance(3) ? NAN : r.chance(50) ? 2.0f : r.uni(0.1f, 4.0f);
    AttachHit oa, ob;
    std::memset(&oa, 0xcd, sizeof oa), std::memset(&ob, 0xcd, sizeof ob);
    run.run(k, *h, wq, uint32_t(r.next()), [&](WallHunter* x) {
      using Test = MSABI uint8_t (*)(void*, Vec3*, Vec3*, uint32_t*, uint8_t, float);
      return uint32_t(((Test)RVA(0xf5fd80))(x, &oa.point, &oa.normal, &oa.entity, needShape, range));
    }, [&](WallHunter& x, World& y) {
      const Vec3 up = {g_in.actor.r[1].x, g_in.actor.r[1].y, g_in.actor.r[1].z};
      const bool ok = crawl_surface_test(x, y, ob, up, g_in.moveMode, needShape, range);
      found += ok;
      return uint32_t(ok);
    }, "crawl surface test 0xf5fd80", i);
    k.eq_bytes(span_of(&ob, sizeof ob), span_of(&oa, sizeof oa), "crawl surface test outputs", i);
    for (const Op& o : run.wa.ops) attempts += o.kind == 'i';
    fan7 += run.a->fan7Done && run.a->fan7.okB;
  }
  std::printf("crawl surface: %llu cases, %llu found, %llu crawl attach sweeps, %llu with fan 7 usable\n",
              (unsigned long long)run.st.cases, (unsigned long long)found, (unsigned long long)attempts,
              (unsigned long long)fan7);
  return k.report();
}

}  // namespace

int main(int, char**) {
  load_images();
  patch_sites();
  thread_setup();
  Fakes fakes;
  g_fakes = &fakes;
  int rc = 0;
  if (!std::getenv("WALLPROBE_HUNTER_ONLY")) {
    Runner run;
    rc |= test_random(run);
  }
  rc |= test_hunter();
  rc |= test_frame();
  rc |= test_near_bounds();
  rc |= test_crawl();
  rc |= test_surface();
  rc |= test_lifecycle();
  return rc;
}
