// Oracle test of port/mover/ground.cpp: runs the original MoveProcessorGroundStandard probe issue vf10 0x3529830
// from Spider-Man2.exe (mapped at 0x140000000) with 0x352b260 and RotateAxisAngle 0x3129160 real and every engine
// call patched to a recorder answering from the case's answers; the port answers from the same answers. Each case
// runs one to three issues on one processor. Compared after every issue: the ordered call logs with their
// arguments and the processor bytes +0x0..+0x150. Needs the game files.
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
#include "msm2/mover_ground.h"

using namespace msm2;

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

#define KINDS(X)                                                                                                  \
  X(Xform) X(Mover) X(Flag) X(ReqFilter) X(ReqReset) X(ReqOwner) X(ReqActor) X(ReqFilter2) X(ReqDone) X(IssueSet) \
  X(ISweep) X(IRay) X(Sweep) X(Ray) X(Filter)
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

// Answers of one issue.
struct Ans {
  bool mover, flag, paused;
  Mat4 xform;
  uint64_t nextResult;
  uint32_t nextHandle;
};

Ans g_a;
Log g_olog;

alignas(16) uint8_t g_P[0x150];      // original processor
alignas(16) uint8_t g_mover[0x200];  // MoverStandard fields read through 0x3522da0
alignas(16) uint8_t g_actor[0x100];
uint8_t g_owner;                     // 0x3522d10 result
void* g_vtbl[16];

MSABI void o_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  g_olog.add(kXform);
  *out = g_a.xform;
}
MSABI void* o_mover(void* p) {
  if (p != g_P) std::abort();
  g_olog.add(kMover);
  return g_a.mover ? g_mover : nullptr;
}
MSABI uint64_t o_flag(void* a) {
  if (a != g_actor) std::abort();
  g_olog.add(kFlag);
  return g_a.flag ? 0x1234 : 0;
}
uint32_t reqOk(void* req) { return req == g_P + 0x128; }
MSABI void o_reqfilter(void* req, uint32_t f, uint64_t one) { g_olog.add(kReqFilter, W(reqOk(req), f, uint32_t(one & 0xff))); }
MSABI void o_reqreset(void* req) { g_olog.add(kReqReset, W(reqOk(req))); }
MSABI void* o_owner(void* p) {
  if (p != g_P) std::abort();
  return &g_owner;
}
MSABI void o_reqowner(void* req, void* o) { g_olog.add(kReqOwner, W(reqOk(req), uint32_t(o == &g_owner))); }
MSABI void o_reqactor(void* req, void* a) { g_olog.add(kReqActor, W(reqOk(req), uint32_t(a == g_actor))); }
MSABI void o_reqfilter2(void* req, uint32_t f, uint64_t one) {
  g_olog.add(kReqFilter2, W(reqOk(req), f, uint32_t(one & 0xff)));
}
MSABI void o_vf14(void* p, void* req) {
  if (p != g_P) std::abort();
  g_olog.add(kReqDone, W(reqOk(req)));
}
MSABI void o_issueset(void* p, void* req, const Vec3* s, const Vec3* e, const Vec3* side, void* m4c, uint64_t set) {
  if (p != g_P || m4c != g_mover + 0x4c) std::abort();
  g_olog.add(kIssueSet, W(reqOk(req), *s, *e, *side, uint32_t(set & 0xff)));
}
uint32_t nextHandle() {
  uint32_t h = g_a.nextHandle;
  g_a.nextHandle = h * 1664525u + 1013904223u;
  return h;
}
uint64_t nextResult() {
  uint64_t r = g_a.nextResult;
  g_a.nextResult = r * 6364136223846793005ull + 1442695040888963407ull;
  return r;
}
MSABI uint32_t* o_isweep(void*, uint32_t* out, void* req, const Vec3* from, const Vec3* to, float radius, uint64_t a7,
                         void*) {
  g_olog.add(kISweep, W(reqOk(req), *from, *to, fb(radius), uint32_t(a7 & 0xff)));
  *out = nextHandle();
  return out;
}
MSABI uint32_t* o_iray(void*, uint32_t* out, void* req, const Vec3* from, const Vec3* to, uint64_t a6, uint64_t a7,
                       void*) {
  g_olog.add(kIRay, W(reqOk(req), *from, *to, uint32_t(a6 & 0xff), uint32_t(a7 & 0xff)));
  *out = nextHandle();
  return out;
}
MSABI uint64_t o_sweep(void*, void* req, const Vec3* from, const Vec3* to, float radius, void*) {
  g_olog.add(kSweep, W(reqOk(req), *from, *to, fb(radius)));
  return nextResult();
}
MSABI uint64_t o_ray(void*, void* req, const Vec3* from, const Vec3* to, void*) {
  g_olog.add(kRay, W(reqOk(req), *from, *to));
  return nextResult();
}
MSABI void o_vf12(void* p, uint64_t r) {
  if (p != g_P) std::abort();
  g_olog.add(kFilter, W(r));
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      {0x3529851, (void*)&o_xform},     {0x352b284, (void*)&o_xform},     {0x3529859, (void*)&o_mover},
      {0x3529a31, (void*)&o_flag},      {0x3529d75, (void*)&o_reqfilter}, {0x3529d7d, (void*)&o_reqreset},
      {0x3529d89, (void*)&o_owner},     {0x3529d94, (void*)&o_reqowner},  {0x3529d9f, (void*)&o_reqactor},
      {0x3529db4, (void*)&o_reqfilter2}, {0x3529ec6, (void*)&o_issueset}, {0x352a13b, (void*)&o_issueset},
      {0x3529f71, (void*)&o_isweep},    {0x3529fb9, (void*)&o_iray},      {0x352a0b1, (void*)&o_iray},
      {0x352a179, (void*)&o_sweep},     {0x352a1c3, (void*)&o_ray},       {0x352a2b2, (void*)&o_ray},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  g_vtbl[12] = (void*)&o_vf12;
  g_vtbl[14] = (void*)&o_vf14;
}

template <class T>
T rd(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

struct PortWorld final : mover::GroundWorld {
  const Ans& a;
  const uint8_t* req;
  Log log;
  uint64_t result;
  uint32_t handle;
  PortWorld(const Ans& a, const uint8_t* req) : a(a), req(req), result(a.nextResult), handle(a.nextHandle) {}
  uint32_t reqOk(const uint8_t* r) { return r == req; }
  Mat4 ActorXform() override {
    log.add(kXform);
    return a.xform;
  }
  bool Mover(mover::GroundMover* m) override {
    log.add(kMover);
    if (!a.mover) return false;
    m->offset = rd<Vec3>(g_mover, 0x8c);
    m->actorOffset = rd<Vec3>(g_mover, 0x98);
    m->radius = rd<float>(g_mover, 0xa4);
    m->upOffset = rd<float>(g_mover, 0xa8);
    m->length = rd<float>(g_mover, 0xac);
    m->filter = rd<uint32_t>(g_mover, 0xb0);
    m->filter2 = rd<uint32_t>(g_mover, 0xb4);
    m->worldOffset = g_mover[0xb8];
    m->actorOffsetOn = g_mover[0xb9];
    m->up = rd<Vec3>(g_mover, 0x104);
    m->flags = rd<uint32_t>(g_mover, 0x154);
    m->boxMin = rd<Vec3>(g_mover, 0x190);
    m->boxMax = rd<Vec3>(g_mover, 0x19c);
    return true;
  }
  bool ActorFlag() override {
    log.add(kFlag);
    return a.flag;
  }
  void RequestSetup(uint8_t* r, uint32_t filter) override {
    log.add(kReqFilter, W(reqOk(r), filter, 1u));
    log.add(kReqReset, W(reqOk(r)));
    log.add(kReqOwner, W(reqOk(r), 1u));
    log.add(kReqActor, W(reqOk(r), 1u));
  }
  void RequestFinish(uint8_t* r, uint32_t filter2) override {
    log.add(kReqFilter2, W(reqOk(r), filter2, 1u));
    log.add(kReqDone, W(reqOk(r)));
  }
  bool Paused() override { return a.paused; }
  uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    log.add(kSweep, W(1u, from, to, fb(radius)));
    uint64_t r = result;
    result = r * 6364136223846793005ull + 1442695040888963407ull;
    return r;
  }
  uint64_t Ray(const Vec3& from, const Vec3& to) override {
    log.add(kRay, W(1u, from, to));
    uint64_t r = result;
    result = r * 6364136223846793005ull + 1442695040888963407ull;
    return r;
  }
  void Filter(uint64_t r) override { log.add(kFilter, W(r)); }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    log.add(kISweep, W(1u, from, to, fb(radius), 1u));
    uint32_t h = handle;
    handle = h * 1664525u + 1013904223u;
    return h;
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    log.add(kIRay, W(1u, from, to, 0u, 1u));
    uint32_t h = handle;
    handle = h * 1664525u + 1013904223u;
    return h;
  }
  void IssueSet(const Vec3& s, const Vec3& e, const Vec3& side, bool set) override {
    log.add(kIssueSet, W(1u, s, e, side, uint32_t(set)));
  }
};

uint8_t flagByte(Rng& r) { return r.chance(60) ? 0 : r.chance(90) ? 1 : uint8_t(r.next()); }

void make_state(Rng& r) {
  for (size_t k = 0; k < sizeof g_P; k += 4) *(uint32_t*)(g_P + k) = uint32_t(r.next());
  void* vt = g_vtbl;
  void* actor = g_actor;
  std::memcpy(g_P, &vt, 8);
  std::memcpy(g_P + 0x10, &actor, 8);
  Vec3 base = r.v(50.0f), alt = r.chance(30) ? base : r.v(50.0f);
  std::memcpy(g_P + 0x50, &base, 12);
  std::memcpy(g_P + 0x110, &alt, 12);
  for (int k = 0x120; k <= 0x124; k++) g_P[k] = flagByte(r);

  for (size_t k = 0; k < sizeof g_mover; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
  Vec3 off = r.chance(30) ? Vec3{0, 0, 0} : r.v(1.0f), aoff = r.v(1.0f), up = r.dir();
  std::memcpy(g_mover + 0x8c, &off, 12);
  std::memcpy(g_mover + 0x98, &aoff, 12);
  std::memcpy(g_mover + 0x104, &up, 12);
  float radius = r.chance(5) ? r.f(1.0f) : r.uni(0.05f, 0.6f), upOff = r.f(1.0f), len = r.f(3.0f);
  std::memcpy(g_mover + 0xa4, &radius, 4);
  std::memcpy(g_mover + 0xa8, &upOff, 4);
  std::memcpy(g_mover + 0xac, &len, 4);
  g_mover[0xb8] = flagByte(r);
  g_mover[0xb9] = flagByte(r);
  uint32_t flags = uint32_t(r.next()) & ~0x38000u;
  if (r.chance(30)) flags |= 0x8000;
  if (r.chance(40)) flags |= 0x10000;
  if (r.chance(50)) flags |= 0x20000;
  std::memcpy(g_mover + 0x154, &flags, 4);
  Vec3 bmin{0, 0, 0}, bmax = r.v(2.0f);
  if (r.chance(60)) {
    bmin = r.v(2.0f);
    if (r.chance(20)) bmin.x = bmin.y = 0.0f;
  }
  std::memcpy(g_mover + 0x190, &bmin, 12);
  std::memcpy(g_mover + 0x19c, &bmax, 12);
}

void make_ans(Rng& r, Ans& a, const Vec3& base) {
  a.mover = !r.chance(4);
  a.flag = r.chance(30);
  a.paused = r.chance(8);
  for (auto& row : a.xform.r) row = {r.f(1.0f), r.f(1.0f), r.f(1.0f), r.f(1.0f)};
  if (r.chance(60)) {
    Vec3 d = r.v(2.0f);
    a.xform.r[3] = {base.x + d.x, base.y + d.y, base.z + d.z, 1.0f};
  } else {
    Vec3 t = r.v(50.0f);
    a.xform.r[3] = {t.x, t.y, t.z, 1.0f};
  }
  // Facing parallel to up: the side vector falls back to (radius, 0, 0).
  if (r.chance(5)) {
    Vec3 up = rd<Vec3>(g_mover, 0x104);
    a.xform.r[2] = {up.x, up.y, up.z, 0.0f};
  }
  a.nextResult = r.next();
  a.nextHandle = uint32_t(r.next());
}

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  uint8_t* paused = (uint8_t*)RVA(0xc10e6f0);
  long bad = 0, issues = 0, immediate = 0, async = 0, sets = 0, sideRays = 0;
  mover::GroundProc ps;
  for (long i = 0; i < n && bad < 10; ++i) {
    make_state(r);
    std::memcpy(&ps, g_P, sizeof ps);
    int count = 1 + int(r.next() % 3);
    for (int k = 0; k < count; k++) {
      make_ans(r, g_a, rd<Vec3>(g_P, 0x50));
      const bool as = r.chance(60);
      *paused = g_a.paused;
      PortWorld pw(g_a, ps.req);
      g_olog.calls.clear();
      ((MSABI void (*)(void*, uint64_t))RVA(0x3529830))(g_P, as);
      mover::GroundIssue(ps, as, pw);
      ++issues;
      for (const Call& c : pw.log.calls) {
        immediate += c.kind == kSweep;
        async += c.kind == kISweep;
        sets += c.kind == kIssueSet;
        sideRays += c.kind == kIRay || c.kind == kRay;
      }
      if (g_olog.calls == pw.log.calls && !std::memcmp(g_P, &ps, sizeof ps)) continue;
      ++bad;
      std::fprintf(stderr, "case %ld issue %d (async %d): calls %zu/%zu\n", i, k, as, g_olog.calls.size(),
                   pw.log.calls.size());
      const uint8_t* q = (const uint8_t*)&ps;
      for (size_t o = 0; o < sizeof ps; o += 4)
        if (std::memcmp(g_P + o, q + o, 4))
          std::fprintf(stderr, "  proc +0x%03zx orig %08x port %08x\n", o, *(uint32_t*)(g_P + o),
                       *(const uint32_t*)(q + o));
      if (!(g_olog.calls == pw.log.calls)) dump_log("orig", g_olog), dump_log("port", pw.log);
      std::memcpy(&ps, g_P, sizeof ps);
    }
  }
  std::printf("mover_ground_oracle: %ld cases, %ld issues (%ld immediate, %ld async, %ld set issues, %ld rays), "
              "%ld mismatches\n",
              n, issues, immediate, async, sets, sideRays, bad);
  return bad ? 1 : 0;
}
