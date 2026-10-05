// Oracle test of port/abilities/swing_kick.cpp: runs the original HeroStateMeleeTweakSync begin vf27 0x1257030
// (with the windup setup 0x1258e10), phase 0 motion 0x125b7c0 (with its approach point 0x125a920), phase 1 motion
// 0x125b330, phase 2-4 motion 0x125bb60, target update 0x1259840, warp setup 0x1258660, frame alignment 0x1259d80
// kick frame 0x1257bf0 and the per-frame step vf30 0x1257310 (with the warp ends 0x12593b0 and 0x1259180) from
// Spider-Man2.exe, and the exit vf13 0x1256430, (mapped at 0x140000000) with the integrator 0x125aa10, the
// collision avoidance 0x125a3a0, the warp position 0x32d2100 with its translation 0x32d22b0, SetFrame 0x32d1dc0,
// MoveTowardsVec, BasisFromDirection(Pos) real, and every engine call (anim time, rate, tag and root samples, phase
// clock, root motion and locators, hero position, the warp sample 0x32d16f0, sweep results and issues, the
// trajectory probe, the mover target and velocity, the target object query, the anim turn 0x28c8f30, component
// lookups, vertical offset, ceiling cushion, target space, warp init, move bands, damage delivery, phase set, melee
// base start, hunter aim, melee component end and velocity, state exit, vertical release, anim clip requests, the exit's releases) patched to a recorder that answers from the case; the port answers from the same case.
// Compared: displacement, direction, flag, the whole 0x5c8-byte state, the ordered call logs with arguments, the rate
// window byte, the root frame, the root component's state words, the mover's flags and vertical speed limit and the
// targeting byte +0x1503e.
// Needs the game files.
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "tse/simd.h"
#include "../math/pe.h"
#include "msm2/abilities_swing_kick.h"

using namespace msm2;
using namespace msm2::swingkick;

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

void patch_site(uint64_t site, void* target, uint8_t op) {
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
  if (s[0] != op) {
    std::fprintf(stderr, "no %02x at %llx\n", op, (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
}
void patch_call(uint64_t site, void* target) { patch_site(site, target, 0xe8); }
void patch_jmp(uint64_t site, void* target) { patch_site(site, target, 0xe9); }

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
  simd::setcsr(simd::getcsr() | 0x8040);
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
  // The seed goes through the finalizer: seeds that differ by a multiple of the increment would share one stream.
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
  Vec3 dir() { return chance(5) ? v(1.0f) : unit(); }
};

struct Case {
  int fn;  // 0 Phase1, 1 UpdateTarget, 2 Phase0, 3 Phase2, 4 WarpSetup, 5 AlignFrame, 6 Begin, 7 Step, 8 Exit
  uint32_t animTag;
  float damp;
  alignas(16) uint8_t state[sizeof(TweakSync)];
  Mat4 locator;
  Vec3 kickLoc, spaceDir[3];
  bool kickLocValid, tsc, tsEntry, spaceOk[3];
  launch::MotionWarp warpInit;
  RateBand bands[4];
  uint32_t bandCount;
  bool flag11, rateLocked, flip;
  Vec3 moverVel;
  Vec3 rootDelta[3], poseT, probePos, moverPos, heroFwd, turnDir, objPos, cushionOut;
  bool probeHit, moverHas, hasTarget, turnRet, rateWindow, cushion, vertHas;
  uint8_t win158;
  float animRate[2], vertDy;
  float dt, elapsed, animTime[2];
  Vec3 hp, rootDisp, rootDir;
  bool sampleOk;
  launch::WarpSample sample;
  MoverMotion mover;
  bool hit[4];
  Vec3 hitPos[4];
  uint32_t newHandle[4];
  Vec3 meleeVel;
  uint32_t rootBa4, rootBa8, rootBbc, moverFlags;
  uint8_t rootC8c;
  float moverVy;
  uint8_t targFlag;
};
Case g_case;

enum {
  kElapsed, kRate, kRoot, kAnimTime, kSample, kSweepHit, kIssue, kAnimRoot, kLocator, kTraj, kTurn, kCushion,
  kInitWarp, kDamage, kSetPhase, kKickLoc, kSpace, kBaseBegin, kHuntTarget, kHuntPoint, kMeleeEnd, kMeleeFlag,
  kStateExit, kMeleeVel, kVRelease, kAnimReq, kBaseExit, kAnimReset, kCushRel, kChannel, kAttackEnd, kHuntReset,
  kNotify, kVReset, kRootRel
};
const char* kNames[] = {"Elapsed", "Rate",       "Root",   "AnimTime", "Sample",   "SweepHit", "Issue",   "AnimRoot",
                        "Locator", "Trajectory", "Turn",   "Cushion",  "InitWarp", "Damage",   "SetPhase",
                        "KickLoc", "Space",   "BaseBegin", "HuntTarget", "HuntPoint", "MeleeEnd", "MeleeFlag",
                        "StateExit", "MeleeVel", "VRelease", "AnimReq", "BaseExit", "AnimReset", "CushRel",
                        "Channel", "AttackEnd", "HuntReset", "Notify", "VReset", "RootRel"};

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
uint32_t fb(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Log {
  std::vector<Call> calls;
  int animTimes = 0, issues = 0, animRates = 0, animRoots = 0, spaces = 0;
  void add(int kind, std::vector<uint32_t> w = {}) { calls.push_back({kind, std::move(w)}); }
};
Log g_olog;

int hit_index(uint32_t h) {
  const TweakSync& s = *(const TweakSync*)g_case.state;
  for (int i = 0; i < 4; ++i)
    if (s.sweeps[i] == h) return i;
  std::abort();
}

// ---- original-side fakes ------------------------------------------------------------------------------------

alignas(16) uint8_t g_this[sizeof(TweakSync)];
alignas(16) uint8_t g_cache[0x400];
alignas(16) uint8_t g_mover[0x800];
alignas(16) uint8_t g_rateWin[0x200], g_cushion[0x10], g_object[0x10], g_vert[0x10];
alignas(16) uint8_t g_entity[0x80];
alignas(16) void* g_actor[0x20];  // [0] entity, +0x88 component count
uint8_t g_anim[0x10];
alignas(16) uint8_t g_rootComp[0x1000];
alignas(16) uint8_t g_melee[0x10], g_graph[0x10], g_chan[0x10], g_notify[0x10];
alignas(16) uint8_t g_targeting[0x15040];
void* g_notifyVt[16];
void* g_meleeVt[32];
void* g_thisVt[48];
alignas(16) uint8_t g_hunter[0x10], g_tsc[0x10], g_tsEntry[0x10], g_animEnt[0x10], g_move[0x100], g_moveA[0x300], g_asset[0x100], g_dmg[0x10];
void* g_moverVt[32];
void* g_assetVt[16];
uint32_t g_id = 0x1234;
uint32_t g_issued;

MSABI void* o_rootcomp(void*) { return g_rootComp; }
MSABI void* o_handle(void*) { return nullptr; }
MSABI float o_elapsed(void* p) {
  if (p != g_this + 0x560) std::abort();
  g_olog.add(kElapsed);
  return g_case.elapsed;
}
MSABI void o_setrate(void* a, float rate, uint64_t) {
  if (a != g_anim) std::abort();
  g_olog.add(kRate, W(fb(rate)));
}
MSABI uint32_t* o_id(void* t, void*) {
  if (t != g_this) std::abort();
  return &g_id;
}
MSABI void o_root(void* comp, uint32_t id, Vec3* disp, Vec3* dir, uint64_t) {
  if (comp != g_rootComp || id != g_id) std::abort();
  g_olog.add(kRoot);
  *disp = g_case.rootDisp;
  *dir = g_case.rootDir;
}
MSABI const Vec3* o_heropos(void* t) {
  if (t != g_this) std::abort();
  return &g_case.hp;
}
MSABI float o_animtime(void* a, uint64_t) {
  if (a != g_anim) std::abort();
  g_olog.add(kAnimTime);
  return g_case.animTime[g_olog.animTimes++ & 1];
}
MSABI bool o_sample(const launch::MotionWarp* w, launch::WarpSample* s, float t) {
  if ((const uint8_t*)w != g_this + 0x45c) std::abort();
  g_olog.add(kSample, W(fb(t), *w));
  if (g_case.sampleOk) *s = g_case.sample;
  return g_case.sampleOk;
}
MSABI void* o_getresult(const uint32_t* h) {
  g_olog.add(kSweepHit, W(*h));
  int i = hit_index(*h);
  return g_case.hit[i] ? (void*)&g_case.hitPos[i] : nullptr;
}
MSABI const Vec3* o_hitpos(const Vec3* r, uint64_t) { return r; }
MSABI void o_builder(void*, uint64_t) {}
MSABI uint32_t* o_issue(void*, void*, void*, const Vec3* from, const Vec3* to, float radius, uint64_t type,
                        const char*) {
  g_olog.add(kIssue, W(*from, *to, fb(radius), uint32_t(type & 0xff)));
  g_issued = g_case.newHandle[g_olog.issues++];
  return &g_issued;
}

MSABI void o_animroot(void* a, uint8_t* out, float t0, float t1) {
  if (a != g_anim) std::abort();
  g_olog.add(kAnimRoot, W(fb(t0), fb(t1)));
  std::memset(out, 0, 0x80);
  std::memcpy(out + 0x14, &g_case.rootDelta[g_olog.animRoots++ % 3], 12);
}
MSABI void o_rootpose(void* a, uint8_t* out) {
  if (a != g_anim) std::abort();
  std::memset(out, 0, 0x78);
  std::memcpy(out + 0x14, &g_case.poseT, 12);
}
MSABI Mat4* o_locator(void* comp, Mat4* out, uint32_t id) {
  if (comp != g_rootComp || id != g_id) std::abort();
  g_olog.add(kLocator);
  *out = g_case.locator;
  return out;
}
MSABI void* o_hastarget(void* p) {
  if (p != g_this + 0x13c) std::abort();
  return g_case.hasTarget ? (void*)g_object : nullptr;
}
MSABI const Vec3* o_objpos(void* t) {
  if (t != g_object) std::abort();
  return &g_case.objPos;
}
MSABI void* o_findcomp(void* list, const void* info) {
  if (list != (uint8_t*)g_actor + 0x80 && list != (uint8_t*)g_actor + 0x58) std::abort();
  if (info == (const void*)RVA(0xad68900)) return g_case.rateWindow ? g_rateWin : nullptr;
  if (info == (const void*)RVA(0xae90720)) return g_case.cushion ? g_cushion : nullptr;
  if (info == (const void*)RVA(0xae97840)) return g_case.tsc ? g_tsc : nullptr;
  if (info == (const void*)RVA(0xb1f40b0)) return g_hunter;
  std::abort();
}
MSABI float o_animrate(void* a, uint64_t) {
  if (a != g_anim) std::abort();
  return g_case.animRate[g_olog.animRates++ & 1];
}
MSABI bool o_vertical(void* c, float* dy) {
  if (c != g_vert) std::abort();
  *dy = 0.0f;
  if (g_case.vertHas) *dy = g_case.vertDy;
  return g_case.vertHas;
}
MSABI void o_basebegin(void* t) {
  if (t != g_this) std::abort();
  g_olog.add(kBaseBegin);
}
MSABI uint32_t o_animtag(void* p, uint32_t name) {
  if (p != g_anim + 0x158 || name != 0x7e41973b) std::abort();
  return g_case.animTag;
}
MSABI void o_hunttarget(void* h, uint32_t handle, float a, float b) {
  if (h != g_hunter) std::abort();
  g_olog.add(kHuntTarget, W(handle, fb(a), fb(b)));
}
MSABI void o_huntpoint(void* h, const Vec3* p, float a, float b) {
  if (h != g_hunter) std::abort();
  g_olog.add(kHuntPoint, W(*p, fb(a), fb(b)));
}
MSABI bool o_kickvalid(void* comp, uint32_t id) {
  if (comp != g_rootComp || id != g_id) std::abort();
  g_olog.add(kKickLoc);
  return g_case.kickLocValid;
}
MSABI Mat4* o_kickloc(void* comp, Mat4* out, uint32_t id, uint64_t a4) {
  if (comp != g_rootComp || id != g_id || a4) std::abort();
  std::memset(out, 0, sizeof *out);
  std::memcpy(&out->r[3], &g_case.kickLoc, 12);
  return out;
}
MSABI void* o_tsentry(void* c, uint32_t h, int32_t slot) {
  if (c != g_tsc || slot != -1 || h != ((const TweakSync*)g_this)->object) std::abort();
  return g_case.tsEntry ? (void*)g_tsEntry : nullptr;
}
MSABI bool o_tsquery(void* c, Vec3* out, void* entry, float reach, float minDot) {
  if (c != g_tsc || entry != g_tsEntry) std::abort();
  g_olog.add(kSpace, W(fb(reach), fb(minDot)));
  const int i = g_olog.spaces++;
  *out = g_case.spaceDir[i];
  return g_case.spaceOk[i];
}
MSABI void* o_handleget(void* p, uint32_t* out, uint64_t) {
  if (p != g_anim + 0x70) std::abort();
  *out = 0x77;
  return out;
}
MSABI void* o_entlookup(void*, uint32_t id) {
  if (id != 0x77) std::abort();
  return g_animEnt;
}
MSABI void o_initwarp(launch::MotionWarp* w, void* actor, void* ent, uint64_t a4, uint64_t a5) {
  if ((uint8_t*)w != g_this + 0x45c || actor != g_actor || ent != g_animEnt || a4 || a5) std::abort();
  g_olog.add(kInitWarp);
  *w = g_case.warpInit;
}
MSABI void* o_move(const uint32_t* h) {
  if ((const uint8_t*)h != g_this + 0x140) std::abort();
  return g_move;
}
MSABI bool o_isa(void* a, uint32_t hash) {
  if (a != g_asset || hash != 0x9643ec51) std::abort();
  return true;
}
MSABI const RateBand* o_bands(void* p) {
  if (p != g_asset + 0xa8) std::abort();
  return g_case.bands;
}
MSABI Vec3* o_movervel(void* m, Vec3* out, bool flag) {
  if (m != g_mover || !flag) std::abort();
  *out = g_case.moverVel;
  return out;
}
MSABI void o_damage(void* p) {
  if (p != g_dmg) std::abort();
  g_olog.add(kDamage);
}
MSABI void o_setphase(uint8_t* sv, uint8_t v) {
  if (sv != g_this + 0x560) std::abort();
  g_olog.add(kSetPhase, W(uint32_t(v)));
  *sv = v;
}
MSABI Vec3* o_cushion(void* c, Vec3* out, float dt, const Vec3* disp) {
  if (c != g_cushion) std::abort();
  g_olog.add(kCushion, W(fb(dt), *disp));
  *out = g_case.cushionOut;
  return out;
}
MSABI void o_meleeend1(void* m) {
  if (m != g_melee) std::abort();
  g_olog.add(kMeleeEnd);
}
MSABI void o_meleeend2(void* m) {
  if (m != g_melee) std::abort();
}
MSABI void o_meleeflag(void* m) {
  if (m != g_melee) std::abort();
  g_olog.add(kMeleeFlag);
}
MSABI void o_stateexit(void* t) {
  if (t != g_this) std::abort();
  g_olog.add(kStateExit);
}
MSABI Vec3* o_meleevel(void* m, Vec3* out, float t, uint8_t flag) {
  if (m != g_melee || flag != 1) std::abort();
  g_olog.add(kMeleeVel, W(fb(t)));
  *out = g_case.meleeVel;
  return out;
}
MSABI void o_vrelease(void* c, uint32_t handle, uint64_t a3) {
  if (c != g_vert || handle != *(const uint32_t*)(g_this + 0x1c) || a3) std::abort();
  g_olog.add(kVRelease);
}
MSABI void o_animreq(void* g, uint32_t hash) {
  if (g != g_graph) std::abort();
  g_olog.add(kAnimReq, W(hash));
}
MSABI void o_clipset(void* rc, uint32_t a, uint32_t hash, uint64_t a4) {
  if (rc != g_rootComp || a != 0x3b8958d4 || (hash != 0x17ea5606 && hash != 0x28320e0e) || a4) std::abort();
}
MSABI void o_anchorblend(void* rc, uint32_t a, uint32_t b, const uint8_t* pkt) {
  if (rc != g_rootComp || a != 1 || b != 2 || *(const float*)(pkt + 0x30) != 0.2f || *(const float*)(pkt + 0x38) != 0.2f)
    std::abort();
}
MSABI void o_rootclip(void* rc) {
  if (rc != g_rootComp) std::abort();
}
MSABI void o_ddl(void*) {}
MSABI void o_baseexit(void* t) {
  if (t != g_this) std::abort();
  g_olog.add(kBaseExit);
}
MSABI void o_animreset(void* a, uint32_t v) {
  if (a != g_anim || v) std::abort();
  g_olog.add(kAnimReset);
}
MSABI void o_cushrel(void* actor) {
  if (actor != g_actor) std::abort();
  g_olog.add(kCushRel);
}
MSABI void o_channel(void* c, uint32_t a, uint32_t b) {
  if (c != g_chan) std::abort();
  g_olog.add(kChannel, W(a, b));
}
MSABI void o_attackend(void* c) {
  if (c != g_dmg) std::abort();
  g_olog.add(kAttackEnd);
}
MSABI void o_huntreset(void* h) {
  if (h != g_hunter) std::abort();
  g_olog.add(kHuntReset);
}
MSABI void o_notify(void* n, uint32_t id) {
  if (n != g_notify) std::abort();
  g_olog.add(kNotify, W(id));
}
MSABI void o_vreset(void* c) {
  if (c != g_vert) std::abort();
  g_olog.add(kVReset);
}
MSABI bool o_rootrel(uint32_t* h) {
  if ((uint8_t*)h != g_this + 0x458) std::abort();
  g_olog.add(kRootRel, W(*h));
  *h = 0;
  return true;
}
std::vector<uint32_t> turn_words(const TurnRequest& q) {
  return W(q.dir, fb(q.f0c), fb(q.f10), fb(q.time), uint32_t(q.ahead | q.f19 << 8 | q.f1a << 16));
}
MSABI bool o_turn(void* a, Vec3* dir, const TurnRequest* q) {
  if (a != g_anim) std::abort();
  g_olog.add(kTurn, turn_words(*q));
  *dir = g_case.turnDir;
  return g_case.turnRet;
}
MSABI const Vec3* o_entitypos(void** actor) {
  if (actor != g_actor) std::abort();
  return &g_case.hp;
}
MSABI void o_traj(void** actor, uint8_t* probe, const Vec3* from, const Vec3* vel, float a5, float a6, float a7,
                  uint64_t a8, float a9, uint32_t a10) {
  if (actor != g_actor || probe != g_this + 0x188) std::abort();
  g_olog.add(kTraj, W(*from, *vel, fb(a5), fb(a6), fb(a7), uint32_t(a8), uint32_t(a8 >> 32), fb(a9), a10));
  g_this[0x42c] = g_case.probeHit;
  std::memcpy(g_this + 0x3d4, &g_case.probePos, 12);
}

void install() {
  // 0x1259840 target update
  patch_call(0x1259861, (void*)&o_handle);
  patch_call(0x1259874, (void*)&o_rootcomp);
  for (uint64_t s : {0x12598fcull, 0x125990aull, 0x1259ae0ull, 0x1259be1ull}) patch_call(s, (void*)&o_animtime);
  patch_call(0x125991e, (void*)&o_animroot);
  patch_call(0x1259b02, (void*)&o_animroot);
  patch_call(0x125992a, (void*)&o_rootpose);
  patch_call(0x1259a18, (void*)&o_heropos);
  patch_call(0x1259c57, (void*)&o_entitypos);
  patch_call(0x1259cca, (void*)&o_traj);
  patch_call(0x1259d4e, (void*)&o_id);
  patch_call(0x1259d5d, (void*)&o_locator);
  // 0x125b7c0 phase 0 with its approach point 0x125a920
  patch_call(0x125a998, (void*)&o_heropos);
  patch_call(0x125b809, (void*)&o_rootcomp);
  patch_call(0x125b85f, (void*)&o_heropos);
  patch_call(0x125b958, (void*)&o_heropos);
  patch_call(0x125b97c, (void*)&o_rootpose);
  patch_call(0x125ba0a, (void*)&o_hastarget);
  patch_call(0x125ba27, (void*)&o_id);
  patch_call(0x125ba36, (void*)&o_locator);
  patch_call(0x125bae0, (void*)&o_turn);
  // vf27 0x1257030 begin, 0x1258e10 windup setup
  patch_call(0x1257049, (void*)&o_basebegin);
  patch_call(0x1257055, (void*)&o_rootcomp);
  patch_call(0x12570cd, (void*)&o_animtime);
  patch_call(0x12570e6, (void*)&o_animroot);
  patch_call(0x1257185, (void*)&o_heropos);
  patch_call(0x125722e, (void*)&o_id);
  patch_call(0x125723e, (void*)&o_locator);
  patch_call(0x12572a5, (void*)&o_findcomp);
  patch_call(0x12572b0, (void*)&o_findcomp);
  patch_call(0x12572bf, (void*)&o_hastarget);
  patch_call(0x12572de, (void*)&o_hunttarget);
  patch_call(0x12572ec, (void*)&o_huntpoint);
  patch_call(0x1258e64, (void*)&o_move);
  patch_call(0x1258f32, (void*)&o_animtag);
  patch_call(0x1258fb1, (void*)&o_heropos);
  patch_jmp(0x12590b1, (void*)&o_setphase);
  // 0x1259d80 frame, 0x1258660 warp setup
  patch_call(0x1257c2b, (void*)&o_rootcomp);
  patch_call(0x1257c3a, (void*)&o_id);
  patch_call(0x1257c54, (void*)&o_id);
  patch_call(0x1257c44, (void*)&o_kickvalid);
  patch_call(0x1257c66, (void*)&o_kickloc);
  patch_call(0x1257c91, (void*)&o_hastarget);
  patch_call(0x1257cad, (void*)&o_heropos);
  patch_call(0x1257cb8, (void*)&o_objpos);
  patch_call(0x1257e9f, (void*)&o_objpos);
  patch_call(0x1257d76, (void*)&o_findcomp);
  patch_call(0x1257d81, (void*)&o_findcomp);
  patch_call(0x1257da1, (void*)&o_tsentry);
  for (uint64_t s : {0x1257e12ull, 0x1257e39ull, 0x1257e63ull}) patch_call(s, (void*)&o_tsquery);
  patch_call(0x1259e72, (void*)&o_rootcomp);
  patch_call(0x12586dd, (void*)&o_handleget);
  patch_call(0x12586ef, (void*)&o_entlookup);
  patch_call(0x12586fa, (void*)&o_heropos);
  patch_call(0x12587a9, (void*)&o_initwarp);
  patch_call(0x1258802, (void*)&o_move);
  patch_call(0x1258867, (void*)&o_bands);
  patch_call(0x125891a, (void*)&o_animtime);
  for (uint64_t s : {0x1258937ull, 0x1258953ull, 0x125896full}) patch_call(s, (void*)&o_animroot);
  patch_call(0x1258c69, (void*)&o_setrate);
  patch_call(0x1258dac, (void*)&o_findcomp);
  patch_call(0x1258db7, (void*)&o_findcomp);
  patch_call(0x1258ddf, (void*)&o_damage);
  patch_jmp(0x1258dfd, (void*)&o_setphase);
  // 0x125bb60 phases 2-4
  for (uint64_t s : {0x125bbbfull, 0x125bbcaull, 0x125be91ull, 0x125be9cull, 0x125bf14ull, 0x125bf1full})
    patch_call(s, (void*)&o_findcomp);
  patch_call(0x125bbd9, (void*)&o_rootcomp);
  patch_call(0x125bc08, (void*)&o_animrate);
  patch_call(0x125bece, (void*)&o_animrate);
  patch_call(0x125bc37, (void*)&o_setrate);
  patch_call(0x125be26, (void*)&o_setrate);
  patch_call(0x125bc47, (void*)&o_id);
  patch_call(0x125bc60, (void*)&o_root);
  patch_call(0x125bca7, (void*)&o_hastarget);
  patch_call(0x125bcdf, (void*)&o_heropos);
  patch_call(0x125bcea, (void*)&o_objpos);
  patch_call(0x125be5c, (void*)&o_vertical);
  patch_call(0x125beb6, (void*)&o_cushion);
  // 0x125b330 phase 1
  patch_call(0x125b399, (void*)&o_rootcomp);
  patch_call(0x125b3ab, (void*)&o_handle);
  patch_call(0x125b3bf, (void*)&o_elapsed);
  patch_call(0x125b44c, (void*)&o_setrate);
  patch_call(0x125b45c, (void*)&o_id);
  patch_call(0x125b475, (void*)&o_root);
  for (uint64_t s : {0x125b48full, 0x125b513ull, 0x125b61aull}) patch_call(s, (void*)&o_heropos);
  patch_call(0x125b4cb, (void*)&o_animtime);
  patch_call(0x125b654, (void*)&o_animtime);
  // 0x32d2100 warp position
  patch_call(0x32d2131, (void*)&o_sample);
  // 0x125a3a0 collision avoidance
  patch_call(0x125a5b3, (void*)&o_getresult);
  patch_call(0x125a5c2, (void*)&o_hitpos);
  patch_call(0x125a6f1, (void*)&o_builder);
  for (uint64_t s : {0x125a706ull, 0x125a713ull, 0x125a733ull, 0x125a740ull}) patch_call(s, (void*)&o_builder);
  patch_call(0x125a724, (void*)&o_handle);
  patch_call(0x125a85b, (void*)&o_issue);
  patch_call(0x125a875, (void*)&o_builder);
  // vf30 0x1257310 with the warp ends 0x12593b0 and 0x1259180
  for (uint64_t s : {0x125739eull, 0x12593e0ull, 0x12591d8ull}) patch_call(s, (void*)&o_meleeend1);
  for (uint64_t s : {0x12573a6ull, 0x12593e8ull, 0x12591e0ull}) patch_call(s, (void*)&o_meleeend2);
  for (uint64_t s : {0x1257425ull, 0x1259417ull, 0x125920full}) patch_call(s, (void*)&o_meleeflag);
  patch_call(0x12573c8, (void*)&o_vrelease);
  for (uint64_t s : {0x12573d4ull, 0x12574e5ull, 0x125753eull, 0x12594d2ull, 0x12592c1ull, 0x1259355ull})
    patch_call(s, (void*)&o_rootcomp);
  for (uint64_t s : {0x1257433ull, 0x1257559ull, 0x1259506ull, 0x1259370ull}) patch_call(s, (void*)&o_setphase);
  for (uint64_t s : {0x1257446ull, 0x1257463ull, 0x1259453ull, 0x1259461ull, 0x125922cull, 0x125923eull})
    patch_call(s, (void*)&o_animtime);
  patch_call(0x125947a, (void*)&o_animroot);
  patch_call(0x1259256, (void*)&o_animroot);
  patch_call(0x125750a, (void*)&o_animreq);
  patch_call(0x12592b5, (void*)&o_animreq);
  patch_call(0x1257520, (void*)&o_clipset);
  patch_call(0x12592da, (void*)&o_clipset);
  patch_call(0x125933e, (void*)&o_anchorblend);
  patch_call(0x125754b, (void*)&o_rootclip);
  patch_call(0x1259362, (void*)&o_rootclip);
  for (uint64_t s : {0x12592ebull, 0x1259307ull, 0x1259380ull, 0x125938aull}) patch_call(s, (void*)&o_ddl);
  // vf13 0x1256430 exit
  patch_call(0x125643d, (void*)&o_baseexit);
  patch_call(0x1256460, (void*)&o_setrate);
  patch_call(0x125646a, (void*)&o_animreset);
  patch_call(0x1256485, (void*)&o_meleeend1);
  patch_call(0x125648d, (void*)&o_meleeend2);
  patch_call(0x1256496, (void*)&o_cushrel);
  patch_call(0x12564c1, (void*)&o_meleeflag);
  patch_call(0x12564e3, (void*)&o_channel);
  patch_call(0x12564f4, (void*)&o_channel);
  patch_call(0x125650c, (void*)&o_attackend);
  patch_call(0x125652a, (void*)&o_findcomp);
  patch_call(0x1256542, (void*)&o_huntreset);
  patch_call(0x1256593, (void*)&o_vreset);
  patch_jmp(0x12565a9, (void*)&o_rootrel);
}

void setup_original(const Case& c) {
  std::memcpy(g_this, c.state, sizeof g_this);
  g_olog = {};
}

// ---- port side ----------------------------------------------------------------------------------------------

struct PortEngine : Engine {
  const Case& c;
  Log log;
  uint8_t win158, rootC8c;
  Mat4 rootFrame;
  uint32_t rootBa4, rootBa8, rootBbc, moverFlags;
  float moverVy;
  explicit PortEngine(const Case& cs)
      : c(cs), win158(cs.win158), rootC8c(cs.rootC8c), rootBa4(cs.rootBa4), rootBa8(cs.rootBa8), rootBbc(cs.rootBbc),
        moverFlags(cs.moverFlags), moverVy(cs.moverVy), targFlag(cs.targFlag) {
    std::memset(&rootFrame, 0xab, sizeof rootFrame);
  }
  void MeleeEnd() override { log.add(kMeleeEnd); }
  void MeleeFlagEnd() override { log.add(kMeleeFlag); }
  void StateExit() override { log.add(kStateExit); }
  Vec3 MeleeVelocity(float t) override {
    log.add(kMeleeVel, W(fb(t)));
    return c.meleeVel;
  }
  void ClearMoverFlags(uint32_t keep) override { moverFlags &= keep; }
  void SetMoverVyLimit(float vy) override { moverVy = vy; }
  void ResetRootState(bool clearBbc) override {
    if (clearBbc) rootBbc = 0;
    if (rootBa4 == 3) rootBa4 = 0;
    if (rootBa8 == 5) rootBa8 = 0;
  }
  void VerticalRelease() override { log.add(kVRelease); }
  void AirClip() override {
    log.add(kAnimReq, W(0x17ea5606u));
    rootC8c |= 2;
  }
  void LandClip() override {
    rootBbc = 0;
    log.add(kAnimReq, W(0x28320e0eu));
    rootC8c |= 2;
  }
  uint8_t targFlag;
  void BaseExit() override { log.add(kBaseExit); }
  void ExitAnim() override {
    log.add(kRate, W(fb(1.0f)));
    log.add(kAnimReset);
  }
  void ReleaseCushion() override { log.add(kCushRel); }
  void ExitChannel(uint32_t a, uint32_t b) override { log.add(kChannel, W(a, b)); }
  void AttackEnd() override { log.add(kAttackEnd); }
  void HuntReset() override { log.add(kHuntReset); }
  bool WebLineManager() override { std::abort(); }
  void WebLineSetPoint(const Vec3&, int32_t) override { std::abort(); }
  Mat4 RootJoint() override { std::abort(); }
  bool HuntResult(Vec3*) override { std::abort(); }
  void ExitNotify(uint32_t id) override { log.add(kNotify, W(id)); }
  void ClearTargetingFlag() override { targFlag = 0; }
  void VerticalReset() override { log.add(kVReset); }
  void ReleaseRootComp(uint32_t h) override { log.add(kRootRel, W(h)); }
  void BaseBegin() override { log.add(kBaseBegin); }
  uint32_t AnimTag(uint32_t) override { return c.animTag; }
  float WindupDamp() override { return c.damp; }
  void HuntTarget(uint32_t handle) override { log.add(kHuntTarget, W(handle, fb(-1.0f), fb(-1.0f))); }
  void HuntPoint(const Vec3& p) override { log.add(kHuntPoint, W(p, fb(-1.0f), fb(-1.0f))); }
  bool KickLocator(Vec3* pos) override {
    log.add(kKickLoc);
    if (c.kickLocValid) *pos = c.kickLoc;
    return c.kickLocValid;
  }
  bool TargetSpaceEntry() override { return c.tsc && c.tsEntry; }
  bool TargetSpace(float reach, float minDot, Vec3* dir) override {
    log.add(kSpace, W(fb(reach), fb(minDot)));
    const int i = log.spaces++;
    *dir = c.spaceDir[i];
    return c.spaceOk[i];
  }
  void SetRootFrame(const Mat4& m) override { rootFrame = m; }
  void InitWarp(launch::MotionWarp& w) override {
    log.add(kInitWarp);
    w = c.warpInit;
  }
  bool MoveFlag11() override { return c.flag11; }
  const RateBand* RateBands(uint32_t* count) override {
    *count = c.bandCount;
    return c.bands;
  }
  bool RateLocked() override { return c.rateLocked; }
  Vec3 MoverVelocity() override { return c.moverVel; }
  void ReleaseRateWindow() override {
    if (c.rateWindow) win158 = 0;
  }
  void DeliverDamage() override { log.add(kDamage); }
  void SetPhase(TweakSync& s, uint8_t v) override {
    log.add(kSetPhase, W(uint32_t(v)));
    s.phase = v;
  }
  float AnimRate() override { return c.animRate[log.animRates++ & 1]; }
  Vec3 TargetObjectPos() override { return c.objPos; }
  bool RateWindowHeld() override { return c.rateWindow && win158; }
  void HoldRateWindow() override {
    if (c.rateWindow) win158 = 1;
  }
  bool VerticalOffset(float* dy) override {
    *dy = 0.0f;
    if (c.vertHas) *dy = c.vertDy;
    return c.vertHas;
  }
  bool CeilingCushion(float dt, const Vec3& disp, Vec3* out) override {
    if (!c.cushion) return false;
    log.add(kCushion, W(fb(dt), disp));
    *out = c.cushionOut;
    return true;
  }
  float AnimTime() override {
    log.add(kAnimTime);
    return c.animTime[log.animTimes++ & 1];
  }
  void SetAnimRate(float rate) override { log.add(kRate, W(fb(rate))); }
  float PhaseElapsed() override {
    log.add(kElapsed);
    return c.elapsed;
  }
  void RootMotion(Vec3* disp, Vec3* dir) override {
    log.add(kRoot);
    *disp = c.rootDisp;
    *dir = c.rootDir;
  }
  Vec3 HeroPos() override { return c.hp; }
  bool WarpSample(const launch::MotionWarp& w, launch::WarpSample* s, float t) override {
    log.add(kSample, W(fb(t), w));
    if (c.sampleOk) *s = c.sample;
    return c.sampleOk;
  }
  MoverMotion Mover() override { return c.mover; }
  bool SweepHit(uint32_t h, Vec3* pos) override {
    log.add(kSweepHit, W(h));
    int i = hit_index(h);
    if (c.hit[i]) *pos = c.hitPos[i];
    return c.hit[i];
  }
  uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
    log.add(kIssue, W(from, to, fb(radius), uint32_t(2)));
    return c.newHandle[log.issues++];
  }
  Vec3 AnimRootDelta(float t0, float t1) override {
    log.add(kAnimRoot, W(fb(t0), fb(t1)));
    return c.rootDelta[log.animRoots++ % 3];
  }
  Vec3 RootPoseT() override { return c.poseT; }
  Mat4 RootLocator() override {
    log.add(kLocator);
    return c.locator;
  }
  void Trajectory(TweakSync& s, const Vec3& from, const Vec3& vel) override {
    log.add(kTraj, W(from, vel, fb(0.0f), 0x7149f2cau, fb(0.3f), 0u, 0u, fb(0.0f), 0x11u));
    s.probeHit = c.probeHit;
    s.probePos = c.probePos;
  }
  bool MoverTarget(Vec3* p) override {
    if (c.moverHas) *p = c.moverPos;
    return c.moverHas;
  }
  bool HasTargetObject() override { return c.hasTarget; }
  Vec3 HeroForward() override { return c.heroFwd; }
  bool AnimTurn(const TurnRequest& q, Vec3* dir) override {
    log.add(kTurn, turn_words(q));
    *dir = c.turnDir;
    return c.turnRet;
  }
};

// ---- cases --------------------------------------------------------------------------------------------------

void fill_floats(Rng& r, void* p, size_t n, float scale) {
  for (size_t o = 0; o + 4 <= n; o += 4) {
    float f = r.f(scale);
    std::memcpy((uint8_t*)p + o, &f, 4);
  }
}

void make_case(Rng& r, Case& c) {
  std::memset(&c, 0, sizeof c);
  for (size_t o = 0; o < sizeof c.state; ++o) c.state[o] = uint8_t(r.next());
  TweakSync& s = *(TweakSync*)c.state;
  fill_floats(r, &s.warp, sizeof s.warp, 5.0f);
  s.warp.Complete = r.chance(50);
  s.warp.HasFrame = r.chance(50);
  s.warp.KeepSign = r.chance(50);
  s.warp.Heading = r.chance(50);
  for (auto& h : s.sweeps) h = uint32_t(r.next());
  s.sweeps[1] = r.chance(5) ? s.sweeps[0] : s.sweeps[1];
  s.target = r.v(30.0f);
  s.dir = r.dir();
  s.start = r.v(30.0f);
  s.endTime = r.chance(80) ? r.uni(0.2f, 1.0f) : r.f(2.0f);
  s.startTime = r.chance(10) ? s.endTime : (r.chance(80) ? r.uni(0.0f, 0.5f) : r.f(2.0f));
  s.vel = r.v(20.0f);
  s.accel = r.f(30.0f);
  s.gravity = r.f(30.0f);
  s.targetSpeed = r.f(30.0f);
  s.rate0 = r.f(2.0f);
  s.rate1 = r.f(2.0f);
  s.rateTime = r.chance(15) ? 0.0f : r.f(1.0f);
  s.flags = uint8_t(r.next());
  void* ent = g_actor;
  void* cache = g_cache;
  std::memcpy(c.state + 0x10, &ent, 8);
  std::memcpy(c.state + 0xf0, &cache, 8);

  c.dt = r.chance(90) ? r.uni(0.005f, 0.05f) : r.f(0.1f);
  c.elapsed = r.chance(90) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
  c.animTime[0] = r.chance(85) ? r.uni(0.0f, 1.2f) : r.f(2.0f);
  c.animTime[1] = r.chance(80) ? c.animTime[0] : r.f(2.0f);
  if (r.chance(5)) c.animTime[0] = s.endTime;
  if (r.chance(5)) c.animTime[1] = s.startTime;
  c.hp = r.chance(90) ? Vec3{s.target.x + r.uni(-10, 10), s.target.y + r.uni(-5, 5), s.target.z + r.uni(-10, 10)}
                      : r.v(30.0f);
  c.objPos = r.chance(85) ? Vec3{c.hp.x + r.uni(-2, 2), c.hp.y + r.uni(-1, 1), c.hp.z + r.uni(-2, 2)}
             : r.chance(30)  ? Vec3{c.hp.x, r.uni(-5, 5), c.hp.z}
                             : r.v(30.0f);
  c.rootDisp = r.v(0.5f);
  c.rootDir = r.dir();
  c.sampleOk = r.chance(80);
  fill_floats(r, &c.sample, sizeof c.sample, 3.0f);
  c.sample.PoseFlag = r.chance(50);
  c.sample.A.F0 = r.chance(50);
  c.sample.B.F0 = r.chance(50);
  c.sample.Whole.F0 = r.chance(50);
  c.mover.move = r.v(0.5f);
  c.mover.dt = r.chance(85) ? r.uni(0.005f, 0.05f) : r.f(0.1f);
  c.mover.normal = r.chance(50) ? Vec3{0, 1, 0} : r.dir();
  c.fn = int(r.next() % 9);
  c.animTag = r.chance(50) ? 0xbe49abbeu : uint32_t(r.next());
  c.damp = r.chance(80) ? 0.2f : r.f(1.0f);
  s.hunter = r.chance(70) ? 1 : int32_t(r.next() % 3);
  if (r.chance(15)) s.startTime = r.chance(50) ? 0.0f : -r.uni(0.0f, 0.3f);
  c.kickLocValid = r.chance(70);
  c.kickLoc = r.chance(90) ? Vec3{r.uni(-1, 1), r.uni(-1, 2), r.uni(-3, 3)} : r.v(5.0f);
  s.locator = r.v(3.0f);
  c.tsc = r.chance(60);
  c.tsEntry = r.chance(70);
  for (int i = 0; i < 3; ++i) {
    c.spaceOk[i] = r.chance(40);
    c.spaceDir[i] = r.dir();
  }
  fill_floats(r, &c.warpInit, sizeof c.warpInit, 5.0f);
  for (size_t o = offsetof(launch::MotionWarp, Complete); o < sizeof c.warpInit; ++o)
    ((uint8_t*)&c.warpInit)[o] = uint8_t(r.next() & 1);
  c.flag11 = r.chance(30);
  c.rateLocked = r.chance(10);
  c.flip = r.chance(50);
  c.bandCount = r.chance(10) ? 0u : uint32_t(1 + r.next() % 4);
  float lo = r.chance(80) ? 0.0f : r.f(10.0f);
  for (auto& b : c.bands) {
    for (size_t o = 0; o < sizeof b; ++o) ((uint8_t*)&b)[o] = uint8_t(r.next());
    b.minDist = lo;
    b.maxDist = r.chance(5) ? lo : lo + r.uni(0.0f, 15.0f);
    lo = r.chance(70) ? b.maxDist : r.uni(0.0f, 40.0f);
    b.minTime = r.chance(90) ? r.uni(0.1f, 1.0f) : r.f(1.0f);
    b.maxTime = r.chance(90) ? r.uni(0.1f, 1.0f) : r.f(1.0f);
    b.maxRate = r.chance(90) ? r.uni(0.5f, 3.0f) : r.f(3.0f);
    b.fixedRate = r.chance(50) ? 0 : (r.chance(80) ? 1 : uint8_t(r.next()));
  }
  c.moverVel = r.v(20.0f);
  if (r.chance(3)) (&c.moverVel.x)[r.next() % 3] = r.chance(50) ? INFINITY : -INFINITY;
  c.mover.f6dc = r.f(1.0f);
  s.object = r.chance(50) ? 0u : uint32_t(r.next());
  s.f56c = r.chance(50) ? 2 : int32_t(r.next() % 5);
  c.rateWindow = r.chance(50);
  c.win158 = r.chance(50) ? 0 : (r.chance(80) ? 1 : uint8_t(r.next() | 1));
  c.cushion = r.chance(50);
  c.cushionOut = r.v(1.0f);
  c.vertHas = r.chance(50);
  c.vertDy = r.f(1.0f);
  c.animRate[0] = r.chance(20) ? 1.0f : (r.chance(90) ? r.uni(0.0f, 2.0f) : r.f(2.0f));
  c.animRate[1] = r.chance(40) ? 1.0f : r.chance(5) ? __builtin_bit_cast(float, 0x7fc00000u) : r.uni(0.0f, 2.0f);
  s.offset = r.chance(10) ? r.v(5.0f) : Vec3{r.uni(-3, 3), r.uni(-2, 2), r.uni(-3, 3)};
  if (r.chance(5)) s.offset.x = s.offset.z = 0.0f;
  s.approach = r.v(30.0f);
  s.f594 = r.chance(5) ? int32_t(r.next()) : int32_t(r.next() % 2);
  s.f598 = r.f(30.0f);
  s.f59c = r.f(10.0f);
  s.f5a0 = r.f(20.0f);
  fill_floats(r, &c.locator, sizeof c.locator, 30.0f);
  c.heroFwd = r.dir();
  c.turnDir = r.dir();
  c.hasTarget = r.chance(50);
  c.turnRet = r.chance(50);
  s.mode = r.chance(5) ? int32_t(r.next()) : int32_t(r.next() % 3);
  s.phase = r.chance(5) ? uint8_t(r.next()) : uint8_t(r.next() % 5);
  s.heading = r.chance(5)    ? Vec3{0.0f, 0.0f, 0.0f}
              : r.chance(10) ? r.v(1.0f)
                             : Vec3{r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-1, 1), r.uni(-1, 1)};
  s.scale = r.f(10.0f);
  for (auto& d : c.rootDelta) d = r.chance(5) ? Vec3{0.0f, 0.0f, 0.0f} : r.v(3.0f);
  c.poseT = r.v(1.0f);
  c.probeHit = r.chance(40);
  c.probePos = r.v(30.0f);
  c.moverHas = r.chance(50);
  c.moverPos = r.v(30.0f);
  for (int i = 0; i < 4; ++i) {
    c.hit[i] = r.chance(60);
    c.hitPos[i] = r.chance(85) ? Vec3{c.hp.x + s.dir.x * r.uni(0, 4), c.hp.y + r.uni(-1, 3), c.hp.z + s.dir.z * r.uni(0, 4)}
                               : r.v(30.0f);
    c.newHandle[i] = uint32_t(r.next());
  }
  c.meleeVel = r.v(20.0f);
  if (r.chance(3)) c.meleeVel.y = r.chance(50) ? INFINITY : -INFINITY;
  c.rootBa4 = r.chance(50) ? 3u : uint32_t(r.next() % 6);
  c.rootBa8 = r.chance(50) ? 5u : uint32_t(r.next() % 6);
  c.rootBbc = uint32_t(r.next());
  c.rootC8c = uint8_t(r.next());
  c.moverFlags = uint32_t(r.next());
  c.moverVy = r.f(10.0f);
  c.targFlag = uint8_t(r.next() | 1);
  void* tvt = g_thisVt;
  std::memcpy(c.state, &tvt, 8);
}

void dump_log(const char* who, const Log& l) {
  std::fprintf(stderr, "  %s:", who);
  for (auto& c : l.calls) {
    std::fprintf(stderr, " %s(", kNames[c.kind]);
    for (size_t i = 0; i < c.w.size() && i < 6; ++i) std::fprintf(stderr, i ? " %08x" : "%08x", c.w[i]);
    std::fprintf(stderr, ")");
  }
  std::fprintf(stderr, "\n");
}

using Phase1Fn = MSABI void (*)(void*, Vec3*, Vec3*, uint8_t*, float);
using TranslateFn = MSABI Vec3* (*)(const void*, Vec3*, const Vec3*, const void*, float, float);
using TargetFn = MSABI void (*)(void*);
using AlignFn = MSABI void (*)(void*, uint8_t);

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  g_actor[0] = g_entity;
  g_moverVt[16] = (void*)&o_movervel;
  void* vt = g_moverVt;
  std::memcpy(g_mover, &vt, 8);
  void* p = g_moveA;
  std::memcpy(g_move + 0x90, &p, 8);
  p = g_asset;
  std::memcpy(g_moveA + 0x258, &p, 8);
  g_assetVt[8] = (void*)&o_isa;
  vt = g_assetVt;
  std::memcpy(g_asset, &vt, 8);
  p = g_dmg;
  std::memcpy(g_cache + 0x178, &p, 8);
  *(uint16_t*)((uint8_t*)g_actor + 0x88) = 1;
  void* vert = g_vert;
  std::memcpy(g_cache + 0x228, &vert, 8);
  void* anim = g_anim;
  void* mover = g_mover;
  std::memcpy(g_cache + 0x50, &anim, 8);
  std::memcpy(g_cache + 0xf8, &mover, 8);
  g_meleeVt[22] = (void*)&o_meleevel;
  vt = g_meleeVt;
  std::memcpy(g_melee, &vt, 8);
  p = g_melee;
  std::memcpy(g_cache + 0xf0, &p, 8);
  p = g_graph;
  std::memcpy(g_cache + 0x1f0, &p, 8);
  g_thisVt[36] = (void*)&o_stateexit;
  p = g_chan;
  std::memcpy(g_cache + 0x2e8, &p, 8);
  g_notifyVt[11] = (void*)&o_notify;
  vt = g_notifyVt;
  std::memcpy(g_notify, &vt, 8);
  p = g_notify;
  std::memcpy(g_cache + 0xa8, &p, 8);
  p = g_targeting;
  std::memcpy(g_cache + 0x258, &p, 8);
  Rng r(seed);
  if (argc > 3 && std::string(argv[3]) == "translate") {
    long nanOnly[2] = {}, value[2] = {}, total[2] = {};
    for (long i = 0; i < n; ++i) {
      make_case(r, g_case);
      const Case& c = g_case;
      const TweakSync& s0 = *(const TweakSync*)c.state;
      const float dtc = float(sf(c.sample.Rate) * sf(c.dt));
      Vec3 o{};
      ((TranslateFn)RVA(0x32d22b0))(&s0.warp, &o, &s0.target, &c.sample, s0.endTime, dtc);
      const Vec3 p = launch::WarpTranslate(s0.warp, c.sample, s0.target, dtc);
      const int h = s0.warp.Heading;
      total[h]++;
      if (!std::memcmp(&o, &p, 12)) continue;
      bool nan = std::isnan(o.x) == std::isnan(p.x) && std::isnan(o.y) == std::isnan(p.y) &&
                 std::isnan(o.z) == std::isnan(p.z) && (std::isnan(o.x) || o.x == p.x) &&
                 (std::isnan(o.y) || o.y == p.y) && (std::isnan(o.z) || o.z == p.z);
      (nan ? nanOnly : value)[h]++;
      if (!nan && value[h] <= 3)
        std::fprintf(stderr, "case %ld heading %d keep %d: orig %g %g %g port %g %g %g\n", i, h, s0.warp.KeepSign,
                     o.x, o.y, o.z, p.x, p.y, p.z);
    }
    std::printf("translate: heading 0: %ld cases, %ld value, %ld NaN-sign mismatches; heading 1: %ld cases, %ld value, "
                "%ld NaN-sign mismatches\n",
                total[0], value[0], nanOnly[0], total[1], value[1], nanOnly[1]);
    return 0;
  }
  long bad = 0, warped = 0, faded = 0, avoided = 0, issued = 0, viaTranslate = 0, phase1 = 0, probes = 0;
  long targets[3] = {}, phase0[2] = {}, phase0Target = 0, avoided0 = 0, phase2 = 0, stopShort = 0, held = 0,
       cushions = 0, setups = 0, rated = 0, damaged = 0, aligned[2] = {}, begins[2] = {}, steps[5] = {}, ends[3] = {},
       clips = 0, exits = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    make_case(r, g_case);
    const Case& c = g_case;
    std::memcpy(g_entity + 0x30, &c.hp, 12);
    std::memcpy(g_entity + 0x20, &c.heroFwd, 12);
    std::memcpy(g_mover + 0x2bc, &c.mover.move, 12);
    std::memcpy(g_mover + 0x450, &c.mover.dt, 4);
    std::memcpy(g_mover + 0x2ec, &c.mover.normal, 12);
    g_mover[0x24c] = c.moverHas;
    std::memcpy(g_mover + 0x6dc, &c.mover.f6dc, 4);
    g_rateWin[0x158] = c.win158;
    g_move[0xd1] = c.flag11 ? 0x08 : 0x00;
    std::memcpy(g_asset + 0xb0, &c.bandCount, 4);
    *(uint8_t*)RVA(0xb216100) = c.rateLocked;
    std::memset(g_rootComp + 0xc08, 0xab, sizeof(Mat4));
    std::memcpy((void*)RVA(0x99e8044), &c.damp, 4);
    std::memcpy(g_mover + 0x1b4, &c.moverPos, 12);
    std::memcpy(g_rootComp + 0xba4, &c.rootBa4, 4);
    std::memcpy(g_rootComp + 0xba8, &c.rootBa8, 4);
    std::memcpy(g_rootComp + 0xbbc, &c.rootBbc, 4);
    g_rootComp[0xc8c] = c.rootC8c;
    std::memcpy(g_mover + 0x77c, &c.moverFlags, 4);
    std::memcpy(g_mover + 0x718, &c.moverVy, 4);
    g_targeting[0x1503e] = c.targFlag;
    setup_original(c);
    Vec3 od{}, odir{}, pd{}, pdir{};
    uint8_t oflag = 0;
    bool pflag = false;
    TweakSync ps;
    std::memcpy(&ps, c.state, sizeof ps);
    PortEngine pe(c);
    const TweakSync& s0 = *(const TweakSync*)c.state;
    if (c.fn == 0) {
      ((Phase1Fn)RVA(0x125b330))(g_this, &od, &odir, &oflag, c.dt);
      Phase1(ps, &pd, &pdir, &pflag, c.dt, pe);
      phase1++;
      for (auto& k : g_olog.calls) warped += k.kind == kSample;
      faded += (s0.flags & 8) != 0;
      avoided += (s0.flags & 0x40) != 0;
      issued += g_olog.issues != 0;
    } else if (c.fn == 4) {
      ((TargetFn)RVA(0x1258660))(g_this);
      WarpSetup(ps, pe);
      setups++;
      for (auto& k : g_olog.calls) rated += k.kind == kRate;
      damaged += (s0.flags & 0x20) != 0;
    } else if (c.fn == 7) {
      ((Phase1Fn)RVA(0x1257310))(g_this, &od, &odir, &oflag, c.dt);
      Step(ps, &pd, &pdir, &pflag, c.dt, pe);
      const int8_t ph = int8_t(s0.phase);
      if (ph >= 0 && ph <= 4) steps[ph]++;
      if (ph == 1 && (s0.flags & 4)) ends[s0.f56c == 2 ? 0 : s0.f56c == 4 ? 1 : 2]++;
      for (auto& k : g_olog.calls) clips += k.kind == kAnimReq;
    } else if (c.fn == 8) {
      ((TargetFn)RVA(0x1256430))(g_this);
      Exit(ps, pe);
      exits++;
    } else if (c.fn == 6) {
      ((TargetFn)RVA(0x1257030))(g_this);
      Begin(ps, pe);
      begins[sf(0.0f) >= sf(s0.startTime) ? 0 : 1]++;
    } else if (c.fn == 5) {
      ((AlignFn)RVA(0x1259d80))(g_this, c.flip);
      AlignFrame(ps, c.flip, pe);
      aligned[c.flip]++;
    } else if (c.fn == 3) {
      ((Phase1Fn)RVA(0x125bb60))(g_this, &od, &odir, &oflag, c.dt);
      Phase2(ps, &pd, &pdir, &pflag, c.dt, pe);
      phase2++;
      stopShort += (s0.flags2 & 4) && c.hasTarget;
      held += c.rateWindow && !c.win158 && g_rateWin[0x158];
      for (auto& k : g_olog.calls) cushions += k.kind == kCushion;
    } else if (c.fn == 2) {
      ((Phase1Fn)RVA(0x125b7c0))(g_this, &od, &odir, &oflag, c.dt);
      Phase0(ps, &pd, &pdir, &pflag, c.dt, pe);
      if (s0.f594 == 0 || s0.f594 == 1) phase0[s0.f594]++;
      phase0Target += c.hasTarget;
      avoided0 += (s0.flags & 0x40) != 0;
    } else {
      ((TargetFn)RVA(0x1259840))(g_this);
      UpdateTarget(ps, pe);
      if (s0.mode >= 0 && s0.mode <= 2) targets[s0.mode]++;
      for (auto& k : g_olog.calls) probes += k.kind == kTraj;
    }
    std::string why;
    if (std::memcmp(&od, &pd, 12)) why += " disp";
    if (std::memcmp(&odir, &pdir, 12)) why += " dir";
    if ((oflag != 0) != pflag) why += " flag";
    if (std::memcmp(g_this, &ps, sizeof ps)) why += " state";
    if (g_olog.calls != pe.log.calls) why += " calls";
    if (g_rateWin[0x158] != pe.win158) why += " ratewindow";
    if (std::memcmp(g_rootComp + 0xc08, &pe.rootFrame, sizeof(Mat4))) why += " rootframe";
    if (std::memcmp(g_rootComp + 0xba4, &pe.rootBa4, 4) || std::memcmp(g_rootComp + 0xba8, &pe.rootBa8, 4) ||
        std::memcmp(g_rootComp + 0xbbc, &pe.rootBbc, 4) || g_rootComp[0xc8c] != pe.rootC8c)
      why += " rootstate";
    if (std::memcmp(g_mover + 0x77c, &pe.moverFlags, 4) || std::memcmp(g_mover + 0x718, &pe.moverVy, 4))
      why += " mover";
    if (g_targeting[0x1503e] != pe.targFlag) why += " targeting";
    if (!why.empty()) {
      bool sampled = false;
      for (auto& k : g_olog.calls) sampled |= k.kind == kSample;
      if (sampled && c.sampleOk) {
        const TweakSync& s1 = *(const TweakSync*)g_this;
        const float dtc = float(sf(c.sample.Rate) * sf(c.dt));
        Vec3 o{};
        ((TranslateFn)RVA(0x32d22b0))(&s1.warp, &o, &s1.target, &c.sample, s1.endTime, dtc);
        const Vec3 p = launch::WarpTranslate(s1.warp, c.sample, s1.target, dtc);
        if (std::memcmp(&o, &p, 12)) {
          viaTranslate++;
          continue;
        }
      }
      bad++;
      std::fprintf(stderr, "case %ld flags %02x sampled %d ok %d:%s\n", i, s0.flags, sampled, c.sampleOk, why.c_str());
      std::fprintf(stderr, "  disp orig %08x %08x %08x port %08x %08x %08x\n", fb(od.x), fb(od.y), fb(od.z), fb(pd.x),
                   fb(pd.y), fb(pd.z));
      for (size_t k = 0; k < sizeof ps; k += 4)
        if (std::memcmp(g_this + k, (uint8_t*)&ps + k, 4))
          std::fprintf(stderr, "  +0x%03zx orig %08x port %08x\n", k, *(uint32_t*)(g_this + k),
                       *(uint32_t*)((uint8_t*)&ps + k));
      if (why.find("calls") != std::string::npos) {
        dump_log("orig", g_olog);
        dump_log("port", pe.log);
      }
    }
  }
  std::printf("swingkick_motion_oracle: %ld cases; phase 1: %ld (%ld warp samples, %ld with fade, %ld with avoidance, "
              "%ld issued sweeps); target update: mode 0 %ld, mode 1 %ld (%ld probes), mode 2 %ld; phase 0: root pose %ld, "
              "approach %ld, %ld toward a target object, %ld with avoidance; phases 2-4: %ld (%ld stop short of a target "
              "object, %ld rate window holds, %ld ceiling cushions); warp setup: %ld (%ld with band rates, %ld deliver "
              "damage); frame: %ld rebuilt, %ld flipped; begin: %ld warp, %ld windup; step: phases 0-4 %ld %ld %ld %ld %ld "
              "(warp ends: %ld land, %ld air, %ld melee; %ld clip requests); exit: %ld; %ld mismatches, %ld more where "
              "launch::WarpTranslate alone differs from 0x32d22b0\n",
              n, phase1, warped, faded, avoided, issued, targets[0], targets[1], probes, targets[2], phase0[0], phase0[1],
              phase0Target, avoided0, phase2, stopShort, held, cushions, setups, rated, damaged, aligned[0], aligned[1], begins[0], begins[1],
              steps[0], steps[1], steps[2], steps[3], steps[4], ends[0], ends[1], ends[2], clips, exits, bad, viaTranslate);
  return bad ? 1 : 0;
}
