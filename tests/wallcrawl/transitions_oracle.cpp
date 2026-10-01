// Oracle test of port/wallcrawl/transitions.cpp: runs the original HeroTransitionManager wall crawl transitions
// Idle 0x1123360, Move 0x1123510, ToJump 0x1125ff0, ToFall 0x1126250, ToStand 0x11266f0, FromWallRun 0x1123280 and
// Corner 0x1124820 from Spider-Man2.exe (mapped at 0x140000000) with the request constructors, the fills
// 0x13db530 / 0x13e22e0 / 0x13db7c0 / 0x13deb60 / 0x13dec00 / 0x13deb10, the inverse, basis, cosine, angle and
// direction-test leaves real and every engine call (components, perch velocity, entity lookups and handles,
// platform up, camera, stick, camera steer, tracker, buttons, volumes, gravity, swing jump, current state, perch
// normal, corner records, entity space, shaft lanes, the rail mount, moving-platform transforms,
// RequestTransition) patched to a recorder that answers from the case; the port answers from the same case.
// Compared: the return value, the ordered call logs with their arguments and the request fields. Needs the game
// files.
// Usage: wallcrawl_transitions_oracle [cases] [seed]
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
#include "msm2/wallcrawl_transitions.h"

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
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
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
      case 4: return __builtin_bit_cast(float, 0x7fc00000u | uint32_t(next() & 0xffff));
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
  // A unit vector whose dot with (0,1,0) sits near one of the direction-test thresholds.
  Vec3 updot() {
    static const float k[] = {0.75f, 0.85f, -0.75f, -0.85f, 0.0f, 1.0f, -1.0f, 0.95f, -0.95f, 0.25f, -0.25f};
    float y = k[next() % 11];
    if (chance(50)) y = __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, y) + uint32_t(next() % 3) - 1);
    float h = std::sqrt(std::fmax(0.0f, 1.0f - y * y));
    float a = uni(0.0f, 6.2831853f);
    return {h * std::cos(a), y, h * std::sin(a)};
  }
};

// ---- the case -----------------------------------------------------------------------------------------------

struct Case {
  int mode;  // 0 Idle, 1 Move, 2 ToJump, 3 ToFall, 4 ToStand, 5 FromWallRun, 6 Corner
  TransInput in;
  // arguments
  float rate;
  bool idleEnt, hasPose, any, constrain, force, jump, noGate;
  uint32_t idleEntId, clip;
  Mat4 pose;
  Vec3 standDir;
  // actor
  bool hasXform;
  Mat4 xf;
  Vec3 scale;
  Mat4 actorM;
  bool compPerch, compTracker, compGround, compBody;
  Vec3 perchVel;
  float t50, f160;
  // entities
  uint32_t h88;  // [cache+0x100] +0x88
  bool entPresent, entXform;
  uint32_t entId, resolved;
  Mat4 W;
  // move
  Vec3 P, moverUp, mover2f8, moverNormal;
  float f6dc;
  bool cam;
  Mat4 camM;
  Vec3 stick, steer;
  bool trk, trkReady, trkSteer;
  Vec3 trkDir;
  float trkMag, trkAng;
  // buttons and the rest
  bool pressJump, pressZip, e38, noVol;
  float gravity;
  bool swingRet, hasState, isPerch;
  Vec3 perchN, entPoint, entDir, standPt;
  CornerRecord rec[3];
  Vec3 cornerUp;
  float cornerDeg;
  // from the wall run
  Vec3 wrPoint, wrNormal, wrDir;
  uint32_t wrEntity;
  bool lane, hres;
  uint8_t laneFlag;
  // corner
  bool tm568, cornerVol, prompt, edgeEnt, moving;
  int32_t promptN;
  uint32_t edgeId;
  Vec3 cpt[3], cdir[2], mpt[3], mdir[2];
  bool reqRet;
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
  kComp, kPerchVel, kHandle, kLookup, kLookup2, kHasXform, kEntMatrix, kResolve, kPlatformUp, kCamXf, kStick,
  kCamSteer, kTrkReady, kTrkSteer, kActorMatrix, kPressed, kConsume, kNoVol, kGravity, kSwingJump, kHasState,
  kIsA, kPerchNormal, kEntPoint, kEntDir, kHandle3c, kCorner, kRequest, kNoVolAt, kShaft, kHRes,
  kTm568, kCornerVol, kEdgeEnt, kMoving, kMovPoint, kMovDir
};
const char* kNames[] = {"Comp",      "PerchVel",  "Handle",    "Lookup",      "Lookup2",   "HasXform",
                        "EntMatrix", "Resolve",   "PlatformUp", "CamXf",      "Stick",     "CamSteer",
                        "TrkReady",  "TrkSteer",  "ActorMatrix", "Pressed",   "Consume",   "NoVol",
                        "Gravity",   "SwingJump", "HasState",  "IsA",         "PerchNormal", "EntPoint",
                        "EntDir",    "Handle3c",  "Corner",    "Request",   "NoVolAt",   "Shaft",
                        "HRes",      "Tm568",     "CornerVol", "EdgeEnt",     "Moving",    "MovPoint",
                        "MovDir"};

struct Log {
  std::vector<Call> calls;
  void add(int kind, std::vector<uint32_t> w = {}) { calls.push_back({kind, std::move(w)}); }
};
Log g_olog;

uint32_t b8(uint64_t v) { return uint32_t(v & 0xff); }
uint32_t b32(uint64_t v) { return uint32_t(v); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }
void put_vec(uint8_t* base, size_t off, const Vec3& v) { std::memcpy(base + off, &v, 12); }

// ---- original-side fakes ------------------------------------------------------------------------------------

alignas(16) uint8_t g_tm[0xc00];
void* g_tmvt[0x120];
struct Actor {
  void* xf;
  uint8_t pad[0x200];
};
Actor g_actor;
alignas(16) uint8_t g_xform[0x100];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_comp100[0x100];
struct FakeObj {
  void** vt;
  uint8_t pad[0xe40];
};
void* g_smvt[0x20];
FakeObj g_sm;
void* g_camvt[0x20];
FakeObj g_cam;
void* g_statevt[0x20];
FakeObj g_state;
uint8_t g_clsToken[0x10];
alignas(16) uint8_t g_trk2[0x40];
alignas(16) uint8_t g_hunter2[0x2400];
uint8_t g_buttons[0x10];
alignas(16) uint8_t g_compPerch[0x100], g_compTracker[0x100], g_compGround[0x100], g_compBody[0x200];
alignas(16) uint8_t g_ent[0x40];       // the crawl entity: +8 / +0xc give its id
alignas(16) uint8_t g_idleEnt[0x40];   // the Idle argument
alignas(16) uint8_t g_standEnt[0x40];  // the corner record's entity
struct FillEnt {
  uint32_t handle;
};
FillEnt g_fillEnt;
alignas(16) uint8_t g_req[0x100];
uint32_t g_reqCls;
bool g_reqSeen;

void set_id(uint8_t* e, uint32_t id) {
  uint16_t hi = uint16_t(id >> 20);
  uint32_t lo = id & 0xfffff;
  std::memcpy(e + 8, &hi, 2);
  std::memcpy(e + 0xc, &lo, 4);
}
uint32_t id_of(const void* e) {
  if (!e) return 0;
  uint16_t hi;
  uint32_t lo;
  std::memcpy(&hi, (const uint8_t*)e + 8, 2);
  std::memcpy(&lo, (const uint8_t*)e + 0xc, 4);
  return uint32_t(hi & 0x7ff) << 20 | (lo & 0xfffff);
}
// Ids the fake entities can carry.
uint32_t mkid(Rng& r) { return uint32_t(r.next() & 0x7fffffff) | 1; }

MSABI void* o_comp(void* base, void* cls) {
  if (base != (uint8_t*)&g_actor + 0x80 && base != (uint8_t*)&g_actor + 0x58) std::abort();
  uint32_t t = uint32_t((uint64_t)cls - g_exe.base);
  g_olog.add(kComp, W(t));
  const Case& c = g_case;
  switch (t) {
    case 0xb21dc00: return c.compPerch ? g_compPerch : nullptr;
    case 0xb1f4bb0: return c.compTracker ? g_compTracker : nullptr;
    case 0xb6a8850: return c.compGround ? g_compGround : nullptr;
    case 0xb6a8a60: return c.compBody ? g_compBody : nullptr;
  }
  std::abort();
}
MSABI Vec3* o_perchvel(void* comp, Vec3* out) {
  if (comp != g_compPerch) std::abort();
  g_olog.add(kPerchVel);
  *out = g_case.perchVel;
  return out;
}
MSABI void o_fromentity(uint8_t* out, void* e) {
  uint32_t id = id_of(e);
  g_olog.add(kHandle, W(id));
  uint32_t z = 0;
  std::memcpy(out, &id, 4);
  std::memcpy(out + 4, &z, 4);
}
MSABI void* o_lookup(const uint32_t* h) {
  if (h != (const uint32_t*)(g_comp100 + 0x88)) std::abort();
  g_olog.add(kLookup, W(*h));
  return g_case.entPresent ? g_ent : nullptr;
}
MSABI void* o_lookup2(const uint32_t* h) {
  g_olog.add(kLookup2, W(*h));
  return g_case.entPresent && *h == g_case.entId ? g_ent : nullptr;
}
MSABI void* o_hasxform(void* e) {
  g_olog.add(kHasXform);
  return e && g_case.entXform ? (void*)g_ent : nullptr;
}
MSABI Mat4* o_matrix(void* e, Mat4* out) {
  if (e == &g_actor) {
    g_olog.add(kActorMatrix);
    *out = g_case.actorM;
  } else {
    if (e != g_ent) std::abort();
    g_olog.add(kEntMatrix);
    *out = g_case.W;
  }
  return out;
}
MSABI void o_resolve(uint8_t* out, const uint32_t* id) {
  g_olog.add(kResolve, W(*id));
  uint32_t z = 0;
  std::memcpy(out, &g_case.resolved, 4);
  std::memcpy(out + 4, &z, 4);
}
MSABI Vec3* o_platformup(Vec3* out, void* actor) {
  if (actor != &g_actor) std::abort();
  g_olog.add(kPlatformUp);
  *out = g_case.P;
  return out;
}
MSABI Mat4* o_camxf(void* cam, Mat4* tmp) {
  if (cam != &g_cam) std::abort();
  g_olog.add(kCamXf);
  *tmp = g_case.camM;
  return tmp;
}
MSABI Vec3* o_stick(Vec3* out, void* actor, float* mag, float* ang, uint64_t realign, float window, float dz,
                    const Vec3* up, uint64_t hx, uint64_t hy, uint64_t noov, uint64_t snap, uint64_t halve) {
  if (actor != &g_actor) std::abort();
  g_olog.add(kStick, W(uint32_t(mag != nullptr), uint32_t(ang != nullptr), b8(realign), fb(window), fb(dz), *up,
                       b32(hx), b32(hy), b8(noov), b8(snap), b32(halve)));
  *out = g_case.stick;
  return out;
}
MSABI Vec3* o_camsteer(Vec3* out, void* actor, const Mat3* B, float ang) {
  if (actor != &g_actor) std::abort();
  g_olog.add(kCamSteer, W(*B, fb(ang)));
  *out = g_case.steer;
  return out;
}
MSABI bool o_trkready(void* t) {
  if (t != g_trk2) std::abort();
  g_olog.add(kTrkReady);
  return g_case.trkReady;
}
MSABI bool o_trksteer(void* t, const Vec3* pos, Vec3* dir, float* mag, uint64_t a5, float a6, const Vec3* v2f8,
                      float* ang) {
  if (t != g_trk2) std::abort();
  g_olog.add(kTrkSteer, W(*pos, *dir, fb(*mag), b8(a5), fb(a6), *v2f8, fb(*ang)));
  *dir = g_case.trkDir, *mag = g_case.trkMag, *ang = g_case.trkAng;
  return g_case.trkSteer;
}
MSABI bool o_pressed(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kPressed, W(hash, fb(win), b8(a), b8(c)));
  return hash == 0xd69724b0 ? g_case.pressJump : g_case.pressZip;
}
MSABI void o_consume(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kConsume, W(hash, fb(win), b8(a), b8(c)));
}
MSABI bool o_novol(const Vec3* p, const Vec3* n) {
  g_olog.add(kNoVol, W(*p, *n));
  return g_case.noVol;
}
MSABI bool o_novolat(const Vec3* p, const Vec3* n) {
  if (n) std::abort();
  g_olog.add(kNoVolAt, W(*p));
  return g_case.noVol;
}
alignas(16) uint8_t g_lane[0x20];
MSABI void* o_shaft(const Vec3* pos) {
  if (pos != (const Vec3*)(g_tm + 0x710)) std::abort();
  g_olog.add(kShaft, W(*pos));
  return g_case.lane ? g_lane : nullptr;
}
MSABI uint8_t o_shaftflag(void* lane) {
  if (lane != g_lane) std::abort();
  return g_case.laneFlag;
}
MSABI void* o_hres(const uint32_t* h) {
  g_olog.add(kHRes, W(*h));
  return g_case.hres ? g_ent : nullptr;
}
MSABI float o_gravity(void* actor) {
  if (actor != &g_actor) std::abort();
  g_olog.add(kGravity);
  return g_case.gravity;
}
MSABI bool o_swingjump(void* tm, const Vec3* dir, const uint8_t* jd, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  uint32_t j0, j18, j1c;
  std::memcpy(&j0, jd, 4);
  std::memcpy(&j18, jd + 0x18, 4);
  std::memcpy(&j1c, jd + 0x1c, 4);
  g_olog.add(kSwingJump, W(*dir, j0, j18, j1c, b8(a), b32(b)));
  return g_case.swingRet;
}
MSABI void* o_curstate(void* sm, uint64_t a) {
  if (sm != &g_sm) std::abort();
  g_olog.add(kHasState, W(b8(a)));
  return g_case.hasState ? &g_state : nullptr;
}
MSABI void* o_statecls(void* st) {
  if (st != &g_state) std::abort();
  return g_clsToken;
}
MSABI bool o_isa(void* cls, void* target) {
  if (cls != g_clsToken) std::abort();
  uint32_t t = uint32_t((uint64_t)target - g_exe.base);
  g_olog.add(kIsA, W(t));
  return g_case.isPerch && t == 0xb25b030;
}
MSABI Vec3* o_perchnormal(void* st, Vec3* out) {
  if (st != &g_state) std::abort();
  g_olog.add(kPerchNormal);
  *out = g_case.perchN;
  return out;
}
MSABI void* o_fillent(const uint32_t* h) {
  g_fillEnt.handle = *h;
  return &g_fillEnt;
}
MSABI Vec3* o_entpoint(Vec3* out, const Vec3* p, FillEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntPoint, W(e->handle, *p));
  *out = g_case.entPoint;
  return out;
}
MSABI Vec3* o_entdir(Vec3* out, const Vec3* d, FillEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntDir, W(e->handle, *d));
  *out = g_case.entDir;
  return out;
}
MSABI void o_handle3c(uint8_t*, FillEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kHandle3c, W(e->handle));
}
MSABI const CornerRecord* o_corner(void* hunter, uint32_t id) {
  if (hunter != g_hunter2) std::abort();
  g_olog.add(kCorner, W(id));
  int k = id == 0 ? 0 : id == 1 ? 1 : id == 7 ? 2 : -1;
  if (k < 0) std::abort();
  return &g_case.rec[k];
}
MSABI void* o_standlookup(const uint32_t* h) {
  g_olog.add(kLookup, W(*h));
  set_id(g_standEnt, *h);
  return g_standEnt;
}
// 0x1402fb0(req, &point, entity): +0x2c = 0x35361d0 entity point, +0x24 = EntityHandle_FromEntity.
MSABI void o_standfill(uint8_t* req, const Vec3* p, void* e) {
  if (e != g_standEnt) std::abort();
  uint32_t id = id_of(e);
  g_olog.add(kEntPoint, W(id, *p));
  put_vec(req, 0x2c, g_case.standPt);
  o_fromentity(req + 0x24, e);
}
MSABI bool o_tm568(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm568);
  return g_case.tm568;
}
MSABI bool o_cornervol(const Vec3* p) {
  g_olog.add(kCornerVol, W(*p));
  return g_case.cornerVol;
}
alignas(16) uint8_t g_edgeEnt[0x40];
alignas(16) uint8_t g_prompt[0x1500];
struct MovingObj {
  void** vt;
};
void* g_movingvt[0x10];
MovingObj g_moving;
int g_ocpt, g_ocdir, g_ompt, g_omdir;
MSABI void* o_edgeent(const uint32_t* h) {
  g_olog.add(kEdgeEnt, W(*h));
  return g_case.edgeEnt ? g_edgeEnt : nullptr;
}
MSABI void* o_movingcomp(void* e) {
  g_olog.add(kMoving, W(uint32_t(e != nullptr)));
  return e && g_case.moving ? &g_moving : nullptr;
}
MSABI Vec3* o_movpoint(void* o, Vec3* out, const Vec3* p, uint64_t a) {
  if (o != &g_moving) std::abort();
  g_olog.add(kMovPoint, W(*p, b32(a)));
  *out = g_case.mpt[g_ompt++];
  return out;
}
MSABI Vec3* o_movdir(void* o, Vec3* out, const Vec3* p, const Vec3* n, uint64_t a) {
  if (o != &g_moving) std::abort();
  g_olog.add(kMovDir, W(*p, *n, b32(a)));
  *out = g_case.mdir[g_omdir++];
  return out;
}
MSABI Vec3* o_cpoint(Vec3* out, const Vec3* p, FillEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntPoint, W(e->handle, *p));
  *out = g_case.cpt[g_ocpt++];
  return out;
}
MSABI Vec3* o_cdir(Vec3* out, const Vec3* d, FillEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kEntDir, W(e->handle, *d));
  *out = g_case.cdir[g_ocdir++];
  return out;
}
MSABI bool o_request(void* sm, void* cls, const uint8_t* q) {
  if (sm != &g_sm) std::abort();
  g_reqCls = uint32_t((uint64_t)cls - g_exe.base);
  g_olog.add(kRequest, W(g_reqCls));
  std::memcpy(g_req, q, 0xa0);
  g_reqSeen = true;
  return g_case.reqRet;
}

void install() {
  // Idle 0x1123360
  patch_call(0x11233f8, (void*)&o_fromentity);
  patch_call(0x1123441, (void*)&o_comp);
  patch_call(0x112344f, (void*)&o_comp);
  patch_call(0x1123461, (void*)&o_perchvel);
  // Move 0x1123510 and its fill 0x13db530
  patch_call(0x11235b0, (void*)&o_lookup);
  patch_call(0x13db558, (void*)&o_lookup2);
  patch_call(0x13db563, (void*)&o_hasxform);
  patch_call(0x13db5d3, (void*)&o_matrix);
  patch_call(0x13db715, (void*)&o_resolve);
  for (uint64_t s : {0x112360d, 0x1123618, 0x1123bed, 0x1123bf8}) patch_call(s, (void*)&o_comp);
  patch_call(0x1123664, (void*)&o_platformup);
  patch_call(0x1123a1b, (void*)&o_stick);
  patch_call(0x1123a36, (void*)&o_camsteer);
  patch_call(0x1123a64, (void*)&o_trkready);
  patch_call(0x1123af1, (void*)&o_trksteer);
  patch_call(0x1123b69, (void*)&o_matrix);
  patch_call(0x1123c09, (void*)&o_perchvel);
  // ToJump 0x1125ff0
  for (uint64_t s : {0x1126069, 0x112609a}) patch_call(s, (void*)&o_pressed);
  for (uint64_t s : {0x11260d8, 0x11260e3}) patch_call(s, (void*)&o_comp);
  patch_call(0x112618d, (void*)&o_lookup);
  patch_call(0x11261a7, (void*)&o_fromentity);
  for (uint64_t s : {0x11261ec, 0x1126217}) patch_call(s, (void*)&o_consume);
  // ToFall 0x1126250 and the Enter fill 0x13e22e0
  for (uint64_t s : {0x112631c, 0x1126327, 0x112636d, 0x1126378}) patch_call(s, (void*)&o_comp);
  patch_call(0x112634d, (void*)&o_novol);
  for (uint64_t s : {0x112640d, 0x112645c}) patch_call(s, (void*)&o_pressed);
  patch_call(0x112648c, (void*)&o_gravity);
  for (uint64_t s : {0x11264fd, 0x1126517, 0x1126679, 0x11266a0}) patch_call(s, (void*)&o_consume);
  patch_call(0x112656b, (void*)&o_curstate);
  patch_call(0x112658b, (void*)&o_isa);
  patch_call(0x112659b, (void*)&o_perchnormal);
  for (uint64_t s : {0x13e2302, 0x13e232b, 0x13e2354}) patch_call(s, (void*)&o_fillent);
  patch_call(0x13e2312, (void*)&o_entpoint);
  patch_call(0x13e233b, (void*)&o_entdir);
  patch_call(0x13e2360, (void*)&o_handle3c);
  patch_call(0x112661e, (void*)&o_lookup);
  patch_call(0x1126638, (void*)&o_fromentity);
  // ToStand 0x11266f0
  for (uint64_t s : {0x11267c9, 0x112688c, 0x112694e, 0x1126a32}) patch_call(s, (void*)&o_corner);
  patch_call(0x1126c17, (void*)&o_standlookup);
  patch_call(0x1126c41, (void*)&o_standfill);
  // FromWallRun 0x1123280 and the direction fill 0x13db7c0
  patch_call(0x11232b5, (void*)&o_novolat);
  patch_call(0x11232c5, (void*)&o_shaft);
  patch_call(0x11232d2, (void*)&o_shaftflag);
  patch_call(0x13db7d7, (void*)&o_hres);
  patch_call(0x13db808, (void*)&o_matrix);
  // Corner 0x1124820 and its fills 0x13deb60 / 0x13dec00 / 0x13deb10; the tracker lookup's result is unused
  for (uint64_t s : {0x1124916, 0x1124a33, 0x1124b4f, 0x1124c8f}) patch_call(s, (void*)&o_corner);
  for (uint64_t s : {0x11249b4, 0x1124ad1, 0x1124bed}) patch_call(s, (void*)&o_cornervol);
  for (uint64_t s : {0x1124e8e, 0x1124e99}) patch_call(s, (void*)&stub_zero);
  patch_call(0x1124f61, (void*)&o_edgeent);
  patch_call(0x1124f6c, (void*)&o_movingcomp);
  for (uint64_t s : {0x13deb81, 0x13deba9, 0x13dec21, 0x13dec49, 0x13deb24}) patch_call(s, (void*)&o_fillent);
  for (uint64_t s : {0x13deb91, 0x13dec31, 0x13deb34}) patch_call(s, (void*)&o_cpoint);
  for (uint64_t s : {0x13debb9, 0x13dec59}) patch_call(s, (void*)&o_cdir);
  g_tmvt[0x568 / 8] = (void*)&o_tm568;
  g_movingvt[0x50 / 8] = (void*)&o_movpoint;
  g_movingvt[0x58 / 8] = (void*)&o_movdir;
  g_moving.vt = g_movingvt;

  g_tmvt[0x3c0 / 8] = (void*)&o_swingjump;
  g_smvt[0x50 / 8] = (void*)&o_request;
  g_sm.vt = g_smvt;
  g_camvt[0x80 / 8] = (void*)&o_camxf;
  g_cam.vt = g_camvt;
  g_statevt[0x48 / 8] = (void*)&o_statecls;
  g_state.vt = g_statevt;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = &g_actor, std::memcpy(g_tm + 0x10, &p, 8);
  p = &g_sm, std::memcpy(g_tm + 0x50, &p, 8);
  p = g_buttons, std::memcpy(g_tm + 0x60, &p, 8);
  p = g_cache, std::memcpy(g_tm + 0x658, &p, 8);
  p = &g_actor, std::memcpy(g_cache + 0x10, &p, 8);
  p = g_mover, std::memcpy(g_cache + 0xf8, &p, 8);
  p = g_comp100, std::memcpy(g_cache + 0x100, &p, 8);
  p = g_hunter2, std::memcpy(g_cache + 0x298, &p, 8);
  // Startup initialisers completing the 3x3 identity at 0xa019950 and the 4x4 identity at 0xa019980.
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct PortCalls : TransCalls {
  Log log;
  const Case& c = g_case;
  bool reqSeen = false;
  uint32_t reqCls = 0;
  IdleTransRequest idle{};
  MoveRequest move{};
  uint32_t entity = 0;
  Vec3 point{};
  CrawlEnterRequest enter{};
  FromWallRunData fromWallRun{};

  bool ActorXform(Mat4* m, Vec3* s) override {
    if (!c.hasXform) return false;
    *m = c.xf, *s = c.scale;
    return true;
  }
  bool PerchVelocity(Vec3* v) override {
    log.add(kComp, W(0xb21dc00u));
    if (!c.compPerch) return false;
    log.add(kPerchVel);
    *v = c.perchVel;
    return true;
  }
  uint32_t EntityHandle(uint32_t e) override {
    log.add(kHandle, W(e));
    return e;
  }
  uint32_t CrawlEntity() override {
    log.add(kLookup, W(c.h88));
    return c.entPresent ? c.entId : 0;
  }
  bool EntityMatrix(uint32_t h, Mat4* m) override {
    log.add(kLookup2, W(h));
    log.add(kHasXform);
    if (!(c.entPresent && h == c.entId && c.entXform)) return false;
    log.add(kEntMatrix);
    *m = c.W;
    return true;
  }
  uint32_t ResolveHandle(uint32_t h) override {
    log.add(kResolve, W(h));
    return c.resolved;
  }
  bool Tracker(float* t50) override {
    log.add(kComp, W(0xb1f4bb0u));
    if (!c.compTracker) return false;
    *t50 = c.t50;
    return true;
  }
  Vec3 PlatformUp() override {
    log.add(kPlatformUp);
    return c.P;
  }
  Vec3 MoverUp() override { return c.moverUp; }
  Vec3 Mover2f8() override { return c.mover2f8; }
  bool CameraRow2(Vec3* r2) override {
    if (!c.cam) return false;
    log.add(kCamXf);
    *r2 = {c.camM.r[2].x, c.camM.r[2].y, c.camM.r[2].z};
    return true;
  }
  Vec3 Stick(const Vec3& up) override {
    log.add(kStick, W(0u, 0u, 1u, fb(0.02f), fb(0.0f), up, 0x4453c00u, 0x73420c96u, 0u, 1u, 0u));
    return c.stick;
  }
  Vec3 CameraSteer(const Mat3& B, float ang) override {
    log.add(kCamSteer, W(B, fb(ang)));
    return c.steer;
  }
  bool TrackerReady() override {
    if (!c.trk) return false;
    log.add(kTrkReady);
    return c.trkReady;
  }
  bool TrackerSteer(const Vec3& pos, Vec3* dir, float* mag, const Vec3& v2f8, float* ang) override {
    log.add(kTrkSteer, W(pos, *dir, fb(*mag), 0u, fb(0.3f), v2f8, fb(*ang)));
    *dir = c.trkDir, *mag = c.trkMag, *ang = c.trkAng;
    return c.trkSteer;
  }
  Mat4 ActorMatrix() override {
    log.add(kActorMatrix);
    return c.actorM;
  }
  bool Pressed(uint32_t hash, float win) override {
    log.add(kPressed, W(hash, fb(win), 0u, 0u));
    return hash == 0xd69724b0 ? c.pressJump : c.pressZip;
  }
  void Consume(uint32_t hash) override { log.add(kConsume, W(hash, fb(0.0f), 0u, 0u)); }
  bool SsmE38() override { return c.e38; }
  bool BodyProc(float* f160) override {
    log.add(kComp, W(0xb6a8a60u));
    if (!c.compBody) return false;
    *f160 = c.f160;
    return true;
  }
  bool GroundProc() override {
    log.add(kComp, W(0xb6a8850u));
    return c.compGround;
  }
  float MoverF6dc() override { return c.f6dc; }
  Vec3 MoverNormal() override { return c.moverNormal; }
  bool NoCrawlVolume(const Vec3& p, const Vec3& n) override {
    log.add(kNoVol, W(p, n));
    return c.noVol;
  }
  float HeroGravity() override {
    log.add(kGravity);
    return c.gravity;
  }
  bool SwingJump(float g) override {
    log.add(kSwingJump, W(Vec3{-0.0f, -1.0f, -0.0f}, 0xaa782917u, fb(g), fb(g), 0xffu, 0u));
    return c.swingRet;
  }
  bool PerchNormal(Vec3* n) override {
    log.add(kHasState, W(0u));
    if (!c.hasState) return false;
    log.add(kIsA, W(0xb25b030u));
    if (!c.isPerch) return false;
    log.add(kPerchNormal);
    *n = c.perchN;
    return true;
  }
  Vec3 EntityPoint(uint32_t h, const Vec3& p) override {
    if (c.mode == 6) {
      log.add(kEntPoint, W(h, p));
      return c.cpt[cpt++];
    }
    if (h) {
      log.add(kLookup, W(h));
      log.add(kEntPoint, W(h, p));
      return c.standPt;
    }
    log.add(kEntPoint, W(h, p));
    return c.entPoint;
  }
  Vec3 EntityDir(uint32_t h, const Vec3& d) override {
    log.add(kEntDir, W(h, d));
    if (c.mode == 6) return c.cdir[cdir++];
    log.add(kHandle3c, W(h));
    return c.entDir;
  }
  const CornerRecord& Corner(uint32_t id) override {
    log.add(kCorner, W(id));
    return c.rec[id == 0 ? 0 : id == 1 ? 1 : 2];
  }
  Vec3 CornerUp() override { return c.cornerUp; }
  float CornerMaxDeg() override { return c.cornerDeg; }
  bool req(uint32_t cls) {
    log.add(kRequest, W(cls));
    reqSeen = true;
    reqCls = cls;
    return c.reqRet;
  }
  bool RequestIdle(const IdleTransRequest& q) override {
    idle = q;
    return req(0xb25aa00);
  }
  bool RequestMove(const MoveRequest& q) override {
    move = q;
    return req(0xb25ac30);
  }
  bool RequestToJump(uint32_t e) override {
    entity = e;
    return req(0xb25c0a0);
  }
  bool RequestToFall(uint32_t e) override {
    entity = e;
    return req(0xb25bea0);
  }
  bool RequestToStand(uint32_t e, const Vec3& p) override {
    entity = e, point = p;
    return req(0xb25c2a0);
  }
  bool RequestEnter(const CrawlEnterRequest& q) override {
    enter = q;
    return req(0xb25a3d0);
  }
  bool NoCrawlVolumeAt(const Vec3& p) override {
    log.add(kNoVolAt, W(p));
    return c.noVol;
  }
  bool ShaftLane(const Vec3& pos) override {
    log.add(kShaft, W(pos));
    return c.lane && c.laneFlag;
  }
  bool HandleMatrix(uint32_t h, Mat4* m) override {
    log.add(kHRes, W(h));
    if (!c.hres) return false;
    log.add(kEntMatrix);
    *m = c.W;
    return true;
  }
  bool RequestFromWallRun(const FromWallRunData& q) override {
    fromWallRun = q;
    return req(0xb25c8a0);
  }
  bool Tm568() override {
    log.add(kTm568);
    return c.tm568;
  }
  bool CornerVolume(const Vec3& p) override {
    log.add(kCornerVol, W(p));
    return c.cornerVol;
  }
  bool PromptBusy() override { return c.prompt && c.promptN > 0; }
  uint32_t EdgeEntity(uint32_t e, bool* moving) override {
    log.add(kEdgeEnt, W(e));
    log.add(kMoving, W(uint32_t(c.edgeEnt)));
    *moving = c.edgeEnt && c.moving;
    return c.edgeEnt ? c.edgeId : 0;
  }
  Vec3 MovingPoint(const Vec3& p) override {
    log.add(kMovPoint, W(p, 0xffffffffu));
    return c.mpt[mpt++];
  }
  Vec3 MovingDir(const Vec3& p, const Vec3& n) override {
    log.add(kMovDir, W(p, n, 0xffffffffu));
    return c.mdir[mdir++];
  }
  bool RequestCorner(const CornerData& q) override {
    corner = q;
    return req(0xb25a1d0);
  }
  int cpt = 0, cdir = 0, mpt = 0, mdir = 0;
  CornerData corner{};
};

// ---- cases --------------------------------------------------------------------------------------------------

Mat4 rand_mat(Rng& r, float tscale) {
  Mat4 m;
  for (int i = 0; i < 3; i++) {
    Vec3 v = r.chance(80) ? r.unit() : r.v(2.0f);
    m.r[i] = {v.x, v.y, v.z, r.chance(90) ? 0.0f : r.f(1.0f)};
  }
  Vec3 t = r.v(tscale);
  m.r[3] = {t.x, t.y, t.z, 1.0f};
  return m;
}
Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 rand_rot(Rng& r, float tscale) {
  Vec3 a = r.unit(), b = r.unit();
  Vec3 z = Norm(cross(a, b));
  Vec3 x = Norm(cross(Vec3{0, 1, 0}, z));
  if (r.chance(5)) x = a;
  Vec3 y = cross(z, x);
  Vec3 t = r.v(tscale);
  return Mat4{{{x.x, x.y, x.z, 0}, {y.x, y.y, y.z, 0}, {z.x, z.y, z.z, 0}, {t.x, t.y, t.z, 1}}};
}

void make_case(Rng& r, Case& c) {
  c = Case{};
  c.mode = int(r.next() % 7);
  TransInput& in = c.in;
  in.now = 1000.0 + double(r.uni(0.0f, 100.0f));
  in.fac8 = r.chance(70) ? in.now - double(r.uni(0.0f, 0.5f)) : in.now + double(r.uni(0.0f, 0.5f));
  in.fad0 = r.chance(70) ? in.now + double(r.uni(0.0f, 0.5f)) : in.now - double(r.uni(0.0f, 0.5f));
  if (r.chance(3)) in.fac8 = in.now;
  if (r.chance(3)) in.fad0 = in.now;
  if (r.chance(2)) in.fad0 = std::nan("");
  in.f7d4 = r.chance(50) ? r.uni(0.0f, 0.04f) : r.f(1.0f);
  if (r.chance(3)) in.f7d4 = 0.02f;
  in.f7d8 = r.chance(70) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
  if (r.chance(3)) in.f7d8 = 0.04f;
  in.f7e0 = r.f(3.2f);
  in.f7c0 = r.chance(20) ? 0x20u | uint32_t(r.next()) : uint32_t(r.next()) & ~0x20u;
  if (c.mode == 5) in.f7c0 = r.chance(15) ? in.f7c0 | 1u << 30 : in.f7c0 & ~(1u << 30);
  in.f7d0 = uint32_t(r.next()) & ~0x54000u;
  if (r.chance(25)) in.f7d0 |= 1u << 18;
  if (r.chance(25)) in.f7d0 |= r.chance(50) ? 0x10000u : r.chance(50) ? 0x40000u : 0x50000u;
  in.f7ff = r.chance(20) ? 0x40 : uint8_t(r.next()) & ~0x40;
  in.f802 = uint8_t(r.next());
  in.f6f0 = r.chance(50) ? r.updot() : r.dir();
  in.f700 = r.dir();
  in.pos = r.v(100.0f);

  c.rate = r.f(2.0f);
  c.idleEnt = r.chance(50);
  c.idleEntId = mkid(r);
  c.hasPose = r.chance(30);
  c.pose = rand_mat(r, 50.0f);
  c.clip = uint32_t(r.next());
  c.any = r.chance(30);
  c.constrain = r.chance(50);
  c.force = r.chance(30);
  c.jump = r.chance(20);
  c.noGate = r.chance(20);
  c.standDir = r.chance(80) ? r.dir() : Vec3{r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f), r.uni(-2e-4f, 2e-4f)};

  c.hasXform = r.chance(85);
  c.xf = r.chance(70) ? rand_rot(r, 100.0f) : rand_mat(r, 100.0f);
  c.scale = {r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(1.0f), r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(1.0f),
             r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(1.0f)};
  c.actorM = r.chance(80) ? rand_rot(r, 100.0f) : rand_mat(r, 100.0f);
  c.compPerch = r.chance(50);
  c.compTracker = r.chance(50);
  c.compGround = r.chance(60);
  c.compBody = r.chance(60);
  c.perchVel = r.v(5.0f);
  c.t50 = r.chance(50) ? r.uni(0.0f, 0.4f) : r.f(1.0f);
  if (r.chance(3)) c.t50 = 0.2f;
  c.f160 = r.chance(50) ? 0.0f : r.f(1.0f);

  c.h88 = uint32_t(r.next());
  c.entPresent = r.chance(60);
  c.entXform = r.chance(80);
  c.entId = mkid(r);
  c.resolved = uint32_t(r.next());
  c.W = r.chance(80) ? rand_rot(r, 100.0f) : rand_mat(r, 100.0f);

  c.P = r.chance(60) ? Vec3{0, 1, 0} : r.dir();
  c.moverUp = r.chance(40) ? r.updot() : r.dir();
  if (r.chance(10)) c.moverUp = c.P;
  if (r.chance(5)) c.moverUp = {-c.P.x, -c.P.y, -c.P.z};
  c.mover2f8 = r.v(2.0f);
  c.moverNormal = r.dir();
  c.f6dc = r.chance(50) ? r.uni(-0.2f, 0.1f) : r.f(2.0f);
  if (r.chance(3)) c.f6dc = -0.07f;
  c.cam = r.chance(85);
  c.camM = rand_rot(r, 100.0f);
  c.stick = r.dir();
  c.steer = r.dir();
  c.trk = r.chance(60);
  c.trkReady = r.chance(60);
  c.trkSteer = r.chance(60);
  c.trkDir = r.dir();
  c.trkMag = r.chance(70) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
  if (r.chance(3)) c.trkMag = 0.04f;
  c.trkAng = r.f(3.2f);
  if (c.mode == 1 && r.chance(5)) {
    // Axis-aligned actor and directions: side dot exactly 0 at the start clip thresholds.
    const Vec3 t = r.v(100.0f);
    c.actorM = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {t.x, t.y, t.z, 1}}};
    static const Vec3 ax[] = {{0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
    c.stick = ax[r.next() % 4], c.steer = ax[r.next() % 4], c.trkDir = ax[r.next() % 4];
  }

  c.pressJump = r.chance(40);
  c.pressZip = r.chance(40);
  c.e38 = r.chance(20);
  c.noVol = r.chance(20);
  c.gravity = r.f(30.0f);
  c.swingRet = r.chance(70);
  c.hasState = r.chance(70);
  c.isPerch = r.chance(50);
  c.perchN = r.dir();
  c.entPoint = r.v(50.0f);
  c.entDir = r.dir();
  c.standPt = r.v(50.0f);
  for (CornerRecord& k : c.rec) {
    std::memset(&k, 0, sizeof k);
    k.entity = mkid(r);
    k.dir = r.dir();
    k.point = r.v(100.0f);
    k.normal = r.chance(60) ? r.updot() : r.dir();
    k.dist = r.chance(70) ? r.uni(0.0f, 1.5f) : r.f(2.0f);
    if (r.chance(3)) k.dist = 1.15f;
    k.angle = r.chance(70) ? r.uni(0.0f, 1.5f) : r.f(2.0f);
    k.clearance[0] = r.chance(70) ? r.uni(0.5f, 2.0f) : r.f(2.0f);
    if (r.chance(3)) k.clearance[0] = 0.75f;
    k.flags = uint32_t(r.next());
    k.sameSide = r.chance(70) ? uint8_t(1 + r.next() % 255) : 0;
  }
  if (c.mode == 4 && r.chance(70)) {
    // Records that pass the selection: upward normal, standable, the direction near the projected -normal.
    for (CornerRecord& k : c.rec) {
      float y = r.chance(10) ? 0.75f : r.uni(0.7f, 1.0f);
      float h = std::sqrt(1.0f - y * y), a = r.uni(0.0f, 6.2831853f);
      k.normal = {h * std::cos(a), y, h * std::sin(a)};
      if (r.chance(70)) k.flags |= 4;
      if (r.chance(70)) k.clearance[0] = r.uni(0.75f, 2.0f);
      if (r.chance(70)) k.dist = r.uni(0.0f, 1.15f);
      if (r.chance(70)) k.angle = r.uni(1.4f, 3.0f);
    }
    if (r.chance(50)) c.cornerUp = {0, 1, 0};
    if (r.chance(15)) c.rec[1 + r.next() % 2].dir = c.rec[0].dir;  // equal scores: the first record wins
    const CornerRecord& k = c.rec[r.next() % 3];
    Vec3 d = {-k.normal.x + r.uni(-0.5f, 0.5f), r.uni(-0.5f, 0.5f), -k.normal.z + r.uni(-0.5f, 0.5f)};
    if (r.chance(80)) c.standDir = d;
  }
  c.cornerUp = r.chance(60) ? Vec3{0, 1, 0} : r.dir();
  c.cornerDeg = r.chance(70) ? r.uni(10.0f, 80.0f) : r.f(90.0f);
  if (r.chance(3)) c.cornerDeg = c.rec[r.next() % 3].angle / 0.0174533f;
  c.wrPoint = r.v(100.0f);
  c.wrNormal = r.dir();
  c.wrDir = r.dir();
  c.wrEntity = c.entPresent && r.chance(80) ? c.entId : mkid(r);
  c.lane = r.chance(30);
  c.laneFlag = r.chance(50) ? uint8_t(r.next()) : 0;
  c.hres = r.chance(60);
  if (c.mode == 5) c.noVol = r.chance(10);
  for (CornerRecord& k : c.rec) {
    k.valid = r.chance(85) ? uint8_t(1 + r.next() % 255) : 0;
    k.normal2 = r.chance(60) ? r.updot() : r.dir();
    k.walkNormal = r.dir();
    k.walkPoint = r.v(100.0f);
    k.last[0] = r.v(100.0f);
    k.roomToStand = r.chance(50) ? uint8_t(1 + r.next() % 255) : 0;
  }
  if (c.mode == 6) {
    for (CornerRecord& k : c.rec) {
      if (r.chance(50)) k.sameSide = 0;
      if (r.chance(50)) k.flags |= 0x200;
      if (r.chance(10)) k.clearance[0] = r.chance(50) ? 0.0f : -0.0f;
    }
    if (r.chance(70)) {
      // Records that pass: near, sharp, and the direction near the projected next normal.
      for (CornerRecord& k : c.rec) {
        if (r.chance(70)) k.dist = r.uni(0.0f, 1.15f);
        if (r.chance(70)) k.angle = r.uni(1.4f, 3.0f);
        if (r.chance(40)) {
          float y = r.uni(0.76f, 1.0f), h = std::sqrt(1.0f - y * y), a = r.uni(0.0f, 6.2831853f);
          k.normal2 = {h * std::cos(a), y, h * std::sin(a)};
        }
      }
      if (r.chance(15)) c.rec[1 + r.next() % 2].dir = c.rec[0].dir;
      const CornerRecord& k = c.rec[r.next() % 3];
      const float sg = k.sameSide ? -1.0f : 1.0f;
      Vec3 d = {sg * k.normal.x + r.uni(-0.4f, 0.4f), sg * k.normal.y + r.uni(-0.4f, 0.4f),
                sg * k.normal.z + r.uni(-0.4f, 0.4f)};
      if (r.chance(80)) c.standDir = d;
    }
  }
  c.tm568 = r.chance(5);
  c.cornerVol = r.chance(15);
  c.prompt = r.chance(30);
  c.promptN = int32_t(r.next() % 6) - 2;
  c.edgeEnt = r.chance(70);
  c.edgeId = r.chance(60) ? c.entId : mkid(r);
  c.moving = r.chance(40);
  for (Vec3& v : c.cpt) v = r.v(50.0f);
  for (Vec3& v : c.cdir) v = r.dir();
  for (Vec3& v : c.mpt) v = r.v(50.0f);
  for (Vec3& v : c.mdir) v = r.dir();
  c.reqRet = r.chance(80);
}

void setup_original(const Case& c) {
  uint8_t* tm = g_tm;
  put_vec(tm, 0x6f0, c.in.f6f0);
  put_vec(tm, 0x700, c.in.f700);
  put_vec(tm, 0x710, c.in.pos);
  std::memcpy(tm + 0x7c0, &c.in.f7c0, 4);
  std::memcpy(tm + 0x7d0, &c.in.f7d0, 4);
  std::memcpy(tm + 0x7d4, &c.in.f7d4, 4);
  std::memcpy(tm + 0x7d8, &c.in.f7d8, 4);
  std::memcpy(tm + 0x7e0, &c.in.f7e0, 4);
  tm[0x7ff] = c.in.f7ff;
  tm[0x802] = c.in.f802;
  std::memcpy(tm + 0xac8, &c.in.fac8, 8);
  std::memcpy(tm + 0xad0, &c.in.fad0, 8);
  std::memcpy((void*)RVA(0xc10e6e0), &c.in.now, 8);

  g_actor.xf = c.hasXform ? g_xform : nullptr;
  std::memcpy(g_xform, &c.xf, 0x40);
  std::memcpy(g_xform + 0x70, &c.scale, 12);
  uint16_t ncomp = uint16_t(c.mode & 1);
  std::memcpy((uint8_t*)&g_actor + 0x88, &ncomp, 2);
  std::memcpy(g_compTracker + 0x50, &c.t50, 4);
  std::memcpy(g_compBody + 0x160, &c.f160, 4);
  std::memcpy(g_comp100 + 0x88, &c.h88, 4);
  set_id(g_ent, c.entId);
  set_id(g_idleEnt, c.idleEntId);
  put_vec(g_mover, 0x60c, c.moverUp);
  put_vec(g_mover, 0x2f8, c.mover2f8);
  put_vec(g_mover, 0x600, c.moverNormal);
  std::memcpy(g_mover + 0x6dc, &c.f6dc, 4);
  void* p = c.cam ? &g_cam : nullptr;
  std::memcpy(g_cache + 0x108, &p, 8);
  p = c.trk ? g_trk2 : nullptr;
  std::memcpy(g_cache + 0x250, &p, 8);
  g_sm.pad[0xe38 - 8] = c.e38;
  put_vec(g_hunter2, 0x2344, c.cornerUp);
  std::memcpy(g_hunter2 + 0x2350, &c.cornerDeg, 4);
  p = c.prompt ? g_prompt : nullptr;
  std::memcpy(g_cache + 0x1a0, &p, 8);
  std::memcpy(g_prompt + 0x14a4, &c.promptN, 4);
  set_id(g_edgeEnt, c.edgeId);
  g_ocpt = g_ocdir = g_ompt = g_omdir = 0;
  std::memset(g_req, 0xcd, sizeof g_req);
  g_reqSeen = false;
  g_reqCls = 0;
  g_olog = Log{};
}

using IdleFn = MSABI bool (*)(void*, float, void*, const Mat4*, uint32_t, uint64_t, uint64_t);
using MoveFn = MSABI bool (*)(void*, uint64_t, void*);
using JumpFn = MSABI bool (*)(void*, uint64_t, uint64_t);
using FallFn = MSABI bool (*)(void*, uint64_t, uint64_t, uint64_t);
using StandFn = MSABI bool (*)(void*, const Vec3*);
using FromWallRunFn = MSABI bool (*)(void*, const Vec3*, const Vec3*, uint32_t, const Vec3*);

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

// The port's request in the game layout, over a copy of the original's bytes (fields the port does not own
// keep the original's values).
void port_request_bytes(const PortCalls& pc, uint8_t* b) {
  auto u32 = [&](size_t off, uint32_t v) { std::memcpy(b + off, &v, 4); };
  auto f32 = [&](size_t off, float v) { std::memcpy(b + off, &v, 4); };
  switch (pc.reqCls) {
    case 0xb25aa00: {
      const IdleTransRequest& q = pc.idle;
      u32(0x24, q.entity), u32(0x28, 0);
      std::memset(b + 0x2c, 0, 0x24);
      f32(0x50, q.r.f50);
      std::memcpy(b + 0x54, &q.r.pose, 0x40);
      u32(0x94, q.r.clip);
      f32(0x98, q.r.rate);
      b[0x9c] = uint8_t((b[0x9c] & 0xf8) | q.r.flags);
      break;
    }
    case 0xb25ac30: {
      const MoveRequest& q = pc.move;
      if (q.b.entity) u32(0x24, q.b.entity), u32(0x28, 0);
      put_vec(b, 0x2c, q.b.dir);
      put_vec(b, 0x38, q.b.point);
      u32(0x44, 0), u32(0x48, 0), u32(0x4c, 0);
      f32(0x50, q.b.f50);
      b[0x54] = q.flags;
      break;
    }
    case 0xb25c0a0:
    case 0xb25bea0:
      u32(0x24, pc.entity), u32(0x28, 0);
      break;
    case 0xb25c2a0:
      u32(0x24, pc.entity), u32(0x28, 0);
      put_vec(b, 0x2c, pc.point);
      break;
    case 0xb25a3d0: {
      const CrawlEnterRequest& q = pc.enter;
      put_vec(b, 0x24, q.point);
      put_vec(b, 0x30, q.normal);
      put_vec(b, 0x4c, q.up);
      f32(0x58, q.f58);
      u32(0x5c, q.u5c);
      b[0x60] = q.type, b[0x61] = q.jump, b[0x62] = q.zip, b[0x63] = 0, b[0x64] = q.perch;
      put_vec(b, 0x68, q.perchVel);
      break;
    }
    case 0xb25c8a0: {
      const FromWallRunData& q = pc.fromWallRun;
      if (q.entity) u32(0x24, q.entity), u32(0x28, 0);
      put_vec(b, 0x2c, q.normal);
      put_vec(b, 0x38, q.point);
      put_vec(b, 0x44, q.dir);
      u32(0x50, 0);
      break;
    }
    case 0xb25a1d0: {
      const CornerData& q = pc.corner;
      if (q.entity) u32(0x24, q.entity), u32(0x28, 0);
      put_vec(b, 0x2c, q.dir);
      put_vec(b, 0x38, q.pos);
      put_vec(b, 0x54, q.point);
      put_vec(b, 0x60, q.normal);
      put_vec(b, 0x6c, q.walkPoint);
      put_vec(b, 0x78, q.walkNormal);
      put_vec(b, 0x84, q.last);
      b[0x90] = q.inside, b[0x91] = q.turn;
      break;
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, mode[7] = {}, taken[7] = {}, reqs[7] = {};
  for (long i = 0; i < n && bad < 10; ++i) {
    make_case(r, g_case);
    const Case& c = g_case;
    setup_original(c);
    bool o = false, p = false;
    PortCalls pc;
    switch (c.mode) {
      case 0:
        o = ((IdleFn)RVA(0x1123360))(g_tm, c.rate, c.idleEnt ? g_idleEnt : nullptr, c.hasPose ? &c.pose : nullptr,
                                     c.clip, c.any, c.constrain);
        p = TransitionIdle(c.in, c.rate, c.idleEnt ? c.idleEntId : 0, c.hasPose ? &c.pose : nullptr, c.clip, c.any,
                           c.constrain, pc);
        break;
      case 1:
        o = ((MoveFn)RVA(0x1123510))(g_tm, c.force, nullptr);
        p = TransitionMove(c.in, c.force, pc);
        break;
      case 2:
        o = ((JumpFn)RVA(0x1125ff0))(g_tm, c.force, c.jump);
        p = TransitionToJump(c.in, c.force, c.jump, pc);
        break;
      case 3:
        o = ((FallFn)RVA(0x1126250))(g_tm, c.force, c.noGate, c.any);
        p = TransitionToFall(c.in, c.force, c.noGate, c.any, pc);
        break;
      case 4:
        o = ((StandFn)RVA(0x11266f0))(g_tm, &c.standDir);
        p = TransitionToStand(c.in, c.standDir, pc);
        break;
      case 5:
        o = ((FromWallRunFn)RVA(0x1123280))(g_tm, &c.wrPoint, &c.wrNormal, c.wrEntity, &c.wrDir);
        p = TransitionFromWallRun(c.in, c.wrPoint, c.wrNormal, c.wrEntity, c.wrDir, pc);
        break;
      default:
        o = ((StandFn)RVA(0x1124820))(g_tm, &c.standDir);
        p = TransitionCorner(c.in, c.standDir, pc);
        break;
    }
    mode[c.mode]++;
    taken[c.mode] += o;
    std::string why;
    if (o != p) why += " return";
    if (g_olog.calls != pc.log.calls) why += " calls";
    if (g_reqSeen != pc.reqSeen) why += " request-seen";
    uint8_t b[0x100];
    if (g_reqSeen && pc.reqSeen) {
      reqs[c.mode]++;
      if (g_reqCls != pc.reqCls) why += " request-class";
      std::memcpy(b, g_req, sizeof b);
      port_request_bytes(pc, b);
      if (std::memcmp(b, g_req, 0xa0)) why += " request";
    }
    if (!why.empty()) {
      bad++;
      std::fprintf(stderr, "case %ld mode %d:%s (orig %d port %d)\n", i, c.mode, why.c_str(), o, p);
      if (why.find(" request") != std::string::npos)
        for (int k = 0; k < 0xa0; k += 4)
          if (std::memcmp(b + k, g_req + k, 4))
            std::fprintf(stderr, "  +0x%02x orig %08x port %08x\n", k, *(uint32_t*)(g_req + k), *(uint32_t*)(b + k));
      std::fprintf(stderr, "  force %d noGate %d any %d jump %d f7d0 %08x f802 %02x f6dc %08x f160 %08x body %d\n",
                   c.force, c.noGate, c.any, c.jump, c.in.f7d0, c.in.f802, fb(c.f6dc), fb(c.f160), c.compBody);
      if (why.find("calls") != std::string::npos) {
        dump_log("orig", g_olog);
        dump_log("port", pc.log);
      }
    }
  }
  std::printf("wallcrawl_transitions_oracle: %ld cases (idle %ld/%ld/%ld, move %ld/%ld/%ld, tojump %ld/%ld/%ld, "
              "tofall %ld/%ld/%ld, tostand %ld/%ld/%ld, fromwallrun %ld/%ld/%ld, corner %ld/%ld/%ld as "
              "cases/true/requests), %ld mismatches\n",
              n, mode[0], taken[0], reqs[0], mode[1], taken[1], reqs[1], mode[2], taken[2], reqs[2], mode[3],
              taken[3], reqs[3], mode[4], taken[4], reqs[4], mode[5], taken[5], reqs[5], mode[6], taken[6], reqs[6],
              bad);
  return bad ? 1 : 0;
}
