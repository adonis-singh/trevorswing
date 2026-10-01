// Oracle test of port/wallcrawl/tostand.cpp: runs the original HeroStateWallCrawlToStand (OnEnter 0x1402360 with
// the setup 0x1402960, motion batch 0x1402750 -> 0x1402ff0, refresh batch 0x14027c0, vf16 0x1402690, vf20
// 0x14026c0, OnExit 0x14025c0) and HeroStateWallCrawlToStandLocal (OnEnter 0x1403620, CheckTransitions
// 0x1403760, OnExit 0x14036f0) from Spider-Man2.exe (mapped at 0x140000000) with the math leaves real (Mul,
// Inverse, MatSlerp, QuatToMat, MulMat3, Mat3_Inverse, 0x311dec0, AngleBetweenUnnorm, 0x29ba760) and every
// engine call patched to a recorder that answers from the step's answers; the port answers from the same
// answers. Each case runs both OnEnters, up to four frames and both OnExits on the same objects. Compared after
// every step: the return value, the ordered call logs with their arguments, the shared state +0x100..+0x250,
// the driver +0x140..+0x1d8 and the mover fields the states write. Needs the game files.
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
#include "msm2/wallcrawl_tostand.h"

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
  bool wallOk, clip, plat, hasAnim;
  Mat4 E;
  RootMotion crm, grm;
  float ev[3], clipLen, animTime;
  bool a0, a8, mover, cam, tmMove, tmIdle;
};

uint32_t handle_copy(uint32_t h) { return h * 2654435761u + 0x1001u; }

#define KINDS(X)                                                                                              \
  X(BaseEnter) X(BaseExit) X(HandleCopy) X(EntMat) X(PlatOn) X(Platform) X(GraphVar) X(GraphReq) X(ClipRm)      \
  X(Event) X(HasAnim) X(AnimTime) X(MoverUp) X(MoverPose) X(MoverReset) X(DrvEnter) X(DrvExit) X(CamF7bfc0)     \
  X(CamF7e040) X(Tm70) X(Tm68)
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
long g_flat, g_window;

// ---- original-side objects ----------------------------------------------------------------------------------

alignas(16) uint8_t g_S[0x250];
alignas(16) uint8_t g_D[0x1d8];
alignas(16) uint8_t g_data[0x40];
alignas(16) uint8_t g_actor[0x100];
alignas(16) Mat4 g_xform;
alignas(16) uint8_t g_cache[0x200];
alignas(16) uint8_t g_graph[0x700];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_cam[0x900];
alignas(16) uint8_t g_tm[0x100];
alignas(16) uint8_t g_clip[0x440];
void* g_svt[0x20];
void* g_tmvt[0x60];
uint8_t g_wallEnt[0x100], g_moverSub[0x10];

uint32_t ent_id(const void* e) { return e == g_wallEnt ? 1u : e ? 0xbadu : 0u; }
uint32_t graph_id() { return *(uint32_t*)(g_graph + 0x1c); }
uint32_t mover_id() { return *(uint32_t*)(g_mover + 0x1c); }

MSABI void o_baseEnter(void* s, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseEnter);
}
MSABI void o_baseExit(void* s, void*, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseExit);
}
MSABI uint32_t* o_handlecopy(const uint32_t* h, uint32_t* out) {
  g_olog.add(kHandleCopy, W(*h));
  *out = handle_copy(*h);
  return out;
}
MSABI void* o_lookup(const uint32_t* h) {
  if (h != (uint32_t*)(g_S + 0x108) && h != (uint32_t*)(g_D + 0x140)) std::abort();
  return g_a.wallOk ? g_wallEnt : nullptr;
}
MSABI Mat4* o_entmat(void* e, Mat4* out) {
  g_olog.add(kEntMat, W(ent_id(e)));
  *out = g_a.E;
  return out;
}
MSABI void* o_platon() {
  g_olog.add(kPlatOn);
  return g_a.plat ? g_moverSub : nullptr;
}
MSABI void* o_moversub(void* m) {
  if (m != g_mover) std::abort();
  return g_moverSub;
}
MSABI void o_platform(void* p, uint32_t h, uint64_t a, uint64_t b) {
  if (p != g_moverSub) std::abort();
  g_olog.add(kPlatform, W(h, b8(a), b32(b)));
}
MSABI void o_graphvar(void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphVar, W(hash, fb(v)));
}
MSABI void* o_comp(const uint32_t* h) {
  if (*h == graph_id()) return g_graph;
  if (*h == mover_id()) return g_a.mover ? g_mover : nullptr;
  std::abort();
}
MSABI uint32_t* o_graphreq(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float s20, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphReq, W(anim, b32(r9), fb(s20), b32(s28)));
  *out = 0xc1c1;
  return out;
}
MSABI void* o_clipent(void* table, uint32_t h) {
  if (table != (void*)RVA(0xba9da60) || h != 0xc1c1) std::abort();
  return g_a.clip ? g_clip : nullptr;
}
MSABI RootMotion* o_cliprm(void* clip, RootMotion* out, uint64_t a) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipRm, W(b8(a)));
  *out = g_a.crm;
  return out;
}
MSABI float o_event(void* actor, void* clip, uint32_t ev) {
  if (actor != g_actor || clip != g_clip) std::abort();
  g_olog.add(kEvent, W(ev));
  switch (ev) {
    case 0x3425fd39: return g_a.ev[0];
    case 0xa2db0e32: return g_a.ev[1];
    case 0x3bff28c9: return g_a.ev[2];
  }
  std::abort();
}
MSABI void* o_hasanim(void* g, uint32_t anim) {
  if (g != g_graph) std::abort();
  g_olog.add(kHasAnim, W(anim));
  return g_a.hasAnim ? g_clip : nullptr;
}
MSABI float o_animtime(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimTime, W(b8(a)));
  return g_a.animTime;
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_moverpose(void* m, const Vec3* d, const Mat3* r) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverPose, W(*d, *r));
}
MSABI void o_moverreset(void* p, uint64_t a) {
  if (p != g_moverSub) std::abort();
  g_olog.add(kMoverReset, W(b8(a)));
}
MSABI void o_drvEnter(void* d, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvEnter);
}
MSABI void o_drvExit(void* d, void*, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvExit);
}
MSABI void* o_findcomp(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58) || cls != (void*)RVA(0xb25c2a0)) std::abort();
  return g_S;
}
MSABI void o_camf7bfc0(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7bfc0, W(b32(a)));
}
MSABI void o_camf7e040(uint8_t* c) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7e040);
}
MSABI bool o_tm70(void* tm, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t s20, uint64_t s28, uint64_t s30,
                  uint64_t s38, float s40, uint64_t s48, uint64_t s50, float s58) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm70, W(b32(a1), b32(a2), b32(a3), b8(s20), b32(s28), b32(s30), b32(s38), fb(s40), b8(s48),
                      b32(s50), fb(s58)));
  return g_a.tmMove;
}
MSABI bool o_tm68(void* tm, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t s20, uint64_t s28, uint64_t s30,
                  float s38, uint64_t s40, uint64_t s48, uint64_t s50, uint64_t s58, float s60, uint64_t s68) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm68, W(b32(a1), b32(a2), b32(a3), b8(s20), b32(s28), b32(s30), b32(s30 >> 32), fb(s38), b8(s40),
                      b8(s48), b8(s50), b8(s58), fb(s60), b8(s68)));
  return g_a.tmIdle;
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      {0x140237b, (void*)&o_baseEnter},  {0x140238c, (void*)&o_handlecopy}, {0x14023a0, (void*)&o_lookup},
      {0x14023b8, (void*)&o_entmat},     {0x1402542, (void*)&o_platon},     {0x140254f, (void*)&o_moversub},
      {0x1402563, (void*)&o_platform},   {0x1402583, (void*)&o_graphvar},   {0x1402982, (void*)&o_comp},
      {0x14029b8, (void*)&o_graphreq},   {0x14029c6, (void*)&o_clipent},    {0x1402bc2, (void*)&o_cliprm},
      {0x1402ec2, (void*)&o_event},      {0x1402ee8, (void*)&o_event},      {0x1402f71, (void*)&o_event},
      {0x140300d, (void*)&o_comp},       {0x140301e, (void*)&o_hasanim},    {0x140326d, (void*)&o_animtime},
      {0x140340e, (void*)&o_comp},       {0x1403421, (void*)&o_moverup},    {0x14034db, (void*)&o_moverpose},
      {0x140269b, (void*)&o_comp},       {0x14026d0, (void*)&o_comp},       {0x14026ec, (void*)&o_animtime},
      {0x14025e4, (void*)&o_comp},       {0x1402641, (void*)&o_moverup},    {0x140265d, (void*)&o_moversub},
      {0x1402667, (void*)&o_moverreset}, {0x1402689, (void*)&o_baseExit},   {0x140281e, (void*)&o_lookup},
      {0x1402830, (void*)&o_entmat},     {0x1403633, (void*)&o_drvEnter},   {0x1403644, (void*)&o_handlecopy},
      {0x1403654, (void*)&o_lookup},     {0x1403666, (void*)&o_entmat},     {0x140372c, (void*)&o_camf7bfc0},
      {0x1403738, (void*)&o_camf7e040},  {0x140375a, (void*)&o_drvExit},    {0x140378f, (void*)&o_findcomp},
      {0x140379a, (void*)&o_findcomp},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);

  g_svt[0x80 / 8] = (void*)RVA(0x1402690);
  g_svt[0xa0 / 8] = (void*)RVA(0x14026c0);
  g_tmvt[0x68 / 8] = (void*)&o_tm68;
  g_tmvt[0x70 / 8] = (void*)&o_tm70;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = g_graph, std::memcpy(g_cache + 0x50, &p, 8);
  p = g_mover, std::memcpy(g_cache + 0xf8, &p, 8);
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  float init = FloatFromBits(0xc9800000);
  for (int i = 0; i < 3; i++) std::memcpy((void*)RVA(0xac3cc60 + 4 * i), &init, 4);
}

void set_ptr(uint8_t* base, size_t off, const void* v) { std::memcpy(base + off, &v, 8); }

void apply(const Ans& a) {
  g_xform = a.A;
  set_ptr(g_actor, 0, a.actorX ? &g_xform : nullptr);
  set_ptr(g_cache, 0x108, a.cam ? g_cam : nullptr);
  g_graph[0xa0] = a.a0 ? 0x41 : 0x40;
  g_graph[0xa8] = a.a8 ? 0x3 : 0x2;
  std::memcpy(g_graph + 0x5b0, &a.grm, sizeof a.grm);
  std::memcpy(g_clip + 0x400, &a.clipLen, 4);
  g_olog = Log{};
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct MoverState {
  Vec3 f104;
  uint32_t f154, f624, f628, f77c;
};

struct PortWorld : ToStandWorld {
  Log log;
  const Ans& a;
  uint32_t entity, graphId, moverId;
  MoverState mv;
  PortWorld(const Ans& a_, uint32_t e, uint32_t g, uint32_t m, const MoverState& s)
      : a(a_), entity(e), graphId(g), moverId(m), mv(s) {}

  void SharedBaseOnEnter() override { log.add(kBaseEnter); }
  void SharedBaseOnExit() override { log.add(kBaseExit); }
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
    if (h != entity) std::abort();
    if (a.wallOk) {
      log.add(kEntMat, W(1u));
      return a.E;
    }
    Mat4 m;
    std::memcpy(&m, (void*)RVA(0xa019980), sizeof m);
    return m;
  }
  void MoverJumpFlags() override { mv.f77c |= 0xa0; }
  void GraphVar(uint32_t hash, float v) override { log.add(kGraphVar, W(hash, fb(v))); }
  void GraphRequest(uint32_t anim) override { log.add(kGraphReq, W(anim, 0u, fb(-1.0f), 0u)); }
  RootMotion ClipRootMotion() override {
    log.add(kClipRm, W(0u));
    return a.crm;
  }
  float ClipEvent(uint32_t ev) override {
    log.add(kEvent, W(ev));
    switch (ev) {
      case 0x3425fd39: return a.ev[0];
      case 0xa2db0e32: return a.ev[1];
      case 0x3bff28c9: return a.ev[2];
    }
    std::abort();
  }
  float AnimTime() override {
    log.add(kAnimTime, W(0u));
    return a.animTime;
  }
  RootMotion GraphRootMotion() override { return a.grm; }
  bool GraphA0() override { return a.a0; }
  bool GraphA8() override { return a.a8; }
  void MoverUp(const Vec3& up) override { log.add(kMoverUp, W(up)); }
  void MoverModes(int32_t m628, int32_t m624) override { mv.f628 = m628, mv.f624 = m624; }
  void MoverPose(const Vec3& disp, const Mat3& rot) override { log.add(kMoverPose, W(disp, rot)); }
  void MoverRelease() override {
    if (!a.mover) return;
    mv.f77c &= ~0xa0u;
    mv.f154 &= ~1u;
    mv.f104 = {0, 1, 0};
    MoverUp({0, 1, 0});
    MoverModes(2, 0);
    log.add(kMoverReset, W(1u));
  }
  void DriverOnEnter() override { log.add(kDrvEnter); }
  void DriverOnExit() override { log.add(kDrvExit); }

  uint32_t GraphId() override { return graphId; }
  uint32_t MoverId() override { return moverId; }
  void MoverHold() override { mv.f154 |= 1; }
  void MoverPlatform(uint32_t h) override {
    log.add(kPlatOn);
    if (a.plat) log.add(kPlatform, W(h, 1u, 0u));
  }
  bool RequestClip(uint32_t anim) override {
    GraphRequest(anim);
    return a.clip;
  }
  float ClipLength() override { return a.clipLen; }
  bool GraphHasAnim(uint32_t anim) override {
    log.add(kHasAnim, W(anim));
    return a.hasAnim;
  }
  bool TmMove() override {
    log.add(kTm70, W(1u, 0u, 0u, 0u, 0xccf0abb4u, 0xbc424c14u, 0x6c5e4010u, fb(0.0f), 0u, 0u, fb(0.0f)));
    return a.tmMove;
  }
  bool TmIdle() override {
    log.add(kTm68, W(0u, 0u, 0u, 0u, 0xffffffffu, 0u, 0u, fb(1.0f), 0u, 0u, 0u, 0u, fb(0.0f), 0u));
    return a.tmIdle;
  }
  void CameraExit() override {
    if (!a.cam) return;
    log.add(kCamF7bfc0, W(1u));
    log.add(kCamF7e040);
  }

  // ExitWorld calls ToStand does not make.
  bool PrevIsPerch() override { std::abort(); }
  void SetPlatform(uint32_t) override { std::abort(); }
  bool SelectClip(uint32_t) override { std::abort(); }
  void ClipVar(float) override { std::abort(); }
  void ClipRelease() override { std::abort(); }
  float AnimLength() override { std::abort(); }
  void Hero10ba850() override { std::abort(); }
  void HeroVelocity(const Vec3&) override { std::abort(); }
  void HeroSpeed(float) override { std::abort(); }
  bool HasHero() override { std::abort(); }
  Vec3 CamOffset() override { std::abort(); }
  Mat4 CamMatrix() override { std::abort(); }
};

// ---- cases --------------------------------------------------------------------------------------------------

// Rotation with the axes on the coordinate axes (signed permutation), so dot products are exact.
Mat4 axis_xform(Rng& r, bool keepY = false) {
  int p[3] = {0, 1, 2};
  for (int i = 2; i > 0; i--) std::swap(p[i], p[r.next() % (i + 1)]);
  if (keepY) {
    int j = p[0] == 1 ? 0 : p[2] == 1 ? 2 : 1;
    std::swap(p[j], p[1]);
  }
  Mat4 m{};
  for (int i = 0; i < 3; i++) (&m.r[i].x)[p[i]] = r.chance(50) ? 1.0f : -1.0f;
  m.r[3] = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50), 1};
  return m;
}

float event(Rng& r) {
  switch (r.next() % 8) {
    case 0: return -r.uni(0.0f, 1.0f);
    case 1: return r.chance(50) ? 0.0f : -0.0f;
    case 2: return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff));
    default: return r.uni(0.0f, 3.0f);
  }
}

void make_ans(Rng& r, Ans& a, int step, const ToStandShared& s) {
  a.actorX = !r.chance(5);
  a.A = r.chance(15) ? axis_xform(r) : r.xform(50.0f);
  a.wallOk = !r.chance(15);
  a.clip = !r.chance(15);
  a.plat = r.chance(50);
  a.hasAnim = !r.chance(10);
  a.E = r.chance(20) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}
                     : r.chance(10) ? axis_xform(r) : r.xform(50.0f);
  a.crm = r.rm();
  if (r.chance(15)) a.crm.q = {0, 0, 0, 1};
  a.grm = r.rm();
  for (float& e : a.ev) e = event(r);
  a.clipLen = r.time(3.0f);
  switch (r.next() % 10) {
    case 0: a.animTime = s.length; break;
    case 1: a.animTime = s.t0; break;
    case 2: a.animTime = s.t1; break;
    default: a.animTime = r.time(2.5f); break;
  }
  a.a0 = !r.chance(15);
  a.a8 = r.chance(15);
  // The mover is used without a null check everywhere but OnExit, the camera everywhere but the Local OnExit.
  a.mover = step != 4 || r.chance(80);
  a.cam = step != 7 || r.chance(80);
  a.tmMove = r.chance(50);
  a.tmIdle = r.chance(50);

  // NaN pairs with distinct payloads where the original's operand order picks the payload, a start pose whose
  // up row is exactly (0, +-1, 0) in world space (v.y = 0), and blend windows at the 1e-4 limit.
  auto nan = [&r] { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff)); };
  switch (r.next() % 24) {
    case 0: a.crm.t.x = nan(), a.crm.t.y = nan(); break;
    case 1: a.crm.t.z = nan(), a.crm.t.y = nan(); break;
    case 2: a.grm.t.x = nan(), a.grm.t.y = nan(), a.grm.t.z = nan(); break;
    case 3:
      a.actorX = true;
      a.A.r[1].x = nan(), a.A.r[1].y = nan(), a.A.r[3].x = nan(), a.A.r[3].y = nan();
      break;
    case 4:
      a.actorX = true;
      a.A.r[0].z = nan(), a.A.r[2].z = nan(), a.A.r[3].z = nan();
      break;
    case 5:
      a.wallOk = true;
      a.E.r[0].x = nan(), a.E.r[1].x = nan(), a.E.r[2].x = nan(), a.E.r[3].x = nan();
      break;
    case 6:
      a.wallOk = true;
      a.E.r[0].y = nan(), a.E.r[1].y = nan(), a.E.r[2].z = nan(), a.E.r[3].z = nan();
      break;
    case 7:
      a.actorX = true, a.wallOk = true;
      a.A = axis_xform(r, true);
      a.E = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      if (r.chance(50)) a.E.r[3] = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50), 1};
      g_flat++;
      break;
    case 8: {
      a.ev[0] = r.chance(50) ? 0.0f : -0.0f;
      float lim = FloatFromBits(0x38d1b717);
      if (r.chance(50)) lim = std::nextafter(lim, r.chance(50) ? 1.0f : 0.0f);
      a.ev[1] = r.chance(50) ? lim : -lim;
      g_window++;
      break;
    }
    case 9: a.ev[1] = -r.uni(0.0f, 1.0f), a.clipLen = nan(); break;
    case 10:
      // Only the end point's z is NaN (the inverse is all zeros), with distinct payloads from the two terms.
      a.wallOk = true;
      a.E.r[0].z = nan(), a.E.r[1].z = nan();
      break;
  }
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

using Fn2 = MSABI void (*)(void*, void*);
using Fn3 = MSABI void (*)(void*, void*, void*);
using FnB = MSABI bool (*)(void*);
using FnBatch = MSABI void (*)(void**, int, float);

const char* kSteps[] = {"enter", "motion", "refresh", "done", "exit", "localenter", "check", "localexit", "canleave"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, clips = 0, poses = 0, doneTrue = 0, leaveTrue = 0, checkTrue = 0;
  long stepCount[9] = {};
  ToStandShared ps;
  ToStandLocal pd;
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0; k < sizeof g_D; k++) g_D[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < 0x800; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (size_t k = 0x5d0; k < 0x630; k += 4) *(uint32_t*)(g_graph + k) = uint32_t(r.next());
    uint32_t gid = 0x6a000000u | uint32_t(r.next() & 0xffffff), mid = 0x3b000000u | uint32_t(r.next() & 0xffffff);
    std::memcpy(g_graph + 0x1c, &gid, 4);
    std::memcpy(g_mover + 0x1c, &mid, 4);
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
    std::memcpy(&ps, g_S, sizeof ps);
    std::memcpy(&pd, g_D, sizeof pd);
    MoverState mv = read_mover();
    std::memset(g_data, 0xcd, sizeof g_data);
    uint32_t entity = uint32_t(r.next());
    Vec3 point = r.chance(30) ? Vec3{r.f(3.0f), r.f(3.0f), r.f(3.0f)} : r.v(50.0f);
    if (r.chance(4)) point.x = FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff)),
                     point.z = FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff));
    std::memcpy(g_data + 0x24, &entity, 4);
    std::memcpy(g_data + 0x2c, &point, 12);

    std::vector<int> plan = {0, 5};
    int frames = int(r.next() % 5);
    for (int f = 0; f < frames; f++)
      for (int st : {1, 2, 6}) plan.push_back(st);
    if (r.chance(20)) plan.push_back(3);
    if (r.chance(20)) plan.push_back(8);
    if (r.chance(70)) plan.push_back(4), plan.push_back(7);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, ps);
      apply(a);
      PortWorld pw(a, handle_copy(entity), gid, mid, mv);
      bool o = false, p = false;
      void* arr[2] = {g_S, g_S};
      switch (st) {
        case 0:
          ((Fn2)RVA(0x1402360))(g_S, g_data);
          ToStandOnEnter(ps, entity, point, pw);
          break;
        case 1:
          ((FnBatch)RVA(0x1402750))(arr, 1, 0.016f);
          ToStandMotion(ps, pw);
          break;
        case 2:
          ((FnBatch)RVA(0x14027c0))(arr, 1, 0.016f);
          ToStandRefresh(ps, pw);
          break;
        case 3:
          o = ((FnB)RVA(0x1402690))(g_S);
          p = ToStandDone(ps, pw);
          doneTrue += o;
          break;
        case 4:
          ((Fn3)RVA(0x14025c0))(g_S, nullptr, g_data);
          ToStandOnExit(ps, pw);
          break;
        case 5:
          ((Fn2)RVA(0x1403620))(g_D, g_data);
          ToStandLocalOnEnter(pd, entity, pw);
          break;
        case 6:
          o = ((FnB)RVA(0x1403760))(g_D);
          p = ToStandLocalCheckTransitions(ps, pw);
          checkTrue += o;
          break;
        case 7:
          ((Fn3)RVA(0x14036f0))(g_D, nullptr, g_data);
          ToStandLocalOnExit(pw);
          break;
        default:
          o = ((FnB)RVA(0x14026c0))(g_S);
          p = ToStandCanLeave(ps, pw);
          leaveTrue += o;
          break;
      }
      steps++;
      stepCount[st]++;
      if (st == 0) clips += a.clip;
      if (st == 1) poses += !g_olog.calls.empty() && g_olog.calls.back().kind == kMoverPose;
      mv = pw.mv;
      MoverState om = read_mover();
      std::string why;
      if (o != p) why += " return";
      if (g_olog.calls != pw.log.calls) why += " calls";
      if (std::memcmp(g_S + 0x100, (uint8_t*)&ps + 0x100, sizeof g_S - 0x100)) why += " shared";
      if (std::memcmp(g_D + 0x140, (uint8_t*)&pd + 0x140, sizeof g_D - 0x140)) why += " local";
      if (std::memcmp(&om, &mv, sizeof om)) why += " mover";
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
  std::printf("wallcrawl_tostand_oracle: %ld cases, %ld steps (enter %ld, motion %ld, refresh %ld, done %ld, "
              "canleave %ld, exit %ld, check %ld), %ld clip, %ld posed motions, %ld done true, %ld canleave true, "
              "%ld check true, %ld level up rows, %ld windows at 1e-4, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[1], stepCount[2], stepCount[3], stepCount[8], stepCount[4],
              stepCount[6], clips, poses, doneTrue, leaveTrue, checkTrue, g_flat, g_window, bad);
  return bad ? 1 : 0;
}
