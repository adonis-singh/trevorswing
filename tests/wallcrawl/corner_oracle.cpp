// Oracle test of port/wallcrawl/corner.cpp: runs the original HeroStateWallCrawlCorner (OnEnter 0x13dd150 with
// setup 0x13dd8e0, OnExit 0x13dd320 with mover restore 0x13de9f0, batch A 0x13dd4f0 with motion 0x13deea0, batch
// B 0x13dd710, done 0x13dd820 with vf16 0x13dd460) and HeroStateWallCrawlCornerLocal (OnEnter 0x13df780,
// CheckTransitions 0x13df990, batch A 0x13dfba0 with the speed curve 0x13e9420 and its evaluator 0x3504750,
// OnExit 0x13df890) from Spider-Man2.exe (mapped at 0x140000000) with the math leaves real and every engine call
// patched to a recorder that answers from the step's answers; the curve's key container is a fixed array. The port
// answers from the same answers. Each case runs both OnEnters, up to four frames (driver batch A, batch A,
// sometimes batch B, CheckTransitions), sometimes done, and both OnExits on the same objects. Compared after
// every step: the return value, the ordered call logs with their arguments, the shared state +0x100..+0x298, the
// driver's +0x200..+0x208 and the mover, graph, camera, ground processor, tracker and audio bytes. Then 0x13e9420
// alone on random stick magnitudes. Needs the game files.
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
#include "msm2/wallcrawl_corner.h"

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
    if (chance(5)) return v(1.0f);
    if (chance(25)) {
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
  bool actorX, x5f;
  Mat4 A;
  Mat4 E, I;  // the base's entity matrix and inverse, written by the base OnEnter and refresh
  float v33, v0d, speedVar;
  int32_t attitude;
  bool clip, reqClip;
  float evEnd, evBlend, evGround, clipLen;
  RootMotion rmClip;
  Mat4 bone;
  bool graph, mover, ground, body, track, audio, macroObj, crawlBit, audioFlag, cam, next, nextCrawl;
  float animTime, animLen;
  RootMotion fr;
  bool inst;
  uint8_t instFlag;
  float instLen, instPhase;
  bool zip, jump;
  float mag, full;
  bool tm2a8, tmc8, tm70, tm68, tm538, tm530;
};

#define KINDS(X)                                                                                              \
  X(BaseEnter) X(BaseExit) X(Refresh) X(GraphGet) X(ClipId) X(ClipVar) X(Event) X(ClipRm) X(Bone) X(ClipRel)  \
  X(Comp) X(GraphVar) X(GraphReq) X(Restart) X(IsA) X(MoverRel) X(MoverUp) X(MoverFacing) X(BodyExit)         \
  X(AudioOff) X(AnimTime) X(AnimLen) X(CrawlBit) X(LandAudio) X(LandAudio2) X(MoverStop) X(MoverMove)           \
  X(HmmFacing) X(Leave) X(Inst) X(DrvEnter) X(CamCb) X(Tm2a8) X(TmC8) X(Tm70) X(Tm68) X(Tm538) X(Tm530)        \
  X(Pressed) X(Layer) X(Rate) X(CamF7d) X(CamF7b) X(TmWindow) X(DrvExit)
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

constexpr uint32_t kGroundCls = 0xb6a8850, kBodyCls = 0xb6a8a60, kTrackCls = 0xb1f4bb0;
constexpr uint32_t kReqId = 0xc2c2, kClipIdV = 0xc1c1, kToken = 0x7a7a;

// ---- original-side objects ----------------------------------------------------------------------------------

constexpr size_t kEnt = offsetof(CornerShared, base) + offsetof(CrawlShared, ent);
constexpr size_t kInv = offsetof(CornerShared, base) + offsetof(CrawlShared, inv);

alignas(16) uint8_t g_S[0x298];
alignas(16) uint8_t g_D[0x208];
alignas(16) uint8_t g_data[0xa0];
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_xform[0x80];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_graph[0x600];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_moverObj[0x10];
alignas(16) uint8_t g_hmm[0x10];
alignas(16) uint8_t g_cam[0x400];
alignas(16) uint8_t g_ground[0x800];
alignas(16) uint8_t g_body[0x10];
alignas(16) uint8_t g_track[0x60];
alignas(16) uint8_t g_audio[0xa0];
alignas(16) uint8_t g_macro[0x10];
alignas(16) uint8_t g_attitude[0x60];
alignas(16) uint8_t g_tm[0x800];
alignas(16) uint8_t g_buttons[0x10];
alignas(16) uint8_t g_inputSrc[0x10];
alignas(16) uint8_t g_layer[0x30];
alignas(16) uint8_t g_next[0x10];
alignas(16) uint8_t g_clip[0x440];
alignas(16) uint8_t g_inst[0x410];
void* g_svt[0x28];
void* g_tmvt[0xb0];
void* g_macrovt[0x10];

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
MSABI void o_graphget(uint8_t* g, float* out, uint32_t hash, uint64_t mode) {
  if (g != g_graph + 0x70 || *out != 0.0f) std::abort();
  g_olog.add(kGraphGet, W(hash, b8(mode)));
  *out = hash == 0x33655333 ? g_a.v33 : hash == 0x0deb9e3f ? g_a.v0d : hash == 0x16753237 ? g_a.speedVar : NAN;
}
MSABI uint32_t* o_clipid(void* g, uint32_t* out, uint32_t anim, uint64_t r9) {
  if (g != g_graph) std::abort();
  g_olog.add(kClipId, W(anim, b8(r9)));
  *out = g_a.clip ? kClipIdV : 0;
  return out;
}
MSABI void* o_clipent(void* table, uint32_t h) {
  if (table != (void*)RVA(0xba9da60)) std::abort();
  if (h == kClipIdV || h == kReqId) return g_clip;
  if (h != 0) std::abort();
  return nullptr;
}
MSABI void o_clipvar(void* clip, float v, uint32_t hash) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipVar, W(fb(v), hash));
}
MSABI float o_event(void* actor, void* clip, uint32_t ev) {
  if (actor != g_actor || clip != g_clip) std::abort();
  g_olog.add(kEvent, W(ev));
  if (ev == 0x3bff28c9) return g_a.evEnd;
  if (ev == 0xbbdfd32d) return g_a.evBlend;
  if (ev == 0x7dcdc7db) return g_a.evGround;
  std::abort();
}
MSABI RootMotion* o_cliprm(void* clip, RootMotion* out, float t0, float t1, uint64_t s20) {
  if (clip != g_clip) std::abort();
  g_olog.add(kClipRm, W(fb(t0), fb(t1), b8(s20)));
  *out = g_a.rmClip;
  return out;
}
MSABI uint64_t o_token() { return kToken; }
MSABI Mat4* o_bone(void* clip, Mat4* out, void* actor, float t, uint32_t hash, uint64_t token) {
  if (clip != g_clip || (actor && actor != g_xform)) std::abort();
  g_olog.add(kBone, W(b32(actor != nullptr), fb(t), hash, b32(token == kToken)));
  *out = g_a.bone;
  return out;
}
MSABI void o_cliprel(void* g, uint32_t id) {
  if (g != g_graph) std::abort();
  g_olog.add(kClipRel, W(id));
}
MSABI void* o_comp(uint8_t* list, void* cls) {
  bool hi = *(uint16_t*)(g_actor + 0x88) > 0;
  if (list != g_actor + (hi ? 0x80 : 0x58)) std::abort();
  const uint32_t c = uint32_t((uint64_t)cls - g_exe.base);
  g_olog.add(kComp, W(c));
  if (c == kGroundCls) return g_a.ground ? g_ground : nullptr;
  if (c == kBodyCls) return g_a.body ? g_body : nullptr;
  if (c == kTrackCls) return g_a.track ? g_track : nullptr;
  std::abort();
}
MSABI void o_graphvar(void* g, uint32_t hash, float v) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphVar, W(hash, fb(v)));
}
MSABI uint32_t* o_graphreq(void* g, uint32_t* out, uint32_t anim, uint64_t r9, float s20, uint64_t s28) {
  if (g != g_graph) std::abort();
  g_olog.add(kGraphReq, W(anim, b32(r9), fb(s20), b32(s28)));
  *out = g_a.reqClip ? kReqId : 0;
  return out;
}
MSABI void o_restart(void* g, uint64_t a) {
  if (g != g_graph) std::abort();
  g_olog.add(kRestart, W(b8(a)));
}
MSABI bool o_isa(void* st, void* cls) {
  if (st != g_next || cls != (void*)RVA(0xb259ed0)) std::abort();
  g_olog.add(kIsA);
  return g_a.nextCrawl;
}
MSABI void* o_moverobj(void* m) {
  if (m != g_mover) std::abort();
  return g_moverObj;
}
MSABI void o_moverrel(void* o, uint64_t a) {
  if (o != g_moverObj) std::abort();
  g_olog.add(kMoverRel, W(b8(a)));
}
MSABI void o_moverup(uint8_t* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_olog.add(kMoverUp, W(*up));
}
MSABI void o_moverfacing(void* m, const Vec3* f) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverFacing, W(*f));
}
MSABI void o_bodyexit(void* c) {
  if (c != g_body) std::abort();
  g_olog.add(kBodyExit);
}
MSABI void o_audiooff(void* a, uint32_t hash, uint64_t r8) {
  if (a != g_audio) std::abort();
  g_olog.add(kAudioOff, W(hash, b8(r8)));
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
MSABI bool o_macro(void* o, uint32_t f) {
  if (o != g_macro) std::abort();
  g_olog.add(kCrawlBit, W(f));
  return g_a.crawlBit;
}
MSABI void o_landaudio(void* a, uint32_t hash, uint64_t r8, uint64_t r9, uint64_t s20, float s28, float s30,
                       uint64_t s38) {
  if (a != g_audio) std::abort();
  g_olog.add(kLandAudio, W(hash, b8(r8), b8(r9), b8(s20), fb(s28), fb(s30), b32(s38)));
}
MSABI void o_landaudio2(void* a) {
  if (a != g_audio) std::abort();
  g_olog.add(kLandAudio2);
}
MSABI void o_moverstop(void* m) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverStop);
}
MSABI void o_movermove(void* m, const Vec3* d, const Mat3* r) {
  if (m != g_mover) std::abort();
  g_olog.add(kMoverMove, W(*d, *r));
}
MSABI void o_hmmfacing(void* hmm, const Vec3* f, uint64_t a) {
  if (hmm != g_hmm) std::abort();
  g_olog.add(kHmmFacing, W(*f, b8(a)));
}
MSABI void o_leave(void* actor, uint64_t a, uint64_t b) {
  if (actor != g_actor) std::abort();
  g_olog.add(kLeave, W(b8(a), b8(b)));
}
MSABI void* o_inst(void* g, uint32_t anim) {
  if (g != g_graph) std::abort();
  g_olog.add(kInst, W(anim));
  return g_a.inst ? g_inst : nullptr;
}
MSABI void o_drvEnter(void* d, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvEnter);
}
MSABI void o_camcb(void* d, const uint8_t* info) {
  if (d != g_D) std::abort();
  uint64_t fn, key, own;
  std::memcpy(&fn, info, 8);
  std::memcpy(&key, info + 0x18, 8);
  std::memcpy(&own, (void*)RVA(0xba5b4d0), 8);
  g_olog.add(kCamCb, W(b32(fn - g_exe.base), b32(key == own), *(const uint32_t*)(info + 0x28)));
}
MSABI void* o_shared(void* d) {
  if (d != g_D) std::abort();
  return g_S;
}
MSABI bool o_tm2a8(void* tm, uint64_t dl, uint64_t r8, uint64_t r9, uint64_t s20, float s28) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm2a8, W(b8(dl), b32(r8), b8(r9), b32(s20), fb(s28)));
  return g_a.tm2a8;
}
MSABI bool o_tmc8(void* tm, float x, uint64_t r8, uint64_t r9) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmC8, W(fb(x), b8(r8), b8(r9)));
  return g_a.tmc8;
}
MSABI bool o_tm70(void* tm, uint64_t dl, uint64_t r8, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30,
                  uint64_t s38, float s40, uint64_t s48, uint64_t s50, float s58) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm70, W(b8(dl), b8(r8), b8(r9), b8(s20), b32(s28), b32(s30), b32(s38), fb(s40), b8(s48), b32(s50),
                      fb(s58)));
  return g_a.tm70;
}
MSABI bool o_tm68(void* tm, uint64_t dl, uint64_t r8, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30,
                  float s38, uint64_t s40, uint64_t s48, uint64_t s50, uint64_t s58, float s60, uint64_t s68) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm68, W(b8(dl), b8(r8), b8(r9), b8(s20), b32(s28), b32(s30), fb(s38), b8(s40), b8(s48), b8(s50),
                      b8(s58), fb(s60), b8(s68)));
  return g_a.tm68;
}
MSABI bool o_tm538(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm538, W(b8(a), b8(b)));
  return g_a.tm538;
}
MSABI bool o_tm530(void* tm, float x, uint64_t r8, uint64_t r9, uint64_t s20, uint64_t s28, uint64_t s30) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm530, W(fb(x), b8(r8), b8(r9), b32(s20), b8(s28), b8(s30)));
  return g_a.tm530;
}
MSABI bool o_pressed(void* b, uint32_t hash, float x, uint64_t r9, uint64_t s20) {
  if (b != g_buttons) std::abort();
  g_olog.add(kPressed, W(hash, fb(x), b8(r9), b8(s20)));
  return hash == 0x5f911068 ? g_a.zip : hash == 0xd69724b0 ? g_a.jump : (std::abort(), false);
}
MSABI void* o_layer(void* src) {
  if (src != g_inputSrc) std::abort();
  g_olog.add(kLayer);
  return g_layer;
}
MSABI void o_rate(void* g, float x, uint64_t r8) {
  if (g != g_graph) std::abort();
  g_olog.add(kRate, W(fb(x), b8(r8)));
}
MSABI void o_camf7d(uint8_t* c, float x1, float x2, float x3) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7d, W(fb(x1), fb(x2), fb(x3)));
}
MSABI void o_camf7b(uint8_t* c, uint64_t a) {
  if (c != g_cam + 0x3a8) std::abort();
  g_olog.add(kCamF7b, W(b8(a)));
}
MSABI void o_tmwindow(void* tm, float a, float b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmWindow, W(fb(a), fb(b)));
}
MSABI void o_drvExit(void* d, void* next, void* data) {
  if (d != g_D || data != g_data) std::abort();
  g_olog.add(kDrvExit, W(b32(next != nullptr)));
}

// The speed curve's key container (0x376ec30 and friends): a count at +0x28 and 0x28-byte keys, x at +0x20 and
// y at +0x24, here in a fixed array.
alignas(16) uint8_t g_keys[8][0x28];
MSABI void* o_curvenew(uint8_t* c) {
  std::memset(c, 0, 0x38);
  return c;
}
MSABI bool o_curveclear(uint8_t* c) {
  *(uint32_t*)(c + 0x28) = 0;
  return true;
}
MSABI uint32_t o_curveadd(uint8_t* c) {
  uint32_t& n = *(uint32_t*)(c + 0x28);
  if (n >= 8) std::abort();
  std::memset(g_keys[n], 0, 0x28);
  return n++;
}
MSABI uint8_t* o_curvekey(uint8_t* c, uint32_t i) {
  if (i >= *(uint32_t*)(c + 0x28)) std::abort();
  return g_keys[i];
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // OnEnter 0x13dd150
      {0x13dd166, (void*)&o_baseEnter}, {0x13dd1ae, (void*)&o_comp}, {0x13dd1b9, (void*)&o_comp},
      {0x13dd1e0, (void*)&o_graphvar}, {0x13dd20e, (void*)&o_graphget}, {0x13dd259, (void*)&o_graphreq},
      {0x13dd267, (void*)&o_clipent}, {0x13dd287, (void*)&o_event}, {0x13dd2b4, (void*)&o_event},
      // setup 0x13dd8e0
      {0x13ddc80, (void*)&o_graphget}, {0x13ddcab, (void*)&o_graphget}, {0x13de12f, (void*)&o_clipid},
      {0x13de13d, (void*)&o_clipent}, {0x13de160, (void*)&o_clipvar}, {0x13de172, (void*)&o_event},
      {0x13de19e, (void*)&o_cliprm}, {0x13de1b8, (void*)&o_token}, {0x13de1db, (void*)&o_bone},
      {0x13de4a6, (void*)&o_event}, {0x13de986, (void*)&o_cliprel},
      // OnExit 0x13dd320, mover restore 0x13de9f0
      {0x13dd359, (void*)&o_restart}, {0x13dd36a, (void*)&o_graphvar}, {0x13dd37e, (void*)&o_isa},
      {0x13dd3ae, (void*)&o_comp}, {0x13dd3b9, (void*)&o_comp}, {0x13dd3e3, (void*)&o_comp},
      {0x13dd3ee, (void*)&o_comp}, {0x13dd3fb, (void*)&o_bodyexit}, {0x13dd428, (void*)&o_audiooff},
      {0x13dd438, (void*)&o_audiooff}, {0x13dd45a, (void*)&o_baseExit}, {0x13dea38, (void*)&o_moverobj},
      {0x13dea42, (void*)&o_moverrel}, {0x13dea88, (void*)&o_moverup}, {0x13deaa9, (void*)&o_moverfacing},
      {0x13deaee, (void*)&o_moverup},
      // batch A 0x13dd4f0, motion 0x13deea0
      {0x13dd5a8, (void*)&o_animtime}, {0x13dd628, (void*)&o_landaudio}, {0x13dd655, (void*)&o_landaudio},
      {0x13dd65d, (void*)&o_landaudio2}, {0x13dd671, (void*)&o_moverstop}, {0x13dd6ba, (void*)&o_graphvar},
      {0x13df058, (void*)&o_animtime}, {0x13df066, (void*)&o_animlen}, {0x13df55d, (void*)&o_moverup},
      {0x13df582, (void*)&o_movermove}, {0x13df591, (void*)&o_hmmfacing},
      // batch B 0x13dd710, done 0x13dd820, vf16 0x13dd460
      {0x13dd78b, (void*)&o_leave}, {0x13dd84a, (void*)&o_inst}, {0x13dd475, (void*)&o_inst},
      // Local OnEnter 0x13df780
      {0x13df790, (void*)&o_drvEnter}, {0x13df7e3, (void*)&o_graphget}, {0x13df812, (void*)&o_comp},
      {0x13df81d, (void*)&o_comp}, {0x13df87b, (void*)&o_camcb},
      // Local CheckTransitions 0x13df990, batch A 0x13dfba0 (buttons 0x13dc7c0 / 0x13dc7f0)
      {0x13df9b4, (void*)&o_shared}, {0x13dfcad, (void*)&o_shared}, {0x13dc7e4, (void*)&o_pressed},
      {0x13dc814, (void*)&o_pressed}, {0x13dfc64, (void*)&o_layer}, {0x13dfcd9, (void*)&o_rate},
      // speed curve 0x13e9420 and its evaluator 0x3504750
      {0x13e9498, (void*)&o_curvenew}, {0x13e94a8, (void*)&o_curveclear}, {0x13e962f, (void*)&stub_void},
      {0x13e9639, (void*)&stub_void}, {0x3504785, (void*)&o_curvekey}, {0x35047a5, (void*)&o_curvekey},
      {0x35047dc, (void*)&o_curvekey},
      // Local OnExit 0x13df890
      {0x13df8c7, (void*)&o_comp}, {0x13df8d2, (void*)&o_comp}, {0x13df917, (void*)&o_camf7d},
      {0x13df928, (void*)&o_camf7b}, {0x13df95c, (void*)&o_tmwindow}, {0x13df97f, (void*)&o_drvExit},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  for (uint64_t s : {0x13e94b3, 0x13e94fb, 0x13e9543, 0x13e958b, 0x13e95d3}) patch_call(s, (void*)&o_curveadd);
  for (uint64_t s : {0x13e94c7, 0x13e94e1, 0x13e950a, 0x13e9529, 0x13e9552, 0x13e9571, 0x13e959a, 0x13e95b9,
                     0x13e95e2, 0x13e95ff})
    patch_call(s, (void*)&o_curvekey);

  std::memcpy(g_svt, (void*)RVA(0x5468838), sizeof g_svt);
  if (g_svt[0x80 / 8] != (void*)RVA(0x13dd460)) std::abort();
  g_svt[0xa0 / 8] = (void*)&o_refresh;
  g_tmvt[0x2a8 / 8] = (void*)&o_tm2a8;
  g_tmvt[0xc8 / 8] = (void*)&o_tmc8;
  g_tmvt[0x70 / 8] = (void*)&o_tm70;
  g_tmvt[0x68 / 8] = (void*)&o_tm68;
  g_tmvt[0x538 / 8] = (void*)&o_tm538;
  g_tmvt[0x530 / 8] = (void*)&o_tm530;
  g_macrovt[0x60 / 8] = (void*)&o_macro;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = g_buttons, std::memcpy(g_tm + 0x60, &p, 8);
  p = g_macrovt, std::memcpy(g_macro, &p, 8);
  p = g_attitude, std::memcpy(g_cache + 0x2a8, &p, 8);
  p = g_inputSrc, std::memcpy(g_cache + 0x80, &p, 8);
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  float init = FloatFromBits(0xc9800000);
  for (int i = 0; i < 3; i++) std::memcpy((void*)RVA(0xac3cc60 + 4 * i), &init, 4);
}

void set_ptr(uint8_t* base, size_t off, const void* v) { std::memcpy(base + off, &v, 8); }

uint32_t g_relId;

void apply(const Ans& a) {
  std::memcpy(g_xform, &a.A, 0x40);
  g_xform[0x5f] = a.x5f;
  set_ptr(g_actor, 0, a.actorX ? g_xform : nullptr);
  set_ptr(g_cache, 0x50, a.graph ? g_graph : nullptr);
  set_ptr(g_cache, 0xa8, a.macroObj ? g_macro : nullptr);
  set_ptr(g_cache, 0xf0, g_hmm);
  set_ptr(g_cache, 0xf8, a.mover ? g_mover : nullptr);
  set_ptr(g_cache, 0x108, a.cam ? g_cam : nullptr);
  set_ptr(g_cache, 0x318, a.audio ? g_audio : nullptr);
  std::memcpy(g_attitude + 0x50, &a.attitude, 4);
  *(uint8_t*)RVA(0x99e6ed4) = a.audioFlag;
  std::memcpy(g_clip + 0x400, &a.clipLen, 4);
  std::memcpy(g_clip + 0x42c, &g_relId, 4);
  std::memcpy(g_graph + 0x5b0, &a.fr, sizeof a.fr);
  g_inst[7] = a.instFlag;
  std::memcpy(g_inst + 0x400, &a.instLen, 4);
  std::memcpy(g_inst + 0x3f4, &a.instPhase, 4);
  std::memcpy(g_tm + 0x7d4, &a.mag, 4);
  std::memcpy(g_layer + 0x20, &a.full, 4);
  g_olog = Log{};
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct PortWorld : CornerWorld {
  Log log;
  const Ans& a;
  CornerShared& s;
  uint8_t *mover, *graph, *cam, *ground, *track, *audio;
  PortWorld(const Ans& a_, CornerShared& s_, uint8_t* m, uint8_t* g, uint8_t* c, uint8_t* gr, uint8_t* t,
            uint8_t* au)
      : a(a_), s(s_), mover(m), graph(g), cam(c), ground(gr), track(t), audio(au) {}
  uint32_t& u32(uint8_t* b, size_t off) { return *(uint32_t*)(b + off); }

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
  float GraphGet(uint32_t hash, uint8_t mode) override {
    log.add(kGraphGet, W(hash, uint32_t(mode)));
    return hash == 0x33655333 ? a.v33 : hash == 0x0deb9e3f ? a.v0d : hash == 0x16753237 ? a.speedVar : NAN;
  }
  void GraphVar(uint32_t hash, float v) override { log.add(kGraphVar, W(hash, fb(v))); }
  bool AttitudeAlert() override { return a.attitude != 0; }
  bool SelectClip(uint32_t hash) override {
    log.add(kClipId, W(hash, 0u));
    return a.clip;
  }
  void ClipVar(float v) override { log.add(kClipVar, W(fb(v), 0x9ddabf5cu)); }
  float ClipEvent(uint32_t ev) override { return ActorEvent(ev); }
  float ClipLength() override { return a.clipLen; }
  RootMotion ClipRootMotion(float t0, float t1) override {
    log.add(kClipRm, W(fb(t0), fb(t1), 0u));
    return a.rmClip;
  }
  Mat4 ClipBone() override {
    log.add(kBone, W(b32(a.actorX && !a.x5f), fb(0.0f), 0xbc899af4u, 1u));
    return a.bone;
  }
  void ClipRelease() override { log.add(kClipRel, W(g_relId)); }
  void MoverFlags(bool set) override {
    if (set)
      u32(mover, 0x77c) |= 0xa0, u32(mover, 0x154) |= 1;
    else
      u32(mover, 0x77c) &= ~0xa0u, u32(mover, 0x154) &= ~1u;
  }
  void GroundProcOn() override {
    log.add(kComp, W(kGroundCls));
    ground[0x778] = 1;
  }
  void GroundProcOff() override {
    log.add(kComp, W(kGroundCls));
    if (a.ground) ground[0x778] = 0;
  }
  void GraphMode(bool exit) override {
    if (exit)
      u32(graph, 0x74) |= 0x104;
    else
      u32(graph, 0x74) = (u32(graph, 0x74) & ~0x100u) | 4;
  }
  bool GraphRequest(uint32_t anim) override {
    log.add(kGraphReq, W(anim, 0u, fb(-1.0f), 0u));
    return a.reqClip;
  }
  float ActorEvent(uint32_t ev) override {
    log.add(kEvent, W(ev));
    return ev == 0x3bff28c9 ? a.evEnd : ev == 0xbbdfd32d ? a.evBlend : a.evGround;
  }
  bool HasGraph() override { return a.graph; }
  void GraphRestart() override { log.add(kRestart, W(0u)); }
  bool NextIsCrawl() override {
    if (!a.next) return false;
    log.add(kIsA);
    return a.nextCrawl;
  }
  void BodyProcExit() override {
    log.add(kComp, W(kBodyCls));
    if (a.body) log.add(kBodyExit);
  }
  void AudioOff() override {
    if (!a.audio) return;
    u32(audio, 0x98) = 0;
    log.add(kAudioOff, W(0x6c8e2082u, 0u));
    log.add(kAudioOff, W(0x96811de1u, 0u));
  }
  void MoverRelease() override { log.add(kMoverRel, W(1u)); }
  void MoverUp(const Vec3& up) override { log.add(kMoverUp, W(up)); }
  void MoverModes(int32_t m628, int32_t m624) override {
    u32(mover, 0x628) = uint32_t(m628), u32(mover, 0x624) = uint32_t(m624);
  }
  void MoverF104(const Vec3& v) override { std::memcpy(mover + 0x104, &v, 12); }
  void MoverFacing(const Vec3& f) override { log.add(kMoverFacing, W(f)); }
  void MoverMove(const Vec3& d, const Mat3& rot) override { log.add(kMoverMove, W(d, rot)); }
  void HmmFacing(const Vec3& f) override { log.add(kHmmFacing, W(f, 1u)); }
  bool HasMover() override { return a.mover; }
  bool ClipEnded() override {
    log.add(kInst, W(s.anim));
    return !a.inst || (a.instFlag & 1);
  }
  bool ClipInstance(float* len, float* phase) override {
    log.add(kInst, W(s.anim));
    if (!a.inst) return false;
    *len = a.instLen, *phase = a.instPhase;
    return true;
  }
  float AnimTime() override {
    log.add(kAnimTime, W(0u));
    return a.animTime;
  }
  float AnimLength() override {
    log.add(kAnimLen, W(0u));
    return a.animLen;
  }
  RootMotion GraphFrameRoot() override { return a.fr; }
  bool CrawlBit() override {
    if (!a.macroObj) return false;
    log.add(kCrawlBit, W(0x4000u));
    return a.crawlBit;
  }
  void LandAudio() override {
    if (!a.audioFlag || !a.audio) return;
    log.add(kLandAudio, W(0x6c8e2082u, 1u, 1u, 0u, fb(0.45f), fb(0.45f), 0x1b8547c2u));
    log.add(kLandAudio, W(0x96811de1u, 1u, 1u, 0u, fb(0.45f), fb(0.45f), 0xa0d49c6eu));
    log.add(kLandAudio2);
  }
  void MoverStop() override { log.add(kMoverStop); }
  void LeaveCrawl() override { log.add(kLeave, W(0u, 0u)); }
  void DriverOnEnter() override { log.add(kDrvEnter); }
  void Tracker58(bool set) override {
    log.add(kComp, W(kTrackCls));
    if (!a.track) return;
    if (set)
      track[0x58] |= 2;
    else
      track[0x58] &= ~2;
  }
  void CameraCallback() override { log.add(kCamCb, W(0x13e0010u, 1u, 0x10101u)); }
  void CameraExit(bool inside) override {
    if (!a.cam) return;
    log.add(kCamF7d, W(fb(-1.0f), fb(-30.0f), fb(1.5f)));
    log.add(kCamF7b, W(1u));
    if (inside) u32(cam, 0xcc) = 0x3dcccccd;
  }
  void TmWindow() override { log.add(kTmWindow, W(fb(1.0f), fb(0.2f))); }
  void DriverOnExit() override { log.add(kDrvExit, W(b32(a.next))); }
  bool Pressed(uint32_t hash) override {
    log.add(kPressed, W(hash, fb(0.2f), 0u, 0u));
    return hash == 0x5f911068 ? a.zip : a.jump;
  }
  float StickMag() override { return a.mag; }
  float StickFull() override {
    log.add(kLayer);
    return a.full;
  }
  void GraphRate(float r) override { log.add(kRate, W(fb(r), 0u)); }
  bool Tm2a8() override {
    log.add(kTm2a8, W(3u, 0x22u, 0u, 0u, fb(0.2f)));
    return a.tm2a8;
  }
  bool TmC8() override {
    log.add(kTmC8, W(fb(0.2f), 0u, 0u));
    return a.tmc8;
  }
  bool Tm70() override {
    log.add(kTm70, W(1u, 0u, 0u, 0u, 0xccf0abb4u, 0xbc424c14u, 0x6c5e4010u, fb(0.0f), 0u, 0u, fb(0.0f)));
    return a.tm70;
  }
  bool Tm68() override {
    log.add(kTm68, W(0u, 0u, 0u, 0u, 0xffffffffu, 0u, fb(1.0f), 0u, 0u, 0u, 0u, fb(0.0f), 0u));
    return a.tm68;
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

float stick_mag(Rng& r) {
  switch (r.next() % 12) {
    case 0: return r.f(2.0f);
    case 1: {
      const float k[] = {0.04f, 0.25f, FloatFromBits(0x3ed55556), FloatFromBits(0x3f155556), 0.0f, 1.0f};
      return k[r.next() % 6];
    }
    default: return r.uni(0.0f, 1.0f);
  }
}

// Per case: the wall entity and the actor pose the steps keep near.
struct Scene {
  Mat4 E, A;
};

void make_ans(Rng& r, Ans& a, int step, const Scene& sc, const CornerShared& s) {
  a.actorX = !r.chance(5);
  a.x5f = r.chance(20);
  a.A = r.chance(70) ? sc.A : r.xform(50.0f);
  a.E = r.chance(85) ? sc.E : r.chance(30) ? identity() : r.xform(50.0f);
  a.I = r.chance(95) ? InverseAffine(a.E) : r.xform(5.0f);
  a.v33 = r.chance(40) ? 0.0f : r.chance(10) ? -0.0f : r.f(1.0f);
  a.v0d = r.chance(40) ? 0.0f : r.f(1.0f);
  a.speedVar = r.chance(80) ? r.uni(0.0f, 2.0f) : r.f(3.0f);
  a.attitude = r.chance(50) ? 0 : int32_t(r.next());
  a.clip = !r.chance(10);
  a.reqClip = !r.chance(10);
  a.evEnd = event(r), a.evBlend = event(r), a.evGround = event(r);
  a.clipLen = r.time(3.0f);
  a.rmClip = r.rm();
  a.bone = r.xform(2.0f);
  // OnEnter uses the graph, mover and ground processor without a null check; OnExit and batch B test them.
  a.graph = step != 8 || r.chance(80);
  a.mover = (step != 8 && step != 4) || r.chance(80);
  a.ground = step == 0 || r.chance(70);
  a.body = r.chance(60);
  a.track = r.chance(70);
  a.audio = r.chance(70);
  a.macroObj = r.chance(80);
  a.crawlBit = r.chance(50);
  a.audioFlag = r.chance(50);
  a.cam = r.chance(80);
  a.next = r.chance(70);
  a.nextCrawl = r.chance(60);
  switch (r.next() % 8) {
    case 0: a.animTime = s.groundTime; break;
    case 1: a.animTime = s.blendEnd; break;
    default: a.animTime = r.time(2.0f); break;
  }
  a.animLen = r.chance(80) ? r.uni(0.2f, 3.0f) : r.time(3.0f);
  a.fr = r.rm();
  if (r.chance(15)) a.fr.q = {0, 0, 0, 1}, a.fr.t = {0, 0, 0};
  a.inst = r.chance(80);
  a.instFlag = uint8_t(r.next());
  a.instLen = r.time(3.0f), a.instPhase = r.chance(80) ? r.uni(0.0f, 1.0f) : r.f(2.0f);
  a.zip = r.chance(15), a.jump = r.chance(15);
  a.mag = stick_mag(r), a.full = r.chance(85) ? r.uni(0.6f, 1.0f) : stick_mag(r);
  a.tm2a8 = r.chance(30), a.tmc8 = r.chance(30), a.tm70 = r.chance(30), a.tm68 = r.chance(40);
  a.tm538 = r.chance(40), a.tm530 = r.chance(40);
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
using FnSpeed = MSABI float (*)(float, void*);

const char* kSteps[] = {"enter", "localenter", "localbatch", "batcha", "batchb", "check", "done", "localexit",
                        "exit"};

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, steps = 0, roofs = 0, moves = 0, crawlBits = 0, leaves = 0, doneTrue = 0, checkTrue = 0;
  long stepCount[9] = {};
  CornerShared ps;
  CornerLocal pd;
  static uint8_t pMover[sizeof g_mover], pGraph[sizeof g_graph], pCam[sizeof g_cam], pGround[sizeof g_ground],
      pTrack[sizeof g_track], pAudio[sizeof g_audio];
  for (long i = 0; i < n && bad < 10; ++i) {
    for (size_t k = 0; k < sizeof g_S; k++) g_S[k] = uint8_t(r.next());
    for (size_t k = 0; k < sizeof g_D; k++) g_D[k] = uint8_t(r.next());
    for (size_t k = 0x100; k < sizeof g_mover; k += 4) *(uint32_t*)(g_mover + k) = uint32_t(r.next());
    for (size_t k = 0x70; k < 0x80; k += 4) *(uint32_t*)(g_graph + k) = uint32_t(r.next());
    for (size_t k = 0xc0; k < 0xd0; k += 4) *(uint32_t*)(g_cam + k) = uint32_t(r.next());
    for (size_t k = 0x90; k < 0xa0; k += 4) *(uint32_t*)(g_audio + k) = uint32_t(r.next());
    g_ground[0x778] = uint8_t(r.next());
    g_track[0x58] = uint8_t(r.next());
    g_relId = uint32_t(r.next());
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
    g_D[0x25] = 1;
    *(uint16_t*)(g_actor + 0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 4);
    std::memcpy(&ps, g_S, sizeof ps);
    std::memcpy(&pd, g_D, sizeof pd);
    std::memcpy(pMover, g_mover, sizeof pMover);
    std::memcpy(pGraph, g_graph, sizeof pGraph);
    std::memcpy(pCam, g_cam, sizeof pCam);
    std::memcpy(pGround, g_ground, sizeof pGround);
    std::memcpy(pTrack, g_track, sizeof pTrack);
    std::memcpy(pAudio, g_audio, sizeof pAudio);

    // The edge in entity space: a wall point, the wall normal, the next surface's point and normal (often world
    // up through E, a roof top), and a clearance point past the edge.
    Scene sc;
    sc.E = r.chance(30) ? identity() : r.xform(50.0f);
    const Mat4 Ei = InverseAffine(sc.E);
    CornerData d;
    d.entity = uint32_t(r.next());
    d.dir = r.unit();
    d.pos = r.v(5.0f);
    d.point = r.chance(10) ? r.v(50.0f) : Vec3{r.uni(-3, 3), r.uni(-3, 3), r.uni(-3, 3)};
    d.normal = r.unit();
    if (r.chance(40)) {
      const Vec3 up = {Ei.r[1].x, Ei.r[1].y, Ei.r[1].z};
      d.normal = r.chance(70) ? up : Vec3{up.x + r.uni(-0.3f, 0.3f), up.y + r.uni(-0.3f, 0.3f), up.z};
    }
    d.walkPoint = {d.point.x + r.uni(-1, 1), d.point.y + r.uni(-1, 1), d.point.z + r.uni(-1, 1)};
    d.walkNormal = r.unit();
    d.last = r.chance(15) ? d.point : Vec3{d.point.x + r.uni(-2, 2), d.point.y + r.uni(-2, 2), d.point.z + r.uni(-2, 2)};
    d.inside = r.chance(40) ? uint8_t(1 + r.next() % 255) : 0;
    d.turn = r.chance(75) ? 1 : 0;
    std::memset(g_data, 0xcd, sizeof g_data);
    std::memcpy(g_data + 0x24, &d.entity, 4);
    std::memcpy(g_data + 0x2c, &d.dir, 12);
    std::memcpy(g_data + 0x38, &d.pos, 12);
    std::memcpy(g_data + 0x54, &d.point, 12);
    std::memcpy(g_data + 0x60, &d.normal, 12);
    std::memcpy(g_data + 0x6c, &d.walkPoint, 12);
    std::memcpy(g_data + 0x78, &d.walkNormal, 12);
    std::memcpy(g_data + 0x84, &d.last, 12);
    g_data[0x90] = d.inside, g_data[0x91] = d.turn;
    sc.A = r.xform(5.0f);
    const Vec3 wp = d.point;
    sc.A.r[3] = {wp.x * sc.E.r[0].x + wp.y * sc.E.r[1].x + wp.z * sc.E.r[2].x + sc.E.r[3].x + r.uni(-0.5f, 0.5f),
                 wp.x * sc.E.r[0].y + wp.y * sc.E.r[1].y + wp.z * sc.E.r[2].y + sc.E.r[3].y + r.uni(-0.5f, 0.5f),
                 wp.x * sc.E.r[0].z + wp.y * sc.E.r[1].z + wp.z * sc.E.r[2].z + sc.E.r[3].z + r.uni(-0.5f, 0.5f), 1};

    std::vector<int> plan = {0, 1};
    int frames = int(r.next() % 5);
    for (int f = 0; f < frames; f++) {
      plan.push_back(2);
      plan.push_back(3);
      if (r.chance(50)) plan.push_back(4);
      plan.push_back(5);
    }
    if (r.chance(20)) plan.push_back(6);
    if (r.chance(80)) plan.push_back(7), plan.push_back(8);

    for (int st : plan) {
      Ans& a = g_a;
      make_ans(r, a, st, sc, ps);
      apply(a);
      PortWorld pw(a, ps, pMover, pGraph, pCam, pGround, pTrack, pAudio);
      bool o = false, p = false;
      void* arr[2] = {g_S, g_S};
      void* darr[2] = {g_D, g_D};
      const float dt = r.chance(90) ? r.uni(0.005f, 0.05f) : r.f(1.0f);
      switch (st) {
        case 0:
          ((Fn2)RVA(0x13dd150))(g_S, g_data);
          CornerOnEnter(ps, d, pw);
          roofs += ps.roof;
          break;
        case 1:
          ((Fn2)RVA(0x13df780))(g_D, g_data);
          CornerLocalOnEnter(pd, d, pw);
          break;
        case 2:
          ((FnBatch)RVA(0x13dfba0))(darr, 1, dt);
          CornerLocalFrame(pd, ps, pw);
          break;
        case 3:
          ((FnBatch)RVA(0x13dd4f0))(arr, 1, dt);
          CornerFrame(ps, dt, pw);
          break;
        case 4:
          ((FnBatch)RVA(0x13dd710))(arr, 1, dt);
          CornerFrameB(ps, pw);
          break;
        case 5:
          o = ((FnB)RVA(0x13df990))(g_D);
          p = CornerLocalCheckTransitions(ps, pw);
          checkTrue += o;
          break;
        case 6:
          o = ((FnB)RVA(0x13dd820))(g_S);
          p = CornerDone(ps, pw);
          doneTrue += o;
          break;
        case 7:
          ((Fn3)RVA(0x13df890))(g_D, a.next ? g_next : nullptr, g_data);
          CornerLocalOnExit(pd, pw);
          break;
        default:
          ((Fn3)RVA(0x13dd320))(g_S, a.next ? g_next : nullptr, g_data);
          CornerOnExit(ps, pw);
          break;
      }
      steps++;
      stepCount[st]++;
      for (const Call& c : g_olog.calls) {
        moves += c.kind == kMoverMove;
        crawlBits += c.kind == kCrawlBit;
        leaves += c.kind == kLeave;
      }
      std::string why;
      if (o != p) why += " return";
      if (g_olog.calls != pw.log.calls) why += " calls";
      if (std::memcmp(g_S + 0x100, (uint8_t*)&ps + 0x100, sizeof g_S - 0x100)) why += " shared";
      if (std::memcmp(g_D + 0x200, (uint8_t*)&pd + 0x200, 8)) why += " driver";
      if (std::memcmp(g_mover, pMover, sizeof pMover)) why += " mover";
      if (std::memcmp(g_graph, pGraph, 0x100)) why += " graph";
      if (std::memcmp(g_cam, pCam, sizeof pCam)) why += " cam";
      if (std::memcmp(g_ground, pGround, sizeof pGround)) why += " ground";
      if (std::memcmp(g_track, pTrack, sizeof pTrack)) why += " track";
      if (std::memcmp(g_audio, pAudio, sizeof pAudio)) why += " audio";
      if (!why.empty()) {
        bad++;
        std::fprintf(stderr, "case %ld step %s:%s (orig %d port %d)\n", i, kSteps[st], why.c_str(), o, p);
        diff_bytes("shared", g_S, (uint8_t*)&ps, 0x100, sizeof g_S);
        diff_bytes("driver", g_D, (uint8_t*)&pd, 0x200, sizeof g_D);
        diff_bytes("mover", g_mover, pMover, 0, sizeof pMover);
        diff_bytes("graph", g_graph, pGraph, 0, 0x100);
        diff_bytes("cam", g_cam, pCam, 0, sizeof pCam);
        if (why.find("calls") != std::string::npos) {
          dump_log("orig", g_olog);
          dump_log("port", pw.log);
        }
        break;
      }
    }
  }

  long speedBad = 0;
  for (long i = 0; i < n && speedBad < 10; ++i) {
    const float mag = stick_mag(r), full = r.chance(80) ? r.uni(0.0f, 1.0f) : stick_mag(r);
    std::memcpy(g_layer + 0x20, &full, 4);
    const float o = ((FnSpeed)RVA(0x13e9420))(mag, g_layer), p = CornerSpeed(mag, full);
    if (fb(o) != fb(p)) {
      speedBad++;
      std::fprintf(stderr, "speed mag %08x full %08x: orig %08x port %08x\n", fb(mag), fb(full), fb(o), fb(p));
    }
  }

  std::printf("wallcrawl_corner_oracle: %ld cases, %ld steps (enter %ld, driver batch A %ld, batch A %ld, batch B "
              "%ld, check %ld, done %ld, exit %ld), %ld roof entries, %ld mover moves, %ld crawl bit checks, %ld "
              "leaves, %ld done true, %ld check true, %ld mismatches; %ld speed curve checks, %ld mismatches\n",
              n, steps, stepCount[0], stepCount[2], stepCount[3], stepCount[4], stepCount[5], stepCount[6],
              stepCount[8], roofs, moves, crawlBits, leaves, doneTrue, checkTrue, bad, n, speedBad);
  return bad || speedBad ? 1 : 0;
}
