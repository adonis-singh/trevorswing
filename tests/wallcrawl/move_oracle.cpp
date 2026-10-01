// Oracle test of port/wallcrawl: runs the original HeroStateWallCrawlMoveLocal move batch 0x13ee5e0 from
// Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) through a fake driver vtable
// whose vf19/vf27/vf28/vf29/vf31 are the real 0x13eb1f0/0x13eb1e0/0x13ec700/0x13ec820/0x13ed0e0 (with the real
// steer helpers 0x13eec30, 0x13ef150, 0x13edb70, 0x13ed250, 0x13e7c20, 0x13ee820, 0x13ed940 and the math
// leaves), and wallcrawl::Frame on the same random states. Every engine call (platform up, stick,
// stick-at-angle, the +0x118 object's vf+0xb0/vf+0x80/vf+0x120, anim time and layers, clip entities and
// parameters, root motion, facing request, tracker, component lookups, camera vf+0x80, RNG, facing sink, face
// mode, TM bit, actor position, message fields and send) is patched to a recorder that answers from the case;
// the port's MoveWorld answers from the same case. The speed config (vf30) comes from the case. Compared: the
// whole 0x2a8-byte driver, the ordered call logs with their arguments, and the object's +0x80/+0x84. Needs the
// game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallcrawl.h"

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
  *(int*)RVA(0xaabb8b0) = 6;
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  // TLS slot of .data 0xc349cf0 (0): thread-safe static epoch at +0x160, past every guard.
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
  // Unit vector, sometimes close to +-ref.
  Vec3 near(const Vec3& ref) {
    if (!chance(40)) return unit();
    const float s = chance(50) ? 1.0f : -1.0f, e = uni(0.0f, 0.6f);
    Vec3 u = unit();
    Vec3 d{s * ref.x + e * u.x, s * ref.y + e * u.y, s * ref.z + e * u.z};
    float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return l > 1e-3f ? Vec3{d.x / l, d.y / l, d.z / l} : u;
  }
  // Rotation rows (orthonormal), sometimes a sloppy one.
  Mat3 rot() {
    Vec3 a = unit(), b = unit();
    Vec3 c{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    float l = std::sqrt(c.x * c.x + c.y * c.y + c.z * c.z);
    if (l < 1e-3f) return {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    c = {c.x / l, c.y / l, c.z / l};
    Vec3 b2{c.y * a.z - c.z * a.y, c.z * a.x - c.x * a.z, c.x * a.y - c.y * a.x};
    Mat3 m{{a, b2, c}};
    if (chance(5)) m.r[next() % 3] = v(1.5f);
    return m;
  }
};

const Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

Mat4 ToMat4(const Mat3& m, Rng& r) {
  Mat4 o;
  for (int i = 0; i < 3; ++i) o.r[i] = {m.r[i].x, m.r[i].y, m.r[i].z, r.f(1.0f)};
  o.r[3] = {r.f(50.0f), r.f(50.0f), r.f(50.0f), 1.0f};
  return o;
}

// ---- the case: driver, environment and every engine answer --------------------------------------------------

struct Case {
  alignas(16) uint8_t drv[0x2a8];
  MoveEnv env;
  float dt;
  bool hasXform;
  Vec3 up[2];
  Vec3 stickDir[2];
  float stickMag, stickAng;
  bool stickWrites;   // the actor has an input component: the stick writes *mag/*ang
  Vec3 stickAt;
  float objHold;
  Mat4 objXform;
  float animTime;
  Vec3 faceOut;
  bool trackerReady;
  Vec3 trkDir;
  float trkMag;
  Mat4 cam[2];
  uint32_t rnd;
  // batch
  bool animLayer;
  int phaseLayer;  // 0 none, 1 layer 0, 2 layer 0x17
  uint32_t phaseHash;
  Vec3 phaseF;
  bool paramA, paramB;
  float valA, valB;
  bool layer0;
  float l0phase, l0len;
  Quat rootQ[2];
  Vec3 rootT[2];
  Vec3 objPos;
  uint32_t obj80, obj84;
  uint32_t faceMode;
  bool tmBit;
  Vec3 rootMotion;
  bool trkOk;
  Vec3 trkDirOut, trkTarget, trkOffset;
  Vec3 actorPos;
  // phase B
  bool wallEnt;
  Mat4 wallMat;
  float tsm, tis;
  Mat4 view;
  Mat4 bones[7];
  int16_t fade;
  // base motion
  bool compA, compB, input;
  Vec3 facing;
  float polarMag, polarAng;
  // transitions
  uint8_t tmAns[96];  // answer of the k-th transition call
  bool nearEnd, query, tm1138880;
  bool contactComp, contactsNull;
  int32_t nContacts;
  alignas(16) uint8_t contacts[3 * 0x134];
  bool crawlObj, obj15040, target;
  Vec3 targetPos, obj15024;
  bool edgeOwner, edge227, edgeFlip;
  Vec3 edgeP, edgeN;
  uint16_t actor8;
  uint32_t actorC;
  // OnEnter
  uint8_t enterFlags;
  uint32_t enterHandle, handleSalt, l0handle;
  bool entPresent[3];  // anim 0x942cec71, layer 0, the clip picked by the flags
  uint8_t entFlags[3];
  float entLen[3];
  float range[4][2];   // per entity (3 = null): 0x3bff28c9, 0x372bbe14
  bool trkPresent, q1, q2;
  uint8_t trk58;
  // OnExit
  uint32_t next;
  uint8_t nextIsA;  // bit k: IsA of the k-th class base OnExit asks for
  int32_t data24;
  bool trkExit;
  // Idle
  uint8_t idleRetry;
  int32_t actBusy;
  bool flagsObj;
  uint32_t f744, graph48;
  float aimYaw, aimPitch;
  bool idleGate2;  // gate byte at CheckTransitions (the activation reads env.idleGate)
};

Case g_case;

// One engine call: kind and its arguments/results as raw words.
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
enum {
  kUp, kStick, kStickAt, kHold, kObjX, kAnim, kFace, kTrkReady, kTrkSteer, kCam, kRand, kSetFacing,
  kAnimLayer, kPhaseClip, kParam, kLayer0, kRoot, kObjPos, kObjTarget, kFaceMode, kTmBit, kRootMotion,
  kTrkQuery, kActorPos, kMsg, kSend,
  kStateCb, kWallEnt, kTsm, kTis, kSendB, kLook, kView, kBone, kSetFade, kFacingGet, kStickPolar,
  kTm, kNearEnd, kActorQuery, kTm1138880, kPost, kContacts, kTarget, kEdge,
  kDrvEnter, kEnterHandle, kAnimHandle, kLookup, kRange, kActivate, kL0Handle, kActionApply, kObjSetup,
  kStateExit, kIsA, kCamExit, kLookMode, kTrkRelease,
  kDrvActivate, kFlags115, kGraphUpdate, kAimUpdate, kAimYaw, kAimPitch
};
const char* kNames[] = {"PlatformUp", "Stick", "StickAt", "ObjHold", "ObjXform", "AnimTime", "RequestFacing",
                        "TrackerReady", "TrackerSteer", "CameraXform", "Random", "SetFacing", "AnimLayer",
                        "PhaseClip", "ClipParam", "Layer0", "Root", "ObjPos", "ObjTarget", "FaceMode",
                        "TmBit802_6", "RootMotion", "TrackerQuery", "ActorPosition", "MessageField",
                        "SendMessage", "StateCallback", "WallMatrix", "TimeSinceMessage", "TimeInState",
                        "SendPhaseMessage", "SetLook", "ViewXform", "Bone", "SetFade", "Facing", "StickPolar",
                        "Tm", "AnimNearEnd", "ActorQuery", "Tm1138880", "PostEvent", "Contacts",
                        "TargetTransition", "EdgeRecord", "DriverOnEnter", "EnterHandle", "AnimHandle", "Entity",
                        "EntityRange", "AnimActivate", "Layer0Handle", "ActionApply", "ObjSetup",
                        "StateOnExit", "NextIsA", "CameraExit", "LookMode", "TrackerRelease",
                        "DriverActivate", "Flags115cb90", "GraphUpdate", "AimUpdate", "AimYaw", "AimPitch"};

struct Log {
  std::vector<Call> calls;
  int nUp = 0, nStick = 0, nCam = 0, nRoot = 0, nTm = 0;
  void add(int kind, std::vector<uint32_t> w) { calls.push_back({kind, std::move(w)}); }
};
Log g_olog;

// ---- original-side fakes ------------------------------------------------------------------------------------

alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_mover[0x700];
alignas(16) uint8_t g_animobj[0x100];
alignas(16) uint8_t g_faceobj[0xf00];
alignas(16) uint8_t g_trkobj[0x100];      // [cache+0x250]
alignas(16) uint8_t g_crawltrk[0x100];    // WallCrawlTracker component
struct XformObj {
  Mat4 m;
  uint8_t pad[0x100];
};
alignas(16) XformObj g_xformobj;
Mat4& g_xform = g_xformobj.m;
int16_t& xform_fade() { return *(int16_t*)((uint8_t*)&g_xformobj + 0x9c); }
alignas(16) uint8_t g_wallent[0x40];
alignas(16) uint8_t g_lookobj[0x200];     // [cache+0x2c8]
alignas(16) Mat4 g_bonebuf;
void* g_viewvt[0x40];
alignas(16) uint8_t g_compA[0x80], g_compB[0x80], g_input[0x80];
struct FakeView {
  void** vt;
} g_view;
void* g_objvt[0x40];
void* g_camvt[0x40];
struct FakeObj {
  void** vt;
  uint8_t pad[0x100];
};
FakeObj g_obj118, g_camcomp, g_movercomp;
void* g_drvvt[0x40];
alignas(16) uint8_t g_tm[0x800];          // [driver+0x110]
alignas(16) uint8_t g_schema[0x40];       // [driver+0xf8]
alignas(16) uint8_t g_phasecomp[0x100];   // component 0xba9e3a0
alignas(16) uint8_t g_phaseent[0x420];
alignas(16) uint8_t g_l0ent[0x420];
alignas(16) uint8_t g_layerent[0x10];
alignas(16) Vec3 g_actorpos;
uint32_t g_fieldHash[16];
uint8_t g_fieldIdx[16];
int g_nField;
uint32_t& obj_word(size_t off) { return *(uint32_t*)((uint8_t*)&g_obj118 + off); }
void* g_tmvt[0x100];
alignas(16) uint8_t g_contactcomp[0x10];
alignas(16) uint8_t g_crawlobj[0x15050];  // [cache+0x258]
alignas(16) uint8_t g_target[0x20];
alignas(16) uint8_t g_edgeowner[0x10];     // [cache+0x298]
alignas(16) uint8_t g_edgerec[0x230];
uint8_t* g_odrv;
void* const kEntity = (void*)0x5150;
alignas(16) uint8_t g_enterarg[0x60];
alignas(16) uint8_t g_ents[3][0x410];
alignas(16) uint8_t g_actionstate[0x200];
bool g_inEnter, g_inExit;
alignas(16) uint8_t g_flagobj[0x800];
FakeObj g_aim;
void* g_aimvt[0x40];
void* g_idlevt[0x40];
alignas(16) uint8_t g_exitdata[0x40];
bool g_camExit1;
const uint32_t kExitClasses[7] = {0xb259fe0, 0xb25a4e0, 0xb240fb0, 0xb233850, 0xb234b10, 0xb24e450, 0xb251ae0};
bool is_a(uint32_t ci) {
  for (int k = 0; k < 7; ++k)
    if (kExitClasses[k] == ci) return g_case.nextIsA >> k & 1;
  std::abort();
}
uint32_t handle_for(uint32_t hash) { return hash ^ g_case.handleSalt; }
int ent_slot(uint32_t h) {
  if (h == handle_for(0x942cec71)) return 0;
  return h == g_case.l0handle ? 1 : 2;
}
int ent_index(const void* e) {
  if (!e) return 3;
  for (int s = 0; s < 3; ++s)
    if (e == g_ents[s]) return s;
  std::abort();
}

std::vector<uint32_t> stickArgs(const stick::Args& a, bool mag, bool ang) {
  std::vector<uint32_t> w;
  w.push_back(mag), w.push_back(ang), w.push_back(a.realign);
  put(w, a.window), put(w, a.deadzone);
  w.push_back(a.up != nullptr);
  if (a.up) put(w, *a.up);
  w.push_back(a.hashX), w.push_back(a.hashY), w.push_back(a.noOverride), w.push_back(a.snap),
      w.push_back(a.halveAction);
  return w;
}

MSABI Vec3* o_up(Vec3* out, void* actor) {
  if (actor != g_actor) std::abort();
  *out = g_case.up[g_olog.nUp++ & 1];
  g_olog.add(kUp, {});
  return out;
}
MSABI Vec3* o_stick(Vec3* out, void* actor, float* mag, float* ang, uint8_t a5, float a6, float a7,
                    const Vec3* a8, uint32_t a9, uint32_t a10, uint8_t a11, uint8_t a12, uint32_t a13) {
  if (actor != g_actor) std::abort();
  stick::Args a{a5 != 0, a6, a7, a8, a9, a10, a11 != 0, a12 != 0, a13};
  g_olog.add(kStick, stickArgs(a, mag != nullptr, ang != nullptr));
  if (g_case.stickWrites) {
    if (mag) *mag = g_case.stickMag;
    if (ang) *ang = g_case.stickAng;
  }
  *out = g_case.stickDir[g_olog.nStick++ & 1];
  return out;
}
MSABI Vec3* o_stickat(Vec3* out, void* actor, float magf, float ang, uint8_t a5, const Vec3* up, uint8_t a7) {
  if (actor != g_actor || magf != 1.0f || a5 != 1 || a7 != 1) std::abort();
  std::vector<uint32_t> w;
  put(w, ang), put(w, *up);
  g_olog.add(kStickAt, w);
  *out = g_case.stickAt;
  return out;
}
MSABI float o_hold(void* self, float x) {
  if (self != &g_obj118 || x != 0.0f) std::abort();
  g_olog.add(kHold, {});
  return g_case.objHold;
}
MSABI Mat4* o_objx(void* self, Mat4* out) {
  if (self != &g_obj118) std::abort();
  g_olog.add(kObjX, {});
  *out = g_case.objXform;
  return out;
}
MSABI float o_anim(void* obj, int z) {
  if (obj != g_animobj || z != 0) std::abort();
  g_olog.add(kAnim, {});
  return g_case.animTime;
}
MSABI uint64_t o_face(void* obj, Vec3* face, const uint8_t* req) {
  if (obj != g_animobj) std::abort();
  std::vector<uint32_t> w;
  put(w, *face);
  for (int i = 0; i < 0x18; i += 4) w.push_back(*(const uint32_t*)(req + i));
  w.push_back(req[0x18]), w.push_back(req[0x19]), w.push_back(req[0x1a]);
  g_olog.add(kFace, w);
  *face = g_case.faceOut;
  return 1;
}
MSABI bool o_trkready(void* t) {
  if (t != g_trkobj) std::abort();
  g_olog.add(kTrkReady, {});
  return g_case.trackerReady;
}
MSABI void* o_findcomp(void* list, void* ci) {
  const uint64_t c = (uint64_t)ci - g_exe.base;
  if (list != g_actor + 0x58 && list != g_actor + 0x80) std::abort();
  if (c == 0xb1f4bb0)
    return (g_inEnter && !g_case.trkPresent) || (g_inExit && !g_case.trkExit) ? nullptr : g_crawltrk;
  if (c == 0xb220880) return g_lookobj;
  if (c == 0xb21fd70) return &g_camcomp;
  if (c == 0xc22b320) return &g_movercomp;
  if (c == 0xc22ae20) return g_case.compA ? g_compA : nullptr;
  if (c == 0xb1e7120) return g_case.compB ? g_compB : nullptr;
  if (c == 0xc22b880) return g_case.contactComp ? g_contactcomp : nullptr;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)c);
  std::abort();
}
MSABI uint64_t o_trksteer(void* actor, Vec3* dir, float* mag, void* r9, float k, const Vec3* v2f8, const float* ang) {
  if (actor != g_actor || r9 != nullptr) std::abort();
  std::vector<uint32_t> w;
  put(w, *dir), put(w, *mag), put(w, k), put(w, *v2f8), put(w, *ang);
  g_olog.add(kTrkSteer, w);
  *dir = g_case.trkDir;
  *mag = g_case.trkMag;
  return 0;
}
MSABI Mat4* o_cam(void* self, Mat4* out) {
  if (self != &g_camcomp) std::abort();
  g_olog.add(kCam, {});
  *out = g_case.cam[g_olog.nCam++ & 1];
  return out;
}
MSABI uint32_t o_rand() {
  g_olog.add(kRand, {});
  return g_case.rnd;
}
MSABI void o_setfacing(void* obj, const Vec3* v, char c) {
  if (obj != g_faceobj || c != 0) std::abort();
  std::vector<uint32_t> w;
  put(w, *v);
  g_olog.add(kSetFacing, w);
}

MSABI const uint8_t* o_cfg(void*) { return (const uint8_t*)&g_case.env.cfg - 0x20; }
MSABI void* o_animlayer(void* anim, uint32_t h) {
  if (anim != g_animobj) std::abort();
  g_olog.add(kAnimLayer, {h});
  return g_case.animLayer ? g_layerent : nullptr;
}
MSABI void* o_phasecomp(void* list, void* ci) {
  if ((list != g_actor + 0x58 && list != g_actor + 0x80) || (uint64_t)ci - g_exe.base != 0xba9e3a0) std::abort();
  return g_phasecomp;
}
MSABI uint32_t* o_handle(void* list, uint32_t* out, uint32_t layer) {
  if (list != g_phasecomp + 0x70 && list != g_animobj + 0x70) std::abort();
  *out = layer + 0x100;
  return out;
}
MSABI void* o_phaselookup(void* reg, uint32_t h) {
  if ((uint64_t)reg - g_exe.base != 0xba9da60) std::abort();
  const uint32_t layer = h - 0x100;
  if (layer == 0) g_olog.add(kPhaseClip, {});
  return (g_case.phaseLayer == 1 && layer == 0) || (g_case.phaseLayer == 2 && layer == 0x17) ? g_phaseent
                                                                                             : nullptr;
}
MSABI uint64_t o_param(void* ent, float* v, uint32_t hash) {
  if (ent != g_phaseent) std::abort();
  std::vector<uint32_t> w{hash};
  put(w, *v);
  g_olog.add(kParam, w);
  if (hash == 0xf8d44865 && g_case.paramA) *v = g_case.valA;
  if (hash == 0xa1eeb2b6 && g_case.paramB) *v = g_case.valB;
  return 0;
}
MSABI void* o_l0lookup(void* reg, uint32_t h) {
  if ((uint64_t)reg - g_exe.base != 0xba9da60 || h != 0x100) std::abort();
  g_olog.add(kLayer0, {});
  return g_case.layer0 ? g_l0ent : nullptr;
}
MSABI void* o_root(void* anim, void* ent, uint8_t* out, float t0, float t1) {
  if (anim != g_animobj || ent != g_l0ent) std::abort();
  std::vector<uint32_t> w;
  put(w, t0), put(w, t1);
  g_olog.add(kRoot, w);
  const int k = g_olog.nRoot++ & 1;
  std::memcpy(out + 4, &g_case.rootQ[k], 16);
  std::memcpy(out + 0x14, &g_case.rootT[k], 12);
  return out;
}
MSABI Mat4* o_objpos(void* self, Mat4* out, int z) {
  if (self != &g_obj118 || z != 0) std::abort();
  g_olog.add(kObjPos, {});
  std::memset(out, 0, sizeof *out);
  out->r[3] = {g_case.objPos.x, g_case.objPos.y, g_case.objPos.z, 1.0f};
  return out;
}
MSABI void o_objtarget(void* obj, int a, const Vec3* p, int b) {
  if (obj != &g_obj118 || a != 0 || b != 0) std::abort();
  std::vector<uint32_t> w;
  put(w, *p);
  g_olog.add(kObjTarget, w);
}
MSABI uint32_t o_facemode(void* obj) {
  if (obj != g_faceobj) std::abort();
  g_olog.add(kFaceMode, {});
  return g_case.faceMode;
}
MSABI bool o_tmbit(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTmBit, {});
  return g_case.tmBit;
}
MSABI uint8_t* o_rootmotion(void* anim, uint8_t* buf) {
  if (anim != g_animobj) std::abort();
  g_olog.add(kRootMotion, {});
  std::memcpy(buf + 0x14, &g_case.rootMotion, 12);
  return buf;
}
std::vector<uint32_t> trkArgs(const Vec3& disp, const Vec3& dir, const Vec3& target, const Vec3& offset,
                              const Vec3& v2f8) {
  std::vector<uint32_t> w;
  put(w, disp), put(w, dir), put(w, target), put(w, offset), put(w, v2f8);
  return w;
}
MSABI bool o_trkquery(void* actor, Vec3* disp, Vec3* dir, uint8_t a4, Vec3* target, Vec3* offset, uint8_t a7,
                      float k, const Vec3* v2f8) {
  if (actor != g_actor || a4 != 0 || a7 != 1 || k != 0.3f) std::abort();
  g_olog.add(kTrkQuery, trkArgs(*disp, *dir, *target, *offset, *v2f8));
  if (!g_case.trkOk) return false;
  *dir = g_case.trkDirOut;
  *target = g_case.trkTarget;
  *offset = g_case.trkOffset;
  return true;
}
MSABI const Vec3* o_actorpos(void*) {
  g_olog.add(kActorPos, {});
  g_actorpos = g_case.actorPos;
  return &g_actorpos;
}
MSABI void o_msginit() {}
MSABI const uint8_t* o_field(void* schema, uint32_t hash) {
  if (schema != g_schema + 0x10) std::abort();
  g_fieldHash[g_nField] = hash;
  g_fieldIdx[g_nField] = uint8_t(g_nField);
  return &g_fieldIdx[g_nField++];
}
MSABI void o_msgset(void*, uint32_t idx, const uint8_t* v, uint32_t size) {
  std::vector<uint32_t> w{g_fieldHash[idx], size};
  for (uint32_t i = 0; i < size; i += 4) w.push_back(*(const uint32_t*)(v + i));
  g_olog.add(kMsg, w);
}
MSABI void o_send(void*, void*) { g_olog.add(kSend, {}); }

MSABI Vec3* o_facing(void* obj, Vec3*) {
  if (obj != g_faceobj) std::abort();
  g_olog.add(kFacingGet, {});
  return &g_case.facing;
}
MSABI void o_stickpolar(void* in, uint32_t x, uint32_t y, float window, float* mag, float* ang) {
  if (in != g_input || x != 0x4453c00 || y != 0x73420c96 || window != 0.02f) std::abort();
  g_olog.add(kStickPolar, {});
  *mag = g_case.polarMag;
  *ang = g_case.polarAng;
}
MSABI void o_statecb(void*, void* desc, int slot, float dt) {
  if ((uint64_t)desc - g_exe.base != 0xb259fe0 || slot != 3) std::abort();
  std::vector<uint32_t> w;
  put(w, dt);
  g_olog.add(kStateCb, w);
}
MSABI void* o_wallent(void*) {
  g_olog.add(kWallEnt, {});
  return g_case.wallEnt ? g_wallent : nullptr;
}
MSABI Mat4* o_wallmat(void* ent, Mat4* out) {
  if (ent != g_wallent) std::abort();
  *out = g_case.wallMat;
  return out;
}
MSABI float o_tsm(void*) {
  g_olog.add(kTsm, {});
  return g_case.tsm;
}
MSABI float o_tis(void*) {
  g_olog.add(kTis, {});
  return g_case.tis;
}
MSABI void o_msgheader(void*, void*, float k) {
  if (k != 0.05f) std::abort();
}
MSABI void o_sendb(void*, void*) { g_olog.add(kSendB, {}); }
MSABI void o_look1(void* obj, uint8_t v) {
  if (obj != g_lookobj || v != 1) std::abort();
}
MSABI void o_look2(void* obj, const Vec3* v) {
  if (obj != g_lookobj) std::abort();
  std::vector<uint32_t> w;
  put(w, *v);
  g_olog.add(kLook, w);
}
MSABI Mat4* o_view(void* self, Mat4* out) {
  if (self != &g_view) std::abort();
  g_olog.add(kView, {});
  *out = g_case.view;
  return out;
}
int g_nBone;
MSABI Mat4* o_bone(void* obj, Mat4*, uint32_t hash) {
  if (obj != &g_xformobj) std::abort();
  g_olog.add(kBone, {hash});
  g_bonebuf = g_case.bones[g_nBone++ % 7];
  return &g_bonebuf;
}
MSABI void o_fadenotify(void* obj, int m) {
  if (obj != &g_xformobj || m != -1) std::abort();
  g_olog.add(kSetFade, {uint32_t(uint16_t(xform_fade()))});
}

uint32_t b8(uint64_t x) { return uint32_t(x & 0xff); }
uint32_t b32(uint64_t x) { return uint32_t(x); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }
void putq(std::vector<uint32_t>& w, uint64_t x) { w.push_back(uint32_t(x)), w.push_back(uint32_t(x >> 32)); }
bool tm_answer(std::vector<uint32_t> w) {
  g_olog.add(kTm, std::move(w));
  return g_case.tmAns[g_olog.nTm++];
}
void tm_self(void* s) {
  if (s != g_tm) std::abort();
}
MSABI bool t68(void* s, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, float g, uint64_t h,
               uint64_t i, uint64_t j, uint64_t k, float l, uint64_t m) {
  tm_self(s);
  std::vector<uint32_t> w{0x68, b8(a), b32(b), b32(c), b8(d), b32(e)};
  putq(w, f);
  w.insert(w.end(), {fb(g), b8(h), b8(i), b8(j), b8(k), fb(l), b8(m)});
  return tm_answer(w);
}
MSABI bool te0(void* s, float a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, float g, uint64_t h) {
  tm_self(s);
  std::vector<uint32_t> w{0xe0, fb(a), b32(b), b32(c), b32(d)};
  putq(w, e), putq(w, f);
  w.insert(w.end(), {fb(g), b32(h)});
  return tm_answer(w);
}
MSABI bool t70(void* s, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g, float h,
               uint64_t i, uint64_t j, float k) {
  tm_self(s);
  return tm_answer({0x70, b8(a), b32(b), b32(c), b8(d), b32(e), b32(f), b32(g), fb(h), b8(i), b32(j), fb(k)});
}
MSABI bool t660(void* s, uint64_t a) { return tm_self(s), tm_answer({0x660, b8(a)}); }
MSABI bool t250(void* s) { return tm_self(s), tm_answer({0x250}); }
MSABI bool t260(void* s, uint64_t a, uint64_t b) { return tm_self(s), tm_answer({0x260, b32(a), b32(b)}); }
MSABI bool t280(void* s, uint64_t a) { return tm_self(s), tm_answer({0x280, b32(a)}); }
MSABI bool t2a8(void* s, uint64_t a, uint64_t b, uint64_t c, uint64_t d, float e) {
  tm_self(s);
  std::vector<uint32_t> w{0x2a8, b8(a), b32(b), b32(c)};
  putq(w, d);
  w.push_back(fb(e));
  return tm_answer(w);
}
MSABI bool t3e0(void* s, uint64_t a, uint64_t b, uint64_t c) {
  return tm_self(s), tm_answer({0x3e0, b32(a), b32(b), b32(c)});
}
MSABI bool t450(void* s, uint64_t a, uint64_t b, uint64_t c) {
  return tm_self(s), tm_answer({0x450, b8(a), b32(b), b32(c)});
}
MSABI bool t4c8(void* s, uint64_t a) { return tm_self(s), tm_answer({0x4c8, b32(a)}); }
MSABI bool t530(void* s, float a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
  return tm_self(s), tm_answer({0x530, fb(a), b32(b), b32(c), b32(d), b8(e), b8(f)});
}
MSABI bool t538(void* s, uint64_t a, uint64_t b) { return tm_self(s), tm_answer({0x538, b32(a), b32(b)}); }
MSABI bool t560(void* s, const Vec3* v) {
  tm_self(s);
  std::vector<uint32_t> w{0x560};
  put(w, *v);
  return tm_answer(w);
}
MSABI bool t570(void* s, float a, uint64_t b, uint64_t c) {
  return tm_self(s), tm_answer({0x570, fb(a), b32(b), b8(c)});
}
MSABI bool t598(void* s, uint64_t a, uint64_t b) { return tm_self(s), tm_answer({0x598, b32(a), b32(b)}); }
MSABI bool t5a0(void* s, uint64_t a, uint64_t b, uint64_t c) {
  return tm_self(s), tm_answer({0x5a0, b8(a), b8(b), b32(c)});
}
MSABI bool t5a8(void* s, const Vec3* v) {
  tm_self(s);
  std::vector<uint32_t> w{0x5a8};
  put(w, *v);
  return tm_answer(w);
}
MSABI bool t5c8(void* s, uint64_t a, const Vec3* v, uint64_t c, float d) {
  tm_self(s);
  std::vector<uint32_t> w{0x5c8, b32(a)};
  put(w, *v);
  w.insert(w.end(), {b32(c), fb(d)});
  return tm_answer(w);
}
MSABI bool t6c0(void* s, uint64_t a, const void* p, uint64_t c, uint64_t d) {
  return tm_self(s), tm_answer({0x6c0, b32(a), uint32_t(p == (void*)RVA(0x837c640)), b32(c), b8(d)});
}
MSABI bool t728(void* s) { return tm_self(s), tm_answer({0x728}); }
MSABI bool t7a0(void* s, uint64_t a, const Vec3* v) {
  tm_self(s);
  std::vector<uint32_t> w{0x7a0, b8(a)};
  put(w, *v);
  return tm_answer(w);
}
MSABI bool o_113bab0(void* tm, uint64_t h, void* ent) {
  return tm_self(tm), tm_answer({0x113bab0, b32(h), uint32_t(ent == kEntity)});
}
MSABI void* o_entity(void* p) {
  if (p != g_odrv + 0x140) std::abort();
  return kEntity;
}
MSABI bool o_nearend(void* anim, float k, uint64_t z) {
  if (anim != g_animobj) std::abort();
  g_olog.add(kNearEnd, {fb(k), b32(z)});
  return g_case.nearEnd;
}
MSABI bool o_query(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kActorQuery, {0x1454190});
  return g_case.query;
}
MSABI bool o_aq1(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kActorQuery, {0x14541f0});
  return g_case.q1;
}
MSABI bool o_aq2(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kActorQuery, {0x14541b0});
  return g_case.q2;
}
MSABI void o_drventer(void* drv, void* arg) {
  if (drv != g_odrv || arg != g_enterarg) std::abort();
  g_olog.add(kDrvEnter, {});
}
MSABI uint32_t* o_enterhandle(void* src, uint32_t* out) {
  if (src != g_enterarg + 0x24) std::abort();
  g_olog.add(kEnterHandle, {});
  *out = g_case.enterHandle;
  return out;
}
MSABI uint32_t* o_animhandle(void* anim, uint32_t* out, uint64_t hash, uint64_t z) {
  if (anim != g_animobj) std::abort();
  g_olog.add(kAnimHandle, {b32(hash), b32(z)});
  *out = handle_for(b32(hash));
  return out;
}
MSABI void* o_lookup(void* reg, uint64_t h) {
  if (reg != (void*)RVA(0xba9da60)) std::abort();
  g_olog.add(kLookup, {b32(h)});
  const int s = ent_slot(b32(h));
  return g_case.entPresent[s] ? g_ents[s] : nullptr;
}
MSABI float o_range(void* actor, void* ent, uint64_t hash) {
  if (actor != g_actor) std::abort();
  const int s = ent_index(ent);
  g_olog.add(kRange, {uint32_t(s), b32(hash)});
  return g_case.range[s][b32(hash) == 0x3bff28c9 ? 0 : 1];
}
MSABI void o_activate(void* anim, uint64_t h) {
  if (anim != g_animobj) std::abort();
  g_olog.add(kActivate, {b32(h)});
}
MSABI uint32_t* o_l0handle(void* list, uint32_t* out, uint64_t z) {
  if (list != g_animobj + 0x70) std::abort();
  g_olog.add(kL0Handle, {b32(z)});
  *out = g_case.l0handle;
  return out;
}
MSABI void* o_schemaname(const char* name) {
  if (std::strcmp(name, "HeroStateWallCrawlMoveAction") != 0) std::abort();
  return g_schema;
}
MSABI void* o_actionstate(void* drv) {
  if (drv != g_odrv) std::abort();
  return g_actionstate;
}
MSABI void o_actionapply(void* state, void*) {
  if (state != g_actionstate) std::abort();
  g_olog.add(kActionApply, {});
}
MSABI void o_stateexit(void* drv, void* next, void* data) {
  if (drv != g_odrv || data != g_exitdata) std::abort();
  const uint32_t n = next ? uint32_t((uint64_t)next - g_exe.base) : 0;
  if (n != g_case.next) std::abort();
  g_olog.add(kStateExit, {});
}
MSABI bool o_isa(void* next, void* ci) {
  if (next != (void*)RVA(g_case.next)) std::abort();
  const uint32_t c = uint32_t((uint64_t)ci - g_exe.base);
  g_olog.add(kIsA, {c});
  return is_a(c);
}
MSABI void o_camexit1(void* p) {
  if (p != (uint8_t*)&g_camcomp + 0x3a8) std::abort();
  g_camExit1 = true;
}
MSABI void o_camexit2(void* p) {
  if (p != &g_camcomp || !g_camExit1) std::abort();
  g_camExit1 = false;
  g_olog.add(kCamExit, {});
}
MSABI void o_lookmode(void* obj, uint64_t v) {
  if (obj != g_lookobj) std::abort();
  g_olog.add(kLookMode, {b8(v)});
}
MSABI void o_trkrelease(void* trk, uint64_t z) {
  if (trk != g_crawltrk) std::abort();
  g_olog.add(kTrkRelease, {b32(z)});
}
MSABI void o_drvactivate(void* drv) {
  if (drv != g_odrv) std::abort();
  g_olog.add(kDrvActivate, {});
}
MSABI void* o_desc(const char* name) {
  const uint64_t r = (uint64_t)name - g_exe.base;
  if (r != 0x5450a50 && r != 0x54687c8 && r != 0x5469018) std::abort();
  return g_schema;
}
MSABI void o_flags115(void* o, uint64_t m) {
  if (o != g_flagobj) std::abort();
  g_olog.add(kFlags115, {b32(m)});
}
MSABI void o_graphupdate(void* g, uint64_t a) {
  if (g != g_animobj) std::abort();
  uint32_t f;
  std::memcpy(&f, g_animobj + 0x48, 4);
  g_olog.add(kGraphUpdate, {b8(a), f >> 1 & 1});
}
MSABI void o_aimupdate(void* o, uint64_t z) {
  if (o != &g_aim) std::abort();
  g_olog.add(kAimUpdate, {b32(z)});
}
MSABI float o_aimyaw(void* o) {
  if (o != &g_aim) std::abort();
  g_olog.add(kAimYaw, {});
  return g_case.aimYaw;
}
MSABI float o_aimpitch(void* o) {
  if (o != &g_aim) std::abort();
  g_olog.add(kAimPitch, {});
  return g_case.aimPitch;
}
MSABI void o_objsetup(void* obj, uint64_t en, uint64_t a, uint64_t b) {
  if (obj != *(void**)(g_odrv + 0x118)) std::abort();
  g_olog.add(kObjSetup, {b8(en), b8(a), b32(b)});
}
MSABI bool o_tm1138880(void* tm) {
  tm_self(tm);
  g_olog.add(kTm1138880, {});
  return g_case.tm1138880;
}
MSABI void o_post(void* desc, uint64_t h, uint64_t id, uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7,
                  uint64_t a8, uint64_t a9, float a10, float a11, uint64_t a12, uint64_t a13) {
  std::vector<uint32_t> w{uint32_t(desc == (void*)RVA(0xbb51c20)), b32(h), b32(id)};
  putq(w, a4);
  w.insert(w.end(), {b32(a5), b8(a6)});
  putq(w, a7);
  w.insert(w.end(), {b32(a8), b8(a9), fb(a10), fb(a11)});
  putq(w, a12), putq(w, a13);
  g_olog.add(kPost, w);
}
MSABI const uint8_t* o_contacts(void* comp, int32_t* n) {
  if (comp != g_contactcomp) std::abort();
  g_olog.add(kContacts, {});
  *n = g_case.nContacts;
  return g_case.contactsNull ? nullptr : g_case.contacts;
}
MSABI void* o_target(void* obj) {
  if (obj != g_crawlobj) std::abort();
  return g_case.target ? g_target : nullptr;
}
MSABI uint8_t* o_reqinit(uint8_t* req) {
  std::memset(req, 0xcd, 0x40);
  return req;
}
MSABI bool o_request(void* drv, void* desc, const uint8_t* req) {
  if (drv != g_odrv || desc != (void*)RVA(0xb232b60)) std::abort();
  std::vector<uint32_t> w(6);
  std::memcpy(w.data(), req + 0x24, 12);
  std::memcpy(w.data() + 3, req + 0x30, 12);
  w.push_back(req[0x3c]);
  g_olog.add(kTarget, w);
  return g_case.tmAns[g_olog.nTm++];
}
MSABI uint8_t* o_edge(void* owner, uint64_t z) {
  if (owner != g_edgeowner) std::abort();
  g_olog.add(kEdge, {b32(z)});
  return g_edgerec;
}

void patch_all() {
  for (uint64_t s : {0x13eb37eull, 0x13eec67ull}) patch_call(s, (void*)&o_up);
  for (uint64_t s : {0x13eb781ull, 0x13eedc4ull}) patch_call(s, (void*)&o_stick);
  patch_call(0x13eeefa, (void*)&o_stickat);
  patch_call(0x13eb9a0, (void*)&o_anim);
  patch_call(0x13ebb2f, (void*)&o_face);
  patch_call(0x13ebcd1, (void*)&o_trkready);
  for (uint64_t s : {0x13ebcfdull, 0x13ebd08ull, 0x13edbf7ull, 0x13edc02ull, 0x13edc2full, 0x13edc3aull})
    patch_call(s, (void*)&o_findcomp);
  patch_call(0x13ebf9d, (void*)&o_trksteer);
  patch_call(0x13ec37d, (void*)&o_rand);
  patch_call(0x13ec55f, (void*)&o_setfacing);
  g_objvt[0xb0 / 8] = (void*)&o_hold;
  g_objvt[0x80 / 8] = (void*)&o_objx;
  g_camvt[0x80 / 8] = (void*)&o_cam;
  g_obj118.vt = g_objvt;
  g_camcomp.vt = g_camvt;
  g_movercomp.vt = g_camvt;

  g_drvvt[0x98 / 8] = (void*)RVA(0x13eb1f0);
  g_drvvt[0xd8 / 8] = (void*)RVA(0x13eb1e0);
  g_drvvt[0xe0 / 8] = (void*)RVA(0x13ec700);
  g_drvvt[0xe8 / 8] = (void*)RVA(0x13ec820);
  g_drvvt[0xf0 / 8] = (void*)&o_cfg;
  g_drvvt[0xf8 / 8] = (void*)RVA(0x13ed0e0);
  patch_call(0x13ec735, (void*)&o_animlayer);
  for (uint64_t s : {0x13e7c4bull, 0x13e7c56ull}) patch_call(s, (void*)&o_phasecomp);
  for (uint64_t s : {0x13e7c8bull, 0x13ee85bull}) patch_call(s, (void*)&o_handle);
  patch_call(0x13e7c9b, (void*)&o_phaselookup);
  for (uint64_t s : {0x13e7cf4ull, 0x13e7d07ull}) patch_call(s, (void*)&o_param);
  patch_call(0x13ee86d, (void*)&o_l0lookup);
  for (uint64_t s : {0x13ee928ull, 0x13ee94dull}) patch_call(s, (void*)&o_root);
  g_objvt[0x120 / 8] = (void*)&o_objpos;
  patch_call(0x13eebb2, (void*)&o_objtarget);
  patch_call(0x13ec7a8, (void*)&o_anim);
  patch_call(0x13ed100, (void*)&o_facemode);
  patch_call(0x13ed9aa, (void*)&o_tmbit);
  for (uint64_t s : {0x13ecac8ull, 0x13eccbdull}) patch_call(s, (void*)&o_rootmotion);
  patch_call(0x13ecc8d, (void*)&o_face);
  patch_call(0x13ecf03, (void*)&o_trkquery);
  for (uint64_t s : {0x13ecf13ull, 0x13ecf66ull}) patch_call(s, (void*)&o_actorpos);
  patch_call(0x13ee645, (void*)&o_msginit);
  for (uint64_t s : {0x13ee662ull, 0x13ee69dull, 0x13ee6d3ull, 0x13ee709ull, 0x13ee73full, 0x13ee775ull, 0x13ee7abull})
    patch_call(s, (void*)&o_field);
  for (uint64_t s : {0x13ee68aull, 0x13ee6c0ull, 0x13ee6f6ull, 0x13ee72cull, 0x13ee762ull, 0x13ee798ull, 0x13ee7ccull})
    patch_call(s, (void*)&o_msgset);
  patch_call(0x13ee7ea, (void*)&o_send);

  g_drvvt[0xa0 / 8] = (void*)RVA(0x13dc060);
  g_drvvt[0xb8 / 8] = (void*)RVA(0x13dc3f0);
  g_drvvt[0xc0 / 8] = (void*)RVA(0x11e61a0);
  patch_call(0x13dca73, (void*)&o_statecb);
  patch_call(0x13dc403, (void*)&o_wallent);
  patch_call(0x13dc415, (void*)&o_wallmat);
  patch_call(0x13dca93, (void*)&o_tsm);
  patch_call(0x13dcaa9, (void*)&o_tis);
  for (uint64_t s : {0x13dcae1ull, 0x13dcafbull}) patch_call(s, (void*)&o_msginit);
  patch_call(0x13dcb10, (void*)&o_msgheader);
  for (uint64_t s : {0x13dcb23ull, 0x13dcb61ull}) patch_call(s, (void*)&o_field);
  for (uint64_t s : {0x13dcb4eull, 0x13dcb82ull}) patch_call(s, (void*)&o_msgset);
  patch_call(0x13dcb8f, (void*)&o_sendb);
  patch_call(0x13dccc4, (void*)&o_look1);
  patch_call(0x13dccd1, (void*)&o_look2);
  g_viewvt[0x80 / 8] = (void*)&o_view;
  g_view.vt = g_viewvt;
  patch_call(0x13dc133, (void*)&o_bone);
  for (uint64_t s : {0x13dc243ull, 0x13dc2aeull}) patch_call(s, (void*)&o_fadenotify);

  for (uint64_t s : {0x13dbfa5ull, 0x13dbfb0ull, 0x144ddddull, 0x144dde7ull, 0x144de0bull, 0x144de15ull})
    patch_call(s, (void*)&o_findcomp);
  patch_call(0x13dbfd9, (void*)&o_facing);
  patch_call(0x144de74, (void*)&o_stickpolar);
  patch_call(0x13dc037, (void*)&o_setfacing);

  g_drvvt[0xa8 / 8] = (void*)RVA(0x13dc300);
  const std::pair<int, void*> tms[] = {
      {0x68, (void*)&t68},   {0xe0, (void*)&te0},   {0x250, (void*)&t250}, {0x260, (void*)&t260},
      {0x280, (void*)&t280}, {0x2a8, (void*)&t2a8}, {0x3e0, (void*)&t3e0}, {0x450, (void*)&t450},
      {0x4c8, (void*)&t4c8}, {0x530, (void*)&t530}, {0x538, (void*)&t538}, {0x560, (void*)&t560},
      {0x570, (void*)&t570}, {0x598, (void*)&t598}, {0x5a0, (void*)&t5a0}, {0x5a8, (void*)&t5a8},
      {0x5c8, (void*)&t5c8}, {0x6c0, (void*)&t6c0}, {0x728, (void*)&t728}, {0x7a0, (void*)&t7a0},
      {0x70, (void*)&t70},   {0x660, (void*)&t660}};
  for (auto [off, fn] : tms) g_tmvt[off / 8] = fn;
  void* vt = g_tmvt;
  std::memcpy(g_tm, &vt, 8);
  patch_call(0x13ea543, (void*)&o_anim);
  patch_call(0x13ea560, (void*)&o_nearend);
  for (uint64_t s : {0x13ea57bull, 0x13ee3a6ull}) patch_call(s, (void*)&o_up);
  patch_call(0x13ea5b4, (void*)&o_query);
  patch_call(0x13ea777, (void*)&o_post);
  patch_call(0x13ea7f9, (void*)&o_tm1138880);
  patch_call(0x13eab18, (void*)&o_target);
  patch_call(0x13eab29, (void*)&o_reqinit);
  patch_call(0x13eab65, (void*)&o_request);
  patch_call(0x13eac10, (void*)&o_entity);
  patch_call(0x13eac24, (void*)&o_113bab0);
  patch_call(0x13ee24c, (void*)&o_edge);
  for (uint64_t s : {0x13ee3f6ull, 0x13ee401ull, 0x13dc324ull, 0x13dc32full}) patch_call(s, (void*)&o_findcomp);
  patch_call(0x13ee505, (void*)&o_stick);
  patch_call(0x13dc34d, (void*)&o_contacts);

  g_drvvt[0xd0 / 8] = (void*)RVA(0x13eae80);
  patch_call(0x13dbca3, (void*)&o_drventer);
  patch_call(0x13dbcb4, (void*)&o_enterhandle);
  patch_call(0x13dbcc4, (void*)&o_wallent);
  patch_call(0x13dbcd6, (void*)&o_wallmat);
  for (uint64_t s : {0x13eaf2cull, 0x13ea3b4ull}) patch_call(s, (void*)&o_up);
  patch_call(0x13ea2aa, (void*)&o_schemaname);
  patch_call(0x13ea2d9, (void*)&o_field);
  patch_call(0x13ea2f9, (void*)&o_msgset);
  patch_call(0x13ea301, (void*)&o_actionstate);
  patch_call(0x13ea30d, (void*)&o_actionapply);
  for (uint64_t s : {0x13ea32bull, 0x13ea336ull}) patch_call(s, (void*)&o_findcomp);
  patch_call(0x13ea360, (void*)&o_aq1);
  patch_call(0x13ea36d, (void*)&o_aq2);
  patch_call(0x13ea389, (void*)&o_objsetup);
  for (uint64_t s : {0x13ed63eull, 0x13ed7d7ull}) patch_call(s, (void*)&o_animhandle);
  for (uint64_t s : {0x13ed64eull, 0x13ed6ccull, 0x13ed7e9ull}) patch_call(s, (void*)&o_lookup);
  for (uint64_t s : {0x13ed669ull, 0x13ed6fdull, 0x13ed72dull, 0x13ed807ull, 0x13ed837ull})
    patch_call(s, (void*)&o_range);
  for (uint64_t s : {0x13ed6a4ull, 0x13ed85dull}) patch_call(s, (void*)&o_activate);
  patch_call(0x13ed6bc, (void*)&o_l0handle);

  for (uint64_t s : {0x13eae21ull, 0x13eae2cull, 0x13dbe5dull, 0x13dbe68ull, 0x13dbe9cull, 0x13dbea7ull, 0x13dbefcull,
                     0x13dbf07ull})
    patch_call(s, (void*)&o_findcomp);
  patch_call(0x13eae5e, (void*)&o_objsetup);
  patch_call(0x13dbd78, (void*)&o_stateexit);
  for (uint64_t s : {0x13dbd90ull, 0x13dbda7ull, 0x13dbdbeull, 0x13dbdd5ull, 0x13dbdecull, 0x13dbe03ull, 0x13dbe1aull})
    patch_call(s, (void*)&o_isa);
  patch_call(0x13dbe77, (void*)&o_camexit1);
  patch_call(0x13dbe7f, (void*)&o_camexit2);
  patch_call(0x13dbeb4, (void*)&o_lookmode);
  patch_call(0x13dbedf, (void*)&o_look2);
  patch_call(0x13dbf1b, (void*)&o_trkrelease);

  std::memcpy(g_idlevt, g_drvvt, sizeof g_idlevt);
  g_idlevt[0x98 / 8] = (void*)RVA(0x13dbf30);
  g_idlevt[0xb0 / 8] = (void*)RVA(0x13e88d0);
  patch_call(0x13dbb1d, (void*)&o_drvactivate);
  patch_call(0x13dbb3e, (void*)&o_facing);
  patch_call(0x13dbc44, (void*)&o_flags115);
  for (uint64_t s : {0x13dbc59ull, 0x13dbc6cull, 0x13e7e75ull}) patch_call(s, (void*)&o_desc);
  patch_call(0x13e7f35, (void*)&o_actionstate);
  patch_call(0x13e7ff1, (void*)&o_up);
  patch_call(0x13e80c4, (void*)&o_post);
  patch_call(0x13e8161, (void*)&o_tm1138880);
  patch_call(0x13e8463, (void*)&o_entity);
  patch_call(0x13e8474, (void*)&o_113bab0);
  patch_call(0x13e84b6, (void*)&o_tis);
  patch_call(0x13e89d7, (void*)&o_aimupdate);
  g_aimvt[0x58 / 8] = (void*)&o_aimyaw;
  g_aimvt[0x50 / 8] = (void*)&o_aimpitch;
  g_aim.vt = g_aimvt;
  for (uint64_t s : {0x13e8a35ull, 0x13e8a6full}) patch_call(s, (void*)&o_field);
  for (uint64_t s : {0x13e8a5cull, 0x13e8a96ull}) patch_call(s, (void*)&o_msgset);
  patch_call(0x13e8aa3, (void*)&o_send);
  patch_call(0x13e8abc, (void*)&o_graphupdate);
}

// ---- port-side world ----------------------------------------------------------------------------------------

struct PortWorld : MoveWorld {
  Log log;
  Vec3 PlatformUp() override {
    log.add(kUp, {});
    return g_case.up[log.nUp++ & 1];
  }
  Vec3 Stick(const stick::Args& a, float* mag, float* ang) override {
    log.add(kStick, stickArgs(a, mag != nullptr, ang != nullptr));
    if (g_case.stickWrites) {
      if (mag) *mag = g_case.stickMag;
      if (ang) *ang = g_case.stickAng;
    }
    return g_case.stickDir[log.nStick++ & 1];
  }
  Vec3 StickAt(float ang, const Vec3& up) override {
    std::vector<uint32_t> w;
    put(w, ang), put(w, up);
    log.add(kStickAt, w);
    return g_case.stickAt;
  }
  float ObjHold() override {
    log.add(kHold, {});
    return g_case.objHold;
  }
  Mat4 ObjXform() override {
    log.add(kObjX, {});
    return g_case.objXform;
  }
  float AnimTime() override {
    log.add(kAnim, {});
    return g_case.animTime;
  }
  void RequestFacing(Vec3* face, const wallrun::FacingRequest& r) override {
    std::vector<uint32_t> w;
    put(w, *face), put(w, r.dir), put(w, r.max_rate), put(w, r.f10), put(w, r.f14);
    w.push_back(r.f18), w.push_back(r.f19), w.push_back(r.f1a);
    log.add(kFace, w);
    *face = g_case.faceOut;
  }
  bool TrackerReady() override {
    log.add(kTrkReady, {});
    return g_case.trackerReady;
  }
  void TrackerSteer(Vec3* dir, float* mag, float k, const Vec3& v2f8, float ang) override {
    std::vector<uint32_t> w;
    put(w, *dir), put(w, *mag), put(w, k), put(w, v2f8), put(w, ang);
    log.add(kTrkSteer, w);
    *dir = g_case.trkDir;
    *mag = g_case.trkMag;
  }
  Mat4 CameraXform() override {
    log.add(kCam, {});
    return g_case.cam[log.nCam++ & 1];
  }
  uint32_t Random() override {
    log.add(kRand, {});
    return g_case.rnd;
  }
  void SetFacing(const Vec3& v) override {
    std::vector<uint32_t> w;
    put(w, v);
    log.add(kSetFacing, w);
  }

  uint32_t obj80 = g_case.obj80, obj84 = g_case.obj84;
  bool AnimLayer(uint32_t h) override {
    log.add(kAnimLayer, {h});
    return g_case.animLayer;
  }
  bool PhaseClip(uint32_t* hash, Vec3* f) override {
    log.add(kPhaseClip, {});
    if (!g_case.phaseLayer) return false;
    *hash = g_case.phaseHash;
    *f = g_case.phaseF;
    return true;
  }
  void ClipParam(uint32_t hash, float* v) override {
    std::vector<uint32_t> w{hash};
    put(w, *v);
    log.add(kParam, w);
    if (hash == 0xf8d44865 && g_case.paramA) *v = g_case.valA;
    if (hash == 0xa1eeb2b6 && g_case.paramB) *v = g_case.valB;
  }
  bool Layer0(float* phase, float* len) override {
    log.add(kLayer0, {});
    if (!g_case.layer0) return false;
    *phase = g_case.l0phase;
    *len = g_case.l0len;
    return true;
  }
  void Root(float t0, float t1, Quat* q, Vec3* t) override {
    std::vector<uint32_t> w;
    put(w, t0), put(w, t1);
    log.add(kRoot, w);
    const int k = log.nRoot++ & 1;
    *q = g_case.rootQ[k];
    *t = g_case.rootT[k];
  }
  Vec3 ObjPos() override {
    log.add(kObjPos, {});
    return g_case.objPos;
  }
  void ObjMode(uint32_t m) override { obj84 = 2, obj80 = m; }
  void ObjTarget(const Vec3& p) override {
    std::vector<uint32_t> w;
    put(w, p);
    log.add(kObjTarget, w);
  }
  uint32_t FaceMode() override {
    log.add(kFaceMode, {});
    return g_case.faceMode;
  }
  bool TmBit802_6() override {
    log.add(kTmBit, {});
    return g_case.tmBit;
  }
  Vec3 RootMotion() override {
    log.add(kRootMotion, {});
    return g_case.rootMotion;
  }
  Vec3 ActorPosition() override {
    log.add(kActorPos, {});
    return g_case.actorPos;
  }
  bool TrackerQuery(Vec3* disp, Vec3* dir, Vec3* target, Vec3* offset, const Vec3& v2f8) override {
    log.add(kTrkQuery, trkArgs(*disp, *dir, *target, *offset, v2f8));
    if (!g_case.trkOk) return false;
    *dir = g_case.trkDirOut;
    *target = g_case.trkTarget;
    *offset = g_case.trkOffset;
    return true;
  }
  void MessageField(uint32_t hash, const void* v, uint32_t size) override {
    std::vector<uint32_t> w{hash, size};
    for (uint32_t i = 0; i < size; i += 4) w.push_back(*(const uint32_t*)((const uint8_t*)v + i));
    log.add(kMsg, w);
  }
  void SendMessage() override { log.add(kSend, {}); }

  int16_t fade = g_case.fade;
  int nBone = 0;
  void StateCallback(float dt) override {
    std::vector<uint32_t> w;
    put(w, dt);
    log.add(kStateCb, w);
  }
  bool WallMatrix(Mat4* m) override {
    log.add(kWallEnt, {});
    if (g_case.wallEnt) *m = g_case.wallMat;
    return g_case.wallEnt;
  }
  float TimeSinceMessage() override {
    log.add(kTsm, {});
    return g_case.tsm;
  }
  float TimeInState() override {
    log.add(kTis, {});
    return g_case.tis;
  }
  void SendPhaseMessage() override { log.add(kSendB, {}); }
  void SetLook(const Vec3& v) override {
    std::vector<uint32_t> w;
    put(w, v);
    log.add(kLook, w);
  }
  Mat4 ViewXform() override {
    log.add(kView, {});
    return g_case.view;
  }
  Mat4 Bone(uint32_t hash) override {
    log.add(kBone, {hash});
    return g_case.bones[nBone++ % 7];
  }
  int16_t Fade() override { return fade; }
  void SetFade(int16_t v) override {
    fade = v;
    log.add(kSetFade, {uint32_t(uint16_t(v))});
  }
  Vec3 MoverUp() override { return g_case.env.moverUp; }
  Vec3 Facing() override {
    log.add(kFacingGet, {});
    return g_case.facing;
  }
  bool StickPolar(float* mag, float* ang) override {
    if (!(g_case.compA && g_case.compB && g_case.input)) return false;
    log.add(kStickPolar, {});
    *mag = g_case.polarMag;
    *ang = g_case.polarAng;
    return true;
  }

  bool tm(std::vector<uint32_t> w) {
    log.add(kTm, std::move(w));
    return g_case.tmAns[log.nTm++];
  }
  static std::vector<uint32_t> vec(uint32_t slot, const Vec3& v) {
    std::vector<uint32_t> w{slot};
    put(w, v);
    return w;
  }
  bool AnimNearEnd() override {
    log.add(kNearEnd, {fb(0.05f), 0});
    return g_case.nearEnd;
  }
  const uint8_t* Contacts(int32_t* n) override {
    if (!g_case.contactComp) return nullptr;
    log.add(kContacts, {});
    *n = g_case.nContacts;
    return g_case.contactsNull ? nullptr : g_case.contacts;
  }
  bool ActorQuery(uint32_t rva) override {
    log.add(kActorQuery, {rva});
    return rva == 0x1454190 ? g_case.query : rva == 0x14541f0 ? g_case.q1 : g_case.q2;
  }
  bool Tm1138880() override {
    log.add(kTm1138880, {});
    return g_case.tm1138880;
  }
  void PostEvent(uint32_t id) override {
    log.add(kPost, {1, 0x9d2744ef, id, 0, 0, 0, 0, 0, 0, 0, 1, fb(0.0f), fb(0.0f), 0, 0, 0, 0});
  }
  bool Tm68(bool a, uint32_t h) override { return tm({0x68, 1, 0, 0, a, h, 0, 0, fb(1.0f), 0, 0, 0, 0, fb(0.0f), 0}); }
  bool TmJump() override { return tm({0xe0, fb(0.2f), 0, 0, 0, 0, 0, 0, 0, fb(-1.0f), 0xffffffff}); }
  bool Tm250() override { return tm({0x250}); }
  bool Tm260() override { return tm({0x260, 0, 2}); }
  bool Tm280() override { return tm({0x280, 0}); }
  bool TmGroundJump() override { return tm({0x2a8, 0x18, 0, 0, 0, 0, fb(0.2f)}); }
  bool TmWebZip() override { return tm({0x3e0, 0x802, 0, 0}); }
  bool Tm450() override { return tm({0x450, 1, 0, 0}); }
  bool Tm4c8() override { return tm({0x4c8, 0}); }
  bool Tm530(bool a) override { return tm({0x530, fb(-1.0f), 0, 0, 0x942cec71, a, 0}); }
  bool Tm538() override { return tm({0x538, 0, 0}); }
  bool Tm560(const Vec3& v) override { return tm(vec(0x560, v)); }
  bool Tm570(float t) override { return tm({0x570, fb(t), 0, 1}); }
  bool Tm598() override { return tm({0x598, 0, 0}); }
  bool Tm5a0(bool a, bool b) override { return tm({0x5a0, a, b, 0}); }
  bool Tm5a8(const Vec3& v) override { return tm(vec(0x5a8, v)); }
  bool TmWallRun(const Vec3& v) override {
    std::vector<uint32_t> w = vec(0x5c8, v);
    w.insert(w.begin() + 1, 0x200);
    w.insert(w.end(), {0, fb(0.0f)});
    return tm(w);
  }
  bool Tm6c0() override { return tm({0x6c0, 0, 1, 0, 0}); }
  bool Tm728() override { return tm({0x728}); }
  bool Tm7a0(const Vec3& v) override {
    std::vector<uint32_t> w = vec(0x7a0, v);
    w.insert(w.begin() + 1, 1);
    return tm(w);
  }
  bool Tm113bab0(uint32_t h) override { return tm({0x113bab0, h, 1}); }
  bool TargetTransition() override {
    if (!(g_case.crawlObj && g_case.obj15040 && g_case.target)) return false;
    std::vector<uint32_t> w;
    put(w, g_case.obj15024), put(w, g_case.targetPos);
    w.push_back(1);
    log.add(kTarget, w);
    return g_case.tmAns[log.nTm++];
  }
  bool EdgeRecord(Vec3* p, Vec3* n, bool* flip) override {
    if (!g_case.edgeOwner) return false;
    log.add(kEdge, {0});
    if (!g_case.edge227) return false;
    *p = g_case.edgeP, *n = g_case.edgeN, *flip = g_case.edgeFlip;
    return true;
  }

  uint8_t trk58 = g_case.trk58;
  void DriverOnEnter() override { log.add(kDrvEnter, {}); }
  uint32_t EnterHandle() override {
    log.add(kEnterHandle, {});
    return g_case.enterHandle;
  }
  uint32_t AnimHandle(uint32_t hash) override {
    log.add(kAnimHandle, {hash, 0});
    return handle_for(hash);
  }
  uint32_t Layer0Handle() override {
    log.add(kL0Handle, {0});
    return g_case.l0handle;
  }
  const void* Entity(uint32_t h) override {
    log.add(kLookup, {h});
    const int s = ent_slot(h);
    return g_case.entPresent[s] ? g_ents[s] : nullptr;
  }
  uint8_t EntityFlags(const void* e) override { return g_case.entFlags[ent_index(e)]; }
  float EntityLength(const void* e) override { return g_case.entLen[ent_index(e)]; }
  float EntityRange(const void* e, uint32_t hash) override {
    const int s = ent_index(e);
    log.add(kRange, {uint32_t(s), hash});
    return g_case.range[s][hash == 0x3bff28c9 ? 0 : 1];
  }
  void AnimActivate(uint32_t h) override { log.add(kActivate, {h}); }
  void ActionMessage(int32_t m) override {
    log.add(kMsg, {0x8011f4c8, 4, uint32_t(m)});
    log.add(kActionApply, {});
  }
  bool TrackerReset() override {
    if (!g_case.trkPresent) return false;
    trk58 &= ~2;
    return true;
  }
  void ObjSetup(bool en) override { log.add(kObjSetup, {en, 1, 0}); }

  uint32_t trk50 = 0;
  bool trk50Set = false;
  void TrackerStop() override {
    if (!g_case.trkExit) return;
    trk58 |= 2;
    trk50Set = true;
  }
  void StateOnExit() override { log.add(kStateExit, {}); }
  bool NextIsA(uint32_t ci) override {
    log.add(kIsA, {ci});
    return is_a(ci);
  }
  void CameraExit() override { log.add(kCamExit, {}); }
  void ResetLook() override {
    log.add(kLookMode, {0});
    log.add(kLook, {0, 0x3f800000, 0});
  }
  void TrackerRelease() override {
    if (g_case.trkExit) log.add(kTrkRelease, {0});
  }

  uint32_t f744 = g_case.f744, graph48 = g_case.graph48;
  void DriverActivate() override { log.add(kDrvActivate, {}); }
  void ActivateFlags(bool zip) override {
    if (!g_case.flagsObj) return;
    f744 |= 0x5014;
    if (zip)
      log.add(kFlags115, {3});
    else
      f744 |= 1;
  }
  void GraphHold(bool on) override { graph48 = on ? graph48 | 2 : graph48 & ~2u; }
  void GraphUpdate() override { log.add(kGraphUpdate, {1, graph48 >> 1 & 1}); }
  void AimUpdate() override { log.add(kAimUpdate, {0}); }
  float AimYaw() override {
    log.add(kAimYaw, {});
    return g_case.aimYaw;
  }
  float AimPitch() override {
    log.add(kAimPitch, {});
    return g_case.aimPitch;
  }
  int32_t ActionBusy() override { return g_case.actBusy; }
  bool Tm70() override { return tm({0x70, 1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, fb(0.0f), 0, 0, fb(0.0f)}); }
  bool Tm660() override { return tm({0x660, 1}); }
};

// ---- random cases -------------------------------------------------------------------------------------------

void put_f(uint8_t* p, size_t off, float v) { std::memcpy(p + off, &v, 4); }
void put_v(uint8_t* p, size_t off, const Vec3& v) { std::memcpy(p + off, &v, 12); }

void make_case(Rng& r, Case& c) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  uint8_t* d = c.drv;
  put_f(d, 0x18, r.uni(0.5f, 1.5f));
  const Mat3 W = r.rot(), B = r.rot(), P = r.rot();
  for (int i = 0; i < 3; ++i) {
    put_v(d, 0x144 + 0x10 * i, W.r[i]);
    put_v(d, 0x184 + 0x10 * i, B.r[i]);
    put_v(d, 0x21c + 12 * i, P.r[i]);
  }
  const float mags[] = {0.0f, 0.01f, 0.019999f, 0.02f, 0.5f, 1.0f};
  put_f(d, 0x1d0, r.chance(40) ? mags[r.next() % 6] : r.uni(0.0f, 1.0f));
  put_f(d, 0x1d4, r.uni(-3.2f, 3.2f));
  const Vec3 face = r.chance(5) ? Vec3{0, 0, 0} : r.unit();
  put_v(d, 0x24c, face);
  put_v(d, 0x240, r.chance(15) ? Vec3{-face.x, -face.y, -face.z} : r.chance(5) ? Vec3{0, 0, 0} : r.unit());
  put_v(d, 0x258, r.chance(50) ? Vec3{0, 0, 0} : r.chance(10) ? Vec3{0, -0.0f, 0} : r.unit());
  put_v(d, 0x264, r.unit());
  put_f(d, 0x270, r.uni(-3.2f, 3.2f));
  put_f(d, 0x274, r.uni(0.0f, 1.0f));
  put_f(d, 0x278, r.chance(20) ? 0.0f : r.uni(0.0f, 0.1f));
  put_f(d, 0x27c, r.chance(30) ? 1e30f : r.uni(-3.2f, 3.2f));
  put_f(d, 0x280, r.uni(0.0f, 1.0f));
  put_f(d, 0x284, r.f(3.0f));
  put_f(d, 0x288, r.uni(0.0f, 1.0f));
  put_f(d, 0x294, r.chance(20) ? 0.0f : r.chance(3) ? __builtin_nanf("") : r.uni(-0.5f, 0.5f));
  put_f(d, 0x298, r.uni(-3.2f, 3.2f));
  for (int i = 0; i < 6; ++i) d[0x2a0 + i] = r.chance(i == 2 || i == 3 ? 25 : 50);
  const int32_t modes[] = {0x17, 0x18, 0x19, 0x16, 0x1a};
  const int32_t sm = modes[r.next() % 5];
  std::memcpy(d + 0x1e8, &sm, 4);
  put_f(d, 0x1f0, r.chance(10) ? 0.1f : r.uni(0.0f, 0.2f));
  d[0x1f4] = r.chance(20);
  d[0x1f5] = r.chance(60);
  put_f(d, 0x28c, r.uni(0.0f, 1.0f));

  MoveEnv& e = c.env;
  e.moverUp = r.near(W.r[2]);
  e.mover2f8 = r.v(5.0f);
  e.moverRates = {r.uni(0.0f, 20.0f), r.uni(0.0f, 20.0f), r.uni(0.0f, 30.0f)};
  c.hasXform = !r.chance(10);
  e.xform = c.hasXform ? ToMat4(r.rot(), r) : kIdentity;
  e.gameTimeScale = r.chance(5) ? 0.0 : (double)r.uni(0.2f, 1.2f) + 1e-9 * (double)r.uni(0, 1);
  e.mode = int32_t(r.next() % 3);
  e.hasObj = r.chance(50);
  e.hasTracker = r.chance(50);
  e.animA0 = r.chance(70);
  e.animA8 = r.chance(30);
  e.tracker50 = r.chance(10) ? __builtin_bit_cast(float, 0x3e4ccccdu) : r.uni(0.0f, 0.4f);
  c.dt = r.uni(0.005f, 0.05f);

  c.up[0] = r.near(e.moverUp);
  c.up[1] = r.chance(80) ? c.up[0] : r.unit();
  if (r.chance(3)) {
    const float ys[] = {0.25f, -0.25f, 0.85f, -0.85f, 0.95f, -0.95f, 0.7f};
    const float y = ys[r.next() % 7];
    e.moverUp = {0.0f, y, std::sqrt(1.0f - y * y)};
    c.up[0] = c.up[1] = {0.0f, 1.0f, 0.0f};
  }
  c.stickDir[0] = r.unit();
  c.stickDir[1] = r.unit();
  c.stickWrites = !r.chance(10);
  c.stickMag = r.chance(40) ? mags[r.next() % 6] : r.uni(0.0f, 1.0f);
  c.stickAng = r.uni(-3.2f, 3.2f);
  c.stickAt = r.unit();
  c.objHold = r.uni(0.0f, 0.08f);
  c.objXform = ToMat4(r.rot(), r);
  if (r.chance(40)) {
    const Vec3 n = r.near(c.up[0]);
    c.objXform.r[2] = {n.x, n.y, n.z, 0.0f};
  }
  c.animTime = r.uni(0.0f, 1.0f);
  c.faceOut = r.unit();
  c.trackerReady = r.chance(60);
  c.trkDir = r.unit();
  c.trkMag = r.uni(0.0f, 1.0f);
  c.cam[0] = ToMat4(r.rot(), r);
  c.cam[1] = r.chance(70) ? c.cam[0] : ToMat4(r.rot(), r);
  c.rnd = uint32_t(r.next());

  if (d[0x2a2]) e.hasObj = true;
  e.moverPos = r.v(50.0f);
  e.moverNormal = r.near(W.r[2]);
  e.moverStep = r.v(0.3f);
  const Vec3 mv = r.v(0.3f);
  e.moverPrev = {e.moverPos.x - mv.x - e.moverStep.x, e.moverPos.y - mv.y - e.moverStep.y,
                 e.moverPos.z - mv.z - e.moverStep.z};
  e.moverDt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
  const float slow[] = {0.0f, 1e-5f, 1.0f, 1.5f};
  SpeedConfig& g = e.cfg;
  g.slowMag = r.chance(25) ? slow[r.next() % 4] : r.uni(0.1f, 0.9f);
  g.slowMin = r.uni(0.0f, 2.0f), g.slowMax = r.uni(1.0f, 4.0f), g.fastMin = r.uni(2.0f, 4.0f), g.f30 = r.f(1.0f);
  g.maxSpeed = r.uni(3.0f, 8.0f), g.boostMin = r.uni(4.0f, 8.0f), g.f3c = r.f(1.0f), g.f40 = r.f(1.0f);
  g.boostMax = r.uni(6.0f, 12.0f);
  e.tm7c0 = uint32_t(r.next()) & ~(r.chance(50) ? 1u << 21 : 0u);
  e.altClip = r.chance(30);

  const Vec4 T = e.xform.r[3];
  c.animLayer = r.chance(50);
  c.phaseLayer = int(r.next() % 3);
  c.phaseHash = r.chance(70) ? 0x428afc8e : uint32_t(r.next());
  c.phaseF = {r.chance(10) ? -r.uni(0.0f, 1.0f) : r.uni(0.0f, 1.0f), r.uni(-1.0f, 1.0f),
              r.chance(20) ? r.uni(0.4f, 0.8f) : r.uni(-0.8f, 0.6f)};
  c.paramA = r.chance(70), c.valA = r.uni(-1.3f, 1.3f);
  c.paramB = r.chance(70), c.valB = r.uni(0.35f, 0.65f);
  c.layer0 = r.chance(85), c.l0phase = r.uni(0.0f, 1.0f), c.l0len = r.uni(0.2f, 3.0f);
  for (int k = 0; k < 2; ++k) {
    const Vec3 a = r.unit();
    const float h = r.uni(-3.2f, 3.2f), s = std::sin(h), m = r.chance(10) ? r.uni(0.5f, 1.5f) : 1.0f;
    c.rootQ[k] = {a.x * s * m, a.y * s * m, a.z * s * m, std::cos(h) * m};
    c.rootT[k] = r.v(2.0f);
  }
  const Vec3 op = r.v(3.0f);
  c.objPos = {T.x + op.x, T.y + op.y, T.z + op.z};
  c.obj80 = uint32_t(r.next()), c.obj84 = uint32_t(r.next());
  c.faceMode = r.chance(30) ? 4 : uint32_t(r.next() % 6);
  c.tmBit = r.chance(50);
  c.rootMotion = r.v(0.5f);
  c.trkOk = r.chance(70);
  c.trkDirOut = r.unit();
  const Vec3 tt = r.v(1.0f), ap = r.v(0.2f);
  c.trkTarget = {T.x + tt.x, T.y + tt.y, T.z + tt.z};
  c.trkOffset = r.v(0.5f);
  c.actorPos = {T.x + ap.x, T.y + ap.y, T.z + ap.z};

  c.wallEnt = r.chance(70);
  c.wallMat = ToMat4(r.rot(), r);
  c.tsm = r.chance(10) ? 0.1f : r.uni(0.0f, 0.2f);
  c.tis = r.chance(20) ? 0.0f : r.chance(3) ? __builtin_nanf("") : r.uni(0.0f, 2.0f);
  c.view = ToMat4(r.rot(), r);
  const Vec3 vo = r.v(1.5f);
  c.view.r[3] = {T.x + vo.x, T.y + vo.y, T.z + vo.z, 1.0f};
  for (Mat4& b : c.bones) {
    b = ToMat4(r.rot(), r);
    const Vec3 o = r.v(0.8f);
    b.r[3] = {o.x, o.y, o.z, 1.0f};
  }
  c.fade = r.chance(30) ? 0 : int16_t(r.next());
  const float k = __builtin_bit_cast(float, 0x3c23d70au), ks[5] = {0.0f, k, -k, 0.009f, 0.011f};
  put_v(d, 0x1c4, r.chance(20) ? r.v(0.012f)
                  : r.chance(10) ? Vec3{ks[r.next() % 5], ks[r.next() % 5], ks[r.next() % 5]}
                                 : r.unit());
  put_f(d, 0x1d8, r.chance(3)    ? __builtin_nanf("")
                  : r.chance(20) ? float(c.fade) * 0x1p-14f
                  : r.chance(10) ? r.uni(-3.0f, 3.0f)
                                 : r.uni(-1.0f, 1.0f));
  d[0x1dc] = r.chance(50);

  c.compA = !r.chance(5);
  c.compB = !r.chance(5);
  c.input = !r.chance(5);
  c.facing = r.unit();
  static const float pmags[] = {0.0f, 0.001f, 0.4f, 0.40000004f, 1.0f, __builtin_nanf(""), 0.02f, 0.019999f};
  c.polarMag = r.chance(30) ? pmags[r.next() % 8] : r.uni(0.0f, 1.0f);
  c.polarAng = r.chance(20) ? float(int(r.next() % 9) - 4) * 0.7853982f : r.uni(-3.5f, 3.5f);
  if (r.chance(3)) {
    const float s = r.chance(50) ? 1.0f : -1.0f;
    c.view.r[2] = {c.env.moverUp.x * s, c.env.moverUp.y * s, c.env.moverUp.z * s, 0.0f};
  }

  for (auto& a : c.tmAns) a = r.chance(6);
  put_f(d, 0x290, r.chance(10) ? c.animTime : r.uni(0.0f, 1.0f));
  c.nearEnd = r.chance(30), c.query = r.chance(50), c.tm1138880 = r.chance(50);
  e.tm7c8 = uint32_t(r.next());
  e.tm7ff = uint8_t(r.next());
  e.hasXform = c.hasXform;
  const Vec3 pos = c.hasXform ? Vec3{T.x, T.y, T.z} : Vec3{-1048576.0f, -1048576.0f, -1048576.0f};
  e.mover460 = r.chance(50);
  e.mover394 = r.v(5.0f);
  e.mover394.y = r.chance(10) ? float(sf(pos.y) - 0.5f) : pos.y - r.uni(-0.5f, 1.5f);
  c.actor8 = uint16_t(r.next()), c.actorC = uint32_t(r.next());
  e.actorId = uint32_t(c.actor8 & 0x7ff) << 20 | (c.actorC & 0xfffff);
  c.contactComp = r.chance(80), c.contactsNull = r.chance(10);
  c.nContacts = int32_t(r.next() % 4);
  for (auto& b : c.contacts) b = uint8_t(r.next());
  for (int i = 0; i < 3; ++i) {
    uint8_t* q = c.contacts + 0x134 * i;
    const Vec3 n = r.chance(50) ? r.near({0, -1, 0}) : r.unit(), a = r.v(2.0f);
    const float s = r.chance(10) ? 0.005f : r.uni(-0.02f, 0.05f);
    put_v(q, 0x104, n), put_v(q, 0x110, a), put_v(q, 0x128, {a.x + n.x * s, a.y + n.y * s, a.z + n.z * s});
  }
  c.crawlObj = r.chance(50), c.obj15040 = r.chance(60), c.target = r.chance(60);
  c.targetPos = r.v(10.0f), c.obj15024 = r.v(10.0f);
  c.edgeOwner = r.chance(80), c.edge227 = r.chance(80), c.edgeFlip = r.chance(50);
  c.edgeN = r.chance(10) ? r.v(1.5f) : r.chance(50) ? r.near(c.stickDir[0]) : r.unit();
  const float es = r.chance(30) ? r.uni(0.7f, 0.8f) : r.uni(-1.0f, 1.0f);
  const Vec3 et = r.v(1.0f);
  c.edgeP = {pos.x + c.edgeN.x * es + et.x, pos.y + c.edgeN.y * es + et.y, pos.z + c.edgeN.z * es + et.z};

  c.enterFlags = uint8_t(r.next() & (r.chance(30) ? 0xf0 : 0xff));
  c.enterHandle = uint32_t(r.next()), c.handleSalt = uint32_t(r.next()), c.l0handle = uint32_t(r.next());
  for (int k = 0; k < 3; ++k) {
    c.entPresent[k] = r.chance(70);
    c.entFlags[k] = uint8_t(r.chance(25) ? 4 : r.next() & 0xfb);
    c.entLen[k] = r.uni(0.1f, 3.0f);
  }
  for (auto& rg : c.range)
    for (float& v : rg) v = r.chance(30) ? -1.0f : r.chance(5) ? __builtin_nanf("") : r.chance(5) ? 0.0f : r.uni(0.0f, 3.0f);
  if (!c.entPresent[1]) c.range[2][0] = r.uni(0.0f, 3.0f);
  c.trkPresent = r.chance(80), c.q1 = r.chance(50), c.q2 = r.chance(50);
  c.trk58 = uint8_t(r.next());

  static const uint32_t others[] = {0xb25a2d0, 0xb232b60, 0xb259fe0, 0xb251ae0, 0xb24e450};
  c.next = r.chance(10) ? 0 : others[r.next() % 5];
  c.nextIsA = uint8_t(r.chance(40) ? 0 : r.next() & 0x7f);
  if (r.chance(30)) c.nextIsA = 0x40;
  c.data24 = r.chance(50) ? 3 : int32_t(r.next() % 6);
  c.trkExit = r.chance(80);

  c.idleRetry = r.chance(50);
  c.env.idleGate = r.chance(50);
  c.actBusy = r.chance(10) ? int32_t(r.next() % 3) : 0;
  c.flagsObj = r.chance(70);
  c.f744 = r.next();
  c.graph48 = r.next();
  c.aimYaw = r.uni(-3.2f, 3.2f), c.aimPitch = r.uni(-1.6f, 1.6f);
  c.idleGate2 = r.chance(50);
  if (r.chance(10)) c.view.r[2].y = 0.0f;
}

void setup_original(const Case& c, uint8_t* drv) {
  std::memcpy(drv, c.drv, sizeof c.drv);
  const MoveEnv& e = c.env;
  void* p;
  p = g_actor, std::memcpy(drv + 0x10, &p, 8);
  p = e.hasObj ? (void*)&g_obj118 : nullptr, std::memcpy(drv + 0x118, &p, 8);
  p = g_animobj, std::memcpy(drv + 0x120, &p, 8);
  p = g_cache, std::memcpy(drv + 0x128, &p, 8);
  std::memset(g_actor, 0, sizeof g_actor);
  g_xform = e.xform;
  p = c.hasXform ? (void*)&g_xform : nullptr, std::memcpy(g_actor, &p, 8);
  p = g_faceobj, std::memcpy(g_cache + 0xf0, &p, 8);
  p = g_mover, std::memcpy(g_cache + 0xf8, &p, 8);
  p = e.hasTracker ? (void*)g_trkobj : nullptr, std::memcpy(g_cache + 0x250, &p, 8);
  put_v(g_mover, 0x2f8, e.mover2f8);
  put_v(g_mover, 0x5c8, e.moverRates);
  put_v(g_mover, 0x60c, e.moverUp);
  g_animobj[0xa0] = uint8_t(e.animA0 | 0x10);
  g_animobj[0xa8] = uint8_t(e.animA8 | 0x20);
  put_f(g_crawltrk, 0x50, e.tracker50);
  std::memcpy((void*)RVA(0xc10e6a0), &e.gameTimeScale, 8);
  std::memcpy((void*)RVA(0xb25ad30), &e.mode, 4);

  p = g_drvvt, std::memcpy(drv, &p, 8);
  p = g_schema, std::memcpy(drv + 0xf8, &p, 8);
  p = g_tm, std::memcpy(drv + 0x110, &p, 8);
  std::memcpy(g_tm + 0x7c0, &e.tm7c0, 4);
  std::memcpy(g_phaseent, &c.phaseHash, 4);
  put_v(g_phaseent, 0x3d0, c.phaseF);
  put_f(g_l0ent, 0x3f4, c.l0phase);
  put_f(g_l0ent, 0x400, c.l0len);
  put_v(g_mover, 0x2d4, e.moverPos);
  put_v(g_mover, 0x2e0, e.moverNormal);
  put_v(g_mover, 0x304, e.moverStep);
  put_v(g_mover, 0x3c4, e.moverPrev);
  put_f(g_mover, 0x44c, e.moverDt);
  obj_word(0x80) = c.obj80;
  obj_word(0x84) = c.obj84;
  *(uint8_t*)RVA(0x99e8375) = e.altClip;
  g_nField = 0;

  p = g_schema, std::memcpy(drv + 0xf0, &p, 8);
  p = g_lookobj, std::memcpy(g_cache + 0x2c8, &p, 8);
  p = &g_view, std::memcpy(g_cache + 0x108, &p, 8);
  std::memset(g_xformobj.pad, 0, sizeof g_xformobj.pad);
  xform_fade() = c.fade;
  p = g_input, std::memcpy(g_compB + 0x50, &p, 8);
  if (!c.input) std::memset(g_compB + 0x50, 0, 8);
  g_nBone = 0;

  g_odrv = drv;
  p = g_animobj, std::memcpy(g_cache + 0x50, &p, 8);
  std::memcpy(g_tm + 0x7c8, &e.tm7c8, 4);
  g_tm[0x7ff] = e.tm7ff;
  g_mover[0x460] = e.mover460;
  put_v(g_mover, 0x394, e.mover394);
  std::memcpy(g_actor + 8, &c.actor8, 2);
  std::memcpy(g_actor + 0xc, &c.actorC, 4);
  p = c.crawlObj ? (void*)g_crawlobj : nullptr, std::memcpy(g_cache + 0x258, &p, 8);
  g_crawlobj[0x15040] = c.obj15040;
  put_v(g_crawlobj, 0x15024, c.obj15024);
  put_v(g_target, 4, c.targetPos);
  p = c.edgeOwner ? (void*)g_edgeowner : nullptr, std::memcpy(g_cache + 0x298, &p, 8);
  g_edgerec[0x225] = c.edgeFlip;
  g_edgerec[0x227] = c.edge227;
  put_v(g_edgerec, 0x134, c.edgeP);
  put_v(g_edgerec, 0x158, c.edgeN);

  g_enterarg[0x54] = c.enterFlags;
  for (int k = 0; k < 3; ++k) g_ents[k][4] = c.entFlags[k], put_f(g_ents[k], 0x400, c.entLen[k]);
  g_crawltrk[0x58] = c.trk58;
  std::memcpy(g_exitdata + 0x24, &c.data24, 4);

  *(uint8_t*)RVA(0xb69b7b5) = e.idleGate;
  p = c.flagsObj ? (void*)g_flagobj : nullptr, std::memcpy(g_cache + 0xd0, &p, 8);
  std::memcpy(g_flagobj + 0x744, &c.f744, 4);
  std::memcpy(g_animobj + 0x48, &c.graph48, 4);
  p = &g_aim, std::memcpy(g_cache + 0x118, &p, 8);
  std::memcpy(g_actionstate + 0x1f0, &c.actBusy, 4);
}

std::string fmt_call(const Call& c) {
  std::string s = kNames[c.kind];
  char b[32];
  for (uint32_t x : c.w) std::snprintf(b, sizeof b, " %08x", x), s += b;
  return s;
}

}  // namespace

int main(int argc, char** argv) {
  const long N = argc > 1 ? std::atol(argv[1]) : 200000;
  load_images();
  thread_setup();
  patch_all();
  *(Mat4*)RVA(0xa019980) = kIdentity;
  for (int k = 0; k < 3; ++k) *(float*)RVA(0xac3cc60 + 4 * k) = -1048576.0f;
  if (*(int32_t*)RVA(0xc349cf0) != 0) std::abort();
  auto orig = (MSABI void (*)(void*, float))RVA(0x13ee5e0);
  auto origB = (MSABI void (*)(void*, float))RVA(0x13dca40);
  auto origBase = (MSABI void (*)(void*))RVA(0x13dbf30);
  auto origCheck = (MSABI bool (*)(void*))RVA(0x13ea460);
  auto origEnter = (MSABI void (*)(void*, void*))RVA(0x13e9ff0);
  long nEnter = 0, nEnterForce = 0, nEnterFlip = 0, nEnterResteer = 0, nEnterAim = 0, nExitReset = 0;
  auto origExit = (MSABI void (*)(void*, void*, void*))RVA(0x13eadf0);
  auto origIdleAct = (MSABI void (*)(void*))RVA(0x13e7e60);
  auto origIdleEnter = (MSABI void (*)(void*, void*))RVA(0x13e7eb0);
  auto origIdleCheck = (MSABI bool (*)(void*))RVA(0x13e7f10);
  auto origIdleB = (MSABI void (*)(void**, int))RVA(0x13e8960);
  auto origIdleExit = (MSABI void (*)(void*, void*, void*))RVA(0x13e7ee0);
  long nIdleTaken = 0, nIdleB = 0, nIdleTm = 0, nIdleLast = 0, nIdleEdge = 0, nIdleStick = 0, nIdle660 = 0;
  long nTaken = 0, nTmCalls = 0, nEdge = 0, nEdgeStick = 0, nEdgeCam = 0, nPost = 0, nReq = 0, nLast = 0;
  long nStickDir = 0;
  long nB = 0, nSendB = 0, nSetFade = 0, nWallId = 0;

  long nAnim = 0, nBad = 0, nCalls = 0, nSteerStick = 0, nSteerCam = 0, nForced = 0, nRand = 0, nTrk = 0, nRev = 0;
  long nMode[3] = {}, nSpeed[3] = {}, nPhase = 0, nAim = 0, nTarget = 0, nRootM = 0, nQuery = 0;
  Rng r(1);
  alignas(16) uint8_t odrv[0x2a8];
  for (long i = 0; i < N; ++i) {
    make_case(r, g_case);
    setup_original(g_case, odrv);
    g_olog = Log{};
    orig(odrv, g_case.dt);
    nRev += odrv[0x2a5];
    int32_t smode;
    std::memcpy(&smode, odrv + 0x1e8, 4);
    if (smode >= 0x17 && smode <= 0x19) nSpeed[smode - 0x17]++;

    MoveLocal pd;
    std::memcpy((void*)&pd, g_case.drv, sizeof pd);
    std::memcpy((uint8_t*)&pd + 0x10, odrv + 0x10, 8);
    std::memcpy((uint8_t*)&pd + 0x118, odrv + 0x118, 8);
    std::memcpy((uint8_t*)&pd + 0x120, odrv + 0x120, 8);
    std::memcpy((uint8_t*)&pd + 0x128, odrv + 0x128, 8);
    for (size_t o : {0x0, 0xf0, 0xf8, 0x110}) std::memcpy((uint8_t*)&pd + o, odrv + o, 8);
    PortWorld pw;
    Frame(pd, g_case.dt, g_case.env, pw);
    if (g_case.hasXform) {
      ++nB;
      origB(odrv, g_case.dt);
      PhaseB(pd.b, g_case.dt, g_case.env.xform, pw);
    }
    origBase(odrv);
    BaseMotion(pd.b, pw);
    const size_t nPre = g_olog.calls.size();
    bool exitBad = false;
    const bool oTaken = origCheck(odrv);
    const bool pTaken = CheckTransitions(pd, g_case.env, pw);
    nTaken += oTaken;
    const size_t nPre2 = g_olog.calls.size();
    if (g_case.env.hasObj) {
      g_inEnter = true;
      origEnter(odrv, g_enterarg);
      g_inEnter = false;
      OnEnter(pd, g_case.enterFlags, g_case.env, pw);
      ++nEnter;
      nEnterForce += pd.forceFace;
      nEnterFlip += pd.objFlip;
      nEnterResteer += pd.resteer;
      for (size_t k = nPre2; k < g_olog.calls.size(); ++k) nEnterAim += g_olog.calls[k].kind == kObjPos;
    }
    {
      const size_t nPre3 = g_olog.calls.size();
      put_f(g_crawltrk, 0x50, 1.5f);
      g_inExit = true;
      origExit(odrv, g_case.next ? (void*)RVA(g_case.next) : nullptr, g_exitdata);
      g_inExit = false;
      OnExit({g_case.next, g_case.data24}, pw);
      for (size_t k = nPre3; k < g_olog.calls.size(); ++k) nExitReset += g_olog.calls[k].kind == kCamExit;
      uint32_t t50;
      std::memcpy(&t50, g_crawltrk + 0x50, 4);
      exitBad = t50 != (pw.trk50Set ? 0u : 0x3fc00000u);
    }
    bool oIdle, pIdle, actBad;
    {
      IdleLocal pi;
      std::memcpy((void*)&pi, &pd, sizeof pi);
      void* vt = g_idlevt;
      std::memcpy(odrv, &vt, 8), std::memcpy((void*)&pi, &vt, 8);
      odrv[0x1e8] = pi.retry = g_case.idleRetry;
      odrv[0x25] = ((uint8_t*)&pi)[0x25] = 1;
      const size_t nPre4 = g_olog.calls.size();
      origIdleAct(odrv);
      IdleActivate(pi, g_case.env, pw);
      actBad = std::memcmp(odrv, &pi, sizeof pi) != 0 || *(uint32_t*)(g_animobj + 0x48) != pw.graph48 ||
               *(uint32_t*)(g_flagobj + 0x744) != pw.f744;
      *(uint8_t*)RVA(0xb69b7b5) = g_case.idleGate2;
      MoveEnv e2 = g_case.env;
      e2.idleGate = g_case.idleGate2;
      origIdleEnter(odrv, g_enterarg);
      IdleOnEnter(pi, pw);
      oIdle = origIdleCheck(odrv);
      pIdle = IdleCheckTransitions(pi, e2, pw);
      nIdleTaken += oIdle;
      if (g_case.hasXform) {
        void* list[2] = {odrv, nullptr};
        origIdleB(list, 1);
        IdleFrame(pi, g_case.env.xform, pw);
        ++nIdleB;
      }
      g_inExit = true;
      origIdleExit(odrv, g_case.next ? (void*)RVA(g_case.next) : nullptr, g_exitdata);
      g_inExit = false;
      IdleOnExit({g_case.next, g_case.data24}, pw);
      for (size_t k = nPre4; k < g_olog.calls.size(); ++k) {
        nIdleTm += g_olog.calls[k].kind == kTm;
        nIdleLast += g_olog.calls[k].kind == kTm && g_olog.calls[k].w[0] == 0x538;
        nIdleEdge += g_olog.calls[k].kind == kEdge && g_case.edge227;
        nIdleStick += g_olog.calls[k].kind == kStick;
        nIdle660 += g_olog.calls[k].kind == kTm && g_olog.calls[k].w[0] == 0x660;
      }
      std::memcpy((void*)&pd, &pi, sizeof pi);
    }
    for (size_t k = nPre; k < nPre2; ++k) {
      const Call& cl = g_olog.calls[k];
      nTmCalls += cl.kind == kTm;
      nEdge += cl.kind == kEdge && g_case.edge227;
      nEdgeStick += cl.kind == kStick;
      nEdgeCam += cl.kind == kCam;
      nPost += cl.kind == kPost;
      nReq += cl.kind == kTarget;
      nLast += cl.kind == kTm && cl.w[0] == 0x250;
    }

    nCalls += (long)g_olog.calls.size();
    for (size_t k = 0; k < nPre; ++k) {
      const Call& cl = g_olog.calls[k];
      nSteerStick += cl.kind == kStick && cl.w[0] == 0;
      nRand += cl.kind == kRand;
      nTrk += cl.kind == kTrkSteer;
      nForced += cl.kind == kFace;
      nAnim += cl.kind == kAnim;
      nPhase += cl.kind == kPhaseClip;
      nAim += cl.kind == kObjPos;
      nTarget += cl.kind == kObjTarget;
      nRootM += cl.kind == kRootMotion;
      nQuery += cl.kind == kTrkQuery;
      nSendB += cl.kind == kSendB;
      nSetFade += cl.kind == kSetFade;
      nWallId += cl.kind == kWallEnt && !g_case.wallEnt;
      nStickDir += cl.kind == kStickPolar && g_case.polarMag > 0.4f;
    }
    nSteerCam += g_olog.nCam > 0;
    if (g_olog.nCam) nMode[g_case.env.mode]++;

    bool bad = std::memcmp(odrv, &pd, sizeof pd) != 0 || !(g_olog.calls == pw.log.calls) ||
               obj_word(0x80) != pw.obj80 || obj_word(0x84) != pw.obj84 || xform_fade() != pw.fade ||
               oTaken != pTaken || g_crawltrk[0x58] != pw.trk58 || exitBad ||
               oIdle != pIdle || *(uint32_t*)(g_flagobj + 0x744) != pw.f744 ||
               *(uint32_t*)(g_animobj + 0x48) != pw.graph48 || actBad;
    if (bad) {
      if (nBad < 5) {
        std::printf("case %ld mismatch (obj +0x80 %x/%x +0x84 %x/%x, taken %d/%d) look %a %a %a\n", i,
                    obj_word(0x80), pw.obj80, obj_word(0x84), pw.obj84, oTaken, pTaken, pd.b.look.x, pd.b.look.y,
                    pd.b.look.z);
        for (size_t o = 0; o < sizeof pd; o += 4)
          if (std::memcmp(odrv + o, (uint8_t*)&pd + o, 4)) {
            uint32_t a, b;
            std::memcpy(&a, odrv + o, 4), std::memcpy(&b, (uint8_t*)&pd + o, 4);
            std::printf("  +0x%03zx orig %08x (%g) port %08x (%g)\n", o, a, __builtin_bit_cast(float, a), b,
                        __builtin_bit_cast(float, b));
          }
        const size_t n = std::max(g_olog.calls.size(), pw.log.calls.size());
        for (size_t k = 0; k < n; ++k) {
          const std::string a = k < g_olog.calls.size() ? fmt_call(g_olog.calls[k]) : "-";
          const std::string b = k < pw.log.calls.size() ? fmt_call(pw.log.calls[k]) : "-";
          if (a != b) std::printf("  call %zu\n    orig %s\n    port %s\n", k, a.c_str(), b.c_str());
        }
      }
      ++nBad;
    }
  }
  std::printf("wallcrawl move batch 0x13ee5e0: %ld cases, %ld engine calls (stick steer %ld, camera steer %ld "
              "[mode 0/1/2 %ld/%ld/%ld], facing requests %ld, anim time %ld, random nudges %ld, tracker steers %ld, "
              "reversed %ld, speed mode 17/18/19 %ld/%ld/%ld, clip phase %ld, aim tests %ld, aim targets %ld, root "
              "motion %ld, tracker queries %ld), %ld mismatches\n",
              N, nCalls, nSteerStick, nSteerCam, nMode[0], nMode[1], nMode[2], nForced, nAnim, nRand, nTrk, nRev,
              nSpeed[0], nSpeed[1], nSpeed[2], nPhase, nAim, nTarget, nRootM, nQuery, nBad);
  std::printf("wallcrawl phase B 0x13dca40 (after the batch): %ld cases, %ld phase messages, %ld fade writes, %ld "
              "identity walls\n",
              nB, nSendB, nSetFade, nWallId);
  std::printf("wallcrawl base motion 0x13dbf30 (after phase B): %ld cases, %ld stick directions\n", N, nStickDir);
  std::printf("wallcrawl move transitions 0x13ea460 (last): %ld cases, %ld taken, %ld transition calls, %ld reached "
              "the last, %ld ceiling events, %ld target requests, %ld edge records (steer: stick %ld, camera %ld)\n",
              N, nTaken, nTmCalls, nLast, nPost, nReq, nEdge, nEdgeStick, nEdgeCam);
  std::printf("wallcrawl move OnEnter 0x13e9ff0 (after the transitions, with an object): %ld cases, %ld forced "
              "facings, %ld aim tests, %ld objFlip, %ld resteers\n",
              nEnter, nEnterForce, nEnterAim, nEnterFlip, nEnterResteer);
  std::printf("wallcrawl move OnExit 0x13eadf0 (last): %ld cases, %ld camera/look resets\n", N, nExitReset);
  std::printf("wallcrawl idle (after the move, same driver): %ld cases of activation 0x13e7e60, OnEnter 0x13e7eb0, "
              "CheckTransitions 0x13e7f10 (%ld taken, %ld transition calls, %ld retries, %ld reached the last, %ld edge "
              "records, %ld stick steers), batch B 0x13e8960 (%ld with a transform), OnExit 0x13e7ee0\n",
              N, nIdleTaken, nIdleTm, nIdle660, nIdleLast, nIdleEdge, nIdleStick, nIdleB);
  return nBad ? 1 : 0;
}
