// Oracle test of port/mover/body.cpp: runs MoveProcessorBodyStandard vf10 0x35235b0 with the capsule morph 0x3526940
// and vf16 0x3524b30 (0x3525b30, 0x3522bb0, 0x3522e10, 0x3526300, 0x3526400, 0x3513c10, vf15 0x3524b00,
// ClosestOnSegment 0x30d4560, AngleBetween 0x31272c0, AngleBetweenUnnorm 0x3127300, Cos 0x3126af0, RotateAxisAngle
// 0x3129160 and ucrtbase real) from Spider-Man2.exe on random capsules and moves, and the port on the same. Patched to
// recorders answering from the case's script: the mover and history lookups, the actor transform, the request calls,
// the collision queries and their results, ClassInfo_IsA. Compared: the logs, the processor +0x50..+0xd0 (results as
// their script index), the mover and the history. Needs the game files.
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

enum { kReqInit, kReqOwner, kReqActor, kReqFilter2, kReqDone, kReqEnd, kOverlap, kCast, kIsA, kRay, kSweep, kICast,
       kISweep, kReady, kValid, kResult };
const char* kNames[] = {"ReqInit", "ReqOwner", "ReqActor", "ReqFilter2", "ReqDone", "ReqEnd", "Overlap", "Cast",
                        "IsA", "Ray", "Sweep", "ICast", "ISweep", "Ready", "Valid", "Result"};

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

// The case's answers, used in call order by both sides.
struct Script {
  Mat4 xform;
  bool standard;
  std::vector<int> overlapHit;       // 0 miss, else hit
  std::vector<Vec3> overlapOffset;   // closest point = query + offset (or the raw value)
  std::vector<bool> overlapRaw;
  std::vector<int> castHit;
  std::vector<float> castFraction;
  bool rayHit;
  int rayCount;
  Vec3 rayNormal;
  bool sweepHit, ready, valid, paused, forward;
  Vec3 row;
  float scale;
  uint32_t handle;
};
Script g_s;

// One side's cursor into the script.
struct Cursor {
  size_t overlap = 0, cast = 0;
  Vec3 points[64];
  float fractions[64];
  int npoints = 0, nfractions = 0;
  // Ray, sweep and taken-over results: 1000 + kind.
  static constexpr uint64_t kRayResult = 1001, kSweepResult = 1002, kReusedResult = 1003;
  uint64_t overlapAt(const Vec3& p) {
    const size_t k = overlap++ % g_s.overlapHit.size();
    if (!g_s.overlapHit[k]) return 0;
    const Vec3& o = g_s.overlapOffset[k];
    points[npoints] = g_s.overlapRaw[k] ? o : Vec3{p.x + o.x, p.y + o.y, p.z + o.z};
    return uint64_t(++npoints);
  }
  uint64_t castNext() {
    const size_t k = cast++ % g_s.castHit.size();
    if (!g_s.castHit[k]) return 0;
    fractions[nfractions] = g_s.castFraction[k];
    return uint64_t(++nfractions);
  }
};

Log g_olog;
Cursor g_oc;

alignas(16) uint8_t g_body[0x100];
alignas(16) uint8_t g_mover[0x780];
alignas(16) uint8_t g_hist[0x100];
alignas(16) uint8_t g_actor[0x10];
alignas(16) uint8_t g_actorobj[0x80];  // [actor]: forward row +0x20, scale +0x78
alignas(16) uint8_t g_classinfo[0x10];
uint8_t g_owner;
void* g_btbl[20];
void* g_mvtbl[12];
struct FakeResult {
  uint64_t index;
};
FakeResult g_ores[128];
int g_nores;

FakeResult* oresult(uint64_t r) {
  if (!r) return nullptr;
  g_ores[g_nores].index = r;
  return &g_ores[g_nores++];
}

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
MSABI void o_reqowner(void*, void* o) { g_olog.add(kReqOwner, W(uint32_t(o == &g_owner))); }
MSABI void o_reqactor(void*, void* a) { g_olog.add(kReqActor, W(uint32_t(a == g_actor))); }
MSABI void o_reqfilter2(uint8_t* req, uint32_t f, uint64_t one) {
  g_olog.add(kReqFilter2, W(f, uint32_t(one & 0xff), uint32_t(req[0x14])));
}
MSABI void o_vf14(void* p, void*) {
  if (p != g_body) std::abort();
  g_olog.add(kReqDone);
}
MSABI void o_reqend(void*) { g_olog.add(kReqEnd); }
MSABI void* o_overlap(void*, void*, const Vec3* p, float radius, void*) {
  g_olog.add(kOverlap, W(*p, fb(radius)));
  return oresult(g_oc.overlapAt(*p));
}
MSABI Vec3* o_hitpos(FakeResult* r, int i) {
  if (i) std::abort();
  return &g_oc.points[r->index - 1];
}
MSABI void* o_cast(void*, void*, const Vec3* a, const Vec3* b, float radius, const Vec3* d, void*) {
  g_olog.add(kCast, W(*a, *b, fb(radius), *d));
  return oresult(g_oc.castNext());
}
MSABI float o_frac(FakeResult* r, int i) {
  if (i) std::abort();
  return g_oc.fractions[r->index - 1];
}
FakeResult g_special[3] = {{Cursor::kRayResult}, {Cursor::kSweepResult}, {Cursor::kReusedResult}};
MSABI void* o_ray(void*, void*, const Vec3* a, const Vec3* b, void*) {
  g_olog.add(kRay, W(*a, *b));
  return g_s.rayHit ? &g_special[0] : nullptr;
}
MSABI int32_t o_count(FakeResult* r) {
  if (r != &g_special[0]) std::abort();
  return g_s.rayCount;
}
struct HitRef {
  FakeResult* r;
  int i;
};
MSABI void o_hitref(HitRef* ref, FakeResult* r, int i) { *ref = {r, i}; }
MSABI Vec3* o_hitnormal(HitRef* ref) {
  if (ref->r != &g_special[0] || ref->i != 0) std::abort();
  return &g_s.rayNormal;
}
MSABI void* o_sweep(void*, void*, const Vec3* a, const Vec3* b, float radius, void*) {
  g_olog.add(kSweep, W(*a, *b, fb(radius)));
  return g_s.sweepHit ? &g_special[1] : nullptr;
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
  return g_s.ready;
}
MSABI uint64_t o_valid(const uint32_t* h) {
  g_olog.add(kValid, W(*h));
  return g_s.valid;
}
MSABI void* o_result(uint32_t* h) {
  g_olog.add(kResult, W(*h));
  *h = 0xffff;
  return &g_special[2];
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
      {0x3526d99, (void*)&o_hitpos}, {0x3526f14, (void*)&o_hitpos}, {0x352735f, (void*)&o_hitpos},
      {0x35273ad, (void*)&o_hitpos}, {0x3527621, (void*)&o_cast}, {0x3527630, (void*)&o_frac},
      {0x352779b, (void*)&o_reqend},
      // vf16 0x3524b30, vf15 0x3524b00
      {0x3524ba1, (void*)&o_mover}, {0x3524c49, (void*)&o_reqinit}, {0x3524c56, (void*)&o_owner},
      {0x3524c62, (void*)&o_reqowner}, {0x3524c6e, (void*)&o_reqactor}, {0x3524c82, (void*)&o_reqfilter2},
      {0x3524d66, (void*)&o_mover}, {0x3524ec4, (void*)&o_ray}, {0x3524b0c, (void*)&o_count},
      {0x3524eec, (void*)&o_hitref}, {0x3524ef5, (void*)&o_hitnormal}, {0x352578d, (void*)&o_ready},
      {0x352579d, (void*)&o_valid}, {0x35257c6, (void*)&o_result}, {0x35258d8, (void*)&o_icast},
      {0x352592a, (void*)&o_cast}, {0x35259d8, (void*)&o_isweep}, {0x3525a1e, (void*)&o_sweep},
      {0x3525a33, (void*)&o_reqend},
      // actor transform in 0x3522bb0, 0x3522e10, 0x3526300, 0x3526400
      {0x3522c27, (void*)&o_xform}, {0x3522e87, (void*)&o_xform}, {0x3526324, (void*)&o_xform},
      {0x3526424, (void*)&o_xform},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  g_btbl[14] = (void*)&o_vf14;
  g_btbl[15] = (void*)RVA(0x3524b00);
  g_btbl[16] = (void*)RVA(0x3524b30);
  g_mvtbl[9] = (void*)&o_ci;
}

struct PortWorld final : BodyWorld {
  Log log;
  Cursor c;
  MoverStandard* m;
  BodyHistory* h;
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
    log.add(kReqDone);
  }
  void BodyRequestEnd() override { log.add(kReqEnd); }
  uint64_t Overlap(const Vec3& p, float radius) override {
    log.add(kOverlap, W(p, fb(radius)));
    return c.overlapAt(p);
  }
  uint64_t CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kCast, W(a, b, fb(radius), d));
    return c.castNext();
  }
  Vec3 HitPos(uint64_t r) override { return c.points[r - 1]; }
  float HitFraction(uint64_t r) override { return c.fractions[r - 1]; }
  bool ActorForward(Vec3* row, float* scale) override {
    if (!g_s.forward) return false;
    *row = g_s.row;
    *scale = g_s.scale;
    return true;
  }
  bool Paused() override { return g_s.paused; }
  uint64_t Ray(const Vec3& a, const Vec3& b) override {
    log.add(kRay, W(a, b));
    return g_s.rayHit ? Cursor::kRayResult : 0;
  }
  uint64_t Sweep(const Vec3& a, const Vec3& b, float radius) override {
    log.add(kSweep, W(a, b, fb(radius)));
    return g_s.sweepHit ? Cursor::kSweepResult : 0;
  }
  uint32_t IssueCapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& d) override {
    log.add(kICast, W(a, b, fb(radius), d, 1u));
    return g_s.handle;
  }
  uint32_t IssueSweep(const Vec3& a, const Vec3& b, float radius) override {
    log.add(kISweep, W(a, b, fb(radius), 1u));
    return g_s.handle;
  }
  bool Ready(uint32_t h) override {
    log.add(kReady, W(h));
    return g_s.ready;
  }
  bool Valid(uint32_t h) override {
    log.add(kValid, W(h));
    return g_s.valid;
  }
  uint64_t Result(uint32_t& h) override {
    log.add(kResult, W(h));
    h = 0xffff;
    return Cursor::kReusedResult;
  }
  int HitCount(uint64_t r) override {
    if (r != Cursor::kRayResult) std::abort();
    return g_s.rayCount;
  }
  Vec3 HitNormal(uint64_t r, int i) override {
    if (r != Cursor::kRayResult || i) std::abort();
    return g_s.rayNormal;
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

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 200000;
  const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  long bad = 0, requests = 0, cast = 0, pushed = 0, frozen = 0, rays = 0, sweeps = 0, icasts = 0,
       reused = 0, bent = 0;
  for (long i = 0; i < n; ++i) {
    Rng r(seed * 1000003 + i);
    g_s = {};
    g_s.xform = rotation(r);
    g_s.standard = r.chance(90);
    for (int k = 0; k < 24; ++k) {
      g_s.overlapHit.push_back(r.chance(k < 4 ? 60 : 35));
      g_s.overlapRaw.push_back(r.chance(5));
      g_s.overlapOffset.push_back(r.chance(5) ? r.v(1.0f) : r.chance(5) ? Vec3{0, 0, 0} : r.near({0, 0, 0}, 0.6f));
    }
    for (int k = 0; k < 4; ++k) {
      g_s.castHit.push_back(r.chance(50));
      g_s.castFraction.push_back(r.chance(10) ? r.f(2.0f) : r.uni(-0.1f, 1.0f));
    }
    g_s.rayHit = r.chance(70);
    g_s.rayCount = r.chance(85) ? 1 + int(r.next() % 3) : 0;
    g_s.rayNormal = r.chance(5) ? r.v(1.0f) : r.chance(50) ? Vec3{0, 1, 0} : r.unit();
    g_s.sweepHit = r.chance(50);
    g_s.ready = r.chance(70);
    g_s.valid = r.chance(70);
    g_s.paused = r.chance(5);
    g_s.forward = r.chance(90);
    g_s.row = r.chance(5) ? r.v(2.0f) : r.unit();
    g_s.scale = r.chance(80) ? 1.0f : r.chance(50) ? r.uni(0.5f, 2.0f) : r.f(2.0f);
    g_s.handle = uint32_t(r.next());

    std::memset(g_body, 0, sizeof g_body);
    std::memset(g_mover, 0, sizeof g_mover);
    std::memset(g_hist, 0, sizeof g_hist);
    for (size_t o = 0x18; o < sizeof g_body; ++o) g_body[o] = uint8_t(r.next());
    wr(g_body, 0, (void*)g_btbl);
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
    c.rounds = r.chance(70) ? 5 : uint8_t(r.next() % 8);
    c.worldOffset = r.chance(50) ? 0 : uint8_t(r.next() | 1);
    c.localEnds = r.chance(70) ? 0 : uint8_t(r.next() | 1);
    m0.up = r.chance(60) ? Vec3{0, 1, 0} : r.chance(90) ? r.unit() : r.v(1.0f);
    m0.position = r.chance(5) ? r.v(500.0f) : Vec3{r.uni(-500, 500), r.uni(-50, 50), r.uni(-500, 500)};
    m0.queued = r.chance(20) ? m0.position : r.chance(30) ? r.near(m0.position, 0.003f) : r.near(m0.position, 0.5f);
    uint32_t fl = 0x03060010u;
    if (r.chance(15)) fl ^= 1u << (r.next() % 2);
    for (uint32_t bit : {0x100000u, 0x40000u, 0x20000u, 0x200u})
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
    m0.bodyOff = r.chance(90) ? 0 : uint8_t(r.next() | 1);
    std::memcpy(g_mover, &m0, sizeof m0);
    wr(g_mover, 0, (void*)g_mvtbl);

    // The history: last frame's capsule, mostly this frame's shape and up.
    BodyHistory h0;
    for (size_t o = 0; o < sizeof h0; ++o) ((uint8_t*)&h0)[o] = uint8_t(r.next());
    std::memset(&h0, 0, offsetof(BodyHistory, up));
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

    BodyProc pb;
    std::memcpy(&pb, g_body, sizeof pb);
    MoverStandard pm = m0;
    BodyHistory ph = h0;
    PortWorld pw;
    pw.m = &pm;
    pw.h = &ph;

    g_olog = {};
    g_oc = {};
    g_nores = 0;
    const uint64_t async = r.next() & 1;
    if (r.chance(50)) {
      // the async cast of last frame from near this frame's low ends
      BodyProc& q = *(BodyProc*)g_body;
      q.reuse = r.chance(80) ? 1 : 0;
      const Vec3 lo2 = {m0.position.x + lo.x, m0.position.y + lo.y, m0.position.z + lo.z};
      const Vec3 lt = {m0.queued.x + lo.x, m0.queued.y + lo.y, m0.queued.z + lo.z};
      q.reuseFrom = r.near(lo2, c.radius * 0.2f);
      q.reuseTo = r.near(lt, c.radius * 0.2f);
      std::memcpy(&pb, g_body, sizeof pb);
    }
    ((MSABI void (*)(void*, uint64_t))RVA(0x35235b0))(g_body, async);
    BodyBegin(pb, async, pw);
    {
      uint64_t res;
      std::memcpy(&res, g_body + 0x58, 8);
      const FakeResult* fr = (const FakeResult*)res;
      if ((fr >= g_ores && fr < g_ores + 128) || (fr >= g_special && fr < g_special + 3)) res = fr->index;
      std::memcpy(g_body + 0x58, &res, 8);
    }

    frozen += h0.frozen != 0;
    for (const Call& k : g_olog.calls) {
      requests += k.kind == kReqInit;
      cast += k.kind == kCast;
      pushed += k.kind == kOverlap;
    }
    for (const Call& k : g_olog.calls) {
      rays += k.kind == kRay;
      sweeps += k.kind == kSweep || k.kind == kISweep;
      icasts += k.kind == kICast;
      reused += k.kind == kResult;
    }
    bent += pb.target.x != pm.queued.x || pb.target.y != pm.queued.y || pb.target.z != pm.queued.z;
    if (g_olog.calls == pw.log.calls && !std::memcmp(g_body + 0x50, (uint8_t*)&pb + 0x50, 0x80) &&
        !std::memcmp(g_mover + 8, (uint8_t*)&pm + 8, sizeof pm - 8) && !std::memcmp(g_hist, &ph, sizeof ph))
      continue;
    if (++bad > 20) continue;
    std::fprintf(stderr, "case %ld: calls %zu/%zu, rounds %d, world %d/%d, local %d, same shape %d up %d\n", i,
                 g_olog.calls.size(), pw.log.calls.size(), c.rounds, c.worldOffset != 0, h0.worldOffset != 0,
                 c.localEnds != 0, sameShape, sameUp);
    std::fprintf(stderr, "  flags %08x found %d validC %d sides %d ray %d count %d n %g %g %g fwd %d paused %d\n", m0.flags,
                 m0.pubFound, m0.pubValidC, m0.pubHasSides, g_s.rayHit, g_s.rayCount, g_s.rayNormal.x, g_s.rayNormal.y,
                 g_s.rayNormal.z, g_s.forward, g_s.paused);
    dump_diff("body", g_body + 0x50, (uint8_t*)&pb + 0x50, 0x80);
    dump_diff("mover", g_mover + 8, (uint8_t*)&pm + 8, sizeof pm - 8);
    for (size_t k = 0; k < g_olog.calls.size() && k < pw.log.calls.size(); ++k)
      if (!(g_olog.calls[k] == pw.log.calls[k])) {
        Log a, b;
        a.calls.push_back(g_olog.calls[k]);
        b.calls.push_back(pw.log.calls[k]);
        std::fprintf(stderr, "  first differing call %zu\n", k);
        dump_log("orig", a), dump_log("port", b);
        break;
      }
  }
  std::printf("body_oracle: %ld cases, %ld requests, %ld overlaps, %ld frozen histories, %ld slope rays, %ld targets "
              "bent, %ld capsule casts, %ld async casts, %ld sphere sweeps, %ld taken over, %ld mismatches\n",
              n, requests, pushed, frozen, rays, bent, cast, icasts, sweeps, reused, bad);
  return bad ? 1 : 0;
}
