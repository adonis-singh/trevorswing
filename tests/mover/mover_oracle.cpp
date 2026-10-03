// Oracle test of port/mover: runs the original MoveProcessorGroundStandard probe issue vf10 0x3529830, aim vf13
// 0x35296e0 and collect vf11 0x352a330 (vf10, vf16 0x3528cf0 and vf17 0x3528f10 through the processor's vtable), and
// the MoverStandard movement mode vf18 0x350ec00, ground state vf26 0x350ff60 (vf18 through the mover's vtable),
// placement 0x3515440 (vf19 0x350f070 through it; the actor position it sets is logged), submit vf25 0x350fb60 (with
// 0x3511140 and vf22 0x350f230; the rider and 0x3511840 answered, no CVCResolver), orient vf24 0x350f4c0 (the
// actor rotation it sets is logged; the rider's turn 0x35342e0 is an answer), rider motion vf27 0x3510e30, move
// end vf23 0x350f490, the facing turn 0x3511d80 (snap, spring and the rider's turn 0x35137d0; the actor rotation it sets is logged), the pose move
// 0x3514690 (the rider's turn on the given rows), hold 0x3514aa0, facing move 0x35144f0 and publish 0x3513d10 from Spider-Man2.exe (mapped at 0x140000000), with 0x352b260,
// RotateAxisAngle 0x3129160, AngleBetween 0x31272c0, Normalize 0x38a3d0, MoveTowards 0x3113c10, the record clear
// 0x350a890 and ucrtbase cosf/powf real and every engine call patched to a recorder answering from the step's
// answers; the port answers from the same answers. Each case runs a random sequence of these steps on one processor
// and mover. Compared after every step: the ordered logs of the calls with effects, with their arguments, the
// processor, the mover, the collision results the steps wrote, the material component and the mode.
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
#include <unordered_map>
#include <vector>

#include "../math/pe.h"
#include "msm2/mover.h"
#include "msm2/moving_surface.h"

using namespace msm2;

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
      case 5: return next() & 1 ? INFINITY : -INFINITY;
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
    if (chance(4)) return v(1.0f);
    if (chance(10)) {
      Vec3 a{0, 0, 0};
      (&a.x)[next() % 3] = chance(50) ? 1.0f : -1.0f;
      return a;
    }
    return unit();
  }
};

#define KINDS(X)                                                                                                  \
  X(Xform) X(Mover) X(Flag) X(ReqFilter) X(ReqReset) X(ReqOwner) X(ReqActor) X(ReqFilter2) X(ReqDone) X(IssueSet) \
  X(ISweep) X(IRay) X(Sweep) X(Ray) X(Filter) X(Ready) X(Result) X(SetPos) X(SetNormal) X(SetFlags) X(PathEntity) \
  X(PathRelease) X(Platform) X(PlatformFind) X(MaskReq) X(MaskDone) X(Post) X(MsgXform) X(Place) X(SetRot)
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
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T>
void wr(uint8_t* b, size_t off, const T& v) {
  std::memcpy(b + off, &v, sizeof v);
}
template <class T>
T rd(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

// One hit of a fake collision result.
struct Hit {
  uint32_t flags;
  Vec3 pos, normal;
  int32_t material;
  uint32_t f9c, value;
  uint8_t ent[0x10];  // entity: +0x8 u16, +0xc u32
  uint32_t hasEnt;
};
struct FakeResult {
  int32_t count;
  Hit hits[4];
  uint64_t part;
};

// Answers of one step.
struct Ans {
  bool mover, flag, paused;
  Mat4 xform;
  uint64_t nextResult;
  uint32_t nextHandle;
  std::unordered_map<uint32_t, bool> ready;
  std::unordered_map<uint32_t, int> result;  // handle -> index into the results
  bool comp, body;
  Vec3 row1;
  float scale;
  bool pathEnt, platform, platFind;
  uint8_t pathType, kind;
  uint32_t pathValue, findValue;
  int16_t findId;
  bool groundProc;  // mover +0x760 resolves to the processor
  uint16_t mask;
  float dt;
  Vec3 actorPos, vel;
  bool velComp;
  uint32_t frameId;
  bool rider, riderSurf;  // mover +0x740 and the rider's +0x8c resolve
  uint8_t surfByte;       // surface +0x21b
  Quat riderQ;            // 0x35342e0(rider)
  bool attachEnt, update;  // 0x28a8970(rider +0x90), Update 0x3534930
};

Ans g_a;
Log g_olog;

alignas(16) uint8_t g_P[0x150];      // original processor
alignas(16) uint8_t g_mover[0x780];  // original MoverStandard
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_body[0x80];    // [actor]: row 1 at +0x10, scale at +0x74
alignas(16) uint8_t g_comp[0x300];   // 0x29bd7b0(proc +0x68): material at +0x24c
alignas(16) uint8_t g_tableobj[0x40];
uint32_t g_table[64];
alignas(16) uint8_t g_pathent[0x40];
alignas(16) uint8_t g_platobj[0x10];
alignas(16) uint8_t g_find[0x40];
FakeResult g_res[10];
uint8_t g_owner;  // 0x3522d10 result
void* g_vtbl[18];
void* g_mvtbl[27];  // MoverStandard vtable: vf18 the exe's
alignas(16) uint8_t g_msg[0x140];
alignas(16) uint8_t g_velcomp[0x10];
alignas(16) uint8_t g_rider[sizeof(msm2::surface::Rider)];
alignas(16) uint8_t g_surf[0x220];
const uint32_t kHandle = 0x5a5a1234;
const uint32_t kMsgUnset = 0xdeadbeef;

int resIndex(uint64_t r) {
  const int64_t d = (const uint8_t*)r - (const uint8_t*)g_res;
  if (d < 0 || d % sizeof(FakeResult) || d / sizeof(FakeResult) >= 10) std::abort();
  return int(d / sizeof(FakeResult));
}
Hit& hitOf(FakeResult* res, uint64_t r, int i) {
  FakeResult& f = res[resIndex(r)];
  if (i < 0 || i >= f.count) std::abort();
  return f.hits[i];
}
uint32_t entityId(const Hit& h) {
  uint16_t e8;
  uint32_t ec;
  std::memcpy(&e8, h.ent + 8, 2);
  std::memcpy(&ec, h.ent + 0xc, 4);
  return uint32_t(e8 & 0x7ff) << 20 | (ec & 0xfffff);
}

MSABI Mat4* o_xform(void* a, Mat4* out) {
  if (a != g_actor) std::abort();
  g_olog.add(kXform);
  *out = g_a.xform;
  return out;
}
// 0x378800(actor): the actor position, the translation of the xform the port reads.
MSABI const Vec3* o_xformpos(void* a) {
  if (a != g_actor) std::abort();
  g_olog.add(kXform);
  static Vec3 p;
  p = {g_a.xform.r[3].x, g_a.xform.r[3].y, g_a.xform.r[3].z};
  return &p;
}
MSABI void* o_mover(void* p) {
  if (p != g_P) std::abort();
  g_olog.add(kMover);
  return g_a.mover ? g_mover : nullptr;
}
MSABI uint64_t o_flag(void* a) {
  if (a != g_actor) std::abort();
  g_olog.add(kFlag);
  return g_a.flag ? 0x1234 : 0;
}
uint32_t reqOk(void* req) { return req == g_P + 0x128; }
MSABI void o_reqfilter(void* req, uint32_t f, uint64_t one) { g_olog.add(kReqFilter, W(reqOk(req), f, uint32_t(one & 0xff))); }
MSABI void o_reqreset(void* req) { g_olog.add(kReqReset, W(reqOk(req))); }
MSABI void* o_owner(void* p) {
  if (p != g_P) std::abort();
  return &g_owner;
}
MSABI void o_reqowner(void* req, void* o) { g_olog.add(kReqOwner, W(reqOk(req), uint32_t(o == &g_owner))); }
MSABI void o_reqactor(void* req, void* a) { g_olog.add(kReqActor, W(reqOk(req), uint32_t(a == g_actor))); }
MSABI void o_reqfilter2(void* req, uint32_t f, uint64_t one) {
  g_olog.add(kReqFilter2, W(reqOk(req), f, uint32_t(one & 0xff)));
}
MSABI void o_vf14(void* p, void* req) {
  if (p != g_P) std::abort();
  g_olog.add(kReqDone, W(reqOk(req)));
}
MSABI void o_issueset(void* p, void* req, const Vec3* s, const Vec3* e, const Vec3* side, void* m4c, uint64_t set) {
  if (p != g_P || m4c != g_mover + 0x4c) std::abort();
  g_olog.add(kIssueSet, W(reqOk(req), *s, *e, *side, uint32_t(set & 0xff)));
}
uint32_t nextHandle(uint32_t& h) {
  const uint32_t v = h;
  h = v * 1664525u + 1013904223u;
  return v;
}
uint64_t nextResult(uint64_t& r) {
  const uint64_t v = r;
  r = v * 6364136223846793005ull + 1442695040888963407ull;
  return v;
}
MSABI uint32_t* o_isweep(void*, uint32_t* out, void* req, const Vec3* from, const Vec3* to, float radius, uint64_t a7,
                         void*) {
  g_olog.add(kISweep, W(reqOk(req), *from, *to, fb(radius), uint32_t(a7 & 0xff)));
  *out = nextHandle(g_a.nextHandle);
  return out;
}
MSABI uint32_t* o_iray(void*, uint32_t* out, void* req, const Vec3* from, const Vec3* to, uint64_t a6, uint64_t a7,
                       void*) {
  g_olog.add(kIRay, W(reqOk(req), *from, *to, uint32_t(a6 & 0xff), uint32_t(a7 & 0xff)));
  *out = nextHandle(g_a.nextHandle);
  return out;
}
MSABI uint64_t o_sweep(void*, void* req, const Vec3* from, const Vec3* to, float radius, void*) {
  g_olog.add(kSweep, W(reqOk(req), *from, *to, fb(radius)));
  return nextResult(g_a.nextResult);
}
MSABI uint64_t o_ray(void*, void* req, const Vec3* from, const Vec3* to, void*) {
  g_olog.add(kRay, W(reqOk(req), *from, *to));
  return nextResult(g_a.nextResult);
}
MSABI void o_vf12(void* p, uint64_t r) {
  if (p != g_P) std::abort();
  g_olog.add(kFilter, W(r));
}
MSABI uint64_t o_ready(const uint32_t* h) {
  g_olog.add(kReady, W(*h));
  auto it = g_a.ready.find(*h);
  return it != g_a.ready.end() && it->second;
}
MSABI void* o_result(uint32_t* h) {
  g_olog.add(kResult, W(*h));
  auto it = g_a.result.find(*h);
  *h = 0xffff;
  return it == g_a.result.end() ? nullptr : &g_res[it->second];
}
MSABI int32_t o_count(uint64_t r) { return g_res[resIndex(r)].count; }
MSABI uint32_t o_hflags(uint64_t r, int i) { return hitOf(g_res, r, i).flags; }
MSABI Vec3* o_hpos(uint64_t r, int i) { return &hitOf(g_res, r, i).pos; }
MSABI Vec3* o_hnormal(uint64_t r, int i) { return &hitOf(g_res, r, i).normal; }
MSABI int32_t o_hmat(uint64_t r, int i) { return hitOf(g_res, r, i).material; }
MSABI uint32_t o_h9c(uint64_t r, int i) { return hitOf(g_res, r, i).f9c; }
MSABI uint32_t* o_hvalue(uint64_t r, int i) { return &hitOf(g_res, r, i).value; }
MSABI void* o_hent(uint64_t r, int i) {
  Hit& h = hitOf(g_res, r, i);
  return h.hasEnt ? h.ent : nullptr;
}
MSABI uint64_t* o_hpart(uint64_t r, uint64_t* out, int zero) {
  if (zero) std::abort();
  *out = g_res[resIndex(r)].part;
  return out;
}
MSABI void o_setpos(uint64_t r, int i, const Vec3* p) {
  g_olog.add(kSetPos, W(uint32_t(resIndex(r)), i, *p));
  hitOf(g_res, r, i).pos = *p;
}
MSABI void o_setnormal(uint64_t r, int i, const Vec3* n) {
  g_olog.add(kSetNormal, W(uint32_t(resIndex(r)), i, *n));
  hitOf(g_res, r, i).normal = *n;
}
MSABI void o_setflags(uint64_t r, int i, uint32_t f) {
  g_olog.add(kSetFlags, W(uint32_t(resIndex(r)), i, f));
  hitOf(g_res, r, i).flags = f;
}
MSABI void* o_matcomp(void* h) {
  if (h != g_P + 0x68) std::abort();
  return g_a.comp ? g_comp : nullptr;
}
MSABI void* o_pathent(int16_t id) {
  g_olog.add(kPathEntity, W(uint32_t(uint16_t(id))));
  return g_a.pathEnt ? g_pathent : nullptr;
}
MSABI void o_pathrel(void* e) {
  if (e != g_pathent) std::abort();
  g_olog.add(kPathRelease);
}
MSABI void* o_platform(void* rec, uint32_t id) {
  if (rec != g_mover + 0x1ac) std::abort();
  g_olog.add(kPlatform, W(id));
  return g_a.platform ? g_platobj : nullptr;
}
MSABI void* o_platfind(void* pl, uint64_t part, const Vec3* pt, const Vec3* n) {
  if (pl != g_platobj) std::abort();
  g_olog.add(kPlatformFind, W(part, *pt, *n));
  return g_a.platFind ? g_find : nullptr;
}
MSABI uint64_t o_kind(void* s) {
  if (s != g_find) std::abort();
  return g_a.kind;
}
MSABI void o_maskreq(uint8_t* req, uint32_t filter) {
  g_olog.add(kMaskReq, W(filter));
  wr(req, 6, g_a.mask);
}
MSABI void* o_groundproc(void* h) {
  if (h != g_mover + 0x760) std::abort();
  return g_a.groundProc ? g_P : nullptr;
}
MSABI void o_maskdone(void*) { g_olog.add(kMaskDone); }
MSABI float o_dt(void* m) {
  if (m != g_mover) std::abort();
  return g_a.dt;
}
MSABI const uint32_t* o_handle(void* m, uint32_t* out) {
  if (m != g_mover) std::abort();
  *out = kHandle;
  return out;
}
MSABI void* o_post(void* sys, uint32_t hash, uint32_t h, uint32_t* hp, uint32_t one) {
  if (sys != (void*)RVA(0xbb51c20) || *hp != h) std::abort();
  g_olog.add(kPost, W(hash, h, one));
  std::memset(g_msg, 0, sizeof g_msg);
  wr(g_msg, 0x138, kMsgUnset);
  return g_msg;
}
MSABI const Vec3* o_actorpos(void* a) {
  if (a != g_actor) std::abort();
  return &g_a.actorPos;
}
MSABI void* o_velcomp(void* h) {
  if (h != g_mover + 0x740) std::abort();
  return g_a.velComp ? g_velcomp : nullptr;
}
MSABI Vec3* o_vel(void* c, Vec3* out) {
  if (c != g_velcomp) std::abort();
  *out = g_a.vel;
  return out;
}
MSABI void o_msgxform(void* p, const Mat4* xf, uint64_t one) {
  g_olog.add(kMsgXform, W(uint32_t(p == g_msg + 0x48), *xf, uint32_t(one & 0xff), rd<uint32_t>(g_msg, 0x138),
                          rd<uint64_t>(g_msg, 8), rd<uint64_t>(g_msg, 0x18)));
}

MSABI void o_place(void* e, const Vec3* p) {
  if (e != g_body) std::abort();
  g_olog.add(kPlace, W(*p));
}
MSABI void* o_rider(void* h) {
  if (h != g_mover + 0x740) std::abort();
  return g_a.rider ? g_rider : nullptr;
}
MSABI void* o_ridersurf(void* h) {
  if (h != g_rider + 0x8c) std::abort();
  return g_a.riderSurf ? g_surf : nullptr;
}
MSABI Quat* o_riderturn(void* c, Quat* out) {
  if (c != g_rider) std::abort();
  *out = g_a.riderQ;
  return out;
}
MSABI void* o_attachent(void* h) {
  if (h != g_rider + 0x90) std::abort();
  return g_a.attachEnt ? g_pathent : nullptr;
}
MSABI void* o_groundent(void* h) {
  if (h != g_mover + 0x1b0) std::abort();
  return g_pathent;
}
MSABI uint64_t o_update(void* rider, void*) {
  if (rider != g_rider) std::abort();
  return g_a.update;
}
MSABI void o_slide(uint8_t* m) {
  if (m != g_mover) std::abort();
  const float f = rd<float>(m, 0x73c);
  if ((rd<uint32_t>(m, 0x77c) & 0xc000) != 0xc000 && (f < 0.0f || f > 0.0f)) std::abort();
}
MSABI void* o_cvc(void* h) {
  if (h != g_mover + 0x770) std::abort();
  return nullptr;
}
MSABI void o_setrot(void* e, const Mat3* rows) {
  if (e != g_body) std::abort();
  g_olog.add(kSetRot, W(*rows));
}
// 0x2cf6980(entity, &xform): the facing turn sets the actor's rotation with its own translation.
MSABI void o_setxform(void* e, const Mat4* xf) {
  if (e != g_body) std::abort();
  for (int i = 0; i < 3; ++i)
    if (xf->r[i].w != 0.0f) std::abort();
  if (std::memcmp(&xf->r[3], &g_a.xform.r[3], 12) || xf->r[3].w != 1.0f) std::abort();
  const Mat3 rows{{{xf->r[0].x, xf->r[0].y, xf->r[0].z}, {xf->r[1].x, xf->r[1].y, xf->r[1].z}, {xf->r[2].x, xf->r[2].y, xf->r[2].z}}};
  g_olog.add(kSetRot, W(rows));
}

void install() {
  struct P {
    uint64_t site;
    void* fn;
  };
  const P patches[] = {
      // aim vf13 0x35296e0, issue 0x3529830 and 0x352b260
      {0x35296e9, (void*)&o_mover},
      {0x3529851, (void*)&o_xform}, {0x352b284, (void*)&o_xform}, {0x3529859, (void*)&o_mover},
      {0x3529a31, (void*)&o_flag}, {0x3529d75, (void*)&o_reqfilter}, {0x3529d7d, (void*)&o_reqreset},
      {0x3529d89, (void*)&o_owner}, {0x3529d94, (void*)&o_reqowner}, {0x3529d9f, (void*)&o_reqactor},
      {0x3529db4, (void*)&o_reqfilter2}, {0x3529ec6, (void*)&o_issueset}, {0x352a13b, (void*)&o_issueset},
      {0x3529f71, (void*)&o_isweep}, {0x3529fb9, (void*)&o_iray}, {0x352a0b1, (void*)&o_iray},
      {0x352a179, (void*)&o_sweep}, {0x352a1c3, (void*)&o_ray}, {0x352a2b2, (void*)&o_ray},
      // collect 0x352a330
      {0x352a380, (void*)&o_ready}, {0x352a395, (void*)&o_ready}, {0x352a3b0, (void*)&o_result},
      {0x352a3cd, (void*)&o_result}, {0x352a3f1, (void*)&o_result}, {0x352a41b, (void*)&o_result},
      {0x352a445, (void*)&o_result}, {0x352a46f, (void*)&o_result}, {0x352a499, (void*)&o_result},
      {0x352a4c3, (void*)&o_result}, {0x352a4ed, (void*)&o_result}, {0x352a514, (void*)&o_result},
      {0x352a530, (void*)&o_mover}, {0x352a5af, (void*)&o_count}, {0x352a890, (void*)&o_count},
      {0x352abbd, (void*)&o_count}, {0x352ae3f, (void*)&o_count}, {0x352a633, (void*)&o_hflags},
      {0x352a822, (void*)&o_hflags}, {0x352a8b2, (void*)&o_hflags}, {0x352ab7d, (void*)&o_hflags},
      {0x352a6a9, (void*)&o_xform}, {0x352a722, (void*)&o_hpos}, {0x352aa5d, (void*)&o_hpos},
      {0x352aa6f, (void*)&o_hpos}, {0x352a813, (void*)&o_setpos}, {0x352a8cb, (void*)&o_hnormal},
      {0x352a974, (void*)&o_hnormal}, {0x352ac4c, (void*)&o_hnormal}, {0x352abae, (void*)&o_setnormal},
      {0x352ac3d, (void*)&o_setnormal}, {0x352adfe, (void*)&o_setflags}, {0x352aeb4, (void*)&o_pathent},
      {0x352aeea, (void*)&o_pathrel}, {0x352af1b, (void*)&o_platform}, {0x352af69, (void*)&o_platfind},
      {0x352af79, (void*)&o_kind},
      // vf16 0x3528cf0, vf17 0x3528f10
      {0x3528d1a, (void*)&o_mover}, {0x3528d79, (void*)&o_hpos}, {0x3528dc9, (void*)&o_hnormal},
      {0x3528e13, (void*)&o_hmat}, {0x3528e24, (void*)&o_matcomp}, {0x3528e36, (void*)&o_hmat},
      {0x3528e5f, (void*)&o_hmat}, {0x3528e75, (void*)&o_hpart}, {0x3528e89, (void*)&o_hflags},
      {0x3528e99, (void*)&o_h9c}, {0x3528ea9, (void*)&o_hvalue}, {0x3528eb7, (void*)&o_hent},
      {0x3528f19, (void*)&o_mover},
      // vf18 0x350ec00
      {0x350ef9d, (void*)&o_maskreq}, {0x350efaa, (void*)&o_groundproc}, {0x350f05a, (void*)&o_maskdone},
      // vf26 0x350ff60
      {0x350ffb8, (void*)&o_dt}, {0x3510306, (void*)&o_handle}, {0x351038f, (void*)&o_handle},
      {0x351035a, (void*)&o_post}, {0x35103e3, (void*)&o_post}, {0x35103f3, (void*)&o_xform},
      {0x3510402, (void*)&o_msgxform},
      // publish 0x3513d10
      {0x3513d57, (void*)&o_actorpos}, {0x35140d6, (void*)&o_velcomp}, {0x35140e8, (void*)&o_vel},
      // placement 0x3515440
      {0x35157eb, (void*)&o_place},
      // orient vf24 0x350f4c0
      {0x350f535, (void*)&o_xform}, {0x350f5e3, (void*)&o_rider}, {0x350f5fb, (void*)&o_ridersurf},
      {0x350f61e, (void*)&o_riderturn}, {0x350f653, (void*)&o_riderturn}, {0x350f7fc, (void*)&o_dt},
      {0x350fb20, (void*)&o_setrot},
      // submit vf25 0x350fb60 (0x3511140 and vf22 0x350f230 real)
      {0x350fc0b, (void*)&o_rider}, {0x3510e7d, (void*)&o_rider}, {0x350fc3b, (void*)&o_attachent}, {0x350fc60, (void*)&o_groundent},
      {0x350fcb2, (void*)&o_update}, {0x350fd0d, (void*)&o_dt}, {0x350fd85, (void*)&o_slide},
      {0x350fda5, (void*)&o_cvc},
      // facing turn 0x3511d80
      {0x3511e21, (void*)&o_xform}, {0x3512355, (void*)&o_dt}, {0x3512473, (void*)&o_setxform},
      {0x351249d, (void*)&o_setxform},
      // its rider turn 0x35137d0 (0x3534300 real on the rider's +0x54/+0x70)
      {0x35137fb, (void*)&o_rider}, {0x351383b, (void*)&o_ridersurf}, {0x351385f, (void*)&o_riderturn},
      // pose move 0x3514690 (0x3514d60, 0x3511d80 and 0x3509a00 real)
      {0x351479b, (void*)&o_setrot}, {0x35147d7, (void*)&o_dt}, {0x3514886, (void*)&o_xformpos},
      // facing move 0x35144f0 and hold 0x3514aa0: the first actor position read takes [actor] +0x30 directly
      {0x3514543, (void*)&o_xformpos}, {0x3514aeb, (void*)&o_xformpos},
  };
  for (const P& p : patches) patch_call(p.site, p.fn);
  g_vtbl[10] = (void*)RVA(0x3529830);
  g_vtbl[12] = (void*)&o_vf12;
  g_vtbl[14] = (void*)&o_vf14;
  g_vtbl[16] = (void*)RVA(0x3528cf0);
  g_vtbl[17] = (void*)RVA(0x3528f10);
  g_mvtbl[18] = (void*)RVA(0x350ec00);
  g_mvtbl[19] = (void*)RVA(0x350f070);
  g_mvtbl[21] = (void*)&o_dt;
  g_mvtbl[22] = (void*)RVA(0x350f230);
  void* table = g_table;
  std::memcpy(g_tableobj + 0x20, &table, 8);
  void* tableobj = g_tableobj;
  std::memcpy((void*)RVA(0x9fb1b20), &tableobj, 8);
}

struct PortWorld final : mover::MoverWorld {
  const Ans& a;
  mover::MoverStandard* m;
  FakeResult* res;
  uint32_t* comp;
  const uint8_t* req;
  Log log;
  uint64_t result;
  uint32_t handle;
  PortWorld(const Ans& a, mover::MoverStandard* m, FakeResult* res, uint32_t* comp, const uint8_t* req)
      : a(a), m(m), res(res), comp(comp), req(req), result(a.nextResult), handle(a.nextHandle) {}
  uint32_t reqOk(const uint8_t* r) { return r == req; }
  Mat4 ActorXform() override {
    log.add(kXform);
    return a.xform;
  }
  mover::MoverStandard* Mover() override {
    log.add(kMover);
    return a.mover ? m : nullptr;
  }
  bool ActorFlag() override {
    log.add(kFlag);
    return a.flag;
  }
  void RequestSetup(uint8_t* r, uint32_t filter) override {
    log.add(kReqFilter, W(reqOk(r), filter, 1u));
    log.add(kReqReset, W(reqOk(r)));
    log.add(kReqOwner, W(reqOk(r), 1u));
    log.add(kReqActor, W(reqOk(r), 1u));
  }
  void RequestFinish(uint8_t* r, uint32_t filter2) override {
    log.add(kReqFilter2, W(reqOk(r), filter2, 1u));
    log.add(kReqDone, W(reqOk(r)));
  }
  bool Paused() override { return a.paused; }
  uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    log.add(kSweep, W(1u, from, to, fb(radius)));
    return nextResult(result);
  }
  uint64_t Ray(const Vec3& from, const Vec3& to) override {
    log.add(kRay, W(1u, from, to));
    return nextResult(result);
  }
  void Filter(uint64_t r) override { log.add(kFilter, W(r)); }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    log.add(kISweep, W(1u, from, to, fb(radius), 1u));
    return nextHandle(handle);
  }
  uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
    log.add(kIRay, W(1u, from, to, 0u, 1u));
    return nextHandle(handle);
  }
  void IssueSet(const Vec3& s, const Vec3& e, const Vec3& side, bool set) override {
    log.add(kIssueSet, W(1u, s, e, side, uint32_t(set)));
  }
  bool Ready(uint32_t h) override {
    log.add(kReady, W(h));
    auto it = a.ready.find(h);
    return it != a.ready.end() && it->second;
  }
  uint64_t Result(uint32_t& h) override {
    log.add(kResult, W(h));
    auto it = a.result.find(h);
    h = 0xffff;
    return it == a.result.end() ? 0 : uint64_t(&g_res[it->second]);
  }
  int HitCount(uint64_t r) override { return res[resIndex(r)].count; }
  uint32_t HitFlags(uint64_t r, int i) override { return hitOf(res, r, i).flags; }
  Vec3 HitPos(uint64_t r, int i) override { return hitOf(res, r, i).pos; }
  Vec3 HitNormal(uint64_t r, int i) override { return hitOf(res, r, i).normal; }
  int32_t HitMaterial(uint64_t r, int i) override { return hitOf(res, r, i).material; }
  uint32_t Hit9c(uint64_t r, int i) override { return hitOf(res, r, i).f9c; }
  uint32_t HitValue(uint64_t r, int i) override { return hitOf(res, r, i).value; }
  uint64_t HitPart(uint64_t r) override { return res[resIndex(r)].part; }
  uint32_t HitEntity(uint64_t r, int i) override {
    const Hit& h = hitOf(res, r, i);
    return h.hasEnt ? entityId(h) : 0;
  }
  void SetHitPos(uint64_t r, int i, const Vec3& p) override {
    log.add(kSetPos, W(uint32_t(resIndex(r)), i, p));
    hitOf(res, r, i).pos = p;
  }
  void SetHitNormal(uint64_t r, int i, const Vec3& n) override {
    log.add(kSetNormal, W(uint32_t(resIndex(r)), i, n));
    hitOf(res, r, i).normal = n;
  }
  void SetHitFlags(uint64_t r, int i, uint32_t f) override {
    log.add(kSetFlags, W(uint32_t(resIndex(r)), i, f));
    hitOf(res, r, i).flags = f;
  }
  bool MaterialComponent() override { return a.comp; }
  void SetMaterialEntry(int index) override { *comp = g_table[index]; }
  bool ActorBody(Vec3* row1, float* scale) override {
    if (!a.body) return false;
    *row1 = a.row1;
    *scale = a.scale;
    return true;
  }
  bool PathEntity(int16_t id, uint8_t* type, uint32_t* value) override {
    log.add(kPathEntity, W(uint32_t(uint16_t(id))));
    if (!a.pathEnt) return false;
    *type = a.pathType;
    *value = a.pathValue;
    return true;
  }
  void PathRelease() override { log.add(kPathRelease); }
  bool Platform(uint32_t id) override {
    log.add(kPlatform, W(id));
    return a.platform;
  }
  bool PlatformFind(uint64_t part, const Vec3& point, const Vec3& normal, uint8_t* kind, int16_t* id,
                    uint32_t* value) override {
    log.add(kPlatformFind, W(part, point, normal));
    if (!a.platFind) return false;
    *kind = a.kind;
    *id = a.findId;
    *value = a.findValue;
    return true;
  }
  uint16_t GroundMask(uint32_t filter) override {
    log.add(kMaskReq, W(filter));
    if (a.groundProc) log.add(kReqDone, W(0u));
    log.add(kMaskDone);
    return a.mask;
  }
  float Dt() override { return a.dt; }
  void message(uint32_t hash, uint32_t material, uint64_t bits) {
    log.add(kPost, W(hash, kHandle, 1u));
    log.add(kXform);
    log.add(kMsgXform, W(1u, a.xform, 1u, material, bits, bits));
  }
  void LeftGround() override { message(0xcba7688f, kMsgUnset, 0); }
  void Landed(uint32_t material) override { message(0x16df9b41, material, 0x200); }
  Vec3 ActorPosition() override { return a.actorPos; }
  Vec3 Velocity() override { return a.velComp ? a.vel : Vec3{0, 0, 0}; }
  uint32_t FrameId() override { return a.frameId; }
  bool RiderTurn(bool any, Quat* q) override {
    if (!a.rider || !a.riderSurf || !(a.surfByte || any)) return false;
    *q = a.riderQ;
    return true;
  }
  void SetActorRotation(const Mat3& rows) override {
    if (a.body) log.add(kSetRot, W(rows));
  }
  bool RiderStep() override { return a.rider && (m->ground.sweepValid || a.attachEnt) && a.update; }
  const msm2::surface::Rider* Rider() override {
    return a.rider ? reinterpret_cast<const msm2::surface::Rider*>(g_rider) : nullptr;
  }
};

uint8_t flagByte(Rng& r) { return r.chance(60) ? 0 : r.chance(90) ? 1 : uint8_t(r.next()); }

void make_state(Rng& r) {
  for (size_t k = 0; k < sizeof g_P; k += 4) wr(g_P, k, uint32_t(r.next()));
  wr(g_P, 0, (void*)g_vtbl);
  wr(g_P, 0x10, (void*)g_actor);
  const Vec3 base = r.v(50.0f);
  wr(g_P, 0x50, base);
  wr(g_P, 0x110, r.chance(30) ? base : r.v(50.0f));
  wr(g_P, 0x6c, r.chance(80) ? r.uni(-1.0f, 1.0f) : r.f(2.0f));
  for (int k = 0x120; k <= 0x124; k++) g_P[k] = flagByte(r);
  wr(g_P, 0x148, r.chance(50) ? int32_t(-1) : int32_t(r.next() % 200));
  wr(g_P, 0x14c, r.chance(50) ? 0u : uint32_t(r.next()));

  for (size_t k = 0; k < sizeof g_mover; k += 4) wr(g_mover, k, uint32_t(r.next()));
  wr(g_mover, 0, (void*)g_mvtbl);
  wr(g_mover, 0x10, (void*)g_actor);
  const Vec3 up = r.dir();
  wr(g_mover, 0x8c, r.chance(30) ? Vec3{0, 0, 0} : r.v(1.0f));
  wr(g_mover, 0x98, r.v(1.0f));
  wr(g_mover, 0x104, up);
  wr(g_mover, 0x110, r.chance(20) ? base : Vec3{base.x + r.f(1.0f), base.y + r.f(1.0f), base.z + r.f(1.0f)});
  wr(g_mover, 0x11c, r.v(50.0f));
  wr(g_mover, 0x128, r.chance(50) ? Vec3{0, 0, 0} : r.v(0.5f));
  wr(g_mover, 0x134, r.chance(50) ? Vec3{0, 0, 0} : r.v(0.5f));
  wr(g_mover, 0xa4, r.chance(5) ? r.f(1.0f) : r.uni(0.05f, 0.6f));
  wr(g_mover, 0xa8, r.f(1.0f));
  wr(g_mover, 0xac, r.f(3.0f));
  g_mover[0xb8] = flagByte(r);
  g_mover[0xb9] = flagByte(r);
  uint32_t flags = uint32_t(r.next()) & ~0x182b8004u;
  for (uint32_t bit : {0x4u, 0x8000u, 0x10000u, 0x20000u, 0x80000u, 0x200000u, 0x8000000u, 0x10000000u})
    if (r.chance(bit == 0x20000u ? 50 : 20)) flags |= bit;
  if (r.chance(50)) flags &= ~7u;
  wr(g_mover, 0x154, flags);
  g_mover[0x150] = r.chance(20) ? 0 : uint8_t(r.next());
  Vec3 bmin{0, 0, 0};
  if (r.chance(60)) {
    bmin = r.v(2.0f);
    if (r.chance(20)) bmin.x = bmin.y = 0.0f;
  }
  wr(g_mover, 0x190, bmin);
  wr(g_mover, 0x19c, r.v(2.0f));
  wr(g_mover, 0x1ac + 0x08, r.v(50.0f));
  wr(g_mover, 0x1ac + 0x20, r.dir());
  if (r.chance(50)) wr(g_mover, 0x1ac, uint32_t(r.next()) & 0xffffff);
  g_mover[0x1ac + 0xa0] = flagByte(r);
  wr(g_mover, 0x2ac, r.v(50.0f));
  wr(g_mover, 0x5d4, r.chance(90) ? r.uni(0.1f, 0.8f) : r.f(1.0f));
  wr(g_mover, 0x5dc, r.chance(90) ? r.uni(0.1f, 0.8f) : r.f(1.0f));
  wr(g_mover, 0x5e0, r.chance(90) ? r.uni(0.3f, 1.3f) : r.f(2.0f));
  wr(g_comp, 0x24c, uint32_t(r.next()));

  // vf18 inputs
  if (r.chance(85)) wr(g_mover, 0x154, rd<uint32_t>(g_mover, 0x154) & ~0x1000000u);
  g_mover[0x1ac + 0xa1] = flagByte(r);
  const Vec3 refUp = r.chance(70) ? up : r.dir();
  const Vec3 gp = rd<Vec3>(g_mover, 0x1ac + 0x08);
  if (r.chance(80)) {
    const float h = r.chance(10) ? r.f(1.0f) : r.uni(-1.0f, 1.5f);
    wr(g_mover, 0x2ac, Vec3{gp.x + refUp.x * h + r.uni(-0.3f, 0.3f), gp.y + refUp.y * h, gp.z + refUp.z * h});
  }
  if (r.chance(50)) wr(g_mover, 0x1ac + 0x8c, uint32_t(r.next() % 8));
  wr(g_mover, 0x2bc, r.v(5.0f));
  wr(g_mover, 0x2ec, r.chance(70) ? up : r.dir());
  wr(g_mover, 0x3b8, r.chance(30) ? Vec3{0, 0, 0} : r.v(0.3f));
  wr(g_mover, 0x450, r.chance(80) ? r.uni(0.01f, 0.05f) : r.f(1.0f));
  wr(g_mover, 0x5d8, r.chance(90) ? r.uni(0.0f, 1.0f) : r.f(1.0f));
  wr(g_mover, 0x5dc, r.chance(90) ? r.uni(-0.8f, 0.1f) : r.f(1.0f));
  const float slope = rd<float>(g_mover, 0x5e0);
  const float cached = r.chance(50) ? slope : r.chance(90) ? r.uni(0.3f, 1.3f) : r.f(2.0f);
  wr(g_mover, 0x6ec, cached);
  wr(g_mover, 0x6f0, r.chance(60) ? std::cos(cached) : r.chance(90) ? r.uni(-0.2f, 1.0f) : r.f(1.0f));
  wr(g_mover, 0x600, r.dir());
  wr(g_mover, 0x60c, refUp);
  wr(g_mover, 0x6dc, r.chance(90) ? r.uni(-1.0f, 1.0f) : r.f(1.0f));
  g_mover[0x716] = r.chance(90) ? uint8_t(r.next() % 3) : uint8_t(r.next());
  g_mover[0x717] = r.chance(30) ? 0xff : r.chance(60) ? uint8_t(r.next() % 8) : uint8_t(r.next());
  wr(g_mover, 0x718, r.chance(80) ? r.uni(-0.2f, 0.2f) : r.f(5.0f));
  uint32_t f2 = uint32_t(r.next());
  if (r.chance(80)) f2 &= ~0x400000u;
  wr(g_mover, 0x77c, f2);
  if (r.chance(5)) {  // rise exactly 0.005: surface normal = up, no move
    wr(g_mover, 0x600, up);
    wr(g_mover, 0x718, FloatFromBits(0x3ba3d70a));
    wr(g_mover, 0x2bc, Vec3{0, 0, 0});
  }

  // vf26 inputs
  f2 = rd<uint32_t>(g_mover, 0x77c) & ~0x140600c0u;
  for (uint32_t bit : {0x40u, 0x80u, 0x20000u, 0x40000u, 0x80000u, 0x4000000u, 0x10000000u})
    if (r.chance(15)) f2 |= bit;
  wr(g_mover, 0x77c, f2);
  const Vec3 pos = rd<Vec3>(g_mover, 0x110), tgt = rd<Vec3>(g_mover, 0x2ac);
  if (r.chance(70)) wr(g_mover, 0x11c, Vec3{pos.x + r.uni(-0.5f, 0.5f), pos.y + r.uni(-0.5f, 0.5f), pos.z + r.uni(-0.5f, 0.5f)});
  if (r.chance(30)) wr(g_mover, 0x2ac, Vec3{pos.x + r.f(0.3f), pos.y + r.f(0.3f), pos.z + r.f(0.3f)});
  wr(g_mover, 0x14c, r.chance(50) ? 0.0f : r.chance(90) ? r.uni(-0.5f, 0.5f) : r.f(1.0f));
  g_mover[0x1a8] = flagByte(r);
  wr(g_mover, 0x5e4, r.f(1.0f));
  const Vec3 near{tgt.x + r.f(1.0f), tgt.y + r.f(1.0f), tgt.z + r.f(1.0f)};
  wr(g_mover, 0x6a0, r.chance(80) ? near : r.v(50.0f));
  wr(g_mover, 0x6ac, r.chance(80) ? near : r.v(50.0f));
  wr(g_mover, 0x6e4, r.f(1.0f));
  wr(g_mover, 0x6f4, r.chance(80) ? r.uni(0.0f, 60.0f) : r.f(10.0f));
  const float lo = r.chance(90) ? r.uni(0.0f, 10.0f) : r.f(10.0f);
  wr(g_mover, 0x6f8, lo);
  wr(g_mover, 0x6fc, r.chance(10) ? lo : r.chance(90) ? lo + r.uni(0.0f, 10.0f) : r.f(10.0f));
  for (int k = 0x700; k <= 0x708; k += 4) wr(g_mover, k, r.chance(90) ? r.uni(0.0f, 60.0f) : r.f(10.0f));
  wr(g_mover, 0x70c, r.chance(90) ? r.uni(0.0f, 0.6f) : r.f(1.0f));
  wr(g_mover, 0x710, r.chance(90) ? r.uni(0.0f, 0.6f) : r.f(1.0f));
  g_mover[0x714] = uint8_t(r.next() % 2);
  g_mover[0x715] = uint8_t(r.next() % 2);
  g_mover[0x745] = flagByte(r);
  wr(g_mover, 0x634, 0u);
  wr(g_mover, 0x774, 0u);
  // placement edges: target level with the ground point beside it, position within 1e-4 under the ground plane
  if (r.chance(10)) {
    wr(g_mover, 0x60c, Vec3{0, 1, 0});
    wr(g_mover, 0x2ac, Vec3{gp.x + r.f(1.0f), gp.y, gp.z + r.f(1.0f)});
  }
  if (r.chance(10)) {
    const float d = r.uni(0.0f, 2e-4f);
    wr(g_mover, 0x110, Vec3{gp.x - up.x * d, gp.y - up.y * d, gp.z - up.z * d});
  }
  // orient inputs: surface normal equal to, within the snap angle of, opposite or near opposite the reference up, or zero
  wr(g_mover, 0x5e8, r.chance(90) ? r.uni(-10.0f, 0.0f) : r.f(10.0f));
  wr(g_mover, 0x5ec, r.chance(90) ? r.uni(-30.0f, 0.0f) : r.f(10.0f));
  wr(g_mover, 0x5f0, r.chance(90) ? r.uni(0.0f, 10.0f) : r.f(10.0f));
  wr(g_mover, 0x618, r.chance(90) ? r.uni(-5.0f, 5.0f) : r.f(10.0f));
  wr(g_mover, 0x624, r.chance(95) ? int32_t(r.next() % 5) : int32_t(r.next()));
  wr(g_mover, 0x628, r.chance(95) ? int32_t(r.next() % 5) : int32_t(r.next()));
  if (r.chance(85)) wr(g_mover, 0x77c, rd<uint32_t>(g_mover, 0x77c) & ~0x1000u);
  const Vec3 ru = rd<Vec3>(g_mover, 0x60c);
  switch (r.next() % 8) {
    case 0: wr(g_mover, 0x600, ru); break;
    case 1: wr(g_mover, 0x600, Vec3{ru.x + r.uni(-1e-3f, 1e-3f), ru.y + r.uni(-1e-3f, 1e-3f), ru.z + r.uni(-1e-3f, 1e-3f)}); break;
    case 2: wr(g_mover, 0x600, Vec3{-ru.x, -ru.y, -ru.z}); break;
    case 3: wr(g_mover, 0x600, Vec3{-ru.x + r.uni(-0.1f, 0.1f), -ru.y + r.uni(-0.1f, 0.1f), -ru.z + r.uni(-0.1f, 0.1f)}); break;
    case 4: if (r.chance(30)) wr(g_mover, 0x600, Vec3{0, r.chance(50) ? 0.0f : -0.0f, 0}); break;
    default: break;
  }
  // publish inputs
  for (size_t rec : {0x250u, 0x27cu})
    wr(g_mover, rec + 0x08, r.chance(70) ? Vec3{tgt.x + r.f(3.0f), tgt.y + r.f(3.0f), tgt.z + r.f(3.0f)} : r.v(50.0f));
  g_mover[0x278] = flagByte(r);
  g_mover[0x2a8] = flagByte(r);
  if (r.chance(50)) wr(g_mover, 0x140, Vec3{r.f(0.01f), r.f(0.01f), r.f(0.01f)});
  if (r.chance(15)) {  // rollback preconditions: was standing, flags 0x40000 without 0x7, no 0xc0
    g_mover[0x716] = 0;
    wr(g_mover, 0x154, (rd<uint32_t>(g_mover, 0x154) & ~0x40007u) | 0x40000u);
    wr(g_mover, 0x77c, rd<uint32_t>(g_mover, 0x77c) & ~0xc0u);
  }
}

void make_hit(Rng& r, Hit& h, const Vec3& base, const Vec3& up) {
  std::memset(&h, 0, sizeof h);
  h.flags = r.chance(30) ? 0 : uint32_t(r.next()) | 1;
  const float down = r.uni(-0.5f, 2.0f);
  h.pos = r.chance(85) ? Vec3{base.x - up.x * down + r.uni(-0.6f, 0.6f), base.y - up.y * down + r.uni(-0.6f, 0.6f),
                              base.z - up.z * down + r.uni(-0.6f, 0.6f)}
                       : r.v(50.0f);
  switch (r.next() % 5) {
    case 0: h.normal = up; break;
    case 1: h.normal = {up.x + r.uni(-0.4f, 0.4f), up.y + r.uni(-0.4f, 0.4f), up.z + r.uni(-0.4f, 0.4f)}; break;
    case 2: h.normal = r.v(2.0f); break;
    default: h.normal = r.dir(); break;
  }
  h.material = r.chance(10) ? -1 : int32_t(r.next() % 64);
  h.f9c = uint32_t(r.next());
  h.value = r.chance(50) ? uint32_t(r.next()) & 0xffffff : uint32_t(r.next());
  for (auto& b : h.ent) b = uint8_t(r.next());
  h.hasEnt = r.chance(70);
}

void make_ans(Rng& r, Ans& a) {
  const Vec3 base = rd<Vec3>(g_P, 0x50), up = rd<Vec3>(g_mover, 0x104);
  a.mover = !r.chance(4);
  a.flag = r.chance(30);
  a.paused = r.chance(8);
  for (auto& row : a.xform.r) row = {r.f(1.0f), r.f(1.0f), r.f(1.0f), r.f(1.0f)};
  const Vec3 t = r.chance(60) ? Vec3{base.x + r.f(2.0f), base.y + r.f(2.0f), base.z + r.f(2.0f)} : r.v(50.0f);
  a.xform.r[3] = {t.x, t.y, t.z, 1.0f};
  if (r.chance(5)) a.xform.r[2] = {up.x, up.y, up.z, 0.0f};
  a.nextResult = r.next();
  a.nextHandle = uint32_t(r.next());
  a.ready.clear();
  a.result.clear();
  int next = 0;
  for (int k = 0; k < 2; k++) {
    const uint32_t* slots[10] = {(uint32_t*)(g_P + 0x70 + 4 * k), (uint32_t*)(g_P + 0x78 + 4 * k)};
    for (int i = 0; i < 8; i++) slots[2 + i] = (uint32_t*)(g_P + 0x80 + 0x20 * k + 4 * i);
    for (const uint32_t* s : slots) {
      if (r.chance(50)) a.ready[*s] = true;
      if (next < 10 && r.chance(70) && !a.result.count(*s)) a.result[*s] = next++;
    }
  }
  for (FakeResult& f : g_res) {
    std::memset(&f, 0, sizeof f);
    f.count = r.chance(15) ? 0 : 1 + int(r.next() % 4);
    for (int i = 0; i < f.count; i++) make_hit(r, f.hits[i], base, up);
    f.part = r.next();
  }
  a.comp = r.chance(70);
  a.body = r.chance(80);
  a.row1 = r.chance(80) ? Vec3{r.uni(-2, 2), r.uni(-2, 2), r.uni(-2, 2)} : r.v(2.0f);
  a.scale = r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(2.0f);
  a.pathEnt = r.chance(50);
  a.pathType = r.chance(80) ? uint8_t(r.next() % 6) : uint8_t(r.next());
  a.pathValue = uint32_t(r.next());
  a.platform = r.chance(50);
  a.platFind = r.chance(60);
  a.kind = uint8_t(r.next() % 5);
  a.findId = int16_t(r.next());
  a.findValue = r.chance(20) ? 0 : uint32_t(r.next());
  a.groundProc = r.chance(80);
  a.mask = r.chance(20) ? 0 : uint16_t(r.next());
  a.dt = r.chance(85) ? r.uni(0.008f, 0.05f) : r.f(0.1f);
  const Vec3 mp = rd<Vec3>(g_mover, 0x110), snap = rd<Vec3>(g_mover, 0x140);
  switch (r.next() % 3) {
    case 0: a.actorPos = {mp.x + snap.x + r.f(0.003f), mp.y + snap.y + r.f(0.003f), mp.z + snap.z + r.f(0.003f)}; break;
    case 1: a.actorPos = {mp.x + r.f(1.0f), mp.y + r.f(1.0f), mp.z + r.f(1.0f)}; break;
    default: a.actorPos = r.v(50.0f); break;
  }
  a.velComp = r.chance(70);
  a.vel = r.v(20.0f);
  a.frameId = uint32_t(r.next());
  a.rider = r.chance(50);
  a.riderSurf = r.chance(70);
  a.surfByte = r.chance(50) ? 0 : uint8_t(r.next());
  a.attachEnt = r.chance(50);
  a.update = r.chance(60);
  if (r.chance(20)) {
    a.riderQ = {r.f(1.0f), r.f(1.0f), r.f(1.0f), r.f(1.0f)};
  } else {
    const Vec3 ax = r.unit();
    const float h = r.uni(-0.3f, 0.3f);
    a.riderQ = {ax.x * std::sin(h), ax.y * std::sin(h), ax.z * std::sin(h), std::cos(h)};
  }
}

void apply(const Ans& a) {
  *(uint8_t*)RVA(0xc10e6f0) = a.paused;
  wr((uint8_t*)RVA(0xc10e6f4), 0, a.frameId);
  wr(g_actor, 0, a.body ? (void*)g_body : nullptr);
  wr(g_body, 0x10, a.row1);
  wr(g_body, 0x74, a.scale);
  g_pathent[3] = a.pathType;
  wr(g_pathent, 0x34, a.pathValue);
  wr(g_find, 0, a.findId);
  wr(g_find, 0x30, a.findValue);
  g_surf[0x21b] = a.surfByte;
}

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:\n", who);
  for (const Call& c : l.calls) {
    std::fprintf(stderr, "    %s", kNames[c.kind]);
    for (uint32_t w : c.w) std::fprintf(stderr, " %08x", w);
    std::fprintf(stderr, "\n");
  }
}

void dump_diff(const char* what, const uint8_t* o, const uint8_t* p, size_t n) {
  for (size_t k = 0; k < n; k += 4)
    if (std::memcmp(o + k, p + k, 4))
      std::fprintf(stderr, "  %s +0x%03zx orig %08x port %08x\n", what, k, rd<uint32_t>(o, k), rd<uint32_t>(p, k));
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 200000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  for (uint32_t& t : g_table) t = 0;
  Rng r(seed);
  for (uint32_t& t : g_table) t = uint32_t(r.next());
  long modes[3] = {}, publishes = 0, snapped = 0, states = 0, rollbacks = 0, eased = 0, bad = 0, issues = 0, aims = 0, ends = 0, places = 0, submits = 0, fell = 0, shaped = 0, lifted = 0, orients = 0, turned = 0, rotations = 0, facings = 0, springs = 0, ridden = 0, poses = 0, posesRidden = 0, holds = 0, faces = 0, collects = 0, found = 0, snaps = 0, normals = 0, paths = 0, rides = 0, carried = 0, clears = 0;
  mover::GroundProc ps;
  mover::MoverStandard pm;
  FakeResult pres[10];
  uint32_t pcomp;
  for (long i = 0; i < n && bad < 10; ++i) {
    make_state(r);
    std::memcpy(&ps, g_P, sizeof ps);
    std::memcpy(&pm, g_mover, sizeof pm);
    const int steps = 1 + int(r.next() % 4);
    for (int k = 0; k < steps; k++) {
      make_ans(r, g_a);
      apply(g_a);
      std::memcpy(pres, g_res, sizeof pres);
      pcomp = rd<uint32_t>(g_comp, 0x24c);
      const Vec3 target0 = pm.target;
      PortWorld pw(g_a, &pm, pres, &pcomp, ps.req);
      g_olog.calls.clear();
      const int pick = int(r.next() % 100);
      const bool collect = pick < 35, ride = pick >= 35 && pick < 40, facing = pick >= 40 && pick < 46, pose = pick >= 46 && pick < 50, hold = pick >= 50 && pick < 54, clear = pick == 54, aim = pick >= 55 && pick < 58, end = pick == 58, place = pick >= 59 && pick < 62, mode = pick >= 62 && pick < 67,
                 submit = pick >= 67 && pick < 72, orient = pick >= 72 && pick < 78, state = pick >= 78 && pick < 90, publish = pick >= 90;
      const bool as = r.chance(60);
      int omode = 0, pmode = 0;
      if (collect) {
        ((MSABI void (*)(void*))RVA(0x352a330))(g_P);
        mover::GroundCollect(ps, pw);
        ++collects;
      } else if (publish) {
        const uint32_t f0 = pm.flags;
        ((MSABI void (*)(void*))RVA(0x3513d10))(g_mover);
        mover::Publish(pm, pw);
        ++publishes;
        snapped += (f0 & 0x20000000) && !std::memcmp(&pm.actorDelta, &pm.snapDelta, 12);
      } else if (state) {
        ((MSABI void (*)(void*))RVA(0x350ff60))(g_mover);
        mover::GroundState(pm, pw);
        ++states;
        rollbacks += !std::memcmp((const uint8_t*)&pm + 0x158, pm.saved, 0x38);
        eased += pm.ground.sweepValid && pm.mode != 2;
      } else if (end) {
        ((MSABI void (*)(void*))RVA(0x350f490))(g_mover);
        mover::EndMove(pm);
        ++ends;
      } else if (place) {
        wr(g_actor, 0, (void*)g_body);
        ((MSABI void (*)(void*))RVA(0x3515440))(g_mover);
        pw.log.add(kPlace, W(mover::Placement(pm)));
        ++places;
      } else if (submit) {
        // a move queued, 0x3511840 off (+0x73c 0 or +0x77c 0xc000)
        uint8_t* M = g_mover;
        M[0x150] = r.chance(80) ? 1 : uint8_t(r.next() | 1);
        uint32_t f2 = rd<uint32_t>(M, 0x77c) & ~0x80300134u;
        if (r.chance(75)) f2 |= r.chance(50) ? 0x10u : 0x20u;
        for (uint32_t bit : {0x80000000u, 0x4u, 0x100000u, 0x100u, 0x200000u})
          if (r.chance(bit == 0x100000u ? 70 : bit == 0x80000000u ? 5 : 20)) f2 |= bit;
        wr(M, 0x61c, r.chance(80) ? -10.0f : r.f(20.0f));
        wr(M, 0x620, r.chance(80) ? -60.0f : r.f(60.0f));
        wr(M, 0x718, r.chance(20) ? 0.0f : r.f(40.0f));
        wr(M, 0x6dc, r.chance(20) ? 0.0f : r.f(2.0f));
        M[0x716] = uint8_t(r.next() % 3);
        if (r.chance(70)) f2 &= ~0xc0u;
        if (r.chance(30)) {
          f2 |= 0xc000;
          wr(M, 0x73c, r.f(2.0f));
        } else {
          wr(M, 0x73c, 0.0f);
        }
        wr(M, 0x77c, f2);
        M[0x45c] = r.chance(70) ? 0 : uint8_t(r.next() % 3);
        uint32_t fl = rd<uint32_t>(M, 0x154);
        fl = r.chance(50) ? fl | 0x20000000u : fl & ~0x20000000u;
        fl = (fl & ~3u) | (r.chance(70) ? 0u : uint32_t(r.next() % 4));
        wr(M, 0x154, fl);
        const Vec3 p = rd<Vec3>(M, 0x110), u = rd<Vec3>(M, 0x104);
        switch (r.next() % 4) {
          case 0: { const float d = r.f(0.3f); wr(M, 0x11c, Vec3{p.x + u.x * d, p.y + u.y * d, p.z + u.z * d}); break; }
          case 1: wr(M, 0x11c, p); break;
          default: wr(M, 0x11c, Vec3{p.x + r.f(0.3f), p.y + r.f(0.3f), p.z + r.f(0.3f)}); break;
        }
        const Vec3 q = rd<Vec3>(M, 0x11c);
        if (r.chance(60)) wr(M, 0x140, Vec3{q.x - p.x + r.uni(-3e-3f, 3e-3f), q.y - p.y + r.uni(-3e-3f, 3e-3f), q.z - p.z + r.uni(-3e-3f, 3e-3f)});
        for (size_t o : {0x6c4u, 0x6d0u, 0x370u})
          wr(M, o, r.chance(70) ? Vec3{u.x + r.uni(-0.3f, 0.3f), u.y + r.uni(-0.3f, 0.3f), u.z + r.uni(-0.3f, 0.3f)} : r.dir());
        std::memcpy(&pm, M, sizeof pm);
        ((MSABI void (*)(void*))RVA(0x350fb60))(g_mover);
        mover::Submit(pm, pw);
        ++submits;
        fell += !(f2 & 0x30);
        shaped += pm.slopeScale != 1.0f;
        lifted += pm.settleCap != 0.0f;
      } else if (orient) {
        const Vec3 ru = pm.refUp, sn = pm.surfaceNormal;
        if (r.chance(20)) g_a.xform.r[2] = {ru.x + r.uni(-0.2f, 0.2f), ru.y + r.uni(-0.2f, 0.2f), ru.z + r.uni(-0.2f, 0.2f), 0.0f};
        if (r.chance(20)) {
          const Vec3 g = pm.actorMode == 3 ? Vec3{0, 1, 0} : pm.actorMode == 2 ? ru : sn;
          const float e = r.chance(50) ? 0.0f : r.uni(-2e-4f, 2e-4f);
          g_a.xform.r[1] = {g.x + e, g.y, g.z - e, 0.0f};
        }
        ((MSABI void (*)(void*))RVA(0x350f4c0))(g_mover);
        mover::Orient(pm, pw);
        ++orients;
        turned += pm.turn.w != 1.0f;
        for (const Call& c : pw.log.calls) rotations += c.kind == kSetRot;
      } else if (ride) {
        uint8_t* M = g_mover;
        M[0x744] = r.chance(70) ? 1 : uint8_t(r.chance(50) ? 0 : r.next());
        uint32_t f2 = rd<uint32_t>(M, 0x77c) & ~0x600u;
        if (r.chance(20)) f2 |= 0x200;
        if (r.chance(20)) f2 |= 0x400;
        wr(M, 0x77c, f2);
        for (size_t o : {0x48u, 0x64u}) wr(g_rider, o, r.chance(10) ? Vec3{-0.0f, 0.0f, -0.0f} : Vec3{r.f(1.0f), r.f(1.0f), r.f(1.0f)});
        std::memcpy(&pm, M, sizeof pm);
        ((MSABI void (*)(void*))RVA(0x3510e30))(g_mover);
        mover::RiderMotion(pm, pw);
        ++rides;
        carried += M[0x744] && !(f2 & 0x600) && g_a.rider;
      } else if (facing || hold) {
        uint8_t* M = g_mover;
        M[0x744] = r.chance(50) ? 0 : 1;
        uint32_t f2 = rd<uint32_t>(M, 0x77c) & ~0xa03u;
        if (r.chance(20)) f2 |= 1;
        if (r.chance(5)) f2 |= 2;
        if (r.chance(10)) f2 |= 0x800;
        if (r.chance(20)) f2 |= 0x200;
        if (hold && r.chance(5)) f2 |= 0x80000000u;
        wr(M, 0x624, r.chance(80) ? uint32_t(r.next() % 3) : uint32_t(r.next()));
        for (size_t o : {0x54u, 0x70u}) {  // the rider's FollowRotation and orient (0x3534300's QuatMul)
          const Vec3 ax = r.unit();
          const float h = r.chance(10) ? r.f(4.0f) : r.uni(-0.2f, 0.2f);
          wr(g_rider, o, Quat{ax.x * std::sin(h), ax.y * std::sin(h), ax.z * std::sin(h), std::cos(h)});
        }
        wr(M, 0x77c, f2);
        if (r.chance(80)) {  // an orthonormal actor, up the reference up or not
          const Vec3 u = r.chance(60) ? pm.refUp : r.unit(), v = r.unit();
          Vec3 x{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
          const float l = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
          x = {x.x / l, x.y / l, x.z / l};
          const Vec3 z{x.y * u.z - x.z * u.y, x.z * u.x - x.x * u.z, x.x * u.y - x.y * u.x};
          g_a.xform.r[0] = {x.x, x.y, x.z, r.f(1.0f)};
          g_a.xform.r[1] = {u.x, u.y, u.z, r.f(1.0f)};
          g_a.xform.r[2] = {z.x, z.y, z.z, r.f(1.0f)};
        }
        const Vec3 fw{g_a.xform.r[2].x, g_a.xform.r[2].y, g_a.xform.r[2].z};
        switch (r.next() % 6) {
          case 0: wr(M, 0x680, Vec3{fw.x + r.uni(-4e-3f, 4e-3f), fw.y + r.uni(-4e-3f, 4e-3f), fw.z + r.uni(-4e-3f, 4e-3f)}); break;
          case 1: wr(M, 0x680, Vec3{g_a.xform.r[1].x, g_a.xform.r[1].y, g_a.xform.r[1].z}); break;
          case 2: wr(M, 0x680, Vec3{-fw.x + r.uni(-0.1f, 0.1f), -fw.y, -fw.z + r.uni(-0.1f, 0.1f)}); break;
          default: wr(M, 0x680, r.dir()); break;
        }
        wr(M, 0x5c8, Vec3{r.chance(90) ? r.uni(-10.0f, 0.0f) : r.f(10.0f), r.chance(90) ? r.uni(-60.0f, 0.0f) : r.f(10.0f),
                          r.chance(80) ? r.uni(0.0f, 30.0f) : r.chance(50) ? 0.0f : r.f(10.0f)});
        wr(M, 0x18, r.chance(70) ? 1.0f : r.chance(90) ? r.uni(0.1f, 2.0f) : r.f(1.0f));
        wr(M, 0x68c, r.chance(50) ? Vec3{0, 0, 0} : r.chance(20) ? Vec3{r.uni(-1e-4f, 1e-4f), 0, r.uni(-2e-4f, 2e-4f)} : r.dir());
        wr(M, 0x698, r.chance(90) ? r.uni(0.0f, 3.0f) : r.f(1.0f));
        wr(M, 0x69c, r.chance(30) ? 0.0f : r.chance(90) ? r.uni(-10.0f, 10.0f) : r.f(10.0f));
        const bool force = r.chance(50);
        if (hold) {  // hold 0x3514aa0 and the facing move 0x35144f0 (0x3514d60, 0x3511d80 and 0x3509a00 real)
          g_a.body = true;
          wr(g_actor, 0, (void*)g_body);
          wr(g_body, 0x30, Vec3{g_a.xform.r[3].x, g_a.xform.r[3].y, g_a.xform.r[3].z});
          std::memcpy(&pm, M, sizeof pm);
          if (r.chance(50)) {
            ((MSABI void (*)(void*))RVA(0x3514aa0))(g_mover);
            mover::Hold(pm, pw);
            ++holds;
          } else {
            const Vec3 dir = r.chance(80) ? r.dir() : r.v(2.0f);
            ((MSABI void (*)(void*, const Vec3*, uint64_t))RVA(0x35144f0))(g_mover, &dir, force);
            mover::Face(pm, dir, force, pw);
            ++faces;
          }
        } else {
          std::memcpy(&pm, M, sizeof pm);
          ((MSABI void (*)(void*, uint64_t))RVA(0x3511d80))(g_mover, force);
          mover::FacingTurn(pm, force, pw);
          ++facings;
          springs += pm.facingTurned != 0.0f;
          ridden += M[0x744] && !(f2 & 0x202) && g_a.rider;
        }
      } else if (pose) {
        uint8_t* M = g_mover;
        M[0x744] = r.chance(50) ? 0 : 1;
        uint32_t f2 = rd<uint32_t>(M, 0x77c) & ~0x80000200u;
        if (r.chance(20)) f2 |= 0x200;
        if (r.chance(5)) f2 |= 0x80000000u;
        wr(M, 0x77c, f2);
        wr(M, 0x624, r.chance(80) ? uint32_t(r.next() % 3) : uint32_t(r.next()));
        for (size_t o : {0x54u, 0x70u}) {
          const Vec3 ax = r.unit();
          const float h = r.chance(10) ? r.f(4.0f) : r.uni(-0.2f, 0.2f);
          wr(g_rider, o, Quat{ax.x * std::sin(h), ax.y * std::sin(h), ax.z * std::sin(h), std::cos(h)});
        }
        wr(M, 0x680, r.dir());
        g_a.body = true;
        wr(g_actor, 0, (void*)g_body);
        wr(g_body, 0x30, Vec3{g_a.xform.r[3].x, g_a.xform.r[3].y, g_a.xform.r[3].z});
        const Vec3 disp = r.chance(80) ? r.v(0.5f) : r.v(50.0f);
        Mat3 rot;
        if (r.chance(60)) {  // an orthonormal basis, as the crawl and perch states pass
          const Vec3 u = r.unit(), v = r.unit();
          Vec3 x{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
          const float l = std::sqrt(x.x * x.x + x.y * x.y + x.z * x.z);
          x = {x.x / l, x.y / l, x.z / l};
          rot = {{x, u, {x.y * u.z - x.z * u.y, x.z * u.x - x.x * u.z, x.x * u.y - x.y * u.x}}};
        } else {
          rot = {{r.v(2.0f), r.v(2.0f), r.v(2.0f)}};
        }
        std::memcpy(&pm, M, sizeof pm);
        ((MSABI void (*)(void*, const Vec3*, const Mat3*))RVA(0x3514690))(g_mover, &disp, &rot);
        mover::MovePose(pm, disp, rot, pw);
        ++poses;
        posesRidden += M[0x744] && !(f2 & 0x80000200u) && g_a.rider;
      } else if (clear) {
        ((MSABI void (*)(void*))RVA(0x3509060))(g_mover);
        mover::ClearRecords(pm);
        ++clears;
      } else if (aim) {
        ((MSABI void (*)(void*))RVA(0x35296e0))(g_P);
        mover::GroundAim(ps, pw);
        ++aims;
      } else if (mode) {
        omode = ((MSABI int (*)(void*))RVA(0x350ec00))(g_mover);
        pmode = mover::MovementMode(pm, pw);
        modes[omode >= 0 && omode < 3 ? omode : 2] += omode == pmode;
      } else {
        ((MSABI void (*)(void*, uint64_t))RVA(0x3529830))(g_P, as);
        mover::GroundIssue(ps, as, pw);
        ++issues;
      }
      found += collect && pm.ground.found;
      snaps += std::memcmp(&target0, &pm.target, 12) != 0;
      for (const Call& c : pw.log.calls) {
        normals += c.kind == kSetNormal;
        paths += c.kind == kPlatformFind;
      }
      if (omode == pmode && g_olog.calls == pw.log.calls && !std::memcmp(g_P, &ps, sizeof ps) &&
          !std::memcmp(g_mover, &pm, sizeof pm) && !std::memcmp(g_res, pres, sizeof pres) &&
          rd<uint32_t>(g_comp, 0x24c) == pcomp)
        continue;
      ++bad;
      std::fprintf(stderr, "case %ld step %d (%s, async %d): calls %zu/%zu, comp %08x/%08x, mode %d/%d\n", i, k,
                   collect ? "collect" : ride ? "rider motion" : clear ? "clear records" : aim ? "aim" : end ? "end move" : place ? "place" : submit ? "submit" : orient ? "orient" : facing ? "facing turn" : hold ? "hold / facing move" : pose ? "pose move" : publish ? "publish" : state ? "state" : mode ? "mode" : "issue", as, g_olog.calls.size(), pw.log.calls.size(),
                   rd<uint32_t>(g_comp, 0x24c), pcomp, omode, pmode);
      dump_diff("proc", g_P, (const uint8_t*)&ps, sizeof ps);
      dump_diff("mover", g_mover, (const uint8_t*)&pm, sizeof pm);
      dump_diff("results", (const uint8_t*)g_res, (const uint8_t*)pres, sizeof pres);
      if (!(g_olog.calls == pw.log.calls)) dump_log("orig", g_olog), dump_log("port", pw.log);
      std::memcpy(&ps, g_P, sizeof ps);
      std::memcpy(&pm, g_mover, sizeof pm);
    }
  }
  std::printf("mover_oracle: %ld cases, %ld issues, %ld aims, %ld collects (%ld found ground, %ld sweep normals replaced, "
              "%ld move target snaps, %ld platform finds), modes %ld standing %ld unstandable %ld airborne, "
              "%ld ground states (%ld rollbacks, %ld eased), %ld move ends, %ld placements, %ld submits (%ld with the mover's fall, %ld moves bent onto "
              "the ground, %ld lifted), %ld rider motions (%ld carried), %ld orients (%ld turned, %ld actor rotations), %ld facing turns (%ld sprung, %ld ridden), %ld pose moves (%ld ridden), %ld holds, %ld facing moves, "
              "%ld publishes (%ld snapped), %ld record clears, %ld mismatches\n",
              n, issues, aims, collects, found, normals, snaps, paths, modes[0], modes[1], modes[2], states, rollbacks, eased,
              ends, places, submits, fell, shaped, lifted, rides, carried, orients, turned, rotations, facings, springs, ridden, poses, posesRidden, holds, faces, publishes, snapped, clears, bad);
  return bad ? 1 : 0;
}
