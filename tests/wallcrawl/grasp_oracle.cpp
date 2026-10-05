// Oracle test of port/wallcrawl/grasp.cpp: runs the original TransitionWallGrasp 0x112c300 and the swing's 0x112c7e0
// (request constructor 0x13401c0, fill 0x1340860, NegElevation and Normalize real), HeroStateJumpLocal vf33 0x12ea880 (LinearStep real), HTM vf161 0x1122a00, the
// HeroStateWallGrasp batch 0x1340c30 (0x1340660, 0x1340900 and MoveTowardsVec real) and HeroStateWallGraspLocal
// CheckTransitions 0x13411d0 (0x13418b0 and FallRequest_Ctor real) from Spider-Man2.exe (mapped at 0x140000000)
// against fake HTM, driver, state and mover objects, every engine call (HTM slots, tracker, actor and component
// lookups, entity space, contact tests, graph requests, the move, the feet, buttons, config, time in state, stick)
// patched to a recorder that answers from the case; the port answers from the same case. Compared: the return value,
// the ordered call logs with their arguments, the grasp and fall requests (without the bytes FallRequest_Ctor leaves
// as they were) and the batch's state fields. Needs the game files.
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
#include "msm2/wallcrawl_grasp.h"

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
  if (s[0] != 0xe8) {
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
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_bit_cast(float, 0x7fc00000u);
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
  Vec3 dir() { return chance(5) ? v(1.0f) : unit(); }
};

struct Case {
  int mode;  // 0 TransitionWallGrasp, 1 Jump vf33, 2 HTM vf161, 3 batch, 4 CheckTransitions, 5 0x112c7e0, 6 0x112cac0
  float maxAngle;  // 6
  Vec3 vel, hitN;  // 5
  // 0
  GraspInput in;
  float a, p4;
  bool p3;
  uint8_t p5;
  bool actor, comp, refuses, wallRunRet, ledgeRet, fallRet, reqRet;
  uint16_t actor88;
  Vec3 entPoint, entDir;
  // 1
  uint32_t type;
  bool f36a, ret668;
  float t;
  // 2
  bool surf, enterRet;
  Vec3 P, N;
  uint32_t ent, u5c;
  float f58;
  // 3
  GraspShared sh;
  bool heroXform;
  Mat4 hero;
  bool hit[3], nearEnd;
  float dt, feetReach;
  // 4
  float cfg[4];
  GraspLocal loc;
  bool locActor;
  float actorM[32];
  bool hands, buttons, press[3];
  float stick;
  Vec3 stickDir;
  bool ret[10];  // 2b0 5c8 1c0 1f8 170 260 508 2c8 158 b0
};

Case g_case;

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
enum {
  kArm, kWallRun, kLedge, kFall, kNoStick, kEntPoint, kEntDir, kRequest, kTm668, kSurface, kEnter, kResult, kIssue,
  kGraph, kNearEnd, kMove, kFeet, kPush, kTm1c0, kTm1f8, kTm170, kTm260, kTm508, kTm2c8, kTm158, kPressed, kConsume
};
const char* kNames[] = {"Arm",     "WallRun", "LedgeGrab", "Fall",    "NoWallStick", "EntityPoint", "EntityDir",
                        "Request", "Tm668",   "Surface",   "Enter",   "TestHit",     "IssueTest",   "Graph",
                        "NearEnd", "Move",    "Feet",      "Push",    "Tm1c0",       "Tm1f8",       "Tm170",
                        "Tm260",   "Tm508",   "Tm2c8",     "Tm158",   "Pressed",     "Consume"};

struct Log {
  std::vector<Call> calls;
  void add(int kind, std::vector<uint32_t> w = {}) { calls.push_back({kind, std::move(w)}); }
};
Log g_olog;

uint32_t b8(uint64_t v) { return uint32_t(v & 0xff); }
uint32_t b32(uint64_t v) { return uint32_t(v); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }
const uint32_t kNoDir = 0xdeadd1e0;

// ---- original-side fakes ------------------------------------------------------------------------------------

alignas(16) uint8_t g_tm[0xc00];
void* g_tmvt[0x120];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_mover[0x780];
alignas(16) uint8_t g_tracker[0x40];
alignas(16) uint8_t g_hunter[0x40];
struct FakeObj {
  void** vt;
  uint8_t pad[0x40];
};
void* g_smvt[0x20];
FakeObj g_sm;
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_comp[0x40];
struct FakeEnt {
  uint32_t handle;
};
FakeEnt g_fillEnt;
alignas(16) uint8_t g_req[0x80];
bool g_reqSeen;
alignas(16) uint8_t g_drv[0x400];
alignas(16) uint8_t g_sh[0x200];
alignas(16) uint8_t g_shcache[0x200];
alignas(16) uint8_t g_mm[0x1000];
alignas(16) uint8_t g_graph[0x40];
alignas(16) uint8_t g_pushComp[0x40];
void* g_heroActor;  // [s+0x10] points here; its first qword is the matrix (null: the identity at 0xa019980)
alignas(16) uint8_t g_heroMat[0x40];
uint32_t g_nextHandle;
alignas(16) uint8_t g_ld[0x200];
alignas(16) uint8_t g_ldcache[0x200];
alignas(16) uint8_t g_cfgblk[0x100];
alignas(16) uint8_t g_buttons[0x10];
alignas(16) uint8_t g_shared2[0x200];
void* g_entActor;  // the fake actor 0x13418b0 resolves: first qword points at actorM
alignas(16) float g_actorM[32];
alignas(16) uint8_t g_fallReq[0xa0];

void put_vec(uint8_t* base, size_t off, const Vec3& v) { std::memcpy(base + off, &v, 12); }

MSABI void o_arm(void* t, uint64_t a) {
  if (t != g_tracker) std::abort();
  g_olog.add(kArm, W(b8(a)));
}
MSABI bool o_wallrun(void* tm, uint32_t flags, const Vec3* dir, uint64_t r9, float f) {
  if (tm != g_tm) std::abort();
  g_olog.add(kWallRun, dir ? W(flags, *dir, b32(r9), fb(f)) : W(flags, kNoDir, b32(r9), fb(f)));
  return g_case.mode == 0 || g_case.mode >= 5 ? g_case.wallRunRet : g_case.ret[1];
}
MSABI bool o_ledge(void* tm, uint32_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kLedge, W(a, b32(b)));
  return g_case.mode == 0 ? g_case.ledgeRet : g_case.ret[0];
}
MSABI bool o_fall(void* tm, const Vec3* vel, uint64_t a, const uint8_t* req) {
  if (tm != g_tm) std::abort();
  if (req) std::memcpy(g_fallReq, req, 0xa0);
  g_olog.add(kFall, W(*vel, b8(a), req ? 1u : 0u));
  return g_case.mode == 0 || g_case.mode == 5 ? g_case.fallRet : g_case.ret[9];
}
MSABI void* o_actor(const uint32_t* h) {
  g_olog.add(kNoStick, W(*h));
  if (!g_case.actor) return nullptr;
  std::memcpy(g_actor + 0x88, &g_case.actor88, 2);
  return g_actor;
}
MSABI void* o_findcomp(void* at, void* cls) {
  if (at != g_actor + 0x80 && at != g_actor + 0x58) std::abort();
  if (cls != (void*)RVA(0xae918a0)) std::abort();
  return g_case.comp ? g_comp : nullptr;
}
MSABI bool o_refuses(void* comp) {
  if (comp != g_comp) std::abort();
  return g_case.refuses;
}
MSABI void* o_fillent(const uint32_t* h) {
  g_fillEnt.handle = *h;
  return &g_fillEnt;
}
MSABI void o_handle(uint8_t* dst, FakeEnt* e) {
  if (e != &g_fillEnt) std::abort();
  std::memcpy(dst, &e->handle, 4);
}
MSABI Vec3* o_entpoint(Vec3* out, const Vec3* p, FakeEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntPoint, W(e->handle, *p));
  *out = g_case.entPoint;
  return out;
}
MSABI Vec3* o_entdir(Vec3* out, const Vec3* d, FakeEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntDir, W(e->handle, *d));
  *out = g_case.entDir;
  return out;
}
MSABI bool o_request(void* sm, void* cls, const uint8_t* q) {
  if (sm != &g_sm || cls != (void*)RVA(0xb24be40)) std::abort();
  g_olog.add(kRequest);
  std::memcpy(g_req, q, 0x4c);
  g_reqSeen = true;
  return g_case.reqRet;
}
MSABI float o_time() { return g_case.t; }
MSABI bool o_tm668(void* tm, float a, uint64_t p3, float p4, uint64_t p5) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm668, W(fb(a), b8(p3), fb(p4), b8(p5)));
  return g_case.ret668;
}
MSABI bool o_surface(void* hunter, Vec3* p, Vec3* n, uint32_t* h, uint64_t flag, float r) {
  if (hunter != g_hunter) std::abort();
  g_olog.add(kSurface, W(*h, b8(flag), fb(r)));
  if (!g_case.surf) return false;
  *p = g_case.P, *n = g_case.N, *h = g_case.ent;
  return true;
}
MSABI bool o_enter(void* tm, const Vec3* p, const Vec3* n, uint32_t e, const Vec3* up, uint32_t u5c, float f58,
                   uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kEnter, W(*p, *n, e, *up, u5c, fb(f58), b8(a), b8(b)));
  return g_case.enterRet;
}
int g_resultIdx;
alignas(16) uint8_t g_hitObj[0x40];
MSABI void* o_result(const uint32_t* h) {
  g_olog.add(kResult, W(*h));
  return g_case.hit[g_resultIdx++] ? g_hitObj : nullptr;
}
MSABI void o_reqvoid() {}
MSABI uint64_t o_reqzero() { return 0; }
MSABI uint32_t* o_issue(void*, uint32_t* out, void*, const Vec3* at, float radius, uint64_t mode, const char*) {
  g_olog.add(kIssue, W(*at, fb(radius), b8(mode)));
  *out = g_nextHandle++;
  return out;
}
MSABI void o_graph(void* graph, void*, uint32_t id, uint64_t r9, float x, uint64_t y) {
  if (graph != g_graph) std::abort();
  g_olog.add(kGraph, W(id, b32(r9), fb(x), b32(y)));
}
MSABI bool o_nearend(void* graph, float x, uint64_t r8) {
  if (graph != g_graph) std::abort();
  g_olog.add(kNearEnd, W(fb(x), b8(r8)));
  return g_case.nearEnd;
}
MSABI void o_move(void* s, const Vec3* d, const Vec3* f, uint64_t flag, float dt) {
  if (s != g_sh) std::abort();
  g_olog.add(kMove, W(*d, *f, b8(flag), fb(dt)));
}
MSABI void o_feet(void* mm, const Vec3* v) {
  if (mm != g_mm) std::abort();
  g_olog.add(kFeet, W(*v));
}
MSABI void o_push(void* c, const Vec3* v) {
  if (c != g_pushComp) std::abort();
  g_olog.add(kPush, W(*v));
}
MSABI void* o_cfg(void*) { return g_cfgblk; }
alignas(16) uint8_t g_dodgecfg[0x80];
MSABI void* o_dodgecfg(void*) { return g_dodgecfg; }
MSABI void* o_entact(const uint32_t*) { return g_case.locActor ? &g_entActor : nullptr; }
MSABI void* o_curproc(void*) { return g_shared2; }
MSABI float o_stickmag(void* tm) {
  if (tm != g_tm) std::abort();
  return g_case.stick;
}
MSABI Vec3* o_stickdir(void* tm, Vec3* out) {
  if (tm != g_tm) std::abort();
  *out = g_case.stickDir;
  return out;
}
MSABI bool o_pressed(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kPressed, W(hash, fb(win), b8(a), b8(c)));
  return g_case.press[hash == 0x775e96e1 ? 0 : hash == 0x2221b6d3 ? 1 : 2];
}
MSABI void o_consume(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kConsume, W(hash, fb(win), b8(a), b8(c)));
}
MSABI bool o_tm1c0(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm1c0);
  return g_case.ret[2];
}
MSABI bool o_tm1f8(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm1f8);
  return g_case.ret[3];
}
MSABI bool o_tm170(void* tm, float a) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm170, W(fb(a)));
  return g_case.ret[4];
}
MSABI bool o_tm260(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm260, W(b8(a), b8(b)));
  return g_case.ret[5];
}
MSABI bool o_tm508(void* tm, uint32_t u5c, float f58) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm508, W(u5c, fb(f58)));
  return g_case.ret[6];
}
MSABI bool o_tm2c8(void* tm, const Vec3* n) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm2c8, W(*n));
  return g_case.ret[7];
}
MSABI bool o_tm158(void* tm, const Vec3* n, uint32_t a, float t, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm158, W(*n, a, fb(t), b8(b)));
  return g_case.ret[8];
}

void install() {
  // 0x112c300
  patch_call(0x112c605, (void*)&o_arm);
  // 0x112cac0
  patch_call(0x112cc30, (void*)&o_dodgecfg);
  patch_call(0x112ccb4, (void*)&o_arm);
  patch_call(0x112c6c9, (void*)&o_actor);
  patch_call(0x112c6ea, (void*)&o_findcomp);
  patch_call(0x112c6f5, (void*)&o_findcomp);
  patch_call(0x112c702, (void*)&o_refuses);
  // fill 0x1340860
  for (uint64_t s : {0x1340882, 0x1340898, 0x13408c1}) patch_call(s, (void*)&o_fillent);
  patch_call(0x134088e, (void*)&o_handle);
  patch_call(0x13408a8, (void*)&o_entpoint);
  patch_call(0x13408d1, (void*)&o_entdir);
  // 0x12ea880
  patch_call(0x12ea8ab, (void*)&o_time);
  // 0x1122a00
  patch_call(0x1122a53, (void*)&o_surface);
  // 0x1340c30, 0x1340900
  for (uint64_t s : {0x1340960, 0x134096f, 0x134097e}) patch_call(s, (void*)&o_result);
  for (uint64_t s : {0x13409a2, 0x13409bb, 0x13409c7, 0x1340bd5}) patch_call(s, (void*)&o_reqvoid);
  patch_call(0x13409af, (void*)&o_reqzero);
  for (uint64_t s : {0x1340b62, 0x1340b93, 0x1340bc4}) patch_call(s, (void*)&o_issue);
  for (uint64_t s : {0x1340cb4, 0x1340d08}) patch_call(s, (void*)&o_graph);
  patch_call(0x1340cd8, (void*)&o_nearend);
  patch_call(0x1340e1b, (void*)&o_move);
  for (uint64_t s : {0x1340e7d, 0x1340e95, 0x1340ead}) patch_call(s, (void*)&o_feet);
  patch_call(0x1340ef3, (void*)&o_push);
  // 0x13411d0
  for (uint64_t s : {0x134121c, 0x134122c, 0x134123c, 0x1341263}) patch_call(s, (void*)&o_cfg);
  patch_call(0x13418c3, (void*)&o_entact);
  patch_call(0x1341334, (void*)&o_curproc);
  for (uint64_t s : {0x134133f, 0x1341350, 0x1341376, 0x1341386, 0x1341408, 0x1341530})
    patch_call(s, (void*)&o_time);
  patch_call(0x13413a1, (void*)&o_stickmag);
  patch_call(0x13413b6, (void*)&o_stickdir);
  for (uint64_t s : {0x13415a8, 0x13415e1, 0x134161a}) patch_call(s, (void*)&o_pressed);
  for (uint64_t s : {0x13415c8, 0x1341601, 0x134163b}) patch_call(s, (void*)&o_consume);

  g_tmvt[0xb0 / 8] = (void*)&o_fall;
  g_tmvt[0x158 / 8] = (void*)&o_tm158;
  g_tmvt[0x170 / 8] = (void*)&o_tm170;
  g_tmvt[0x1c0 / 8] = (void*)&o_tm1c0;
  g_tmvt[0x1f8 / 8] = (void*)&o_tm1f8;
  g_tmvt[0x260 / 8] = (void*)&o_tm260;
  g_tmvt[0x2b0 / 8] = (void*)&o_ledge;
  g_tmvt[0x2c8 / 8] = (void*)&o_tm2c8;
  g_tmvt[0x500 / 8] = (void*)&o_enter;
  g_tmvt[0x508 / 8] = (void*)&o_tm508;
  g_tmvt[0x5c8 / 8] = (void*)&o_wallrun;
  g_tmvt[0x668 / 8] = (void*)&o_tm668;
  g_smvt[0x50 / 8] = (void*)&o_request;
  g_sm.vt = g_smvt;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = &g_sm, std::memcpy(g_tm + 0x50, &p, 8);
  p = g_cache, std::memcpy(g_tm + 0x658, &p, 8);
  p = g_mover, std::memcpy(g_cache + 0xf8, &p, 8);
  p = g_tracker, std::memcpy(g_cache + 0x250, &p, 8);
  p = g_hunter, std::memcpy(g_cache + 0x288, &p, 8);
  p = g_tm, std::memcpy(g_drv + 0x110, &p, 8);
  p = &g_heroActor, std::memcpy(g_sh + 0x10, &p, 8);
  p = g_shcache, std::memcpy(g_sh + 0xf0, &p, 8);
  p = g_graph, std::memcpy(g_shcache + 0x50, &p, 8);
  p = g_mm, std::memcpy(g_shcache + 0xf0, &p, 8);
  p = g_pushComp, std::memcpy(g_shcache + 0x140, &p, 8);
  p = g_ldcache, std::memcpy(g_ld + 0x128, &p, 8);
  p = g_tm, std::memcpy(g_ld + 0x110, &p, 8);
  p = g_actorM, std::memcpy(&g_entActor, &p, 8);
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct PortTransition : GraspTransitionCalls {
  Log& log;
  bool reqSeen = false;
  GraspRequest req{};
  explicit PortTransition(Log& l) : log(l) {}
  const Case& c = g_case;
  void TrackerArm() override { log.add(kArm, W(1u)); }
  bool WallRun(const Vec3& dir) override {
    log.add(kWallRun, W(0x101u, dir, 0u, fb(0.0f)));
    return c.wallRunRet;
  }
  bool LedgeGrab() override {
    log.add(kLedge, W(6u, 0u));
    return c.ledgeRet;
  }
  bool Fall() override {
    log.add(kFall, W(Vec3{0, 0, 0}, 0u, 0u));
    return c.fallRet;
  }
  bool NoWallStick(uint32_t e) override {
    log.add(kNoStick, W(e));
    return c.actor && c.comp && c.refuses;
  }
  Vec3 EntityPoint(uint32_t e, const Vec3& p) override {
    log.add(kEntPoint, W(e, p));
    return c.entPoint;
  }
  Vec3 EntityDir(uint32_t e, const Vec3& d) override {
    log.add(kEntDir, W(e, d));
    return c.entDir;
  }
  bool Request(const GraspRequest& q) override {
    log.add(kRequest);
    req = q;
    reqSeen = true;
    return c.reqRet;
  }
};

struct PortHunter : GraspHunterCalls {
  Log& log;
  explicit PortHunter(Log& l) : log(l) {}
  bool HunterSurface(Vec3* p, Vec3* n, uint32_t* e) override {
    log.add(kSurface, W(*e, 1u, fb(2.0f)));
    if (!g_case.surf) return false;
    *p = g_case.P, *n = g_case.N, *e = g_case.ent;
    return true;
  }
  bool Enter(const Vec3& p, const Vec3& n, uint32_t e, const Vec3& up, uint32_t u5c, float f58) override {
    log.add(kEnter, W(p, n, e, up, u5c, fb(f58), 0u, 0u));
    return g_case.enterRet;
  }
};

struct PortBatch : GraspBatchCalls {
  Log& log;
  int idx = 0;
  uint32_t next;
  explicit PortBatch(Log& l, uint32_t first) : log(l), next(first) {}
  bool TestHit(uint32_t h) override {
    log.add(kResult, W(h));
    return g_case.hit[idx++];
  }
  uint32_t IssueTest(const Vec3& at) override {
    log.add(kIssue, W(at, fb(0.4f), 2u));
    return next++;
  }
  void GraphRequest(uint32_t id) override { log.add(kGraph, W(id, 0u, fb(-1.0f), 0u)); }
  bool ClipNearEnd() override {
    log.add(kNearEnd, W(fb(0.05f), 0u));
    return g_case.nearEnd;
  }
  void Move(const Vec3& d, const Vec3& f, float dt) override { log.add(kMove, W(d, f, 0u, fb(dt))); }
  float FeetReach() override { return g_case.feetReach; }
  void Feet(const Vec3& v) override {
    for (int i = 0; i < 3; ++i) log.add(kFeet, W(v));
  }
  void Push(const Vec3& v) override { log.add(kPush, W(v)); }
};

EntityRows rows_of(bool actor, const float* m) {
  EntityRows e;
  if (!actor) {
    std::memcpy(&e, (const void*)RVA(0xa019980), sizeof e);
    return e;
  }
  // vcomiss + jbe: a NaN scale gives 0.
  float s[3];
  for (int i = 0; i < 3; ++i) s[i] = 0.0f < m[0x1c + i] ? 1.0f / m[0x1c + i] : 0.0f;
  for (int i = 0; i < 3; ++i) e.r[i] = {s[i] * m[4 * i], s[i] * m[4 * i + 1], s[i] * m[4 * i + 2], m[4 * i + 3]};
  e.r[3] = {m[12], m[13], m[14], m[15]};
  return e;
}

struct PortCheck : GraspCheckCalls {
  Log& log;
  GraspConfig cfg;
  explicit PortCheck(Log& l) : log(l) { std::memcpy(&cfg, g_case.cfg, sizeof cfg); }
  const GraspConfig& Config() override { return cfg; }
  EntityRows Entity() override { return rows_of(g_case.locActor, g_case.actorM); }
  float TimeInState() override { return g_case.t; }
  bool Hands() override { return g_case.hands; }
  float Stick(Vec3* d) override {
    *d = g_case.stickDir;
    return g_case.stick;
  }
  bool LedgeGrab() override {
    log.add(kLedge, W(0u, 0u));
    return g_case.ret[0];
  }
  bool WallRun() override {
    log.add(kWallRun, W(0x80u, kNoDir, 0u, fb(0.0f)));
    return g_case.ret[1];
  }
  bool Tm1c0() override {
    log.add(kTm1c0);
    return g_case.ret[2];
  }
  bool Tm1f8() override {
    log.add(kTm1f8);
    return g_case.ret[3];
  }
  bool Tm170(float a) override {
    log.add(kTm170, W(fb(a)));
    return g_case.ret[4];
  }
  bool Tm260() override {
    log.add(kTm260, W(0u, 1u));
    return g_case.ret[5];
  }
  bool CrawlEnter() override {
    log.add(kTm508, W(0xad8ebbfeu, fb(0.24f)));
    return g_case.ret[6];
  }
  bool Tm2c8(const Vec3& n) override {
    log.add(kTm2c8, W(n));
    return g_case.ret[7];
  }
  bool Tm158(const Vec3& n, float t) override {
    log.add(kTm158, W(n, 0x23u, fb(t), 0u));
    return g_case.ret[8];
  }
  bool HasButtons() override { return g_case.buttons; }
  bool Pressed(uint32_t h) override {
    log.add(kPressed, W(h, fb(0.2f), 0u, 0u));
    return g_case.press[h == 0x775e96e1 ? 0 : h == 0x2221b6d3 ? 1 : 2];
  }
  void Consume(uint32_t h) override { log.add(kConsume, W(h, fb(0.0f), 0u, 0u)); }
  state::FallRequest req{};
  bool Fall(const Vec3& v, const state::FallRequest& r) override {
    req = r;
    log.add(kFall, W(v, 1u, 1u));
    return g_case.ret[9];
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

Mat4 rand_rot(Rng& r, const Vec3& pos) {
  Vec3 f = r.unit();
  Vec3 u{0, 1, 0};
  if (r.chance(70)) f.y *= 0.1f;
  Vec3 x{u.y * f.z - u.z * f.y, u.z * f.x - u.x * f.z, u.x * f.y - u.y * f.x};
  float l = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
  if (l < 1e-3f) x = {1, 0, 0}, l = 1;
  x = {x.x / l, x.y / l, x.z / l};
  Vec3 y{f.y * x.z - f.z * x.y, f.z * x.x - f.x * x.z, f.x * x.y - f.y * x.x};
  Mat4 m;
  m.r[0] = {x.x, x.y, x.z, 0};
  m.r[1] = {y.x, y.y, y.z, 0};
  m.r[2] = {f.x, f.y, f.z, 0};
  m.r[3] = {pos.x, pos.y, pos.z, 1};
  return m;
}

void make_case(Rng& r, Case& c) {
  c = Case{};
  c.mode = int(r.next() % 7);
  c.maxAngle = r.chance(70) ? 0.785398f : r.chance(10) ? r.f(10.0f) : r.uni(0.0f, 3.2f);
  GraspInput& in = c.in;
  in.f7c0 = r.chance(10) ? (1u << 27) | uint32_t(r.next()) : uint32_t(r.next()) & ~(1u << 27);
  in.f7d4 = r.chance(60) ? r.uni(0.0f, 0.05f) : r.chance(5) ? 0.05f : r.f(1.0f);
  in.f760 = r.dir();
  in.f802 = r.chance(20) ? 0x80 | uint8_t(r.next()) : uint8_t(r.next()) & 0x7f;
  in.heroY = r.f(100.0f);
  in.cache1c0 = r.chance(50);
  GraspContact& k = in.contact;
  k.touched = r.chance(90);
  k.entity = uint32_t(r.next());
  k.point = r.v(100.0f);
  k.normal = r.dir();
  if (r.chance(70)) k.normal.y *= r.uni(0.0f, 0.4f);
  if (r.chance(3)) k.normal = {0.0f, r.f(1.0f), 0.0f};
  k.flags = r.chance(60) ? 0x6bf : r.chance(50) ? 0x43f : uint32_t(r.next());
  k.moveTime = r.chance(85) ? r.uni(0.008f, 0.05f) : r.f(0.05f);
  Vec3 vd = r.chance(80) ? Vec3{-k.normal.x + r.uni(-0.5f, 0.5f), r.uni(-1.0f, 0.3f), -k.normal.z + r.uni(-0.5f, 0.5f)}
                         : r.v(1.0f);
  const float sp = r.chance(5) ? 0.0f : r.uni(0.0f, 30.0f);
  k.move = {vd.x * sp * k.moveTime, vd.y * sp * k.moveTime, vd.z * sp * k.moveTime};
  if (r.chance(3)) k.move = r.v(1.0f);
  c.a = r.chance(50) ? -1.0f : r.chance(5) ? r.f(2.0f) : r.uni(-0.2f, 1.5f);
  c.p3 = r.chance(30);
  c.p4 = r.chance(70) ? -0.9f : r.uni(-1.0f, 1.0f);
  c.p5 = r.chance(50) ? 0 : uint8_t(r.next());
  c.actor = r.chance(50);
  c.actor88 = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
  c.comp = r.chance(50);
  c.refuses = r.chance(50);
  c.wallRunRet = r.chance(30);
  c.ledgeRet = r.chance(20);
  c.fallRet = r.chance(30);
  c.reqRet = r.chance(80);
  c.entPoint = r.v(100.0f);
  c.entDir = r.v(1.0f);
  c.hitN = r.chance(80) ? k.normal : r.dir();
  if (r.chance(10)) c.hitN.y = r.uni(-0.35f, 0.35f);
  if (r.chance(3)) c.hitN = {0.0f, r.f(1.0f), 0.0f};
  {
    const float sp = r.uni(0.0f, 40.0f), dn = r.chance(70) ? r.uni(-0.2f, 0.6f) : r.uni(-1.5f, 1.5f);
    const Vec3 h{-c.hitN.x + r.uni(-0.4f, 0.4f), 0.0f, -c.hitN.z + r.uni(-0.4f, 0.4f)};
    c.vel = r.chance(90) ? Vec3{h.x * sp, (r.chance(50) ? -dn : dn) * sp, h.z * sp} : r.v(30.0f);
  }
  if (c.mode == 5 && r.chance(30)) k.flags = r.chance(50) ? k.flags | 0x200u : k.flags & ~0x200u;

  c.type = r.chance(30) ? (r.chance(50) ? 0x12u : 0x3bu) : r.chance(10) ? 0x33u : uint32_t(r.next() % 0x40);
  c.f36a = r.chance(20);
  c.ret668 = r.chance(50);
  c.t = r.chance(90) ? r.uni(0.0f, 1.6f) : r.f(1.0f);

  c.surf = r.chance(80);
  c.enterRet = r.chance(50);
  c.P = r.v(100.0f);
  c.N = r.dir();
  c.ent = uint32_t(r.next());
  c.u5c = uint32_t(r.next());
  c.f58 = r.f(1.0f);

  GraspShared& s = c.sh;
  if (r.chance(50)) {
    std::memcpy(&s.entity, (const void*)RVA(0xa019980), sizeof s.entity);
  } else {
    Mat4 e = rand_rot(r, r.v(50.0f));
    for (int i = 0; i < 4; ++i) s.entity.r[i] = e.r[i];
  }
  s.localPoint = r.v(100.0f);
  s.localNormal = r.dir();
  s.localFwd = r.dir();
  s.point = r.v(1.0f), s.normal = r.v(1.0f), s.fwd = r.v(1.0f);
  s.speed = r.chance(90) ? r.uni(8.0f, 25.0f) : r.f(10.0f);
  s.clip = uint8_t(r.next() % 3);
  s.hands = uint8_t(r.chance(50));
  s.useNormal = uint8_t(r.chance(50));
  s.keepClip = uint8_t(r.chance(30));
  for (uint32_t& h : s.test) h = r.chance(10) ? 0xffff : uint32_t(r.next() & 0xffff);
  c.heroXform = r.chance(90);
  c.hero = rand_rot(r, r.chance(50) ? Vec3{s.localPoint.x + r.uni(-2, 2), s.localPoint.y + r.uni(-2, 2),
                                            s.localPoint.z + r.uni(-2, 2)}
                                     : r.v(100.0f));
  if (!c.heroXform) std::memcpy(&c.hero, (const void*)RVA(0xa019980), sizeof c.hero);
  for (bool& h : c.hit) h = r.chance(75);
  c.nearEnd = r.chance(50);
  c.dt = r.chance(90) ? r.uni(0.005f, 0.05f) : r.f(0.1f);
  c.feetReach = r.f(2.0f);

  c.cfg[0] = r.chance(70) ? 1.0f : r.uni(0.0f, 2.0f);
  c.cfg[1] = r.chance(70) ? 0.2f : r.uni(0.0f, 1.0f);
  c.cfg[2] = r.chance(70) ? 0.2f : r.uni(0.0f, 1.0f);
  c.cfg[3] = r.chance(70) ? 0.5f : r.uni(0.0f, 1.0f);
  if (c.mode == 4 && r.chance(20)) c.t = c.cfg[r.next() % 4];
  if (c.mode == 4 && r.chance(5)) c.t = r.chance(50) ? 0.65f : 0.1f;
  c.loc.normal = r.dir();
  c.loc.flags = r.chance(50) ? 0x6bf : uint32_t(r.next());
  if (r.chance(20)) c.loc.flags &= ~0x280u;
  c.loc.f1a4 = uint8_t(r.chance(25));
  c.loc.f1a5 = uint8_t(r.chance(70));
  c.locActor = r.chance(50);
  Mat4 em = rand_rot(r, r.v(50.0f));
  std::memcpy(c.actorM, &em, 64);
  for (int i = 0; i < 3; ++i) c.actorM[0x1c + i] = r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(1.0f);
  c.hands = r.chance(70);
  c.buttons = r.chance(80);
  for (bool& p : c.press) p = r.chance(15);
  c.stick = r.chance(30) ? 0.0f : r.chance(5) ? 0.1f : r.uni(0.0f, 1.0f);
  c.stickDir = r.dir();
  for (bool& x : c.ret) x = r.chance(12);
}

void setup_original(const Case& c) {
  uint8_t* tm = g_tm;
  std::memcpy(tm + 0x7c0, &c.in.f7c0, 4);
  std::memcpy(tm + 0x7d4, &c.in.f7d4, 4);
  put_vec(tm, 0x760, c.in.f760);
  tm[0x802] = c.in.f802;
  std::memcpy(tm + 0x714, &c.in.heroY, 4);
  void* p = c.in.cache1c0 ? (void*)g_hitObj : nullptr;
  std::memcpy(g_cache + 0x1c0, &p, 8);
  const GraspContact& k = c.in.contact;
  g_mover[0x1a8] = k.touched;
  std::memcpy(g_mover + 0x15c, &k.entity, 4);
  put_vec(g_mover, 0x160, k.point);
  put_vec(g_mover, 0x16c, k.normal);
  std::memcpy(g_mover + 0x184, &k.flags, 4);
  put_vec(g_mover, 0x2bc, k.move);
  std::memcpy(g_mover + 0x450, &k.moveTime, 4);
  std::memset(g_req, 0xcd, sizeof g_req);
  g_reqSeen = false;
  std::memcpy(g_dodgecfg + 0x64, &c.maxAngle, 4);

  std::memcpy(g_drv + 0x354, &c.type, 4);
  g_drv[0x36a] = c.f36a;

  const GraspShared& s = c.sh;
  std::memcpy(g_sh + 0x100, s.test, 12);
  std::memcpy(g_sh + 0x110, &s.entity, 0x40);
  put_vec(g_sh, 0x190, s.point);
  put_vec(g_sh, 0x19c, s.localPoint);
  put_vec(g_sh, 0x1a8, s.normal);
  put_vec(g_sh, 0x1b4, s.localNormal);
  put_vec(g_sh, 0x1c0, s.fwd);
  put_vec(g_sh, 0x1cc, s.localFwd);
  std::memcpy(g_sh + 0x1d8, &s.speed, 4);
  g_sh[0x1dc] = s.clip, g_sh[0x1dd] = s.hands, g_sh[0x1de] = s.useNormal, g_sh[0x1df] = s.keepClip;
  std::memcpy(g_heroMat, &c.hero, 64);
  g_heroActor = c.heroXform ? (void*)g_heroMat : nullptr;
  std::memcpy(g_mm + 0xd98, &c.feetReach, 4);
  g_resultIdx = 0;
  g_nextHandle = 0x100;

  std::memcpy(g_cfgblk + 0x80, c.cfg, 16);
  put_vec(g_ld, 0x194, c.loc.normal);
  std::memcpy(g_ld + 0x1a0, &c.loc.flags, 4);
  g_ld[0x1a4] = c.loc.f1a4, g_ld[0x1a5] = c.loc.f1a5;
  std::memcpy(g_actorM, c.actorM, sizeof g_actorM);
  g_shared2[0x1dd] = c.hands;
  p = c.buttons ? (void*)g_buttons : nullptr;
  std::memcpy(g_ldcache + 0x68, &p, 8);
  std::memset(g_fallReq, 0xcd, sizeof g_fallReq);
  g_olog = Log{};
}

using TransFn = MSABI bool (*)(void*, float, uint64_t, float, uint64_t);
using Vf33Fn = MSABI bool (*)(void*);
using HunterFn = MSABI bool (*)(void*, uint32_t, float);
using BatchFn = MSABI void (*)(void*, float);
using CheckFn = MSABI bool (*)(void*);
using SwingFn = MSABI bool (*)(void*, const Vec3*, const uint8_t*);

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

void port_request_bytes(const GraspRequest& q, uint8_t* b) {
  std::memcpy(b + 0x24, &q.entity, 4);
  put_vec(b, 0x2c, q.point);
  put_vec(b, 0x38, q.normal);
  b[0x44] = q.b44, b[0x45] = q.b45, b[0x46] = q.b46;
  std::memcpy(b + 0x48, &q.flags, 4);
}

std::string compare_shared(const GraspShared& s) {
  std::string why;
  auto vec = [&](size_t off, const Vec3& v, const char* n) {
    if (std::memcmp(g_sh + off, &v, 12)) why += std::string(" ") + n;
  };
  if (std::memcmp(g_sh + 0x100, s.test, 12)) why += " test";
  vec(0x190, s.point, "point");
  vec(0x1a8, s.normal, "normal");
  vec(0x1c0, s.fwd, "fwd");
  if (g_sh[0x1dc] != s.clip) why += " clip";
  if (g_sh[0x1dd] != s.hands) why += " hands";
  return why;
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, taken = 0, reqs = 0, mode[7] = {}, falls = 0, crawls = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    make_case(r, g_case);
    const Case& c = g_case;
    setup_original(c);
    Log plog;
    bool o = false, p = false;
    std::string why;
    switch (c.mode) {
      case 0: {
        PortTransition pc(plog);
        o = ((TransFn)RVA(0x112c300))(g_tm, c.a, c.p3, c.p4, c.p5);
        p = TransitionWallGrasp(c.in, c.a, c.p3, c.p4, c.p5, pc);
        if (g_reqSeen != pc.reqSeen) why += " request-seen";
        if (g_reqSeen && pc.reqSeen) {
          reqs++;
          uint8_t b[0x80];
          std::memcpy(b, g_req, sizeof b);
          port_request_bytes(pc.req, b);
          if (std::memcmp(b + 0x24, g_req + 0x24, 0x23) || std::memcmp(b + 0x48, g_req + 0x48, 4)) why += " request";
        }
        break;
      }
      case 6: {
        PortTransition pc(plog);
        using DodgeFn = MSABI bool (*)(void*);
        o = ((DodgeFn)RVA(0x112cac0))(g_tm);
        p = TransitionDodgeWallGrasp(c.in, c.maxAngle, pc);
        if (g_reqSeen != pc.reqSeen) why += " request-seen";
        if (g_reqSeen && pc.reqSeen) {
          reqs++;
          uint8_t b[0x80];
          std::memcpy(b, g_req, sizeof b);
          port_request_bytes(pc.req, b);
          if (std::memcmp(b + 0x24, g_req + 0x24, 0x23) || std::memcmp(b + 0x48, g_req + 0x48, 4)) why += " request";
        }
        break;
      }
      case 5: {
        PortTransition pc(plog);
        uint8_t hit[0x40];
        for (int b = 0; b < 0x40; ++b) hit[b] = uint8_t(r.next());
        std::memcpy(hit, &c.hitN, 12);
        o = ((SwingFn)RVA(0x112c7e0))(g_tm, &c.vel, hit);
        p = TransitionSwingWallGrasp(c.in, c.vel, c.hitN, pc);
        if (g_reqSeen != pc.reqSeen) why += " request-seen";
        if (g_reqSeen && pc.reqSeen) {
          reqs++;
          uint8_t b[0x80];
          std::memcpy(b, g_req, sizeof b);
          port_request_bytes(pc.req, b);
          if (std::memcmp(b + 0x24, g_req + 0x24, 0x23) || std::memcmp(b + 0x48, g_req + 0x48, 4)) why += " request";
        }
        break;
      }
      case 1: {
        o = ((Vf33Fn)RVA(0x12ea880))(g_drv);
        float a;
        if (JumpGraspArg(c.type, c.f36a, c.t, &a)) {
          plog.add(kTm668, W(fb(a), 0u, fb(-0.9f), 0u));
          p = c.ret668;
        }
        break;
      }
      case 2: {
        PortHunter ph(plog);
        o = ((HunterFn)RVA(0x1122a00))(g_tm, c.u5c, c.f58);
        p = HunterCrawlEnter(c.u5c, c.f58, ph);
        break;
      }
      case 3: {
        ((BatchFn)RVA(0x1340c30))(g_sh, c.dt);
        GraspShared s = c.sh;
        PortBatch pb(plog, 0x100);
        GraspBatch(s, c.hero, c.dt, pb);
        why += compare_shared(s);
        break;
      }
      default: {
        PortCheck pk(plog);
        o = ((CheckFn)RVA(0x13411d0))(g_ld);
        p = GraspCheckTransitions(c.loc, pk);
        bool fell = false;
        for (const Call& k : g_olog.calls) fell |= k.kind == kFall;
        falls += fell;
        for (const Call& k : g_olog.calls) crawls += k.kind == kTm508;
        if (fell) {
          // The constructor leaves +0x15..+0x17, +0x55..+0x57, +0x99 bits 4..7 and +0x9a..+0x9f as they were.
          std::memset(g_fallReq + 0x15, 0, 3);
          std::memset(g_fallReq + 0x55, 0, 3);
          g_fallReq[0x99] &= 0x0f;
          std::memset(g_fallReq + 0x9a, 0, 6);
          if (std::memcmp(g_fallReq, &pk.req, 0xa0)) why += " fall-request";
        }
        break;
      }
    }
    mode[c.mode]++;
    taken += o;
    if (o != p) why += " return";
    if (g_olog.calls != plog.calls) why += " calls";
    if (!why.empty()) {
      bad++;
      std::fprintf(stderr, "case %ld mode %d:%s (orig %d port %d)\n", i, c.mode, why.c_str(), o, p);
      if (why.find("calls") != std::string::npos) {
        dump_log("orig", g_olog);
        dump_log("port", plog);
      }
    }
  }
  std::printf("wallcrawl_grasp_oracle: %ld cases (transition %ld, vf33 %ld, vf161 %ld, batch %ld, check %ld, swing %ld, "
              "dodge %ld), %ld true, %ld requests, %ld falls, %ld crawl calls, %ld mismatches\n",
              n, mode[0], mode[1], mode[2], mode[3], mode[4], mode[5], mode[6], taken, reqs, falls, crawls, bad);
  return bad ? 1 : 0;
}
