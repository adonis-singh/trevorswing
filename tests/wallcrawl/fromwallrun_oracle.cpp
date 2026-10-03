// Oracle test of port/wallcrawl/fromwallrun.cpp: runs the original HeroStateWallRunToWallCrawl (OnEnter 0x1405d50,
// batch A 0x1406550 -> vf21 0x1406360, clearance 0x1406a90, body 0x1406d50, motion 0x1407060, local poses
// 0x14068e0; batch B 0x1406610 -> 0x13dbab0; done 0x14068a0; OnExit 0x1406220) and HeroStateWallRunToWallCrawlLocal
// (OnEnter 0x14077d0, CheckTransitions 0x1407820) from Spider-Man2.exe (mapped at 0x140000000) with the math
// leaves real (Mul, BasisFromDirPos, the yaw 0x1413d20, QuatToAxisAngle, MatSlerp, 0x29ba760, 0x29ba730) and
// every engine call patched to a recorder that answers from the step's answers; the port answers from the same
// answers. Each case runs both OnEnters, up to four frames (batch A, sometimes batch B, CheckTransitions) and
// OnExit on the same objects. Compared after every step: the return value, the ordered call logs with their
// arguments, the shared state +0x100..+0x2c8 and the mover, HMM, camera and ground processor bytes. Needs the
// game files.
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
#include "msm2/wallcrawl_fromwallrun.h"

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

// Redirects the call or tail jump at `site` to `target` through a trampoline within rel32 range.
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
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Quat quat() {
    if (chance(3)) return {f(1), f(1), f(1), f(1)};
    if (chance(8)) {
      Quat q{0, 0, 0, 0};
      (&q.x)[next() % 4] = chance(50) ? 1.0f : -1.0f;
      return q;
    }
    for (;;) {
      Quat q{uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
      if (l > 1e-2f && l <= 1.0f) return {q.x / l, q.y / l, q.z / l, q.w / l};
    }
  }
  // Rigid transform (rotation from a quaternion, translation), sometimes garbage.
  Mat4 xform(float range) {
    Mat4 m;
    if (chance(3)) {
      for (auto& r : m.r) r = {f(2), f(2), f(2), f(2)};
      return m;
    }
    Quat q = quat();
    float x = q.x, y = q.y, z = q.z, w = q.w;
    m.r[0] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0};
    m.r[1] = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0};
    m.r[2] = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0};
    m.r[3] = {uni(-range, range), uni(-range, range), uni(-range, range), 1};
    return m;
  }
  float time(float hi) {
    switch (next() % 25) {
      case 0: return -uni(0.0f, 1.0f);
      case 1: return __builtin_bit_cast(float, 0x7fc00000u);
      case 2: return 0.0f;
      case 3: return -0.0f;
      default: return uni(0.0f, hi);
    }
  }
  RootMotion rm() {
    RootMotion m;
    m.valid = uint8_t(next());
    for (auto& b : m.pad1) b = uint8_t(next());
    m.q = quat();
    m.t = v(2.0f);
    return m;
  }
};

// Answers to the engine calls of one step.
struct Ans {
  bool actorX;
  Mat4 A;
  Mat4 E, I;  // the base's entity matrix and inverse, written by the base OnEnter and refresh
  bool input, mover, hmm, next, nextCrawl, ground, cam;
  float ev[2], clipLen;
  float tis[2];
  bool hit[4];
  Vec3 hitPos[4];
  float animTime;
  RootMotion rm[2];
  bool done;
  float tip;
  bool tm538, tm530;
};

#define KINDS(X)                                                                                              \
  X(BaseEnter) X(BaseExit) X(Refresh) X(Input50) X(Input58) X(Restart) X(GraphVar) X(GraphReq) X(Event) X(Post) \
  X(Tis) X(Done) X(Tip) X(Sweep) X(BodySize) X(Hmm80) X(HeroMove) X(AnimTime) X(Rm) X(MoverUp) X(MoverPose)     \
  X(MoverFacing) X(HmmFacing) X(IsA) X(Comp) X(HmmExit) X(DrvEnter) X(CamF7e220) X(Tm538) X(Tm530)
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

uint32_t b8(uint64_t v) { return uint32_t(v & 0xff); }
uint32_t b32(uint64_t v) { return uint32_t(v); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

Ans g_a;
Log g_olog;
int g_oSweep, g_oTis, g_oRm;
long g_hits, g_blend;

// ---- original-side objects ----------------------------------------------------------------------------------

constexpr size_t kEnt = offsetof(FromWallRunShared, base) + offsetof(CrawlShared, ent);
constexpr size_t kInv = offsetof(FromWallRunShared, base) + offsetof(CrawlShared, inv);

alignas(16) uint8_t g_S[0x2c8];
alignas(16) uint8_t g_D[0x1e8];
alignas(16) uint8_t g_data[0x60];
alignas(16) uint8_t g_actor[0x100];
alignas(16) Mat4 g_xform;
alignas(16) uint8_t g_cache[0x200];
alignas(16) uint8_t g_graph[0x100];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_hmm[0xe00];
alignas(16) uint8_t g_cam[0x900];
alignas(16) uint8_t g_ground[0x800];
alignas(16) uint8_t g_tm[0x100];
alignas(16) uint8_t g_input[0x10];
alignas(16) uint8_t g_next[0x10];
alignas(16) uint8_t g_clip[0x440];
alignas(16) uint8_t g_hitObj[0x10];
void* g_svt[0x28];
void* g_tmvt[0xb0];
void* g_hmmvt[0x20];
void* g_inputvt[0x10];

MSABI void o_baseEnter(void* s, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseEnter);
  std::memcpy(g_S + kEnt, &g_a.E, 0x40);
  std::memcpy(g_S + kInv, &g_a.I, 0x40);
}
MSABI void o_baseExit(void* s, void* next, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseExit, W(b32(next != nullptr)));
}
MSABI void o_refresh(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kRefresh);
  std::memcpy(g_S + kEnt, &g_a.E, 0x40);
  std::memcpy(g_S + kInv, &g_a.I, 0x40);
}
MSABI void o_in50(void* o, uint64_t a, uint64_t b, float c) {
  if (o != g_input) std::abort();
  g_olog.add(kInput50, W(b32(a), b32(b), fb(c)));
}
MSABI void o_in58(void* o, uint64_t a, uint64_t b) {
  if (o != g_input) std::abort();
  g_olog.add(kInput58, W(b32(a), b32(b)));
}
MSABI void o_restart(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kRestart, W(b8(a)));
}
MSABI void o_graphvar(void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphVar, W(hash, fb(v)));
}
MSABI uint32_t* o_graphreq(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float s20, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphReq, W(anim, b32(r9), fb(s20), b32(s28)));
  *out = 0xc1c1;
  return out;
}
MSABI void* o_clipent(void* table, uint32_t h) {
  if (table != (void*)RVA(0xba9da60) || h != 0xc1c1) std::abort();
  return g_clip;
}
MSABI float o_event(void* actor, uint32_t ev, uint64_t a) {
  if (actor != g_actor) std::abort();
  g_olog.add(kEvent, W(ev, b8(a)));
  if (ev == 0x3bff28c9) return g_a.ev[0];
  if (ev == 0xafea2dde) return g_a.ev[1];
  std::abort();
}
MSABI void o_post(void* t, uint32_t hash, uint32_t id, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30,
                  uint64_t s38, uint64_t s40, float s48, float s50, uint64_t s58, uint64_t s60) {
  if (t != (void*)RVA(0xbb51c20)) std::abort();
  g_olog.add(kPost, W(hash, id, b32(r9), b32(s20), b8(s28), uint32_t(s30), uint32_t(s30 >> 32), b32(s38), b8(s40),
                      fb(s48), fb(s50), uint32_t(s58), uint32_t(s58 >> 32), uint32_t(s60), uint32_t(s60 >> 32)));
}
MSABI float o_tis(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kTis);
  return g_a.tis[g_oTis++ & 1];
}
MSABI bool o_done(void* s, uint64_t a) {
  if (s != g_S) std::abort();
  g_olog.add(kDone, W(b8(a)));
  return g_a.done;
}
MSABI float o_tip(void* s, uint64_t a) {
  if (s != g_S) std::abort();
  g_olog.add(kTip, W(b8(a)));
  return g_a.tip;
}
uint8_t* g_query;
MSABI void o_qinit(uint8_t* q, uint64_t a) {
  if (b32(a) != 3) std::abort();
  g_query = q;
}
MSABI void o_q0(uint8_t* q, uint64_t a) {
  if (q != g_query || b32(a) != 0) std::abort();
}
MSABI void o_qactor(uint8_t* q, void* actor) {
  if (q != g_query || actor != g_actor) std::abort();
}
MSABI void o_qfree(uint8_t* q) {
  if (q != g_query) std::abort();
}
MSABI void* o_sweep(void*, uint8_t* q, const Vec3* from, const Vec3* to, float radius, const char* name) {
  if (q != g_query || !std::strstr(name, "UpdateBodyClearance")) std::abort();
  g_olog.add(kSweep, W(*from, *to, fb(radius)));
  return g_a.hit[g_oSweep++] ? g_hitObj : nullptr;
}
MSABI const Vec3* o_hitpos(void* res, uint64_t a) {
  if (res != g_hitObj || b32(a) != 0) std::abort();
  return &g_a.hitPos[g_oSweep - 1];
}
uint8_t* g_body;
MSABI void o_bodyinit(uint8_t* b) { g_body = b; }
MSABI void o_bodyfree(uint8_t* b) {
  if (b != g_body) std::abort();
}
MSABI void o_bodysize(void* hmm, uint8_t* b) {
  if (hmm != g_hmm || b != g_body) std::abort();
  g_olog.add(kBodySize, W(*(uint32_t*)(b + 8), *(uint32_t*)(b + 0xc), *(uint32_t*)(b + 0x10)));
}
MSABI void o_hmm80(void* hmm, uint8_t* b, float x, uint64_t r9, uint64_t s20) {
  if (hmm != g_hmm || b != g_body) std::abort();
  g_olog.add(kHmm80, W(fb(x), b32(r9), b8(s20)));
}
MSABI void o_heromove(void* hmm, const Vec3* v, uint64_t r8, float x3, uint64_t s20, uint64_t s28) {
  if (hmm != g_hmm) std::abort();
  g_olog.add(kHeroMove, W(*v, b8(r8), fb(x3), b8(s20), b8(s28)));
}
MSABI float o_animtime(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimTime, W(b8(a)));
  return g_a.animTime;
}
MSABI RootMotion* o_rm(void* g, RootMotion* out, float t0, float t1) {
  if (g != g_graph) std::abort();
  g_olog.add(kRm, W(fb(t0), fb(t1)));
  *out = g_a.rm[g_oRm++ & 1];
  return out;
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_moverpose(void* m, const Vec3* d, const Mat3* r) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverPose, W(*d, *r));
}
MSABI void o_moverfacing(void* m, const Vec3* f) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverFacing, W(*f));
}
MSABI void o_hmmfacing(void* hmm, const Vec3* f, uint64_t a) {
  if (hmm != g_hmm) std::abort();
  g_olog.add(kHmmFacing, W(*f, b8(a)));
}
MSABI bool o_isa(void* st, void* cls) {
  if (st != g_next || cls != (void*)RVA(0xb259ed0)) std::abort();
  g_olog.add(kIsA);
  return g_a.nextCrawl;
}
MSABI void* o_comp(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  if (cls == (void*)RVA(0xb25c8a0)) return g_S;
  if (cls != (void*)RVA(0xb6a8850)) std::abort();
  g_olog.add(kComp);
  return g_a.ground ? g_ground : nullptr;
}
MSABI void o_hmmexit(void* hmm) {
  if (hmm != g_hmm) std::abort();
  g_olog.add(kHmmExit);
}
MSABI void o_drvEnter(void* d) {
  if (d != g_D) std::abort();
  g_olog.add(kDrvEnter);
}
MSABI void o_camf7e220(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7e220, W(b8(a)));
}
MSABI bool o_tm538(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm538, W(b8(a), b8(b)));
  return g_a.tm538;
}
MSABI bool o_tm530(void* tm, float x, uint64_t r8, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm530, W(fb(x), b32(r8), b32(r9), b32(s20), b8(s28), b8(s30)));
  return g_a.tm530;
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // OnEnter 0x1405d50
      {0x1405da4, (void*)&o_baseEnter}, {0x140609e, (void*)&o_restart}, {0x14060af, (void*)&o_graphvar},
      {0x14060db, (void*)&o_graphreq}, {0x14060ee, (void*)&o_clipent}, {0x1406102, (void*)&o_event},
      {0x140612e, (void*)&o_event}, {0x14061b6, (void*)&o_post},
      // OnExit 0x1406220
      {0x1406235, (void*)&o_baseExit}, {0x1406270, (void*)&o_isa}, {0x140629c, (void*)&o_moverup},
      {0x14062ab, (void*)&o_moverfacing}, {0x14062d3, (void*)&o_comp}, {0x14062de, (void*)&o_comp},
      {0x1406302, (void*)&o_hmmexit},
      // clearance 0x1406a90
      {0x1406b8a, (void*)&o_qinit}, {0x1406b9b, (void*)&o_q0}, {0x1406ba8, (void*)&o_qactor},
      {0x1406c54, (void*)&o_sweep}, {0x1406c84, (void*)&o_hitpos}, {0x1406cde, (void*)&o_qfree},
      // body 0x1406d50
      {0x1406d81, (void*)&o_tis}, {0x1406ea8, (void*)&o_tis}, {0x1406f08, (void*)&o_bodyinit},
      {0x1406f13, (void*)&stub_void}, {0x1406f40, (void*)&o_bodysize}, {0x1406fa8, (void*)&o_heromove},
      {0x1406fb3, (void*)&o_bodyfree},
      // motion 0x1407060
      {0x14070a0, (void*)&o_animtime}, {0x14070bc, (void*)&o_rm}, {0x14070d8, (void*)&o_rm},
      {0x1407738, (void*)&o_moverup}, {0x1407753, (void*)&o_moverpose}, {0x1407770, (void*)&o_hmmfacing},
      // done 0x14068a0
      {0x14068ab, (void*)&o_done}, {0x14068b9, (void*)&o_tip},
      // Local OnEnter 0x14077d0, CheckTransitions 0x1407820
      {0x14077d9, (void*)&o_drvEnter}, {0x14077f5, (void*)&o_camf7e220}, {0x1407842, (void*)&o_comp},
      {0x140784d, (void*)&o_comp},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);

  std::memcpy(g_svt, (void*)RVA(0x546ab28), sizeof g_svt);
  g_svt[0xa0 / 8] = (void*)&o_refresh;
  g_tmvt[0x530 / 8] = (void*)&o_tm530;
  g_tmvt[0x538 / 8] = (void*)&o_tm538;
  g_hmmvt[0x80 / 8] = (void*)&o_hmm80;
  g_inputvt[0x50 / 8] = (void*)&o_in50;
  g_inputvt[0x58 / 8] = (void*)&o_in58;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = g_hmmvt, std::memcpy(g_hmm, &p, 8);
  p = g_inputvt, std::memcpy(g_input, &p, 8);
  p = g_graph, std::memcpy(g_cache + 0x50, &p, 8);
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  float init = FloatFromBits(0xc9800000);
  for (int i = 0; i < 3; i++) std::memcpy((void*)RVA(0xac3cc60 + 4 * i), &init, 4);
}

void set_ptr(uint8_t* base, size_t off, const void* v) { std::memcpy(base + off, &v, 8); }

void apply(const Ans& a) {
  g_xform = a.A;
  set_ptr(g_actor, 0, a.actorX ? &g_xform : nullptr);
  set_ptr(g_cache, 0x60, a.input ? g_input : nullptr);
  set_ptr(g_cache, 0xf0, a.hmm ? g_hmm : nullptr);
  set_ptr(g_cache, 0xf8, a.mover ? g_mover : nullptr);
  set_ptr(g_cache, 0x108, a.cam ? g_cam : nullptr);
  std::memcpy(g_clip + 0x400, &a.clipLen, 4);
  g_olog = Log{};
  g_oSweep = g_oTis = g_oRm = 0;
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct PortWorld : FromWallRunWorld {
  Log log;
  const Ans& a;
  FromWallRunShared& s;
  uint8_t *mover, *hmm, *cam, *ground;
  uint32_t actorId;
  int sweep = 0, tis = 0, rm = 0;
  PortWorld(const Ans& a_, FromWallRunShared& s_, uint8_t* m, uint8_t* h, uint8_t* c, uint8_t* g, uint32_t id)
      : a(a_), s(s_), mover(m), hmm(h), cam(c), ground(g), actorId(id) {}
  uint32_t& u32(uint8_t* b, size_t off) { return *(uint32_t*)(b + off); }
  void vec(uint8_t* b, size_t off, const Vec3& v) { std::memcpy(b + off, &v, 12); }

  void BaseOnEnter() override {
    log.add(kBaseEnter);
    s.base.ent = a.E, s.base.inv = a.I;
  }
  void BaseOnExit() override { log.add(kBaseExit, W(b32(a.next))); }
  void BaseRefresh() override {
    log.add(kRefresh);
    s.base.ent = a.E, s.base.inv = a.I;
  }
  Mat4 ActorTransform() override {
    if (a.actorX) return a.A;
    Mat4 m;
    std::memcpy(&m, (void*)RVA(0xa019980), sizeof m);
    return m;
  }
  Vec3 ActorPosition() override {
    if (a.actorX) return {a.A.r[3].x, a.A.r[3].y, a.A.r[3].z};
    Vec3 v;
    std::memcpy(&v, (void*)RVA(0xac3cc60), 12);
    return v;
  }
  Vec3 HmmCapsuleLift() override {
    Vec3 v;
    std::memcpy(&v, hmm + 0xd24, 12);
    return v;
  }
  void MoverCrawlFlags() override { u32(mover, 0x77c) |= 0xa0; }
  void MoverClearFlags() override { u32(mover, 0x77c) &= ~0xa0u, u32(mover, 0x154) &= ~0x4000u; }
  bool HasMover() override { return a.mover; }
  void InputMode(bool on) override {
    if (!a.input) return;
    if (on)
      log.add(kInput50, W(1u, 3u, fb(0.0f)));
    else
      log.add(kInput58, W(1u, 3u));
  }
  void GraphRestart() override { log.add(kRestart, W(0u)); }
  void GraphVar(uint32_t hash, float v) override { log.add(kGraphVar, W(hash, fb(v))); }
  void GraphRequest(uint32_t anim) override { log.add(kGraphReq, W(anim, 0u, fb(-1.0f), 0u)); }
  float ClipLength() override { return a.clipLen; }
  float ActorEvent(uint32_t ev) override {
    log.add(kEvent, W(ev, 0u));
    return ev == 0x3bff28c9 ? a.ev[0] : a.ev[1];
  }
  void PostEnter() override {
    log.add(kPost, W(0xd3d581abu, actorId, 0u, 0u, 0u, 0u, 0u, 0u, 1u, fb(0.0f), fb(0.0f), 0u, 0u, 0u, 0u));
  }
  float TimeInState() override {
    log.add(kTis);
    return a.tis[tis++ & 1];
  }
  bool StateDone() override {
    log.add(kDone, W(0u));
    return a.done;
  }
  float TimeInPhase() override {
    log.add(kTip, W(0u));
    return a.tip;
  }
  bool Sweep(const Vec3& from, const Vec3& to, float radius, Vec3* hit) override {
    log.add(kSweep, W(from, to, fb(radius)));
    if (!a.hit[sweep++]) return false;
    *hit = a.hitPos[sweep - 1];
    return true;
  }
  void BodySize(float bottom, float top, float radius) override {
    log.add(kBodySize, W(fb(bottom), fb(top), fb(radius)));
    log.add(kHmm80, W(fb(1.0f), 0u, 1u));
  }
  void HmmCapsule(float radius) override {
    std::memcpy(hmm + 0xd98, &radius, 4);
    std::memcpy(hmm + 0xd9c, &radius, 4);
    std::memcpy(hmm + 0xda0, &radius, 4);
    u32(hmm, 0xda4) = 0x447a0000;
    u32(hmm, 0xdac) = 0x3f800000;
  }
  void HeroMove(const Vec3& v) override { log.add(kHeroMove, W(v, 1u, fb(0.0f), 1u, 0u)); }
  float AnimTime() override {
    log.add(kAnimTime, W(0u));
    return a.animTime;
  }
  RootMotion GraphRootMotion(float t0, float t1) override {
    log.add(kRm, W(fb(t0), fb(t1)));
    return a.rm[rm++ & 1];
  }
  void MoverF104(const Vec3& v) override { vec(mover, 0x104, v); }
  void MoverUp(const Vec3& up) override { log.add(kMoverUp, W(up)); }
  void MoverMode(int32_t m) override { u32(mover, 0x628) = uint32_t(m); }
  void MoverPose(const Vec3& disp, const Mat3& rot) override {
    u32(mover, 0x77c) |= 4;
    log.add(kMoverPose, W(disp, rot));
  }
  void MoverFacing(const Vec3& f) override { log.add(kMoverFacing, W(f)); }
  void HmmFacing(const Vec3& f) override { log.add(kHmmFacing, W(f, 1u)); }
  bool NextIsCrawl() override {
    if (!a.next) return false;
    log.add(kIsA);
    return a.nextCrawl;
  }
  void GroundProcClear() override {
    log.add(kComp);
    if (a.ground) ground[0x778] = 0;
  }
  void HmmExit() override {
    if (a.hmm) log.add(kHmmExit);
  }
  void DriverOnEnter() override { log.add(kDrvEnter); }
  void CameraFromWallRun() override {
    log.add(kCamF7e220, W(0u));
    u32(cam, 0x80) = 1, u32(cam, 0x84) = 2;
  }
  bool Tm538() override {
    log.add(kTm538, W(0u, 0u));
    return a.tm538;
  }
  bool Tm530() override {
    log.add(kTm530, W(fb(-1.0f), 0u, 0u, 0u, 0u, 0u));
    return a.tm530;
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

Mat4 identity() { return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}; }

float event(Rng& r) {
  switch (r.next() % 8) {
    case 0: return -r.uni(0.0f, 1.0f);
    case 1: return r.chance(50) ? 0.0f : -0.0f;
    case 2: return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff));
    default: return r.uni(0.0f, 2.0f);
  }
}

// Per case: the poses the steps keep near (the wall entity and the target up), so sweeps and motion see
// realistic geometry most of the time.
struct Scene {
  Mat4 E;
  Vec3 point, normal, dir;
};

void make_ans(Rng& r, Ans& a, int step, const Scene& sc, const FromWallRunShared& s) {
  a.actorX = !r.chance(5);
  a.A = r.xform(50.0f);
  if (r.chance(60)) {
    // Near the wall point: within a metre of the target.
    const Vec4& t = s.target.r[3];
    a.A.r[3] = {t.x + r.uni(-1, 1), t.y + r.uni(-1, 1), t.z + r.uni(-1, 1), 1};
  }
  a.E = r.chance(80) ? sc.E : r.chance(30) ? identity() : r.xform(50.0f);
  a.I = r.chance(95) ? InverseAffine(a.E) : r.xform(5.0f);
  a.input = !r.chance(20);
  // The mover and HMM are used without a null check everywhere but OnExit.
  a.mover = step != 6 || r.chance(80);
  a.hmm = step != 6 || r.chance(80);
  a.cam = true;
  a.next = r.chance(70);
  a.nextCrawl = r.chance(60);
  a.ground = r.chance(60);
  for (float& e : a.ev) e = event(r);
  a.clipLen = r.time(3.0f);
  a.tis[0] = r.time(0.5f), a.tis[1] = r.chance(80) ? a.tis[0] : r.time(0.5f);
  const Vec3 U = {s.target.r[1].x, s.target.r[1].y, s.target.r[1].z};
  const Vec3 T = {s.target.r[3].x, s.target.r[3].y, s.target.r[3].z};
  for (int k = 0; k < 4; k++) {
    a.hit[k] = r.chance(25);
    const float h = r.uni(-0.5f, 1.5f);
    a.hitPos[k] = r.chance(80) ? Vec3{T.x + U.x * h + r.uni(-0.3f, 0.3f), T.y + U.y * h + r.uni(-0.3f, 0.3f),
                                      T.z + U.z * h + r.uni(-0.3f, 0.3f)}
                               : r.v(50.0f);
  }
  switch (r.next() % 8) {
    case 0: a.animTime = s.blendEnd; break;
    case 1: a.animTime = s.prevTime; break;
    default: a.animTime = r.time(2.0f); break;
  }
  for (RootMotion& m : a.rm) m = r.rm();
  if (r.chance(10)) a.rm[0].q = {0, 0, 0, 1};
  if (r.chance(10)) a.rm[1].q = a.rm[0].q;
  if (r.chance(10)) a.rm[0].t = {0, 0, 0};
  if (r.chance(10)) a.rm[1].t = a.rm[0].t;
  a.done = r.chance(20);
  a.tip = r.chance(15) ? s.end : r.time(2.0f);
  a.tm538 = r.chance(50);
  a.tm530 = r.chance(50);
}

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

void diff_bytes(const char* what, const uint8_t* o, const uint8_t* p, size_t from, size_t to) {
  for (size_t k = from; k < to; k += 4)
    if (std::memcmp(o + k, p + k, 4))
      std::fprintf(stderr, "  %s +0x%03zx orig %08x port %08x\n", what, k, *(const uint32_t*)(o + k),
                   *(const uint32_t*)(p + k));
}

using Fn1 = MSABI void (*)(void*);
using Fn2 = MSABI void (*)(void*, void*);
using Fn3 = MSABI void (*)(void*, void*, void*);
using FnB = MSABI bool (*)(void*);
using FnBatch = MSABI void (*)(void**, int, float);

const char* kSteps[] = {"enter", "localenter", "batcha", "batchb", "check", "done", "exit"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, doneTrue = 0, checkTrue = 0, poses = 0;
  long stepCount[7] = {};
  FromWallRunShared ps;
  static uint8_t pMover[sizeof g_mover], pHmm[sizeof g_hmm], pCam[sizeof g_cam], pGround[sizeof g_ground];
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < sizeof g_mover; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (size_t k = 0xd00; k < sizeof g_hmm; k += 4) *(uint32_t*)(g_hmm + k) = uint32_t(r.next());
    for (size_t k = 0x80; k < 0x90; k += 4) *(uint32_t*)(g_cam + k) = uint32_t(r.next());
    g_ground[0x778] = uint8_t(r.next() | 1);
    const Vec3 lift = r.v(8.0f);
    std::memcpy(g_hmm + 0xd24, &lift, 12);
    void* vt = g_svt;
    std::memcpy(g_S, &vt, 8);
    set_ptr(g_S, 0x10, g_actor);
    set_ptr(g_S, 0xf0, g_cache);
    g_S[0x25] = 1;
    float scale = r.uni(0.5f, 2.0f);
    std::memcpy(g_S + 0x18, &scale, 4);
    set_ptr(g_D, 0x10, g_actor);
    set_ptr(g_D, 0x110, g_tm);
    set_ptr(g_D, 0x128, g_cache);
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    const uint32_t id = uint32_t(r.next() & 0x7fffffff);
    const uint16_t hi = uint16_t(id >> 20);
    const uint32_t lo = id & 0xfffff;
    std::memcpy(g_actor + 8, &hi, 2);
    std::memcpy(g_actor + 0xc, &lo, 4);
    std::memcpy(&ps, g_S, sizeof ps);
    std::memcpy(pMover, g_mover, sizeof pMover);
    std::memcpy(pHmm, g_hmm, sizeof pHmm);
    std::memcpy(pCam, g_cam, sizeof pCam);
    std::memcpy(pGround, g_ground, sizeof pGround);

    Scene sc;
    sc.E = r.chance(20) ? identity() : r.xform(50.0f);
    sc.point = r.chance(10) ? r.v(50.0f) : Vec3{r.uni(-5, 5), r.uni(-5, 5), r.uni(-5, 5)};
    sc.normal = r.chance(10) ? r.v(1.0f) : r.chance(20) ? Vec3{0, 0, 1} : Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    sc.dir = r.chance(10) ? sc.normal : r.chance(20) ? Vec3{0, 1, 0} : Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    FromWallRunData d{uint32_t(r.next()), sc.normal, sc.point, sc.dir};
    std::memset(g_data, 0xcd, sizeof g_data);
    std::memcpy(g_data + 0x24, &d.entity, 4);
    std::memcpy(g_data + 0x2c, &d.normal, 12);
    std::memcpy(g_data + 0x38, &d.point, 12);
    std::memcpy(g_data + 0x44, &d.dir, 12);

    std::vector<int> plan = {0, 1};
    int frames = int(r.next() % 5);
    for (int f = 0; f < frames; f++) {
      plan.push_back(2);
      if (r.chance(50)) plan.push_back(3);
      plan.push_back(4);
    }
    if (r.chance(20)) plan.push_back(5);
    if (r.chance(80)) plan.push_back(6);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, sc, ps);
      apply(a);
      PortWorld pw(a, ps, pMover, pHmm, pCam, pGround, id);
      bool o = false, p = false;
      void* arr[2] = {g_S, g_S};
      switch (st) {
        case 0:
          ((Fn2)RVA(0x1405d50))(g_S, g_data);
          FromWallRunOnEnter(ps, d, pw);
          break;
        case 1:
          ((Fn1)RVA(0x14077d0))(g_D);
          FromWallRunLocalOnEnter(pw);
          break;
        case 2:
          ((FnBatch)RVA(0x1406550))(arr, 1, 0.016f);
          FromWallRunFrame(ps, pw);
          break;
        case 3:
          ((FnBatch)RVA(0x1406610))(arr, 1, 0.016f);
          FromWallRunFrameB(ps, pw);
          break;
        case 4:
          o = ((FnB)RVA(0x1407820))(g_D);
          p = FromWallRunLocalCheckTransitions(ps, pw);
          checkTrue += o;
          break;
        case 5:
          o = ((FnB)RVA(0x14068a0))(g_S);
          p = FromWallRunDone(ps, pw);
          doneTrue += o;
          break;
        default:
          ((Fn3)RVA(0x1406220))(g_S, a.next ? g_next : nullptr, g_data);
          FromWallRunOnExit(ps, pw);
          break;
      }
      steps++;
      stepCount[st]++;
      if (st == 2) {
        for (const Call& c : g_olog.calls) g_hits += c.kind == kSweep;
        poses += !g_olog.calls.empty() && g_olog.calls.back().kind == kHmmFacing;
        float t = a.animTime, b;
        std::memcpy(&b, g_S + 0x2c0, 4);
        g_blend += t < b;
      }
      std::string why;
      if (o != p) why += " return";
      if (g_olog.calls != pw.log.calls) why += " calls";
      if (std::memcmp(g_S + 0x100, (uint8_t*)&ps + 0x100, sizeof g_S - 0x100)) why += " shared";
      if (std::memcmp(g_mover, pMover, sizeof pMover)) why += " mover";
      if (std::memcmp(g_hmm, pHmm, sizeof pHmm)) why += " hmm";
      if (std::memcmp(g_cam, pCam, sizeof pCam)) why += " cam";
      if (std::memcmp(g_ground, pGround, sizeof pGround)) why += " ground";
      if (!why.empty()) {
        bad++;
        std::fprintf(stderr, "case %ld step %s:%s (orig %d port %d)\n", i, kSteps[st], why.c_str(), o, p);
        diff_bytes("shared", g_S, (uint8_t*)&ps, 0x100, sizeof g_S);
        diff_bytes("mover", g_mover, pMover, 0, sizeof pMover);
        diff_bytes("hmm", g_hmm, pHmm, 0, sizeof pHmm);
        diff_bytes("cam", g_cam, pCam, 0, sizeof pCam);
        if (why.find("calls") != std::string::npos) {
          dump_log("orig", g_olog);
          dump_log("port", pw.log);
        }
        break;
      }
    }
  }
  std::printf("wallcrawl_fromwallrun_oracle: %ld cases, %ld steps (enter %ld, batch A %ld, batch B %ld, check %ld, "
              "done %ld, exit %ld), %ld sweeps, %ld frames before the blend end, %ld posed frames, %ld done true, "
              "%ld check true, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[2], stepCount[3], stepCount[4], stepCount[5], stepCount[6], g_hits,
              g_blend, poses, doneTrue, checkTrue, bad);
  return bad ? 1 : 0;
}
