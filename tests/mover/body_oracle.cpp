// Oracle test of port/mover/body.cpp: runs MoveProcessorBodyStandard vf10 0x35235b0 with the capsule morph 0x3526940
// and vf16 0x3524b30 (0x3525b30, 0x3522bb0, 0x3522e10, 0x3526300, 0x3526400, 0x3513c10, vf15 0x3524b00,
// ClosestOnSegment 0x30d4560, AngleBetween 0x31272c0, AngleBetweenUnnorm 0x3127300, Cos 0x3126af0, RotateAxisAngle
// 0x3129160 and ucrtbase real) from Spider-Man2.exe on random capsules and moves, and the port on the same; then vf13
// 0x3524970 with vf11 0x3523740. One case in four runs MoveProcessorBodyWallCrawl instead (its vtable 0x5484968: vf10
// 0x1530b40 with the corner pull 0x15317d0, vf11 0x1530b70, vf15 0x15311a0, vf16 0x1530cd0 with 0x15314d0, 0x15315b0,
// 0x35260a0, 0x144eba0, 0x3113e30). Patched to recorders answering from the case's script: the mover and history
// lookups, the actor transform and query, the request calls, the collision queries and their results, the corner
// records, ClassInfo_IsA. Compared: the logs, the processor from +0x50 (results as their script index), the mover
// and the history. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/mover.h"
#include "msm2/wallcorner.h"

using namespace msm2;
using namespace msm2::mover;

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

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  const int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}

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
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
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
  // Mostly ordinary values, with zeros, signed zeros, exact small integers, denormals, NaN and infinities mixed in.
  float f(float scale) {
    switch (next() % 80) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_bit_cast(float, 0x7fc00000u | uint32_t(next() & 0x803fffff));
      case 5: return next() & 1 ? INFINITY : -INFINITY;
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Vec3 unit() {
    for (;;) {
      Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
      if (l > 1e-2f && l <= 1.0f) return {d.x / l, d.y / l, d.z / l};
    }
  }
  Vec3 near(const Vec3& a, float d) { return {a.x + uni(-d, d), a.y + uni(-d, d), a.z + uni(-d, d)}; }
};

enum { kReqInit, kReqOwner, kReqActor, kReqFilter2, kReqEnd, kOverlap, kCast, kIsA, kRay, kSweep, kICast, kISweep,
       kReady, kValid, kResult, kAsync, kSort, kResolver, kResolve, kCrawlMask, kCrawlCast, kICrawlCast, kQuery,
       kRecord };
const char* kNames[] = {"ReqInit", "ReqOwner",  "ReqActor", "ReqFilter2", "ReqEnd",    "Overlap",    "Cast",
                        "IsA",     "Ray",       "Sweep",    "ICast",      "ISweep",    "Ready",      "Valid",
                        "Result",  "Async",     "Sort",     "Resolver",   "Resolve",   "CrawlMask",  "CrawlCast",
                        "ICrawlCast", "Query",  "Record"};

struct Call {
  int kind;
  std::vector<uint32_t> w;
  bool operator==(const Call& o) const { return kind == o.kind && w == o.w; }
};
template <class T>
void put(std::vector<uint32_t>& w, const T& v) {
  static_assert(sizeof(T) % 4 == 0);
  const uint32_t* p = (const uint32_t*)&v;
  w.insert(w.end(), p, p + sizeof(T) / 4);
}
std::vector<uint32_t> W() { return {}; }
template <class T, class... R>
std::vector<uint32_t> W(const T& v, const R&... r) {
  std::vector<uint32_t> w;
  put(w, v);
  auto t = W(r...);
  w.insert(w.end(), t.begin(), t.end());
  return w;
}
struct Log {
  std::vector<Call> calls;
  void add(int kind, std::vector<uint32_t> w = {}) { calls.push_back({kind, std::move(w)}); }
};
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

// The exe's collision hit (0x2bf1a80 fraction, 0x2bf1880 flags, 0x2bf1a00 value, 0x2bf1960 normal, 0x2bf1a40
// position, 0x2bf18c0 / 0x2bf1920 the s16s, 0x2bf1720 entity from byte 3 of the value).
struct Hit {
  float fraction;   // +0x00
  uint32_t flags;   // +0x04
  uint32_t value;   // +0x08
  Vec3 normal;      // +0x0c
  Vec3 pos;         // +0x18
  uint8_t pad24[0x14];
  int16_t s38;      // +0x38
  int16_t material;  // +0x3a
  uint8_t pad3c[4];
};
static_assert(sizeof(Hit) == 0x40);
struct HitList {
  bool null;
  int count;
  Hit hits[3];
};
// The exe's query result: the hits at +0, their count at +0xa (0x2bf18b0); the script's result number after it.
struct FakeResult {
  Hit* hits;
  uint16_t pad8;
  uint16_t count;
  uint32_t index;
  Hit store[3];
};

// The case's answers, used in call order by both sides.
struct Script {
  Mat4 xform;
  bool standard;
  std::vector<int> overlapHit;       // 0 miss, else hit
  std::vector<Vec3> overlapOffset;   // closest point = query + offset (or the raw value)
  std::vector<bool> overlapRaw;
  std::vector<HitList> casts, rays, sweeps, reused, async, crawls;
  std::vector<bool> ready, valid, resolve;
  bool paused, forward, resolver, crawl, query;
  Vec3 row;
  float scale, dt;
  double frameDt;
  uint32_t handle;
};
Script g_s;

// One side's cursor into the script and its results.
struct Cursor {
  size_t overlap = 0, cast = 0, ray = 0, sweep = 0, reused = 0, async = 0, ready = 0, valid = 0, resolve = 0,
         crawl = 0;
  uint32_t issued = 0;
  FakeResult pool[96];
  uint32_t n = 0;
  FakeResult* make(const HitList& l) {
    if (l.null) return nullptr;
    FakeResult& f = pool[n];
    f = {};
    f.hits = f.store;
    f.count = uint16_t(l.count);
    f.index = ++n;
    std::memcpy(f.store, l.hits, sizeof l.hits);
    return &f;
  }
  static const HitList& at(const std::vector<HitList>& v, size_t& k) { return v[k++ % v.size()]; }
  static bool at(const std::vector<bool>& v, size_t& k) { return v[k++ % v.size()]; }
  FakeResult* overlapAt(const Vec3& p) {
    const size_t k = overlap++ % g_s.overlapHit.size();
    HitList l{};
    l.null = !g_s.overlapHit[k];
    l.count = 1;
    const Vec3& o = g_s.overlapOffset[k];
    l.hits[0].pos = g_s.overlapRaw[k] ? o : Vec3{p.x + o.x, p.y + o.y, p.z + o.z};
    return make(l);
  }
  FakeResult* castNext() { return make(at(g_s.casts, cast)); }
  FakeResult* rayNext() { return make(at(g_s.rays, ray)); }
  FakeResult* sweepNext() { return make(at(g_s.sweeps, sweep)); }
  FakeResult* reusedNext() { return make(at(g_s.reused, reused)); }
  FakeResult* asyncNext() { return make(at(g_s.async, async)); }
  FakeResult* crawlNext() { return make(at(g_s.crawls, crawl)); }
  uint32_t crawlHandle() { return g_s.handle + ++issued; }
  bool readyNext() { return at(g_s.ready, ready); }
  bool validNext() { return at(g_s.valid, valid); }
  bool resolveNext() { return at(g_s.resolve, resolve); }
  uint64_t number(const void* r) const {
    const FakeResult* f = (const FakeResult*)r;
    return f >= pool && f < pool + n ? f->index : (uint64_t)r;
  }
};
uint64_t num(const FakeResult* r) { return r ? r->index : 0; }

Log g_olog;
Cursor g_oc;

alignas(16) uint8_t g_body[sizeof(BodyCrawl)];
alignas(16) uint8_t g_mover[0x780];
alignas(16) uint8_t g_hist[0x100];
alignas(16) uint8_t g_actor[0x10];
alignas(16) uint8_t g_actorobj[0x80];  // [actor]: forward row +0x20, scale +0x78
alignas(16) uint8_t g_classinfo[0x10];
alignas(16) uint8_t g_cache[0x2a0];    // HeroPointerCache: +0x298 the hunter
alignas(16) uint8_t g_hunter[0x2358];  // WallCornerHunter: +0x2350 angle limit
wallcorner::Record g_records[8];
uint8_t g_owner, g_owner2;
void* g_btbl[20];
void* g_ctbl[20];
void* g_mvtbl[12];
void* g_rvtbl[12];
void* g_resolver = g_rvtbl;

MSABI void* o_mover(void* p) {
  if (p != g_body) std::abort();
  return g_mover;
}
MSABI void* o_hist(void* h) {
  if (h != g_body + 0xb8) std::abort();
  return g_hist;
}
MSABI Mat4* o_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  *out = g_s.xform;
  return out;
}
MSABI void* o_ci(void* m) {
  if (m != g_mover) std::abort();
  return g_classinfo;
}
MSABI uint64_t o_isa(void* ci, uint64_t cls) {
  if (ci != g_classinfo || cls != 0x14c22b320) std::abort();
  g_olog.add(kIsA);
  return g_s.standard;
}
MSABI void o_reqinit(uint8_t* req, uint32_t filter) {
  req[0x14] = 0xff;
  g_olog.add(kReqInit, W(filter));
}
MSABI void* o_owner(void* p) {
  if (p != g_body) std::abort();
  return &g_owner;
}
MSABI void* o_actorowner(void* a) {
  if (a != g_actor) std::abort();
  return &g_owner2;
}
MSABI void o_reqowner(void*, void* o) {
  g_olog.add(kReqOwner, W(uint32_t(o == &g_owner ? 1 : o == &g_owner2 ? 2 : 0)));
}
MSABI void o_reqactor(void*, void* a) { g_olog.add(kReqActor, W(uint32_t(a == g_actor))); }
MSABI void o_reqfilter2(uint8_t* req, uint32_t f, uint64_t one) {
  g_olog.add(kReqFilter2, W(f, uint32_t(one & 0xff), uint32_t(req[0x14])));
}
MSABI void o_crawlmask(void* p, uint8_t* req) {
  if (p != g_body) std::abort();
  g_olog.add(kCrawlMask, W(uint32_t(req[0x14])));
}
MSABI void o_reqend(void*) { g_olog.add(kReqEnd); }
MSABI void* o_crawlcast(void*, void*, const Vec3* a, const Vec3* b, float radius, const Vec3* d, void* filter) {
  if (filter != (void*)RVA(0x5484a10)) std::abort();
  g_olog.add(kCrawlCast, W(*a, *b, fb(radius), *d));
  return g_oc.crawlNext();
}
MSABI uint32_t* o_icrawlcast(void*, uint32_t* out, void*, const Vec3* a, const Vec3* b, float radius, const Vec3* d,
                             uint64_t one, void* filter) {
  if (filter != (void*)RVA(0x5484a10)) std::abort();
  g_olog.add(kICrawlCast, W(*a, *b, fb(radius), *d, uint32_t(one & 0xff)));
  *out = g_oc.crawlHandle();
  return out;
}
MSABI uint64_t o_query(void* a) {
  if (a != g_actor) std::abort();
  g_olog.add(kQuery);
  return g_s.query;
}
MSABI const void* o_record(void* h, int i) {
  if (h != g_hunter) std::abort();
  g_olog.add(kRecord, W(i));
  return &g_records[i];
}
MSABI void* o_overlap(void*, void*, const Vec3* p, float radius, void*) {
  g_olog.add(kOverlap, W(*p, fb(radius)));
  return g_oc.overlapAt(*p);
}
MSABI void* o_cast(void*, void*, const Vec3* a, const Vec3* b, float radius, const Vec3* d, void*) {
  g_olog.add(kCast, W(*a, *b, fb(radius), *d));
  return g_oc.castNext();
}
MSABI void* o_ray(void*, void*, const Vec3* a, const Vec3* b, void*) {
  g_olog.add(kRay, W(*a, *b));
  return g_oc.rayNext();
}
MSABI void* o_sweep(void*, void*, const Vec3* a, const Vec3* b, float radius, void*) {
  g_olog.add(kSweep, W(*a, *b, fb(radius)));
  return g_oc.sweepNext();
}
MSABI uint32_t* o_icast(void*, uint32_t* out, void*, const Vec3* a, const Vec3* b, float radius, const Vec3* d,
                        uint64_t one, void*) {
  g_olog.add(kICast, W(*a, *b, fb(radius), *d, uint32_t(one & 0xff)));
  *out = g_s.handle;
  return out;
}
MSABI uint32_t* o_isweep(void*, uint32_t* out, void*, const Vec3* a, const Vec3* b, float radius, uint64_t one,
                         void*) {
  g_olog.add(kISweep, W(*a, *b, fb(radius), uint32_t(one & 0xff)));
  *out = g_s.handle;
  return out;
}
MSABI uint64_t o_ready(const uint32_t* h) {
  g_olog.add(kReady, W(*h));
  return g_oc.readyNext();
}
MSABI uint64_t o_valid(const uint32_t* h) {
  g_olog.add(kValid, W(*h));
  return g_oc.validNext();
}
MSABI void* o_result(uint32_t* h) {
  g_olog.add(kResult, W(*h));
  *h = 0xffff;
  return g_oc.reusedNext();
}
MSABI void* o_async(void*, uint32_t* h) {
  g_olog.add(kAsync, W(*h));
  *h = 0xffff;
  return g_oc.asyncNext();
}
MSABI void o_vf12(void* p, FakeResult* r) {
  if (p != g_body) std::abort();
  if (!r) return;
  g_olog.add(kSort, W(uint32_t(num(r))));
  ((MSABI void (*)(FakeResult*))RVA(0x2bf1b90))(r);
}
MSABI void* o_resolver(const uint32_t* h) {
  if (*h != *(const uint32_t*)(g_mover + 0x770)) std::abort();
  g_olog.add(kResolver);
  return g_s.resolver ? &g_resolver : nullptr;
}
// 0x351e4c0's info: the capsule, the surface normal, the offset, the 0xe0 flag.
MSABI uint64_t o_resolve(void* r, const Vec3* start, const Vec3* target, const uint8_t* info) {
  if (r != &g_resolver || *(void* const*)info != g_mover + 0x4c) std::abort();
  g_olog.add(kResolve, W(*start, *target, *(const Vec3*)(info + 8), *(const Vec3*)(info + 0x14), uint32_t(info[0x20])));
  return g_oc.resolveNext();
}
MSABI void* o_platform(void* m) {
  if (m != g_mover || *(const uint32_t*)(g_mover + 0x634)) std::abort();
  return nullptr;
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // vf10 0x35235b0
      {0x35235d0, (void*)&o_mover}, {0x35236a3, (void*)&o_isa},
      // 0x3526940
      {0x35269ae, (void*)&o_hist}, {0x35269cd, (void*)&o_mover}, {0x35269dd, (void*)&o_reqinit},
      {0x35269e6, (void*)&o_owner}, {0x35269f6, (void*)&o_reqowner}, {0x3526a02, (void*)&o_reqactor},
      {0x3526a15, (void*)&o_reqfilter2}, {0x3526a2a, (void*)&o_mover}, {0x3526aab, (void*)&o_mover},
      {0x3526d39, (void*)&o_overlap}, {0x3526ead, (void*)&o_overlap}, {0x3527349, (void*)&o_overlap},
      {0x3527621, (void*)&o_cast}, {0x352779b, (void*)&o_reqend},
      // vf16 0x3524b30
      {0x3524ba1, (void*)&o_mover}, {0x3524c49, (void*)&o_reqinit}, {0x3524c56, (void*)&o_owner},
      {0x3524c62, (void*)&o_reqowner}, {0x3524c6e, (void*)&o_reqactor}, {0x3524c82, (void*)&o_reqfilter2},
      {0x3524d66, (void*)&o_mover}, {0x3524ec4, (void*)&o_ray}, {0x352578d, (void*)&o_ready},
      {0x352579d, (void*)&o_valid}, {0x35257c6, (void*)&o_result}, {0x35258d8, (void*)&o_icast},
      {0x352592a, (void*)&o_cast}, {0x35259d8, (void*)&o_isweep}, {0x3525a1e, (void*)&o_sweep},
      {0x3525a33, (void*)&o_reqend},
      // vf11 0x3523740
      {0x3523762, (void*)&o_mover}, {0x352378f, (void*)&o_ready}, {0x35237a3, (void*)&o_async},
      {0x35238a6, (void*)&o_hist}, {0x35246eb, (void*)&o_isa}, {0x352470d, (void*)&o_resolver},
      {0x3524788, (void*)&o_xform},
      // vf13 0x3524970, 0x3522fa0
      {0x35249d2, (void*)&o_mover}, {0x35249ea, (void*)&o_platform}, {0x3524a26, (void*)&o_hist},
      {0x3522fa4, (void*)&o_mover},
      // actor transform in 0x3522bb0, 0x3522e10, 0x3526300, 0x3526400
      {0x3522c27, (void*)&o_xform}, {0x3522e87, (void*)&o_xform}, {0x3526324, (void*)&o_xform},
      {0x3526424, (void*)&o_xform},
      // the crawl: 0x15317d0, vf11 0x1530b70, vf15 0x15311a0, vf16 0x1530cd0, 0x35260a0, 0x15315b0
      {0x15317dd, (void*)&o_mover}, {0x1531935, (void*)&o_record}, {0x1530b8f, (void*)&o_mover},
      {0x1530bac, (void*)&o_ready}, {0x1530bbc, (void*)&o_result}, {0x1530bcb, (void*)&o_result},
      {0x15311cb, (void*)&o_mover}, {0x1530d4f, (void*)&o_reqinit}, {0x1530d5c, (void*)&o_actorowner},
      {0x1530d68, (void*)&o_reqowner}, {0x1530d74, (void*)&o_reqactor}, {0x1530f5a, (void*)&o_icrawlcast},
      {0x15310b4, (void*)&o_icrawlcast}, {0x1530fb3, (void*)&o_crawlcast}, {0x15310ff, (void*)&o_crawlcast},
      {0x153113d, (void*)&o_reqend}, {0x35260b0, (void*)&o_mover}, {0x15315f7, (void*)&o_query},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  g_btbl[11] = (void*)RVA(0x3523740);
  g_btbl[12] = (void*)&o_vf12;
  g_btbl[14] = (void*)RVA(0x152ebc0);
  g_btbl[15] = (void*)RVA(0x3524b00);
  g_btbl[16] = (void*)RVA(0x3524b30);
  g_ctbl[11] = (void*)RVA(0x1530b70);
  g_ctbl[12] = (void*)RVA(0x1531240);
  g_ctbl[14] = (void*)&o_crawlmask;
  g_ctbl[15] = (void*)RVA(0x15311a0);
  g_ctbl[16] = (void*)RVA(0x1530cd0);
  g_mvtbl[9] = (void*)&o_ci;
  g_rvtbl[10] = (void*)&o_resolve;
}

struct PortWorld final : BodyWorld {
  Log log;
  Cursor c;
  MoverStandard* m;
  BodyHistory* h;
  const Hit& hit(uint64_t r, int i) {
    if (!r || r > c.n || i < 0 || i >= c.pool[r - 1].count) std::abort();
    return c.pool[r - 1].hits[i];
  }
  Mat4 ActorXform() override { return g_s.xform; }
  MoverStandard* Mover() override { return m; }
  BodyHistory* History() override { return h; }
  bool MoverIsStandard() override {
    log.add(kIsA);
    return g_s.standard;
  }
  void BodyRequest(uint32_t filter, uint32_t filter2) override {
    log.add(kReqInit, W(filter));
    log.add(kReqOwner, W(1u));
    log.add(kReqActor, W(1u));
    log.add(kReqFilter2, W(filter2, 1u, 0xfeu));
  }
  void BodyRequestEnd() override { log.add(kReqEnd); }
  void CrawlMask() override { log.add(kCrawlMask, W(0xfeu)); }
  void CrawlRequest(uint32_t filter) override {
    log.add(kReqInit, W(filter));
    log.add(kReqOwner, W(2u));
    log.add(kReqActor, W(1u));
  }
  uint64_t CrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kCrawlCast, W(a, b, fb(radius), d));
    return num(c.crawlNext());
  }
  uint32_t IssueCrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kICrawlCast, W(a, b, fb(radius), d, 1u));
    return c.crawlHandle();
  }
  bool ActorQuery() override {
    log.add(kQuery);
    return g_s.query;
  }
  const wallcorner::Record& CornerRecord(int i) override {
    log.add(kRecord, W(i));
    return g_records[i];
  }
  float CornerMaxAngle() override { return ((const wallcorner::Hunter*)g_hunter)->maxAngleDeg; }
  float FrameDt() override { return float(g_s.frameDt); }
  uint64_t Overlap(const Vec3& p, float radius) override {
    log.add(kOverlap, W(p, fb(radius)));
    return num(c.overlapAt(p));
  }
  uint64_t CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kCast, W(a, b, fb(radius), d));
    return num(c.castNext());
  }
  int HitCount(uint64_t r) override {
    if (!r || r > c.n) std::abort();
    return c.pool[r - 1].count;
  }
  float HitFraction(uint64_t r, int i) override { return hit(r, i).fraction; }
  Vec3 HitPos(uint64_t r, int i) override { return hit(r, i).pos; }
  Vec3 HitNormal(uint64_t r, int i) override { return hit(r, i).normal; }
  uint32_t HitFlags(uint64_t r, int i) override { return hit(r, i).flags; }
  uint32_t HitValue(uint64_t r, int i) override { return hit(r, i).value; }
  int32_t Hit38(uint64_t r, int i) override { return hit(r, i).s38; }
  int32_t HitMaterial(uint64_t r, int i) override { return hit(r, i).material; }
  uint32_t HitEntity(uint64_t r, int i) override {
    if (hit(r, i).value >> 24) std::abort();
    return 0;
  }
  void MoveClosestFirst(uint64_t r) override {
    log.add(kSort, W(uint32_t(r)));
    ((MSABI void (*)(FakeResult*))RVA(0x2bf1b90))(&c.pool[r - 1]);
  }
  void PushEntity(uint64_t, int) override { std::abort(); }
  bool ActorForward(Vec3* row, float* scale) override {
    if (!g_s.forward) return false;
    *row = g_s.row;
    *scale = g_s.scale;
    return true;
  }
  bool Paused() override { return g_s.paused; }
  uint64_t Ray(const Vec3& a, const Vec3& b) override {
    log.add(kRay, W(a, b));
    return num(c.rayNext());
  }
  uint64_t Sweep(const Vec3& a, const Vec3& b, float radius) override {
    log.add(kSweep, W(a, b, fb(radius)));
    return num(c.sweepNext());
  }
  uint32_t IssueCapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kICast, W(a, b, fb(radius), d, 1u));
    return g_s.handle;
  }
  uint32_t IssueSweep(const Vec3& a, const Vec3& b, float radius) override {
    log.add(kISweep, W(a, b, fb(radius), 1u));
    return g_s.handle;
  }
  bool Ready(uint32_t hd) override {
    log.add(kReady, W(hd));
    return c.readyNext();
  }
  bool Valid(uint32_t hd) override {
    log.add(kValid, W(hd));
    return c.validNext();
  }
  uint64_t Result(uint32_t& hd) override {
    log.add(kResult, W(hd));
    hd = 0xffff;
    return num(c.reusedNext());
  }
  uint64_t AsyncResult(uint32_t& hd) override {
    log.add(kAsync, W(hd));
    hd = 0xffff;
    return num(c.asyncNext());
  }
  bool Resolver() override {
    log.add(kResolver);
    return g_s.resolver;
  }
  bool Resolve(const Vec3& start, const Vec3& target, const Vec3& normal, const Vec3& offset, bool free) override {
    log.add(kResolve, W(start, target, normal, offset, uint32_t(free)));
    return c.resolveNext();
  }
};

template <class T>
void wr(uint8_t* b, size_t off, const T& v) {
  std::memcpy(b + off, &v, sizeof v);
}

Mat4 rotation(Rng& r) {
  Mat4 a{};
  const Vec3 x = r.unit();
  Vec3 y = r.unit();
  const float d = x.x * y.x + x.y * y.y + x.z * y.z;
  y = {y.x - d * x.x, y.y - d * x.y, y.z - d * x.z};
  const float l = std::sqrt(y.x * y.x + y.y * y.y + y.z * y.z);
  y = {y.x / l, y.y / l, y.z / l};
  const Vec3 z = {x.y * y.z - x.z * y.y, x.z * y.x - x.x * y.z, x.x * y.y - x.y * y.x};
  a.r[0] = {x.x, x.y, x.z, 0};
  a.r[1] = {y.x, y.y, y.z, 0};
  a.r[2] = {z.x, z.y, z.z, 0};
  a.r[3] = {r.uni(-500, 500), r.uni(-50, 50), r.uni(-500, 500), 1};
  return a;
}

void dump_diff(const char* what, const uint8_t* a, const uint8_t* b, size_t n) {
  for (size_t o = 0; o < n; o += 4)
    if (std::memcmp(a + o, b + o, 4)) {
      uint32_t x, y;
      std::memcpy(&x, a + o, 4);
      std::memcpy(&y, b + o, 4);
      std::fprintf(stderr, "  %s +0x%zx: %08x (%g) / %08x (%g)\n", what, o, x, __builtin_bit_cast(float, x), y,
                   __builtin_bit_cast(float, y));
    }
}
void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, " %s(", kNames[c.kind]);
    for (uint32_t v : c.w) std::fprintf(stderr, "%x,", v);
    std::fprintf(stderr, ")");
  }
  std::fprintf(stderr, "\n");
}

// Hits near the capsule at p along up u: mostly ordinary, some touching (tiny fractions), some degenerate.
HitList hits(Rng& r, const Vec3& p, const Vec3& u, int nullPct, int emptyPct) {
  HitList l{};
  l.null = r.chance(nullPct);
  l.count = r.chance(emptyPct) ? 0 : 1 + int(r.next() % 3);
  for (Hit& h : l.hits) {
    h.fraction = r.chance(10) ? r.f(2.0f) : r.chance(30) ? r.uni(0.0f, 0.01f) : r.uni(-0.1f, 1.0f);
    h.flags = r.chance(70) ? 0 : uint32_t(r.next());
    h.value = uint32_t(r.next() & 0xffffff);
    const Vec3 d = r.unit();
    h.normal = r.chance(5)    ? r.v(1.0f)
               : r.chance(20) ? u
               : r.chance(10) ? Vec3{d.x, 0.0f, d.z}
               : r.chance(30) ? Vec3{-d.x, -d.y, -d.z}
                              : d;
    const float k = r.uni(0.0f, 1.6f), e = r.uni(0.0f, 0.9f);
    h.pos = r.chance(5) ? r.v(500.0f) : Vec3{p.x + u.x * k + d.x * e, p.y + u.y * k + d.y * e, p.z + u.z * k + d.z * e};
    h.s38 = int16_t(r.next());
    h.material = int16_t(r.next());
  }
  return l;
}
std::vector<bool> bools(Rng& r, int n, int pct) {
  std::vector<bool> v;
  for (int k = 0; k < n; ++k) v.push_back(r.chance(pct));
  return v;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 200000;
  const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  const long first = argc > 3 ? std::atol(argv[3]) : 0;
  load_images();
  thread_setup();
  install();
  long bad = 0, requests = 0, cast = 0, pushed = 0, frozen = 0, rays = 0, sweeps = 0, icasts = 0, reused = 0,
       bent = 0, slides = 0, sorts = 0, resolves = 0, contacts = 0, crawls = 0,
       crawlCasts = 0, records = 0, pulled = 0;
  for (long i = first; i < first + n; ++i) {
    Rng r(seed * 1000003 + i);
    g_s = {};
    g_s.xform = rotation(r);
    g_s.standard = r.chance(90);
    for (int k = 0; k < 24; ++k) {
      g_s.overlapHit.push_back(r.chance(k < 4 ? 60 : 35));
      g_s.overlapRaw.push_back(r.chance(5));
      g_s.overlapOffset.push_back(r.chance(5) ? r.v(1.0f) : r.chance(5) ? Vec3{0, 0, 0} : r.near({0, 0, 0}, 0.6f));
    }
    g_s.ready = bools(r, 8, 50);
    g_s.valid = bools(r, 8, 70);
    g_s.resolve = bools(r, 4, 30);
    g_s.resolver = r.chance(50);
    g_s.paused = r.chance(5);
    g_s.forward = r.chance(90);
    g_s.row = r.chance(5) ? r.v(2.0f) : r.unit();
    g_s.scale = r.chance(80) ? 1.0f : r.chance(50) ? r.uni(0.5f, 2.0f) : r.f(2.0f);
    g_s.handle = uint32_t(r.next());
    g_s.dt = r.chance(70) ? 1.0f / 30 : r.chance(90) ? r.uni(0.0f, 0.1f) : r.f(1.0f);
    g_s.crawl = r.chance(25);
    g_s.query = r.chance(30);
    g_s.frameDt = r.chance(80) ? 1.0 / 30 : r.chance(80) ? double(r.uni(0.0f, 0.1f)) : double(r.f(1.0f));
    *(double*)RVA(0xc10e6e8) = g_s.frameDt;

    std::memset(g_body, 0, sizeof g_body);
    std::memset(g_mover, 0, sizeof g_mover);
    std::memset(g_hist, 0, sizeof g_hist);
    for (size_t o = 0x18; o < sizeof g_body; ++o) g_body[o] = uint8_t(r.next());
    wr(g_body, 0, g_s.crawl ? (void*)g_ctbl : (void*)g_btbl);
    wr(g_body, 0x10, (void*)g_actor);
    wr(g_actor, 0, g_s.forward ? (void*)g_actorobj : nullptr);
    wr(g_actorobj, 0x20, g_s.row);
    wr(g_actorobj, 0x78, g_s.scale);
    *(uint8_t*)RVA(0xc10e6f0) = g_s.paused;
    for (size_t o = 0x8; o < sizeof g_mover; ++o) g_mover[o] = uint8_t(r.next());
    wr(g_mover, 0, (void*)g_mvtbl);
    MoverStandard m0;
    std::memcpy(&m0, g_mover, sizeof m0);
    Capsule& c = m0.capsule;
    c.offset = r.chance(50) ? Vec3{0, 0, 0} : r.chance(10) ? r.v(1.0f) : r.near({0, 0, 0}, 0.3f);
    c.localLow = r.near({0, 0.8f, 0}, 0.3f);
    c.localHigh = r.near({0, 1.3f, 0}, 0.3f);
    if (r.chance(5)) c.localLow = r.v(2.0f);
    c.lowHeight = r.chance(70) ? 0.86f : r.f(2.0f);
    c.highHeight = r.chance(70) ? 1.3f : r.f(2.0f);
    c.radius = r.chance(70) ? 0.4f : r.chance(90) ? r.uni(0.05f, 1.0f) : r.f(1.0f);
    c.pushSpeed = r.chance(50) ? 0.0f : r.chance(80) ? r.uni(0.0f, 5.0f) : r.f(5.0f);
    c.rounds = r.chance(70) ? 5 : uint8_t(r.next() % 8);
    c.worldOffset = r.chance(50) ? 0 : uint8_t(r.next() | 1);
    c.localEnds = r.chance(70) ? 0 : uint8_t(r.next() | 1);
    m0.up = r.chance(60) ? Vec3{0, 1, 0} : r.chance(90) ? r.unit() : r.v(1.0f);
    m0.position = r.chance(5) ? r.v(500.0f) : Vec3{r.uni(-500, 500), r.uni(-50, 50), r.uni(-500, 500)};
    m0.queued = r.chance(20) ? m0.position : r.chance(30) ? r.near(m0.position, 0.003f) : r.near(m0.position, 0.5f);
    m0.groundOffset = r.chance(50) ? Vec3{0, 0, 0} : r.chance(90) ? r.near({0, 0, 0}, 0.1f) : r.v(1.0f);
    m0.pubSurfaceNormal = r.chance(50) ? Vec3{0, 1, 0} : r.chance(90) ? r.unit() : r.v(1.0f);
    m0.constraint = 0;
    uint32_t fl = 0x03060010u;
    if (r.chance(15)) fl ^= 1u << (r.next() % 2);
    for (uint32_t bit : {0x100000u, 0x40000u, 0x20000u, 0x200u, 0x400000u, 0x4000u, 0x10u, 0x20u, 0x40u, 0x80u,
                         0x100u, 0x800000u})
      if (r.chance(15)) fl ^= bit;
    m0.maxSlope = r.chance(80) ? 0.785398f : r.f(2.0f);
    m0.pubHasSides = r.chance(70) ? 1 : 0;
    m0.pubFound = r.chance(70) ? 1 : 0;
    m0.pubValidC = r.chance(50) ? 1 : 0;
    for (Vec3& sd : m0.pubSides) sd = r.chance(5) ? r.v(1.0f) : r.chance(50) ? Vec3{0, 1, 0} : r.unit();
    m0.pubNormal = r.chance(50) ? Vec3{0, 1, 0} : r.unit();
    m0.pubNormalC = r.chance(30) ? Vec3{0, 1, 0} : r.unit();
    m0.pubPoint = r.near(m0.position, 0.5f);
    m0.pubPointC = r.near(m0.pubPoint, 2.0f);
    if (r.chance(10)) fl ^= 0x2000000u;
    if (r.chance(10)) fl |= 0x4000000u;
    m0.flags = fl;
    m0.flags2 = r.chance(90) ? m0.flags2 & ~0x20000000u : m0.flags2 | 0x20000000u;
    m0.flags2 = r.chance(20) ? m0.flags2 | 0x10000u : m0.flags2 & ~0x10000u;
    m0.bodyOff = r.chance(90) ? 0 : uint8_t(r.next() | 1);
    if (g_s.crawl) {
      m0.actorDelta = r.chance(10) ? r.v(1.0f) : r.near({0, 0, 0}, 0.3f);
      m0.pub178 = r.chance(50) ? Vec3{0, 0, 0} : r.near({0, 0, 0}, 0.1f);
      m0.velocity = r.chance(10) ? r.v(5.0f) : r.near({0, 0, 0}, 3.0f);
      m0.pubMoveTime = r.chance(80) ? 1.0f / 30 : r.f(0.1f);
    }
    std::memcpy(g_mover, &m0, sizeof m0);
    wr(g_mover, 0, (void*)g_mvtbl);
    for (int k = 0; k < 6; ++k) g_s.casts.push_back(hits(r, m0.position, m0.up, 40, 0));
    for (int k = 0; k < 4; ++k) g_s.rays.push_back(hits(r, m0.position, m0.up, 30, 15));
    for (int k = 0; k < 4; ++k) g_s.sweeps.push_back(hits(r, m0.position, m0.up, 50, 0));
    for (int k = 0; k < 3; ++k) g_s.reused.push_back(hits(r, m0.position, m0.up, 30, 0));
    for (int k = 0; k < 4; ++k) g_s.async.push_back(hits(r, m0.position, m0.up, 40, 0));
    for (int k = 0; k < 4; ++k) g_s.crawls.push_back(hits(r, m0.position, m0.up, 30, 10));

    // The history: last frame's capsule, mostly this frame's shape and up.
    BodyHistory h0;
    for (size_t o = 0; o < sizeof h0; ++o) ((uint8_t*)&h0)[o] = uint8_t(r.next());
    const bool sameShape = r.chance(40), sameUp = r.chance(50);
    const Vec3 u = m0.up;
    h0.up = sameUp ? (r.chance(80) ? u : r.near(u, 0.0008f)) : (r.chance(70) ? r.near(u, 0.5f) : r.unit());
    h0.offset = sameShape ? c.offset : r.chance(50) ? c.offset : r.near(c.offset, 0.2f);
    h0.worldOffset = sameShape ? c.worldOffset : uint8_t(r.next() & 1);
    const Vec3 lo = c.localEnds ? Vec3{0, 0, 0} : Vec3{u.x * c.lowHeight, u.y * c.lowHeight, u.z * c.lowHeight};
    const Vec3 hi = c.localEnds ? Vec3{0, 0, 0} : Vec3{u.x * c.highHeight, u.y * c.highHeight, u.z * c.highHeight};
    h0.low = sameShape ? lo : r.near(lo, 0.3f);
    h0.high = sameShape ? hi : r.near(hi, 0.3f);
    h0.radius = sameShape || r.chance(50) ? c.radius : r.uni(0.05f, 1.0f);
    h0.frozen = r.chance(5) ? uint8_t(r.next() | 1) : 0;
    std::memcpy(g_hist, &h0, sizeof h0);

    BodyProc& q = *(BodyProc*)g_body;
    q.castResult = 0;
    q.steps = r.chance(80) ? 0 : uint32_t(r.next() % 4);
    if (r.chance(50)) {
      // the async cast of last frame from near this frame's low ends
      q.reuse = r.chance(80) ? 1 : 0;
      const Vec3 lo2 = {m0.position.x + lo.x, m0.position.y + lo.y, m0.position.z + lo.z};
      const Vec3 lt = {m0.queued.x + lo.x, m0.queued.y + lo.y, m0.queued.z + lo.z};
      q.reuseFrom = r.near(lo2, c.radius * 0.2f);
      q.reuseTo = r.near(lt, c.radius * 0.2f);
    }
    BodyCrawl& k = *(BodyCrawl*)g_body;
    if (g_s.crawl) {
      auto shape = [&](float* s) {
        s[0] = r.chance(80) ? r.uni(0.1f, 0.6f) : r.f(1.0f);
        s[1] = r.chance(80) ? r.uni(0.8f, 1.6f) : r.f(2.0f);
        s[2] = r.chance(80) ? r.uni(0.1f, 0.5f) : r.f(1.0f);
        s[3] = r.chance(50) ? 0.0f : r.chance(80) ? r.uni(-0.3f, 0.3f) : r.f(1.0f);
      };
      for (float* s : k.shapes) shape(s);
      if (r.chance(10)) std::memcpy(k.shapes[1], k.shapes[2], sizeof k.shapes[1]);
      shape(k.from);
      shape(k.blend);
      k.crawlResult[0] = k.crawlResult[1] = 0;
      k.cache = (uint64_t)g_cache;
      k.timer = r.chance(50) ? 0.0f : r.chance(80) ? r.uni(0.0f, 0.8f) : r.f(1.0f);
      k.savedHigh = r.chance(70) ? c.highHeight : r.f(2.0f);
      k.savedLow = r.chance(70) ? c.lowHeight : r.f(2.0f);
      k.savedRadius = r.chance(70) ? c.radius : r.f(1.0f);
      k.crawlFlags = r.chance(80) ? uint32_t(r.next() & 7) : uint32_t(r.next());
      wr(g_cache, 0x298, (void*)g_hunter);
      const float maxAngle = r.chance(45) ? 90.0f : r.chance(80) ? 40.0f : r.f(100.0f);
      ((wallcorner::Hunter*)g_hunter)->maxAngleDeg = maxAngle;
      for (wallcorner::Record& e : g_records) {
        for (size_t o = 0; o < sizeof e; ++o) ((uint8_t*)&e)[o] = uint8_t(r.next());
        e.valid = r.chance(70) ? 1 : 0;
        e.sameSide = r.chance(30) ? uint8_t(r.next() | 1) : 0;
        e.point = r.chance(5) ? r.v(500.0f) : r.near(m0.queued, 0.9f);
        e.angle = r.chance(10) ? maxAngle * __builtin_bit_cast(float, 0x3c8efa35u)
                  : r.chance(90) ? r.uni(0.0f, 3.0f)
                                 : r.f(3.0f);
      }
    }
    BodyCrawl pb;
    std::memcpy(&pb, g_body, sizeof pb);
    const size_t size = g_s.crawl ? sizeof(BodyCrawl) : sizeof(BodyProc);
    MoverStandard pm = m0;
    BodyHistory ph = h0;
    PortWorld pw;
    pw.m = &pm;
    pw.h = &ph;

    g_olog = {};
    g_oc = {};
    const uint64_t async = r.next() & 1;
    ((MSABI void (*)(void*, uint64_t))RVA(g_s.crawl ? 0x1530b40 : 0x35235b0))(g_body, async);
    if (g_s.crawl)
      BodyBegin(pb, async, pw);
    else
      BodyBegin(static_cast<BodyProc&>(pb), async, pw);
    const size_t issued = g_olog.calls.size();
    ((MSABI void (*)(void*, float))RVA(0x3524970))(g_body, g_s.dt);
    if (g_s.crawl)
      BodyCollect(pb, g_s.dt, pw);
    else
      BodyCollect(static_cast<BodyProc&>(pb), g_s.dt, pw);
    q.castResult = g_oc.number((const void*)q.castResult);
    if (g_s.crawl)
      for (uint64_t& cr : k.crawlResult) cr = g_oc.number((const void*)cr);

    frozen += h0.frozen != 0;
    crawls += g_s.crawl;
    pulled += g_s.crawl && std::memcmp(g_mover + 0x11c, &m0.queued, sizeof m0.queued);
    for (size_t k = 0; k < g_olog.calls.size(); ++k) {
      const int kind = g_olog.calls[k].kind;
      requests += kind == kReqInit;
      cast += kind == kCast;
      pushed += kind == kOverlap;
      rays += kind == kRay;
      sweeps += kind == kSweep || kind == kISweep;
      icasts += kind == kICast;
      reused += kind == kResult;
      sorts += kind == kSort;
      resolves += kind == kResolve;
      crawlCasts += kind == kCrawlCast || kind == kICrawlCast;
      records += kind == kRecord;
      slides += k >= issued && kind == kReqInit;
    }
    contacts += *(const uint8_t*)(g_mover + 0x1a8) != m0.f1a8;
    bent += pb.target.x != pm.queued.x || pb.target.y != pm.queued.y || pb.target.z != pm.queued.z;
    if (g_olog.calls == pw.log.calls && !std::memcmp(g_body + 0x50, (uint8_t*)&pb + 0x50, size - 0x50) &&
        !std::memcmp(g_mover + 8, (uint8_t*)&pm + 8, sizeof pm - 8) && !std::memcmp(g_hist, &ph, sizeof ph))
      continue;
    if (++bad > 20) continue;
    std::fprintf(stderr, "case %ld: calls %zu/%zu (issue %zu), rounds %d, world %d/%d, local %d, same shape %d up %d\n",
                 i, g_olog.calls.size(), pw.log.calls.size(), issued, c.rounds, c.worldOffset != 0,
                 h0.worldOffset != 0, c.localEnds != 0, sameShape, sameUp);
    std::fprintf(stderr, "  flags %08x flags2 %08x dt %g push %g resolver %d fwd %d paused %d crawl %d async %d\n",
                 m0.flags, m0.flags2, g_s.dt, c.pushSpeed, g_s.resolver, g_s.forward, g_s.paused, g_s.crawl,
                 int(async));
    dump_diff("body", g_body + 0x50, (uint8_t*)&pb + 0x50, size - 0x50);
    dump_diff("mover", g_mover + 8, (uint8_t*)&pm + 8, sizeof pm - 8);
    dump_diff("history", g_hist, (uint8_t*)&ph, sizeof ph);
    for (size_t k = 0; k < g_olog.calls.size() && k < pw.log.calls.size(); ++k)
      if (!(g_olog.calls[k] == pw.log.calls[k])) {
        Log a, b;
        a.calls.assign(g_olog.calls.begin() + (k ? k - 1 : 0), g_olog.calls.begin() + k + 1);
        b.calls.assign(pw.log.calls.begin() + (k ? k - 1 : 0), pw.log.calls.begin() + k + 1);
        std::fprintf(stderr, "  first differing call %zu (and the one before)\n", k);
        dump_log("orig", a), dump_log("port", b);
        break;
      }
  }
  std::printf("body_oracle: %ld cases, %ld requests, %ld overlaps, %ld frozen histories, %ld slope rays, %ld targets "
              "bent, %ld capsule casts, %ld async casts, %ld sphere sweeps, %ld taken over, %ld slide casts, %ld "
              "sorts, %ld resolves, %ld contacts; %ld crawl cases, %ld crawl casts, %ld corner records, %ld pulled; "
              "%ld mismatches\n",
              n, requests, pushed, frozen, rays, bent, cast, icasts, sweeps, reused, slides, sorts, resolves,
              contacts, crawls, crawlCasts, records, pulled, bad);
  return bad ? 1 : 0;
}
