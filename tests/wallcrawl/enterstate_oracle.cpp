// Oracle test of port/wallcrawl/enterstate.cpp: runs the original HeroStateWallCrawlEnter (OnEnter 0x13e0cd0 with
// the setup 0x13e15e0, motion 0x13e2380, entity refresh 0x13e28b0, OnExit 0x13e1110) and
// HeroStateWallCrawlEnterLocal (OnEnter 0x13e2960, CheckTransitions 0x13e2ac0, frame 0x13e38e0, frame batch
// 0x13e2f70, OnExit 0x13e2db0) from Spider-Man2.exe (mapped at 0x140000000) with the math leaves real (Mul,
// MatSlerp, QuatToMat, MulMat3, Inverse, the basis builders, AngleBetween, 0x13e21d0, 0x13e20f0) and every engine
// call patched to a recorder that answers from the step's answers; the port answers from the same answers. Each
// case runs both OnEnters, up to four frames and both OnExits on the same objects. Compared after every step:
// the return value, the ordered call logs with their arguments, the shared state +0x100..+0x2a0, the driver
// +0x140..+0x160, the mover and camera fields the states write. Needs the game files.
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
#include "msm2/wallcrawl_enterstate.h"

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
  Vec3 unit() {
    for (;;) {
      Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
      if (l > 1e-2f && l <= 1.0f) return {d.x / l, d.y / l, d.z / l};
    }
  }
  Vec3 dir() {
    if (chance(5)) return v(1.0f);
    if (chance(10)) {
      Vec3 a{0, 0, 0};
      (&a.x)[next() % 3] = chance(50) ? 1.0f : -1.0f;
      return a;
    }
    return unit();
  }
  Quat quat() {
    if (chance(3)) return {f(1), f(1), f(1), f(1)};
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
      default: return uni(0.0f, hi);
    }
  }
};

const uint32_t kEvents[6] = {0x3bff28c9, 0xafea2dde, 0x3425fd39, 0xa2db0e32, 0x2ae5c33, 0x4e54fa8f};
int event_index(uint32_t ev) {
  for (int i = 0; i < 6; i++)
    if (kEvents[i] == ev) return i;
  std::abort();
}

// Answers to the engine calls of one step.
struct Ans {
  bool actorX;
  Mat4 A;
  bool wallOk, cylOk;
  Mat4 E, entLocal[2];
  Vec3 P, N, entPoint, entDir;
  bool curClip, reqClip;
  ClipPhase phase;
  float ev[6], clipLen;
  RootMotion rm[3];
  uint32_t release, postId, resolved;
  bool graph, a0, a8;
  float animTime, tis;
  bool obj60, hero, obj1a0, obj2e8, mover, perchComp, hasNext, nextKeeps, nextIsCrawl, cam, obj2f8, obj140;
  uint16_t actor88;
  bool tm550, tm538, tm4c8, tm1138800, tm7a0, tm5a0, tm598, tm570, tm540, tm530, pressJ, pressZ;
};

// Handle copies are a fixed bijection so the two copied handles stay distinct.
uint32_t handle_copy(uint32_t h) { return h * 2654435761u + 0x1001u; }

#define KINDS(X)                                                                                              \
  X(BaseEnter) X(BaseExit) X(HandleCopy) X(EntMat) X(EntLocal) X(EntPoint) X(EntDir) X(WorldPoint)              \
  X(WorldDir) X(ClipHandle) X(ClipVar) X(Event) X(RootMotion) X(Release) X(AnimTime) X(Tis) X(GraphVar)         \
  X(GraphReq) X(GraphFlag) X(GraphRate) X(Input50) X(Input58) X(StateId) X(Post) X(On1a0) X(Off1a0)             \
  X(HeroFacing) X(Platform) X(PerchVel) X(PerchRelease) X(MoverUp) X(HeroMove) X(MoverPose) X(MoverFacing)      \
  X(Hunter2e8) X(S119e140) X(NextKeeps) X(ActorReset) X(TimeScale) X(DrvEnter) X(DrvExit) X(Resolve)            \
  X(Look2f8) X(Look2f8Off) X(Hero140) X(Hero140Off) X(Tm113) X(Tm550) X(Tm538) X(Tm4c8) X(Tm1138800) X(Tm7a0)    \
  X(Tm5a0) X(Tm598) X(Tm570) X(Tm540) X(Tm530) X(Pressed) X(CamF7de20) X(Cam1061090) X(CamF7df50)                \
  X(Cam105bf70) X(Subscribe) X(Cam1060870) X(CamF7e040) X(CamF7bfc0) X(Cam105c530) X(Look1) X(Look2) X(Cam120)   \
  X(NextIsCrawl) X(CrawlExit)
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
int g_oLocal, g_oRm;

// ---- original-side objects ----------------------------------------------------------------------------------

alignas(16) uint8_t g_S[0x2a0];
alignas(16) uint8_t g_D[0x160];
alignas(16) uint8_t g_data[0x80];
alignas(16) uint8_t g_actor[0x100];
alignas(16) Mat4 g_xform;
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_graph[0x100];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_hero[0x40];
alignas(16) uint8_t g_cam[0x900];
alignas(16) uint8_t g_tm[0x100];
alignas(16) uint8_t g_clipReq[0x440], g_clipCur[0x440];
struct FakeObj {
  void** vt;
  uint8_t pad[0x40];
};
void* g_vt60[0x20];
void* g_camvt[0x40];
void* g_tmvt[0x110];
FakeObj g_obj60, g_obj1a0, g_obj2e8, g_obj2f8, g_obj140, g_look, g_comp, g_buttons, g_resolved;
uint8_t g_wallEnt[0x10], g_cylEnt[0x10];

uint32_t ent_id(const void* e) { return e == g_wallEnt ? 1u : e == g_cylEnt ? 2u : e ? 0xbadu : 0u; }
uint32_t clip_id(const void* c) { return c == g_clipReq ? 1u : c == g_clipCur ? 2u : c ? 0xbadu : 0u; }
uint32_t S_entity() { return *(uint32_t*)(g_S + 0x178); }
uint32_t D_cylinder() { return *(uint32_t*)(g_D + 0x140); }

MSABI void o_baseEnter(void* s, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseEnter);
}
MSABI void o_baseExit(void* s, void* next, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseExit, W(b32(next != nullptr)));
}
MSABI uint32_t* o_handlecopy(const uint32_t* h, uint32_t* out) {
  g_olog.add(kHandleCopy, W(*h));
  *out = handle_copy(*h);
  return out;
}
MSABI void* o_lookup(const uint32_t* h) {
  if (*h == S_entity()) return g_a.wallOk ? g_wallEnt : nullptr;
  if (*h == D_cylinder()) return g_a.cylOk ? g_cylEnt : nullptr;
  return nullptr;
}
MSABI Mat4* o_entmat(void* e, Mat4* out) {
  g_olog.add(kEntMat, W(ent_id(e)));
  *out = g_a.E;
  return out;
}
MSABI Mat4* o_entlocal(Mat4* out, const Mat4* m, void* e) {
  g_olog.add(kEntLocal, W(ent_id(e), *m));
  *out = g_a.entLocal[g_oLocal++ & 1];
  return out;
}
MSABI Vec3* o_entpoint(Vec3* out, const Vec3* p, void* e) {
  g_olog.add(kEntPoint, W(ent_id(e), *p));
  *out = g_a.entPoint;
  return out;
}
MSABI Vec3* o_entdir(Vec3* out, const Vec3* d, void* e) {
  g_olog.add(kEntDir, W(ent_id(e), *d));
  *out = g_a.entDir;
  return out;
}
MSABI Vec3* o_worldpoint(Vec3* out, const Vec3* p, const uint32_t* h) {
  g_olog.add(kWorldPoint, W(*h, *p));
  *out = g_a.P;
  return out;
}
MSABI Vec3* o_worlddir(Vec3* out, const Vec3* d, const uint32_t* h) {
  g_olog.add(kWorldDir, W(*h, *d));
  *out = g_a.N;
  return out;
}
MSABI uint32_t* o_curhandle(void* g, uint32_t* out, uint64_t a) {
  if (g != g_graph + 0x70 || b8(a)) std::abort();
  *out = 0xc2c2;
  return out;
}
MSABI uint32_t* o_cliphandle(void* g, uint32_t* out, uint32_t hash, uint64_t a) {
  if (g != g_graph || b8(a)) std::abort();
  g_olog.add(kClipHandle, W(hash));
  *out = 0xc1c1;
  return out;
}
MSABI void* o_clipent(void* table, uint32_t h) {
  if (table != (void*)RVA(0xba9da60)) std::abort();
  if (h == 0xc1c1) return g_a.reqClip ? g_clipReq : nullptr;
  if (h == 0xc2c2) return g_a.curClip ? g_clipCur : nullptr;
  std::abort();
}
MSABI void o_clipvar(void* clip, float v, uint32_t hash) { g_olog.add(kClipVar, W(clip_id(clip), fb(v), hash)); }
MSABI float o_event(void* actor, void* clip, uint32_t ev) {
  if (actor != g_actor) std::abort();
  g_olog.add(kEvent, W(clip_id(clip), ev));
  return g_a.ev[event_index(ev)];
}
MSABI RootMotion* o_rootmotion(void* clip, RootMotion* out, float t0, float t1, uint64_t flag) {
  g_olog.add(kRootMotion, W(clip_id(clip), fb(t0), fb(t1), b32(flag)));
  *out = g_a.rm[g_oRm++ % 3];
  return out;
}
MSABI void o_release(void* g, uint32_t id) {
  if (g != g_graph) std::abort();
  g_olog.add(kRelease, W(id));
}
MSABI float o_animtime(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimTime, W(b8(a)));
  return g_a.animTime;
}
MSABI float o_tis(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kTis);
  return g_a.tis;
}
MSABI void o_graphvar(void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphVar, W(hash, fb(v)));
}
MSABI void* o_graphreq(void* g, void* out, uint32_t anim, uint64_t r9, float s20, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphReq, W(anim, b32(r9), fb(s20), b32(s28)));
  return out;
}
MSABI void o_graphflag(void* g, uint32_t hash, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphFlag, W(hash, b8(a)));
}
MSABI void o_graphrate(void* g, float r, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphRate, W(fb(r), b8(a)));
}
MSABI void o_input50(void* o, uint64_t a, uint64_t b, float c) {
  if (o != &g_obj60) std::abort();
  g_olog.add(kInput50, W(b8(a), b32(b), fb(c)));
}
MSABI void o_input58(void* o, uint64_t a, uint64_t b) {
  if (o != &g_obj60) std::abort();
  g_olog.add(kInput58, W(b8(a), b32(b)));
}
MSABI uint32_t* o_stateid(void* s, uint32_t* out) {
  if (s != g_S) std::abort();
  *out = g_a.postId;
  return out;
}
MSABI void o_post(void* t, uint32_t hash, uint32_t id, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30,
                  uint64_t s38, uint64_t s40, float s48, float s50, uint64_t s58, uint64_t s60) {
  if (t != (void*)RVA(0xbb51c20)) std::abort();
  g_olog.add(kPost, W(hash, id, b32(r9), b32(s20), b8(s28), uint32_t(s30), uint32_t(s30 >> 32), b32(s38), b8(s40),
                      fb(s48), fb(s50), uint32_t(s58), uint32_t(s58 >> 32), uint32_t(s60), uint32_t(s60 >> 32)));
}
MSABI void o_on1a0(void* o, uint32_t a) {
  if (o != &g_obj1a0) std::abort();
  g_olog.add(kOn1a0, W(a));
}
MSABI void o_off1a0(void* o, uint32_t a) {
  if (o != &g_obj1a0) std::abort();
  g_olog.add(kOff1a0, W(a));
}
MSABI void o_herofacing(void* h, const Vec3* v, uint64_t a) {
  if (h != g_hero) std::abort();
  g_olog.add(kHeroFacing, W(*v, b8(a)));
}
MSABI void o_platform(void* s, void*, uint32_t h) {
  if (s != g_S) std::abort();
  g_olog.add(kPlatform, W(h));
}
MSABI void* o_findcomp(void* actor, void* cls, uint64_t a) {
  if (actor != g_actor || cls != (void*)RVA(0xb21dc00) || b8(a)) std::abort();
  return g_a.perchComp ? &g_comp : nullptr;
}
MSABI void* o_complist(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58) || cls != (void*)RVA(0xb21dc00)) std::abort();
  return g_a.perchComp ? &g_comp : nullptr;
}
MSABI void o_perchvel(void* c, const Vec3* v) {
  if (c != &g_comp) std::abort();
  g_olog.add(kPerchVel, W(*v));
}
MSABI void o_perchrelease(void* c, uint64_t a) {
  if (c != &g_comp) std::abort();
  g_olog.add(kPerchRelease, W(b8(a)));
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_heromove(void* h, const Vec3* d, uint64_t a, float b, uint64_t c, uint64_t e) {
  if (h != g_hero) std::abort();
  g_olog.add(kHeroMove, W(*d, b8(a), fb(b), b8(c), b8(e)));
}
MSABI void o_moverpose(void* m, const Vec3* d, const Mat3* r) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverPose, W(*d, *r, *(uint32_t*)(g_mover + 0x77c)));
}
MSABI void o_moverfacing(void* m, const Vec3* v) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverFacing, W(*v));
}
MSABI void o_2e8(void* o) {
  if (o != &g_obj2e8) std::abort();
  g_olog.add(kHunter2e8);
}
MSABI void o_119e140(void* s, uint64_t a) {
  if (s != g_S) std::abort();
  g_olog.add(kS119e140, W(b8(a)));
}
MSABI bool o_nextkeeps(void* next, void* d) {
  if (!next || d != g_data) std::abort();
  g_olog.add(kNextKeeps);
  return g_a.nextKeeps;
}
MSABI void o_actorreset(void* actor, uint64_t a, uint64_t b) {
  if (actor != g_actor) std::abort();
  g_olog.add(kActorReset, W(b8(a), b8(b)));
}
MSABI void o_timescale(void* h, float v) {
  if (h != g_hero) std::abort();
  g_olog.add(kTimeScale, W(fb(v)));
}
MSABI void o_drvEnter(void* d, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvEnter);
}
MSABI void o_drvExit(void* d, void*, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvExit);
}
MSABI void* o_resolve1(const uint32_t* h) {
  g_olog.add(kResolve, W(*h));
  return &g_resolved;
}
MSABI uint32_t* o_resolve2(uint32_t* out, void* p) {
  if (p != &g_resolved) std::abort();
  *out = g_a.resolved;
  return out;
}
MSABI void o_look2f8(void* o, const Mat3* m) {
  if (o != &g_obj2f8) std::abort();
  g_olog.add(kLook2f8, W(*m));
}
MSABI void o_look2f8off(void* o) {
  if (o != &g_obj2f8) std::abort();
  g_olog.add(kLook2f8Off);
}
MSABI void o_hero140(void* o, const Vec3* n) {
  if (o != &g_obj140) std::abort();
  g_olog.add(kHero140, W(*n));
}
MSABI void o_hero140off(void* o) {
  if (o != &g_obj140) std::abort();
  g_olog.add(kHero140Off);
}
MSABI void* o_shared(void* d) {
  if (d != g_D) std::abort();
  return g_S;
}
MSABI void o_tm113(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm113);
}
MSABI bool o_tm550(void* tm, uint32_t h, uint64_t a) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm550, W(h, b32(a)));
  return g_a.tm550;
}
MSABI bool o_tm538(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm538, W(b8(a), b8(b)));
  return g_a.tm538;
}
MSABI bool o_tm4c8(void* tm, uint64_t a) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm4c8, W(b8(a)));
  return g_a.tm4c8;
}
MSABI bool o_tm1138800(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm1138800);
  return g_a.tm1138800;
}
MSABI bool o_tm7a0(void* tm, uint64_t a, const Vec3* up) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm7a0, W(b8(a), *up));
  return g_a.tm7a0;
}
MSABI bool o_tm5a0(void* tm, uint64_t a, uint64_t b, uint64_t c) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm5a0, W(b8(a), b8(b), b8(c)));
  return g_a.tm5a0;
}
MSABI bool o_tm598(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm598, W(b8(a), b8(b)));
  return g_a.tm598;
}
MSABI bool o_tm570(void* tm, float a, uint64_t b, uint64_t c) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm570, W(fb(a), b8(b), b8(c)));
  return g_a.tm570;
}
MSABI bool o_tm540(void* tm, uint32_t h, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm540, W(h, b8(a), b8(b)));
  return g_a.tm540;
}
MSABI bool o_tm530(void* tm, float f, void* e, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm530, W(fb(f), ent_id(e), b8(a), b32(b), b8(c), b8(d)));
  return g_a.tm530;
}
MSABI bool o_pressed(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != &g_buttons) std::abort();
  g_olog.add(kPressed, W(hash, fb(win), b8(a), b8(c)));
  return hash == 0xd69724b0 ? g_a.pressJ : g_a.pressZ;
}
MSABI void o_camf7de20(uint8_t* c, const Vec3* up, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7de20, W(*up, b8(a)));
}
MSABI void o_cam1061090(void* c, uint64_t a, const Vec3* p, uint32_t b) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam1061090, W(b8(a), *p, b, *(uint32_t*)(g_cam + 0x80), *(uint32_t*)(g_cam + 0x84)));
}
MSABI void o_camf7df50(uint8_t* c, uint32_t a, uint32_t b) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7df50, W(a, b));
}
MSABI void o_cam105bf70(void* c, float t, const Vec3* z, uint64_t a, uint64_t b) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam105bf70, W(fb(t), *z, b8(a), b8(b)));
}
MSABI void o_subscribe(void* d, const uint8_t* sub) {
  if (d != g_D) std::abort();
  uint64_t fn;
  std::memcpy(&fn, sub, 8);
  g_olog.add(kSubscribe, W(uint32_t(fn - g_exe.base), *(uint32_t*)(sub + 8), *(uint32_t*)(sub + 12),
                           *(uint32_t*)(sub + 16), *(uint32_t*)(sub + 0x18), *(uint32_t*)(sub + 0x1c),
                           *(uint32_t*)(sub + 0x20), *(uint32_t*)(sub + 0x24), *(uint32_t*)(sub + 0x28)));
}
MSABI void o_cam1060870(void* c, uint64_t a, uint64_t b, uint64_t d) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam1060870, W(b8(a), b8(b), b8(d), uint32_t(g_cam[0x308])));
}
MSABI void o_camf7e040(uint8_t* c) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7e040);
}
MSABI void o_camf7bfc0(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7bfc0, W(b8(a)));
}
MSABI void o_cam105c530(void* c) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam105c530);
}
MSABI void o_look1(void* l, uint64_t a) {
  if (l != &g_look) std::abort();
  g_olog.add(kLook1, W(b8(a)));
}
MSABI void o_look2(void* l, const Vec3* v) {
  if (l != &g_look) std::abort();
  g_olog.add(kLook2, W(*v));
}
MSABI void* o_cam120(void* c, void* out, uint64_t a) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam120, W(b8(a)));
  return out;
}
MSABI bool o_nextiscrawl(void*, void* d) {
  if (d != g_data) std::abort();
  g_olog.add(kNextIsCrawl);
  return g_a.nextIsCrawl;
}
MSABI void o_crawlexit(void* actor, void*, void* d) {
  if (actor != g_actor || d != g_data) std::abort();
  g_olog.add(kCrawlExit);
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      {0x13e0cf8, (void*)&o_baseEnter}, {0x13e1320, (void*)&o_baseExit}, {0x13e0df1, (void*)&o_handlecopy},
      {0x13e298a, (void*)&o_handlecopy}, {0x13e0ec2, (void*)&o_entmat}, {0x13e28d5, (void*)&o_entmat},
      {0x13e1683, (void*)&o_entlocal}, {0x13e188a, (void*)&o_entlocal}, {0x13e1c33, (void*)&o_entpoint},
      {0x13e1e2c, (void*)&o_entpoint}, {0x13e2060, (void*)&o_entdir}, {0x13e16b0, (void*)&o_worldpoint},
      {0x13e16c2, (void*)&o_worlddir}, {0x13e2a11, (void*)&o_worlddir}, {0x13e1aa1, (void*)&o_curhandle},
      {0x13e23fb, (void*)&o_curhandle}, {0x13e3ae7, (void*)&o_curhandle}, {0x13e1c04, (void*)&o_cliphandle},
      {0x13e1ab3, (void*)&o_clipent}, {0x13e1c12, (void*)&o_clipent}, {0x13e240d, (void*)&o_clipent},
      {0x13e3af6, (void*)&o_clipent}, {0x13e1c6d, (void*)&o_clipvar}, {0x13e1c7f, (void*)&o_event},
      {0x13e1caf, (void*)&o_event}, {0x13e1cd7, (void*)&o_event}, {0x13e1d0d, (void*)&o_event},
      {0x13e3b10, (void*)&o_event}, {0x13e3b3e, (void*)&o_event}, {0x13e1d5c, (void*)&o_rootmotion},
      {0x13e1d87, (void*)&o_rootmotion}, {0x13e243f, (void*)&o_rootmotion}, {0x13e2083, (void*)&o_release},
      {0x13e241a, (void*)&o_animtime}, {0x13e2b09, (void*)&o_animtime}, {0x13e3aa9, (void*)&o_animtime},
      {0x13e2459, (void*)&o_tis}, {0x13e0f54, (void*)&o_graphvar}, {0x13e0f81, (void*)&o_graphreq},
      {0x13e0f91, (void*)&o_graphflag}, {0x13e0fb0, (void*)&o_graphrate}, {0x13e0fe7, (void*)&o_stateid},
      {0x13e102d, (void*)&o_post}, {0x13e1045, (void*)&o_on1a0}, {0x13e12bd, (void*)&o_off1a0},
      {0x13e1086, (void*)&o_herofacing}, {0x13e109d, (void*)&o_platform}, {0x13e10c7, (void*)&o_findcomp},
      {0x13e12e4, (void*)&o_complist}, {0x13e12ef, (void*)&o_complist}, {0x13e10e3, (void*)&o_perchvel},
      {0x13e12fe, (void*)&o_perchrelease}, {0x13e11df, (void*)&o_moverup}, {0x13e1241, (void*)&o_moverup},
      {0x13e2710, (void*)&o_moverup}, {0x13e27da, (void*)&o_heromove}, {0x13e2807, (void*)&o_moverpose},
      {0x13e1200, (void*)&o_moverfacing}, {0x13e1148, (void*)&o_2e8}, {0x13e117e, (void*)&o_119e140},
      {0x13e119a, (void*)&o_nextkeeps}, {0x13e124f, (void*)&o_actorreset}, {0x13e129a, (void*)&o_timescale},
      {0x13e2970, (void*)&o_drvEnter}, {0x13e2eb2, (void*)&o_drvExit}, {0x13e29eb, (void*)&o_resolve1},
      {0x13e29fb, (void*)&o_resolve2}, {0x13e2a63, (void*)&o_look2f8}, {0x13e2e5f, (void*)&o_look2f8off},
      {0x13e2a9f, (void*)&o_hero140}, {0x13e2e77, (void*)&o_hero140off}, {0x13e2af4, (void*)&o_shared},
      {0x13e302b, (void*)&o_shared}, {0x13e3926, (void*)&o_shared}, {0x13e2ae1, (void*)&o_tm113},
      {0x13e2c0c, (void*)&o_tm1138800}, {0x13e3ba3, (void*)&o_pressed}, {0x13e3bd1, (void*)&o_pressed},
      {0x13e3964, (void*)&o_camf7de20}, {0x13e39be, (void*)&o_cam1061090}, {0x13e39d3, (void*)&o_camf7df50},
      {0x13e39fe, (void*)&o_cam105bf70}, {0x13e3a6f, (void*)&o_subscribe}, {0x13e3a87, (void*)&o_cam1060870},
      {0x13e2e35, (void*)&o_cam1060870}, {0x13e2df5, (void*)&o_camf7e040}, {0x13e2e06, (void*)&o_camf7bfc0},
      {0x13e2e3d, (void*)&o_cam105c530}, {0x13e3004, (void*)&o_look1}, {0x13e3023, (void*)&o_look2},
      {0x13e2e82, (void*)&o_nextiscrawl}, {0x13e2e95, (void*)&o_crawlexit},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  for (uint64_t s : {0x13e0ead, 0x13e1672, 0x13e187a, 0x13e1c22, 0x13e1e0d, 0x13e1e1c, 0x13e2050, 0x13e28c3,
                     0x13e2b66, 0x13e2bc6, 0x13e2d54, 0x13e3a18})
    patch_call(s, (void*)&o_lookup);

  g_vt60[0x50 / 8] = (void*)&o_input50;
  g_vt60[0x58 / 8] = (void*)&o_input58;
  g_obj60.vt = g_vt60;
  g_camvt[0x120 / 8] = (void*)&o_cam120;
  g_tmvt[0x4c8 / 8] = (void*)&o_tm4c8;
  g_tmvt[0x530 / 8] = (void*)&o_tm530;
  g_tmvt[0x538 / 8] = (void*)&o_tm538;
  g_tmvt[0x540 / 8] = (void*)&o_tm540;
  g_tmvt[0x550 / 8] = (void*)&o_tm550;
  g_tmvt[0x570 / 8] = (void*)&o_tm570;
  g_tmvt[0x598 / 8] = (void*)&o_tm598;
  g_tmvt[0x5a0 / 8] = (void*)&o_tm5a0;
  g_tmvt[0x7a0 / 8] = (void*)&o_tm7a0;
  void* p;
  p = g_camvt, std::memcpy(g_cam, &p, 8);
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = &g_buttons, std::memcpy(g_tm + 0x60, &p, 8);
  p = g_graph, std::memcpy(g_cache + 0x50, &p, 8);
  p = &g_look, std::memcpy(g_cache + 0x2c8, &p, 8);
  // Startup initialisers completing the 3x3 identity at 0xa019950 and the 4x4 identity at 0xa019980.
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  // The static fallback position of the motion (0xac3cc60) as initialised by its first use.
  float init = FloatFromBits(0xc9800000);
  for (int i = 0; i < 3; i++) std::memcpy((void*)RVA(0xac3cc60 + 4 * i), &init, 4);
}

void set_ptr(uint8_t* base, size_t off, const void* v) { std::memcpy(base + off, &v, 8); }

// Places the step's answers in the original-side objects.
void apply(const Ans& a) {
  g_xform = a.A;
  set_ptr(g_actor, 0, a.actorX ? &g_xform : nullptr);
  *(uint16_t*)(g_actor + 0x88) = a.actor88;
  set_ptr(g_cache, 0x60, a.obj60 ? &g_obj60 : nullptr);
  set_ptr(g_cache, 0xf0, a.hero ? g_hero : nullptr);
  set_ptr(g_cache, 0xf8, a.mover ? g_mover : nullptr);
  set_ptr(g_cache, 0x108, a.cam ? g_cam : nullptr);
  set_ptr(g_cache, 0x140, a.obj140 ? &g_obj140 : nullptr);
  set_ptr(g_cache, 0x1a0, a.obj1a0 ? &g_obj1a0 : nullptr);
  set_ptr(g_cache, 0x2e8, a.obj2e8 ? &g_obj2e8 : nullptr);
  set_ptr(g_cache, 0x2f8, a.obj2f8 ? &g_obj2f8 : nullptr);
  set_ptr(g_cache, 0x50, a.graph ? g_graph : nullptr);
  g_graph[0xa0] = a.a0 ? 0x41 : 0x40;
  g_graph[0xa8] = a.a8 ? 0x3 : 0x2;
  for (uint8_t* c : {g_clipReq, g_clipCur}) {
    std::memcpy(c + 0x400, &a.clipLen, 4);
    std::memcpy(c + 0x42c, &a.release, 4);
  }
  std::memcpy(g_clipCur + 0x3d0, &a.phase, 16);
  std::memcpy(g_clipReq + 0x3d0, &a.phase, 16);
  g_olog = Log{};
  g_oLocal = g_oRm = 0;
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct MoverState {
  Vec3 f104;
  uint32_t f154, f624, f628, f77c;
};
struct CamState {
  uint32_t f80, f84;
  uint8_t f308;
  uint8_t f830[0x18];
};

struct PortWorld : EnterWorld {
  Log log;
  const Ans& a;
  const EnterShared& s;
  const EnterLocal& d;
  MoverState mv;
  CamState cam;
  int sel = 0, nLocal = 0, nRm = 0;
  PortWorld(const Ans& a_, const EnterShared& s_, const EnterLocal& d_, const MoverState& m, const CamState& c)
      : a(a_), s(s_), d(d_), mv(m), cam(c) {}

  uint32_t ent(uint32_t h) {
    if (h == s.entity) return a.wallOk ? 1 : 0;
    if (h == d.cylinder) return a.cylOk ? 2 : 0;
    return 0;
  }
  void SharedBaseOnEnter() override { log.add(kBaseEnter); }
  void SharedBaseOnExit() override { log.add(kBaseExit, W(b32(a.hasNext))); }
  uint32_t HandleCopy(uint32_t h) override {
    log.add(kHandleCopy, W(h));
    return handle_copy(h);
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
  Mat4 EntityMatrix(uint32_t h) override {
    uint32_t e = ent(h);
    if (e) {
      log.add(kEntMat, W(e));
      return a.E;
    }
    Mat4 m;
    std::memcpy(&m, (void*)RVA(0xa019980), sizeof m);
    return m;
  }
  Mat4 EntityLocal(uint32_t h, const Mat4& m) override {
    log.add(kEntLocal, W(ent(h), m));
    return a.entLocal[nLocal++ & 1];
  }
  Vec3 EntityPoint(uint32_t h, const Vec3& p) override {
    log.add(kEntPoint, W(ent(h), p));
    return a.entPoint;
  }
  Vec3 EntityDir(uint32_t h, const Vec3& v) override {
    log.add(kEntDir, W(ent(h), v));
    return a.entDir;
  }
  Vec3 WorldPoint(uint32_t h, const Vec3& p) override {
    log.add(kWorldPoint, W(h, p));
    return a.P;
  }
  Vec3 WorldDir(uint32_t h, const Vec3& v) override {
    log.add(kWorldDir, W(h, v));
    return a.N;
  }
  void MoverFlags(bool set) override {
    if (set)
      mv.f77c |= 0xa0, mv.f154 |= 5;
    else
      mv.f77c &= ~0xa0u, mv.f154 &= ~5u;
  }
  const ClipPhase* CurrentClipPhase() override { return a.curClip ? &a.phase : nullptr; }
  bool SelectCurrentClip() override {
    sel = a.curClip ? 2 : 0;
    return sel != 0;
  }
  bool SelectClip(uint32_t hash) override {
    log.add(kClipHandle, W(hash));
    sel = a.reqClip ? 1 : 0;
    return sel != 0;
  }
  void ClipVar(float v) override { log.add(kClipVar, W(uint32_t(sel), fb(v), 0xddb2b88cu)); }
  float ClipEvent(uint32_t ev) override {
    log.add(kEvent, W(uint32_t(sel), ev));
    return a.ev[event_index(ev)];
  }
  float ClipLength() override { return a.clipLen; }
  RootMotion ClipRootMotion(float t0, float t1) override {
    log.add(kRootMotion, W(uint32_t(sel), fb(t0), fb(t1), 0u));
    return a.rm[nRm++ % 3];
  }
  RootMotion CurrentRootMotion(float t1) override {
    log.add(kRootMotion, W(a.curClip ? 2u : 0u, fb(0.0f), fb(t1), 0u));
    return a.rm[nRm++ % 3];
  }
  void ClipRelease() override { log.add(kRelease, W(a.release)); }
  bool HasGraph() override { return a.graph; }
  float AnimTime() override {
    log.add(kAnimTime, W(0u));
    return a.animTime;
  }
  float TimeInState() override {
    log.add(kTis);
    return a.tis;
  }
  void GraphVar(uint32_t hash, float v) override { log.add(kGraphVar, W(hash, fb(v))); }
  void GraphRequest(uint32_t anim) override { log.add(kGraphReq, W(anim, 0u, fb(-1.0f), 0u)); }
  void GraphFlag(uint32_t hash) override { log.add(kGraphFlag, W(hash, 0u)); }
  void GraphRate(float r) override { log.add(kGraphRate, W(fb(r), 0u)); }
  void InputMode(bool on) override {
    if (!a.obj60) return;
    if (on)
      log.add(kInput50, W(1u, 3u, fb(0.0f)));
    else
      log.add(kInput58, W(1u, 3u));
  }
  void PostEnter() override {
    log.add(kPost, W(0xd3d581abu, a.postId, 0u, 0u, 0u, 0u, 0u, 0u, 1u, fb(0.0f), fb(0.0f), 0u, 0u, 0u, 0u));
  }
  void Hero1a0(bool on) override {
    if (on)
      log.add(kOn1a0, W(4u));
    else if (a.obj1a0)
      log.add(kOff1a0, W(4u));
  }
  void HeroFacing(const Vec3& r2) override {
    if (a.hero) log.add(kHeroFacing, W(r2, 1u));
  }
  void SetPlatform(uint32_t h) override { log.add(kPlatform, W(h)); }
  void PerchVelocity(const Vec3& v) override {
    if (a.perchComp) log.add(kPerchVel, W(v));
  }
  void PerchRelease() override {
    if (a.perchComp) log.add(kPerchRelease, W(0u));
  }
  void MoverUp(const Vec3& up) override { log.add(kMoverUp, W(up)); }
  void MoverModes(int32_t m628, int32_t m624) override { mv.f628 = m628, mv.f624 = m624; }
  void MoverF104(const Vec3& v) override { mv.f104 = v; }
  void HeroMove(const Vec3& v) override { log.add(kHeroMove, W(v, 1u, fb(0.0f), 1u, 0u)); }
  void MoverPose(const Vec3& disp, const Mat3& rot) override {
    mv.f77c |= 4;
    log.add(kMoverPose, W(disp, rot, mv.f77c));
  }
  void MoverFacing(const Vec3& r2) override { log.add(kMoverFacing, W(r2)); }
  bool HasMover() override { return a.mover; }
  void Hunter2e8() override {
    if (a.obj2e8) log.add(kHunter2e8);
  }
  void State119e140() override { log.add(kS119e140, W(1u)); }
  bool HasNext() override { return a.hasNext; }
  bool NextKeepsCrawl() override {
    log.add(kNextKeeps);
    return a.nextKeeps;
  }
  void ActorReset() override { log.add(kActorReset, W(0u, 0u)); }
  void HeroTimeScale() override {
    if (a.hero) log.add(kTimeScale, W(fb(0.0f)));
  }
  void DriverOnEnter() override { log.add(kDrvEnter); }
  void DriverOnExit() override { log.add(kDrvExit); }
  uint32_t ResolveHandle(uint32_t h) override {
    log.add(kResolve, W(h));
    return a.resolved;
  }
  void Look2f8(const Mat3& m) override {
    if (a.obj2f8) log.add(kLook2f8, W(m));
  }
  void Look2f8Off() override {
    if (a.obj2f8) log.add(kLook2f8Off);
  }
  void Hero140(const Vec3& n) override { log.add(kHero140, W(n)); }
  void Hero140Off() override {
    if (a.obj140) log.add(kHero140Off);
  }
  void Tm113df90() override { log.add(kTm113); }
  bool GraphA0() override { return a.a0; }
  bool GraphA8() override { return a.a8; }
  bool CylinderValid() override { return ent(d.cylinder) != 0; }
  bool Tm550(uint32_t h) override {
    log.add(kTm550, W(h, 2u));
    return a.tm550;
  }
  bool Tm538(bool x) override {
    log.add(kTm538, W(uint32_t(x), 0u));
    return a.tm538;
  }
  bool Tm4c8() override {
    log.add(kTm4c8, W(1u));
    return a.tm4c8;
  }
  bool Tm1138800() override {
    log.add(kTm1138800);
    return a.tm1138800;
  }
  bool Tm7a0(const Vec3& up) override {
    log.add(kTm7a0, W(1u, up));
    return a.tm7a0;
  }
  bool Tm5a0(bool zip) override {
    log.add(kTm5a0, W(uint32_t(zip), 0u, 0u));
    return a.tm5a0;
  }
  bool Tm598(bool jump) override {
    log.add(kTm598, W(uint32_t(jump), 0u));
    return a.tm598;
  }
  bool Tm570() override {
    log.add(kTm570, W(fb(0.0f), 0u, 1u));
    return a.tm570;
  }
  bool Tm540(uint32_t h) override {
    log.add(kTm540, W(h, 0u, 0u));
    return a.tm540;
  }
  bool Tm530(float f, uint32_t e) override {
    log.add(kTm530, W(fb(f), ent(e), 0u, 0u, 0u, 0u));
    return a.tm530;
  }
  bool Pressed(uint32_t hash) override {
    log.add(kPressed, W(hash, fb(0.2f), 0u, 0u));
    return hash == 0xd69724b0 ? a.pressJ : a.pressZ;
  }
  void CameraEnter(const Vec3& up, const Vec3& point, float time) override {
    log.add(kCamF7de20, W(up, 0u));
    std::memcpy(cam.f830, &up, 12);
    std::memcpy(cam.f830 + 12, &point, 12);
    cam.f80 = 3, cam.f84 = 2;
    log.add(kCam1061090, W(0u, point, 0x24u, cam.f80, cam.f84));
    log.add(kCamF7df50, W(2u, 1u));
    log.add(kCam105bf70, W(fb(time), Vec3{0, 0, 0}, 0u, 1u));
  }
  void CameraCylinder() override {
    uint32_t key = *(uint32_t*)RVA(0xba5b4d0), key2 = *(uint32_t*)RVA(0xba5b4d4);
    log.add(kSubscribe, W(0x13e3100u, 0u, 0u, 0u, key, key2, 0u, 0u, 0x10101u));
    cam.f308 = 1;
    log.add(kCam1060870, W(0u, 1u, 0u, uint32_t(cam.f308)));
  }
  void CameraExit(bool owned) override {
    if (!a.cam) return;
    if (owned) log.add(kCamF7e040);
    log.add(kCamF7bfc0, W(1u));
    std::memset(cam.f830, 0, sizeof cam.f830);
    cam.f308 = 0;
    log.add(kCam1060870, W(1u, 1u, 0u, 0u));
    log.add(kCam105c530);
  }
  void LookUp() override {
    log.add(kLook1, W(1u));
    log.add(kLook2, W(Vec3{0, 1, 0}));
  }
  void Cam120() override { log.add(kCam120, W(0u)); }
  bool NextIsCrawl() override {
    log.add(kNextIsCrawl);
    return a.nextIsCrawl;
  }
  void CrawlExit() override { log.add(kCrawlExit); }
};

// ---- cases --------------------------------------------------------------------------------------------------

void make_ans(Rng& r, Ans& a, int step, float len) {
  a.actorX = !r.chance(5);
  a.A = r.xform(50.0f);
  a.wallOk = !r.chance(15);
  a.cylOk = r.chance(50);
  a.E = r.chance(20) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}} : r.xform(50.0f);
  for (auto& m : a.entLocal) m = r.xform(5.0f);
  a.P = r.v(50.0f);
  a.N = r.dir();
  a.entPoint = r.v(5.0f);
  a.entDir = r.v(2.0f);
  a.curClip = !r.chance(20);
  a.reqClip = !r.chance(20);
  a.phase = {r.chance(30) ? -r.uni(0, 1) : r.f(1.0f), r.f(2.0f), r.f(2.0f), r.f(1.0f)};
  for (auto& e : a.ev) e = r.chance(30) ? -r.uni(0.0f, 1.0f) : r.time(2.0f);
  a.clipLen = r.time(3.0f);
  for (auto& m : a.rm) {
    m.valid = uint8_t(r.next());
    for (auto& b : m.pad1) b = uint8_t(r.next());
    m.q = r.quat();
    m.t = r.v(2.0f);
  }
  a.release = uint32_t(r.next());
  a.postId = uint32_t(r.next());
  a.resolved = uint32_t(r.next());
  a.graph = step != 2 || !r.chance(10);
  a.a0 = !r.chance(15);
  a.a8 = r.chance(15);
  a.animTime = r.chance(10) ? len : r.time(2.5f);
  a.tis = r.time(2.5f);
  a.obj60 = r.chance(70);
  // Objects the step uses without a null check are always present.
  a.hero = step == 1 || r.chance(80);
  a.obj1a0 = step == 0 || r.chance(80);
  a.obj2e8 = r.chance(60);
  a.mover = step != 3 || r.chance(85);
  a.perchComp = r.chance(70);
  a.hasNext = r.chance(80);
  a.nextKeeps = r.chance(50);
  a.nextIsCrawl = r.chance(50);
  a.cam = step != 4 || r.chance(85);
  a.obj2f8 = r.chance(70);
  a.obj140 = step != 4 || r.chance(85);
  a.actor88 = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
  a.tm550 = r.chance(30), a.tm538 = r.chance(30), a.tm4c8 = r.chance(30), a.tm1138800 = r.chance(30);
  a.tm7a0 = r.chance(20), a.tm5a0 = r.chance(20), a.tm598 = r.chance(20), a.tm570 = r.chance(30);
  a.tm540 = r.chance(30), a.tm530 = r.chance(30), a.pressJ = r.chance(30), a.pressZ = r.chance(30);

  // Exact boundaries: |actor y . N| = 0.25, Norm(N).y near the clip thresholds, t1 - t0 at and below 1e-4.
  switch (r.next() % 40) {
    case 0:
      a.N = {0, r.chance(50) ? 1.0f : -1.0f, 0};
      a.A.r[1].y = r.chance(50) ? 0.25f : -0.25f;
      break;
    case 1:
    case 2: {
      float y = r.chance(50) ? 0.25f : float(__builtin_bit_cast(double, 0x3fe6a09e667e556eull));
      for (int k = int(r.next() % 13) - 6; k; k += k > 0 ? -1 : 1) y = std::nextafter(y, k > 0 ? 2.0f : -2.0f);
      float x = std::sqrt(1.0f - y * y);
      a.N = r.chance(50) ? Vec3{x, r.chance(50) ? y : -y, 0} : Vec3{0, r.chance(50) ? y : -y, x};
      break;
    }
    case 3:
      a.ev[1] = 1.5f;
      a.ev[2] = 0.0f;
      a.ev[3] = r.chance(50) ? FloatFromBits(0x38d1b717) : float(r.next() % 3 + 1) * 0x1p-16f;
      break;
  }
}

void make_data(Rng& r, EnterData& q) {
  q.point = r.v(5.0f);
  q.normal = r.dir();
  q.entity = uint32_t(r.next());
  q.cylinder = uint32_t(r.next()) | 1;
  if (q.cylinder == q.entity) q.cylinder ^= 2;
  switch (r.next() % 5) {
    case 0:
    case 1: q.up = {0, 0, 0}; break;
    case 2: q.up = {0, 1, 0}; break;
    case 3: q.up = r.chance(20) ? Vec3{-0.0f, 0.0f, r.chance(50) ? 0.0f : FloatFromBits(0x7fc00000)} : r.v(1.0f); break;
    default: q.up = r.dir(); break;
  }
  q.f58 = r.f(3.0f);
  q.anim = r.chance(70) ? 0 : uint32_t(r.next());
  q.type = r.chance(90) ? uint8_t(r.next() % 5) : uint8_t(r.next());
  q.jump = r.chance(70) ? 0 : uint8_t(r.next());
  q.zip = r.chance(70) ? 0 : uint8_t(r.next());
  q.u63 = r.chance(60) ? 0 : uint8_t(r.next());
  q.perch = r.chance(60) ? 0 : uint8_t(r.next());
  q.perchVel = r.v(10.0f);
}

void write_data(const EnterData& q) {
  std::memset(g_data, 0xcd, sizeof g_data);
  std::memcpy(g_data + 0x24, &q.point, 12);
  std::memcpy(g_data + 0x30, &q.normal, 12);
  std::memcpy(g_data + 0x3c, &q.entity, 4);
  std::memcpy(g_data + 0x44, &q.cylinder, 4);
  std::memcpy(g_data + 0x4c, &q.up, 12);
  std::memcpy(g_data + 0x58, &q.f58, 4);
  std::memcpy(g_data + 0x5c, &q.anim, 4);
  g_data[0x60] = q.type, g_data[0x61] = q.jump, g_data[0x62] = q.zip, g_data[0x63] = q.u63, g_data[0x64] = q.perch;
  std::memcpy(g_data + 0x68, &q.perchVel, 12);
}

MoverState read_mover() {
  MoverState m;
  std::memcpy(&m.f104, g_mover + 0x104, 12);
  std::memcpy(&m.f154, g_mover + 0x154, 4);
  std::memcpy(&m.f624, g_mover + 0x624, 4);
  std::memcpy(&m.f628, g_mover + 0x628, 4);
  std::memcpy(&m.f77c, g_mover + 0x77c, 4);
  return m;
}
CamState read_cam() {
  CamState c;
  std::memcpy(&c.f80, g_cam + 0x80, 4);
  std::memcpy(&c.f84, g_cam + 0x84, 4);
  c.f308 = g_cam[0x308];
  std::memcpy(c.f830, g_cam + 0x830, 0x18);
  return c;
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
using FnF = MSABI void (*)(void*, float);
using FnB = MSABI bool (*)(void*);
using FnBatch = MSABI void (*)(void**, int, float);

const char* kSteps[] = {"enter", "motion", "frame", "exit", "localexit", "localenter", "check", "frameB", "refresh"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, clips = 0, noClip = 0, upZero = 0, type3 = 0, checkTrue = 0, camEnter = 0, latched = 0;
  long stepCount[9] = {};
  EnterShared ps;
  EnterLocal pd;
  for (long i = 0; i < n && bad < 10; ++i) {
    // Initial bytes of both objects, mover and camera: random, the same on both sides.
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0; k < sizeof g_D; k++) g_D[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < 0x800; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (size_t k = 0x80; k < 0x900; k += 4) *(uint32_t*)(g_cam + k) = uint32_t(r.next());
    set_ptr(g_S, 0x10, g_actor);
    set_ptr(g_S, 0xf0, g_cache);
    set_ptr(g_D, 0x10, g_actor);
    set_ptr(g_D, 0x110, g_tm);
    set_ptr(g_D, 0x128, g_cache);
    g_D[0x25] = 1;
    std::memcpy(&ps, g_S, sizeof ps);
    std::memcpy(&pd, g_D, sizeof pd);
    MoverState mv = read_mover();
    CamState cam = read_cam();
    EnterData q;
    make_data(r, q);
    write_data(q);
    upZero += q.up.x == 0 && q.up.y == 0 && q.up.z == 0;
    type3 += q.type == 3;

    std::vector<int> plan = {0, 5};
    int frames = int(r.next() % 5);
    for (int f = 0; f < frames; f++)
      for (int st : {2, 1, 7, 6}) plan.push_back(st);
    if (r.chance(10)) plan.push_back(8);
    if (r.chance(70)) plan.push_back(3), plan.push_back(4);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, ps.length);
      if (st == 6 && r.chance(10)) a.animTime = r.chance(50) ? ps.end : pd.evB;
      if (st == 2 && r.chance(10)) a.animTime = pd.evA;
      if (st == 1 && r.chance(10)) a.tis = r.chance(50) ? ps.t0 : ps.t1;
      apply(a);
      PortWorld pw(a, ps, pd, mv, cam);
      bool o = false, p = false;
      void* next = a.hasNext ? (void*)g_comp.pad : nullptr;
      switch (st) {
        case 0:
          ((Fn2)RVA(0x13e0cd0))(g_S, g_data);
          SharedOnEnter(ps, q, pw);
          break;
        case 1:
          ((FnF)RVA(0x13e2380))(g_S, 0.016f);
          SharedMotion(ps, pw);
          break;
        case 2:
          ((Fn1)RVA(0x13e38e0))(g_D);
          LocalFrame(pd, ps, pw);
          break;
        case 3:
          ((Fn3)RVA(0x13e1110))(g_S, next, g_data);
          SharedOnExit(ps, pw);
          break;
        case 4:
          ((Fn3)RVA(0x13e2db0))(g_D, next, g_data);
          LocalOnExit(pd, pw);
          break;
        case 5:
          ((Fn2)RVA(0x13e2960))(g_D, g_data);
          LocalOnEnter(pd, q, pw);
          break;
        case 6:
          o = ((FnB)RVA(0x13e2ac0))(g_D);
          p = LocalCheckTransitions(pd, ps, pw);
          checkTrue += o;
          break;
        case 7: {
          void* arr[2] = {g_D, g_D};
          ((FnBatch)RVA(0x13e2f70))(arr, 1, 0.016f);
          LocalFrameB(ps, pw);
          break;
        }
        default:
          ((Fn1)RVA(0x13e28b0))(g_S);
          SharedRefresh(ps, pw);
          break;
      }
      steps++;
      stepCount[st]++;
      if (st == 0) (a.reqClip ? clips : noClip)++;
      if (st == 2) {
        camEnter += !pw.log.calls.empty() && pw.log.calls[0].kind == kCamF7de20;
        for (const Call& c : pw.log.calls) latched += c.kind == kPressed;
      }
      mv = pw.mv;
      cam = pw.cam;
      MoverState om = read_mover();
      CamState oc = read_cam();
      std::string why;
      if (o != p) why += " return";
      if (g_olog.calls != pw.log.calls) why += " calls";
      if (std::memcmp(g_S + 0x100, (uint8_t*)&ps + 0x100, sizeof g_S - 0x100)) why += " shared";
      if (std::memcmp(g_D + 0x140, (uint8_t*)&pd + 0x140, sizeof g_D - 0x140)) why += " local";
      if (std::memcmp(&om, &mv, sizeof om)) why += " mover";
      if (oc.f80 != cam.f80 || oc.f84 != cam.f84 || oc.f308 != cam.f308 || std::memcmp(oc.f830, cam.f830, 0x18))
        why += " camera";
      if (!why.empty()) {
        bad++;
        std::fprintf(stderr, "case %ld step %s:%s (orig %d port %d)\n", i, kSteps[st], why.c_str(), o, p);
        diff_bytes("shared", g_S, (uint8_t*)&ps, 0x100, sizeof g_S);
        diff_bytes("local", g_D, (uint8_t*)&pd, 0x140, sizeof g_D);
        diff_bytes("mover", (uint8_t*)&om, (uint8_t*)&mv, 0, sizeof om);
        if (why.find("calls") != std::string::npos) {
          dump_log("orig", g_olog);
          dump_log("port", pw.log);
        }
        break;
      }
    }
  }
  std::printf("wallcrawl_enterstate_oracle: %ld cases, %ld steps (enter %ld, motion %ld, frame %ld, frameB %ld, "
              "check %ld, exit %ld, refresh %ld), %ld clip / %ld no clip, %ld zero up, %ld type 3, %ld check true, "
              "%ld camera setups, %ld presses, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[1], stepCount[2], stepCount[7], stepCount[6], stepCount[3],
              stepCount[8], clips, noClip, upZero, type3, checkTrue, camEnter, latched, bad);
  return bad ? 1 : 0;
}
