// Oracle test of port/wallcrawl/shared.cpp: runs the original HeroStateWallCrawlMove (activation 0x13e8cd0 with
// the base's 0x13da0d0 and 0x13dae60, OnEnter 0x13e8d60 with the base's 0x13da200, 0x13dc9e0, refresh 0x13da480,
// clips 0x13e9d90, IK 0x13db050 and vf27 0x13e9200, message vf15 0x13e8ff0 with 0x13e9d90 and 0x13e9760, batch
// 0x13e92b0, OnExit 0x13e9110 with 0x13daa60 and the base's 0x13da330 / 0x13da720) from Spider-Man2.exe (mapped
// at 0x140000000) with the state's real vtable 0x5469078, the math leaves real (Mat4_Inverse, SpringStep,
// AngleBetweenUnnorm, EngineCos, 0x1138800) and every engine call patched to a recorder that answers from the
// step's answers; the port answers from the same answers. Each case runs activation, OnEnter, up to five
// message/batch frames and OnExit on the same object. Compared after every step: the ordered call logs with their
// arguments, the state +0x100..+0x1e0 and the engine fields the states write (z bias word, mover +0x624 and
// +0x6f8..+0x708, HMM +0xf38, the two crawl tags). Needs the game files.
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
#include "msm2/wallcrawl_shared.h"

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
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC,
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
  float nan() { return FloatFromBits(0x7fc00000u | uint32_t(next() & 0x803fffff)); }
  float f(float scale) {
    switch (next() % 60) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return nan();
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Quat quat() {
    if (chance(3)) return {f(1), f(1), f(1), f(1)};
    for (;;) {
      Quat q{uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
      if (l > 1e-2f && l <= 1.0f) return {q.x / l, q.y / l, q.z / l, q.w / l};
    }
  }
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
};

// Classes the exits ask about (ClassInfo_IsA on the next state).
const uint64_t kClasses[] = {0xb259ed0, 0xb25a3d0, 0xb240ea0, 0xb233750, 0xb234a10, 0xb24e350,
                             0xb251990, 0xb232ec0, 0xb23f190, 0xb25ac30, 0xb25aa00};
constexpr int kNumClasses = sizeof kClasses / sizeof kClasses[0];
const uint32_t kMsgHashes[5] = {0x8011f4c8, 0xaed29f20, 0xa8ee1a0a, 0xbcb74ebf, 0xc6d5613e};

// Answers to the engine calls of one step.
struct Ans {
  bool actorX;
  Mat4 A;
  bool b8, b8bit, vh, vhVol, hmm, hmmMover, lod, wallOk, plat, mover, local, tracker;
  Mat4 E;
  bool isa[kNumClasses];
  bool hpcA8, prevPerch, cam;
  bool ikGlobal, ik318, ikm, c310, cik;
  bool cfgo;
  float cfg[9];
  bool tag2d8, tag98;
  bool layer0, layer0f4;
  uint32_t layer0Anim, layer0Var;
  bool altIdle, hasAnim, probe, tune, reqInst;
  bool msgHas[5];
  uint32_t msgVal[5];
  uint32_t graphVarU;
  int32_t speedIndex;
  Vec3 vel, fwd;
  float dt, len;
};

uint32_t handle_copy(uint32_t h) { return h * 2654435761u + 0x1001u; }

#define KINDS(X)                                                                                              \
  X(Init) X(ZVol) X(ZBias) X(Macro) X(HmmOn) X(HmmOff) X(Lod) X(Enter) X(Exit) X(HandleCopy) X(EntMat) X(PlatOn) \
  X(Platform) X(AddComp) X(IsA) X(Clear4000) X(Prev) X(LiftFeet) X(Vel2) X(Vel3) X(Event) X(MoverUp) X(Cam)     \
  X(MoverReset) X(IkOn) X(IkOff) X(IkMgr) X(CustomOff) X(CustomSnap) X(Cfg) X(F5c8) X(L0Var) X(HasAnim)        \
  X(ProbeOn) X(ProbeOff) X(TuneCheck) X(Untune1) X(Untune2) X(MsgBase) X(MsgFind) X(MsgGet) X(VarU) X(SpeedIdx) \
  X(Restart) X(Reset) X(VarInt) X(VarHash) X(Var) X(Request) X(Vel) X(Dt) X(Rate) X(Len)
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

// ---- original-side objects ----------------------------------------------------------------------------------

alignas(16) uint8_t g_S[0x1e0];
alignas(16) uint8_t g_data[0x60];
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_xobj[0xa0];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_graph[0x100];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_hmm[0x1000];
alignas(16) uint8_t g_b8[0x800];
alignas(16) uint8_t g_hpc[0x100], g_hpcB8[0x100], g_flagObj[0x10], g_macro[0x10], g_camMgr[0x10];
alignas(16) uint8_t g_vh[0x10], g_lod[0x10], g_local[0x20], g_tracker[0x10], g_probe[0x10], g_cik[0x10];
alignas(16) uint8_t g_ikm[0x10], g_ik318[0x10], g_c310[0x10], g_tag2d8[0x300], g_tag98[0x80];
alignas(16) uint8_t g_cfg[0x100], g_cfgo[0x40];
alignas(16) uint8_t g_inst[0x10], g_inst2[0x10];
alignas(16) uint8_t g_msg[0x10], g_msgDesc[0x20];
alignas(16) uint8_t g_stab[0x30];
uint32_t g_svals[8];
uint8_t g_wallEnt[0x100], g_moverSub[0x10], g_platObj[0x10];
void* g_flagVt[0x10];
void* g_macroVt[0x10];
void* g_camVt[0x10];
void* g_moverVt[0x20];
uint8_t g_msgIdx[5];

void set_ptr(uint8_t* base, size_t off, const void* v) { std::memcpy(base + off, &v, 8); }

uint32_t obj_id(const void* p) { return p == nullptr ? 0u : 1u; }

MSABI void o_init(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kInit);
}
MSABI void* o_findcomp(uint8_t* list, uint8_t* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  uint64_t c = (uint64_t)cls - g_exe.base;
  switch (c) {
    case 0xc20f1e0: return g_a.vh ? g_vh : nullptr;
    case 0xb1f1e20: return g_macro;
    case 0xb221c40: return g_a.hmm ? g_hmm : nullptr;
    case 0xc2085a0: return g_a.lod ? g_lod : nullptr;
    case 0xb259fe0: return g_a.local ? g_local : nullptr;
    case 0xb1f4bb0: return g_a.tracker ? g_tracker : nullptr;
    case 0xb1f26d0: return g_hpc;
    case 0xb1f4ab0: return g_a.probe ? g_probe : nullptr;
    case 0xb21da10: return g_a.cik ? g_cik : nullptr;
    case 0xc1e2470: return g_a.ikm ? g_ikm : nullptr;
  }
  std::fprintf(stderr, "findcomp %llx\n", (unsigned long long)c);
  std::abort();
}
MSABI void* o_zvol(void* comp, uint8_t* cls) {
  if (comp != g_vh || cls != (uint8_t*)RVA(0xb260bc0)) std::abort();
  g_olog.add(kZVol);
  return g_a.vhVol ? g_vh : nullptr;
}
MSABI void o_zbias(void* obj, uint64_t a) {
  if (obj != g_xobj) std::abort();
  g_olog.add(kZBias, W(b32(a)));
}
MSABI void o_macro(void* m, uint64_t f) {
  if (m != g_macro) std::abort();
  g_olog.add(kMacro, W(b32(f)));
}
MSABI void o_hmmOn(void* h) { g_olog.add(kHmmOn, W(obj_id(h))); }
MSABI void o_hmmOff(void* h) { g_olog.add(kHmmOff, W(obj_id(h))); }
MSABI void* o_hmmMover(void* h) {
  if (h != g_hmm) std::abort();
  return g_a.hmmMover ? g_mover : nullptr;
}
MSABI void o_lod(void* c, uint64_t v) {
  if (c != g_lod) std::abort();
  g_olog.add(kLod, W(b8(v)));
}
MSABI void o_enter(void* s, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kEnter);
}
MSABI void o_exit(void* s, void*, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kExit);
}
MSABI uint32_t* o_handlecopy(const uint32_t* h, uint32_t* out) {
  g_olog.add(kHandleCopy, W(*h));
  *out = handle_copy(*h);
  return out;
}
MSABI void* o_lookup(const uint32_t* h) {
  if (h != (uint32_t*)(g_S + 0x100)) std::abort();
  return g_a.wallOk ? g_wallEnt : nullptr;
}
MSABI Mat4* o_entmat(void* e, Mat4* out) {
  if (e != g_wallEnt) std::abort();
  g_olog.add(kEntMat);
  *out = g_a.E;
  return out;
}
MSABI void* o_platon(void* e) {
  g_olog.add(kPlatOn, W(obj_id(e)));
  return g_a.plat ? g_platObj : nullptr;
}
MSABI void* o_moversub(void* m) {
  if (m != g_mover) std::abort();
  return g_moverSub;
}
MSABI void o_platform(void* p, uint32_t h, uint64_t a, uint64_t b) {
  if (p != g_moverSub) std::abort();
  g_olog.add(kPlatform, W(h, b8(a), b8(b)));
}
MSABI void* o_addcomp(void* actor, uint8_t* cls, uint64_t a) {
  if (actor != g_actor) std::abort();
  g_olog.add(kAddComp, W(b32((uint64_t)cls - g_exe.base), b8(a)));
  return nullptr;
}
MSABI bool o_isa(void* next, uint8_t* cls) {
  if (next != g_data + 0x40) std::abort();
  uint64_t c = (uint64_t)cls - g_exe.base;
  g_olog.add(kIsA, W(b32(c)));
  for (int i = 0; i < kNumClasses; i++)
    if (kClasses[i] == c) return g_a.isa[i];
  std::abort();
}
MSABI void o_clear4000(void* o, uint64_t f) {
  if (o != g_flagObj) std::abort();
  g_olog.add(kClear4000, W(b32(f)));
}
MSABI void* o_prev(void* p, uint64_t a) {
  if (p != g_hpcB8 + 0x40) std::abort();
  g_olog.add(kPrev, W(b32(a)));
  return (void*)RVA(g_a.prevPerch ? 0xb25b030 : 0xb25ac30);
}
MSABI void o_liftfeet(void* h, const Vec3* v, uint64_t a, float b, uint64_t c, uint64_t d) {
  if (h != g_hmm) std::abort();
  g_olog.add(kLiftFeet, W(*v, b8(a), fb(b), b8(c), b8(d)));
}
MSABI void o_vel2(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hmm) std::abort();
  g_olog.add(kVel2, W(*v, b8(a), fb(b), b8(c)));
}
MSABI void o_vel3(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hmm) std::abort();
  g_olog.add(kVel3, W(*v, b8(a), fb(b), b8(c)));
}
uint32_t g_handle29ba730 = 0x5150;
MSABI uint32_t* o_29ba730(void* h, uint32_t* out) {
  if (h != g_hmm) std::abort();
  *out = g_handle29ba730;
  return out;
}
MSABI void o_event(void* tab, uint32_t ev, uint32_t h, void*, uint64_t s20, uint64_t s28, uint64_t s30,
                   uint64_t s38, uint64_t s40, float s48, float s50, uint64_t s58, uint64_t s60) {
  if (tab != (void*)RVA(0xbb51c20)) std::abort();
  g_olog.add(kEvent, W(ev, h, b32(s20), b8(s28), b32(s30), b32(s30 >> 32), b32(s38), b8(s40), fb(s48), fb(s50),
                       b32(s58), b32(s58 >> 32), b32(s60), b32(s60 >> 32)));
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_cam(void* c, uint64_t a, uint64_t b, float f) {
  if (c != g_camMgr) std::abort();
  g_olog.add(kCam, W(b32(a), b32(b), fb(f)));
}
MSABI void o_moverreset(void* p, uint64_t a) {
  if (p != g_moverSub) std::abort();
  g_olog.add(kMoverReset, W(b8(a)));
}
MSABI void o_ikon(void* ik, uint32_t h, uint64_t a, uint64_t b, uint64_t s20, float s28, float s30,
                  uint64_t s38) {
  if (ik != g_ik318) std::abort();
  g_olog.add(kIkOn, W(h, b32(a), b8(b), b8(s20), fb(s28), fb(s30), b32(s38)));
}
MSABI void o_ikoff(void* ik, uint32_t h, uint64_t a) {
  if (ik != g_ik318) std::abort();
  g_olog.add(kIkOff, W(h, b32(a)));
}
MSABI void o_ikmgr(void* c, uint32_t h, uint64_t a) {
  if (c != g_ikm && c != g_c310) std::abort();
  g_olog.add(kIkMgr, W(c == g_ikm ? 1u : 2u, h, b8(a)));
}
MSABI void o_customoff(void* c, uint64_t a) {
  if (c != g_cik) std::abort();
  g_olog.add(kCustomOff, W(b8(a)));
}
MSABI void o_customsnap(void* c) {
  if (c != g_cik) std::abort();
  g_olog.add(kCustomSnap);
}
MSABI void* o_travcfg(void*) { return g_cfg; }
MSABI void* o_cfgo(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kCfg);
  return g_a.cfgo ? g_cfgo : nullptr;
}
MSABI void o_f5c8(void* m, float a, float b, float c) {
  g_olog.add(kF5c8, W(obj_id(m), fb(a), fb(b), fb(c)));
}
MSABI uint32_t* o_handleget(uint8_t* g, uint32_t* out, uint64_t a) {
  if (g != g_graph + 0x70 || b32(a) != 0) std::abort();
  *out = 0x1a1a;
  return out;
}
MSABI void* o_entreg(void* tab, uint32_t h) {
  if (tab != (void*)RVA(0xba9da60)) std::abort();
  if (h == 0x1a1a) return g_a.layer0 ? g_inst : nullptr;
  if (h == 0xc1c1) return g_a.reqInst ? g_inst2 : nullptr;
  std::abort();
}
MSABI uint32_t* o_l0var(uint8_t* g, uint32_t* out, uint32_t h, uint64_t a) {
  if (g != g_graph + 0x70) std::abort();
  g_olog.add(kL0Var, W(h, b32(a), *out));
  *out = g_a.layer0Var;
  return out;
}
MSABI void* o_hasanim(void* g, uint32_t anim) {
  if (g != g_graph) std::abort();
  g_olog.add(kHasAnim, W(anim));
  return g_a.hasAnim ? g_inst : nullptr;
}
MSABI void o_probeon(void* c) { g_olog.add(kProbeOn, W(obj_id(c))); }
MSABI void o_probeoff(void* c) {
  if (c != g_probe) std::abort();
  g_olog.add(kProbeOff);
}
MSABI bool o_tunecheck(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kTuneCheck);
  return g_a.tune;
}
MSABI void o_untune1(void* m) {
  if (m != g_mover) std::abort();
  g_olog.add(kUntune1);
}
MSABI void o_untune2(void* m) {
  if (m != g_mover) std::abort();
  g_olog.add(kUntune2);
}
MSABI void o_msgbase(void* s, void* m, uint64_t a) {
  if (s != g_S || m != g_msg) std::abort();
  g_olog.add(kMsgBase, W(b8(a)));
}
MSABI uint8_t* o_msgfind(uint8_t* d, uint32_t h) {
  if (d != g_msgDesc + 0x10) std::abort();
  g_olog.add(kMsgFind, W(h));
  for (int i = 0; i < 5; i++)
    if (kMsgHashes[i] == h) return g_a.msgHas[i] ? &g_msgIdx[i] : nullptr;
  std::abort();
}
MSABI bool o_msgget(void* m, uint32_t idx, void* dst, uint32_t size) {
  if (m != g_msg || idx >= 5 || size != 4) std::abort();
  g_olog.add(kMsgGet, W(idx, size));
  std::memcpy(dst, &g_a.msgVal[idx], 4);
  return true;
}
MSABI uint32_t o_varu(void* g, uint32_t h) {
  if (g != g_graph) std::abort();
  g_olog.add(kVarU, W(h));
  return g_a.graphVarU;
}
MSABI int32_t o_speedidx(void* tab, uint32_t v) {
  if (tab != g_stab) std::abort();
  g_olog.add(kSpeedIdx, W(v));
  return g_a.speedIndex;
}
uint32_t inst_id(void* i) { return i == g_inst ? 1u : i == g_inst2 ? 2u : 0xbadu; }
MSABI void o_restart(void* inst, uint32_t h, uint64_t a) { g_olog.add(kRestart, W(inst_id(inst), h, b8(a))); }
MSABI void o_reset(void* inst, uint32_t h, uint64_t a) { g_olog.add(kReset, W(inst_id(inst), h, b8(a))); }
MSABI void o_varint(void* g, uint32_t h, uint32_t v) {
  if (g != g_graph) std::abort();
  g_olog.add(kVarInt, W(h, v));
}
MSABI void o_varhash(void* g, uint32_t h, uint32_t v) {
  if (g != g_graph) std::abort();
  g_olog.add(kVarHash, W(h, v));
}
MSABI void o_var(void* g, uint32_t h, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kVar, W(h, fb(v)));
}
MSABI uint32_t* o_request(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float s20, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kRequest, W(anim, b32(r9), fb(s20), b32(s28), b32(s28 >> 32)));
  *out = 0xc1c1;
  return out;
}
MSABI Vec3* o_vel(void* m, Vec3* out, uint64_t a) {
  if (m != g_mover) std::abort();
  g_olog.add(kVel, W(b8(a)));
  *out = g_a.vel;
  return out;
}
MSABI float o_dt(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kDt);
  return g_a.dt;
}
MSABI void o_rate(void* g, float r, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kRate, W(fb(r), b8(a)));
}
MSABI float o_len(void* g) {
  if (g != g_graph) std::abort();
  g_olog.add(kLen);
  return g_a.len;
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // base activation, 0x13dae60
      {0x13da0e2, (void*)&o_init},       {0x13dae9a, (void*)&o_findcomp},   {0x13daea5, (void*)&o_findcomp},
      {0x13daebb, (void*)&o_zvol},       {0x13daf66, (void*)&o_zbias},      {0x13daf82, (void*)&o_findcomp},
      {0x13daf8d, (void*)&o_findcomp},   {0x13dafb7, (void*)&o_findcomp},   {0x13dafc2, (void*)&o_findcomp},
      {0x13dafd2, (void*)&o_hmmOn},      {0x13dafd9, (void*)&o_hmmOff},     {0x13dafe6, (void*)&o_hmmMover},
      {0x13db011, (void*)&o_findcomp},   {0x13db01c, (void*)&o_findcomp},   {0x13db02b, (void*)&o_lod},
      // base OnEnter, refresh, 0x13dc9e0
      {0x13da21b, (void*)&o_enter},      {0x13da229, (void*)&o_handlecopy}, {0x13da257, (void*)&o_lookup},
      {0x13da25f, (void*)&o_platon},     {0x13da285, (void*)&o_moversub},   {0x13da29a, (void*)&o_platform},
      {0x13da2cc, (void*)&o_findcomp},   {0x13da2d7, (void*)&o_findcomp},   {0x13da493, (void*)&o_lookup},
      {0x13da4a5, (void*)&o_entmat},     {0x13dca02, (void*)&o_findcomp},   {0x13dca0d, (void*)&o_findcomp},
      {0x13dca2a, (void*)&o_addcomp},
      // base OnExit, 0x13da720
      {0x13da348, (void*)&o_exit},       {0x13da360, (void*)&o_isa},        {0x13da377, (void*)&o_isa},
      {0x13da38e, (void*)&o_isa},        {0x13da3a5, (void*)&o_isa},        {0x13da3b8, (void*)&o_isa},
      {0x13da3cb, (void*)&o_isa},        {0x13da3de, (void*)&o_isa},        {0x13da406, (void*)&o_isa},
      {0x13da45e, (void*)&o_moversub},   {0x13da468, (void*)&o_moverreset}, {0x13da76f, (void*)&o_zbias},
      {0x13da78c, (void*)&o_findcomp},   {0x13da797, (void*)&o_findcomp},   {0x13da7e5, (void*)&o_prev},
      {0x13da8c9, (void*)&o_liftfeet},   {0x13da8e2, (void*)&o_vel2},       {0x13da8fb, (void*)&o_vel3},
      {0x13da90d, (void*)&o_hmmOff},     {0x13da91d, (void*)&o_29ba730},    {0x13da973, (void*)&o_event},
      {0x13da987, (void*)&o_isa},        {0x13da9ae, (void*)&o_hmmMover},   {0x13da9c2, (void*)&o_moverup},
      {0x13da9ca, (void*)&o_hmmMover},   {0x13daa25, (void*)&o_findcomp},   {0x13daa30, (void*)&o_findcomp},
      {0x13daa4a, (void*)&o_lod},
      // IK 0x13db050 / 0x13daa60
      {0x13db0ba, (void*)&o_ikon},       {0x13db0e2, (void*)&o_ikon},       {0x13db10a, (void*)&o_ikon},
      {0x13db132, (void*)&o_ikon},       {0x13db15b, (void*)&o_findcomp},   {0x13db166, (void*)&o_findcomp},
      {0x13db17e, (void*)&o_ikmgr},      {0x13db18e, (void*)&o_ikmgr},      {0x13db1a1, (void*)&o_addcomp},
      {0x13daa8b, (void*)&o_ikoff},      {0x13daa9b, (void*)&o_ikoff},      {0x13daaab, (void*)&o_ikoff},
      {0x13daabb, (void*)&o_ikoff},      {0x13daade, (void*)&o_ikmgr},      {0x13daaee, (void*)&o_ikmgr},
      {0x13dab0c, (void*)&o_findcomp},   {0x13dab17, (void*)&o_findcomp},   {0x13dab26, (void*)&o_customoff},
      // Move OnEnter, vf27
      {0x13e8d8b, (void*)&o_travcfg},    {0x13e8d97, (void*)&o_cfgo},       {0x13e8dcf, (void*)&o_f5c8},
      {0x13e8e62, (void*)&o_handleget},  {0x13e8e72, (void*)&o_entreg},     {0x13e8ead, (void*)&o_l0var},
      {0x13e8f29, (void*)&o_hasanim},    {0x13e8f64, (void*)&o_findcomp},   {0x13e8f6f, (void*)&o_findcomp},
      {0x13e8f77, (void*)&o_probeon},    {0x13e8f9d, (void*)&o_findcomp},   {0x13e8fa8, (void*)&o_findcomp},
      {0x13e8fcc, (void*)&o_customsnap}, {0x13e920d, (void*)&o_tunecheck},
      // Move OnExit
      {0x13e9146, (void*)&o_findcomp},   {0x13e9151, (void*)&o_findcomp},   {0x13e915e, (void*)&o_probeoff},
      {0x13e9182, (void*)&o_untune1},    {0x13e918a, (void*)&o_untune2},    {0x13e919e, (void*)&o_isa},
      {0x13e91be, (void*)&o_isa},
      // Move message, 0x13e9d90, 0x13e9760
      {0x13e9003, (void*)&o_msgbase},    {0x13e9014, (void*)&o_msgfind},    {0x13e9031, (void*)&o_msgget},
      {0x13e9042, (void*)&o_msgfind},    {0x13e905f, (void*)&o_msgget},     {0x13e9070, (void*)&o_msgfind},
      {0x13e908d, (void*)&o_msgget},     {0x13e909e, (void*)&o_msgfind},    {0x13e90bb, (void*)&o_msgget},
      {0x13e90cc, (void*)&o_msgfind},    {0x13e90e9, (void*)&o_msgget},     {0x13e9db5, (void*)&o_varu},
      {0x13e9dc3, (void*)&o_speedidx},   {0x13e9dfb, (void*)&o_handleget},  {0x13e9e0b, (void*)&o_entreg},
      {0x13e9e20, (void*)&o_restart},    {0x13e9e43, (void*)&o_varint},     {0x13e9e62, (void*)&o_handleget},
      {0x13e9e72, (void*)&o_entreg},     {0x13e9e87, (void*)&o_reset},      {0x13e9eb1, (void*)&o_var},
      {0x13e9ec5, (void*)&o_varhash},    {0x13e9ef3, (void*)&o_request},    {0x13e9f01, (void*)&o_entreg},
      {0x13e9f16, (void*)&o_restart},    {0x13e9914, (void*)&o_dt},         {0x13e998e, (void*)&o_rate},
      {0x13e99a3, (void*)&o_var},        {0x13e9a1f, (void*)&o_len},        {0x13e9a6d, (void*)&o_rate},
      {0x13e9c6b, (void*)&o_dt},         {0x13e9d8b, (void*)&o_var},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);

  g_flagVt[0x58 / 8] = (void*)&o_clear4000;
  g_macroVt[0x50 / 8] = (void*)&o_macro;
  g_camVt[0x50 / 8] = (void*)&o_cam;
  g_moverVt[0x80 / 8] = (void*)&o_vel;
  set_ptr(g_flagObj, 0, g_flagVt);
  set_ptr(g_macro, 0, g_macroVt);
  set_ptr(g_camMgr, 0, g_camVt);
  set_ptr(g_mover, 0, g_moverVt);
  set_ptr(g_cache, 0x50, g_graph);
  set_ptr(g_cache, 0x80, g_cfg);
  set_ptr(g_hpc, 0xb8, g_hpcB8);
  set_ptr(g_hpcB8, 0x50, g_hpcB8 + 0x40);
  set_ptr(g_local, 0x10, g_actor);
  set_ptr(g_msg, 0, g_msgDesc);
  for (int i = 0; i < 5; i++) g_msgIdx[i] = uint8_t(i);
  set_ptr(g_stab, 0x20, &g_svals[1]);
  set_ptr((uint8_t*)RVA(0x9e9ba70), 0, g_stab);
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
}

// Config floats as the original reads them: block + 8 .. + 0x28.
void put_cfg(uint8_t* block, const float* c) { std::memcpy(block + 8, c, 9 * 4); }

void apply(const Ans& a) {
  std::memcpy(g_xobj, &a.A, sizeof a.A);
  set_ptr(g_actor, 0, a.actorX ? g_xobj : nullptr);
  set_ptr(g_cache, 0xb8, a.b8 ? g_b8 : nullptr);
  g_b8[0x7ff] = uint8_t((g_b8[0x7ff] & ~0x40) | (a.b8bit ? 0x40 : 0));
  set_ptr(g_cache, 0xf8, a.mover ? g_mover : nullptr);
  set_ptr(g_cache, 0x60, a.cam ? g_camMgr : nullptr);
  set_ptr(g_cache, 0x2d8, a.tag2d8 ? g_tag2d8 : nullptr);
  set_ptr(g_cache, 0x98, a.tag98 ? g_tag98 : nullptr);
  set_ptr(g_cache, 0x318, a.ik318 ? g_ik318 : nullptr);
  set_ptr(g_cache, 0x310, a.c310 ? g_c310 : nullptr);
  set_ptr(g_hpc, 0xa8, a.hpcA8 ? g_flagObj : nullptr);
  set_ptr(g_hpc, 0xf0, a.hmm ? g_hmm : nullptr);
  put_cfg(g_cfg + 0x90, a.cfg);
  float alt[9];
  for (int i = 0; i < 9; i++) alt[i] = a.cfg[8 - i];
  put_cfg(g_cfgo, alt);
  std::memcpy(g_inst, &a.layer0Anim, 4);
  g_inst[4] = uint8_t(a.layer0f4 ? 0x0c : 0x08);
  *(uint8_t*)RVA(0x99e8375) = a.altIdle;
  *(uint8_t*)RVA(0x99e6ed4) = a.ikGlobal;
  std::memcpy(g_mover + 0x680, &a.fwd, 12);
  g_olog = Log{};
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct Fields {
  uint16_t zbias;
  uint32_t m624, m6f8[5], f38, t240, t6c;
  bool operator==(const Fields&) const = default;
};

Fields read_fields() {
  Fields f;
  std::memcpy(&f.zbias, g_xobj + 0x9c, 2);
  std::memcpy(&f.m624, g_mover + 0x624, 4);
  std::memcpy(f.m6f8, g_mover + 0x6f8, 20);
  std::memcpy(&f.f38, g_hmm + 0xf38, 4);
  std::memcpy(&f.t240, g_tag2d8 + 0x240, 4);
  std::memcpy(&f.t6c, g_tag98 + 0x6c, 4);
  return f;
}

struct PortWorld : SharedWorld {
  Log log;
  const Ans& a;
  Fields f;
  PortWorld(const Ans& a_, const Fields& f_) : a(a_), f(f_) {}

  Mat4 Ident() {
    Mat4 m;
    std::memcpy(&m, (void*)RVA(0xa019980), sizeof m);
    return m;
  }
  bool Isa(uint64_t cls) {
    for (int i = 0; i < kNumClasses; i++)
      if (kClasses[i] == cls) return a.isa[i];
    std::abort();
  }

  void InitProcessor() override { log.add(kInit); }
  bool CacheB8() override { return a.b8; }
  bool CacheB8Bit() override { return a.b8bit; }
  bool ZBiasDisabled() override {
    if (!a.vh) return false;
    log.add(kZVol);
    return a.vhVol;
  }
  void ZBias(int16_t v) override {
    if (f.zbias == uint16_t(v)) return;
    f.zbias = uint16_t(v);
    log.add(kZBias, W(0xffffffffu));
  }
  void MacroFlag(uint32_t v) override { log.add(kMacro, W(v)); }
  void HmmMode(bool crawl) override { log.add(crawl ? kHmmOn : kHmmOff, W(uint32_t(a.hmm))); }
  void HmmMover624(int32_t v) override {
    if (a.hmm && a.hmmMover) f.m624 = uint32_t(v);
  }
  void LodLimit(bool v) override {
    if (a.lod) log.add(kLod, W(uint32_t(v)));
  }
  void StateOnEnter() override { log.add(kEnter); }
  void StateOnExit() override { log.add(kExit); }
  uint32_t HandleCopy(uint32_t h) override {
    log.add(kHandleCopy, W(h));
    return handle_copy(h);
  }
  Mat4 EntityMatrix(uint32_t) override {
    if (!a.wallOk) return Ident();
    log.add(kEntMat);
    return a.E;
  }
  void Platform(uint32_t h, bool flag) override {
    log.add(kPlatOn, W(uint32_t(a.wallOk)));
    if (a.mover && a.plat) log.add(kPlatform, W(h, 1u, uint32_t(flag)));
  }
  void EnsureTracker() override {
    if (a.local && !a.tracker) log.add(kAddComp, W(0xb1f4bb0u, 0u));
  }
  bool NextIsA(uint64_t cls) override {
    log.add(kIsA, W(uint32_t(cls)));
    return Isa(cls);
  }
  void PointerCacheClear4000() override {
    if (a.hpcA8) log.add(kClear4000, W(0x4000u));
  }
  bool HasHmm() override { return a.hmm; }
  bool PrevWasPerch() override {
    log.add(kPrev, W(0u));
    return a.prevPerch;
  }
  Mat4 ActorTransform() override { return a.actorX ? a.A : Ident(); }
  void HmmVelocity(const Vec3& v) override {
    log.add(kLiftFeet, W(v, 1u, fb(0.0f), 1u, 0u));
    log.add(kVel2, W(v, 1u, fb(0.0f), 1u));
    log.add(kVel3, W(v, 1u, fb(0.0f), 1u));
  }
  void HmmF38(float v) override { f.f38 = fb(v); }
  void ExitEvent() override {
    log.add(kEvent, W(0x6aeec73fu, g_handle29ba730, 1u, 0u, 0u, 0u, 0u, 0u, fb(0.0f), fb(0.0f), 0u, 0u, 0u, 0u));
  }
  void HmmMoverUp(const Vec3& up) override { log.add(kMoverUp, W(up)); }
  void CameraBlend() override {
    if (a.cam) log.add(kCam, W(0x16u, 2u, 0x3ecccccdu));
  }
  void MoverReset() override {
    if (a.mover) log.add(kMoverReset, W(1u));
  }
  bool IkGlobal() override { return a.ikGlobal; }
  void IkChain(uint32_t h, bool on) override {
    if (!a.ik318) return;
    if (on)
      log.add(kIkOn, W(h, 0u, 1u, 0u, 0x3ee66666u, 0x3ee66666u, 0u));
    else
      log.add(kIkOff, W(h, 0u));
  }
  void IkManager(uint32_t h) override {
    if (a.ikm) log.add(kIkMgr, W(1u, h, 0u));
  }
  void Cache310(uint32_t h) override {
    if (a.c310) log.add(kIkMgr, W(2u, h, 1u));
  }
  void AddCustomIk() override { log.add(kAddComp, W(0xb21da10u, 0u)); }
  void CustomIkOff() override {
    if (a.cik) log.add(kCustomOff, W(0u));
  }
  void CustomIkSnap() override {
    if (a.cik) log.add(kCustomSnap);
  }
  CrawlConfig Config() override {
    log.add(kCfg);
    CrawlConfig c;
    float v[9];
    for (int i = 0; i < 9; i++) v[i] = a.cfgo ? a.cfg[8 - i] : a.cfg[i];
    std::memcpy(&c, v, sizeof c);
    return c;
  }
  void MoverF5c8(float x, float y, float z) override { log.add(kF5c8, W(uint32_t(a.mover), fb(x), fb(y), fb(z))); }
  void CrawlTags() override {
    if (a.tag2d8) f.t240 = 0x23;
    if (a.tag98) f.t6c = 0x23a6c864;
  }
  bool Layer0(uint32_t* anim, bool* f4) override {
    if (!a.layer0) return false;
    *anim = a.layer0Anim;
    *f4 = a.layer0f4;
    return true;
  }
  uint32_t Layer0Var(uint32_t h) override {
    log.add(kL0Var, W(h, 0u, 0u));
    return a.layer0Var;
  }
  bool AltIdle() override { return a.altIdle; }
  bool GraphHasAnim(uint32_t anim) override {
    log.add(kHasAnim, W(anim));
    return a.hasAnim;
  }
  void SurfaceProbe(bool on) override {
    if (on)
      log.add(kProbeOn, W(uint32_t(a.probe)));
    else if (a.probe)
      log.add(kProbeOff);
  }
  bool TuneMoverCheck() override {
    log.add(kTuneCheck);
    return a.tune;
  }
  void TuneMover() override {
    uint32_t v[5] = {0, 0x3e4ccccd, 0x3dcccccd, 0x3dcccccd, 0x3dcccccd};
    std::memcpy(f.m6f8, v, sizeof v);
  }
  void UntuneMover() override {
    if (!a.mover) return;
    log.add(kUntune1);
    log.add(kUntune2);
  }
  void MessageBase() override { log.add(kMsgBase, W(1u)); }
  void MessageField(uint32_t h, void* dst, uint32_t size) override {
    log.add(kMsgFind, W(h));
    for (uint32_t i = 0; i < 5; i++)
      if (kMsgHashes[i] == h) {
        if (!a.msgHas[i]) return;
        log.add(kMsgGet, W(i, size));
        std::memcpy(dst, &a.msgVal[i], 4);
        return;
      }
    std::abort();
  }
  uint32_t GraphVarU(uint32_t h) override {
    log.add(kVarU, W(h));
    return a.graphVarU;
  }
  int32_t SpeedIndex(uint32_t v) override {
    log.add(kSpeedIdx, W(v));
    return a.speedIndex;
  }
  uint32_t SpeedValue(int32_t i) override { return g_svals[i + 1]; }
  void Layer0Restart(uint32_t h) override {
    if (a.layer0) log.add(kRestart, W(1u, h, 1u));
  }
  void Layer0Reset(uint32_t h) override {
    if (a.layer0) log.add(kReset, W(1u, h, 1u));
  }
  void GraphVarInt(uint32_t h, uint32_t v) override { log.add(kVarInt, W(h, v)); }
  void GraphVarHash(uint32_t h, uint32_t v) override { log.add(kVarHash, W(h, v)); }
  void GraphVar(uint32_t h, float v) override { log.add(kVar, W(h, fb(v))); }
  void RequestRestart(uint32_t anim, uint32_t h) override {
    log.add(kRequest, W(anim, 0u, fb(-1.0f), 0u, 0u));
    if (a.reqInst) log.add(kRestart, W(2u, h, 1u));
  }
  Vec3 MoverVelocity() override {
    log.add(kVel, W(1u));
    return a.vel;
  }
  Vec3 MoverFwd() override { return a.fwd; }
  float Dt() override {
    log.add(kDt);
    return a.dt;
  }
  void AnimRate(float r) override { log.add(kRate, W(fb(r), 0u)); }
  float LayerLength() override {
    log.add(kLen);
    return a.len;
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

const uint32_t kClips[] = {0x3cea963b, 0x94ec17a6, 0x80086153, 0xd7391c3b, 0xd767df82, 0x428afc8e, 0x11111111};

uint32_t pick_clip(Rng& r, const MoveShared& s) {
  switch (r.next() % 10) {
    case 0: return 0;
    case 1: return s.curClip;
    case 2: return s.clipHash;
    default: return kClips[r.next() % 7];
  }
}

float time_f(Rng& r, float hi) {
  switch (r.next() % 20) {
    case 0: return -r.uni(0.0f, 1.0f);
    case 1: return r.nan();
    case 2: return 0.0f;
    default: return r.uni(0.0f, hi);
  }
}

void make_ans(Rng& r, Ans& a, int step, const MoveShared& s) {
  // [actor] is used without a check by the z bias (activation, OnExit) and the HMM mover by 0x13da720.
  a.actorX = step == 0 || step == 4 || !r.chance(5);
  a.A = r.xform(50.0f);
  if (r.chance(10)) a.A.r[1] = {0, r.chance(50) ? 1.0f : -1.0f, 0, 0};
  a.b8 = r.chance(60), a.b8bit = r.chance(50);
  a.vh = r.chance(50), a.vhVol = r.chance(30);
  a.hmm = r.chance(85);
  a.hmmMover = step == 4 || r.chance(85);
  a.lod = r.chance(70);
  a.wallOk = !r.chance(15);
  a.plat = r.chance(50);
  a.mover = step != 4 || r.chance(85);
  a.local = r.chance(70), a.tracker = r.chance(50);
  a.E = r.chance(20) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}} : r.xform(50.0f);
  for (bool& b : a.isa) b = r.chance(12);
  a.hpcA8 = r.chance(70), a.prevPerch = r.chance(30), a.cam = r.chance(80);
  a.ikGlobal = r.chance(80), a.ik318 = r.chance(70), a.ikm = r.chance(70), a.c310 = r.chance(70);
  a.cik = r.chance(70);
  a.cfgo = r.chance(30);
  for (float& c : a.cfg) c = r.chance(5) ? r.f(30) : r.uni(-50.0f, 50.0f);
  if (r.chance(50)) a.cfg[7] = r.uni(0.0f, 10.0f), a.cfg[8] = a.cfg[7] + r.uni(0.0f, 30.0f);
  if (r.chance(10)) a.cfg[8] = a.cfg[7];
  a.tag2d8 = r.chance(70), a.tag98 = r.chance(70);
  a.layer0 = r.chance(70), a.layer0f4 = r.chance(20);
  a.layer0Anim = kClips[r.next() % 7];
  a.layer0Var = uint32_t(r.next());
  a.altIdle = r.chance(50), a.hasAnim = r.chance(50), a.probe = r.chance(70), a.tune = r.chance(60);
  a.reqInst = r.chance(80);
  for (int i = 0; i < 5; i++) a.msgHas[i] = r.chance(80);
  a.msgVal[0] = uint32_t(int32_t(r.next() % 6) - 1);
  a.msgVal[1] = pick_clip(r, s);
  {
    float ph = r.chance(25) ? FloatFromBits(0x7149f2ca) : r.chance(5) ? r.nan() : r.uni(0.0f, 1.0f);
    a.msgVal[2] = fb(ph);
  }
  a.msgVal[3] = r.chance(40) ? s.anim2 : r.chance(30) ? s.curAnim2 : uint32_t(r.next() % 4);
  a.msgVal[4] = uint32_t(r.next() % 5);
  a.graphVarU = uint32_t(r.next());
  a.speedIndex = r.chance(50) ? s.speedMode : int32_t(r.next() % 6) - 1;
  float vs = r.chance(30) ? 2.5f : 6.0f;
  a.vel = r.chance(5) ? Vec3{0, 0, 0} : r.v(vs);
  if (r.chance(10)) {  // speeds at the rate thresholds
    float t = r.chance(50) ? 0.75f : 1.75f;
    if (r.chance(50)) t = std::nextafter(t, r.chance(50) ? 0.0f : 3.0f);
    a.vel = {t, 0, 0};
  }
  a.fwd = r.chance(20) ? s.fwd : r.v(1.0f);
  if (r.chance(15)) {  // nearly parallel to the last forward: the side sign comes from a tiny cross product
    a.fwd = s.fwd;
    float& c = r.chance(50) ? a.fwd.x : r.chance(50) ? a.fwd.y : a.fwd.z;
    for (int k = int(r.next() % 3) + 1; k > 0; k--) c = std::nextafter(c, r.chance(50) ? -2.0f : 2.0f);
  }
  if (r.chance(5)) a.vel.x = r.nan(), a.vel.y = r.nan();
  a.dt = r.chance(5) ? r.f(0.1f) : r.uni(0.005f, 0.05f);
  a.len = time_f(r, 3.0f);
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
using FnBatch = MSABI void (*)(void**, int, float);

const char* kSteps[] = {"activate", "enter", "message", "batch", "exit"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, leaves = 0, requests = 0, rates = 0, leans = 0;
  long stepCount[5] = {};
  MoveShared ps;
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0x600; k < 0x720; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (uint32_t& v : g_svals) v = uint32_t(r.next());
    *(uint32_t*)(g_hmm + 0xf38) = uint32_t(r.next());
    *(uint32_t*)(g_tag2d8 + 0x240) = uint32_t(r.next());
    *(uint32_t*)(g_tag98 + 0x6c) = uint32_t(r.next());
    *(uint16_t*)(g_xobj + 0x9c) = r.chance(50) ? 0 : uint16_t(r.next());
    g_xobj[0x5f] = 0;
    void* vt = (void*)RVA(0x5469078);
    std::memcpy(g_S, &vt, 8);
    set_ptr(g_S, 0x10, g_actor);
    set_ptr(g_S, 0xf0, g_cache);
    g_S[0x25] = 1;
    float scale = r.uni(0.5f, 2.0f);
    std::memcpy(g_S + 0x18, &scale, 4);
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    std::memcpy(&ps, g_S, sizeof ps);
    Fields fl = read_fields();
    for (size_t k = 0; k < sizeof g_data; k++) g_data[k] = uint8_t(r.next());
    uint32_t entity, d24;
    float f50 = r.chance(30) ? (r.chance(50) ? 0.0f : FloatFromBits(0x38d1b717)) : r.f(1.0f);
    std::memcpy(&entity, g_data + 0x24, 4);
    if (r.chance(30)) d24 = 3, std::memcpy(g_data + 0x24, &d24, 4);
    std::memcpy(&d24, g_data + 0x24, 4);
    std::memcpy(g_data + 0x50, &f50, 4);
    uint8_t flags = g_data[0x54];
    if (r.chance(50)) flags &= 0x10, g_data[0x54] = flags;
    if (r.chance(30)) g_data[0x30] = 0;
    entity = *(uint32_t*)(g_data + 0x24);
    bool next = r.chance(85);

    std::vector<int> plan = {0, 1};
    int frames = int(r.next() % 6);
    for (int f = 0; f < frames; f++) {
      if (r.chance(85)) plan.push_back(2);
      plan.push_back(3);
    }
    if (r.chance(80)) plan.push_back(4);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, ps);
      apply(a);
      PortWorld pw(a, fl);
      void* arr[2] = {g_S, g_S};
      SharedExit x{next, d24, g_data[0x30]};
      switch (st) {
        case 0:
          ((Fn1)RVA(0x13e8cd0))(g_S);
          MoveSharedActivate(ps, pw);
          break;
        case 1:
          ((Fn2)RVA(0x13e8d60))(g_S, g_data);
          MoveSharedOnEnter(ps, entity, flags, f50, pw);
          break;
        case 2:
          ((Fn2)RVA(0x13e8ff0))(g_S, g_msg);
          MoveSharedMessage(ps, pw);
          break;
        case 3:
          ((FnBatch)RVA(0x13e92b0))(arr, 1, 0.016f);
          MoveSharedBatch(ps, pw);
          break;
        default:
          ((Fn3)RVA(0x13e9110))(g_S, next ? g_data + 0x40 : nullptr, g_data);
          MoveSharedOnExit(ps, x, pw);
          break;
      }
      steps++;
      stepCount[st]++;
      for (const Call& c : g_olog.calls) {
        leaves += c.kind == kLiftFeet;
        requests += c.kind == kRequest;
        rates += c.kind == kRate;
        leans += c.kind == kVar && c.w[0] == 0xf8d44865u;
      }
      fl = pw.f;
      Fields of = read_fields();
      std::string why;
      if (g_olog.calls != pw.log.calls) why += " calls";
      if (std::memcmp(g_S + 0x100, (uint8_t*)&ps + 0x100, sizeof g_S - 0x100)) why += " state";
      if (!(of == fl)) why += " fields";
      if (!why.empty()) {
        bad++;
        std::fprintf(stderr, "case %ld step %s:%s\n", i, kSteps[st], why.c_str());
        diff_bytes("state", g_S, (uint8_t*)&ps, 0x100, sizeof g_S);
        diff_bytes("fields", (uint8_t*)&of, (uint8_t*)&fl, 0, sizeof of);
        if (why.find("calls") != std::string::npos) {
          dump_log("orig", g_olog);
          dump_log("port", pw.log);
        }
        break;
      }
    }
  }
  std::printf("wallcrawl_shared_oracle: %ld cases, %ld steps (activate %ld, enter %ld, message %ld, batch %ld, "
              "exit %ld), %ld crawl exits with velocity, %ld clip requests, %ld rate sets, %ld lean sets, "
              "%ld mismatches\n",
              n, steps, stepCount[0], stepCount[1], stepCount[2], stepCount[3], stepCount[4], leaves, requests,
              rates, leans, bad);
  return bad ? 1 : 0;
}
