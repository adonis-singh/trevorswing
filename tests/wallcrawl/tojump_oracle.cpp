// Oracle test of port/wallcrawl/tojump.cpp: runs the original HeroStateWallCrawlToJump (OnEnter 0x1400760 with the
// setup 0x1400e00 and the velocity helpers 0x13dad90 / 0x1401700, motion batch 0x1400c00 -> 0x1401800, refresh
// batch 0x1400c70, vf16 0x14009b0, OnExit 0x1400a10) and HeroStateWallCrawlToJumpLocal (OnEnter 0x1401e30,
// CheckTransitions 0x1401fc0, OnExit 0x1402060) from Spider-Man2.exe (mapped at 0x140000000) with the math leaves
// real (Mul, Inverse, MatSlerp, QuatToMat, MulMat3, the basis builders, AngleBetween, 0x29ba760) and every engine
// call patched to a recorder that answers from the step's answers; the port answers from the same answers. Each
// case runs both OnEnters, up to four frames and both OnExits on the same objects. Compared after every step:
// the return value, the ordered call logs with their arguments, the shared state +0x100..+0x240, the driver
// +0x140..+0x150, the mover and camera fields the states write. Needs the game files.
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
#include "msm2/wallcrawl_tojump.h"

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
  bool wallOk, perch, clip;
  Mat4 E;
  RootMotion crm, grm;
  float ev, animTime, animLen;
  uint32_t release, camEnt;
  bool a0, a8, hero, mover, cam, camEntOk, camComp, tm2d0;
  Vec3 camOff;
  Mat4 C;
};

uint32_t handle_copy(uint32_t h) { return h * 2654435761u + 0x1001u; }

#define KINDS(X)                                                                                              \
  X(BaseEnter) X(BaseExit) X(HandleCopy) X(EntMat) X(Platform) X(ClipHandle) X(ClipVar) X(ClipRm) X(Event)      \
  X(Release) X(GraphVar) X(GraphReq) X(AnimTime) X(AnimLen) X(Hero10ba850) X(HeroVel1) X(HeroVel2) X(HeroVel3)  \
  X(Speed1) X(Speed2) X(Speed3) X(MoverUp) X(MoverPose) X(MoverReset) X(DrvEnter) X(DrvExit) X(CamOffset)       \
  X(CamMatrix) X(CamF7e5f0) X(CamF7dee0) X(Cam1061ad0) X(Subscribe) X(Tm2d0) X(CamF7e220) X(Cam1060f20)        \
  X(CamEnt) X(Comp3333)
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
long g_exact07;

// ---- original-side objects ----------------------------------------------------------------------------------

alignas(16) uint8_t g_S[0x240];
alignas(16) uint8_t g_D[0x150];
alignas(16) uint8_t g_data[0x40];
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_sm[0x60];
alignas(16) Mat4 g_xform;
alignas(16) uint8_t g_cache[0x200];
alignas(16) uint8_t g_graph[0x700];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_hero[0x40];
alignas(16) uint8_t g_cam[0x900];
alignas(16) uint8_t g_tm[0x100];
alignas(16) uint8_t g_clip[0x440];
void* g_svt[0x20];
void* g_camvt[0x40];
void* g_tmvt[0x60];
uint8_t g_wallEnt[0x100], g_camEntObj[0x100], g_comp[0x10], g_moverSub[0x10];

uint32_t ent_id(const void* e) { return e == g_wallEnt ? 1u : e ? 0xbadu : 0u; }
uint32_t S_entity() { return *(uint32_t*)(g_S + 0x100); }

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
  if (*h == S_entity()) return g_a.wallOk ? g_wallEnt : nullptr;
  if (*h == g_a.camEnt) {
    g_olog.add(kCamEnt, W(*h));
    return g_a.camEntOk ? g_camEntObj : nullptr;
  }
  std::abort();
}
MSABI Mat4* o_entmat(void* e, Mat4* out) {
  g_olog.add(kEntMat, W(ent_id(e)));
  *out = g_a.E;
  return out;
}
MSABI void o_platform(void* s, void*, uint32_t h) {
  if (s != g_S) std::abort();
  g_olog.add(kPlatform, W(h));
}
MSABI uint32_t* o_cliphandle(void* g, uint32_t* out, uint32_t hash, uint64_t a) {
  if (g != g_graph || b8(a)) std::abort();
  g_olog.add(kClipHandle, W(hash));
  *out = 0xc1c1;
  return out;
}
MSABI void* o_clipent(void* table, uint32_t h) {
  if (table != (void*)RVA(0xba9da60) || h != 0xc1c1) std::abort();
  return g_a.clip ? g_clip : nullptr;
}
MSABI void o_clipvar(void* clip, float v, uint32_t hash) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipVar, W(fb(v), hash));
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
  return g_a.ev;
}
MSABI void o_release(void* g, uint32_t id) {
  if (g != g_graph) std::abort();
  g_olog.add(kRelease, W(id));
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
MSABI float o_animtime(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimTime, W(b8(a)));
  return g_a.animTime;
}
MSABI float o_animlen(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimLen, W(b8(a)));
  return g_a.animLen;
}
MSABI void o_hero10ba850(void* h) {
  if (h != g_hero) std::abort();
  g_olog.add(kHero10ba850);
}
MSABI void o_herovel1(void* h, const Vec3* v, uint64_t a, float b, uint64_t c, uint64_t e) {
  if (h != g_hero) std::abort();
  g_olog.add(kHeroVel1, W(*v, b8(a), fb(b), b8(c), b8(e)));
}
MSABI void o_herovel2(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hero) std::abort();
  g_olog.add(kHeroVel2, W(*v, b8(a), fb(b), b8(c)));
}
MSABI void o_herovel3(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hero) std::abort();
  g_olog.add(kHeroVel3, W(*v, b8(a), fb(b), b8(c)));
}
MSABI void o_speed1(void* h, float s) {
  if (h != g_hero) std::abort();
  g_olog.add(kSpeed1, W(fb(s)));
}
MSABI void o_speed2(void* h, float s) {
  if (h != g_hero) std::abort();
  g_olog.add(kSpeed2, W(fb(s)));
}
MSABI void o_speed3(void* h, float s) {
  if (h != g_hero) std::abort();
  g_olog.add(kSpeed3, W(fb(s)));
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_moverpose(void* m, const Vec3* d, const Mat3* r) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverPose, W(*d, *r));
}
MSABI void* o_moversub(void* m) {
  if (m != g_mover) std::abort();
  return g_moverSub;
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
MSABI Vec3* o_camoffset(uint8_t* c, Vec3* out) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamOffset);
  *out = g_a.camOff;
  return out;
}
MSABI Mat4* o_cammatrix(void* c, Mat4* out, uint64_t a) {
  if (c != g_cam) std::abort();
  g_olog.add(kCamMatrix, W(b8(a)));
  *out = g_a.C;
  return out;
}
MSABI void o_camf7e5f0(uint8_t* c, const Vec3* p) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7e5f0, W(*p));
}
MSABI void o_camf7dee0(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7dee0, W(b8(a)));
}
MSABI void o_cam1061ad0(void* c, uint64_t a) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam1061ad0, W(b8(a), *(uint32_t*)(g_cam + 0x80), *(uint32_t*)(g_cam + 0x84)));
}
MSABI void o_subscribe(void* d, const uint8_t* sub) {
  if (d != g_D) std::abort();
  uint64_t fn;
  std::memcpy(&fn, sub, 8);
  g_olog.add(kSubscribe, W(uint32_t(fn - g_exe.base), *(uint32_t*)(sub + 8), *(uint32_t*)(sub + 12),
                           *(uint32_t*)(sub + 16), *(uint32_t*)(sub + 0x18), *(uint32_t*)(sub + 0x1c),
                           *(uint32_t*)(sub + 0x20), *(uint32_t*)(sub + 0x24), *(uint32_t*)(sub + 0x28)));
}
MSABI void* o_shared(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58) || cls != (void*)RVA(0xb25c0a0)) std::abort();
  return g_S;
}
MSABI bool o_tm2d0(void* tm, const Vec3* up) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm2d0, W(*up));
  return g_a.tm2d0;
}
MSABI void o_camf7e220(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7e220, W(b8(a)));
}
MSABI void o_cam1060f20(void* c, float t) {
  if (c != g_cam) std::abort();
  g_olog.add(kCam1060f20, W(fb(t)));
}
MSABI void* o_camcomp(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_camEntObj + 0x88) > 0;
  if (list != g_camEntObj + (hi ? 0x80 : 0x58) || cls != (void*)RVA(0xc1fe940)) std::abort();
  return g_a.camComp ? g_comp : nullptr;
}
MSABI void o_comp3333(void* c, float a, float b) {
  if (c != g_comp) std::abort();
  g_olog.add(kComp3333, W(fb(a), fb(b)));
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      {0x1400784, (void*)&o_baseEnter},  {0x1400bb7, (void*)&o_baseExit},    {0x1400795, (void*)&o_handlecopy},
      {0x14007a9, (void*)&o_lookup},     {0x1400cce, (void*)&o_lookup},      {0x14020c4, (void*)&o_lookup},
      {0x14007bb, (void*)&o_entmat},     {0x1400ce0, (void*)&o_entmat},      {0x140084f, (void*)&o_platform},
      {0x1400e96, (void*)&o_cliphandle}, {0x1400ea4, (void*)&o_clipent},     {0x14012c1, (void*)&o_clipvar},
      {0x14012d3, (void*)&o_cliprm},     {0x1401589, (void*)&o_event},       {0x14015b3, (void*)&o_release},
      {0x1400877, (void*)&o_graphvar},   {0x14008a8, (void*)&o_graphreq},    {0x14009cd, (void*)&o_animtime},
      {0x14019d6, (void*)&o_animtime},   {0x14019c8, (void*)&o_animlen},     {0x14008bb, (void*)&o_hero10ba850},
      {0x14017b7, (void*)&o_herovel1},   {0x14017d0, (void*)&o_herovel2},    {0x14017e9, (void*)&o_herovel3},
      {0x1400b64, (void*)&o_speed1},     {0x1400b70, (void*)&o_speed2},      {0x1400b7c, (void*)&o_speed3},
      {0x1400a9c, (void*)&o_moverup},    {0x1401b89, (void*)&o_moverup},     {0x1401c15, (void*)&o_moverpose},
      {0x1400ab8, (void*)&o_moversub},   {0x1400ac2, (void*)&o_moverreset},  {0x1401e53, (void*)&o_drvEnter},
      {0x140206d, (void*)&o_drvExit},    {0x1401e71, (void*)&o_camoffset},   {0x1401f26, (void*)&o_camf7e5f0},
      {0x1401f34, (void*)&o_camf7dee0},  {0x14020a0, (void*)&o_camf7dee0},   {0x1401f52, (void*)&o_cam1061ad0},
      {0x1401f9c, (void*)&o_subscribe},  {0x1401fe6, (void*)&o_shared},      {0x1401ff1, (void*)&o_shared},
      {0x1402092, (void*)&o_camf7e220},  {0x14020b0, (void*)&o_cam1060f20},  {0x14020e6, (void*)&o_camcomp},
      {0x14020f1, (void*)&o_camcomp},    {0x140210e, (void*)&o_comp3333},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);

  g_svt[0x80 / 8] = (void*)RVA(0x14009b0);
  g_camvt[0x120 / 8] = (void*)&o_cammatrix;
  g_tmvt[0x2d0 / 8] = (void*)&o_tm2d0;
  void* p;
  p = g_camvt, std::memcpy(g_cam, &p, 8);
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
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
  set_ptr(g_sm, 0x50, a.perch ? (void*)RVA(0xb25b030) : (void*)RVA(0xb25c0a0));
  set_ptr(g_cache, 0xf0, a.hero ? g_hero : nullptr);
  set_ptr(g_cache, 0xf8, a.mover ? g_mover : nullptr);
  set_ptr(g_cache, 0x108, a.cam ? g_cam : nullptr);
  g_graph[0xa0] = a.a0 ? 0x41 : 0x40;
  g_graph[0xa8] = a.a8 ? 0x3 : 0x2;
  std::memcpy(g_graph + 0x5b0, &a.grm, sizeof a.grm);
  std::memcpy(g_clip + 0x42c, &a.release, 4);
  std::memcpy(g_cam + 0x1a8, &a.camEnt, 4);
  g_olog = Log{};
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct MoverState {
  Vec3 f104;
  uint32_t f154, f624, f628, f77c;
};
struct CamState {
  uint32_t f80, f84;
};

struct PortWorld : ToJumpWorld {
  Log log;
  const Ans& a;
  const ToJumpShared& s;
  MoverState mv;
  CamState cam;
  PortWorld(const Ans& a_, const ToJumpShared& s_, const MoverState& m, const CamState& c)
      : a(a_), s(s_), mv(m), cam(c) {}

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
  bool PrevIsPerch() override { return a.perch; }
  Mat4 EntityMatrix(uint32_t h) override {
    if (h == s.entity && a.wallOk) {
      log.add(kEntMat, W(1u));
      return a.E;
    }
    Mat4 m;
    std::memcpy(&m, (void*)RVA(0xa019980), sizeof m);
    return m;
  }
  void MoverJumpFlags() override { mv.f77c |= 0xa0; }
  void SetPlatform(uint32_t h) override { log.add(kPlatform, W(h)); }
  bool SelectClip(uint32_t hash) override {
    log.add(kClipHandle, W(hash));
    return a.clip;
  }
  void ClipVar(float v) override { log.add(kClipVar, W(fb(v), 0xddb2b88cu)); }
  RootMotion ClipRootMotion() override {
    log.add(kClipRm, W(0u));
    return a.crm;
  }
  float ClipEvent(uint32_t ev) override {
    log.add(kEvent, W(ev));
    return a.ev;
  }
  void ClipRelease() override { log.add(kRelease, W(a.release)); }
  void GraphVar(uint32_t hash, float v) override { log.add(kGraphVar, W(hash, fb(v))); }
  void GraphRequest(uint32_t anim) override { log.add(kGraphReq, W(anim, 0u, fb(-1.0f), 0u)); }
  float AnimTime() override {
    log.add(kAnimTime, W(0u));
    return a.animTime;
  }
  float AnimLength() override {
    log.add(kAnimLen, W(0u));
    return a.animLen;
  }
  RootMotion GraphRootMotion() override { return a.grm; }
  bool GraphA0() override { return a.a0; }
  bool GraphA8() override { return a.a8; }
  void Hero10ba850() override { log.add(kHero10ba850); }
  void HeroVelocity(const Vec3& v) override {
    log.add(kHeroVel1, W(v, 1u, fb(0.0f), 1u, 0u));
    log.add(kHeroVel2, W(v, 1u, fb(0.0f), 1u));
    log.add(kHeroVel3, W(v, 1u, fb(0.0f), 1u));
  }
  void HeroSpeed(float sp) override {
    log.add(kSpeed1, W(fb(sp)));
    log.add(kSpeed2, W(fb(sp)));
    log.add(kSpeed3, W(fb(sp)));
  }
  bool HasHero() override { return a.hero; }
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
  Vec3 CamOffset() override {
    log.add(kCamOffset);
    return a.camOff;
  }
  Mat4 CamMatrix() override {
    log.add(kCamMatrix, W(0u));
    return a.C;
  }
  void CameraEnter(const Vec3& point) override {
    log.add(kCamF7e5f0, W(point));
    log.add(kCamF7dee0, W(1u));
    cam.f80 = 1, cam.f84 = 2;
    log.add(kCam1061ad0, W(0u, cam.f80, cam.f84));
    uint32_t key = *(uint32_t*)RVA(0xba5b4d0), key2 = *(uint32_t*)RVA(0xba5b4d4);
    log.add(kSubscribe, W(0x14021a0u, 0u, 0u, 0u, key, key2, 0u, 0u, 0x10101u));
  }
  void CameraExit() override {
    if (!a.cam) return;
    log.add(kCamF7e220, W(1u));
    log.add(kCamF7dee0, W(0u));
    log.add(kCam1060f20, W(fb(0.25f)));
    log.add(kCamEnt, W(a.camEnt));
    if (a.camEntOk && a.camComp) log.add(kComp3333, W(FloatFromBits(0x3d4ccccd), FloatFromBits(0x3ee66666)));
  }
  bool Tm2d0(const Vec3& up) override {
    log.add(kTm2d0, W(up));
    return a.tm2d0;
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

// Rotation with the axes on the coordinate axes (signed permutation), so dot products are exact.
Mat4 axis_xform(Rng& r) {
  int p[3] = {0, 1, 2};
  for (int i = 2; i > 0; i--) std::swap(p[i], p[r.next() % (i + 1)]);
  Mat4 m{};
  for (int i = 0; i < 3; i++) (&m.r[i].x)[p[i]] = r.chance(50) ? 1.0f : -1.0f;
  m.r[3] = {r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50), 1};
  return m;
}

void make_ans(Rng& r, Ans& a, int step, float length) {
  a.actorX = !r.chance(5);
  a.A = r.chance(15) ? axis_xform(r) : r.xform(50.0f);
  a.wallOk = !r.chance(15);
  a.perch = r.chance(40);
  a.clip = !r.chance(20);
  a.E = r.chance(20) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}
                     : r.chance(10) ? axis_xform(r) : r.xform(50.0f);
  a.crm = r.rm();
  if (r.chance(15)) a.crm.q = {0, 0, 0, 1};
  a.grm = r.rm();
  switch (r.next() % 8) {
    case 0: a.ev = -r.uni(0.0f, 1.0f); break;
    case 1: a.ev = r.chance(50) ? 0.0f : -0.0f; break;
    case 2: a.ev = FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff)); break;
    default: a.ev = r.uni(0.0f, 3.0f); break;
  }
  a.animTime = r.chance(10) ? length : r.time(2.5f);
  switch (r.next() % 10) {
    case 0: a.animLen = r.chance(50) ? 0.0f : -0.0f; break;
    case 1: a.animLen = r.chance(50) ? FloatFromBits(0x38d1b717) : -FloatFromBits(0x38d1b717); break;
    case 2: a.animLen = std::nextafter(FloatFromBits(0x38d1b717), r.chance(50) ? 1.0f : 0.0f); break;
    case 3: a.animLen = FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff)); break;
    default: a.animLen = r.time(3.0f); break;
  }
  a.release = uint32_t(r.next());
  a.camEnt = uint32_t(r.next()) | 0x80000000u;
  a.a0 = !r.chance(15);
  a.a8 = r.chance(15);
  // Objects the step uses without a null check are always present.
  a.hero = step != 4 || r.chance(80);
  a.mover = step != 4 || r.chance(80);
  a.cam = step != 7 || r.chance(80);
  a.camEntOk = r.chance(70);
  a.camComp = r.chance(70);
  a.tm2d0 = r.chance(50);
  a.camOff = r.v(5.0f);
  a.C = r.xform(50.0f);

  // NaN pairs with distinct payloads where the original's sum order picks the payload, and the target-basis
  // dot at exactly -0.7.
  auto nan = [&r] { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffff)); };
  switch (r.next() % 30) {
    case 0: a.crm.t.x = nan(), a.crm.t.y = nan(); break;
    case 1:
      a.actorX = true;
      a.A.r[1].x = nan(), a.A.r[1].y = nan(), a.A.r[2].x = nan(), a.A.r[2].y = nan();
      break;
    case 2:
      a.actorX = true;
      a.A.r[3].z = nan(), a.A.r[2].z = nan();
      break;
    case 3:
      a.wallOk = true;
      a.E.r[0].z = nan(), a.E.r[1].z = nan();
      break;
    case 5:
      a.wallOk = true;
      a.E.r[0].x = nan(), a.E.r[1].x = nan(), a.E.r[0].y = nan(), a.E.r[1].y = nan();
      break;
    case 4: {
      // A: x rotated a quarter turn (r1 = z, r2 = -y), so the dot is +-QuatToMat(q).r[2].y exactly.
      a.actorX = true;
      a.A.r[0] = {1, 0, 0, 0}, a.A.r[1] = {0, 0, 1, 0}, a.A.r[2] = {0, -1, 0, 0};
      float want = r.chance(50) ? 0.7f : -0.7f;
      for (int tries = 0; tries < 20; tries++) {
        Quat q{0, r.uni(-0.5f, 0.5f), r.uni(-0.5f, 0.5f), r.uni(0.4f, 0.9f)};
        q.x = (q.y * q.z - want * 0.5f) / q.w;
        float f = QuatToMat(q).r[2].y;
        for (int k = 0; k < 4096 && f != want; k++) {
          bool up = (f < want) == (QuatToMat({std::nextafter(q.x, 10.0f), q.y, q.z, q.w}).r[2].y > f);
          q.x = std::nextafter(q.x, up ? 10.0f : -10.0f);
          f = QuatToMat(q).r[2].y;
        }
        if (f == want) {
          a.crm.q = q;
          g_exact07++;
          break;
        }
      }
      break;
    }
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
CamState read_cam() {
  CamState c;
  std::memcpy(&c.f80, g_cam + 0x80, 4);
  std::memcpy(&c.f84, g_cam + 0x84, 4);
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
using FnB = MSABI bool (*)(void*);
using FnBatch = MSABI void (*)(void**, int, float);

const char* kSteps[] = {"enter", "motion", "refresh", "done", "exit", "localenter", "check", "localexit"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, clips = 0, perch = 0, flipped = 0, doneTrue = 0, checkTrue = 0;
  long stepCount[8] = {};
  ToJumpShared ps;
  ToJumpLocal pd;
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0; k < sizeof g_D; k++) g_D[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < 0x800; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (size_t k = 0x80; k < 0x900; k += 4) *(uint32_t*)(g_cam + k) = uint32_t(r.next());
    for (size_t k = 0x5d0; k < 0x630; k += 4) *(uint32_t*)(g_graph + k) = uint32_t(r.next());
    void* vt = g_svt;
    std::memcpy(g_S, &vt, 8);
    set_ptr(g_S, 0x10, g_actor);
    set_ptr(g_S, 0x48, g_sm);
    set_ptr(g_S, 0xf0, g_cache);
    g_S[0x25] = 1;
    float scale = r.uni(0.5f, 2.0f);
    std::memcpy(g_S + 0x18, &scale, 4);
    set_ptr(g_D, 0x10, g_actor);
    set_ptr(g_D, 0x110, g_tm);
    set_ptr(g_D, 0x128, g_cache);
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    *(uint16_t*)(g_camEntObj + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    std::memcpy(&ps, g_S, sizeof ps);
    std::memcpy(&pd, g_D, sizeof pd);
    MoverState mv = read_mover();
    CamState cam = read_cam();
    std::memset(g_data, 0xcd, sizeof g_data);
    uint32_t entity = uint32_t(r.next());
    std::memcpy(g_data + 0x24, &entity, 4);

    std::vector<int> plan = {0, 5};
    int frames = int(r.next() % 5);
    for (int f = 0; f < frames; f++)
      for (int st : {1, 2, 6}) plan.push_back(st);
    if (r.chance(20)) plan.push_back(3);
    if (r.chance(70)) plan.push_back(4), plan.push_back(7);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, ps.length);
      apply(a);
      PortWorld pw(a, ps, mv, cam);
      bool o = false, p = false;
      void* arr[2] = {g_S, g_S};
      switch (st) {
        case 0:
          ((Fn2)RVA(0x1400760))(g_S, g_data);
          ToJumpOnEnter(ps, entity, pw);
          break;
        case 1:
          ((FnBatch)RVA(0x1400c00))(arr, 1, 0.016f);
          ToJumpMotion(ps, pw);
          break;
        case 2:
          ((FnBatch)RVA(0x1400c70))(arr, 1, 0.016f);
          ToJumpRefresh(ps, pw);
          break;
        case 3:
          o = ((FnB)RVA(0x14009b0))(g_S);
          p = ToJumpDone(ps, pw);
          doneTrue += o;
          break;
        case 4:
          ((Fn3)RVA(0x1400a10))(g_S, nullptr, g_data);
          ToJumpOnExit(ps, pw);
          break;
        case 5:
          ((Fn2)RVA(0x1401e30))(g_D, g_data);
          ToJumpLocalOnEnter(pd, pw);
          break;
        case 6:
          o = ((FnB)RVA(0x1401fc0))(g_D);
          p = ToJumpLocalCheckTransitions(ps, pw);
          checkTrue += o;
          break;
        default:
          ((Fn3)RVA(0x1402060))(g_D, nullptr, g_data);
          ToJumpLocalOnExit(pw);
          break;
      }
      steps++;
      stepCount[st]++;
      if (st == 0) {
        clips += a.clip;
        perch += a.perch;
        flipped += a.clip && ps.anim != 0 && std::fabs(ps.param) > 0.5f;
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
      if (oc.f80 != cam.f80 || oc.f84 != cam.f84) why += " camera";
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
  std::printf("wallcrawl_tojump_oracle: %ld cases, %ld steps (enter %ld, motion %ld, refresh %ld, done %ld, "
              "exit %ld, check %ld), %ld clip, %ld from perch, %ld param > 0.5, %ld done true, %ld check true, "
              "%ld exact -0.7 tries, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[1], stepCount[2], stepCount[3], stepCount[4], stepCount[6], clips,
              perch, flipped, doneTrue, checkTrue, g_exact07, bad);
  return bad ? 1 : 0;
}
