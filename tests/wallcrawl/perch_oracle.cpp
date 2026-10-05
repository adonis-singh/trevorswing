// Oracle test of port/wallcrawl/perch.cpp against Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to
// Wine's ucrtbase.dll), with the math leaves real and every engine call patched to a recorder that answers from the
// case; the port's PerchWorld / PerchTransCalls / ClearanceWorld answer from the same case and log the same calls.
// 1. States: HeroStateWallCrawlPerch (OnEnter 0x13ef880 with setup 0x13f04c0 and feet 0x13f00a0, batch A 0x13efd50
//    -> 0x13f10c0, batch B 0x13efe30 -> 0x13dbab0, HeroPreUpdateEvent 0x13f0f30, done 0x13f0030, OnExit 0x13efbc0)
//    and HeroStateWallCrawlPerchLocal (OnEnter 0x13f19f0, CheckTransitions 0x13f2080, batch A 0x13f27d0 with the
//    aim 0x13f2de0 and the base motion 0x13dbf30, batch B 0x13f28c0 with the fade 0x13dc060, camera callback
//    0x13f2bd0, WebLineConnectedEvent 0x13f2d80, OnExit 0x13f2670 with the base OnExit 0x13dbd60): each case runs
//    both OnEnters, up to eight random steps and both OnExits on the same objects. Compared after every step: the
//    return value, the ordered call logs with their arguments, the shared state +0x100..+0x238, the driver
//    +0x140..+0x220, and the mover, camera manager, z-bias, input and camera-target memory.
// 2. Transitions: HTM +0x570 0x11257f0 (with 0x1137db0) and +0x590 0x1125d20 (with the request 0x13efea0 and its
//    fill 0x13db530), and WallCrawlPerchClearanceChecker UpdateFirst 0x13f1700 on random inputs: return values,
//    call logs, the request record and the checker. Needs the game files.
// Usage: wallcrawl_perch_oracle [cases] [seed]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallcrawl_perch.h"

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
    if (chance(5)) return v(1.0f);
    if (chance(20)) {
      Vec3 a{0, 0, 0};
      (&a.x)[next() % 3] = chance(50) ? 1.0f : -1.0f;
      return a;
    }
    for (;;) {
      Vec3 a{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
      if (l > 1e-2f && l <= 1.0f) return {a.x / l, a.y / l, a.z / l};
    }
  }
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
  Mat3 rot() {
    if (chance(3)) return {{v(2), v(2), v(2)}};
    Quat q = quat();
    float x = q.x, y = q.y, z = q.z, w = q.w;
    return {{{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)},
             {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)},
             {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}}};
  }
  Mat4 xform(float range) {
    const Mat3 r = rot();
    Mat4 m;
    for (int i = 0; i < 3; ++i) m.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, chance(3) ? f(1) : 0.0f};
    m.r[3] = {uni(-range, range), uni(-range, range), uni(-range, range), 1};
    return m;
  }
  float time(float hi) {
    switch (next() % 25) {
      case 0: return -uni(0.0f, 1.0f);
      case 1: return __builtin_bit_cast(float, 0x7fc00000u);
      case 2: return 0.0f;
      case 3: return F1e30();
      default: return uni(0.0f, hi);
    }
  }
  static float F1e30() { return __builtin_bit_cast(float, 0x7149f2cau); }
  RootMotion rm() {
    RootMotion m;
    m.valid = uint8_t(next());
    for (auto& b : m.pad1) b = uint8_t(next());
    m.q = quat();
    m.t = v(2.0f);
    return m;
  }
};

const Mat4 kI4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// ---- the case's answers -------------------------------------------------------------------------------------

struct Ans {
  // shared
  Mat4 E, I;
  uint32_t baseEntity, actorHandle;
  bool clockEnt;
  double clockVal, clockGlobal;
  bool hasXform;
  Mat4 xm;
  Vec3 center, scale;
  float radius;
  Mat3 entRot[4];
  int nEntRot;
  bool clip;
  int nEnds;
  float endVals[2];
  float range, clipLen;
  RootMotion clipRm;
  uint32_t clipId;
  bool macroObj, hmm, zbiasObj, moverExit, d0obj;
  bool addComp;  // WallCrawlPerchToWallCrawlCustomIKTargets added by 0x13db330
  // batch A
  RootMotion graphRoot;
  float animTimes[4];
  int nAnim;
  float slow;
  bool a0, a8, l0, l0flags;
  float gts;  // .data 0x9f97430
  // pre-update
  bool p2c, perchIk;
  Vec3 p2cVec;
  // TimeInPhase, TimeInState, TimeSinceMessage
  float tip, tis[4], tsm;
  int nTis;
  // driver OnEnter
  uint32_t copyOut, enterHandle;
  bool ent, lookObj, platformObj, inputObj, input60;
  bool wallEnt;
  Mat4 wallMat;
  Mat4 camMat;
  Vec3 dirWorld, camOff, dirEnt, ptEnt[2], ptWorld[2];
  // driver frames
  Mat4 view;
  Mat4 bones[7];
  int nBone;
  int16_t fade;
  bool compA, compB, hasInput;
  Vec3 facing;
  float polarMag, polarAng;
  float camBlend;
  // CheckTransitions
  uint8_t tm[24];  // answers of the k-th TM slot call
  int nTm;
  Vec3 actorPos;
  bool zip, b810, locked;
  bool lineEnt, lineXform, lineCurve;
  Vec3 curveA, curveB;
  uint64_t resolved;
  uint16_t ent8;
  uint32_t entC;
  bool stealthObj;
  int32_t stealthMode;
  Vec3 stickOut;
  // OnExit
  uint32_t next;
  uint8_t nextIsA;  // bit per class (kIsA classes below)
  int32_t data24;
  bool camObj, trkExit;
};
Ans g_a;

const uint32_t kIsAClasses[] = {0xb259ed0, 0xb259fe0, 0xb25a4e0, 0xb240fb0, 0xb233850, 0xb234b10, 0xb24e450, 0xb251ae0};
bool is_a(uint32_t ci) {
  for (int k = 0; k < 8; ++k)
    if (kIsAClasses[k] == ci) return g_a.nextIsA >> k & 1;
  std::fprintf(stderr, "IsA %x\n", ci);
  std::abort();
}

// ---- logs ---------------------------------------------------------------------------------------------------

#define KINDS(X)                                                                                                    \
  X(BaseEnter) X(ActorHandle) X(Clock) X(EntityRot) X(ClipSel) X(ClipEnds) X(ClipRange) X(ClipVar) X(ClipRm)       \
  X(ClipRel) X(MacroSet) X(MacroClear) X(Feet1) X(Feet2) X(Feet3) X(Hmm115) X(P2CSet) X(Subscribe) X(ActorPos)     \
  X(IkOff) X(P2COff) X(IkOn) X(IsA) X(HmmSpeed1) X(HmmSpeed2) X(HmmSpeed3) X(BaseExit) X(P2CGet) X(IkWeight)       \
  X(AnimTime) X(TimeInPhase) X(GraphVar) X(GraphReq) X(Slow) X(GraphRate) X(MoverUp) X(MoverPose) X(HmmFacing)     \
  X(Layer0) X(Refresh)                                                                                              \
  X(DrvEnter) X(EnterHandle) X(WallEnt) X(HandleCopy) X(LookAt) X(CamMatrix) X(DirWorld) X(CamTarget) X(CamOffset) \
  X(CamPerch) X(DirEntity) X(PtEntity) X(PtWorld) X(CamLook) X(Platform) X(InputOn) X(Input50) X(InputOff)         \
  X(Input58) X(CamRelease) X(CamReset) X(CamBlendOut) X(LookReset) X(PlatformReset) X(StateExit) X(CamExit)         \
  X(LookMode) X(TrkRelease) X(View) X(Bone) X(SetFade) X(Facing) X(StickPolar) X(SetFacing) X(Msg) X(Send)         \
  X(SendB) X(Tsm) X(Tis) X(TmStamp) X(Tm) X(TmZip) X(Tm810) X(TmLocked) X(LineEnt) X(CurvePt) X(Resolve)           \
  X(LedgeRef) X(Stick) X(Cam1230)                                                                                  \
  X(TrkReady) X(Combat) X(TrEntity) X(CurveClosest) X(CurveTan) X(Portal) X(PortalClear) X(Blocked) X(TrFind)       \
  X(InAction) X(Pressed) X(Held) X(Contact) X(CustomIk) X(Request) X(FillEnt) X(FillResolve) X(CkFind)             \
  X(GetResult) X(CkPos) X(Issue) X(MsgBase) X(MsgRead)
#define ENUM(n) k##n,
#define NAME(n) #n,
enum { KINDS(ENUM) kTrans0 };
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
Log g_olog, g_plog;
uint32_t b8(uint64_t v) { return uint32_t(v & 0xff); }
uint32_t b32(uint64_t v) { return uint32_t(v); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

// Per-sequence answer counters, shared by both sides (each side runs a step from the same start).
struct Counters {
  int entRot, anim, tis, bone, tm, ptEnt, ptWorld;
};
Counters g_oc, g_pc;

// ---- original-side objects ----------------------------------------------------------------------------------

alignas(16) uint8_t g_S[0x238];
alignas(16) uint8_t g_D[0x220];
alignas(16) uint8_t g_data[0x60];
alignas(16) uint8_t g_actor[0x100];
struct XformBlock {
  Mat4 m;
  Vec3 center;
  float radius;
  uint8_t pad50[0x20];
  Vec3 scale;
  uint8_t pad7c[0x84];
};
static_assert(offsetof(XformBlock, radius) == 0x4c && offsetof(XformBlock, scale) == 0x70);
alignas(16) XformBlock g_xform;
int16_t& xform_fade() { return *(int16_t*)((uint8_t*)&g_xform + 0x9c); }
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_graph[0x700];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_hmm[0x10];
alignas(16) uint8_t g_d0[0x800];
alignas(16) uint8_t g_zbias[0x260];
alignas(16) uint8_t g_lookobj[0x200];   // [cache+0x2c8]
alignas(16) uint8_t g_platform[0x10];   // [cache+0x2f8]
alignas(16) uint8_t g_inputobj[0x10];   // [cache+0x230]
alignas(16) uint8_t g_stealth[0x80];    // [cache+0x120]
alignas(16) uint8_t g_compA[0x80], g_compB[0x80], g_input[0x80];
alignas(16) uint8_t g_trkcomp[0x100];   // WallCrawlTracker
alignas(16) uint8_t g_p2c[0x40], g_perchik[0x40];
alignas(16) uint8_t g_lineent[0x20];    // registry entry of the line handle
alignas(16) uint8_t g_curve[0x100];     // its transform (+0x5f = 4)
alignas(16) uint8_t g_wallent[0x40];
alignas(16) Mat4 g_bonebuf;
alignas(16) uint8_t g_tm[0x800];
alignas(16) uint8_t g_desc[0x40];
struct FakeObj {
  void* vt;
  uint8_t body[0x1300];
};
alignas(16) FakeObj g_cm, g_macro, g_inp60;
void* g_cmvt[0x40];
void* g_macrovt[0x20];
void* g_inp60vt[0x20];
void* g_svt[0x40];
void* g_drvvt[0x40];
void* g_tmvt[0x100];
void* const kEnt = (void*)0x5150;   // the request entity
uint32_t g_fieldHash[16];
int g_nField;

void set_ptr(uint8_t* o, size_t off, const void* p) { std::memcpy(o + off, &p, 8); }

// shared
MSABI void o_baseEnter(void* s, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseEnter);
  std::memcpy(g_S + 0x100, &g_a.baseEntity, 4);
  std::memcpy(g_S + 0x104, &g_a.E, 0x40);
  std::memcpy(g_S + 0x144, &g_a.I, 0x40);
}
MSABI uint32_t* o_actorhandle(void* s, uint32_t* out) {
  if (s != g_S) std::abort();
  g_olog.add(kActorHandle);
  *out = g_a.actorHandle;
  return out;
}
MSABI void* o_clockent(const uint32_t* h) {
  g_olog.add(kClock, W(*h));
  return g_a.clockEnt ? kEnt : nullptr;
}
MSABI double o_clock(void* e) {
  if (e != kEnt) std::abort();
  return g_a.clockVal;
}
MSABI void* o_setupent(const uint32_t* h) {
  if (h != (const uint32_t*)(g_S + 0x100)) std::abort();
  return kEnt;
}
MSABI Mat3* o_entrot(Mat3* out, const Mat3* m, void* e) {
  if (e != kEnt) std::abort();
  g_olog.add(kEntityRot, W(*m));
  *out = g_a.entRot[g_oc.entRot++ % 4];
  return out;
}
MSABI uint32_t* o_clipsel(void* g, uint32_t* out, uint32_t anim, uint64_t r9) {
  if (g != g_graph) std::abort();
  g_olog.add(kClipSel, W(anim, b8(r9)));
  *out = g_a.clipId;
  return out;
}
alignas(16) uint8_t g_clip[0x440];
MSABI void* o_cliplookup(void* reg, uint32_t h) {
  if (reg != (void*)RVA(0xba9da60) || h != g_a.clipId) std::abort();
  return g_a.clip ? g_clip : nullptr;
}
MSABI void o_clipends(void* actor, void* clip, uint32_t hash, float* out, uint32_t n, uint64_t z) {
  if (actor != g_actor || clip != g_clip || out != (float*)(g_S + 0x21c)) std::abort();
  g_olog.add(kClipEnds, W(hash, n, b32(z)));
  for (int i = 0; i < g_a.nEnds; ++i) out[i] = g_a.endVals[i];
}
MSABI float o_cliprange(void* actor, void* clip, uint32_t hash) {
  if (actor != g_actor || clip != g_clip) std::abort();
  g_olog.add(kClipRange, W(hash));
  return g_a.range;
}
MSABI void o_clipvar(void* clip, float v, uint32_t hash) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipVar, W(fb(v), hash));
}
MSABI RootMotion* o_cliprm(void* clip, RootMotion* out, uint64_t z) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipRm, W(b8(z)));
  *out = g_a.clipRm;
  return out;
}
MSABI void o_cliprel(void* g, uint32_t id) {
  if (g != g_graph) std::abort();
  g_olog.add(kClipRel, W(id));
}
MSABI void o_macroset(void* o, uint32_t f) {
  if (o != &g_macro || f != 0x10000) std::abort();
  g_olog.add(kMacroSet);
}
MSABI void o_macroclear(void* o, uint32_t f) {
  if (o != &g_macro || f != 0x10000) std::abort();
  g_olog.add(kMacroClear);
}
MSABI void o_feet1(void* h, const Vec3* v, uint64_t a, float b, uint64_t c, uint64_t d) {
  if (h != g_hmm) std::abort();
  g_olog.add(kFeet1, W(*v, b8(a), fb(b), b8(c), b8(d)));
}
MSABI void o_feet2(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hmm) std::abort();
  g_olog.add(kFeet2, W(*v, b8(a), fb(b), b8(c)));
}
MSABI void o_feet3(void* h, const Vec3* v, uint64_t a, float b, uint64_t c) {
  if (h != g_hmm) std::abort();
  g_olog.add(kFeet3, W(*v, b8(a), fb(b), b8(c)));
}
MSABI void o_hmm115(void* o, uint64_t a) { g_olog.add(kHmm115, W(b32(o == g_d0), b8(a))); }
MSABI void o_p2cset(void* s, const Vec3* v) {
  if (s != g_S) std::abort();
  g_olog.add(kP2CSet, W(*v));
}
MSABI void o_subscribe(void* o, const uint8_t* info) {
  uint64_t fn, key;
  std::memcpy(&fn, info, 8);
  std::memcpy(&key, info + 0x18, 8);
  g_olog.add(kSubscribe, W(b32(o == g_S), b32(fn - g_exe.base), b32(key == *(uint64_t*)RVA(0xba79d00)),
                           b32(key == *(uint64_t*)RVA(0xba66928)), b32(key == *(uint64_t*)RVA(0xba5b4d0)),
                           *(const uint32_t*)(info + 0x28)));
}
MSABI const Vec3* o_actorpos(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kActorPos);
  return &g_a.actorPos;
}
MSABI void o_ikoff(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kIkOff);
}
MSABI void o_p2coff(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kP2COff);
}
MSABI void o_ikon(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kIkOn);
}
MSABI bool o_isa(void* st, void* cls) {
  const uint32_t c = uint32_t((uint64_t)cls - g_exe.base);
  if ((uint64_t)st - g_exe.base != g_a.next) std::abort();
  g_olog.add(kIsA, W(c));
  return is_a(c);
}
MSABI void o_hmmspeed1(void* h, float v) {
  if (h != g_hmm) std::abort();
  g_olog.add(kHmmSpeed1, W(fb(v)));
}
MSABI void o_hmmspeed2(void* h, float v) {
  if (h != g_hmm) std::abort();
  g_olog.add(kHmmSpeed2, W(fb(v)));
}
MSABI void o_hmmspeed3(void* h, float v) {
  if (h != g_hmm) std::abort();
  g_olog.add(kHmmSpeed3, W(fb(v)));
}
MSABI void o_baseExit(void* s, void* next, void* d) {
  if (s != g_S || d != g_data) std::abort();
  g_olog.add(kBaseExit, W(b32(next ? (uint64_t)next - g_exe.base : 0)));
}
MSABI void* o_findcomp(uint8_t* list, void* ci) {
  const bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  const uint32_t c = uint32_t((uint64_t)ci - g_exe.base);
  if (c == 0xb21dc00) return g_a.p2c ? g_p2c : nullptr;
  if (c == 0xb21db00) return g_a.perchIk ? g_perchik : nullptr;
  if (c == 0xb25b030) return g_S;
  if (c == 0xb1f4bb0) return g_a.trkExit ? g_trkcomp : nullptr;
  if (c == 0xb220880) return g_lookobj;
  if (c == 0xb21fd70) return &g_cm;
  if (c == 0xc22ae20) return g_a.compA ? g_compA : nullptr;
  if (c == 0xb1e7120) return g_a.compB ? g_compB : nullptr;
  std::fprintf(stderr, "component %x\n", c);
  std::abort();
}
MSABI Vec3* o_p2cget(void* c, Vec3* out) {
  if (c != g_p2c) std::abort();
  g_olog.add(kP2CGet);
  *out = g_a.p2cVec;
  return out;
}
MSABI void o_ikweight(void* c, float v) {
  if (c != g_perchik) std::abort();
  g_olog.add(kIkWeight, W(fb(v)));
}
MSABI float o_animtime(void* g, uint64_t z) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimTime, W(b32(z)));
  return g_a.animTimes[g_oc.anim++ % 4];
}
MSABI float o_tip(void* s, uint64_t z) {
  if (s != g_S) std::abort();
  g_olog.add(kTimeInPhase, W(b32(z)));
  return g_a.tip;
}
MSABI void o_graphvar(void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphVar, W(hash, fb(v)));
}
MSABI uint32_t* o_graphreq(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float blend, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphReq, W(anim, b8(r9), fb(blend), b32(s28)));
  *out = 0;
  return out;
}
MSABI float o_slowf(void* o, uint32_t cat) {
  if (o != (void*)RVA(0x9f97420) || cat != 0xc) std::abort();
  g_olog.add(kSlow);
  return g_a.slow;
}
MSABI void o_graphrate(void* g, float r, uint64_t z) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphRate, W(fb(r), b8(z)));
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_moverpose(void* m, const Vec3* p, const Mat3* b) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverPose, W(*p, *b));
}
MSABI void o_hmmfacing(void* h, const Vec3* f, uint64_t a) {
  if (h != g_hmm) std::abort();
  g_olog.add(kHmmFacing, W(*f, b8(a)));
}
MSABI uint32_t* o_l0handle(uint8_t* list, uint32_t* out, uint64_t z) {
  if (list != g_graph + 0x70 || z != 0) std::abort();
  g_olog.add(kLayer0);
  *out = 0x77;
  return out;
}
alignas(16) uint8_t g_l0ent[0x10];
MSABI void* o_l0lookup(void* reg, uint32_t h) {
  if (reg != (void*)RVA(0xba9da60) || h != 0x77) std::abort();
  if (!g_a.l0) return nullptr;
  *(uint32_t*)(g_l0ent + 4) = g_a.l0flags ? 0x100000u : 0x8u;
  return g_l0ent;
}
MSABI void o_refresh(void* s) {
  if (s != g_S) std::abort();
  g_olog.add(kRefresh);
  std::memcpy(g_S + 0x104, &g_a.E, 0x40);
  std::memcpy(g_S + 0x144, &g_a.I, 0x40);
}
// The shared message 0x13da300 -> 0x13da520: field k present / read / value from the case.
struct MsgAns {
  bool present[2], read[2];
  float value[2];
};
MsgAns g_m;
uint8_t g_rfidx[2] = {0, 1};
MSABI void o_msgbase(void* s, void* msg) {
  if (s != g_S) std::abort();
  g_olog.add(kMsgBase);
}
MSABI const uint8_t* o_rfield(void*, uint32_t hash) {
  const int k = hash == 0x3ecc7218;
  if (!k && hash != 0x3cb31d7d) std::abort();
  return g_m.present[k] ? &g_rfidx[k] : nullptr;
}
MSABI bool o_rread(void*, uint32_t idx, float* dst, uint32_t size) {
  if (idx > 1 || size != 4) std::abort();
  g_olog.add(kMsgRead, W(idx));
  if (!g_m.read[idx]) return false;
  *dst = g_m.value[idx];
  return true;
}
MSABI void o_camcommit(void* cm, uint64_t z) {
  if (cm != &g_cm || z != 0) std::abort();
  g_olog.add(kCam1230);
}

// driver: base OnEnter / OnExit / motion / fade (the calls of move_oracle)
MSABI void o_drventer(void* d, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvEnter);
}
MSABI uint32_t* o_enterhandle(void* p, uint32_t* out) {
  if (p != g_data + 0x24) std::abort();
  g_olog.add(kEnterHandle);
  *out = g_a.enterHandle;
  return out;
}
MSABI void* o_wallent(void*) {
  g_olog.add(kWallEnt);
  return g_a.wallEnt ? g_wallent : nullptr;
}
MSABI Mat4* o_wallmat(void* ent, Mat4* out) {
  if (ent != g_wallent) std::abort();
  *out = g_a.wallMat;
  return out;
}
MSABI uint32_t* o_handlecopy(const uint32_t* in, uint32_t* out) {
  g_olog.add(kHandleCopy, W(*in));
  *out = g_a.copyOut;
  return out;
}
MSABI void* o_drvent(const uint32_t* h) {
  if (h != (const uint32_t*)(g_D + 0x1e8)) std::abort();
  return g_a.ent ? kEnt : nullptr;
}
MSABI void o_lookat(void* o, const Vec3* p, const Vec3* d, uint32_t h) {
  if (o != g_lookobj) std::abort();
  g_olog.add(kLookAt, W(*p, *d, h));
}
MSABI Mat4* o_cammatrix(void* cm, Mat4* out, uint64_t z) {
  if (cm != &g_cm) std::abort();
  g_olog.add(kCamMatrix, W(b8(z)));
  *out = g_a.camMat;
  return out;
}
MSABI Vec3* o_dirworld(Vec3* out, const Vec3* v, const uint32_t* h) {
  g_olog.add(kDirWorld, W(*v, *h));
  *out = g_a.dirWorld;
  return out;
}
MSABI void o_camtarget(void* cm, uint64_t a, const Vec3* p, uint64_t mode) {
  if (cm != &g_cm) std::abort();
  g_olog.add(kCamTarget, W(b32(a), *p, b8(mode)));
}
MSABI Vec3* o_camoffset(uint8_t* c, Vec3* out) {
  if (c != g_cm.body - 8 + 0x3a8) std::abort();
  g_olog.add(kCamOffset);
  *out = g_a.camOff;
  return out;
}
MSABI void o_camperch(void* cm, const Vec3* p, const Vec3* d, uint32_t h, uint64_t z) {
  if (cm != &g_cm) std::abort();
  g_olog.add(kCamPerch, W(*p, *d, h, b8(z)));
}
MSABI Vec3* o_direntity(Vec3* out, const Vec3* v, void* e) {
  g_olog.add(kDirEntity, W(*v, b32(e == kEnt)));
  *out = g_a.dirEnt;
  return out;
}
MSABI Vec3* o_ptentity(Vec3* out, const Vec3* p, void* e) {
  g_olog.add(kPtEntity, W(*p, b32(e == kEnt)));
  *out = g_a.ptEnt[g_oc.ptEnt++ % 2];
  return out;
}
MSABI Vec3* o_ptworld(Vec3* out, const Vec3* p, const uint32_t* h) {
  g_olog.add(kPtWorld, W(*p, *h));
  *out = g_a.ptWorld[g_oc.ptWorld++ % 2];
  return out;
}
MSABI void o_camlook(uint8_t* c, const Vec3* p) {
  if (c != g_cm.body - 8 + 0x3a8) std::abort();
  g_olog.add(kCamLook, W(*p));
}
MSABI void o_platform(void* o, const Mat3* b) {
  if (o != g_platform) std::abort();
  g_olog.add(kPlatform, W(*b));
}
MSABI void o_inputon(void* o, uint32_t a) {
  if (o != g_inputobj) std::abort();
  g_olog.add(kInputOn, W(a));
}
MSABI void o_input50(void* o, uint32_t a, uint32_t b, float c) {
  if (o != &g_inp60) std::abort();
  g_olog.add(kInput50, W(a, b, fb(c)));
}
MSABI void o_inputoff(void* o, uint32_t a) {
  if (o != g_inputobj) std::abort();
  g_olog.add(kInputOff, W(a));
}
MSABI void o_input58(void* o, uint32_t a, uint32_t b) {
  if (o != &g_inp60) std::abort();
  g_olog.add(kInput58, W(a, b));
}
MSABI void o_camrelease(void* cm) {
  if (cm != &g_cm) std::abort();
  g_olog.add(kCamRelease);
}
MSABI void o_camreset(uint8_t* c) {
  if (c != g_cm.body - 8 + 0x3a8) std::abort();
  g_olog.add(kCamReset);
}
MSABI void o_camblendout(uint8_t* c, float a, float b, float d) {
  if (c != g_cm.body - 8 + 0x3a8) std::abort();
  g_olog.add(kCamBlendOut, W(fb(a), fb(b), fb(d)));
}
MSABI void o_lookreset(void* o) {
  if (o != g_lookobj) std::abort();
  g_olog.add(kLookReset);
}
MSABI void o_platformreset(void* o) {
  if (o != g_platform) std::abort();
  g_olog.add(kPlatformReset);
}
MSABI void o_stateexit(void* d, void* next, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kStateExit, W(b32(next ? (uint64_t)next - g_exe.base : 0)));
}
MSABI void o_camexit1(uint8_t* c) {
  if (c != g_cm.body - 8 + 0x3a8) std::abort();
  g_olog.add(kCamExit);
}
MSABI void o_camexit2(void* cm) {
  if (cm != &g_cm) std::abort();
}
MSABI void o_lookmode(void* o, uint8_t v) {
  if (o != g_lookobj) std::abort();
  g_olog.add(kLookMode, W(b8(v)));
}
MSABI void o_look2(void* o, const Vec3* v) {
  if (o != g_lookobj) std::abort();
  g_olog.add(kLookMode, W(*v));
}
MSABI void o_trkrelease(void* c, uint64_t z) {
  if (c != g_trkcomp) std::abort();
  g_olog.add(kTrkRelease, W(b8(z)));
}
MSABI Mat4* o_view(void* cm, Mat4* out) {
  if (cm != &g_cm) std::abort();
  g_olog.add(kView);
  *out = g_a.view;
  return out;
}
MSABI Mat4* o_bone(void* obj, Mat4*, uint32_t hash) {
  if (obj != &g_xform) std::abort();
  g_olog.add(kBone, W(hash));
  g_bonebuf = g_a.bones[g_oc.bone++ % 7];
  return &g_bonebuf;
}
MSABI void o_fadenotify(void* obj, int m) {
  if (obj != &g_xform || m != -1) std::abort();
  g_olog.add(kSetFade, W(uint32_t(uint16_t(xform_fade()))));
}
MSABI Vec3* o_facing(void* obj, Vec3*) {
  if (obj != (g_a.hmm ? (void*)g_hmm : nullptr)) std::abort();
  g_olog.add(kFacing);
  return &g_a.facing;
}
MSABI void o_stickpolar(void* in, uint32_t x, uint32_t y, float window, float* mag, float* ang) {
  if (in != g_input || x != 0x4453c00 || y != 0x73420c96 || window != 0.02f) std::abort();
  g_olog.add(kStickPolar);
  *mag = g_a.polarMag;
  *ang = g_a.polarAng;
}
MSABI void o_setfacing(void* obj, const Vec3* v, char c) {
  if (obj != (g_a.hmm ? (void*)g_hmm : nullptr)) std::abort();
  g_olog.add(kSetFacing, W(*v, b8(c)));
}
MSABI void o_msginit() {}
MSABI const uint8_t* o_field(void*, uint32_t hash) {
  g_fieldHash[g_nField] = hash;
  static uint8_t idx[16];
  idx[g_nField] = uint8_t(g_nField);
  return &idx[g_nField++];
}
MSABI void o_msgset(void*, uint32_t idx, const uint8_t* v, uint32_t size) {
  std::vector<uint32_t> w{g_fieldHash[idx], size};
  for (uint32_t i = 0; i < size; i += 4) w.push_back(*(const uint32_t*)(v + i));
  g_olog.add(kMsg, w);
}
MSABI void o_send(void* d, void*) {
  if (d != g_D) std::abort();
  g_olog.add(kSend);
}
MSABI void o_msgheader(void*, void*, float k) {
  if (k != 0.05f) std::abort();
}
MSABI void o_sendb(void* d) {
  if (d != g_D) std::abort();
  g_olog.add(kSendB);
}
MSABI float o_tsm(void* d) {
  if (d != g_D) std::abort();
  g_olog.add(kTsm);
  return g_a.tsm;
}
MSABI float o_tis(void* d) {
  if (d != g_D) std::abort();
  g_olog.add(kTis);
  return g_a.tis[g_oc.tis++ % 4];
}
// CheckTransitions
MSABI void o_tmstamp(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmStamp);
}
bool tm_answer(std::vector<uint32_t> w) {
  g_olog.add(kTm, std::move(w));
  return g_a.tm[g_oc.tm++ % 24];
}
MSABI bool t4d0(void* tm, const Vec3* p, void* buf) { return tm_answer(W(0x4d0u, *p)); }
MSABI bool t260(void* tm, uint64_t a, uint64_t b) { return tm_answer(W(0x260u, b32(a), b32(b))); }
MSABI bool t450(void* tm, uint64_t a, uint64_t b, uint64_t c) { return tm_answer(W(0x450u, b8(a), b8(b), b8(c))); }
MSABI bool t3e0(void* tm, uint64_t a, uint64_t b, uint64_t c) { return tm_answer(W(0x3e0u, b32(a), b8(b), b8(c))); }
MSABI bool t5b0(void* tm, const Vec3* p, void* buf, uint64_t c) { return tm_answer(W(0x5b0u, *p, b8(c))); }
MSABI bool t4c8(void* tm, uint64_t a) { return tm_answer(W(0x4c8u, b8(a))); }
MSABI bool t728(void* tm) { return tm_answer(W(0x728u)); }
MSABI bool t290(void* tm, const Vec3* p, void* buf) { return tm_answer(W(0x290u, *p)); }
MSABI bool t6c0(void* tm, const uint8_t* ref, const Vec3* fwd, uint64_t a, uint64_t low) {
  return tm_answer(W(0x6c0u, *(const uint32_t*)ref, *(const uint32_t*)(ref + 4), *fwd, b8(a), b8(low)));
}
MSABI bool t2d8(void* tm, const Vec3* fwd, float blend) { return tm_answer(W(0x2d8u, *fwd, fb(blend))); }
MSABI bool t2e0(void* tm, const Vec3* fwd, float blend) { return tm_answer(W(0x2e0u, *fwd, fb(blend))); }
MSABI bool t500(void* tm, const Vec3* p, const Vec3* n, uint32_t e, const Vec3* up, uint32_t u5c, float f58,
                uint64_t a, uint64_t b) {
  return tm_answer(W(0x500u, *p, *n, e, *up, u5c, fb(f58), b8(a), b8(b)));
}
MSABI bool o_tmzip(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmZip);
  return g_a.zip;
}
MSABI bool o_tm810(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm810);
  return g_a.b810;
}
MSABI bool o_tmlocked(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmLocked);
  return g_a.locked;
}
MSABI void* o_lineent(const uint32_t* h) {
  if (h != (const uint32_t*)(g_D + 0x1ec)) std::abort();
  g_olog.add(kLineEnt, W(*h));
  if (!g_a.lineEnt) return nullptr;
  void* x = g_a.lineXform ? g_curve : nullptr;
  std::memcpy(g_lineent, &x, 8);
  *(uint16_t*)(g_lineent + 8) = g_a.ent8;
  *(uint32_t*)(g_lineent + 0xc) = g_a.entC;
  g_curve[0x5f] = g_a.lineCurve ? 4 : 3;
  return g_lineent;
}
MSABI Vec3* o_curvept(void* c, Vec3* out, float t) {
  if (c != g_curve) std::abort();
  g_olog.add(kCurvePt, W(fb(t)));
  *out = t == 0.0f ? g_a.curveA : g_a.curveB;
  return out;
}
alignas(16) uint64_t g_resolvedBuf;
MSABI uint64_t* o_resolve(uint64_t* out, const uint32_t* id) {
  g_olog.add(kResolve, W(*id));
  g_resolvedBuf = g_a.resolved;
  return &g_resolvedBuf;
}
MSABI void* o_ledgeref(uint8_t* ref, uint64_t res, float t, uint64_t r9, uint64_t s20) {
  g_olog.add(kLedgeRef, W(b32(res), b32(res >> 32), fb(t), b32(r9), b32(s20)));
  std::memcpy(ref, &res, 8);
  return ref;
}
MSABI Vec3* o_stick(Vec3* out, void* actor, float* mag, float* ang, uint8_t a5, float a6, float a7, const Vec3* up,
                    uint32_t hx, uint32_t hy, uint8_t a11, uint8_t a12, uint32_t a13) {
  if (actor != g_actor) std::abort();
  g_olog.add(kStick, W(b32(mag != nullptr), b32(ang != nullptr), b8(a5), fb(a6), fb(a7), *up, hx, hy, b8(a11),
                       b8(a12), a13));
  *out = g_a.stickOut;
  return out;
}

}  // namespace

namespace {

// ---- the port's world: the same answers and the same call log ----------------------------------------------

struct PortMem {
  uint8_t mover[sizeof g_mover];
  uint8_t d0[sizeof g_d0];
  uint8_t zbias[sizeof g_zbias];
  uint8_t cm[sizeof(FakeObj)];
  int16_t fade;
};
PortMem g_pm;

struct PW final : PerchWorld {
  PerchShared* s = nullptr;
  PerchLocal* d = nullptr;
  Log& L = g_plog;
  Counters& c = g_pc;

  // shared
  void SharedBaseOnEnter() override {
    L.add(kBaseEnter);
    s->base.entity = g_a.baseEntity;
    s->base.ent = g_a.E;
    s->base.inv = g_a.I;
  }
  void SharedBaseOnExit() override { L.add(kBaseExit, W(g_a.next)); }
  void MessageBase() override { L.add(kMsgBase); }
  bool MessageRead(uint32_t hash, void* dst, uint32_t size) override {
    const int k = hash == 0x3ecc7218;
    if (!g_m.present[k]) return false;
    L.add(kMsgRead, W(uint32_t(k)));
    if (!g_m.read[k]) return false;
    std::memcpy(dst, &g_m.value[k], size);
    return true;
  }
  void SharedRefresh() override {
    L.add(kRefresh);
    s->base.ent = g_a.E;
    s->base.inv = g_a.I;
  }
  uint32_t ActorHandle() override { return L.add(kActorHandle), g_a.actorHandle; }
  float PhaseClock() override {
    L.add(kClock, W(s->phase.handle));
    return g_a.clockEnt ? float(g_a.clockVal) : float(g_a.clockGlobal);
  }
  PerchActor Actor() override {
    PerchActor a{};
    a.has = g_a.hasXform;
    a.m = g_a.xm;
    a.center = g_a.center;
    a.radius = g_a.radius;
    a.scale = g_a.scale;
    return a;
  }
  Mat3 EntityRot(const Mat3& m) override { return L.add(kEntityRot, W(m)), g_a.entRot[c.entRot++ % 4]; }
  bool SelectClip(uint32_t anim) override { return L.add(kClipSel, W(anim, 0u)), g_a.clip; }
  void ClipEnds(float* ends) override {
    L.add(kClipEnds, W(0x3bff28c9u, 2u, 0u));
    for (int i = 0; i < g_a.nEnds; ++i) ends[i] = g_a.endVals[i];
  }
  float ClipRange() override { return L.add(kClipRange, W(0x54638a5fu)), g_a.range; }
  float ClipLength() override { return g_a.clipLen; }
  void ClipVar(float v) override { L.add(kClipVar, W(fb(v), 0xddb2b88cu)); }
  RootMotion ClipRootMotion() override { return L.add(kClipRm, W(0u)), g_a.clipRm; }
  void ClipRelease() override { L.add(kClipRel, W(*(uint32_t*)(g_clip + 0x42c))); }
  void MacroSet() override { L.add(kMacroSet); }
  void MacroClear() override {
    if (g_a.macroObj) L.add(kMacroClear);
  }
  bool HasHmm() override { return g_a.hmm; }
  void HmmFeet(const Vec3& v) override {
    L.add(kFeet1, W(v, 1u, fb(0.0f), 1u, 0u));
    L.add(kFeet2, W(v, 1u, fb(0.0f), 1u));
    L.add(kFeet3, W(v, 1u, fb(0.0f), 1u));
  }
  void HmmSpeed(float v) override {
    L.add(kHmmSpeed1, W(fb(v)));
    L.add(kHmmSpeed2, W(fb(v)));
    L.add(kHmmSpeed3, W(fb(v)));
  }
  void ZBias3() override {
    if (g_a.zbiasObj) *(uint32_t*)(g_pm.zbias + 0x240) = 3;
  }
  void MoverEnter() override {
    *(uint32_t*)(g_pm.mover + 0x77c) |= 0xa0;
    *(uint32_t*)(g_pm.mover + 0x154) |= 1;
    *(uint32_t*)(g_pm.mover + 0x628) = 4;
  }
  void MoverExit() override {
    if (!g_a.moverExit) return;
    *(uint32_t*)(g_pm.mover + 0x77c) &= ~0xa0u;
    *(uint32_t*)(g_pm.mover + 0x154) &= ~1u;
    *(uint32_t*)(g_pm.mover + 0x628) = 2;
  }
  void Hmm115ca30() override { L.add(kHmm115, W(b32(g_a.d0obj), 1u)); }
  void PerchToCrawlIk(const Vec3& v) override { L.add(kP2CSet, W(v)); }
  void SubscribePreUpdate() override { L.add(kSubscribe, W(1u, 0x13f0f30u, 1u, 0u, 0u, 0x10101u)); }
  bool PerchToCrawlIkTarget(Vec3* v) override {
    if (!g_a.p2c) return false;
    L.add(kP2CGet);
    *v = g_a.p2cVec;
    return true;
  }
  void PerchToCrawlIkOff() override { L.add(kP2COff); }
  void PerchIkOn() override { L.add(kIkOn); }
  void PerchIkOff() override { L.add(kIkOff); }
  bool PerchIkPresent() override { return g_a.perchIk; }
  void PerchIkWeight(float v) override { L.add(kIkWeight, W(fb(v))); }
  float AnimTime() override { return L.add(kAnimTime, W(0u)), g_a.animTimes[c.anim++ % 4]; }
  float TimeInPhase() override { return L.add(kTimeInPhase, W(0u)), g_a.tip; }
  void GraphVar(uint32_t hash, float v) override { L.add(kGraphVar, W(hash, fb(v))); }
  void GraphRequest(uint32_t anim, float blend) override { L.add(kGraphReq, W(anim, 0u, fb(blend), 0u)); }
  RootMotion GraphRoot() override { return *(RootMotion*)(g_graph + 0x5b0); }
  float SlowMotion() override { return L.add(kSlow), g_a.slow; }
  void GraphRate(float r) override { L.add(kGraphRate, W(fb(r), 0u)); }
  bool GraphA0Bit() override { return g_graph[0xa0] & 1; }
  bool GraphA8Bit() override { return g_graph[0xa8] & 1; }
  bool Layer0Plain() override { return L.add(kLayer0), g_a.l0 && !g_a.l0flags; }
  float GameTimeScale() override { return g_a.gts; }
  Vec3 MoverF104() override { return *(Vec3*)(g_pm.mover + 0x104); }
  void SetMoverF104(const Vec3& v) override { *(Vec3*)(g_pm.mover + 0x104) = v; }
  void MoverUpTo(const Vec3& up) override { L.add(kMoverUp, W(up)); }
  void MoverPose(const Vec3& p, const Mat3& b) override { L.add(kMoverPose, W(p, b)); }
  void HmmFacing(const Vec3& f) override { L.add(kHmmFacing, W(f, 1u)); }

  // driver
  uint32_t HandleCopy(uint32_t h) override { return L.add(kHandleCopy, W(h)), g_a.copyOut; }
  void Input744() override {
    if (g_a.d0obj) *(uint32_t*)(g_pm.d0 + 0x744) &= 0xffffafeau;
  }
  void SubscribeLine() override { L.add(kSubscribe, W(0u, 0x13f2d80u, 0u, 1u, 0u, 0u)); }
  void LookAt(const Vec3& p, const Vec3& dd, uint32_t h) override {
    if (g_a.lookObj) L.add(kLookAt, W(p, dd, h));
  }
  Mat4 CamMatrix() override { return L.add(kCamMatrix, W(0u)), g_a.camMat; }
  Vec3 DirToWorld(const Vec3& v, uint32_t h) override { return L.add(kDirWorld, W(v, h)), g_a.dirWorld; }
  void CamMode(uint32_t m80, uint32_t m84) override {
    *(uint32_t*)(g_pm.cm + 0x80) = m80;
    *(uint32_t*)(g_pm.cm + 0x84) = m84;
  }
  void CamTarget(const Vec3& p, uint8_t mode) override { L.add(kCamTarget, W(0u, p, uint32_t(mode))); }
  Vec3 CamOffset() override { return L.add(kCamOffset), g_a.camOff; }
  void CamPerch(const Vec3& p, const Vec3& dd, uint32_t h) override { L.add(kCamPerch, W(p, dd, h, 0u)); }
  Vec3 DirToEntity(const Vec3& v, uint32_t h) override {
    if (h != d->entity) std::abort();
    return L.add(kDirEntity, W(v, b32(g_a.ent))), g_a.dirEnt;
  }
  Vec3 PointToEntity(const Vec3& p, uint32_t h) override {
    if (h != d->entity) std::abort();
    return L.add(kPtEntity, W(p, b32(g_a.ent))), g_a.ptEnt[c.ptEnt++ % 2];
  }
  Vec3 PointToWorld(const Vec3& p, uint32_t h) override {
    return L.add(kPtWorld, W(p, h)), g_a.ptWorld[c.ptWorld++ % 2];
  }
  void CamLook(const Vec3& p) override { L.add(kCamLook, W(p)); }
  void PlatformBasis(const Mat3& b) override {
    if (g_a.platformObj) L.add(kPlatform, W(b));
  }
  void InputModeOn() override {
    if (g_a.inputObj) L.add(kInputOn, W(4u));
    L.add(kInput50, W(0x26u, 2u, fb(0.0f)));
  }
  void InputModeOff() override {
    if (g_a.inputObj) L.add(kInputOff, W(4u));
    if (g_a.input60) L.add(kInput58, W(0x26u, 2u));
  }
  void SubscribeCamera() override { L.add(kSubscribe, W(0u, 0x13f2bd0u, 0u, 0u, 1u, 0x10101u)); }
  bool HasCam() override { return g_a.camObj; }
  void CamRelease() override { L.add(kCamRelease); }
  void CamReset() override { L.add(kCamReset); }
  void CamBlendOut() override { L.add(kCamBlendOut, W(fb(-0.8f), fb(-16.0f), fb(2.0f))); }
  void LookReset() override {
    if (g_a.lookObj) L.add(kLookReset);
  }
  void PlatformReset() override {
    if (g_a.platformObj) L.add(kPlatformReset);
  }
  void SendMessage() override { L.add(kSend); }
  float CamBlend() override { return *(float*)(g_cm.body - 8 + 0x1230); }
  void CamCommit() override { L.add(kCam1230); }
  void TmStamp() override { L.add(kTmStamp); }
  Vec3 ActorPos() override { return L.add(kActorPos), g_a.actorPos; }
  bool tm(std::vector<uint32_t> w) {
    L.add(kTm, std::move(w));
    return g_a.tm[c.tm++ % 24];
  }
  bool Tm4d0(const Vec3& p) override { return tm(W(0x4d0u, p)); }
  bool TmZip() override { return L.add(kTmZip), g_a.zip; }
  bool Tm260() override { return tm(W(0x260u, 0u, 2u)); }
  bool Tm450() override { return tm(W(0x450u, 1u, 0u, 0u)); }
  bool Tm1138810() override { return L.add(kTm810), g_a.b810; }
  bool TmWebZip() override { return tm(W(0x3e0u, 0x1008u, 0u, 0u)); }
  bool Tm5b0(const Vec3& p) override { return tm(W(0x5b0u, p, 0u)); }
  bool Tm4c8() override { return tm(W(0x4c8u, 0u)); }
  bool Tm728() override { return tm(W(0x728u)); }
  bool Tm290(const Vec3& p) override { return tm(W(0x290u, p)); }
  bool LineCurve(uint32_t line, Vec3* a, Vec3* b, uint64_t* res) override {
    L.add(kLineEnt, W(line));
    if (!g_a.lineEnt || !g_a.lineXform || !g_a.lineCurve) return false;
    L.add(kCurvePt, W(fb(0.0f)));
    *a = g_a.curveA;
    L.add(kCurvePt, W(fb(1.0f)));
    *b = g_a.curveB;
    L.add(kResolve, W(uint32_t((g_a.ent8 & 0x7ff) << 20 | (g_a.entC & 0xfffff))));
    *res = g_a.resolved;
    return true;
  }
  bool Tm6c0(uint64_t res, float t, const Vec3& fwd, bool low) override {
    L.add(kLedgeRef, W(b32(res), b32(res >> 32), fb(t), 0u, 0u));
    return tm(W(0x6c0u, b32(res), b32(res >> 32), fwd, 1u, uint32_t(low)));
  }
  bool TmLocked() override { return L.add(kTmLocked), g_a.locked; }
  bool Tm2d8(const Vec3& f, float blend) override { return tm(W(0x2d8u, f, fb(blend))); }
  bool Tm2e0(const Vec3& f, float blend) override { return tm(W(0x2e0u, f, fb(blend))); }
  int32_t StealthMode() override { return g_a.stealthObj ? g_a.stealthMode : 0; }
  Vec3 StickDir(const Vec3& up) override {
    L.add(kStick, W(0u, 0u, 1u, fb(0.02f), fb(0.0f), up, 0x4453c00u, 0x73420c96u, 0u, 1u, 0u));
    return g_a.stickOut;
  }
  bool Tm500(const Vec3& p, const Vec3& n, uint32_t e, const Vec3& up) override {
    return tm(W(0x500u, p, n, e, up, 0u, fb(-1.0f), 0u, 0u));
  }

  // BaseWorld
  void StateCallback(float) override { std::abort(); }
  bool WallMatrix(Mat4* m) override {
    L.add(kWallEnt);
    if (!g_a.wallEnt) return false;
    *m = g_a.wallMat;
    return true;
  }
  float TimeSinceMessage() override { return L.add(kTsm), g_a.tsm; }
  float TimeInState() override { return L.add(kTis), g_a.tis[c.tis++ % 4]; }
  void MessageField(uint32_t hash, const void* v, uint32_t size) override {
    std::vector<uint32_t> w{hash, size};
    for (uint32_t i = 0; i < size; i += 4) w.push_back(*(const uint32_t*)((const uint8_t*)v + i));
    L.add(kMsg, w);
  }
  void SendPhaseMessage() override { L.add(kSendB); }
  void SetLook(const Vec3&) override { std::abort(); }
  Mat4 ViewXform() override { return L.add(kView), g_a.view; }
  Mat4 Bone(uint32_t hash) override { return L.add(kBone, W(hash)), g_a.bones[c.bone++ % 7]; }
  int16_t Fade() override { return g_pm.fade; }
  void SetFade(int16_t v) override {
    g_pm.fade = v;
    L.add(kSetFade, W(uint32_t(uint16_t(v))));
  }
  void SetFacing(const Vec3& v) override { L.add(kSetFacing, W(v, 0u)); }
  Vec3 MoverUp() override { return *(Vec3*)(g_pm.mover + 0x60c); }
  Vec3 Facing() override { return L.add(kFacing), g_a.facing; }
  bool StickPolar(float* mag, float* ang) override {
    if (!g_a.compA || !g_a.compB || !g_a.hasInput) return false;
    L.add(kStickPolar);
    *mag = g_a.polarMag;
    *ang = g_a.polarAng;
    return true;
  }
  void DriverActivate() override { std::abort(); }
  void ActivateFlags(bool) override { std::abort(); }
  void DriverOnEnter() override { L.add(kDrvEnter); }
  uint32_t EnterHandle() override { return L.add(kEnterHandle), g_a.enterHandle; }
  void StateOnExit() override { L.add(kStateExit, W(g_a.next)); }
  bool NextIsA(uint32_t ci) override { return L.add(kIsA, W(ci)), is_a(ci); }
  void CameraExit() override { L.add(kCamExit); }
  void ResetLook() override {
    L.add(kLookMode, W(0u));
    L.add(kLookMode, W(Vec3{0.0f, 1.0f, 0.0f}));
  }
  void TrackerRelease() override {
    if (g_a.trkExit) L.add(kTrkRelease, W(0u));
  }
};

}  // namespace

namespace {

// ---- transitions and the clearance checker ------------------------------------------------------------------

struct TAns {
  bool trkObj, trkReady, combat, stealthObj;
  int32_t mode;
  bool curveEnt, curveXform, curveKind;
  Vec3 closest, tangent;
  Mat3 curveRot;
  bool portal, portal4;
  uint8_t tm[4];
  int nTm;
  bool blocked, checker, clear, src, action[2], pressed, held, customIk;
  float customIkVal;
  uint32_t contact;
  bool fillEnt, fillPlat;
  Mat4 fillMat;
  uint32_t fillRes;
  bool smAns;
  int ckActive;  // index of the first present component (5 = none)
  bool mover, hit;
  Vec3 moverUp, pos;
  uint16_t filter6;
  uint32_t issued;
};
TAns g_t;
alignas(16) uint8_t g_sm[0x1000];      // [tm+0x50] state machine (vt +0x50)
void* g_smvt[0x20];
alignas(16) uint8_t g_req[0x100];      // the request the state machine got
alignas(16) uint8_t g_tm48[0x60];      // [tm+0x48]
alignas(16) uint8_t g_src[0x10], g_action[0x10];
alignas(16) uint8_t g_trk[0x10], g_combatobj[0x10], g_portalobj[0x10], g_portalrec[0x10];
alignas(16) uint8_t g_curvexf[0x100], g_curveent[0x10];
alignas(16) uint8_t g_checker[0x50], g_customik[0x10];
alignas(16) uint8_t g_moverstd[0x700];
int g_ttm;

MSABI bool o_trkready(void* t) {
  if (t != g_trk) std::abort();
  g_olog.add(kTrkReady);
  return g_t.trkReady;
}
MSABI bool o_combat(void* o) {
  if (o != g_combatobj) std::abort();
  g_olog.add(kCombat);
  return g_t.combat;
}
MSABI void* o_trentity(const uint32_t* h) {
  g_olog.add(kTrEntity, W(*h));
  if (!g_t.curveEnt) return nullptr;
  void* x = g_t.curveXform ? g_curvexf : nullptr;
  std::memcpy(g_curveent, &x, 8);
  g_curvexf[0x5f] = g_t.curveKind ? 4 : 2;
  std::memcpy(g_curvexf, &g_t.curveRot.r[0], 12);
  std::memcpy(g_curvexf + 0x10, &g_t.curveRot.r[1], 12);
  std::memcpy(g_curvexf + 0x20, &g_t.curveRot.r[2], 12);
  return g_curveent;
}
MSABI void* o_curveclosest(void* c, Vec3* out, const Vec3* pos, float* t, uint64_t z, uint32_t n) {
  if (c != g_curvexf || pos != (const Vec3*)(g_tm + 0x710)) std::abort();
  g_olog.add(kCurveClosest, W(b32(z), n));
  *out = g_t.closest;
  *t = 0.375f;
  return out;
}
MSABI Vec3* o_curvetan(uint8_t* c, Vec3* out, float t) {
  if (c != g_curvexf + 0x80) std::abort();
  g_olog.add(kCurveTan, W(fb(t)));
  *out = g_t.tangent;
  return out;
}
MSABI void* o_portal(void* o) {
  if (o != g_portalobj) std::abort();
  g_olog.add(kPortal);
  if (!g_t.portal) return nullptr;
  g_portalrec[4] = g_t.portal4 ? 4 : 0;
  return g_portalrec;
}
MSABI void o_portalclear(void* o) {
  if (o != g_portalobj) std::abort();
  g_olog.add(kPortalClear);
}
bool ttm(std::vector<uint32_t> w) {
  g_olog.add(kTm, std::move(w));
  return g_t.tm[g_ttm++ % 4];
}
MSABI bool t578(void* tm, const Vec3* p, const Vec3* n, uint64_t a, uint64_t b, uint64_t c) {
  if (p != (const Vec3*)(g_tm + 0x710) || n != (const Vec3*)(g_tm + 0x6f0)) std::abort();
  return ttm(W(0x578u, b8(a), b8(b), b8(c)));
}
MSABI bool t588(void* tm, uint64_t a, uint64_t e) { return ttm(W(0x588u, b8(a), b32(e))); }
MSABI bool t590(void* tm, uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
  return ttm(W(0x590u, b8(a), b8(b), b8(c), b8(d)));
}
MSABI bool o_blocked(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kBlocked);
  return g_t.blocked;
}
MSABI void* o_trfind(uint8_t* list, void* ci) {
  const bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  const uint32_t c = uint32_t((uint64_t)ci - g_exe.base);
  g_olog.add(kTrFind, W(c));
  if (c == 0xb25af40) {
    g_checker[0x4c] = g_t.clear;
    return g_t.checker ? g_checker : nullptr;
  }
  if (c == 0xb21da10) return g_t.customIk ? g_customik : nullptr;
  std::abort();
}
MSABI void* o_inaction(void* src, const uint8_t* desc) {
  if (src != g_src || *(void* const*)desc != g_src) std::abort();
  const uint32_t hash = *(const uint32_t*)(desc + 0x14);
  g_olog.add(kInAction, W(hash, *(const uint32_t*)(desc + 8), *(const uint32_t*)(desc + 0xc),
                          *(const uint32_t*)(desc + 0x10)));
  return g_t.action[hash == 0x8eed688b] ? g_action : nullptr;
}
MSABI bool o_pressed(void* src, void* action, const float* p) {
  if (src != g_src || action != g_action) std::abort();
  g_olog.add(kPressed, W(fb(p[0]), fb(p[1]), fb(p[2]), fb(p[3]), fb(p[4])));
  return g_t.pressed;
}
MSABI bool o_held(void* src, void* action, const float* p) {
  if (src != g_src || action != g_action) std::abort();
  g_olog.add(kHeld, W(fb(p[0]), fb(p[1]), fb(p[2]), fb(p[3]), fb(p[4])));
  return g_t.held;
}
MSABI uint32_t* o_contact(void* m, uint32_t* out) {
  if (m != g_mover) std::abort();
  g_olog.add(kContact);
  *out = g_t.contact;
  return out;
}
MSABI void o_initbase(uint8_t* d) { std::memset(d, 0, 0x24); }
MSABI void o_hinit(uint32_t* h) { *h = 0; }
MSABI void* o_fillent(const uint32_t* h) {
  g_olog.add(kFillEnt, W(*h));
  return g_t.fillEnt ? kEnt : nullptr;
}
alignas(16) uint8_t g_platcomp[0x10];
MSABI void* o_fillplat(void* e) {
  if (!e) return nullptr;
  if (e != kEnt) std::abort();
  return g_t.fillPlat ? g_platcomp : nullptr;
}
MSABI Mat4* o_fillmat(void* e, Mat4* out) {
  if (e != kEnt) std::abort();
  *out = g_t.fillMat;
  return out;
}
alignas(16) uint32_t g_resbuf[2];
MSABI uint32_t* o_fillres(uint32_t* out, const uint32_t* h) {
  g_olog.add(kFillResolve, W(*h));
  out[0] = g_t.fillRes;
  out[1] = 0;
  return out;
}
MSABI float o_customik(void* c) {
  if (c != g_customik) std::abort();
  g_olog.add(kCustomIk);
  return g_t.customIkVal;
}
MSABI bool o_request(void* sm, void* cls, const uint8_t* req) {
  if (sm != g_sm || cls != (void*)RVA(0xb25b030)) std::abort();
  std::memcpy(g_req, req, 0x58);
  g_olog.add(kRequest);
  return g_t.smAns;
}
// checker
const uint32_t kCkClasses[5] = {0xb25b030, 0xb25a5d0, 0xb23dde0, 0xb259680, 0xb234a10};
MSABI void* o_ckfind(uint8_t* list, void* ci) {
  const bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  const uint32_t c = uint32_t((uint64_t)ci - g_exe.base);
  if (c == 0xc22b320) return g_t.mover ? g_moverstd : nullptr;
  for (int k = 0; k < 5; ++k)
    if (kCkClasses[k] == c) {
      g_olog.add(kCkFind, W(c));
      return k == g_t.ckActive ? g_req : nullptr;
    }
  std::abort();
}
MSABI void* o_getresult(const uint16_t* h) {
  if (h != (const uint16_t*)(g_checker + 0x48)) std::abort();
  g_olog.add(kGetResult, W(uint32_t(h[0]), uint32_t(h[1])));
  return g_t.hit ? g_req : nullptr;
}
MSABI const Vec3* o_ckpos(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kCkPos);
  return &g_t.pos;
}
MSABI void o_filterinit(uint8_t* f, uint32_t type) {
  if (type != 3) std::abort();
  std::memset(f, 0, 0x18);
  *(uint16_t*)(f + 6) = g_t.filter6;
}
MSABI void* o_physof(void* actor) {
  if (actor != g_actor) std::abort();
  return g_checker;
}
MSABI void o_filterexcl(uint8_t*, void* p) {
  if (p != g_checker) std::abort();
}
MSABI void o_filteractor(uint8_t*, void* a) {
  if (a != g_actor) std::abort();
}
alignas(16) uint32_t g_issued;
MSABI uint32_t* o_issue(void* world, uint32_t* out, const uint8_t* f, const Vec3* a, const Vec3* b, float r,
                        uint32_t mode, const char*) {
  if (world != *(void**)RVA(0x9f57530)) std::abort();
  const uint16_t w6 = g_t.filter6 == 0xffff ? 0 : g_t.filter6;
  if (*(const uint16_t*)(f + 6) != uint16_t(w6 | 0x200) || (f[0x14] & 1)) std::abort();
  g_olog.add(kIssue, W(*a, *b, fb(r), b8(mode)));
  g_issued = g_t.issued;
  return &g_issued;
}

// The port's calls for the transitions and the checker.
struct PT final : PerchTransCalls, ClearanceWorld {
  Log& L = g_plog;
  int n = 0;
  bool TrackerReady() override {
    if (!g_t.trkObj) return false;
    return L.add(kTrkReady), g_t.trkReady;
  }
  bool HasStealth() override { return g_t.stealthObj; }
  int32_t StealthMode() override { return g_t.mode; }
  bool Combat() override { return L.add(kCombat), g_t.combat; }
  bool CurvePoint(uint32_t entity, const Vec3& pos, Vec3* p, Vec3* d, Mat3* rot) override {
    L.add(kTrEntity, W(entity));
    if (!g_t.curveEnt || !g_t.curveXform || !g_t.curveKind) return false;
    L.add(kCurveClosest, W(0u, 8u));
    *p = g_t.closest;
    L.add(kCurveTan, W(fb(0.375f)));
    *d = g_t.tangent;
    *rot = g_t.curveRot;
    return true;
  }
  bool Portal(bool* flag4) override {
    L.add(kPortal);
    *flag4 = g_t.portal4;
    return g_t.portal;
  }
  void PortalClear() override { L.add(kPortalClear); }
  bool t(std::vector<uint32_t> w) {
    L.add(kTm, std::move(w));
    return g_t.tm[n++ % 4];
  }
  bool Tm578() override { return t(W(0x578u, 0u, 0u, 0u)); }
  bool Tm588(bool combat, const uint32_t* entity) override { return t(W(0x588u, uint32_t(combat), b32(uint64_t(entity)))); }
  bool Tm590(bool now) override { return t(W(0x590u, uint32_t(now), 0u, 0u, 0u)); }
  bool PerchBlocked() override { return L.add(kBlocked), g_t.blocked; }
  bool Clearance(bool* clear) override {
    L.add(kTrFind, W(0xb25af40u));
    *clear = g_t.clear;
    return g_t.checker;
  }
  bool PerchButton(uint32_t hash, bool held) override {
    if (!g_t.src) return false;
    L.add(kInAction, W(hash, 0u, 0u, 0u));
    if (!g_t.action[hash == 0x8eed688b]) return false;
    const float p1 = held ? 0.3f : 0.1f;
    L.add(held ? kHeld : kPressed, W(fb(0.0f), fb(p1), fb(0.0f), fb(0.2f), fb(0.2f)));
    return held ? g_t.held : g_t.pressed;
  }
  uint32_t ContactEntity() override { return L.add(kContact), g_t.contact; }
  bool HasCustomIk() override { return L.add(kTrFind, W(0xb21da10u)), g_t.customIk; }
  float CustomIk() override { return L.add(kCustomIk), g_t.customIkVal; }
  bool EntityMatrix(uint32_t h, Mat4* m) override {
    L.add(kFillEnt, W(h));
    if (!g_t.fillEnt || !g_t.fillPlat) return false;
    *m = g_t.fillMat;
    return true;
  }
  uint32_t ResolveHandle(uint32_t h) override { return L.add(kFillResolve, W(h)), g_t.fillRes; }
  PerchRequest last{};
  bool RequestPerch(const PerchRequest& q) override {
    last = q;
    return L.add(kRequest), g_t.smAns;
  }
  // checker
  bool StateActive() override {
    for (int k = 0; k < 5; ++k) {
      L.add(kCkFind, W(kCkClasses[k]));
      if (k == g_t.ckActive) return true;
    }
    return false;
  }
  bool SweepHit(uint16_t id, uint16_t gen) override { return L.add(kGetResult, W(uint32_t(id), uint32_t(gen))), g_t.hit; }
  bool MoverUp(Vec3* up) override {
    if (!g_t.mover) return false;
    *up = g_t.moverUp;
    return true;
  }
  Vec3 ActorPos() override { return L.add(kCkPos), g_t.pos; }
  uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r) override {
    L.add(kIssue, W(a, b, fb(r), 2u));
    return g_t.issued;
  }
};

}  // namespace

namespace {

MSABI void o_abort() { std::abort(); }

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // shared OnEnter 0x13ef880, phase 0x3676910, setup 0x13f04c0, feet 0x13f00a0
      {0x13ef8a5, (void*)&o_baseEnter}, {0x13ef8b1, (void*)&o_actorhandle}, {0x3676928, (void*)&o_abort},
      {0x3676945, (void*)&o_clockent}, {0x3676952, (void*)&o_clock}, {0x13f06da, (void*)&o_setupent},
      {0x13f073b, (void*)&o_setupent}, {0x13f06eb, (void*)&o_entrot}, {0x13f074b, (void*)&o_entrot},
      {0x13f08b9, (void*)&o_clipsel}, {0x13f08c7, (void*)&o_cliplookup}, {0x13f095a, (void*)&o_clipends},
      {0x13f096c, (void*)&o_cliprange}, {0x13f0a95, (void*)&o_clipvar}, {0x13f0aa4, (void*)&o_cliprm},
      {0x13f0c38, (void*)&o_cliprel}, {0x13f01f1, (void*)&o_actorpos}, {0x13efa1b, (void*)&o_feet1},
      {0x13efa33, (void*)&o_feet2}, {0x13efa4b, (void*)&o_feet3}, {0x13efaab, (void*)&o_hmm115},
      {0x13efb49, (void*)&o_p2cset}, {0x13efb93, (void*)&o_subscribe},
      // shared batch A 0x13f10c0
      {0x13f12d8, (void*)&o_graphreq}, {0x13f1340, (void*)&o_graphvar}, {0x13f1370, (void*)&o_graphreq},
      {0x13f1425, (void*)&o_animtime}, {0x13f14f9, (void*)&o_slowf}, {0x13f150c, (void*)&o_graphrate},
      {0x13f151f, (void*)&o_animtime}, {0x13f157b, (void*)&o_moverup}, {0x13f1646, (void*)&o_moverpose},
      {0x13f1656, (void*)&o_hmmfacing}, {0x13f1669, (void*)&o_l0handle}, {0x13f167b, (void*)&o_l0lookup},
      {0x13f16a0, (void*)&o_graphrate},
      // pre-update 0x13f0f30, done 0x13f0030
      {0x13f0f69, (void*)&o_findcomp}, {0x13f0f74, (void*)&o_findcomp}, {0x13f0f90, (void*)&o_p2cget},
      {0x13f1030, (void*)&o_p2coff}, {0x13f1038, (void*)&o_ikon}, {0x13f1056, (void*)&o_findcomp},
      {0x13f1061, (void*)&o_findcomp}, {0x13f1084, (void*)&o_ikweight}, {0x13f0057, (void*)&o_tip},
      // shared OnExit 0x13efbc0
      {0x13efbe6, (void*)&o_ikoff}, {0x13efbf4, (void*)&o_p2coff}, {0x13efc4f, (void*)&o_isa},
      {0x13efc94, (void*)&o_hmmspeed1}, {0x13efca0, (void*)&o_hmmspeed2}, {0x13efcac, (void*)&o_hmmspeed3},
      {0x13efcf2, (void*)&o_baseExit},
      // driver OnEnter 0x13f19f0 with the base OnEnter 0x13dbc90
      {0x13dbca3, (void*)&o_drventer}, {0x13dbcb4, (void*)&o_enterhandle}, {0x13dbcc4, (void*)&o_wallent},
      {0x13dbcd6, (void*)&o_wallmat}, {0x13f1a91, (void*)&o_handlecopy}, {0x13f1aa4, (void*)&o_drvent},
      {0x13f1b1b, (void*)&o_subscribe}, {0x13f2059, (void*)&o_subscribe}, {0x13f1b41, (void*)&o_lookat},
      {0x13f1b90, (void*)&o_dirworld}, {0x13f1be9, (void*)&o_camtarget}, {0x13f1c04, (void*)&o_camoffset},
      {0x13f1c8d, (void*)&o_camperch}, {0x13f1ced, (void*)&o_camperch}, {0x13f1d93, (void*)&o_camperch},
      {0x13f1daf, (void*)&o_camperch}, {0x13f1d7a, (void*)&o_direntity}, {0x13f1eba, (void*)&o_ptentity},
      {0x13f1ee1, (void*)&o_ptentity}, {0x13f1f5c, (void*)&o_camlook}, {0x13f1fbe, (void*)&o_platform},
      {0x13f1fec, (void*)&o_inputon},
      // CheckTransitions 0x13f2080, input off 0x13f2b00
      {0x13f209a, (void*)&o_tmstamp}, {0x13f20b8, (void*)&o_findcomp}, {0x13f20c3, (void*)&o_findcomp},
      {0x13f213c, (void*)&o_actorpos}, {0x13f21ee, (void*)&o_actorpos}, {0x13f2252, (void*)&o_actorpos},
      {0x13f2b34, (void*)&o_inputoff}, {0x13f216c, (void*)&o_tmzip}, {0x13f21b4, (void*)&o_tm810},
      {0x13f2298, (void*)&o_lineent}, {0x13f22d0, (void*)&o_curvept}, {0x13f22ec, (void*)&o_curvept},
      {0x13f2388, (void*)&o_resolve}, {0x13f23a8, (void*)&o_ledgeref}, {0x13f244c, (void*)&o_tmlocked},
      {0x13f2480, (void*)&o_tis}, {0x13f25ba, (void*)&o_stick},
      // driver OnExit 0x13f2670 with the base OnExit 0x13dbd60
      {0x13f26b3, (void*)&o_isa}, {0x13f26d5, (void*)&o_camrelease}, {0x13f26f2, (void*)&o_camreset},
      {0x13f271f, (void*)&o_camblendout}, {0x13f2737, (void*)&o_lookreset}, {0x13f274f, (void*)&o_platformreset},
      {0x13dbd78, (void*)&o_stateexit}, {0x13dbd90, (void*)&o_isa}, {0x13dbda7, (void*)&o_isa},
      {0x13dbdbe, (void*)&o_isa}, {0x13dbdd5, (void*)&o_isa}, {0x13dbdec, (void*)&o_isa}, {0x13dbe03, (void*)&o_isa},
      {0x13dbe1a, (void*)&o_isa}, {0x13dbe77, (void*)&o_camexit1}, {0x13dbe7f, (void*)&o_camexit2},
      {0x13dbeb4, (void*)&o_lookmode}, {0x13dbedf, (void*)&o_look2}, {0x13dbf1b, (void*)&o_trkrelease},
      {0x13dbe5d, (void*)&o_findcomp}, {0x13dbe68, (void*)&o_findcomp}, {0x13dbe9c, (void*)&o_findcomp},
      {0x13dbea7, (void*)&o_findcomp}, {0x13dbefc, (void*)&o_findcomp}, {0x13dbf07, (void*)&o_findcomp},
      // driver batch A 0x13f27d0: aim 0x13f2de0, base motion 0x13dbf30 (StickRelative 0x144dd70)
      {0x13f314e, (void*)&o_msginit}, {0x13f3167, (void*)&o_field}, {0x13f31a0, (void*)&o_field},
      {0x13f318e, (void*)&o_msgset}, {0x13f31c0, (void*)&o_msgset}, {0x13f31cc, (void*)&o_send},
      {0x13dbfa5, (void*)&o_findcomp}, {0x13dbfb0, (void*)&o_findcomp}, {0x144dddd, (void*)&o_findcomp},
      {0x144dde7, (void*)&o_findcomp}, {0x144de0b, (void*)&o_findcomp}, {0x144de15, (void*)&o_findcomp},
      {0x13dbfd9, (void*)&o_facing}, {0x144de74, (void*)&o_stickpolar}, {0x13dc037, (void*)&o_setfacing},
      // driver batch B 0x13f28c0 with the fade 0x13dc060
      {0x13f2947, (void*)&o_tsm}, {0x13f2955, (void*)&o_tis}, {0x13f297e, (void*)&o_msginit},
      {0x13f2997, (void*)&o_msginit}, {0x13f29a9, (void*)&o_msgheader}, {0x13f29bc, (void*)&o_field},
      {0x13f29f5, (void*)&o_field}, {0x13f2a2e, (void*)&o_field}, {0x13f2a67, (void*)&o_field},
      {0x13f29e2, (void*)&o_msgset}, {0x13f2a1b, (void*)&o_msgset}, {0x13f2a54, (void*)&o_msgset},
      {0x13f2a8d, (void*)&o_msgset}, {0x13f2a9a, (void*)&o_sendb}, {0x13dc133, (void*)&o_bone},
      {0x13dc243, (void*)&o_fadenotify}, {0x13dc2ae, (void*)&o_fadenotify},
      // camera callback 0x13f2bd0
      {0x13f2c1d, (void*)&o_tis}, {0x13f2c74, (void*)&o_tis}, {0x13f2cc1, (void*)&o_ptworld},
      {0x13f2cd9, (void*)&o_ptworld}, {0x13f2d42, (void*)&o_camtarget}, {0x13f2d4c, (void*)&o_camcommit},
      // TM +0x570 0x11257f0 with 0x1137db0
      {0x1125846, (void*)&o_trkready}, {0x112587f, (void*)&o_combat}, {0x1137df1, (void*)&o_trentity},
      {0x1137e51, (void*)&o_curveclosest}, {0x1137e66, (void*)&o_curvetan}, {0x112595e, (void*)&o_portal},
      {0x112599f, (void*)&o_portalclear}, {0x11259b0, (void*)&o_portalclear},
      // TM +0x590 0x1125d20, request 0x13efea0 / 0x13da650, fill 0x13db530
      {0x1125d50, (void*)&o_blocked}, {0x1125d76, (void*)&o_trfind}, {0x1125d81, (void*)&o_trfind},
      {0x1125e04, (void*)&o_inaction}, {0x1125e7e, (void*)&o_inaction}, {0x1125e1a, (void*)&o_pressed},
      {0x1125e94, (void*)&o_held}, {0x1125f4d, (void*)&o_contact}, {0x13da65d, (void*)&o_initbase},
      {0x13da666, (void*)&o_hinit}, {0x13da691, (void*)&stub_void}, {0x13db558, (void*)&o_fillent},
      {0x13db563, (void*)&o_fillplat}, {0x13db5d3, (void*)&o_fillmat}, {0x13db715, (void*)&o_fillres},
      {0x1125f90, (void*)&o_trfind}, {0x1125f9b, (void*)&o_trfind}, {0x1125fa8, (void*)&o_customik},
      // shared message 0x13da300 -> 0x13da520
      {0x13da310, (void*)&o_msgbase}, {0x13da544, (void*)&o_rfield}, {0x13da574, (void*)&o_rfield},
      {0x13da55f, (void*)&o_rread}, {0x13da58f, (void*)&o_rread}, {0x13da5a6, (void*)&o_graphvar},
      {0x13da5b9, (void*)&o_graphvar},
      // clearance checker 0x13f1700
      {0x13f173c, (void*)&o_ckfind}, {0x13f1747, (void*)&o_ckfind}, {0x13f176d, (void*)&o_ckfind},
      {0x13f1778, (void*)&o_ckfind}, {0x13f179e, (void*)&o_ckfind}, {0x13f17a9, (void*)&o_ckfind},
      {0x13f17cf, (void*)&o_ckfind}, {0x13f17da, (void*)&o_ckfind}, {0x13f1800, (void*)&o_ckfind},
      {0x13f180b, (void*)&o_ckfind}, {0x13f1855, (void*)&o_ckfind}, {0x13f1860, (void*)&o_ckfind},
      {0x13f182e, (void*)&o_getresult}, {0x13f1880, (void*)&o_ckpos}, {0x13f18f2, (void*)&o_filterinit},
      {0x13f1918, (void*)&o_physof}, {0x13f1925, (void*)&o_filterexcl}, {0x13f1932, (void*)&o_filteractor},
      {0x13f1981, (void*)&o_issue}, {0x13f1990, (void*)&stub_void},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);

  // Runtime-initialised .data: the message type keys, the identity 3x3 and 4x4.
  const uint64_t keys[3] = {0x1111, 0x2222, 0x3333};
  std::memcpy((void*)RVA(0xba79d00), &keys[0], 8);
  std::memcpy((void*)RVA(0xba66928), &keys[1], 8);
  std::memcpy((void*)RVA(0xba5b4d0), &keys[2], 8);
  const Mat3 i3 = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  std::memcpy((void*)RVA(0xa019950), &i3, sizeof i3);
  std::memcpy((void*)RVA(0xa019980), &kI4, sizeof kI4);

  std::memcpy(g_svt, (void*)RVA(0x54693f0), sizeof g_svt);
  g_svt[0xa0 / 8] = (void*)&o_refresh;
  g_svt[0xa8 / 8] = (void*)&stub_void;
  std::memcpy(g_drvvt, (void*)RVA(0x5469540), sizeof g_drvvt);
  if (g_drvvt[0x98 / 8] != (void*)RVA(0x13dbf30) || g_drvvt[0xa0 / 8] != (void*)RVA(0x13dc060)) std::abort();
  g_cmvt[0x80 / 8] = (void*)&o_view;
  g_cmvt[0x120 / 8] = (void*)&o_cammatrix;
  g_cm.vt = g_cmvt;
  g_macrovt[0x50 / 8] = (void*)&o_macroset;
  g_macrovt[0x58 / 8] = (void*)&o_macroclear;
  g_macro.vt = g_macrovt;
  g_inp60vt[0x50 / 8] = (void*)&o_input50;
  g_inp60vt[0x58 / 8] = (void*)&o_input58;
  g_inp60.vt = g_inp60vt;
  const std::pair<int, void*> tms[] = {{0x4d0, (void*)&t4d0}, {0x260, (void*)&t260}, {0x450, (void*)&t450},
                                       {0x3e0, (void*)&t3e0}, {0x5b0, (void*)&t5b0}, {0x4c8, (void*)&t4c8},
                                       {0x728, (void*)&t728}, {0x290, (void*)&t290}, {0x6c0, (void*)&t6c0},
                                       {0x2d8, (void*)&t2d8}, {0x2e0, (void*)&t2e0}, {0x500, (void*)&t500},
                                       {0x578, (void*)&t578}, {0x588, (void*)&t588}, {0x590, (void*)&t590}};
  for (auto [off, fn] : tms) g_tmvt[off / 8] = fn;
  void* vt = g_tmvt;
  std::memcpy(g_tm, &vt, 8);
  g_smvt[0x50 / 8] = (void*)&o_request;
  vt = g_smvt;
  std::memcpy(g_sm, &vt, 8);
}

void report(const char* what, long i, int step, const Log& o, const Log& p) {
  std::fprintf(stderr, "case %ld step %d: %s\n", i, step, what);
  const size_t n = std::max(o.calls.size(), p.calls.size());
  for (size_t k = 0; k < n; ++k) {
    const bool same = k < o.calls.size() && k < p.calls.size() && o.calls[k] == p.calls[k];
    auto pr = [](const char* side, const Log& l, size_t k) {
      if (k >= l.calls.size()) return void(std::fprintf(stderr, "    %s -\n", side));
      std::fprintf(stderr, "    %s %s", side, kNames[l.calls[k].kind]);
      for (uint32_t w : l.calls[k].w) std::fprintf(stderr, " %08x", w);
      std::fprintf(stderr, "\n");
    };
    if (!same) {
      std::fprintf(stderr, "  call %zu:\n", k);
      pr("orig", o, k);
      pr("port", p, k);
    }
  }
}

bool bytes_eq(const void* a, const void* b, size_t n, const char* what, long i, int step) {
  if (!std::memcmp(a, b, n)) return true;
  std::fprintf(stderr, "case %ld step %d: %s differs\n", i, step, what);
  for (size_t k = 0; k < n; k += 4) {
    uint32_t x, y;
    std::memcpy(&x, (const uint8_t*)a + k, 4);
    std::memcpy(&y, (const uint8_t*)b + k, 4);
    if (x != y) std::fprintf(stderr, "  +%#zx orig %08x port %08x\n", k, x, y);
  }
  return false;
}

}  // namespace

namespace {

template <class F>
auto ms(uint64_t rva) {
  return (F)RVA(rva);
}
using V2 = MSABI void (*)(void*, void*);
using V3 = MSABI void (*)(void*, void*, void*);
using Batch = MSABI void (*)(void**, uint32_t, float);
using BatchB = MSABI void (*)(void**, uint32_t);
using B1 = MSABI bool (*)(void*);
using Done = MSABI bool (*)(void*, int32_t);

void answers(Rng& r) {
  Ans& a = g_a;
  a.E = r.chance(30) ? kI4 : r.xform(50.0f);
  a.I = Inverse(a.E);
  a.baseEntity = uint32_t(r.next());
  a.actorHandle = uint32_t(r.next());
  a.clockEnt = r.chance(60);
  a.clockVal = double(r.uni(0, 1000)) + 0.1234567891;
  a.clockGlobal = double(r.uni(0, 1000)) + 0.3141592653;
  a.hasXform = r.chance(92);
  a.xm = r.xform(50.0f);
  if (r.chance(10)) a.xm.r[1].x = a.xm.r[1].x * r.uni(0.5f, 2.0f);
  a.center = r.v(1.0f);
  a.radius = r.chance(5) ? r.f(1) : r.uni(0.0f, 1.0f);
  a.scale = r.chance(70) ? Vec3{1, 1, 1} : Vec3{r.f(2), r.f(2), r.f(2)};
  for (auto& m : a.entRot) m = r.rot();
  a.clip = r.chance(80);
  a.clipId = uint32_t(r.next());
  a.nEnds = int(r.next() % 3);
  for (float& e : a.endVals) e = r.time(2.0f);
  a.range = r.chance(30) ? -r.uni(0, 1) : r.time(2.0f);
  a.clipLen = r.time(3.0f);
  a.clipRm = r.rm();
  a.macroObj = true;
  a.hmm = r.chance(80);
  a.zbiasObj = r.chance(80);
  a.moverExit = r.chance(85);
  a.d0obj = r.chance(80);
  a.p2c = r.chance(60);
  a.perchIk = r.chance(60);
  a.p2cVec = r.v(2.0f);
  a.copyOut = uint32_t(r.next());
  a.enterHandle = uint32_t(r.next());
  a.ent = r.chance(70);
  a.lookObj = r.chance(80);
  a.platformObj = r.chance(80);
  a.inputObj = r.chance(80);
  a.input60 = r.chance(80);
  a.wallEnt = r.chance(60);
  a.wallMat = r.xform(30.0f);
  a.camMat = r.xform(80.0f);
  a.dirWorld = r.unit();
  a.camOff = r.v(4.0f);
  a.dirEnt = r.unit();
  for (auto& v : a.ptEnt) v = r.v(10.0f);
  for (auto& v : a.ptWorld) v = r.v(10.0f);
  a.view = r.xform(60.0f);
  for (auto& b : a.bones) b = r.chance(50) ? r.xform(1.5f) : kI4;
  a.fade = int16_t(r.chance(50) ? 0 : r.next());
  a.compA = r.chance(85);
  a.compB = r.chance(85);
  a.hasInput = r.chance(85);
  a.facing = r.unit();
  a.polarMag = r.chance(40) ? r.uni(0.0f, 0.05f) : r.uni(0.0f, 1.0f);
  a.polarAng = r.uni(-3.2f, 3.2f);
  a.actorPos = r.v(50.0f);
  a.next = 0;
  a.trkExit = r.chance(70);
  a.camObj = true;
  a.stealthObj = r.chance(70);
  a.stealthMode = r.chance(70) ? 0 : int32_t(r.next() % 3);
  a.stickOut = r.unit();
  a.lineEnt = r.chance(40);
  a.lineXform = r.chance(80);
  a.lineCurve = r.chance(70);
  a.curveA = r.v(20.0f);
  a.curveB = r.chance(70) ? Vec3{a.curveA.x + r.uni(-6, 6), a.curveA.y + r.uni(-1, 1), a.curveA.z + r.uni(-6, 6)}
                          : r.v(20.0f);
  a.resolved = r.next();
  a.ent8 = uint16_t(r.next());
  a.entC = uint32_t(r.next());
}

// Answers that change from step to step.
void stepAnswers(Rng& r) {
  Ans& a = g_a;
  for (float& t : a.animTimes) t = r.chance(10) ? *(const float*)(g_S + 0x224) : r.time(2.0f);
  for (float& t : a.tis) t = r.chance(10) ? 0.0f : r.time(3.0f);
  a.tip = r.time(2.0f);
  a.tsm = r.time(0.3f);
  a.slow = r.chance(70) ? 1.0f : r.uni(0.01f, 2.0f);
  a.a0 = r.chance(50);
  a.a8 = r.chance(30);
  a.l0 = r.chance(80);
  a.l0flags = r.chance(20);
  a.gts = r.chance(70) ? 1.0f : r.chance(50) ? r.uni(0.05f, 1.5f) : r.f(2);
  a.camBlend = r.chance(20) ? 0.0f : r.chance(50) ? 1.0f : r.uni(-0.5f, 1.5f);
  for (uint8_t& t : a.tm) t = r.chance(15);
  a.zip = r.chance(30);
  a.b810 = r.chance(50);
  a.locked = r.chance(30);
  a.polarMag = r.chance(10) ? 0.04f : r.chance(40) ? r.uni(0.0f, 0.05f) : r.uni(0.0f, 1.0f);
  a.polarAng = r.uni(-3.2f, 3.2f);
  a.view = r.xform(60.0f);
}

void setGlobals() {
  std::memcpy((void*)RVA(0x9f97430), &g_a.gts, 4);
  std::memcpy((void*)RVA(0xc10e6e0), &g_a.clockGlobal, 8);
  g_graph[0xa0] = uint8_t((g_graph[0xa0] & 0xfe) | g_a.a0);
  g_graph[0xa8] = uint8_t((g_graph[0xa8] & 0xfe) | g_a.a8);
  std::memcpy(g_cm.body - 8 + 0x1230, &g_a.camBlend, 4);
  set_ptr(g_compB, 0x50, g_a.hasInput ? g_input : nullptr);
}

struct Port {
  alignas(16) PerchShared s;
  alignas(16) PerchLocal d;
};

void syncPort() {
  std::memcpy(g_pm.mover, g_mover, sizeof g_mover);
  std::memcpy(g_pm.d0, g_d0, sizeof g_d0);
  std::memcpy(g_pm.zbias, g_zbias, sizeof g_zbias);
  std::memcpy(g_pm.cm, &g_cm, sizeof g_cm);
  g_pm.fade = xform_fade();
}

bool compareStep(const Port& p, long i, int step, bool ro, bool rp) {
  bool ok = true;
  if (ro != rp) {
    std::fprintf(stderr, "case %ld step %d: return orig %d port %d\n", i, step, ro, rp);
    ok = false;
  }
  if (!(g_olog.calls == g_plog.calls)) {
    report("call logs differ", i, step, g_olog, g_plog);
    ok = false;
  }
  ok &= bytes_eq(g_S + 0x100, (const uint8_t*)&p.s + 0x100, 0x138, "shared state", i, step);
  ok &= bytes_eq(g_D + 0x140, (const uint8_t*)&p.d + 0x140, 0xe0, "driver", i, step);
  for (size_t off : {0x104, 0x108, 0x10c, 0x154, 0x628, 0x77c})
    ok &= bytes_eq(g_mover + off, g_pm.mover + off, 4, "mover", i, step);
  ok &= bytes_eq(g_d0 + 0x744, g_pm.d0 + 0x744, 4, "[cache+0xd0] +0x744", i, step);
  ok &= bytes_eq(g_zbias + 0x240, g_pm.zbias + 0x240, 4, "z bias +0x240", i, step);
  ok &= bytes_eq((uint8_t*)&g_cm + 0x80, g_pm.cm + 0x80, 8, "camera manager +0x80", i, step);
  int16_t f = xform_fade();
  ok &= bytes_eq(&f, &g_pm.fade, 2, "actor fade", i, step);
  return ok;
}

long runStates(long n, uint64_t seed) {
  Rng r(seed);
  long bad = 0, steps = 0, checks = 0, taken = 0, perchSteps[13] = {};
  static Port p;
  PW pw;
  pw.s = &p.s;
  pw.d = &p.d;
  void* sarr[2] = {g_S, g_S};
  void* darr[2] = {g_D, g_D};
  alignas(16) static uint8_t msg[0x140];
  for (long i = 0; i < n && bad < 10; ++i) {
    answers(r);
    stepAnswers(r);
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0; k < sizeof g_D; k++) g_D[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < sizeof g_mover; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    *(Vec3*)(g_mover + 0x60c) = r.unit();
    *(Vec3*)(g_mover + 0x104) = r.unit();
    *(uint32_t*)(g_d0 + 0x744) = uint32_t(r.next());
    *(uint32_t*)(g_zbias + 0x240) = uint32_t(r.next());
    *(uint64_t*)((uint8_t*)&g_cm + 0x80) = r.next();
    for (size_t k = 0; k < 0x80; k += 4) *(uint32_t*)(g_graph + 0x5b0 + k) = uint32_t(r.next());
    *(RootMotion*)(g_graph + 0x5b0) = r.rm();
    *(uint32_t*)(g_clip + 0x42c) = uint32_t(r.next());
    std::memcpy(g_clip + 0x400, &g_a.clipLen, 4);
    std::memcpy(&g_xform.m, &g_a.xm, 0x40);
    g_xform.center = g_a.center;
    g_xform.radius = g_a.radius;
    g_xform.scale = g_a.scale;
    xform_fade() = g_a.fade;
    set_ptr(g_actor, 0, g_a.hasXform ? &g_xform : nullptr);
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    *(int32_t*)(g_stealth + 0x68) = g_a.stealthMode;
    // cache
    std::memset(g_cache, 0, sizeof g_cache);
    set_ptr(g_cache, 0x50, g_graph);
    set_ptr(g_cache, 0x60, g_a.input60 ? (void*)&g_inp60 : nullptr);
    set_ptr(g_cache, 0xa8, g_a.macroObj ? (void*)&g_macro : nullptr);
    set_ptr(g_cache, 0xd0, g_a.d0obj ? g_d0 : nullptr);
    set_ptr(g_cache, 0xf0, g_a.hmm ? (void*)g_hmm : nullptr);
    set_ptr(g_cache, 0xf8, g_mover);
    set_ptr(g_cache, 0x108, g_a.camObj ? (void*)&g_cm : nullptr);
    set_ptr(g_cache, 0x120, g_a.stealthObj ? g_stealth : nullptr);
    set_ptr(g_cache, 0x230, g_a.inputObj ? g_inputobj : nullptr);
    set_ptr(g_cache, 0x2c8, g_a.lookObj ? g_lookobj : nullptr);
    set_ptr(g_cache, 0x2d8, g_a.zbiasObj ? g_zbias : nullptr);
    set_ptr(g_cache, 0x2f8, g_a.platformObj ? g_platform : nullptr);
    // objects
    void* vt = g_svt;
    std::memcpy(g_S, &vt, 8);
    set_ptr(g_S, 0x10, g_actor);
    set_ptr(g_S, 0xf0, g_cache);
    g_S[0x25] = 1;
    float sc = r.chance(70) ? 1.0f : r.uni(0.25f, 2.0f);
    std::memcpy(g_S + 0x18, &sc, 4);
    vt = g_drvvt;
    std::memcpy(g_D, &vt, 8);
    set_ptr(g_D, 0x10, g_actor);
    set_ptr(g_D, 0x110, g_tm);
    set_ptr(g_D, 0x128, g_cache);
    set_ptr(g_D, 0xf0, g_desc);
    set_ptr(g_D, 0xf8, g_desc);
    g_D[0x25] = 1;
    sc = r.chance(70) ? 1.0f : r.uni(0.25f, 2.0f);
    std::memcpy(g_D + 0x18, &sc, 4);
    const float one = 1.0f;
    std::memcpy(g_D + 0x1e0, &one, 4);
    // the request
    PerchRequest q{};
    q.b.entity = uint32_t(r.next());
    q.b.dir = r.unit();
    q.b.point = r.v(5.0f);
    q.b.f50 = r.chance(40) ? 0.0f : r.f(3.0f);
    const uint8_t types[] = {0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7};
    q.type = types[r.next() % 11];
    q.bits = uint8_t(r.next() % 4);
    if (q.bits & 2) set_ptr(g_cache, 0x60, &g_inp60), g_a.input60 = true;
    std::memset(g_data, 0, sizeof g_data);
    std::memcpy(g_data + 0x24, &q.b.entity, 4);
    std::memcpy(g_data + 0x2c, &q.b.dir, 12);
    std::memcpy(g_data + 0x38, &q.b.point, 12);
    std::memcpy(g_data + 0x50, &q.b.f50, 4);
    g_data[0x54] = q.type;
    g_data[0x56] = uint8_t(q.bits | (r.next() & 0xfc));
    std::memcpy(&p.s, g_S, sizeof g_S);
    std::memcpy(&p.d, g_D, sizeof g_D);
    syncPort();
    setGlobals();

    const int nSteps = 2 + int(r.next() % 9);
    bool okCase = true;
    for (int step = 0; step < nSteps + 2 && okCase; ++step) {
      if (step > 1) stepAnswers(r), setGlobals();
      if (step == 1) {  // only the OnEnter and OnExit test the HMM; the frames call it without a test
        g_a.hmm = true;
        set_ptr(g_cache, 0xf0, g_hmm);
      }
      g_olog.calls.clear(), g_plog.calls.clear();
      g_oc = {}, g_pc = {};
      g_nField = 0;
      bool ro = false, rp = false;
      int kind;
      if (step == 0)
        kind = 0;
      else if (step == 1)
        kind = 1;
      else if (step == nSteps + 1)
        kind = 11;
      else if ((kind = 2 + int(r.next() % 10)) == 11)
        kind = 12;
      perchSteps[kind]++;
      const float dt = r.chance(5) ? 0.0f : r.uni(0.001f, 0.05f);
      switch (kind) {
        case 0:
          ms<V2>(0x13ef880)(g_S, g_data);
          PerchOnEnter(p.s, q, pw);
          break;
        case 1:
          ms<V2>(0x13f19f0)(g_D, g_data);
          PerchLocalOnEnter(p.d, q, pw);
          break;
        case 2:
          ms<Batch>(0x13efd50)(sarr, 1, dt);
          PerchFrame(p.s, pw);
          break;
        case 3:
          ms<Batch>(0x13efe30)(sarr, 1, dt);
          PerchFrameB(p.s, pw);
          break;
        case 4:
          ms<V2>(0x13f0f30)(g_S, msg);
          PerchPreUpdate(p.s, pw);
          break;
        case 5:
          ms<Batch>(0x13f27d0)(darr, 1, dt);
          PerchLocalFrame(p.d, dt, pw);
          break;
        case 6:
          g_a.hasXform = true;  // the fade 0x13dc060 reads [actor] +0x9c without a test
          set_ptr(g_actor, 0, &g_xform);
          ms<BatchB>(0x13f28c0)(darr, 1);
          PerchLocalFrameB(p.d, pw);
          break;
        case 7: {
          const float f = r.uni(0.0f, 0.1f);
          std::memcpy(msg + 0x138, &f, 4);
          ms<V2>(0x13f2bd0)(g_D, msg);
          PerchCamera(p.d, pw);
          break;
        }
        case 8: {
          const uint32_t h = r.chance(50) ? 0 : uint32_t(r.next());
          std::memcpy(msg + 0x138, &h, 4);
          ms<V2>(0x13f2d80)(g_D, msg);
          PerchLocalLine(p.d, h);
          break;
        }
        case 9:
          if (r.chance(20)) {  // the stick hold at its 0.2 threshold, or NaN
            const float h = r.chance(50) ? 0.2f : __builtin_bit_cast(float, 0x7fc00000u);
            std::memcpy(g_D + 0x218, &h, 4);
            p.d.hold = h;
          }
          ro = ms<B1>(0x13f2080)(g_D);
          rp = PerchLocalCheckTransitions(p.d, p.s, pw);
          checks++, taken += rp;
          break;
        case 10: {
          const int32_t k = int32_t(r.next() % 3);
          ro = ms<Done>(0x13f0030)(g_S, k);
          rp = PerchDone(p.s, k, pw);
          break;
        }
        case 12: {
          for (int k = 0; k < 2; ++k)
            g_m.present[k] = r.chance(85), g_m.read[k] = r.chance(85), g_m.value[k] = r.f(1.5f);
          ms<V2>(0x13da300)(g_S, msg);
          PerchSharedMessage(pw);
          break;
        }
        case 11: {
          const uint32_t nexts[] = {0, 0xb259ed0, 0xb25a3d0, 0xb259fe0, 0xb234b10, 0xb25a6d0, 0xb251ae0, 0xb245e90};
          g_a.next = nexts[r.next() % 8];
          g_a.nextIsA = uint8_t(r.next());
          g_a.data24 = r.chance(50) ? 3 : int32_t(r.next() % 5);
          g_a.camObj = r.chance(85);
          g_a.macroObj = r.chance(85);
          g_a.hmm = r.chance(80);
          set_ptr(g_cache, 0xf0, g_a.hmm ? (void*)g_hmm : nullptr);
          set_ptr(g_cache, 0xf8, g_a.moverExit ? g_mover : nullptr);
          set_ptr(g_cache, 0xa8, g_a.macroObj ? (void*)&g_macro : nullptr);
          set_ptr(g_cache, 0x108, g_a.camObj ? (void*)&g_cm : nullptr);
          std::memcpy(g_data + 0x24, &g_a.data24, 4);
          void* nx = g_a.next ? (void*)RVA(g_a.next) : nullptr;
          const ExitArgs x{g_a.next, g_a.data24};
          ms<V3>(0x13f2670)(g_D, nx, g_data);
          PerchLocalOnExit(p.d, x, pw);
          ms<V3>(0x13efbc0)(g_S, nx, g_data);
          PerchOnExit(p.s, x, pw);
          break;
        }
      }
      steps++;
      if (!compareStep(p, i, step, ro, rp)) okCase = false, bad++;
    }
  }
  std::printf("perch states: %ld cases, %ld steps (enter %ld/%ld, frame %ld, frame B %ld, pre-update %ld, local "
              "frame %ld, local B %ld, camera %ld, line %ld, check %ld with %ld taken, done %ld, message %ld, exits %ld), %ld "
              "mismatches\n",
              n, steps, perchSteps[0], perchSteps[1], perchSteps[2], perchSteps[3], perchSteps[4], perchSteps[5],
              perchSteps[6], perchSteps[7], perchSteps[8], checks, taken, perchSteps[10], perchSteps[12], perchSteps[11], bad);
  return bad;
}

long runTransitions(long n, uint64_t seed) {
  Rng r(seed);
  long bad = 0, idleTaken = 0, perchTaken = 0, requests = 0, floors = 0, walls = 0, clears = 0;
  PT pt;
  for (long i = 0; i < n && bad < 10; ++i) {
    TAns& t = g_t;
    t.trkObj = r.chance(70), t.trkReady = r.chance(30), t.combat = r.chance(20), t.stealthObj = r.chance(80);
    t.mode = r.chance(70) ? 0 : int32_t(r.next() % 3);
    t.curveEnt = r.chance(70), t.curveXform = r.chance(85), t.curveKind = r.chance(70);
    t.closest = r.v(10.0f), t.tangent = r.unit(), t.curveRot = r.rot();
    t.portal = r.chance(50), t.portal4 = r.chance(50);
    for (uint8_t& a : t.tm) a = r.chance(50);
    t.blocked = r.chance(10), t.checker = r.chance(80), t.clear = r.chance(70), t.src = r.chance(85);
    t.action[0] = r.chance(80), t.action[1] = r.chance(80), t.pressed = r.chance(30), t.held = r.chance(30);
    t.customIk = r.chance(50), t.customIkVal = r.f(2.0f), t.contact = uint32_t(r.next());
    t.fillEnt = r.chance(60), t.fillPlat = r.chance(60), t.fillMat = r.xform(40.0f), t.fillRes = uint32_t(r.next());
    t.smAns = r.chance(70);
    t.ckActive = r.chance(70) ? 5 : int(r.next() % 5);
    t.mover = r.chance(90), t.hit = r.chance(50), t.moverUp = r.unit(), t.pos = r.v(50.0f);
    t.filter6 = r.chance(50) ? 0xffff : uint16_t(r.next());
    t.issued = uint32_t(r.next());
    std::memset(g_tm + 8, 0, sizeof g_tm - 8);
    set_ptr(g_tm, 0x10, g_actor);
    set_ptr(g_tm, 0x48, g_tm48);
    set_ptr(g_tm48, 0x50, t.src ? g_src : nullptr);
    set_ptr(g_tm, 0x50, g_sm);
    set_ptr(g_tm, 0x658, g_cache);
    std::memset(g_cache, 0, sizeof g_cache);
    set_ptr(g_cache, 0xf8, g_mover);
    set_ptr(g_cache, 0xd8, g_combatobj);
    set_ptr(g_cache, 0x250, t.trkObj ? g_trk : nullptr);
    set_ptr(g_cache, 0x258, g_portalobj);
    *(int32_t*)(g_stealth + 0x68) = t.mode;
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    PerchTransInput in;
    in.f7c4 = r.chance(80) ? uint32_t(r.next()) & ~0x40u : uint32_t(r.next());
    in.f7ff = uint8_t(r.next());
    in.normal = r.chance(30) ? Vec3{r.uni(-0.2f, 0.2f), r.chance(50) ? 1.0f : -1.0f, r.uni(-0.2f, 0.2f)} : r.unit();
    in.normal2 = r.unit();
    in.pos = r.v(50.0f);
    std::memcpy(g_tm + 0x7c4, &in.f7c4, 4);
    g_tm[0x7ff] = in.f7ff;
    std::memcpy(g_tm + 0x6f0, &in.normal, 12);
    std::memcpy(g_tm + 0x700, &in.normal2, 12);
    std::memcpy(g_tm + 0x710, &in.pos, 12);
    static uint32_t handle;
    handle = uint32_t(r.next());
    const uint32_t* entity = r.chance(50) ? nullptr : &handle;
    bool ok = true;

    // 0x1137db0
    {
      g_olog.calls.clear(), g_plog.calls.clear();
      uint8_t ow[2] = {7, 7};
      ms<MSABI void (*)(void*, const uint32_t*, uint8_t*, uint8_t*)>(0x1137db0)(g_tm + 0x6e0, entity, ow, ow + 1);
      bool pw, pf;
      PerchSurface(in, entity, &pw, &pf, pt);
      walls += pw, floors += pf;
      if (ow[0] != pw || ow[1] != pf || !(g_olog.calls == g_plog.calls)) {
        std::fprintf(stderr, "surface case %ld: orig %d %d port %d %d\n", i, ow[0], ow[1], pw, pf);
        report("0x1137db0", i, 0, g_olog, g_plog);
        ok = false;
      }
    }
    // +0x570
    {
      set_ptr(g_cache, 0x120, g_stealth);
      t.stealthObj = true;
      g_olog.calls.clear(), g_plog.calls.clear();
      g_ttm = 0, pt.n = 0;
      const float tis = r.chance(10) ? 8.0f : r.chance(40) ? r.uni(7.5f, 12.0f) : r.time(10.0f);
      const bool aim = r.chance(50);
      const bool ro = ms<MSABI bool (*)(void*, float, const uint32_t*, uint64_t)>(0x11257f0)(g_tm, tis, entity, aim);
      const bool rp = TransitionPerchIdle(in, tis, entity, aim, pt);
      idleTaken += rp;
      if (ro != rp || !(g_olog.calls == g_plog.calls)) {
        std::fprintf(stderr, "+0x570 case %ld: orig %d port %d\n", i, ro, rp);
        report("+0x570", i, 1, g_olog, g_plog);
        ok = false;
      }
    }
    // +0x590
    {
      t.stealthObj = r.chance(80);
      set_ptr(g_cache, 0x120, t.stealthObj ? g_stealth : nullptr);
      g_olog.calls.clear(), g_plog.calls.clear();
      std::memset(g_req, 0xcd, sizeof g_req);
      pt.last = PerchRequest{};
      const bool now = r.chance(50), alt = r.chance(30);
      const uint32_t flags = uint32_t(r.next() % 4);
      const bool ro = ms<MSABI bool (*)(void*, uint64_t, uint64_t, uint64_t)>(0x1125d20)(g_tm, now, alt, flags);
      const bool rp = TransitionPerch(in, now, alt, flags, pt);
      perchTaken += rp;
      bool req = false;
      for (const Call& c : g_olog.calls) req |= c.kind == kRequest;
      if (ro != rp || !(g_olog.calls == g_plog.calls)) {
        std::fprintf(stderr, "+0x590 case %ld: orig %d port %d\n", i, ro, rp);
        report("+0x590", i, 2, g_olog, g_plog);
        ok = false;
      } else if (req) {
        requests++;
        const PerchRequest& q = pt.last;
        ok &= bytes_eq(g_req + 0x24, &q.b.entity, 4, "request entity", i, 2);
        ok &= bytes_eq(g_req + 0x2c, &q.b.dir, 12, "request dir", i, 2);
        ok &= bytes_eq(g_req + 0x38, &q.b.point, 12, "request point", i, 2);
        ok &= bytes_eq(g_req + 0x50, &q.b.f50, 4, "request +0x50", i, 2);
        ok &= bytes_eq(g_req + 0x54, &q.type, 1, "request type", i, 2);
        const uint8_t bits = g_req[0x56] & 3;
        ok &= bytes_eq(&bits, &q.bits, 1, "request bits", i, 2);
      }
    }
    // checker
    {
      g_olog.calls.clear(), g_plog.calls.clear();
      for (size_t k = 0; k < sizeof g_checker; ++k) g_checker[k] = uint8_t(r.next());
      set_ptr(g_checker, 0x10, g_actor);
      if (r.chance(30)) *(uint16_t*)(g_checker + 0x48) = 0xffff;
      if (r.chance(10)) *(uint16_t*)(g_checker + 0x4a) = 0;
      std::memcpy(g_moverstd + 0x60c, &t.moverUp, 12);
      ClearanceChecker pc;
      std::memcpy(&pc, g_checker, sizeof pc);
      ms<MSABI void (*)(void*)>(0x13f1700)(g_checker);
      ClearanceUpdate(pc, pt);
      clears += pc.clear;
      if (!(g_olog.calls == g_plog.calls)) {
        report("checker", i, 3, g_olog, g_plog);
        ok = false;
      }
      ok &= bytes_eq(g_checker + 0x48, (const uint8_t*)&pc + 0x48, 8, "checker", i, 3);
    }
    if (!ok) bad++;
  }
  std::printf("perch transitions: %ld cases (surface: %ld walls, %ld floors; +0x570 %ld taken; +0x590 %ld taken, "
              "%ld requests; checker %ld clear), %ld mismatches\n",
              n, walls, floors, idleTaken, perchTaken, requests, clears, bad);
  return bad;
}

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 100000;
  const uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  const long bad = runStates(n, seed) + runTransitions(n, seed + 1);
  std::printf("%ld cases, %ld mismatches\n", 2 * n, bad);
  return bad ? 1 : 0;
}
