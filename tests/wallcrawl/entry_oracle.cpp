// Oracle test of port/wallcrawl/entry.cpp: runs the original HeroTransitionManager air entry 0x112bed0,
// TransitionWallCrawlEnter 0x1122ad0 (through a fake TM vtable, slot +0x500), the history check 0x1138ab0 and the
// ground wall engage 0x112b6c0 (slots +0x648 0x112b700 and +0x650 0x112baf0) from Spider-Man2.exe (mapped at
// 0x140000000) with the request constructor 0x13e14b0, the fill 0x13e22e0, the angle, Norm, Normalize and cosf
// leaves real, and every engine call (config, hunter surface and attach test, mover vf+0x88, no-crawl volumes,
// state machine and class tests, TM vf+0x530/+0x538/+0x660, the actor position, the perch object, buttons, the
// game option, the wall run binding, entity space, cylinder curve, handles, the wall run request's constructor
// and setters, RequestTransition) patched to a recorder that answers from the case; the port answers from the
// same case. Compared: the return value, TM +0xaf4 and +0xaa8, the ordered call logs with their arguments and the
// request fields. Needs the game files.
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
#include "msm2/wallcrawl_entry.h"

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
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }  // seeds k and k + 1 must not share a shifted stream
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
  Vec3 near(const Vec3& ref, float e) {
    Vec3 u = unit();
    Vec3 d{ref.x + e * u.x, ref.y + e * u.y, ref.z + e * u.z};
    float l = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
    return l > 1e-3f ? Vec3{d.x / l, d.y / l, d.z / l} : u;
  }
  Vec3 dir() { return chance(5) ? v(1.0f) : unit(); }
};

const uint32_t kClasses[5] = {0xb233950, 0xb237140, 0xb25b030, 0xb258e80, 0xb24be40};

struct Case {
  int mode;  // 0 AirEntry, 1 TransitionEnter, 2 HistoryWithin, 3 GroundEngage
  CrawlEntryInput in;
  VelSample hist[60];
  uint8_t af4, aa8;
  CrawlAirConfig cfg;
  CrawlGroundConfig gcfg;
  bool inputObj, bindFound, held, attach, crawlCyl, pressSprint;
  uint8_t option;
  Vec3 actorPos;
  Vec3 vel;
  bool surf;
  Vec3 P, N;
  uint32_t h;
  Vec3 mover88;
  bool noVol, hasState;
  int cls;  // -1 none of the five, else index into kClasses
  bool tm538, tm530, perchObj, hasXform;
  Vec3 r2;
  float s78, perchSpeed;
  bool pressJump, pressZip;
  float f6dc;
  Vec3 entPoint, entDir;
  bool cylQuery, cylEnt, cylShape;
  uint8_t cylType;
  float cylT;
  Vec3 closest, tangent;
  bool reqRet;
  // direct calls
  Vec3 point, normal, up;
  uint32_t entity, u5c;
  float f58;
  Vec3 hdir;
  float hdeg, hage;
  bool slowOk;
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
  kConfig, kSurface, kMover88, kNoVol, kHasState, kIsA, kTm538, kTm530, kPerchSpeed, kPressed, kConsume,
  kEntPoint, kEntDir, kHandle3c, kCylQuery, kCylClosest, kHandle44, kRequest, kHeld, kOption, kAttach, kCrawlCyl,
  kActorPos, kWrFill, kWrUp, kWrRequest
};
const char* kNames[] = {"Config",    "HunterSurface", "Mover88",    "NoCrawlVolume", "HasState",  "StateIsA",
                        "Tm538",     "Tm530",         "PerchSpeed", "Pressed",       "Consume",   "EntityPoint",
                        "EntityDir", "Handle3c",      "CylQuery",   "CylClosest",    "Handle44",  "Request",
                        "WallRunHeld", "Option",      "AttachTest", "CrawlCylinder", "ActorPos",  "WallRunFill",
                        "WallRunUp", "WallRunRequest"};

struct Log {
  std::vector<Call> calls;
  void add(int kind, std::vector<uint32_t> w = {}) { calls.push_back({kind, std::move(w)}); }
};
Log g_olog;

uint32_t b8(uint64_t v) { return uint32_t(v & 0xff); }
uint32_t b32(uint64_t v) { return uint32_t(v); }
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

// ---- original-side fakes ------------------------------------------------------------------------------------

alignas(16) uint8_t g_tm[0xc00];
void* g_tmvt[0x120];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_mover[0x700];
void* g_movervt[0x20];
alignas(16) uint8_t g_cfg[0x200];
alignas(16) uint8_t g_hunter[0x40];
struct FakeObj {
  void** vt;
  uint8_t pad[0x40];
};
void* g_perchvt[0x20];
FakeObj g_perch;
void* g_smvt[0x20];
FakeObj g_sm;
void* g_statevt[0x20];
FakeObj g_state;
uint8_t g_clsToken[0x10];
alignas(16) uint8_t g_xform[0x100];
void* g_xformPtr;
uint8_t g_buttons[0x10];
struct FakeEnt {
  void* shape;
  uint32_t handle;
};
FakeEnt g_fillEnt, g_cylEnt;
alignas(16) uint8_t g_shape[0x100];
alignas(16) uint8_t g_req[0x80];
bool g_reqSeen;
alignas(16) uint8_t g_inputHolder[0x60];
uint8_t g_inputObj[0x10], g_binding[0x10];
Vec3 g_actorPos;

void put_vec(uint8_t* base, size_t off, const Vec3& v) { std::memcpy(base + off, &v, 12); }

MSABI void* o_config(void*) {
  g_olog.add(kConfig);
  return g_cfg;
}
MSABI bool o_surface(void* hunter, Vec3* p, Vec3* n, uint32_t* h, uint64_t flag, float r) {
  if (hunter != g_hunter) std::abort();
  g_olog.add(kSurface, W(*h, b8(flag), fb(r)));
  if (!g_case.surf) return false;
  *p = g_case.P, *n = g_case.N, *h = g_case.h;
  return true;
}
MSABI Vec3* o_mover88(void* m, Vec3* out) {
  if (m != g_mover) std::abort();
  g_olog.add(kMover88);
  *out = g_case.mover88;
  return out;
}
MSABI bool o_novol(const Vec3* p, const Vec3* n) {
  g_olog.add(kNoVol, W(*p, *n));
  return g_case.noVol;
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
  return g_case.cls >= 0 && kClasses[g_case.cls] == t;
}
MSABI bool o_tm538(void* tm, uint64_t a, uint64_t b) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm538, W(b8(a), b8(b)));
  return g_case.tm538;
}
MSABI bool o_tm530(void* tm, float a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f) {
  if (tm != g_tm) std::abort();
  g_olog.add(kTm530, W(fb(a), b8(b), b8(c), b32(d), b8(e), b8(f)));
  return g_case.tm530;
}
MSABI float o_perchspeed(void* o) {
  if (o != &g_perch) std::abort();
  g_olog.add(kPerchSpeed);
  return g_case.perchSpeed;
}
MSABI bool o_pressed(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kPressed, W(hash, fb(win), b8(a), b8(c)));
  return hash == 0xd69724b0 ? g_case.pressJump : hash == 0x83646ce7 ? g_case.pressSprint : g_case.pressZip;
}
MSABI void o_consume(void* b, uint32_t hash, float win, uint64_t a, uint64_t c) {
  if (b != g_buttons) std::abort();
  g_olog.add(kConsume, W(hash, fb(win), b8(a), b8(c)));
}
MSABI void* o_fillent(const uint32_t* h) {
  g_fillEnt.handle = *h;
  return &g_fillEnt;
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
MSABI void o_handle(uint8_t*, FakeEnt* e) {
  if (e != &g_fillEnt) std::abort();
  g_olog.add(kHandle3c, W(e->handle));
}
MSABI void o_handle44(uint8_t*, FakeEnt* e) {
  if (e != &g_cylEnt) std::abort();
  g_olog.add(kHandle44);
}
MSABI bool o_cylquery(void* hunter, uint32_t* h) {
  if (hunter != g_hunter) std::abort();
  g_olog.add(kCylQuery);
  *h = 0x1234;
  return g_case.cylQuery;
}
MSABI void* o_cylent(const uint32_t* h) {
  if (*h != 0x1234) std::abort();
  return g_case.cylEnt ? &g_cylEnt : nullptr;
}
MSABI Vec3* o_closest(void* shape, Vec3* out, const Vec3* p, float* t, uint64_t a, uint64_t b) {
  if (shape != g_shape || *t != 0.0f) std::abort();
  g_olog.add(kCylClosest, W(*p, b8(a), b32(b)));
  *out = g_case.closest;
  *t = g_case.cylT;
  return out;
}
MSABI Vec3* o_tangent(void* shape, Vec3* out, float t) {
  if (shape != g_shape || fb(t) != fb(g_case.cylT)) std::abort();
  *out = g_case.tangent;
  return out;
}
struct BindingKey {
  void* obj;
  uint64_t z0;
  uint32_t z1, hash;
};
MSABI void* o_bindfind(void* obj, const BindingKey* k) {
  if (obj != g_inputObj || k->obj != g_inputObj || k->z0 || k->z1 || k->hash != 0x74465ea1) std::abort();
  return g_case.bindFound ? g_binding : nullptr;
}
MSABI bool o_held(void* obj, void* binding, const float* q) {
  if (obj != g_inputObj || binding != g_binding) std::abort();
  g_olog.add(kHeld, W(fb(q[0]), fb(q[1]), fb(q[2]), fb(q[3]), fb(q[4])));
  return g_case.held;
}
MSABI uint8_t o_option(void* o, const uint32_t* id) {
  if (o != (void*)RVA(0xb6c9270)) std::abort();
  g_olog.add(kOption, W(*id));
  return g_case.option;
}
MSABI bool o_attach(void* hunter, Vec3* p, Vec3* n, uint32_t* h, const Vec3* dir, const Vec3* vel, float r,
                    uint64_t b17) {
  if (hunter != g_hunter) std::abort();
  g_olog.add(kAttach, W(*h, *dir, *vel, fb(r), b8(b17)));
  if (!g_case.attach) return false;
  *p = g_case.P, *n = g_case.N, *h = g_case.h;
  return true;
}
MSABI bool o_crawlcyl(void* tm, uint64_t a) {
  if (tm != g_tm) std::abort();
  g_olog.add(kCrawlCyl, W(b8(a)));
  return g_case.crawlCyl;
}
MSABI const Vec3* o_actorpos(void* tm) {
  if (tm != g_tm) std::abort();
  g_olog.add(kActorPos);
  g_actorPos = g_case.actorPos;
  return &g_actorPos;
}
MSABI uint8_t* o_wrctor(uint8_t* q) {
  std::memset(q, 0, 0x74);
  return q;
}
MSABI void o_wrfill(uint8_t*, const Vec3* p, const Vec3* n, uint32_t h) { g_olog.add(kWrFill, W(*p, *n, h)); }
MSABI void o_wrup(uint8_t*, const Vec3* up) { g_olog.add(kWrUp, W(*up)); }
MSABI bool o_request(void* sm, void* cls, const uint8_t* q) {
  if (sm != &g_sm) std::abort();
  if (cls == (void*)RVA(0xb25edc0)) {
    uint32_t anim, ms;
    std::memcpy(&anim, q + 0x5c, 4);
    std::memcpy(&ms, q + 0x64, 4);
    g_olog.add(kWrRequest, W(uint32_t(q[0x68]), uint32_t(q[0x69]), uint32_t(q[0x6b]), uint32_t(q[0x6c]),
                             uint32_t(q[0x6d]), uint32_t(q[0x70]), anim, ms));
    return g_case.reqRet;
  }
  if (cls != (void*)RVA(0xb25a3d0)) std::abort();
  g_olog.add(kRequest);
  std::memcpy(g_req, q, 0x74);
  g_reqSeen = true;
  return g_case.reqRet;
}

void install() {
  // 0x112bed0
  patch_call(0x112bf43, (void*)&o_config);
  patch_call(0x112bfb6, (void*)&o_surface);
  // 0x1122ad0
  patch_call(0x1122b50, (void*)&o_novol);
  patch_call(0x1122bdb, (void*)&o_curstate);
  for (uint64_t s : {0x1122c03, 0x1122cb7, 0x1122cdb, 0x1122e2b, 0x1122e4c}) patch_call(s, (void*)&o_isa);
  for (uint64_t s : {0x1122da7, 0x1122dec}) patch_call(s, (void*)&o_pressed);
  for (uint64_t s : {0x1122dc9, 0x1122e0e}) patch_call(s, (void*)&o_consume);
  patch_call(0x1122ed1, (void*)&o_cylquery);
  patch_call(0x1122ee3, (void*)&o_cylent);
  patch_call(0x1122f3a, (void*)&o_closest);
  patch_call(0x1122f4d, (void*)&o_tangent);
  patch_call(0x1123063, (void*)&o_handle44);
  // fill 0x13e22e0
  for (uint64_t s : {0x13e2302, 0x13e232b, 0x13e2354}) patch_call(s, (void*)&o_fillent);
  patch_call(0x13e2312, (void*)&o_entpoint);
  patch_call(0x13e233b, (void*)&o_entdir);
  patch_call(0x13e2360, (void*)&o_handle);
  // 0x112b700
  patch_call(0x112b7b0, (void*)&o_bindfind);
  patch_call(0x112b7c6, (void*)&o_held);
  patch_call(0x112b801, (void*)&o_option);
  patch_call(0x112b86e, (void*)&o_config);
  patch_call(0x112b8f6, (void*)&o_attach);
  patch_call(0x112ba79, (void*)&o_wrctor);
  patch_call(0x112ba93, (void*)&o_wrfill);
  patch_call(0x112bab3, (void*)&o_wrup);
  // 0x112baf0
  patch_call(0x112bbb1, (void*)&o_actorpos);
  patch_call(0x112bc1d, (void*)&o_config);
  patch_call(0x112bc5a, (void*)&o_surface);
  patch_call(0x112bdf8, (void*)&o_pressed);

  g_tmvt[0x500 / 8] = (void*)RVA(0x1122ad0);
  g_tmvt[0x530 / 8] = (void*)&o_tm530;
  g_tmvt[0x538 / 8] = (void*)&o_tm538;
  g_tmvt[0x648 / 8] = (void*)RVA(0x112b700);
  g_tmvt[0x650 / 8] = (void*)RVA(0x112baf0);
  g_tmvt[0x660 / 8] = (void*)&o_crawlcyl;
  g_movervt[0x88 / 8] = (void*)&o_mover88;
  g_perchvt[0x50 / 8] = (void*)&o_perchspeed;
  g_perch.vt = g_perchvt;
  g_smvt[0x50 / 8] = (void*)&o_request;
  g_sm.vt = g_smvt;
  g_statevt[0x48 / 8] = (void*)&o_statecls;
  g_state.vt = g_statevt;
  g_cylEnt.shape = g_shape;
  void* p;
  p = g_tmvt, std::memcpy(g_tm, &p, 8);
  p = g_inputHolder, std::memcpy(g_tm + 0x48, &p, 8);
  p = &g_xformPtr, std::memcpy(g_tm + 0x10, &p, 8);
  p = &g_sm, std::memcpy(g_tm + 0x50, &p, 8);
  p = g_buttons, std::memcpy(g_tm + 0x60, &p, 8);
  p = g_cache, std::memcpy(g_tm + 0x658, &p, 8);
  p = g_hunter, std::memcpy(g_cache + 0x288, &p, 8);
  p = g_mover, std::memcpy(g_cache + 0xf8, &p, 8);
  p = g_movervt, std::memcpy(g_mover, &p, 8);
  p = g_hunter, std::memcpy(g_cache + 0x80, &p, 8);
}

// ---- the port's world ---------------------------------------------------------------------------------------

struct PortCalls : CrawlEntryCalls {
  Log log;
  uint8_t af4, aa8;
  bool reqSeen = false;
  CrawlEnterRequest req{};
  const Case& c = g_case;

  const CrawlAirConfig& AirConfig() override {
    log.add(kConfig);
    return c.cfg;
  }
  const CrawlGroundConfig& GroundConfig() override {
    log.add(kConfig);
    return c.gcfg;
  }
  bool HunterSurface(float radius, Vec3* p, Vec3* n, uint32_t* h) override {
    log.add(kSurface, W(*h, 1u, fb(radius)));
    if (!c.surf) return false;
    *p = c.P, *n = c.N, *h = c.h;
    return true;
  }
  void SetAf4() override { af4 = 1; }
  void SetAa8() override { aa8 = 1; }
  bool CrawlCylinder() override {
    log.add(kCrawlCyl, W(0u));
    return c.crawlCyl;
  }
  Vec3 ActorPosition() override {
    log.add(kActorPos);
    return c.actorPos;
  }
  bool Option59() override {
    log.add(kOption, W(0x59u));
    return c.option == 1;
  }
  bool WallRunHeld() override {
    if (!c.inputObj || !c.bindFound) return false;
    log.add(kHeld, W(fb(0.0f), fb(0.4f), fb(0.0f), fb(0.2f), fb(0.2f)));
    return c.held;
  }
  bool AttachTest(const Vec3& dir, const Vec3& vel, Vec3* p, Vec3* n, uint32_t* h) override {
    log.add(kAttach, W(*h, dir, vel, fb(3.0f), 0u));
    if (!c.attach) return false;
    *p = c.P, *n = c.N, *h = c.h;
    return true;
  }
  bool RequestWallRun(const wallrun::WallRunEntryRequest& q) override {
    log.add(kWrFill, W(q.point, q.normal, q.handle));
    log.add(kWrUp, W(q.up));
    log.add(kWrRequest, W(uint32_t(q.no_b4), uint32_t(q.b5), uint32_t(q.b11), uint32_t(q.crawl), uint32_t(q.swing),
                          uint32_t(q.wingsuit), q.anim, fb(q.min_speed)));
    return c.reqRet;
  }
  Vec3 Mover2f8() override {
    log.add(kMover88);
    return c.mover88;
  }
  bool NoCrawlVolume(const Vec3& p, const Vec3& n) override {
    log.add(kNoVol, W(p, n));
    return c.noVol;
  }
  bool HasState() override {
    log.add(kHasState, W(0u));
    return c.hasState;
  }
  bool StateIsA(uint32_t ci) override {
    log.add(kIsA, W(ci));
    return c.cls >= 0 && kClasses[c.cls] == ci;
  }
  bool Tm538() override {
    log.add(kTm538, W(0u, 0u));
    return c.tm538;
  }
  bool Tm530() override {
    log.add(kTm530, W(fb(-1.0f), 0u, 0u, 0u, 0u, 0u));
    return c.tm530;
  }
  bool HasPerchObj() override { return c.perchObj; }
  bool ActorRow2(Vec3* r2, float* s78) override {
    if (!c.hasXform) return false;
    *r2 = c.r2, *s78 = c.s78;
    return true;
  }
  float PerchObjSpeed() override {
    log.add(kPerchSpeed);
    return c.perchSpeed;
  }
  bool Pressed(uint32_t hash, float window) override {
    log.add(kPressed, W(hash, fb(window), 0u, 0u));
    return hash == 0xd69724b0 ? c.pressJump : hash == 0x83646ce7 ? c.pressSprint : c.pressZip;
  }
  void Consume(uint32_t hash) override { log.add(kConsume, W(hash, fb(0.0f), 0u, 0u)); }
  float MoverF6dc() override { return c.f6dc; }
  Vec3 EntityPoint(uint32_t e, const Vec3& p) override {
    log.add(kEntPoint, W(e, p));
    return c.entPoint;
  }
  Vec3 EntityDir(uint32_t e, const Vec3& d) override {
    log.add(kEntDir, W(e, d));
    log.add(kHandle3c, W(e));
    return c.entDir;
  }
  bool Cylinder(const Vec3& p, Vec3* closest, Vec3* tangent) override {
    log.add(kCylQuery);
    if (!(c.cylQuery && c.cylEnt && c.cylShape && c.cylType == 4)) return false;
    log.add(kCylClosest, W(p, 0u, 8u));
    *closest = c.closest, *tangent = c.tangent;
    log.add(kHandle44);
    return true;
  }
  bool RequestEnter(const CrawlEnterRequest& q) override {
    log.add(kRequest);
    req = q;
    reqSeen = true;
    return c.reqRet;
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

void make_case(Rng& r, Case& c) {
  c = Case{};
  c.mode = r.chance(35) ? 3 : r.chance(55) ? 0 : r.chance(70) ? 1 : 2;
  CrawlEntryInput& in = c.in;
  in.f7c0 = r.chance(15) ? (1u << 30) | uint32_t(r.next()) : uint32_t(r.next()) & ~(1u << 30);
  in.f7c8 = r.chance(30) ? (1u << 9) : uint32_t(r.next()) & ~(1u << 9);
  in.f7d4 = r.chance(90) ? r.uni(0.05f, 2.0f) : r.f(0.1f);
  if (r.chance(2)) in.f7d4 = 0.05f;
  in.f7ff = r.chance(20) ? 0x20 : uint8_t(r.next()) & ~0x20;
  in.f802 = r.chance(8) ? 0x10 : uint8_t(r.next()) & ~0x10;
  in.f700 = r.v(10.0f);
  in.pos = r.v(100.0f);
  in.fa8c = r.chance(90) ? r.uni(0.35f, 3.0f) : r.f(0.5f);
  in.faf0 = r.f(3.0f);
  in.head = int32_t(r.next() % 60);
  in.now = 1000.0 + double(r.uni(0.0f, 500.0f));
  c.af4 = r.chance(50) ? 0 : uint8_t(r.next());

  c.cfg.maxDist = r.uni(0.5f, 4.0f);
  c.cfg.maxAngle = r.uni(10.0f, 90.0f);
  c.cfg.histTime = r.chance(10) ? 10.0f : r.uni(0.05f, 1.0f);
  c.cfg.minAf0 = r.chance(70) ? -1.0f : r.f(2.0f);
  c.cfg.maxVy = r.uni(0.0f, 10.0f);
  c.cfg.minVy = r.uni(-20.0f, 0.0f);
  if (r.chance(3)) c.cfg.maxVy = __builtin_bit_cast(float, 0x7fc00000u);

  c.vel = r.v(10.0f);
  if (r.chance(80)) c.vel.y = r.uni(c.cfg.minVy, std::isnan(c.cfg.maxVy) ? 1.0f : c.cfg.maxVy);
  if (r.chance(2)) c.vel.y = c.cfg.minVy;
  if (r.chance(2)) c.vel.y = c.cfg.maxVy;
  if (r.chance(3)) c.cfg.maxDist = r.chance(50) ? 0.0f : -1.0f;
  if (r.chance(2)) in.fa8c = 0.35f;
  c.surf = r.chance(85);
  c.N = r.dir();
  if (r.chance(5)) c.N = {r.uni(-0.01f, 0.01f), r.uni(-0.01f, 0.01f), r.chance(50) ? 0.01f : 0.0f};
  Vec3 off = r.chance(90) ? Vec3{r.uni(-1, 1) * c.cfg.maxDist, r.f(3.0f), r.uni(-1, 1) * c.cfg.maxDist}
                          : r.v(5.0f);
  if (r.chance(3)) off.x = off.z = 0.0f;
  c.P = {in.pos.x + off.x, in.pos.y + off.y, in.pos.z + off.z};
  Vec3 away{-c.N.x, -c.N.y, -c.N.z};
  in.f76c = r.chance(80) ? r.near(away, r.uni(0.0f, 1.0f)) : r.dir();
  if (r.chance(2)) {
    c.N = {0.0f, 0.0f, 0.0f};
    (&c.N.x)[r.next() % 3] = r.chance(50) ? 1.0f : -1.0f;
    in.f76c = {-c.N.x, -c.N.y, -c.N.z};
    away = in.f76c;
    if (r.chance(50)) c.cfg.maxAngle = 0.0f;
  }
  c.h = uint32_t(r.next());

  c.aa8 = r.chance(50) ? 0 : uint8_t(r.next());
  c.gcfg = {r.uni(0.5f, 4.0f), r.uni(10.0f, 90.0f), r.chance(10) ? 10.0f : r.uni(0.05f, 1.0f),
            r.uni(0.5f, 4.0f), r.uni(10.0f, 90.0f), r.uni(0.0f, 0.5f)};
  if (r.chance(2)) c.gcfg.runMaxDist = c.gcfg.maxDist = 0.0f;
  in.f7f8 = r.chance(85) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
  if (r.chance(2)) in.f7f8 = 0.4f;
  in.f7a8 = r.v(10.0f);
  in.faa4 = r.chance(85) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
  if (r.chance(2)) in.faa4 = c.gcfg.holdTime;
  c.inputObj = r.chance(95);
  c.bindFound = r.chance(95);
  c.held = r.chance(60);
  c.option = r.chance(30) ? 1 : r.chance(50) ? 0 : uint8_t(r.next());
  c.attach = r.chance(80);
  c.crawlCyl = r.chance(4);
  c.pressSprint = r.chance(40);
  c.actorPos = r.v(100.0f);
  in.f784 = r.dir();
  if (c.mode == 3) {
    in.f7c0 = uint32_t(r.next()) & ~((1u << 22) | (1u << 30));
    if (r.chance(10)) in.f7c0 |= 1u << 22;
    if (r.chance(15)) in.f7c0 |= 1u << 30;
    in.f7ff = uint8_t(r.next()) & ~0x40;
    if (r.chance(6)) in.f7ff |= 0x40;
    in.f802 = uint8_t(r.next()) & 0x7f;
    if (r.chance(50)) in.f802 |= 0x80;
    // A wall the stick points at: the point out along d within reach, the normal back against d.
    const float th = r.uni(0.0f, 6.2831853f);
    const Vec3 d{std::cos(th), 0.0f, std::sin(th)};
    const float reach = 1.2f * std::fmax(c.gcfg.runMaxDist, c.gcfg.maxDist);
    const float dist = r.chance(3) ? 0.0f : r.uni(0.0f, reach);
    c.P = {in.pos.x + d.x * dist, in.pos.y + r.f(2.0f), in.pos.z + d.z * dist};
    if (r.chance(3)) c.P = r.v(100.0f);
    c.N = r.chance(90) ? r.near(Vec3{-d.x, -d.y, -d.z}, r.uni(0.0f, 0.6f)) : r.dir();
    away = {-c.N.x, -c.N.y, -c.N.z};
    in.f76c = r.chance(85) ? r.near(away, r.uni(0.0f, 0.6f)) : r.dir();
    in.f784 = r.chance(85) ? r.near(away, r.uni(0.0f, 0.6f)) : r.dir();
  }

  Vec3 hd = c.mode == 2 ? (c.hdir = r.dir()) : away;
  double t = in.now;
  for (int i = 0; i < 60; i++) {
    int k = in.head - i;
    if (k < 0) k += 60;
    VelSample& s = c.hist[k];
    t -= r.chance(3) ? 0.0 : double(r.uni(0.005f, 0.04f));
    s.time = t;
    const bool good = r.chance(c.mode == 0 ? 99 : 90);
    Vec3 d = good ? r.near(hd, r.chance(50) ? r.uni(0.0f, 0.3f) : r.uni(0.0f, 1.0f)) : r.v(10.0f);
    const float sc = r.chance(50) ? 1.0f : r.uni(0.1f, 20.0f);
    s.dir = {d.x * sc, d.y * sc, d.z * sc};
    s.speed = r.chance(c.mode == 0 ? 1 : 5) ? r.uni(0.0f, 0.05f) : r.chance(1) ? 0.05f : r.uni(0.0f, 20.0f);
    if (r.chance(1)) s.speed = r.f(1.0f);
  }
  in.hist = c.hist;

  c.mover88 = r.chance(70) ? r.near(c.N, r.uni(0.0f, 1.0f)) : r.dir();
  c.noVol = r.chance(10);
  c.hasState = r.chance(85);
  c.cls = r.chance(25) ? -1 : int(r.next() % 5);
  if (r.chance(30)) c.cls = 2;
  c.tm538 = r.chance(30);
  c.tm530 = r.chance(30);
  c.perchObj = r.chance(80);
  c.hasXform = r.chance(85);
  c.r2 = r.v(2.0f);
  c.s78 = r.chance(80) ? r.uni(0.1f, 3.0f) : r.f(1.0f);
  c.perchSpeed = r.f(20.0f);
  c.pressJump = r.chance(40);
  c.pressZip = r.chance(40);
  c.f6dc = r.f(2.0f);
  c.entPoint = r.v(10.0f);
  c.entDir = r.v(1.0f);
  c.cylQuery = r.chance(50);
  c.cylEnt = r.chance(90);
  c.cylShape = r.chance(90);
  c.cylType = r.chance(80) ? 4 : uint8_t(r.next() % 8);
  c.cylT = r.f(5.0f);
  c.closest = r.v(100.0f);
  if (r.chance(70)) c.closest = {c.P.x + r.f(2.0f), c.P.y + r.f(2.0f), c.P.z + r.f(2.0f)};
  c.tangent = r.dir();
  if (r.chance(3)) c.tangent = {0, 0, 0};
  c.reqRet = r.chance(80);

  c.point = r.chance(50) ? c.P : r.v(100.0f);
  c.normal = r.chance(50) ? c.N : r.dir();
  if (r.chance(5)) c.normal = {r.uni(-0.02f, 0.02f), r.uni(-0.02f, 0.02f), r.uni(-0.02f, 0.02f)};
  c.up = r.chance(50) ? Vec3{0, 1, 0} : r.v(1.0f);
  c.entity = uint32_t(r.next());
  c.u5c = uint32_t(r.next());
  c.f58 = r.f(5.0f);
  c.hdeg = r.uni(5.0f, 120.0f);
  c.hage = r.chance(10) ? 100.0f : r.uni(0.0f, 1.0f);
  c.slowOk = r.chance(50);
  if (c.mode == 2 && r.chance(5)) {
    int k = in.head - int(r.next() % 4);
    if (k < 0) k += 60;
    c.hage = float(in.now - c.hist[k].time);
    if (r.chance(50)) c.hist[k].speed = 0.0f;
  }
  if (c.mode == 2 && r.chance(5))
    c.hdeg = float(sf(AngleBetweenUnnorm(c.hist[in.head].dir, c.hdir)) * FloatFromBits(0x42652ee0));
}

void setup_original(const Case& c) {
  uint8_t* tm = g_tm;
  std::memcpy(tm + 0x7c0, &c.in.f7c0, 4);
  std::memcpy(tm + 0x7c8, &c.in.f7c8, 4);
  std::memcpy(tm + 0x7d4, &c.in.f7d4, 4);
  std::memcpy(tm + 0x7f8, &c.in.f7f8, 4);
  put_vec(tm, 0x784, c.in.f784);
  put_vec(tm, 0x7a8, c.in.f7a8);
  std::memcpy(tm + 0xaa4, &c.in.faa4, 4);
  tm[0xaa8] = c.aa8;
  tm[0x7ff] = c.in.f7ff;
  tm[0x802] = c.in.f802;
  put_vec(tm, 0x700, c.in.f700);
  put_vec(tm, 0x710, c.in.pos);
  put_vec(tm, 0x76c, c.in.f76c);
  std::memcpy(tm + 0xa8c, &c.in.fa8c, 4);
  std::memcpy(tm + 0xaf0, &c.in.faf0, 4);
  tm[0xaf4] = c.af4;
  for (int i = 0; i < 60; i++) {
    uint8_t* s = tm + 0xb0 + 0x18 * i;
    put_vec(s, 0, c.hist[i].dir);
    std::memcpy(s + 0xc, &c.hist[i].speed, 4);
    std::memcpy(s + 0x10, &c.hist[i].time, 8);
  }
  std::memcpy(tm + 0x650, &c.in.head, 4);
  std::memcpy((void*)RVA(0xc10e6f8), &c.in.now, 8);
  const float* cf = &c.cfg.maxDist;
  std::memcpy(g_cfg + 0x1c0, cf, 0x18);
  std::memcpy(g_cfg + 0x1a8, &c.gcfg, 0x18);
  void* io = c.inputObj ? g_inputObj : nullptr;
  std::memcpy(g_inputHolder + 0x50, &io, 8);
  std::memcpy(g_mover + 0x6dc, &c.f6dc, 4);
  void* p = c.perchObj ? &g_perch : nullptr;
  std::memcpy(g_cache + 0x310, &p, 8);
  g_xformPtr = c.hasXform ? g_xform : nullptr;
  put_vec(g_xform, 0x20, c.r2);
  std::memcpy(g_xform + 0x78, &c.s78, 4);
  g_cylEnt.shape = c.cylShape ? g_shape : nullptr;
  g_shape[0x5f] = c.cylType;
  std::memset(g_req, 0xcd, sizeof g_req);
  g_reqSeen = false;
  g_olog = Log{};
}

using AirFn = MSABI bool (*)(void*, const Vec3*);
using EnterFn = MSABI bool (*)(void*, const Vec3*, const Vec3*, uint32_t, const Vec3*, uint32_t, float, uint64_t,
                               uint64_t);
using HistFn = MSABI bool (*)(void*, const Vec3*, float, float, uint64_t);
using GroundFn = MSABI bool (*)(void*);

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

// The port's request in the game layout, for the fields the port owns (+0x65..+0x67 are never written).
void port_request_bytes(const CrawlEnterRequest& q, uint8_t* b) {
  put_vec(b, 0x24, q.point);
  put_vec(b, 0x30, q.normal);
  put_vec(b, 0x4c, q.up);
  std::memcpy(b + 0x58, &q.f58, 4);
  std::memcpy(b + 0x5c, &q.u5c, 4);
  b[0x60] = q.type, b[0x61] = q.jump, b[0x62] = q.zip, b[0x63] = 0, b[0x64] = q.perch;
  put_vec(b, 0x68, q.perchVel);
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  Rng r(seed);
  long bad = 0, taken = 0, reqs = 0, cyl = 0, perch = 0, mode[4] = {}, airReq = 0, histTrue = 0, groundCrawl = 0,
       groundRun = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    make_case(r, g_case);
    const Case& c = g_case;
    setup_original(c);
    bool o = false, p = false;
    PortCalls pc;
    pc.af4 = c.af4;
    pc.aa8 = c.aa8;
    switch (c.mode) {
      case 0:
        o = ((AirFn)RVA(0x112bed0))(g_tm, &c.vel);
        p = AirEntry(c.in, c.vel, pc);
        break;
      case 1:
        o = ((EnterFn)RVA(0x1122ad0))(g_tm, &c.point, &c.normal, c.entity, &c.up, c.u5c, c.f58, 0, 0);
        p = TransitionEnter(c.in, c.point, c.normal, c.entity, c.up, c.u5c, c.f58, pc);
        break;
      case 2:
        o = ((HistFn)RVA(0x1138ab0))(g_tm, &c.hdir, c.hdeg, c.hage, c.slowOk);
        p = HistoryWithin(c.in, c.hdir, c.hdeg, c.hage, c.slowOk);
        break;
      default:
        o = ((GroundFn)RVA(0x112b6c0))(g_tm);
        p = GroundEngage(c.in, pc);
        break;
    }
    mode[c.mode]++;
    taken += o;
    histTrue += c.mode == 2 && o;
    std::string why;
    if (o != p) why += " return";
    if (g_tm[0xaf4] != pc.af4) why += " af4";
    if (g_tm[0xaa8] != pc.aa8) why += " aa8";
    if (c.mode == 3 && o) {
      bool run = false;
      for (const Call& k : g_olog.calls) run |= k.kind == kWrRequest;
      (run ? groundRun : groundCrawl)++;
    }
    if (g_olog.calls != pc.log.calls) why += " calls";
    if (g_reqSeen != pc.reqSeen) why += " request-seen";
    if (g_reqSeen && pc.reqSeen) {
      reqs++;
      airReq += c.mode == 0;
      cyl += pc.req.cylinder;
      perch += pc.req.perch;
      uint8_t b[0x80];
      std::memcpy(b, g_req, sizeof b);
      port_request_bytes(pc.req, b);
      if (std::memcmp(b + 0x24, g_req + 0x24, 0x18) || std::memcmp(b + 0x4c, g_req + 0x4c, 0x74 - 0x4c))
        why += " request";
    }
    if (!why.empty()) {
      bad++;
      std::fprintf(stderr, "case %ld mode %d:%s (orig %d port %d)\n", i, c.mode, why.c_str(), o, p);
      if (why.find("request") != std::string::npos)
        for (int k = 0x24; k < 0x74; k += 4) {
          uint8_t b[0x80];
          std::memcpy(b, g_req, sizeof b);
          port_request_bytes(pc.req, b);
          if (std::memcmp(b + k, g_req + k, 4))
            std::fprintf(stderr, "  +0x%02x orig %08x port %08x\n", k, *(uint32_t*)(g_req + k), *(uint32_t*)(b + k));
        }
      if (why.find("calls") != std::string::npos) {
        dump_log("orig", g_olog);
        dump_log("port", pc.log);
      }
    }
  }
  std::printf("wallcrawl_entry_oracle: %ld cases (air %ld, enter %ld, history %ld, ground %ld), %ld true, %ld "
              "requests (%ld from air, %ld cylinder, %ld perch), %ld history true, ground %ld wall run %ld crawl, "
              "%ld mismatches\n",
              n, mode[0], mode[1], mode[2], mode[3], taken, reqs, airReq, cyl, perch, histTrue, groundRun,
              groundCrawl, bad);
  return bad ? 1 : 0;
}
