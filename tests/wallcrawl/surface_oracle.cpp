// Oracle test of port/wallcrawl/surface.cpp: runs the original MoveProcessorGroundWallCrawl vf0 tail 0x152d710,
// IssueProbes 0x152db90, collect 0x152e1b0 and the cylinder normal 0x152e590 from Spider-Man2.exe (mapped at
// 0x140000000) with the math leaves real (BasisFromDirectionPos, AngleBetween, 0x10bace0) and every engine call
// patched to a recorder answering from the step's answers; the port answers from the same answers. Each case
// runs a random sequence of steps on one processor. Compared after every step: the ordered call logs with
// their arguments, the processor +0x150..+0x780 and the mover normal +0x600. Needs the game files.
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
#include <unordered_map>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallcrawl_surface.h"

using namespace msm2;
using namespace msm2::wallcrawl;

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
  if (s[0] != 0xe8 && s[0] != 0xe9) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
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
  float f(float scale) {
    switch (next() % 60) {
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
  Vec3 dir() {
    if (chance(4)) return v(1.0f);
    if (chance(10)) {
      Vec3 a{0, 0, 0};
      (&a.x)[next() % 3] = chance(50) ? 1.0f : -1.0f;
      return a;
    }
    return unit();
  }
};

#define KINDS(X) X(Init) X(ExclPhys) X(ExclActor) X(Ray) X(End) X(Result) X(Closest) X(Advance) X(Point)
#define ENUM(n) k##n,
#define NAME(n) #n,
enum { KINDS(ENUM) };
const char* kNames[] = {KINDS(NAME)};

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

// Answers of one step.
struct Ans {
  bool active;
  uint32_t flags;
  Vec3 moverPos, moverUp;
  Vec3 fwd, actorPos;
  float maxDeg;
  std::unordered_map<uint32_t, RayHit> results;
  bool cylinder;
  Mat4 cm;
  Vec3 closest;
  float closestT;
  float adv[8];
  Vec3 point[8];
  uint32_t nextHandle;
};

Ans g_a;
Log g_olog;
int g_oAdv, g_oPoint;

alignas(16) uint8_t g_P[0x780];       // original processor
alignas(16) uint8_t g_mover[0x800];   // original mover
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_hmm[0x1000];    // HeroMoverManager
alignas(16) uint8_t g_phys[0x400];    // PhysicsComponent
alignas(16) uint8_t g_shape[0x100];   // cylinder entity
void* g_shapeRef = g_shape;
Vec3 g_apos;

MSABI void* o_mover(void* p) {
  if (p != g_P) std::abort();
  return g_mover;
}
MSABI void* o_init(uint8_t* req, uint32_t n) {
  std::memset(req, 0xff, 0x20);
  g_olog.add(kInit, W(n));
  return req;
}
MSABI void* o_phys(void* p) {
  if (p != g_P) std::abort();
  return g_phys + 0x3bc;
}
MSABI void o_exclphys(void*, void* x) { g_olog.add(kExclPhys, W(uint32_t(x == g_phys + 0x3bc))); }
MSABI void o_exclactor(void*, void* a) { g_olog.add(kExclActor, W(uint32_t(a == g_actor))); }
MSABI void* o_hmm(void*, void* ci) {
  if ((uint64_t)ci != RVA(0xb221c40)) std::abort();
  return g_hmm;
}
MSABI Vec3* o_actorpos(void* p) {
  if (p != g_P) std::abort();
  g_apos = g_a.actorPos;
  return &g_apos;
}
MSABI void o_print() {}
MSABI uint32_t* o_ray(void*, uint32_t* out, uint8_t* req, const Vec3* from, const Vec3* to, uint64_t b5, uint64_t b6,
                      void*) {
  g_olog.add(kRay, W(*from, *to, uint32_t(b5 & 0xff), uint32_t(b6 & 0xff), uint32_t(req[0x14])));
  *out = g_a.nextHandle;
  g_a.nextHandle = g_a.nextHandle * 1664525u + 1013904223u;
  return out;
}
MSABI void o_end(void*) { g_olog.add(kEnd); }
MSABI float o_maxang(void* a) {
  if (a != g_actor) std::abort();
  return g_a.maxDeg;
}
MSABI void* o_result(const uint32_t* h) {
  g_olog.add(kResult, W(*h));
  auto it = g_a.results.find(*h);
  return it == g_a.results.end() ? nullptr : (void*)&it->second;
}
MSABI Vec3* o_hitpos(RayHit* r, uint64_t) { return &r->pos; }
MSABI Vec3* o_hitnormal(RayHit* r, uint64_t) { return &r->normal; }
MSABI uint32_t o_hitflags(RayHit* r, uint64_t) { return r->flags; }
MSABI void* o_resolve(const uint32_t* h) {
  if (h != (const uint32_t*)(g_P + 0x750)) std::abort();
  return g_a.cylinder ? (void*)&g_shapeRef : nullptr;
}
MSABI Vec3* o_closest(void* s, Vec3* out, const Vec3* p, float* t, uint64_t a5, uint64_t a6) {
  if (s != g_shape) std::abort();
  g_olog.add(kClosest, W(*p, fb(*t), uint32_t(a5), uint32_t(a6)));
  *out = g_a.closest;
  *t = g_a.closestT;
  return out;
}
MSABI float o_advance(void* c, float t, float d, uint64_t r9, uint64_t s5) {
  if (c != g_shape + 0x80) std::abort();
  g_olog.add(kAdvance, W(fb(t), fb(d), uint32_t(r9), uint32_t(s5)));
  return g_a.adv[g_oAdv++ & 7];
}
MSABI Vec3* o_point(void* c, Vec3* out, float t) {
  if (c != g_shape + 0x80) std::abort();
  g_olog.add(kPoint, W(fb(t)));
  *out = g_a.point[g_oPoint++ & 7];
  return out;
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      {0x152d719, (void*)&stub_void},   {0x152dbf7, (void*)&o_mover},    {0x152dc22, (void*)&o_init},
      {0x152dc2f, (void*)&o_phys},      {0x152dc3b, (void*)&o_exclphys}, {0x152dc47, (void*)&o_exclactor},
      {0x152dc69, (void*)&o_hmm},       {0x152dc74, (void*)&o_hmm},      {0x152dcfe, (void*)&o_actorpos},
      {0x152dd63, (void*)&o_print},     {0x152dd99, (void*)&o_print},    {0x152ddcf, (void*)&o_print},
      {0x152de05, (void*)&o_print},     {0x152de44, (void*)&o_print},    {0x152e07a, (void*)&o_ray},
      {0x152e0b1, (void*)&o_ray},       {0x152e0e7, (void*)&o_ray},      {0x152e14a, (void*)&o_end},
      {0x152e1bd, (void*)&o_mover},     {0x152e264, (void*)&o_maxang},   {0x152e2ab, (void*)&o_result},
      {0x152e2b6, (void*)&o_result},    {0x152e2c2, (void*)&o_result},   {0x152e2e4, (void*)&o_hitpos},
      {0x152e30f, (void*)&o_hitnormal}, {0x152e36f, (void*)&o_hitnormal}, {0x152e3a3, (void*)&o_hitnormal},
      {0x152e332, (void*)&o_hitflags},  {0x152e4e1, (void*)&o_mover},    {0x152e5ab, (void*)&o_resolve},
      {0x152e654, (void*)&o_mover},     {0x152e6a3, (void*)&o_closest},  {0x152e715, (void*)&o_advance},
      {0x152e739, (void*)&o_advance},   {0x152e752, (void*)&o_point},    {0x152e7cc, (void*)&o_point},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
}

struct PortWorld final : SurfaceWorld {
  const Ans& a;
  uint8_t* mover;
  Log log;
  uint32_t next;
  int adv = 0, point = 0;
  PortWorld(const Ans& a, uint8_t* m) : a(a), mover(m), next(a.nextHandle) {}
  template <class T>
  T rd(size_t off) {
    T v;
    std::memcpy(&v, mover + off, sizeof v);
    return v;
  }
  bool MoverActive() override { return mover[0x150] != 0; }
  uint32_t MoverFlags() override { return mover[0x154]; }
  Vec3 MoverPos() override { return rd<Vec3>(0x2ac); }
  Vec3 MoverUp() override { return rd<Vec3>(0x60c); }
  Vec3 MoverNormal() override { return rd<Vec3>(0x600); }
  void SetMoverNormal(const Vec3& n) override { std::memcpy(mover + 0x600, &n, 12); }
  void RayBegin() override {
    log.add(kInit, W(0x10u));
    log.add(kExclPhys, W(1u));
    log.add(kExclActor, W(1u));
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    log.add(kRay, W(from, to, 0u, 1u, 0xfeu));
    uint32_t h = next;
    next = next * 1664525u + 1013904223u;
    return h;
  }
  void RayEnd() override { log.add(kEnd); }
  const RayHit* Result(uint32_t h) override {
    log.add(kResult, W(h));
    auto it = a.results.find(h);
    return it == a.results.end() ? nullptr : &it->second;
  }
  Vec3 MoverForward() override { return a.fwd; }
  Vec3 ActorPosition() override { return a.actorPos; }
  float MaxAngleDeg() override { return a.maxDeg; }
  const void* Cylinder(uint32_t) override { return a.cylinder ? g_shape : nullptr; }
  Vec3 CurveClosest(const void*, const Vec3& p, float* t) override {
    log.add(kClosest, W(p, fb(*t), 0u, 8u));
    *t = a.closestT;
    return a.closest;
  }
  float CurveAdvance(const void*, float t, float d) override {
    log.add(kAdvance, W(fb(t), fb(d), 0u, 0u));
    return a.adv[adv++ & 7];
  }
  Vec3 CurvePoint(const void*, float t) override {
    log.add(kPoint, W(fb(t)));
    return a.point[point++ & 7];
  }
  Mat4 CurveMatrix(const void*) override { return a.cm; }
};

void make_ans(Rng& r, Ans& a, const uint8_t* P) {
  a.active = !r.chance(10);
  a.flags = r.chance(10) ? uint32_t(r.next() & 0xff) : uint32_t(r.next() & 0xfb);
  a.moverPos = r.v(50.0f);
  a.moverUp = r.dir();
  a.fwd = r.dir();
  a.actorPos = r.v(50.0f);
  a.maxDeg = r.chance(70) ? 40.0f : r.f(90.0f);
  a.results.clear();
  // Results for the handles in the slots (last frame's issue), some with the up normal or near it.
  for (int k = 0; k < 24; k++)
    for (int j = 0; j < 3; j++) {
      uint32_t h;
      std::memcpy(&h, P + 0x150 + 0x18 * k + 4 * j, 4);
      if (!r.chance(45)) continue;
      RayHit hit;
      hit.pos = r.v(50.0f);
      Vec3 up;
      std::memcpy(&up, P + 0x760, 12);
      switch (r.next() % 4) {
        case 0: hit.normal = up; break;
        case 1: hit.normal = {up.x + r.uni(-0.3f, 0.3f), up.y + r.uni(-0.3f, 0.3f), up.z + r.uni(-0.3f, 0.3f)}; break;
        default: hit.normal = r.dir(); break;
      }
      hit.flags = uint32_t(r.next()) | (r.chance(70) ? 0x200u : 0u);
      a.results[h] = hit;
    }
  a.cylinder = r.chance(25);
  for (auto& row : a.cm.r) row = {r.f(2.0f), r.f(2.0f), r.f(2.0f), r.f(2.0f)};
  if (r.chance(70)) {
    a.cm.r[0].w = a.cm.r[1].w = a.cm.r[2].w = 0, a.cm.r[3].w = 1;
  }
  a.closest = r.v(50.0f);
  a.closestT = r.f(1.0f);
  for (auto& t : a.adv) t = r.f(1.0f);
  for (auto& p : a.point) {
    p = r.v(10.0f);
    // Two NaN components with different payloads: the sum orders of the curve points show.
    if (r.chance(4)) {
      int k = int(r.next() % 3);
      (&p.x)[k] = __builtin_bit_cast(float, 0x7fc00000u | uint32_t(r.next() & 0x3fffff));
      (&p.x)[(k + 1) % 3] = __builtin_bit_cast(float, 0xffc00000u | uint32_t(r.next() & 0x3fffff));
    }
  }
  if (r.chance(3)) a.cm.r[r.next() % 3].x = __builtin_bit_cast(float, 0x7fc00000u | uint32_t(r.next() & 0x3fffff));
  a.nextHandle = uint32_t(r.next());
  // Max angle exactly at one hit's angle to up: float(deg * k) == AngleBetween(normal, up).
  if (r.chance(8) && !a.results.empty()) {
    Vec3 up;
    std::memcpy(&up, P + 0x760, 12);
    auto it = a.results.begin();
    std::advance(it, r.next() % a.results.size());
    const float k = FloatFromBits(0x3c8efa35), ang = AngleBetween(it->second.normal, up);
    float deg = ang / k;
    for (int s = 0; s < 64 && float(sf(deg) * k) != ang; s++)
      deg = std::nextafter(deg, float(sf(deg) * k) < ang ? INFINITY : -INFINITY);
    if (float(sf(deg) * k) == ang) a.maxDeg = deg;
  }
}

// Mover normal exactly 0.01 (or one ulp around it) from the normal the collect is about to write.
void bias_normal(Rng& r, const Ans& a, const SurfaceProc& ps, uint8_t* mover) {
  SurfaceProc tmp = ps;
  alignas(16) uint8_t m[0x800];
  std::memcpy(m, mover, sizeof m);
  Vec3 sentinel{1e30f, 1e30f, 1e30f};
  std::memcpy(m + 0x600, &sentinel, 12);
  struct Quiet final : SurfaceWorld {
    const Ans& a;
    uint8_t* m;
    Quiet(const Ans& a, uint8_t* m) : a(a), m(m) {}
    bool MoverActive() override { return m[0x150] != 0; }
    uint32_t MoverFlags() override { return m[0x154]; }
    Vec3 MoverPos() override { Vec3 v; std::memcpy(&v, m + 0x2ac, 12); return v; }
    Vec3 MoverUp() override { Vec3 v; std::memcpy(&v, m + 0x60c, 12); return v; }
    Vec3 MoverNormal() override { Vec3 v; std::memcpy(&v, m + 0x600, 12); return v; }
    void SetMoverNormal(const Vec3& n) override { std::memcpy(m + 0x600, &n, 12); }
    void RayBegin() override {}
    uint32_t Ray(const Vec3&, const Vec3&) override { return 0; }
    void RayEnd() override {}
    const RayHit* Result(uint32_t h) override {
      auto it = a.results.find(h);
      return it == a.results.end() ? nullptr : &it->second;
    }
    Vec3 MoverForward() override { return a.fwd; }
    Vec3 ActorPosition() override { return a.actorPos; }
    float MaxAngleDeg() override { return a.maxDeg; }
    const void* Cylinder(uint32_t) override { return a.cylinder ? g_shape : nullptr; }
    Vec3 CurveClosest(const void*, const Vec3&, float* t) override { *t = a.closestT; return a.closest; }
    float CurveAdvance(const void*, float, float) override { return 0; }
    Vec3 CurvePoint(const void*, float) override { return {}; }
    Mat4 CurveMatrix(const void*) override { return a.cm; }
  } q(a, m);
  if (a.cylinder) return;
  SurfaceCollect(tmp, q);
  Vec3 n;
  std::memcpy(&n, m + 0x600, 12);
  if (n.x == 1e30f) return;
  const float eps = FloatFromBits(0x3c23d70a);
  Vec3 o = n;
  for (int c = 0; c < 3; c++) {
    float& oc = (&o.x)[c];
    float nc = (&n.x)[c];
    oc = nc + (r.chance(50) ? eps : -eps);
    for (int s = 0; s < 8 && std::fabs(oc - nc) != eps; s++)
      oc = std::nextafter(oc, std::fabs(oc - nc) < eps ? (oc > nc ? INFINITY : -INFINITY) : nc);
    int u = int(r.next() % 3) - 1;
    if (u) oc = std::nextafter(oc, u > 0 ? INFINITY : -INFINITY);
  }
  std::memcpy(mover + 0x600, &o, 12);
}

void apply(const Ans& a) {
  g_mover[0x150] = a.active;
  g_mover[0x154] = uint8_t(a.flags);
  std::memcpy(g_mover + 0x2ac, &a.moverPos, 12);
  std::memcpy(g_mover + 0x60c, &a.moverUp, 12);
  std::memcpy(g_hmm + 0xea0, &a.fwd, 12);
  std::memcpy(g_shape, &a.cm, sizeof a.cm);
  g_shape[0x5f] = 4;
}

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

const char* kSteps[] = {"reset", "issue", "collect", "cylinder"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, stepCount[4] = {}, issued = 0, normals = 0, cylNormals = 0, validHits = 0;
  alignas(16) uint8_t pm[0x800];
  SurfaceProc ps;
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0x150; k < 0x780; k += 4) *(uint32_t*)(g_P + k) = uint32_t(r.next());
    // Readable state: finite-ish reference up and position, flags mostly clear.
    Vec3 up = r.dir(), pos = r.v(50.0f);
    std::memcpy(g_P + 0x760, &up, 12);
    std::memcpy(g_P + 0x50, &pos, 12);
    g_P[0x778] = r.chance(85) ? 0 : uint8_t(r.next());
    g_P[0x779] = r.chance(50) ? 0 : uint8_t(r.next());
    void* actor = g_actor;
    std::memcpy(g_P + 0x10, &actor, 8);
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 1 : 0;
    for (size_t k = 0; k < 0x800; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    Vec3 n0 = r.chance(30) ? up : r.dir();
    std::memcpy(g_mover + 0x600, &n0, 12);
    std::memcpy(&ps, g_P + 0x150, sizeof ps);
    std::memcpy(pm, g_mover, 0x800);

    std::vector<int> plan;
    int frames = 1 + int(r.next() % 4);
    if (r.chance(10)) plan.push_back(0);
    for (int f = 0; f < frames; f++) plan.push_back(1), plan.push_back(2);
    if (r.chance(15)) plan.push_back(3);

    for (int st : plan) {
      make_ans(r, g_a, g_P);
      apply(g_a);
      std::memcpy(pm + 0x150, g_mover + 0x150, 8);
      std::memcpy(pm + 0x2ac, g_mover + 0x2ac, 12);
      std::memcpy(pm + 0x60c, g_mover + 0x60c, 12);
      if (st == 2 && r.chance(10)) {
        bias_normal(r, g_a, ps, g_mover);
        std::memcpy(pm + 0x600, g_mover + 0x600, 12);
      }
      PortWorld pw(g_a, pm);
      g_olog.calls.clear();
      g_oAdv = g_oPoint = 0;
      Vec3 before;
      std::memcpy(&before, g_mover + 0x600, 12);
      bool o = false, p = false;
      switch (st) {
        case 0:
          ((MSABI void (*)(void*))RVA(0x152d710))(g_P);
          SurfaceReset(ps);
          break;
        case 1:
          ((MSABI void (*)(void*))RVA(0x152db90))(g_P);
          SurfaceIssue(ps, pos, pw);
          break;
        case 2:
          ((MSABI void (*)(void*, float))RVA(0x152e1b0))(g_P, 0.016f);
          SurfaceCollect(ps, pw);
          break;
        case 3:
          o = ((MSABI bool (*)(void*))RVA(0x152e590))(g_P);
          p = SurfaceCylinder(ps, pw);
          break;
      }
      ++steps, ++stepCount[st];
      bool same = o == p && g_olog.calls == pw.log.calls && !std::memcmp(g_P + 0x150, &ps, sizeof ps) &&
                  !std::memcmp(g_mover + 0x600, pm + 0x600, 12);
      if (st == 1 && pw.log.calls.size() > 3) ++issued;
      if (std::memcmp(g_mover + 0x600, &before, 12)) (g_P[0x750] && g_a.cylinder ? ++cylNormals : ++normals);
      if (st == 2)
        for (int k = 0; k < 24; k++) validHits += ps.hits[k].valid != 0;
      if (!same) {
        ++bad;
        std::fprintf(stderr, "case %ld step %s: ret %d/%d, calls %zu/%zu\n", i, kSteps[st], o, p,
                     g_olog.calls.size(), pw.log.calls.size());
        const uint8_t* q = (const uint8_t*)&ps;
        for (size_t k = 0; k < sizeof ps; k += 4)
          if (std::memcmp(g_P + 0x150 + k, q + k, 4))
            std::fprintf(stderr, "  proc +0x%03zx orig %08x port %08x\n", 0x150 + k, *(uint32_t*)(g_P + 0x150 + k),
                         *(const uint32_t*)(q + k));
        for (size_t k = 0x600; k < 0x60c; k += 4)
          if (std::memcmp(g_mover + k, pm + k, 4))
            std::fprintf(stderr, "  mover +0x%03zx orig %08x port %08x\n", k, *(uint32_t*)(g_mover + k),
                         *(uint32_t*)(pm + k));
        if (!(g_olog.calls == pw.log.calls)) dump_log("orig", g_olog), dump_log("port", pw.log);
        std::memcpy(&ps, g_P + 0x150, sizeof ps);
        std::memcpy(pm + 0x600, g_mover + 0x600, 12);
      }
    }
  }
  std::printf("wallcrawl_surface_oracle: %ld cases, %ld steps (reset %ld, issue %ld, collect %ld, cylinder %ld), "
              "%ld issues, %ld valid hits, %ld normal updates, %ld cylinder normals, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[1], stepCount[2], stepCount[3], issued, validHits, normals,
              cylNormals, bad);
  return bad ? 1 : 0;
}
