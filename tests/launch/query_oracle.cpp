// Oracle test of port/launch/query.cpp and UpdateMotion (port/launch/motion.cpp): runs the original point launch
// processor queries 0x13a0090, 0x139e890, 0x13a0000, 0x13a0fd0, 0x13a0500, 0x139ab60 and the driver's
// UpdateMotion 0x13ab400 (with its real exit probe 0x13ab030, fade 0x13abba0, sounds 0x13aae70, SetExitDir
// 0x13a0630, TM writes 0x113a4c0 / 0x113a470 and math) from Spider-Man2.exe (mapped at 0x140000000, CRT imports
// bound to Wine's ucrtbase.dll), and the port on the same random states. Patched: the hero graph queries
// (TimeInPhase, LayerDone, NearEnd), the target mover and its velocity, the processor resolve and its vf+0xb0, the
// stick query, the jump press, the camera shake request / release, the fade object, the mover velocity,
// TimeInState, sound and owner calls, collision results (none) and sweeps. Compared: the query results; for
// UpdateMotion the driver, the processor, the TM, the fade object, the sweeps and the ordered engine calls.
// Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_motion.h"
#include "msm2/launch_wall.h"

using namespace msm2;
using namespace msm2::launch;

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
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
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
  // Mostly ordinary values, with zeros, signed zeros, exact small integers, denormals and NaN mixed in.
  float f(float scale) {
    switch (next() % 50) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_nanf("");
      default: return uni(-scale, scale);
    }
  }
  float pos(float scale) { return chance(4) ? f(scale) : uni(0.0f, scale); }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Vec3 unit() {
    Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return {0, 1, 0};
    return {d.x / l, d.y / l, d.z / l};
  }
};

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

uint64_t report_first(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8) {
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, (const uint8_t*)got + o, 4);
      std::memcpy(&b, (const uint8_t*)want + o, std::min<size_t>(4, n - o));
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  }
  return 1;
}

// ---- fake engine -------------------------------------------------------------------------------------------

struct Ev {
  uint64_t op, a, b;
  bool operator==(const Ev&) const = default;
};
struct SweepRec {
  Vec3 from, to;
  float radius;
  bool operator==(const SweepRec& o) const { return std::memcmp(this, &o, sizeof o) == 0; }
};

// One world both sides read.
struct World {
  Mat4 hero;
  bool heroLive;
  float tip;          // TimeInPhase / LayerTime(0)
  uint8_t a0, a8;     // graph +0xa0 / +0xa8 layer masks
  bool near;          // NearEnd(0.05, 0)
  bool moving;        // target entity has a mover
  Vec3 vel;           // its velocity
  // UpdateMotion
  Vec3 stickDir;
  float stickMag;
  bool input, pressed;
  uint32_t shakeId;
  uint64_t shake;     // SharedHeroConfig +0x107c
  bool fadeLive;
  Vec3 moverVel;
  float tis;
  std::vector<Ev> log;
  std::vector<SweepRec> sweeps;
  uint32_t nextHandle;
  float nearThr;
  int sounds;
  alignas(16) uint8_t snd[4][0x150];
  alignas(16) uint8_t fade[0x280];
} g_w;

bool LayerDone(const World& w) { return !(w.a0 & 1) || (w.a8 & 1); }

alignas(16) uint8_t g_proc[0x540];
alignas(16) uint8_t g_drv[0x3b0];
alignas(16) uint8_t g_tm[0xb00];
alignas(16) uint8_t g_graph[0x600];
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_cfg[0x1100];
void* g_procVt[0x40];
void* g_moverVt[0x40];
void* g_cmVt[0x40];
struct VObj {
  void** vt;
} g_mover{g_moverVt}, g_cm{g_cmVt};
void* g_heroSlot;  // [p+0x10] points here; it holds the hero matrix pointer or null
uint8_t g_ent[16], g_root[16], g_input[16];

template <class T>
void put(uint8_t* base, int off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}

MSABI Mat4* o_proctarget(void* p, Mat4* out) {
  std::memcpy(out, (uint8_t*)p + 0x1f4, sizeof *out);
  return out;
}
MSABI void* o_resolve(const uint32_t*) { return g_proc; }
MSABI float o_tip(void*, int layer) {
  if (layer != 0) std::abort();
  return g_w.tip;
}
MSABI float o_ltime(void* g, int layer) {
  if (g != g_graph || layer != 0) std::abort();
  return g_w.tip;
}
MSABI uint8_t o_layerdone(void*, int layer) {
  if (layer != 0) std::abort();
  return LayerDone(g_w);
}
MSABI uint8_t o_nearend(void* g, float thr, int layer) {
  if (g != g_graph || layer != 0) std::abort();
  g_w.nearThr = thr;
  return g_w.near;
}
MSABI void* o_entity(const uint32_t*) { return g_ent; }
MSABI void* o_root(void* e) {
  if (e != g_ent) std::abort();
  return g_w.moving ? g_root : nullptr;
}
MSABI Vec3* o_rootvel(void* r, Vec3* out) {
  if (r != g_root) std::abort();
  *out = g_w.vel;
  return out;
}

MSABI uint8_t o_stick(Vec3* dir, void*, float* mag) {
  *dir = g_w.stickDir;
  *mag = g_w.stickMag;
  return 1;
}
MSABI uint8_t o_pressed(void* in, uint32_t hash, float buf, uint32_t, uint8_t) {
  if (in != g_input || hash != 0xd69724b0 || bits(buf) != 0x3dcccccd) std::abort();
  return g_w.pressed;
}
MSABI void* o_cfg(void*) { return g_cfg; }
MSABI uint32_t* o_shake(void* cm, uint32_t* out, uint64_t shake, const char* what, uint8_t a5, uint8_t a6) {
  if (cm != &g_cm || shake != g_w.shake || std::strcmp(what, "Point Launch Flight") || a5 != 0 || a6 != 1) std::abort();
  g_w.log.push_back({0xc0, 0, 0});
  *out = g_w.shakeId;
  return out;
}
MSABI void o_release(void* cm, uint32_t id, float t) {
  if (cm != &g_cm) std::abort();
  g_w.log.push_back({0x1062330, id, bits(t)});
}
MSABI void* o_fadeobj(const uint32_t* h) {
  g_w.log.push_back({0x2986730, *h, 0});
  return g_w.fadeLive ? g_w.fade : nullptr;
}
MSABI Vec3* o_movervel(void* m, Vec3* out, uint8_t exclude) {
  if (m != &g_mover || exclude != 1) std::abort();
  *out = g_w.moverVel;
  return out;
}
MSABI float o_tis(void* d) {
  if (d != g_drv) std::abort();
  return g_w.tis;
}
uint32_t g_owner;
MSABI uint32_t* o_owner(void*, uint32_t* out) {
  g_owner = 0x1234;
  *out = g_owner;
  return &g_owner;
}
MSABI void* o_sound(void* sys, uint32_t hash, uint32_t owner) {
  if (sys != (void*)RVA(0xbb51c20) || owner != 0x1234) std::abort();
  uint8_t* s = g_w.snd[g_w.sounds++ & 3];
  std::memset(s, 0, 0x150);
  g_w.log.push_back({0x2a3eea0, hash, 0});
  return s;
}
MSABI const Vec3* o_result(uint32_t* h) {
  *h = 0xffff;
  return nullptr;
}
Vec3 g_clipRoot;
FlightStep g_moved;
int g_moves;
MSABI uint8_t* o_cliproot(void* g, uint8_t* out, uint8_t flag) {
  if (g != g_graph || flag != 1) std::abort();
  std::memset(out, 0xcd, 0x20);
  std::memcpy(out + 0x14, &g_clipRoot, sizeof g_clipRoot);
  return out;
}
MSABI void o_move(void* p, const Vec3* disp, const Vec3* dir, uint64_t flags) {
  if (p != g_proc || flags != 0) std::abort();
  g_moved = {*disp, *dir};
  g_moves++;
}
MSABI uint32_t* o_sweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t,
                        const char*) {
  g_w.sweeps.push_back({*from, *to, radius});
  *out = ++g_w.nextHandle;
  return out;
}

// WebLines vf36 0x139cf50: the reservation, rope asset and rope manager calls of both sides go to one log.
struct WebWorld {
  float tip;
  bool ropes, reserve;
  int asset;  // 0 no record, 1 a record of another type, 2 an object of the rope type, 3 vf+0x40 passes, 4 fails
  bool got[2];  // whether the first and second Acquire get a rope
  int acquires;
  uint32_t next;
  std::vector<Ev> log;
} g_web;
alignas(16) uint8_t g_ropes[0x630], g_rsv[0x100], g_assetRec[0x40], g_typeDesc[0x10];
void* g_assetVt[0x10];
VObj g_assetObj{g_assetVt};
uint32_t g_assetIdx = 1;
constexpr uint32_t kRopeType = 0x51a7e;

uint64_t vec(const Vec3& v) { return bits(v.x) | uint64_t(bits(v.y)) << 32; }
uint64_t lineOf(const uint32_t* h, const uint32_t* lines) {
  const ptrdiff_t k = h - lines;
  if (k != 0 && k != 1) std::abort();
  return uint64_t(k);
}
const uint32_t* exeLines() { return reinterpret_cast<const uint32_t*>(g_proc + 0x518); }
bool acquireGets() { return g_web.got[g_web.acquires++ & 1]; }

MSABI float o_webtip(void*, int layer) {
  if (layer != 0) std::abort();
  return g_web.tip;
}
MSABI void* o_rsvobj(const uint32_t* h) {
  if ((const uint8_t*)h != g_proc + 0x244) std::abort();
  g_web.log.push_back({0x29bd7b0, *h, 0});
  return g_web.reserve ? g_rsv : nullptr;
}
MSABI void o_rsvpos(void* r, const Vec3* p) { g_web.log.push_back({0x14650b0, vec(*p), bits(p->z) | uint64_t(r == g_rsv) << 32}); }
MSABI void o_rsvweight(void* r, float w) { g_web.log.push_back({0x14650e0, r == g_rsv, bits(w)}); }
MSABI const uint32_t* o_asset(void* table, uint64_t ref) {
  if (table != (void*)RVA(0x9f0c528)) std::abort();
  g_web.log.push_back({0x3093c20, ref, 0});
  if (g_web.asset == 0) return nullptr;
  g_assetRec[0] = g_web.asset == 1 ? 3 : 4;
  return &g_assetIdx;
}
MSABI uint32_t o_assettype(void*) { return g_web.asset == 2 ? kRopeType : 0x777; }
MSABI uint8_t o_assetisa(void*) { return g_web.asset == 3; }
MSABI uint8_t o_acquire(void* m, uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) {
  if (m != g_ropes || user != 0 || f984 != 0) std::abort();
  g_web.log.push_back({0xaac7a0, lineOf(h, exeLines()) | uint64_t(kind) << 8 | uint64_t(slot) << 16, cfg});
  if (acquireGets()) *h = ++g_web.next;
  return 1;
}
MSABI void o_farjoint(void* m, uint32_t h, uint32_t entity, uint32_t joint) {
  g_web.log.push_back({0xab5230, h | uint64_t(m == g_ropes) << 32, entity | uint64_t(joint) << 32});
}
MSABI void o_farentity(void* m, uint32_t h, uint32_t entity, const Vec3* p, uint8_t local) {
  if (m != g_ropes) std::abort();
  g_web.log.push_back({0xab5290, h | uint64_t(entity) << 32, local});
  g_web.log.push_back({0xab5291, vec(*p), bits(p->z)});
}
MSABI void o_relhandle(void* m, uint32_t* h, uint8_t now, uint8_t keep) {
  if (m != g_ropes) std::abort();
  g_web.log.push_back({0xab25e0, lineOf(h, exeLines()) | uint64_t(*h) << 32, now | uint64_t(keep) << 8});
  if (!keep) *h = 0;
}
MSABI void o_reldelayed(void* m) { g_web.log.push_back({0x10ebec0, m == g_ropes, 0}); }

struct PortWeb final : WebLineEngine {
  WebWorld& w;
  const ZipToPointLaunch& p;
  std::vector<Ev> log;
  PortWeb(WebWorld& world, const ZipToPointLaunch& proc) : w(world), p(proc) {}
  float TimeInPhase() override { return w.tip; }
  void ReserveSpace(uint32_t handle, const Vec3& at) override {
    log.push_back({0x29bd7b0, handle, 0});
    if (!w.reserve) return;
    log.push_back({0x14650b0, vec(at), bits(at.z) | 1ull << 32});
    log.push_back({0x14650e0, 1, bits(1.0f)});
  }
  bool Ropes() override { return w.ropes; }
  uint64_t RopeAsset(uint64_t ref) override {
    log.push_back({0x3093c20, ref, 0});
    return w.asset == 2 || w.asset == 3 ? (uint64_t)&g_assetObj : 0;
  }
  void Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg) override {
    log.push_back({0xaac7a0, lineOf(handle, p.Lines) | uint64_t(kind) << 8 | uint64_t(slot) << 16, cfg});
    if (acquireGets()) *handle = ++w.next;
  }
  void SetFarEntity(uint32_t handle, uint32_t entity, const Vec3& at) override {
    log.push_back({0xab5290, handle | uint64_t(entity) << 32, 0});
    log.push_back({0xab5291, vec(at), bits(at.z)});
  }
  void ReleaseHandle(uint32_t* handle) override {
    log.push_back({0xab25e0, lineOf(handle, p.Lines) | uint64_t(*handle) << 32, 0});
    *handle = 0;
  }
  void ReleaseDelayed() override { log.push_back({0x10ebec0, 1, 0}); }
};

struct PortEngine final : MotionWorld, QueryEngine {
  World& w;
  const ZipToPointLaunch* p = nullptr;
  std::vector<Ev> log;
  std::vector<SweepRec> sweeps;
  uint32_t next = 0;
  float nearThr = 0;
  explicit PortEngine(World& world) : w(world) {}
  // QueryEngine
  Mat4 HeroMatrix() override { return w.heroLive ? w.hero : Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}; }
  float TimeInPhase() override { return w.tip; }
  bool LayerDone() override { return ::LayerDone(w); }
  bool NearEnd(float thr) override {
    nearThr = thr;
    return w.near;
  }
  bool TargetVelocity(Vec3* v) override {
    if (!w.moving) return false;
    *v = w.vel;
    return true;
  }
  // ProbeQueries
  Mat4 ProcTarget() override {
    Mat4 m;
    std::memcpy(&m, p->Target, sizeof m);
    return m;
  }
  bool HitPos(uint32_t, Vec3*) override { return false; }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    sweeps.push_back({from, to, radius});
    return ++next;
  }
  // DriverFx
  bool ProcFlying() override { return IntroGroup(*p); }
  void Sound(uint32_t hash) override { log.push_back({0x2a3eea0, hash, 0}); }
  void SoundParam(uint32_t hash, uint32_t value) override { log.push_back({0x2a3eea0, hash, value}); }
  void Fade(uint32_t handle, float v) override {
    log.push_back({0x2986730, handle, 0});
    if (!w.fadeLive) return;
    put(fadeObj, 0x270, v);
    put(fadeObj, 0x274, v);
  }
  // MotionWorld
  uint32_t FlightShake() override {
    log.push_back({0xc0, 0, 0});
    return w.shakeId;
  }
  void ReleaseShake(uint32_t id) override { log.push_back({0x1062330, id, bits(0.25f)}); }
  Vec3 MoverVelocity() override { return w.moverVel; }
  float TimeInState() override { return w.tis; }
  alignas(16) uint8_t fadeObj[0x280];
};

// Sound results: the original writes +0x138 into the object it got back; the log takes it from there.
void soundValues(World& w) {
  int k = 0;
  for (auto& e : w.log)
    if (e.op == 0x2a3eea0) {
      uint8_t* s = w.snd[k++ & 3];
      uint32_t v, f8, f18;
      std::memcpy(&v, s + 0x138, 4);
      std::memcpy(&f8, s + 8, 4);
      std::memcpy(&f18, s + 0x18, 4);
      if ((f8 & 0x200) && (f18 & 0x200)) e.b = v;
    }
}

const uint32_t kPhases[] = {0x7b02a7a4, 0x85d56a60, 0x921c68f4, 0x9c31e260, 0xa3d840c8, 0xe2926c};

// A random processor: phase slots from a small pool so that Phase matches some of them.
void randomProc(Rng& r, ZipToPointLaunch& p) {
  std::memset(&p, 0, sizeof p);
  auto pick = [&] { return r.chance(15) ? 0u : kPhases[r.next() % 6]; };
  p.PhaseIntro = pick(), p.PhaseIntro2 = pick(), p.PhaseApproach = pick(), p.PhaseFly = pick();
  p.PhaseApproach2 = pick(), p.PhasePlanted = pick(), p.PhaseWindow = pick();
  p.Phase = r.chance(5) ? (uint32_t)r.next() : pick();
  p.F4e8 = r.chance(30), p.F509 = r.chance(20), p.F513 = r.chance(15), p.WindowAlt = r.chance(50);
  p.Substate = r.chance(5) ? (uint32_t)r.next() : (uint32_t)(r.next() % 4);
  p.F4d0 = r.f(2.0f), p.WindowMinT = r.f(2.0f), p.FlyMaxT = r.pos(3.0f), p.FlyRate = r.pos(2.0f);
  p.IntroTime = r.pos(1.0f), p.Approach2Time = r.pos(1.0f);
  p.Speed = r.pos(60.0f), p.Intercept = r.chance(70) ? 0.0f : r.pos(10.0f), p.TargetSlow = r.chance(70) ? 0.0f : r.f(5.0f);
  p.Drag = r.pos(40.0f), p.SpeedFloor = r.pos(30.0f);
  const Vec3 t = r.chance(5) ? r.v(5.0f) : Vec3{r.uni(-300, 300), r.uni(-10, 200), r.uni(-300, 300)};
  const Vec3 f = r.unit();
  p.Target[0][0] = f.z, p.Target[0][2] = -f.x, p.Target[1][1] = 1.0f;
  p.Target[2][0] = f.x, p.Target[2][1] = f.y, p.Target[2][2] = f.z;
  p.Target[3][0] = t.x, p.Target[3][1] = t.y, p.Target[3][2] = t.z, p.Target[3][3] = 1.0f;
  for (int i = 0; i < 4; i++)
    for (int j = 0; j < 4; j++) p.TargetLocal[i][j] = r.chance(50) ? (i == j ? 1.0f : 0.0f) : r.f(1.0f);
  p.UseTargetForward = r.chance(40);
}

void randomWorld(Rng& r, const ZipToPointLaunch& p) {
  World& w = g_w;
  w.heroLive = r.chance(95);
  const Vec3 h = r.chance(10) ? Vec3{p.Target[3][0], p.Target[3][1], p.Target[3][2]}
                              : Vec3{p.Target[3][0] + r.f(80.0f), p.Target[3][1] + r.f(30.0f), p.Target[3][2] + r.f(80.0f)};
  const Vec3 f = r.unit();
  w.hero = {{{f.z, 0, -f.x, 0}, {0, 1, 0, 0}, {f.x, f.y, f.z, 0}, {h.x, h.y, h.z, 1}}};
  w.tip = r.chance(15) ? (r.chance(50) ? p.WindowMinT : r.chance(50) ? p.F4d0 : p.FlyMaxT) : r.f(3.0f);
  w.a0 = (uint8_t)r.next(), w.a8 = (uint8_t)r.next();
  w.near = r.chance(50);
  w.moving = r.chance(40);
  w.vel = r.chance(20) ? Vec3{0, 0, 0} : r.v(20.0f);
  w.log.clear();
  w.sweeps.clear();
  w.sounds = 0;
  w.nearThr = 0;
}

void setPtr(uint8_t* base, int off, const void* p) { std::memcpy(base + off, &p, 8); }

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 1000000;
  load_images();
  thread_setup();
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  uint64_t fails = 0;

  g_procVt[0xb0 / 8] = (void*)&o_proctarget;
  setPtr(g_cache, 0x50, g_graph);
  // processor queries
  patch_call(0x139e8e9, (void*)&o_nearend);
  for (uint64_t site : {0x13a0032, 0x13a0061, 0x13a053d, 0x139b04d}) patch_call(site, (void*)&o_tip);
  patch_call(0x13a100e, (void*)&o_ltime);
  patch_call(0x13a0519, (void*)&o_layerdone);
  patch_call(0x139adbd, (void*)&o_entity);
  patch_call(0x139adc5, (void*)&o_root);
  patch_call(0x139addb, (void*)&o_rootvel);
  using Q = MSABI uint8_t (*)(void*);
  using QW = MSABI uint8_t (*)(void*, uint8_t);
  using QT = MSABI float (*)(void*);
  auto intro = (Q)RVA(0x13a0090), approach = (Q)RVA(0x139e890), windowEnd = (Q)RVA(0x13a0fd0);
  auto canLaunch = (Q)RVA(0x13a0500);
  auto window = (QW)RVA(0x13a0000);
  auto ttt = (QT)RVA(0x139ab60);
  auto wallttt = (QT)RVA(0x13b20a0);
  g_procVt[0xa0 / 8] = (void*)ttt;
  {
    Rng r(11);
    uint64_t bad = 0, nIntro = 0, nWin = 0, nTime = 0, nDist = 0, nMoving = 0, nDrag = 0;
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunch p;
      randomProc(r, p);
      randomWorld(r, p);
      std::memcpy(g_proc, &p, sizeof p);
      setPtr(g_proc, 0, g_procVt);
      g_heroSlot = g_w.heroLive ? (void*)&g_w.hero : nullptr;
      setPtr(g_proc, 0x10, &g_heroSlot);
      setPtr(g_proc, 0xf0, g_cache);
      g_graph[0xa0] = g_w.a0, g_graph[0xa8] = g_w.a8;
      PortEngine e(g_w);
      e.p = &p;
      uint64_t f = 0;
      auto cmp = [&](const char* what, bool got, uint8_t want) {
        uint8_t g = got;
        f |= report_first(bad, what, i, &g, &want, 1);
      };
      cmp("0x13a0090 IntroGroup", IntroGroup(p), intro(g_proc));
      g_w.nearThr = e.nearThr = 0;
      cmp("0x139e890 ApproachDone", ApproachDone(p, e), approach(g_proc));
      f |= report_first(bad, "0x139e890 NearEnd threshold", i, &e.nearThr, &g_w.nearThr, 4);
      cmp("0x13a0000 Window(0)", Window(p, false, e), window(g_proc, 0));
      cmp("0x13a0000 Window(1)", Window(p, true, e), window(g_proc, 1));
      cmp("0x13a0fd0 WindowEnd", WindowEnd(p, e), windowEnd(g_proc));
      cmp("0x13a0500 CanLaunch", CanLaunch(p, e), canLaunch(g_proc));
      const float got = TimeToTarget(p, e), want = ttt(g_proc);
      f |= report_first(bad, "0x139ab60 TimeToTarget", i, &got, &want, 4);
      const float wallGot = WallTimeToTarget(p, e), wallWant = wallttt(g_proc);
      f |= report_first(bad, "0x13b20a0 WallTimeToTarget", i, &wallGot, &wallWant, 4);
      f |= report_first(bad, "processor unchanged", i, g_proc + 0x100, reinterpret_cast<uint8_t*>(&p) + 0x100,
                        sizeof p - 0x100);
      nIntro += IntroGroup(p);
      nWin += Window(p, true, e);
      const bool timed = p.Substate - 1u <= 1u;
      nTime += timed && want != 0.0f;
      nDist += !timed && want != 0.0f;
      nMoving += !timed && g_w.moving && want != 0.0f;
      nDrag += !timed && p.F4e8 && want != 0.0f;
      fails += f;
    }
    std::printf("query_oracle processor queries: %llu cases (%llu intro group, %llu window open, TimeToTarget %llu "
                "from clip times, %llu from distance, %llu moving targets, %llu with drag), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nIntro, (unsigned long long)nWin, (unsigned long long)nTime,
                (unsigned long long)nDist, (unsigned long long)nMoving, (unsigned long long)nDrag,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // UpdateMotion
  patch_call(0x13ab468, (void*)&o_resolve);
  patch_call(0x13ab74c, (void*)&o_stick);
  patch_call(0x13ab906, (void*)&o_pressed);
  patch_call(0x13ab9c6, (void*)&o_cfg);
  patch_call(0x13aba45, (void*)&o_release);
  patch_call(0x13abbea, (void*)&o_fadeobj);
  patch_call(0x13abb44, (void*)&o_tis);
  for (uint64_t site : {0x13aaeb1, 0x13aaf2d, 0x13aafc9}) patch_call(site, (void*)&o_owner);
  for (uint64_t site : {0x13aaef5, 0x13aaf71, 0x13ab00d}) patch_call(site, (void*)&o_sound);
  patch_call(0x13aafad, (void*)&o_resolve);
  patch_call(0x13ab072, (void*)&o_resolve);
  for (uint64_t site : {0x13ab118, 0x13ab172}) patch_call(site, (void*)&o_result);
  for (uint64_t site : {0x13ab22c, 0x13ab23d, 0x13ab24a, 0x13ab3bf}) patch_call(site, (void*)&stub_void);
  for (uint64_t site : {0x13ab2d1, 0x13ab396}) patch_call(site, (void*)&o_sweep);
  g_moverVt[0x80 / 8] = (void*)&o_movervel;
  g_cmVt[0xc0 / 8] = (void*)&o_shake;
  setPtr(g_cache, 0xf8, &g_mover);
  setPtr(g_cache, 0x108, &g_cm);
  setPtr(g_cache, 0x80, g_cfg);
  using UM = MSABI void (*)(void*, float);
  auto updateMotion = (UM)RVA(0x13ab400);
  {
    Rng r(12);
    uint64_t bad = 0, nStick = 0, nProbe = 0, nShake = 0, nRelease = 0, nFade = 0, nSlow = 0, nPress = 0, nSound = 0;
    const float k1e30 = __builtin_bit_cast(float, 0x7149f2cau);
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunch p;
      randomProc(r, p);
      if (r.chance(50)) p.Phase = r.chance(50) ? p.PhaseWindow : p.PhasePlanted;
      randomWorld(r, p);
      World& w = g_w;
      w.heroLive = r.chance(98);
      w.stickDir = r.chance(80) ? [&] { Vec3 u = r.unit(); return Vec3{u.x, 0.0f, u.z}; }() : r.v(1.0f);
      w.stickMag = r.chance(20) ? r.f(0.1f) : r.uni(0.0f, 1.0f);
      w.input = r.chance(95), w.pressed = r.chance(30);
      w.shakeId = (uint32_t)r.next() | 1, w.shake = r.next();
      w.fadeLive = r.chance(80);
      w.moverVel = r.chance(30) ? r.v(0.1f) : r.v(30.0f);
      w.tis = r.f(1.0f);
      w.nextHandle = 0x10000 + (uint32_t)(r.next() % 0x1000);
      std::memset(w.fade, 0, sizeof w.fade);

      ZipToPointLaunchLocal d;
      std::memset(&d, 0, sizeof d);
      d.UpHandle = (uint32_t)r.next() | 1;
      for (auto& h : d.ProbeHandle) h = (uint32_t)r.next() | 1;
      for (int k = 0; k < 8; k++) d.ProbeHeight[k] = float(k) + 2.0f;
      for (auto& x : d.PathDist) x = r.f(10.0f);
      d.WallDist = r.f(10.0f), d.LedgeHeight = r.f(10.0f), d.F1ac = r.f(10.0f);
      d.F1b0 = r.chance(50);
      d.DirToTarget = r.chance(50) ? Vec3{0, 0, 0} : r.unit();
      d.BaseExitDir = r.chance(30) ? Vec3{0, 0, 0} : r.unit();
      d.ExitDir = r.unit();
      d.Stick = r.f(1.0f);
      d.PressTimer = r.chance(60) ? k1e30 : r.f(1.0f);
      d.SlowTime = r.pos(2.0f), d.Time = r.pos(5.0f);
      d.MaxExitAngle = r.chance(10) ? r.f(90.0f) : r.uni(10.0f, 80.0f);
      d.F37c[0] = r.chance(50) ? 0 : (uint32_t)r.next();
      d.F37c[1] = bits(r.f(1.0f));
      d.F384 = r.chance(70) ? 0 : (uint32_t)r.next() % 3;
      d.F3a4 = (uint8_t)r.next();
      d.Flags3a5 = (uint8_t)r.next(), d.Flags3a7 = (uint8_t)r.next(), d.Flags3a8 = (uint8_t)r.next();
      d.Flags3aa = (uint8_t)r.next();
      d.TargetDistXZ = r.f(50.0f);
      put(g_cfg, 0x107c, w.shake);
      for (int k = 0; k < (int)sizeof g_tm; k++) g_tm[k] = (uint8_t)r.next();

      // original
      std::memcpy(g_proc, &p, sizeof p);
      setPtr(g_proc, 0, g_procVt);
      std::memcpy(g_drv, &d, sizeof d);
      g_heroSlot = w.heroLive ? (void*)&w.hero : nullptr;
      setPtr(g_drv, 0x10, &g_heroSlot);
      setPtr(g_drv, 0x110, g_tm);
      setPtr(g_drv, 0x128, g_cache);
      setPtr(g_cache, 0x68, w.input ? g_input : nullptr);
      alignas(16) uint8_t tm0[sizeof g_tm];
      std::memcpy(tm0, g_tm, sizeof g_tm);
      const float dt = r.chance(10) ? r.f(0.1f) : r.uni(0.001f, 0.05f);
      const uint32_t firstHandle = w.nextHandle;
      updateMotion(g_drv, dt);
      soundValues(w);

      // port
      ZipToPointLaunchLocal pd = d;
      std::memcpy(reinterpret_cast<uint8_t*>(&pd) + 0x10, g_drv + 0x10, 8);
      std::memcpy(reinterpret_cast<uint8_t*>(&pd) + 0x110, g_drv + 0x110, 8);
      std::memcpy(reinterpret_cast<uint8_t*>(&pd) + 0x128, g_drv + 0x128, 8);
      ZipToPointLaunch pp = p;
      PortEngine e(w);
      e.p = &pp;
      e.next = firstHandle;
      std::memset(e.fadeObj, 0, sizeof e.fadeObj);
      MotionInputs in{};
      const Mat4 H = e.HeroMatrix();
      in.HeroPos = {H.r[3].x, H.r[3].y, H.r[3].z};
      in.Dt = dt;
      in.StickDir = w.stickDir;
      in.StickMag = w.stickMag;
      in.Pressed = w.input && w.pressed;
      const MotionTm mt = UpdateMotion(pd, pp, in, e);
      std::memcpy(tm0 + 0xa56, &mt.A56, 1);
      std::memcpy(tm0 + 0x9c, &mt.F9c, 4);

      uint64_t f = 0;
      f |= report_first(bad, "UpdateMotion driver", i, &pd, g_drv, sizeof pd);
      f |= report_first(bad, "UpdateMotion processor", i, reinterpret_cast<uint8_t*>(&pp) + 8, g_proc + 8,
                        sizeof pp - 8);
      f |= report_first(bad, "UpdateMotion TM", i, tm0, g_tm, sizeof g_tm);
      f |= report_first(bad, "UpdateMotion fade object", i, e.fadeObj, w.fade, sizeof w.fade);
      if (e.log != w.log || e.sweeps != w.sweeps) {
        if (bad++ < 8) {
          std::printf("UpdateMotion case %llu: engine calls differ (%zu/%zu calls, %zu/%zu sweeps)\n",
                      (unsigned long long)i, e.log.size(), w.log.size(), e.sweeps.size(), w.sweeps.size());
          for (size_t k = 0; k < std::max(e.log.size(), w.log.size()); k++) {
            auto show = [](const std::vector<Ev>& l, size_t k) {
              if (k < l.size())
                std::printf(" %8llx %8llx %8llx", (unsigned long long)l[k].op, (unsigned long long)l[k].a,
                            (unsigned long long)l[k].b);
              else
                std::printf(" %26s", "-");
            };
            show(e.log, k);
            std::printf("  |");
            show(w.log, k);
            std::printf("\n");
          }
        }
        f = 1;
      }
      fails += f;
      const auto* want = reinterpret_cast<const ZipToPointLaunchLocal*>(g_drv);
      const bool stick = WindowPhase(p) && !(d.Flags3a7 & 0x40);
      nStick += stick && w.stickMag > 0.05f;
      nProbe += !w.sweeps.empty();
      nPress += d.PressTimer == k1e30 && want->PressTimer == 0.0f;
      nSlow += want->SlowTime != 0.0f && want->SlowTime != d.SlowTime;
      for (auto& ev : w.log) {
        nShake += ev.op == 0xc0;
        nRelease += ev.op == 0x1062330;
        nFade += ev.op == 0x2986730;
        nSound += ev.op == 0x2a3eea0;
      }
    }
    std::printf("query_oracle UpdateMotion 0x13ab400: %llu cases (%llu stick steers, %llu exit probes, %llu presses, "
                "%llu slow-time steps, %llu shake requests, %llu releases, %llu fades, %llu sounds), %llu mismatches "
                "-> %s\n",
                (unsigned long long)N, (unsigned long long)nStick, (unsigned long long)nProbe,
                (unsigned long long)nPress, (unsigned long long)nSlow, (unsigned long long)nShake,
                (unsigned long long)nRelease, (unsigned long long)nFade, (unsigned long long)nSound,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // Fly motion 0x13a2eb0
  patch_call(0x13a2fc6, (void*)&o_cliproot);
  patch_call(0x13a3107, (void*)&o_ltime);
  patch_call(0x13a3272, (void*)&o_move);
  using FM = MSABI void (*)(void*, float);
  auto flyRoot = (FM)RVA(0x13a2eb0);
  {
    Rng r(13);
    uint64_t bad = 0, nRise = 0, nDecay = 0, nUnscaled = 0, nNear = 0, nFwd = 0;
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunch p;
      randomProc(r, p);
      p.RootLift = r.chance(20) ? 0.0f : r.f(3.0f);
      p.F4b0 = r.f(1.5f);
      p.FaceTargetForward = r.chance(25);
      randomWorld(r, p);
      World& w = g_w;
      if (r.chance(15)) {
        const Vec3 o = r.v(0.3f);
        w.hero.r[3] = {p.Target[3][0] + o.x, p.Target[3][1] + p.RootLift + o.y, p.Target[3][2] + o.z, 1.0f};
      }
      if (r.chance(10)) w.tip = p.F4b0;
      const Vec3 vel = r.chance(10) ? Vec3{0, 0, 0} : r.v(15.0f);
      g_clipRoot = r.chance(10) ? r.v(0.001f) : r.v(25.0f);
      std::memcpy(g_graph + 0x54c, &vel, sizeof vel);

      std::memcpy(g_proc, &p, sizeof p);
      setPtr(g_proc, 0, g_procVt);
      g_heroSlot = w.heroLive ? (void*)&w.hero : nullptr;
      setPtr(g_proc, 0x10, &g_heroSlot);
      setPtr(g_proc, 0xf0, g_cache);
      g_moves = 0;
      const float dt = r.uni(0.001f, 0.05f);
      flyRoot(g_proc, dt);

      ZipToPointLaunch pp = p;
      PortEngine e(w);
      const FlightStep got = FlyRootPaced(pp, e.HeroMatrix(), vel, g_clipRoot, w.tip);
      uint64_t f = 0;
      if (g_moves != 1) {
        if (bad++ < 8) std::printf("0x13a2eb0 case %llu: %d moves\n", (unsigned long long)i, g_moves);
        f = 1;
      }
      f |= report_first(bad, "0x13a2eb0 Disp", i, &got.Disp, &g_moved.Disp, sizeof got.Disp);
      f |= report_first(bad, "0x13a2eb0 Facing", i, &got.Facing, &g_moved.Facing, sizeof got.Facing);
      f |= report_first(bad, "0x13a2eb0 processor", i, reinterpret_cast<uint8_t*>(&pp) + 0x100, g_proc + 0x100,
                        sizeof pp - 0x100);
      fails += f;
      const bool rise = !(w.tip >= p.F4b0);
      nRise += rise;
      nDecay += !rise && pp.RootLift != p.RootLift;
      const float rm = std::max(std::fabs(g_clipRoot.x), std::fabs(g_clipRoot.z));
      nUnscaled += !(rm > 0.0f && std::sqrt(g_clipRoot.x * g_clipRoot.x + g_clipRoot.z * g_clipRoot.z) >= 0.001f);
      const Mat4 H = e.HeroMatrix();
      const float ddx = p.Target[3][0] - H.r[3].x, ddy = p.Target[3][1] - (H.r[3].y - p.RootLift),
                  ddz = p.Target[3][2] - H.r[3].z;
      nNear += std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz) < 0.5f;
      nFwd += p.FaceTargetForward;
    }
    std::printf("query_oracle fly motion 0x13a2eb0: %llu cases (%llu rising, %llu decaying, %llu unscaled, %llu within "
                "0.5 m, %llu target forward), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nRise, (unsigned long long)nDecay,
                (unsigned long long)nUnscaled, (unsigned long long)nNear, (unsigned long long)nFwd,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // Fly motion before FlyMinT 0x13a29a0
  patch_call(0x13a2ce8, (void*)&o_move);
  auto flyTarget = (FM)RVA(0x13a29a0);
  {
    Rng r(14);
    uint64_t bad = 0, nOn = 0, nNear = 0, nStill = 0, nFwd = 0;
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunch p;
      randomProc(r, p);
      p.RootLift = r.chance(20) ? 0.0f : r.f(3.0f);
      p.FaceTargetForward = r.chance(25);
      randomWorld(r, p);
      World& w = g_w;
      const int near = r.chance(10) ? 2 : r.chance(15) ? 1 : 0;
      if (near == 2) {
        p.RootLift = 0.0f;
        w.hero.r[3] = {p.Target[3][0], p.Target[3][1], p.Target[3][2], 1.0f};
      } else if (near == 1) {
        const Vec3 o = r.v(0.3f);
        w.hero.r[3] = {p.Target[3][0] + o.x, p.Target[3][1] + p.RootLift + o.y, p.Target[3][2] + o.z, 1.0f};
      }
      const Vec3 vel = r.chance(10) ? Vec3{0, 0, 0} : r.v(15.0f);
      std::memcpy(g_graph + 0x54c, &vel, sizeof vel);

      std::memcpy(g_proc, &p, sizeof p);
      setPtr(g_proc, 0, g_procVt);
      g_heroSlot = w.heroLive ? (void*)&w.hero : nullptr;
      setPtr(g_proc, 0x10, &g_heroSlot);
      setPtr(g_proc, 0xf0, g_cache);
      g_moves = 0;
      flyTarget(g_proc, r.uni(0.001f, 0.05f));

      ZipToPointLaunch pp = p;
      PortEngine e(w);
      const FlightStep got = FlyToTarget(pp, e.HeroMatrix(), vel);
      uint64_t f = 0;
      if (g_moves != 1) {
        if (bad++ < 8) std::printf("0x13a29a0 case %llu: %d moves\n", (unsigned long long)i, g_moves);
        f = 1;
      }
      f |= report_first(bad, "0x13a29a0 Disp", i, &got.Disp, &g_moved.Disp, sizeof got.Disp);
      f |= report_first(bad, "0x13a29a0 Facing", i, &got.Facing, &g_moved.Facing, sizeof got.Facing);
      f |= report_first(bad, "0x13a29a0 processor", i, reinterpret_cast<uint8_t*>(&pp) + 0x100, g_proc + 0x100,
                        sizeof pp - 0x100);
      fails += f;
      const Mat4 H = e.HeroMatrix();
      const float ddx = p.Target[3][0] - H.r[3].x, ddy = p.Target[3][1] - (H.r[3].y - p.RootLift),
                  ddz = p.Target[3][2] - H.r[3].z, dd = ddx * ddx + ddy * ddy + ddz * ddz;
      nOn += dd < 1e-15f;
      nNear += std::sqrt(dd) < 0.5f;
      nStill += vel.x == 0.0f && vel.z == 0.0f;
      nFwd += p.FaceTargetForward;
    }
    std::printf("query_oracle fly motion 0x13a29a0: %llu cases (%llu on the target, %llu within 0.5 m, %llu with no "
                "XZ velocity, %llu target forward), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nOn, (unsigned long long)nNear, (unsigned long long)nStill,
                (unsigned long long)nFwd, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // WebLines vf36 0x139cf50 with the real vf37 0x1399030, vf38 0x1399040 and vf39 0x1399070
  patch_call(0x139cf84, (void*)&o_webtip);
  patch_call(0x139cfc8, (void*)&o_rsvobj);
  patch_call(0x139cfdd, (void*)&o_rsvpos);
  patch_call(0x139cfed, (void*)&o_rsvweight);
  patch_call(0x139d07e, (void*)&o_asset);
  for (uint64_t site : {0x139d11f, 0x139d155}) patch_call(site, (void*)&o_acquire);
  for (uint64_t site : {0x139d18c, 0x139d1d3}) patch_call(site, (void*)&o_farjoint);
  for (uint64_t site : {0x139d1b1, 0x139d1f8}) patch_call(site, (void*)&o_farentity);
  patch_call(0x139d249, (void*)&o_reldelayed);
  for (uint64_t site : {0x139d256, 0x139d26b}) patch_call(site, (void*)&o_relhandle);
  g_procVt[0x128 / 8] = (void*)RVA(0x1399030);
  g_procVt[0x130 / 8] = (void*)RVA(0x1399040);
  g_procVt[0x138 / 8] = (void*)RVA(0x1399070);
  // The asset table: record = [0x9f0c560] + index * [0x9f0c568]; the rope config type descriptor [0x9c3fef8].
  *(uint64_t*)RVA(0x9f0c568) = sizeof g_assetRec;
  *(uint64_t*)RVA(0x9f0c560) = (uint64_t)g_assetRec - g_assetIdx * sizeof g_assetRec;
  setPtr(g_assetRec, 0x30, &g_assetObj);
  g_assetVt[0x8 / 8] = (void*)&o_assettype;
  g_assetVt[0x40 / 8] = (void*)&o_assetisa;
  put(g_typeDesc, 8, kRopeType);
  *(void**)RVA(0x9c3fef8) = g_typeDesc;
  using WL = MSABI void (*)(void*, uint8_t);
  auto webLines = (WL)RVA(0x139cf50);
  {
    Rng r(15);
    uint64_t bad = 0, nOff = 0, nAcquire = 0, nFar = 0, nRelease = 0, nDelayed = 0, nAsset = 0;
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunch p;
      randomProc(r, p);
      WebWorld& w = g_web;
      p.WebLinesOn = r.chance(90);
      p.HeroComp1c = r.chance(30) ? 0 : (uint32_t)r.next();
      p.TargetHandle = (uint32_t)r.next();
      p.EventClip = r.chance(60) ? p.Phase : kPhases[r.next() % 6];
      p.RangeClip = r.chance(60) ? p.Phase : kPhases[r.next() % 6];
      w.tip = r.f(1.0f);
      p.EventTime = r.chance(10) ? w.tip : r.chance(10) ? 1e30f : r.f(1.0f);
      p.RangeTime = r.chance(10) ? w.tip : r.chance(10) ? 1e30f : r.f(1.0f);
      p.EventMode = (uint8_t)(r.next() % 5);
      const uint64_t ref = r.chance(60) ? r.next() | 1ull << 63 : r.chance(50) ? 0 : r.next() >> 1;
      std::memcpy(p.EventData, &ref, sizeof ref);
      for (uint32_t& h : p.Lines) h = r.chance(50) ? 0 : (uint32_t)r.next();
      w.ropes = r.chance(85), w.reserve = r.chance(50), w.asset = (int)(r.next() % 5);
      w.got[0] = r.chance(80), w.got[1] = r.chance(80);
      const bool stop = r.chance(25);

      std::memcpy(g_proc, &p, sizeof p);
      setPtr(g_proc, 0, g_procVt);
      setPtr(g_proc, 0xf0, g_cache);
      setPtr(g_cache, 0x2e8, w.ropes ? g_ropes : nullptr);
      w.log.clear(), w.acquires = 0, w.next = 0;
      webLines(g_proc, stop);

      ZipToPointLaunch pp = p;
      w.acquires = 0, w.next = 0;
      PortWeb e(w, pp);
      WebLines(pp, stop, e);
      uint64_t f = report_first(bad, "0x139cf50 processor", i, reinterpret_cast<uint8_t*>(&pp) + 0x100,
                                g_proc + 0x100, sizeof pp - 0x100);
      if (e.log != w.log) {
        if (bad++ < 8) {
          std::printf("0x139cf50 case %llu: engine calls differ (%zu/%zu)\n", (unsigned long long)i, e.log.size(),
                      w.log.size());
          for (size_t k = 0; k < std::max(e.log.size(), w.log.size()); k++) {
            auto show = [](const std::vector<Ev>& l, size_t k) {
              if (k < l.size())
                std::printf(" %8llx %16llx %16llx", (unsigned long long)l[k].op, (unsigned long long)l[k].a,
                            (unsigned long long)l[k].b);
              else
                std::printf(" %42s", "-");
            };
            show(e.log, k);
            std::printf("  |");
            show(w.log, k);
            std::printf("\n");
          }
        }
        f = 1;
      }
      fails += f;
      nOff += !p.WebLinesOn;
      for (const Ev& ev : w.log) {
        nAcquire += ev.op == 0xaac7a0;
        nFar += ev.op == 0xab5290;
        nRelease += ev.op == 0xab25e0;
        nDelayed += ev.op == 0x10ebec0;
        nAsset += ev.op == 0x3093c20;
      }
    }
    std::printf("query_oracle web lines 0x139cf50: %llu cases (%llu off; calls: %llu acquire, %llu far end, %llu "
                "release, %llu delayed release, %llu asset lookups), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nOff, (unsigned long long)nAcquire,
                (unsigned long long)nFar, (unsigned long long)nRelease, (unsigned long long)nDelayed,
                (unsigned long long)nAsset, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
