// Oracle test of the WallCornerHunter port (port/wallcorner, docs/re/abilities/wall-corner.md): runs the original
// hunter functions from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the
// port on the same component bytes and compares the whole component and every engine request. Calls that leave
// the hunter code (tests/wallcorner/sites.inc) go to test stubs: collision requests and results to one
// deterministic world whose hit lists use the engine's layout (the engine's hit accessors run natively on them),
// the ray batch group to a test group, actor, mover and macro state to test values. Pure math helpers run
// natively; any other target aborts with its address. A frame test chains the four phases and the batch callbacks
// the way the engine runs them; the other tests start each function from random states. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallcorner.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallcorner;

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

Vec3 vadd(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 mul(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unit(Vec3 v) {
  const float l = std::sqrt(dot(v, v));
  return l > 0 ? mul(v, 1.0f / l) : Vec3{0.0f, 1.0f, 0.0f};
}
Vec3 rdir(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f), b = r.uni(-1.5f, 1.5f);
  return {std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
}
Vec3 noisy(Rng& r, Vec3 v, float k) { return unit({v.x + r.uni(-k, k), v.y + r.uni(-k, k), v.z + r.uni(-k, k)}); }
constexpr Vec3 kUp = {0.0f, 1.0f, 0.0f};

// ---- World shared by the original (through the stubs) and the port ------------------------------------

struct Op {
  char kind;  // 'r' ray, 's' sweep, 'c' capsule, 'B' batch ray, 'p' peek, 't' take, 'R' release, 'n' no-crawl,
              // 'S' / 'U' phase schedule / unschedule, 'P' handle made for a random state
  uint32_t handle;
  uint8_t preset, arg, flags14;
  uint16_t mask, maxHits;
  uint32_t exclude;
  uint64_t user;
  float v[10];  // from, to, radius, capsule move
};

constexpr uint16_t kPresetMask[16] = {0x11, 0x22, 0x33, 0x0013, 0x44, 0x55, 0x66, 0x77,
                                      0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xffff};

// Per-frame values the engine stubs and the port world return.
struct Inputs {
  bool macro, actorNull, actorQuery, mover;
  uint16_t findPath;  // actor +0x88: FindComponent through 0x29bd860 when > 0, 0x29bea20 otherwise
  uint32_t frame;
  Mat4 m;
  float radius, height;
  int surfacePct, noCrawlPct;
};

struct TestWorld final : World {
  struct Geo {
    Vec3 from, to;
    uint16_t maxHits;
    char kind;
  };
  struct Snap {
    uint32_t next;
    std::unordered_map<uint32_t, Geo> geom;
    std::unordered_map<uint32_t, HitList*> memo;
  };
  uint32_t seed = 0, next = 0;
  int hitPct = 75, sweepPct = 75;
  Vec3 heroPos{}, heroUp{};
  Inputs in{};
  std::vector<Op> ops;
  std::unordered_map<uint32_t, Geo> geom;
  std::unordered_map<uint32_t, HitList*> memo;
  std::deque<std::vector<Hit>> store;
  std::deque<HitList> lists;

  void reset(uint32_t s) {
    seed = s, next = 0;
    ops.clear(), geom.clear(), memo.clear(), store.clear(), lists.clear();
  }
  Snap snap() const { return {next, geom, memo}; }
  void restore(const Snap& s) {
    next = s.next, geom = s.geom, memo = s.memo;
    ops.clear();
  }
  static bool is_live(uint32_t h) { return (h & 0xffff) != kNoProbe && (h >> 16) != 0; }

  uint32_t add(char kind, const Vec3& from, const Vec3& to, float radius, uint8_t preset, uint16_t mask,
               uint16_t maxHits, uint8_t flags14, uint8_t arg, uint32_t exclude, const Vec3& move = {},
               uint64_t user = 0) {
    const uint32_t h = ((seed + next++) & 0xfff) | 0x10000;
    geom[h] = {from, to, maxHits, kind};
    ops.push_back({kind, h, preset, arg, flags14, mask, maxHits, exclude, user,
                   {from.x, from.y, from.z, to.x, to.y, to.z, radius, move.x, move.y, move.z}});
    return h;
  }
  void log(char kind, uint32_t handle, const float* v = nullptr, int n = 0) {
    Op o{kind, handle, 0, 0, 0, 0, 0, 0, 0, {}};
    for (int i = 0; i < n; i++) o.v[i] = v[i];
    ops.push_back(o);
  }

  Hit make_hit(Rng& r, const Geo& g) {
    Hit x;
    std::memset(&x, 0, sizeof x);
    const Vec3 d = sub(g.to, g.from);
    float t = r.uni(0.0f, 1.0f);
    if (r.chance(1)) t = NAN;
    x.t = t;
    x.pos = r.chance(10) ? vadd(heroPos, mul(rdir(r), r.uni(0.0f, 3.0f))) : vadd(g.from, mul(d, t));
    switch (r.next() % 6) {
      case 0: x.normal = noisy(r, mul(unit(d), -1.0f), 0.05f); break;
      case 1: x.normal = noisy(r, kUp, 0.05f); break;
      case 2: x.normal = noisy(r, heroUp, 0.05f); break;
      case 3: x.normal = noisy(r, mul(heroUp, -1.0f), 0.3f); break;
      default: x.normal = rdir(r);
    }
    if (r.chance(3)) x.normal = kUp;
    if (r.chance(2)) x.normal = heroUp;
    if (r.chance(1)) x.normal = {};
    if (r.chance(1)) x.normal.y = NAN;
    x.flags = uint32_t(r.next()) & 0x3ff;
    x.entity = uint32_t(r.next());
    return x;
  }
  HitList* lookup(uint32_t h) {
    if (const auto it = memo.find(h); it != memo.end()) return it->second;
    Rng r(Rng(uint64_t(seed) << 32 | h).next());
    HitList* out = nullptr;
    const auto g = geom.find(h);
    const bool swept = g != geom.end() && (g->second.kind == 's' || g->second.kind == 'c');
    if (is_live(h) && r.chance(swept ? sweepPct : hitPct)) {
      const Geo geo = g != geom.end() ? g->second
                                      : Geo{vadd(heroPos, mul(rdir(r), 2.0f)), vadd(heroPos, mul(rdir(r), 2.0f)), uint16_t(8), 'P'};
      const int maxN = geo.maxHits ? geo.maxHits : 1;
      const int n = r.chance(50) ? 1 : 1 + int(r.next() % maxN);
      std::vector<Hit>& v = store.emplace_back();
      for (int i = 0; i < n; i++) v.push_back(make_hit(r, geo));
      out = &lists.emplace_back(HitList{v.data(), 0, uint16_t(n)});
    }
    memo[h] = out;
    return out;
  }
  static uint32_t entity_id(uint32_t handle) { return handle % 7 == 0 ? 0 : handle * 0x9e3779b1u; }
  static uint16_t mask_of(const Filter& f) {
    const uint16_t m = kPresetMask[f.preset];
    return uint16_t((m == 0xffff ? 0 : m) | f.addMask);
  }
  bool surface(int row, int col, Vec3* n) {
    if (row < 0 || row > 2 || col < 0 || col > 7) std::abort();
    Rng r(uint64_t(seed) << 8 | uint64_t(row * 8 + col));
    if (!r.chance(in.surfacePct)) return false;
    *n = r.chance(60) ? noisy(r, heroUp, 0.2f) : rdir(r);
    return true;
  }
  bool no_crawl(const Vec3& p, const Vec3& n) {
    uint32_t b[6];
    std::memcpy(b, &p, 12), std::memcpy(b + 3, &n, 12);
    uint64_t hsh = seed;
    for (uint32_t x : b) hsh = (hsh ^ x) * 0x100000001b3ull;
    const float v[6] = {p.x, p.y, p.z, n.x, n.y, n.z};
    log('n', 0, v, 6);
    return Rng(hsh).chance(in.noCrawlPct);
  }

  bool macroOn() override { return in.macro; }
  void schedule(bool on) override {
    for (uint32_t phase : {2u, 4u, 8u}) log(on ? 'S' : 'U', phase);
  }
  uint32_t frame() override { return in.frame; }
  Mat4 actorMatrix() override { return in.actorNull ? *(const Mat4*)RVA(0xa019980) : in.m; }
  float moverRadius() override { return in.radius; }
  float moverHeight() override { return in.height; }
  bool actorQuery() override { return in.actorQuery; }
  bool hasMover() override { return in.mover; }
  bool moverSurface(int row, int col, Vec3* n) override { return surface(row, col, n); }
  uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f) override {
    return add('r', from, to, 0.0f, f.preset, mask_of(f), f.maxHits, 4, 0, 0xffffffffu);
  }
  uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const Filter& f) override {
    return add('s', from, to, radius, f.preset, mask_of(f), f.maxHits, 4, 0, 0xffffffffu);
  }
  uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move, const Filter& f) override {
    return add('c', a, b, radius, f.preset, mask_of(f), f.maxHits, 4, 0, 0xffffffffu, move);
  }
  void rayBatch(const Vec3* from, const Vec3* to, uint64_t user, uint32_t* out, const Filter& f) override {
    for (int j = 0; j < 16; j++)
      out[j] = add('B', from[j], to[j], 0.0f, f.preset, mask_of(f), f.maxHits, 4, 0, 0xffffffffu, {}, user);
  }
  HitList* take(uint32_t& h) override {
    log('t', h);
    HitList* r = lookup(h);
    h = kNoProbe;
    return r;
  }
  HitList* peek(uint32_t h) override {
    log('p', h);
    return lookup(h);
  }
  void release(uint32_t& h) override {
    log('R', h);
    h = kNoProbe;
  }
  uint32_t entity(HitList* r, int i) override {
    const uint32_t h = r->hits[i].entity;
    return h >> 24 ? entity_id(h & 0xffffff) : 0;
  }
  bool noCrawl(const Vec3& p, const Vec3& n) override { return no_crawl(p, n); }
};

TestWorld* g_world;

// The batch's ray group as 0x2bf3400 / 0x2bf3e90 see it.
struct TestGroup final : RayGroup {
  Vec3 from[16], to[16];
  void get(int j, Vec3* f, Vec3* t) override {
    if (j < 0 || j > 15) std::abort();
    *f = from[j], *t = to[j];
  }
  void set(int j, const Vec3& f, const Vec3& t) override {
    if (j < 0 || j > 15) std::abort();
    from[j] = f, to[j] = t;
  }
};

// ---- Stubs for the original ---------------------------------------------------------------------------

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
Vec3 v3(const float* p) { return {p[0], p[1], p[2]}; }

// Collision params (0x18 bytes) as the stubbed 0x2bcdee0 leaves them: +0 exclusion list, +4 hit limit, +6 preset
// mask, +0xc preset, +0x14 flags.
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
MSABI void s_exclude(uint8_t* params, const uint8_t* collider) {
  if (collider) std::memcpy(params, collider - 0x3bc, 4);
}
MSABI uint32_t* s_ray(void*, uint32_t* out, const uint8_t* p, const float* from, const float* to, uint8_t arg,
                      uint8_t type) {
  if (type != 1) std::abort();
  *out = g_world->add('r', v3(from), v3(to), 0.0f, p[0xc], u16_at(p + 6), u16_at(p + 4), p[0x14], arg, u32_at(p));
  return out;
}
MSABI uint32_t* s_sweep(void*, uint32_t* out, const uint8_t* p, const float* from, const float* to, float radius,
                        uint8_t type) {
  if (type != 1) std::abort();
  *out = g_world->add('s', v3(from), v3(to), radius, p[0xc], u16_at(p + 6), u16_at(p + 4), p[0x14], 0, u32_at(p));
  return out;
}
MSABI uint32_t* s_capsule(void*, uint32_t* out, const uint8_t* p, const float* a, const float* b, float radius,
                          const float* move, uint8_t type) {
  if (type != 1) std::abort();
  *out = g_world->add('c', v3(a), v3(b), radius, p[0xc], u16_at(p + 6), u16_at(p + 4), p[0x14], 0, u32_at(p),
                      v3(move));
  return out;
}
MSABI void* s_batch(void*, const uint8_t* p, const float* from, const float* to, uint8_t b0, uint32_t* out, int n,
                    uint64_t cb, uint64_t user, uint8_t b1) {
  if (b0 != 0 || n != 16 || cb != RVA(0xf57fe0) || b1 != 1) std::abort();
  for (int j = 0; j < 16; j++)
    out[j] = g_world->add('B', v3(from + 3 * j), v3(to + 3 * j), 0.0f, p[0xc], u16_at(p + 6), u16_at(p + 4),
                          p[0x14], 0, u32_at(p), {}, user);
  return nullptr;
}
MSABI void* s_take(uint32_t* h) { return g_world->take(*h); }
MSABI void* s_peek(const uint32_t* h) { return g_world->peek(*h); }
MSABI void s_release(void*, uint32_t* h) { g_world->release(*h); }
MSABI uint32_t* s_entity(HitList* r, uint32_t* out, int i) {
  *out = g_world->entity(r, i);
  return out;
}
MSABI uint8_t s_no_crawl(const Vec3* p, const Vec3* n) { return g_world->no_crawl(*p, *n); }
MSABI uint8_t s_macro(void*, uint32_t mask) {
  if (mask != 0x4000) std::abort();
  return g_world->in.macro;
}
MSABI void s_schedule(void*, uint32_t phase) { g_world->log('S', phase); }
MSABI void s_unschedule(void*, uint32_t phase) { g_world->log('U', phase); }
alignas(16) uint8_t g_mover[0x100];
MSABI void* s_find_a(void*, uint64_t cls) {
  if (cls != RVA(0xb6a8850) || !g_world->in.findPath) std::abort();
  return g_world->in.mover ? g_mover : nullptr;
}
MSABI void* s_find_b(void*, uint64_t cls) {
  if (cls != RVA(0xb6a8850) || g_world->in.findPath) std::abort();
  return g_world->in.mover ? g_mover : nullptr;
}
MSABI uint8_t s_actor_query(void*) { return g_world->in.actorQuery; }
MSABI uint8_t* s_surface(void* mover, uint8_t* out, int row, int col) {
  if (mover != g_mover) std::abort();
  Vec3 n;
  out[0x24] = g_world->surface(row, col, &n);
  if (out[0x24]) std::memcpy(out + 0xc, &n, 12);
  return out;
}
uint32_t g_cbId;
void* g_cbHunter;
MSABI void* s_resolve(const uint32_t* id) {
  if (*id != g_cbId) std::abort();
  return g_cbHunter;
}
MSABI void s_group_get(TestGroup* g, int j, float* from, float* to) {
  Vec3 f, t;
  g->get(j, &f, &t);
  const float a[4] = {f.x, f.y, f.z, 0.0f}, b[4] = {t.x, t.y, t.z, 0.0f};
  std::memcpy(from, a, 16), std::memcpy(to, b, 16);
}
MSABI void s_group_set(TestGroup* g, int j, const float* from, const float* to) { g->set(j, v3(from), v3(to)); }

MSABI void s_unknown() {
  uint64_t r11;
  asm volatile("mov %%r11, %0" : "=r"(r11));
  std::fprintf(stderr, "unstubbed call to %llx\n", (unsigned long long)r11);
  std::abort();
}

// ---- Call patching ------------------------------------------------------------------------------------

struct Site {
  uint64_t site, target;
  int jmp, size;
};
const Site kSites[] = {
#include "sites.inc"
};

void patch_sites() {
  const std::map<uint64_t, void*> stubs = {
      {0x2c006d0, (void*)&s_ray},         {0x2c00900, (void*)&s_sweep},      {0x2c007d0, (void*)&s_capsule},
      {0x2c00740, (void*)&s_batch},       {0x2beea10, (void*)&s_take},       {0x2beea90, (void*)&s_peek},
      {0x2bff6f0, (void*)&s_release},     {0x2bf17e0, (void*)&s_entity},     {0x146ad80, (void*)&s_no_crawl},
      {0x2bcdee0, (void*)&s_params_init}, {0x2be4170, (void*)&stub_zero},    {0x2bd6cd0, (void*)&s_exclude},
      {0x2bd6bc0, (void*)&stub_void},     {0x2bd6b90, (void*)&stub_void},    {0x29ba9f0, (void*)&s_schedule},
      {0x29ba130, (void*)&s_unschedule},  {0x29bd860, (void*)&s_find_a},     {0x29bea20, (void*)&s_find_b},
      {0x14541f0, (void*)&s_actor_query}, {0x152db40, (void*)&s_surface},    {0x29bd7b0, (void*)&s_resolve},
      {0x2bf3400, (void*)&s_group_get},   {0x2bf3e90, (void*)&s_group_set},
  };
  const uint64_t native[] = {0x2bf1a40, 0x2bf1960, 0x2bf18b0, 0x2bf1880, 0x2bce250, 0x506fc05,
                             0x506fca7 /* tanf */, 0x38a3d0 /* Normalize */, 0x3129160 /* RotateAxisAngle */,
                             0x311d2f0 /* BasisFromDirection */, 0x311e700 /* BasisFromDirY */,
                             0x31272c0 /* AngleBetween */, 0x3126590 /* Acos */, 0x144eba0 /* Across */,
                             0x2bf95a0, 0x2bf9530};
  const size_t pageBytes = 0x4000;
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
    // mov r11, rva ; mov rax, target ; jmp rax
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

// ---- Engine objects the original reads ------------------------------------------------------------------

struct Fakes {
  alignas(16) uint8_t cache[0x100]{};
  alignas(16) uint8_t actor[0x100]{};
  alignas(16) uint8_t moverStd[0x80]{};
  alignas(16) uint8_t macro[0x10]{};
  alignas(16) Mat4 matrix{};
  void* vtable[16]{};
  Fakes() {
    vtable[0x60 / 8] = (void*)&s_macro;
    void* v = vtable;
    std::memcpy(macro, &v, 8);
    uint8_t* p = macro;
    std::memcpy(cache + 0xa8, &p, 8);
    p = moverStd;
    std::memcpy(cache + 0xf8, &p, 8);
  }
  // Writes the inputs where the original reads them.
  void apply(const Inputs& in) {
    matrix = in.m;
    const Mat4* m = in.actorNull ? nullptr : &matrix;
    std::memcpy(actor, &m, 8);
    std::memcpy(actor + 0x88, &in.findPath, 2);
    std::memcpy(moverStd + 0x70, &in.radius, 4);
    std::memcpy(moverStd + 0x74, &in.height, 4);
    *(uint32_t*)RVA(0xc10e6f4) = in.frame;
  }
  void attach(Hunter& h) {
    uint8_t* a = actor;
    std::memcpy(h.component + 0x10, &a, 8);
    h.cache = (uint64_t)cache;
  }
};
Fakes* g_fakes;

// ---- Random states ------------------------------------------------------------------------------------

uint32_t rhandle(Rng& r, TestWorld& w, const Vec3& from, const Vec3& to, uint16_t maxHits) {
  switch (r.next() % 12) {
    case 0: return kNoProbe;
    case 1: return uint32_t(r.next());
    case 2: return 0;
    case 3: return 0x5ffff;
    default: return w.add('P', from, to, 0.0f, 3, 0, maxHits, 4, 0, 0);
  }
}

float rf(Rng& r, float a, float b) { return r.chance(1) ? NAN : r.uni(a, b); }

void random_record(Rng& r, TestWorld& w, const Hunter& h, Record& x) {
  const Vec3 p = h.pos;
  x.up = r.chance(20) ? h.up : r.chance(70) ? noisy(r, h.up, 0.1f) : rdir(r);
  x.dir = r.chance(80) ? unit(cross(x.up, rdir(r))) : rdir(r);
  const float rad = std::isnan(h.radius) ? 0.3f : h.radius;
  const Vec3 a0 = vadd(p, mul(x.up, rad));
  x.first[0] = rhandle(r, w, a0, vadd(a0, mul(x.dir, 3.0f)), 1);
  for (int i = 1; i < 3; i++) {
    const Vec3 c = sub(p, mul(x.up, i == 1 ? 0.05f : rad));
    x.first[i] = rhandle(r, w, vadd(c, mul(x.dir, 3.0f)), c, 8);
  }
  for (int j = 0; j < 8; j++) {
    const Vec3 q = vadd(p, vadd(mul(x.dir, r.uni(0.0f, 3.0f)), mul(x.up, r.uni(-0.5f, 0.5f))));
    x.follow1[j] = rhandle(r, w, vadd(q, mul(x.up, 0.6f)), sub(q, mul(x.up, 0.3f)), 1);
    x.follow2[j] = rhandle(r, w, vadd(q, mul(x.up, 0.6f)), q, 1);
  }
  x.point = vadd(p, mul(x.dir, r.uni(0.0f, 3.0f)));
  x.normal = r.chance(40) ? noisy(r, kUp, 0.1f) : r.chance(30) ? noisy(r, mul(x.dir, -1.0f), 0.1f) : rdir(r);
  if (r.chance(5)) x.normal = kUp;
  x.normal2 = r.chance(70) ? x.normal : noisy(r, x.normal, 0.2f);
  x.fwd = unit(cross(x.normal, rdir(r)));
  x.fwd2 = r.chance(70) ? x.fwd : rdir(r);
  x.ahead = vadd(x.point, mul(x.fwd, 0.75f));
  x.walkNormal = r.chance(70) ? x.normal : rdir(r);
  x.walkPoint = r.chance(70) ? x.ahead : vadd(x.ahead, mul(rdir(r), 0.5f));
  x.hit0 = vadd(p, mul(rdir(r), 2.0f));
  for (int k = 0; k < 3; k++) {
    x.last[k] = vadd(x.ahead, mul(rdir(r), 0.5f));
    x.refNormal[k] = r.chance(60) ? x.normal2 : noisy(r, x.normal2, 0.3f);
    x.refPoint[k] = r.chance(60) ? x.ahead : vadd(x.ahead, mul(rdir(r), 0.3f));
    x.clearance[k] = r.chance(20) ? 0.01f : rf(r, 0.0f, 2.0f);
    for (int j = 0; j < 16; j++) {
      const Vec3 q = vadd(x.ahead, mul(x.fwd, 0.1f * float(j)));
      x.batch[k][j] = rhandle(r, w, q, sub(q, mul(x.normal2, 4.0f)), 1);
    }
  }
  for (int i = 0; i < 2; i++) x.clear[i] = rhandle(r, w, vadd(p, h.up), x.ahead, 1);
  x.stand = rhandle(r, w, vadd(x.point, kUp), vadd(x.point, mul(kUp, 1.5f)), 1);
  x.entity = uint32_t(r.next());
  x.dist = rf(r, 0.0f, 3.0f);
  x.angle = rf(r, 0.0f, 3.1f);
  x.flags = uint32_t(r.next()) & 0x3ff;
  x.roomToStand = r.chance(50);
  x.sameSide = r.chance(50);
  x.firstHit = r.chance(50);
  x.valid = r.chance(75);
}

Mat4 random_matrix(Rng& r) {
  const Vec3 up = r.chance(50) ? noisy(r, kUp, 0.1f) : rdir(r);
  const Vec3 fwd = unit(cross(rdir(r), up));
  const Vec3 side = cross(up, fwd);
  Mat4 m{};
  m.r[0] = {side.x, side.y, side.z, 0.0f};
  m.r[1] = {up.x, up.y, up.z, 0.0f};
  m.r[2] = {fwd.x, fwd.y, fwd.z, 0.0f};
  m.r[3] = {r.uni(-300, 300), r.uni(-5, 200), r.uni(-300, 300), 1.0f};
  return m;
}

void random_inputs(Rng& r, const Hunter& h, Inputs& in) {
  in.macro = r.chance(85) ? bool(h.on) : !h.on;
  in.actorNull = r.chance(5);
  in.actorQuery = r.chance(50);
  in.mover = r.chance(80);
  in.findPath = r.chance(50) ? uint16_t(1 + r.next() % 4) : 0;
  in.frame = r.chance(50) ? h.frame : uint32_t(r.next());
  in.m = r.chance(70) ? h.actor : random_matrix(r);
  in.radius = r.chance(1) ? NAN : r.uni(0.25f, 0.5f);
  in.height = r.uni(0.8f, 2.0f);
  in.surfacePct = r.chance(20) ? 0 : int(r.next() % 101);
  in.noCrawlPct = r.chance(50) ? 0 : int(r.next() % 50);
}

void random_hunter(Rng& r, TestWorld& w, Hunter& h) {
  std::memset(&h, 0, sizeof h);
  const uint32_t id = uint32_t(r.next()) | 1;
  std::memcpy(h.component + 0x1c, &id, 4);
  h.component[0x25] = 1;
  g_fakes->attach(h);
  h.actor = random_matrix(r);
  h.pos = r.chance(90) ? Vec3{h.actor.r[3].x, h.actor.r[3].y, h.actor.r[3].z} : vadd(h.pos, rdir(r));
  h.up = r.chance(90) ? Vec3{h.actor.r[1].x, h.actor.r[1].y, h.actor.r[1].z} : rdir(r);
  h.radius = rf(r, 0.25f, 0.5f);
  h.height = r.uni(0.8f, 2.0f);
  h.frame = uint32_t(r.next());
  h.writeBank = uint8_t(r.next() & 1);
  h.readBank = r.chance(80) ? h.writeBank ^ 1 : uint8_t(r.next() & 1);
  h.actorQuery = r.chance(50);
  h.on = r.chance(80);
  h.prevPos = vadd(h.pos, rdir(r));
  h.prevUp = rdir(r);
  h.maxAngleDeg = r.chance(40) ? 40.0f : r.chance(60) ? 90.0f : r.uni(5.0f, 120.0f);
  w.heroPos = h.pos, w.heroUp = h.up;
  for (auto& bank : h.rec)
    for (Record& x : bank) random_record(r, w, h, x);
}

// ---- Original entry points ------------------------------------------------------------------------------

using Phase = MSABI void (*)(void*, float);
using Thunk = MSABI void (*)(void**, uint32_t, float);
using Callback = MSABI uint8_t (*)(uint64_t, int, const BatchHit*, int, void*);
using Getter = MSABI Record* (*)(void*, int);
using RecordCtor = MSABI void (*)(void*);

void orig_phase(int phase, Hunter& h) {
  switch (phase) {
    case 0: ((Phase)RVA(0xf597c0))(&h, 0.016f); break;
    case 1: ((Phase)RVA(0xf59fe0))(&h, 0.016f); break;
    case 2: ((Phase)RVA(0xf5a340))(&h, 0.016f); break;
    case 3: {
      static Hunter other;
      void* list[2] = {&h, &other};
      ((Thunk)RVA(0xf57b40))(list, 1, 0.016f);
      break;
    }
  }
}
void port_phase(int phase, Hunter& h, World& w) {
  switch (phase) {
    case 0: update0(h, w, 0.016f); break;
    case 1: update1(h, w); break;
    case 2: update2(h, w); break;
    case 3: update3(h, w); break;
  }
}
bool orig_callback(Hunter& h, uint64_t user, int j, const BatchHit* hit, int count, TestGroup& g) {
  g_cbId = uint32_t(user >> 32), g_cbHunter = &h;
  return ((Callback)RVA(0xf57fe0))(user, j, hit, count, &g);
}

// ---- Comparison -----------------------------------------------------------------------------------------

bool g_debug;

void compare_state(ts::Checker& k, const Hunter& a, const Hunter& b, const char* what, uint64_t i) {
  const uint8_t* pa = reinterpret_cast<const uint8_t*>(&a);
  const uint8_t* pb = reinterpret_cast<const uint8_t*>(&b);
  if (g_debug && std::memcmp(pa, pb, sizeof a)) {
    static int shown = 0;
    for (size_t o = 0; o < sizeof a && shown < 40; o += 4)
      if (std::memcmp(pa + o, pb + o, 4)) {
        uint32_t x, y;
        std::memcpy(&x, pa + o, 4), std::memcpy(&y, pb + o, 4);
        const size_t r = o < 0x50 || o >= 0x22d0 ? 0 : (o - 0x50) % 0x228;
        std::printf("%s case %llu +0x%zx (rec +0x%zx) orig %08x port %08x\n", what, (unsigned long long)i, o, r, x,
                    y);
        shown++;
      }
  }
  k.eq_bytes(span_of(pb, sizeof b), span_of(pa, sizeof a), what, i);
}

void compare_ops(ts::Checker& k, const std::vector<Op>& a, const std::vector<Op>& b, const char* what, uint64_t i) {
  k.eq_u32(uint32_t(b.size()), uint32_t(a.size()), what, i);
  for (size_t j = 0; j < a.size() && j < b.size(); j++) {
    const Op &x = a[j], &y = b[j];
    if (g_debug && std::memcmp(&x, &y, sizeof x)) {
      static int shown = 0;
      if (shown++ < 10) {
        std::printf("%s case %llu op %zu: orig %c %x port %c %x\n  orig", what, (unsigned long long)i, j, x.kind,
                    x.handle, y.kind, y.handle);
        for (float f : x.v) std::printf(" %a", f);
        std::printf("\n  port");
        for (float f : y.v) std::printf(" %a", f);
        std::printf("\n");
      }
    }
    k.eq_u32(uint32_t(uint8_t(y.kind)) << 24 | y.preset << 16 | y.arg << 8 | y.flags14,
             uint32_t(uint8_t(x.kind)) << 24 | x.preset << 16 | x.arg << 8 | x.flags14, what, i);
    k.eq_u32(uint32_t(y.mask) << 16 | y.maxHits, uint32_t(x.mask) << 16 | x.maxHits, what, i);
    k.eq_u32(y.handle, x.handle, what, i);
    k.eq_u32(y.exclude, x.exclude, what, i);
    k.eq_bytes(span_of(&y.user, 8), span_of(&x.user, 8), what, i);
    k.eq_bytes(span_of(y.v, sizeof y.v), span_of(x.v, sizeof x.v), what, i);
  }
}

// ---- Batch callbacks --------------------------------------------------------------------------------------

struct Batch {
  uint64_t user;
  Vec3 from[16], to[16];
};
std::vector<Batch> batches(const std::vector<Op>& ops) {
  std::vector<Batch> out;
  int j = 0;
  for (const Op& o : ops) {
    if (o.kind != 'B') continue;
    if (j == 0) out.push_back({o.user, {}, {}});
    out.back().from[j] = {o.v[0], o.v[1], o.v[2]};
    out.back().to[j] = {o.v[3], o.v[4], o.v[5]};
    j = (j + 1) & 15;
  }
  return out;
}

// First hit of batch ray j: the downward rays (odd j) mostly hit near the plane of the record's last ground
// point with a normal near its last ground normal, so the walk goes on; the forward rays mostly miss.
bool g_clean;  // downward rays always hit on the plane, forward rays never

void batch_hit(Rng& r, const Hunter& h, uint64_t user, int j, const TestGroup& g, BatchHit* hit, int* count) {
  const Record& x = h.rec[h.writeBank][user & 0xffff];
  const int k = int(user >> 16 & 0xffff);
  const Vec3 f = g.from[j], d = sub(g.to[j], g.from[j]);
  const Vec3 n = x.refNormal[k];
  float t = r.uni(0.0f, 1.0f);
  Vec3 hn = rdir(r);
  if (j & 1) {
    *count = g_clean || r.chance(92) ? 1 : 0;
    const float s = dot(sub(x.refPoint[k], f), n) / dot(d, n);
    if (std::isfinite(s) && (g_clean || r.chance(85)))
      t = s + (g_clean || r.chance(80) ? r.uni(-0.01f, 0.01f) : r.uni(-0.1f, 0.1f));
    if (g_clean || r.chance(85)) hn = r.chance(20) ? n : noisy(r, n, 0.03f);
  } else {
    *count = g_clean ? 0 : r.chance(6) ? 1 : r.chance(3) ? -1 : 0;
  }
  const Vec3 p = vadd(f, mul(d, t));
  hit->pos = {p.x, p.y, p.z, 0.0f};
  hit->normal = {hn.x, hn.y, hn.z, 0.0f};
}

struct Stats {
  uint64_t frames = 0, valid0 = 0, valid2 = 0, valid3 = 0, room = 0, batches = 0, calls = 0, stops = 0,
           reaims = 0, full = 0;
};

// Runs the callbacks of every batch in `ops` on both hunters, each with its own group; compares returns,
// groups and the hunters after each call.
void run_batches(ts::Checker& k, Rng& r, Hunter& a, Hunter& b, const std::vector<Op>& ops, uint64_t i,
                 Stats& st) {
  for (const Batch& bt : batches(ops)) {
    st.batches++;
    TestGroup ga, gb;
    std::memcpy(ga.from, bt.from, sizeof bt.from), std::memcpy(ga.to, bt.to, sizeof bt.to);
    gb = ga;
    for (int j = 0; j < 16; j++) {
      const uint64_t seed = r.next();
      BatchHit ha, hb;
      int ca, cb;
      Rng ra(seed), rb(seed);
      batch_hit(ra, a, bt.user, j, ga, &ha, &ca);
      batch_hit(rb, b, bt.user, j, gb, &hb, &cb);
      g_world->ops.clear();
      const bool xa = orig_callback(a, bt.user, j, &ha, ca, ga);
      const std::vector<Op> opsA = g_world->ops;
      g_world->ops.clear();
      const bool xb = batch_callback(b, bt.user, j, &hb, cb, gb);
      st.calls++;
      k.eq_u32(xb, xa, "callback return", i);
      compare_ops(k, opsA, g_world->ops, "callback calls", i);
      k.eq_bytes(span_of(gb.from, sizeof gb.from * 2), span_of(ga.from, sizeof ga.from * 2), "callback group", i);
      compare_state(k, a, b, "callback state", i);
      if (std::memcmp(ga.from, gb.from, sizeof ga.from * 2) || std::memcmp(&a, &b, sizeof a)) return;
      if (!xa) {
        st.stops++;
        break;
      }
      if ((j & 1) && j < 15) st.reaims++;
      if (j == 15) st.full++;
    }
  }
}

uint64_t cases(uint64_t n) {
  const char* s = std::getenv("WALLCORNER_CASES");
  return s ? std::strtoull(s, nullptr, 0) : n;
}

int count_valid(const Hunter& h) {
  int n = 0;
  for (const Record& x : h.rec[h.writeBank]) n += x.valid;
  return n;
}

// The four phases and the callbacks in engine order on one hunter, the hero on a wall throughout.
int test_frames() {
  ts::Checker k{"wallcorner_frames"};
  TestWorld w;
  g_world = &w;
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>();
  Stats st;
  const uint64_t n = cases(20000);
  for (uint64_t i = 0; i < n; i++) {
    Rng r(i * 7919 + 13);
    w.reset(uint32_t(i * 2654435761u));
    w.hitPct = r.chance(20) ? 100 : 40 + int(r.next() % 61);
    g_clean = r.chance(40);
    w.sweepPct = g_clean ? 5 : w.hitPct;
    random_hunter(r, w, *a);
    a->on = 1;
    random_inputs(r, *a, w.in);
    w.in.macro = true;
    w.in.frame = a->frame + 1;
    g_fakes->apply(w.in);
    w.heroPos = {w.in.m.r[3].x, w.in.m.r[3].y, w.in.m.r[3].z};
    w.heroUp = {w.in.m.r[1].x, w.in.m.r[1].y, w.in.m.r[1].z};
    w.ops.clear();
    std::memcpy(b.get(), a.get(), sizeof *a);
    bool same = true;
    for (int phase = 0; phase < 4 && same; phase++) {
      const TestWorld::Snap s = w.snap();
      w.ops.clear();
      orig_phase(phase, *a);
      const std::vector<Op> opsA = w.ops;
      w.restore(s);
      port_phase(phase, *b, w);
      static const char* names[] = {"frame phase 0", "frame phase 1", "frame phase 2", "frame phase 3"};
      compare_ops(k, opsA, w.ops, names[phase], i);
      compare_state(k, *a, *b, names[phase], i);
      same = opsA.size() == w.ops.size() && !std::memcmp(a.get(), b.get(), sizeof *a);
      if (phase == 0) st.valid0 += count_valid(*a);
      if (phase == 2 && same) {
        st.valid2 += count_valid(*a);
        run_batches(k, r, *a, *b, opsA, i, st);
        same = !std::memcmp(a.get(), b.get(), sizeof *a);
      }
      if (phase == 3) {
        st.valid3 += count_valid(*a);
        for (const Record& x : a->rec[a->writeBank]) st.room += x.valid && x.roomToStand;
      }
    }
    st.frames++;
  }
  std::printf("frames %llu: valid after phase 0 %llu, phase 2 %llu, phase 3 %llu, room to stand %llu; batches %llu, "
              "callbacks %llu (stops %llu, re-aims %llu, full %llu)\n",
              (unsigned long long)st.frames, (unsigned long long)st.valid0, (unsigned long long)st.valid2,
              (unsigned long long)st.valid3, (unsigned long long)st.room, (unsigned long long)st.batches,
              (unsigned long long)st.calls, (unsigned long long)st.stops, (unsigned long long)st.reaims,
              (unsigned long long)st.full);
  return k.report();
}

// Each phase from random component states and inputs.
int test_phases() {
  ts::Checker k{"wallcorner_phases"};
  TestWorld w;
  g_world = &w;
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>();
  const uint64_t n = cases(30000);
  uint64_t valid[4] = {}, room = 0;
  for (int phase = 0; phase < 4; phase++)
    for (uint64_t i = 0; i < n; i++) {
      Rng r(i * 104729 + uint64_t(phase) * 7 + 1);
      w.reset(uint32_t(i * 40503u + uint32_t(phase)));
      w.hitPct = r.chance(20) ? 100 : int(r.next() % 101);
      w.sweepPct = w.hitPct;
      random_hunter(r, w, *a);
      random_inputs(r, *a, w.in);
      g_fakes->apply(w.in);
      std::memcpy(b.get(), a.get(), sizeof *a);
      const TestWorld::Snap s = w.snap();
      w.ops.clear();
      orig_phase(phase, *a);
      const std::vector<Op> opsA = w.ops;
      w.restore(s);
      port_phase(phase, *b, w);
      static const char* names[] = {"phase 0", "phase 1", "phase 2", "phase 3"};
      compare_ops(k, opsA, w.ops, names[phase], i);
      compare_state(k, *a, *b, names[phase], i);
      valid[phase] += count_valid(*a);
      if (phase == 3)
        for (const Record& x : a->rec[a->writeBank]) room += x.valid && x.roomToStand;
    }
  std::printf("phases from random states: %llu each; valid records after 0..3: %llu %llu %llu %llu, room to stand "
              "%llu\n",
              (unsigned long long)n, (unsigned long long)valid[0], (unsigned long long)valid[1],
              (unsigned long long)valid[2], (unsigned long long)valid[3], (unsigned long long)room);
  return k.report();
}

// The batch callback from random states, rays and hits.
int test_callback() {
  ts::Checker k{"wallcorner_callback"};
  TestWorld w;
  g_world = &w;
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>();
  const uint64_t n = cases(200000);
  uint64_t ret = 0;
  for (uint64_t i = 0; i < n; i++) {
    Rng r(i * 15485863 + 5);
    w.reset(uint32_t(i));
    random_hunter(r, w, *a);
    std::memcpy(b.get(), a.get(), sizeof *a);
    uint32_t id;
    std::memcpy(&id, a->component + 0x1c, 4);
    const int kk = int(r.next() % 3), idx = int(r.next() % 8);
    const uint64_t user = uint64_t(id) << 32 | uint64_t(kk) << 16 | uint64_t(idx);
    TestGroup ga;
    const Record& x = a->rec[a->writeBank][idx];
    for (int j = 0; j < 16; j++) {
      const Vec3 q = vadd(x.ahead, mul(r.chance(80) ? x.fwd : rdir(r), 0.1f * float(j)));
      ga.from[j] = q;
      ga.to[j] = j & 1 ? sub(q, mul(x.normal2, 4.0f)) : vadd(q, mul(x.fwd, 0.1f));
      if (r.chance(2)) ga.to[j] = ga.from[j];
    }
    TestGroup gb = ga;
    const int j = r.chance(30) ? int(r.next() % 8) * 2 + 1 : int(r.next() % 16);
    BatchHit hit;
    int count;
    batch_hit(r, *a, user, j, ga, &hit, &count);
    if (r.chance(5)) count = int(r.next() % 4) - 1;
    w.ops.clear();
    const bool xa = orig_callback(*a, user, j, &hit, count, ga);
    const std::vector<Op> opsA = w.ops;
    w.ops.clear();
    const bool xb = batch_callback(*b, user, j, &hit, count, gb);
    ret += xa;
    k.eq_u32(xb, xa, "callback return", i);
    compare_ops(k, opsA, w.ops, "callback calls", i);
    k.eq_bytes(span_of(gb.from, sizeof gb.from * 2), span_of(ga.from, sizeof ga.from * 2), "callback group", i);
    compare_state(k, *a, *b, "callback state", i);
  }
  std::printf("callbacks from random states: %llu, %llu returned true\n", (unsigned long long)n,
              (unsigned long long)ret);
  return k.report();
}

// Record constructor 0xf57d80 (per record of 0xf58880) and the getter 0xf58b20 with its bank flip.
int test_records() {
  ts::Checker k{"wallcorner_records"};
  TestWorld w;
  g_world = &w;
  auto a = std::make_unique<Hunter>(), b = std::make_unique<Hunter>();
  const uint64_t n = cases(20000);
  for (uint64_t i = 0; i < n; i++) {
    Rng r(i * 31 + 3);
    w.reset(uint32_t(i));
    random_hunter(r, w, *a);
    std::memcpy(b.get(), a.get(), sizeof *a);
    if (i % 2 == 0) {
      for (auto& bank : a->rec)
        for (Record& x : bank) ((RecordCtor)RVA(0xf57d80))(&x);
      construct(*b);
      compare_state(k, *a, *b, "construct", i);
    } else {
      const uint32_t frame = r.chance(50) ? a->frame : uint32_t(r.next());
      *(uint32_t*)RVA(0xc10e6f4) = frame;
      const int idx = int(r.next() % 8);
      const Record* ra = ((Getter)RVA(0xf58b20))(a.get(), idx);
      const Record& rb = record(*b, idx, frame);
      k.eq_u32(uint32_t((const uint8_t*)&rb - (const uint8_t*)b.get()),
               uint32_t((const uint8_t*)ra - (const uint8_t*)a.get()), "record offset", i);
      compare_state(k, *a, *b, "record flip", i);
    }
  }
  return k.report();
}

}  // namespace

int main(int, char**) {
  load_images();
  patch_sites();
  thread_setup();
  g_debug = std::getenv("WALLCORNER_DEBUG");
  Fakes fakes;
  g_fakes = &fakes;
  int rc = 0;
  rc |= test_records();
  rc |= test_callback();
  rc |= test_phases();
  rc |= test_frames();
  return rc;
}
