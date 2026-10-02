// Oracle test of port/launch/driver.cpp: runs the original point launch driver path clear test 0x13a9b50 (with
// its real vf+0xd0 0x13a8810, or HeroStateZipToWallLocal's 0x13b39b0 in half the cases, AimSample 0x10bf850,
// EngineAtan2 and SlerpDir), the exit probe 0x13ab030, the aim offsets 0x13a8810 and 0x13b39b0, and OnExit
// 0x13a6ba0 from
// Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on the same
// random states, and compares the sweeps and the driver. Patched: the processor resolve and its vf+0xb0, the
// target entity lookup, the LedgePath closest point and tangent, collision results, the request setup and the
// sweeps;
// they read one fake world that the port's BatchQueries also reads. OnExit runs with every callee except
// LinearStep patched to a recorder; the port's ExitFx logs the engine calls its comments describe, and the two
// logs, the driver, the camera manager and the tracker are compared. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_driver.h"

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
  // Mostly ordinary values, with zeros, signed zeros, exact small integers and denormals mixed in.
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
    Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return {0, 1, 0};
    return {d.x / l, d.y / l, d.z / l};
  }
};

uint64_t report_first(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8) {
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, (const uint8_t*)got + o, 4);
      std::memcpy(&b, (const uint8_t*)want + o, 4);
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  }
  return 1;
}

// ---- fake world ----------------------------------------------------------------------------------------

struct SweepRec {
  bool issued;
  Vec3 from, to;
  float radius;
  uint32_t handle;
};

struct World {
  Mat4 target;
  bool hasEnt, hasPath;
  ledge::CurveXform path;
  float t;
  Vec3 tangent, closestP;
  SweepRec sweep;
  uint32_t nextHandle = 0x10000;
} g_w;

struct FakeProc {
  void** vt;
};
struct FakeEnt {
  ledge::CurveXform* path;
};
void* g_procVt[0x40];
void* g_drvVt[0x40];
FakeProc g_proc{g_procVt};
FakeEnt g_ent;

MSABI Mat4* o_proctarget(FakeProc*, Mat4* out) {
  *out = g_w.target;
  return out;
}
MSABI FakeProc* o_resolve(const uint32_t*) { return &g_proc; }
MSABI FakeEnt* o_entity(const uint32_t*) {
  if (!g_w.hasEnt) return nullptr;
  g_ent.path = g_w.hasPath ? &g_w.path : nullptr;
  return &g_ent;
}
MSABI Vec3* o_closest(ledge::CurveXform*, Vec3* out, const Vec3* p, float* t, float*, int) {
  g_w.closestP = *p;
  *t = g_w.t;
  *out = {0.0f, 0.0f, 0.0f};
  return out;
}
MSABI Vec3* o_tangent(void*, Vec3* out, float t) {
  if (__builtin_bit_cast(uint32_t, t) != __builtin_bit_cast(uint32_t, g_w.t)) {
    std::fprintf(stderr, "tangent t mismatch\n");
    std::abort();
  }
  *out = g_w.tangent;
  return out;
}
MSABI uint32_t* o_sweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t,
                        const char*) {
  g_w.sweep = {true, *from, *to, radius, ++g_w.nextHandle};
  *out = g_w.nextHandle;
  return out;
}

// Exit probe results: per handle value a hit position or none.
struct ProbeWorld {
  uint32_t handles[9];
  bool hit[9];
  Vec3 pos[9];
  std::vector<SweepRec> sweeps;
  int find(uint32_t h) const {
    for (int k = 0; k < 9; k++)
      if (handles[k] == h) return k;
    return -1;
  }
} g_p;

MSABI const Vec3* o_result(uint32_t* h) {
  int k = g_p.find(*h);
  *h = 0xffff;
  return k >= 0 && g_p.hit[k] ? &g_p.pos[k] : nullptr;
}
MSABI const Vec3* o_hitpos(const Vec3* r, uint32_t) { return r; }
MSABI uint32_t* o_probesweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t,
                             const char*) {
  g_p.sweeps.push_back({true, *from, *to, radius, ++g_w.nextHandle});
  *out = g_w.nextHandle;
  return out;
}

struct PortProbe final : ProbeQueries {
  std::vector<SweepRec> sweeps;
  uint32_t next;
  Mat4 ProcTarget() override { return g_w.target; }
  bool HitPos(uint32_t h, Vec3* pos) override {
    int k = g_p.find(h);
    if (k < 0 || !g_p.hit[k]) return false;
    *pos = g_p.pos[k];
    return true;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    sweeps.push_back({true, from, to, radius, ++next});
    return next;
  }
};

struct PortWorld final : BatchQueries {
  SweepRec sweep{};
  Vec3 closestP{};
  Mat4 Hero() override { std::abort(); }
  uint32_t DodgeSphere(const Vec3&, float) override { std::abort(); }
  bool ProcFlying() override { std::abort(); }
  bool Window0() override { std::abort(); }
  Mat4 ProcTarget() override { return g_w.target; }
  Vec3 MoverVelocity() override { std::abort(); }
  const ledge::CurveXform* TargetPath() override { return g_w.hasEnt && g_w.hasPath ? &g_w.path : nullptr; }
  float PathClosestT(const ledge::CurveXform&, const Vec3& p) override {
    closestP = p;
    return g_w.t;
  }
  Vec3 PathTangent(const ledge::CurveXform&, float) override { return g_w.tangent; }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    sweep = {true, from, to, radius, g_w.nextHandle};
    return g_w.nextHandle;
  }
  void EntityMatrices(ZipToPointLaunchLocal&) override { std::abort(); }
  void DepthOfField(bool, float) override { std::abort(); }
};

// ---- OnExit ---------------------------------------------------------------------------------------------

struct Ev {
  uint64_t op, a, b;
  bool operator==(const Ev&) const = default;
};
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

struct ExitState {
  bool has300, has60, has68, has80, hasA0, has100, hasCm, has180, has188, has248, hasTracker;
  bool hasEnt, hasComp, flag11;
  void* next;
  alignas(16) uint8_t cm[0x1300], tracker[0x800], ent[0x100], cfgT[0x2000], cfgP[0x100], sound[0x150];
};
struct ExitWorld : ExitState {
  std::vector<Ev> log;
} g_x;

alignas(16) uint8_t g_cache[0x400];
void* g_vt300[0x20];
void* g_vt60[0x20];
void* g_vtCm[0x40];
struct VObj {
  void** vt;
} g_obj300{g_vt300}, g_obj60{g_vt60};
uint8_t g_plain[64], g_hero[64];

void elog(uint64_t op, uint64_t a = 0, uint64_t b = 0) { g_x.log.push_back({op, a, b}); }
uint64_t cmoff(void* p) { return (uint8_t*)p - g_x.cm; }

MSABI void o_base(void*, void* next) { elog(0x119f330, (uint64_t)next); }
MSABI void o_v300(void*, int e, float x2) { elog(0x300058, e, bits(x2)); }
MSABI void o_f73880(void* p) { elog(0xf73880, cmoff(p)); }
MSABI void o_f73920(void* p) { elog(0xf73920, cmoff(p)); }
MSABI void o_f714b0(void* p) { elog(0xf714b0, cmoff(p)); }
MSABI void o_f71630(void* p) { elog(0xf71630, cmoff(p)); }
MSABI void o_1062330(void* cm, uint32_t fx, float x2) { elog(0x1062330, fx, bits(x2) | uint64_t(cm == g_x.cm) << 32); }
MSABI void o_f329e0(void* t, float x1) { elog(0xf329e0, bits(x1), t == g_x.tracker); }
MSABI void o_f32d20(void* t, float x1) { elog(0xf32d20, bits(x1), t == g_x.tracker); }
MSABI void o_f7bfc0(void* p, int e) { elog(0xf7bfc0, cmoff(p), e); }
MSABI void o_f7e040(void* p) { elog(0xf7e040, cmoff(p)); }
MSABI void o_105c380(void* cm, int e, uint8_t f) { elog(0x105c380, e | uint64_t(cm == g_x.cm) << 32, f); }
MSABI void o_105c260(void* cm, int e, uint8_t f) { elog(0x105c260, e | uint64_t(cm == g_x.cm) << 32, f); }
MSABI uint8_t o_29bd730(uint32_t* h) {
  elog(0x29bd730, *h);
  *h = 0;
  return 1;
}
MSABI void o_144c5b0(void* hero) { elog(0x144c5b0, hero == g_hero); }
MSABI void o_v60(void*, int e, int f) { elog(0x60058, e, f); }
MSABI void o_f017b0(void* o) { elog(0xf017b0, o == g_plain + 0xa); }
MSABI void o_f32fd0(void* t, int e) { elog(0xf32fd0, e, t == g_x.tracker); }
uint32_t g_owner;
MSABI uint32_t* o_owner(void*, uint32_t* out) {
  g_owner = 0x1234;
  *out = g_owner;
  return &g_owner;
}
MSABI void* o_sound(void* sys, uint32_t hash, uint32_t owner, uint32_t* r9, int a5, uint8_t, uint64_t, int,
                    uint8_t a9) {
  elog(0x2a3eea0, hash, uint64_t(r9 != nullptr) | uint64_t(a5) << 1 | uint64_t(a9) << 2 |
                            uint64_t(owner == 0x1234 && sys == (void*)RVA(0xbb51c20)) << 8);
  std::memset(g_x.sound, 0, sizeof g_x.sound);
  return g_x.sound;
}
MSABI void o_f33110(void*, float a, float b) { elog(0xf33110, bits(a), bits(b)); }
MSABI void o_f33280(void*, float a, float b) { elog(0xf33280, bits(a), bits(b)); }
MSABI void o_f332d0(void*, float a) { elog(0xf332d0, bits(a)); }
MSABI void o_f32890(void*, float a) { elog(0xf32890, bits(a)); }
MSABI void o_f32450(void*, float a, float b) { elog(0xf32450, bits(a), bits(b)); }
MSABI void o_10bfb90(void* o, float a) { elog(0x10bfb90, bits(a), o == g_plain + 0x24); }
MSABI void o_1056b90(void* o, uint32_t h, float x2, uint32_t r9, uint8_t a5) {
  elog(0x1056b90, h, bits(x2) | uint64_t(r9 | a5) << 32 | uint64_t(o == g_plain + 0x6) << 40);
}
MSABI void* o_28a8970(const uint32_t*) {
  uint32_t v;
  uint64_t f;
  std::memcpy(&v, g_x.sound + 0x138, 4);
  std::memcpy(&f, g_x.sound + 8, 8);
  elog(0x28a8970, v, f);
  return g_x.hasEnt ? g_x.ent : nullptr;
}
MSABI uint64_t o_28a5390(void*) { return 0x55; }
MSABI void* o_comp(void*, void* type) {
  uint32_t id;
  uint64_t f;
  std::memcpy(&id, g_x.sound + 0x148, 4);
  std::memcpy(&f, g_x.sound + 8, 8);
  elog(0x29bd860, id | uint64_t(type == (void*)RVA(0xb1f8b70)) << 32, f);
  return g_x.hasComp ? g_plain + 1 : nullptr;
}
MSABI uint8_t o_f9b220(void*, int e) {
  elog(0xf9b220, e);
  return g_x.flag11;
}
MSABI void o_3533d80(void* o, float a) { elog(0x3533d80, bits(a), o == g_plain + 0x10); }
MSABI void* o_cfgT(void*) { return g_x.cfgT; }
MSABI void o_10f1ed0(void* o, float a, int k, const char*) { elog(0x10f1ed0, bits(a), k | uint64_t(o == g_plain + 0x18) << 32); }
MSABI void o_10ece70(void* o, float a, uint8_t k, const char*) { elog(0x10ece70, bits(a), k | uint64_t(o == g_plain + 0x17) << 32); }
MSABI void* o_cfgP(void*) { return g_x.cfgP; }
MSABI void o_shake(void*, uint32_t* owner, uint64_t shake, const char*, uint8_t a4, uint8_t a5) {
  elog(0x1080c0, shake, *owner | uint64_t(a4 | a5) << 32);
}

void set_ptr(int off, void* p) { std::memcpy(g_cache + off, &p, 8); }

struct PortExit final : ExitFx {
  ExitWorld& w;
  uint64_t nextRaw;
  explicit PortExit(ExitWorld& world, uint64_t next) : w(world), nextRaw(next) {}
  void log(uint64_t op, uint64_t a = 0, uint64_t b = 0) { w.log.push_back({op, a, b}); }
  void BaseExit() override { log(0x119f330, nextRaw); }
  void EndDepthOfField() override {
    if (w.has300) log(0x300058, 7, bits(-1.0f));
  }
  bool CameraManager() override { return w.hasCm; }
  void ResetCameraManager(uint32_t fx) override {
    w.cm[0x1261] = 1;
    log(0xf73880, 0xc98), log(0xf73920, 0xc98), log(0xf714b0, 0x868), log(0xf71630, 0x868);
    std::memset(w.cm + 0x830, 0, 12);
    log(0x1062330, fx, bits(0.25f) | 1ull << 32);
    w.cm[0xd0] &= 0x5f;
  }
  uint32_t CameraMode() override {
    uint32_t m;
    std::memcpy(&m, w.cm + 0x790, 4);
    return m;
  }
  void TrackerPerch() override {
    if (w.hasTracker) log(0xf329e0, bits(0.1f), 1), log(0xf32d20, bits(0.66f), 1);
  }
  void CameraF7bfc0() override { log(0xf7bfc0, 0x3a8, 1); }
  void CameraF7e040() override { log(0xf7e040, 0x3a8); }
  void CameraSet80() override {
    const uint32_t a = 1, b = 2;
    std::memcpy(w.cm + 0x80, &a, 4);
    std::memcpy(w.cm + 0x84, &b, 4);
  }
  uint32_t CameraTarget(int i) override {
    uint32_t h;
    std::memcpy(&h, w.cm + (i ? 0x238 : 0x220), 4);
    return h;
  }
  void ReleaseCameraTarget(int i) override { log(i ? 0x105c260 : 0x105c380, 1ull << 32, 1); }
  void DestroyEntity(uint32_t h) override { log(0x29bd730, h); }
  void HeroF144c5b0() override { log(0x144c5b0, 1); }
  void Obj60() override {
    if (w.has60) log(0x60058, 0x26, 2);
  }
  void ObjA0() override {
    if (w.hasA0) log(0xf017b0, 1);
  }
  void ResetTracker() override {
    if (!w.hasTracker) return;
    log(0xf32fd0, 0, 1);
    w.tracker[0x76e] &= 0xef;
  }
  void Sound(uint32_t hash) override { log(0x2a3eea0, hash, (hash == 0x2649effe ? 3 : 4) | 0x100); }
  void TrackerLaunch(float stick, float power) override {
    if (!w.hasTracker) return;
    log(0xf33110, bits(1.0f), bits(1.0f));
    log(0xf33280, bits(-1.0f), bits(1.0f));
    log(0xf332d0, bits(1.0f));
    log(0xf32890, bits(1.0f));
    log(0xf32450, bits(stick), bits(power));
  }
  void PerchLockDelay(float v) override {
    if (w.has248) log(0x10bfb90, bits(v), 1);
  }
  void ConsumeJump() override {
    if (w.has68) log(0x1056b90, 0xd69724b0, 1ull << 40);
  }
  bool LaunchSound(uint32_t boostFx) override {
    Sound(0x66e6ec03);
    log(0x28a8970, boostFx, 0x200);
    if (!w.hasEnt) return false;
    uint16_t w8;
    uint32_t wc;
    std::memcpy(&w8, w.ent + 8, 2);
    std::memcpy(&wc, w.ent + 0xc, 4);
    log(0x29bd860, ((w8 & 0x7ffu) << 20 | (wc & 0xfffff)) | 1ull << 32, 0xe00);
    if (!w.hasComp) return false;
    log(0xf9b220, 0x11);
    return w.flag11;
  }
  void Focus(float v) override {
    if (w.has100) log(0x3533d80, bits(v), 1);
  }
  const uint8_t* TraversalConfig() override { return w.has188 && w.has80 ? w.cfgT : nullptr; }
  void RumbleA(float v) override { log(0x10f1ed0, bits(v), 0xa | 1ull << 32); }
  void RumbleB(float v) override {
    if (w.has180) log(0x10ece70, bits(v), 0x1a | 1ull << 32);
  }
  const uint8_t* PointLaunchConfig() override { return w.hasCm && w.has80 ? w.cfgP : nullptr; }
  void CameraShake(uint64_t shake) override { log(0x1080c0, shake, 0x1234); }
};

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  uint64_t fails = 0;

  using AimOff = MSABI Vec3* (*)(void*, Vec3*, const Vec3*, const Vec3*);
  auto aimOff = (AimOff)RVA(0x13a8810);
  {
    Rng r(1);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N * 10; i++) {
      Vec3 d = r.v(r.chance(20) ? 0.01f : 30.0f), s{0.0f, 0.0f, 0.0f};
      if (r.chance(70)) {
        Vec3 u = r.unit();
        s = r.chance(70) ? Vec3{u.x, 0.0f, u.z} : r.v(1.0f);
      }
      if (r.chance(30)) {
        Vec3 n{-d.z, 0.0f, d.x};
        float l = __builtin_sqrtf(n.x * n.x + n.z * n.z);
        if (l > 0) s = {n.x / l + r.uni(-0.1f, 0.1f), 0.0f, n.z / l + r.uni(-0.1f, 0.1f)};
      }
      Vec3 want, got = AimOffset(d, s);
      aimOff(nullptr, &want, &d, &s);
      fails += report_first(bad, "AimOffset", i, &got, &want, 12);
    }
    std::printf("driver_oracle AimOffset 0x13a8810: %llu cases, %llu mismatches -> %s\n",
                (unsigned long long)(N * 10), (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  using WallOff = MSABI Vec3* (*)(void*, Vec3*);
  auto wallOff = (WallOff)RVA(0x13b39b0);
  {
    Rng r(11);
    uint64_t bad = 0;
    alignas(16) static uint8_t raw[0x410];
    for (uint64_t i = 0; i < N * 10; i++) {
      for (auto& b : raw) b = (uint8_t)r.next();
      ZipToPointLaunchLocal d;
      std::memcpy(&d, raw, sizeof d);
      for (int k = 0; k < 3; k++) {
        Vec3 u = r.chance(10) ? r.v(5.0f) : r.unit();
        d.TargetWorld.r[k] = {u.x, u.y, u.z, 0.0f};
      }
      std::memcpy(raw, &d, sizeof d);
      const Vec3 wall = r.chance(10) ? r.v(1000.0f) : r.unit();
      std::memcpy(raw + 0x3b4, &wall, sizeof wall);
      Vec3 want, got = WallAimOffset(d, wall);
      wallOff(raw, &want);
      fails += report_first(bad, "WallAimOffset", i, &got, &want, 12);
    }
    std::printf("driver_oracle WallAimOffset 0x13b39b0: %llu cases, %llu mismatches -> %s\n",
                (unsigned long long)(N * 10), (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  patch_call(0x13a9bbb, (void*)&o_resolve);
  patch_call(0x13a9d14, (void*)&o_entity);
  patch_call(0x13a9d70, (void*)&o_closest);
  patch_call(0x13a9d88, (void*)&o_tangent);
  for (uint64_t site : {0x13aa247, 0x13aa257, 0x13aa263, 0x13aa2bd}) patch_call(site, (void*)&stub_void);
  patch_call(0x13aa2aa, (void*)&o_sweep);
  g_procVt[0xb0 / 8] = (void*)&o_proctarget;
  g_drvVt[0xd0 / 8] = (void*)RVA(0x13a8810);
  using Path = MSABI void (*)(void*, const Vec3*, uint32_t);
  auto path = (Path)RVA(0x13a9b50);
  {
    Rng r(2);
    uint64_t bad = 0, nSweep = 0, nSide = 0, nAbove = 0, nWall = 0;
    alignas(16) static uint8_t raw[0x410];
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunchLocal d;
      for (auto& b : d.base) b = (uint8_t)r.next();
      std::memset(reinterpret_cast<uint8_t*>(&d) + sizeof d.base, 0, sizeof d - sizeof d.base);
      d.F334 = r.chance(30) ? 0.0f : r.uni(0.0f, 4.0f);
      d.Time = r.chance(30) ? r.uni(0.0f, 0.4f) : r.uni(0.0f, 2.0f);
      d.Flags3a6 = (uint8_t)r.next();
      d.TargetId = (uint32_t)r.next();
      for (auto& h : d.PathHandle) h = 0xffff;
      const Vec3 p = r.v(200.0f);
      const float range = r.chance(10) ? r.uni(0.0f, 4.0f) : r.uni(2.0f, 40.0f);
      Vec3 dir = r.unit();
      if (r.chance(30)) dir.y = __builtin_fabsf(dir.y);
      Mat4 T{};
      Vec3 x = r.unit(), z = r.unit();
      T.r[0] = {x.x, x.y, x.z, 0.0f};
      T.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
      T.r[2] = {z.x, z.y, z.z, 0.0f};
      T.r[3] = {p.x + dir.x * range, p.y + dir.y * range, p.z + dir.z * range, 1.0f};
      g_w.target = T;
      g_w.hasEnt = r.chance(80);
      g_w.hasPath = r.chance(90);
      std::memset(&g_w.path, 0, sizeof g_w.path);
      for (int k = 0; k < 3; k++) {
        Vec3 u = r.unit();
        g_w.path.m.r[k] = {u.x, u.y, u.z, 0.0f};
      }
      g_w.path.m.r[3] = {p.x, p.y, p.z, 1.0f};
      g_w.path.f5c = (r.chance(80) ? 4u : (uint32_t)(r.next() % 8)) << 24 | (uint32_t)(r.next() & 0xffffff);
      g_w.t = r.uni(0.0f, 1.0f);
      g_w.tangent = r.chance(5) ? Vec3{0.0f, 1.0f, 0.0f} : r.unit();
      g_w.sweep = {};
      const bool onWall = r.chance(50);
      Vec3 wall{};
      if (onWall) {
        for (int k = 0; k < 3; k++) {
          Vec3 u = r.unit();
          d.TargetWorld.r[k] = {u.x, u.y, u.z, 0.0f};
        }
        wall = r.unit();
      }
      g_drvVt[0xd0 / 8] = (void*)RVA(onWall ? 0x13b39b0 : 0x13a8810);

      std::memcpy(raw, &d, sizeof d);
      std::memcpy(raw + 0x3b4, &wall, sizeof wall);
      void* vt = g_drvVt;
      std::memcpy(raw, &vt, 8);
      path(raw, &p, (uint32_t)(i % 3));

      ZipToPointLaunchLocal got = d;
      PortWorld q;
      PathClear(got, p, int(i % 3), q, onWall ? &wall : nullptr);
      nWall += onWall && g_w.sweep.issued;
      std::memcpy(raw, &d, 8);

      const bool side = g_w.hasEnt && g_w.hasPath && (g_w.path.f5c >> 24) == 4 && (d.Flags3a6 & 4);
      nSide += side && g_w.sweep.issued;
      nAbove += g_w.sweep.issued && dir.y > 0;
      nSweep += g_w.sweep.issued;
      uint64_t f = 0;
      if (q.sweep.issued != g_w.sweep.issued) {
        if (bad < 8) std::printf("PathClear case %llu: sweep issued %d want %d\n", (unsigned long long)i,
                                 q.sweep.issued, g_w.sweep.issued);
        f = 1;
      } else if (g_w.sweep.issued) {
        f |= report_first(bad, "PathClear sweep", i, &q.sweep.from, &g_w.sweep.from, 28);
        if (side) f |= report_first(bad, "PathClear closest query", i, &q.closestP, &g_w.closestP, 12);
      }
      f |= report_first(bad, "PathClear driver", i, &got, raw, sizeof got);
      bad += f && !bad;
      fails += f;
    }
    std::printf("driver_oracle PathClear 0x13a9b50: %llu cases (%llu sweeps, %llu with the path side, %llu toward "
                "a higher target, %llu with ZipToWall's aim offset), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nSweep, (unsigned long long)nSide,
                (unsigned long long)nAbove, (unsigned long long)nWall, (unsigned long long)fails,
                fails ? "FAIL" : "PASS");
  }

  patch_call(0x13ab072, (void*)&o_resolve);
  for (uint64_t site : {0x13ab118, 0x13ab172}) patch_call(site, (void*)&o_result);
  for (uint64_t site : {0x13ab127, 0x13ab185}) patch_call(site, (void*)&o_hitpos);
  for (uint64_t site : {0x13ab22c, 0x13ab23d, 0x13ab24a, 0x13ab3bf}) patch_call(site, (void*)&stub_void);
  for (uint64_t site : {0x13ab2d1, 0x13ab396}) patch_call(site, (void*)&o_probesweep);
  using Probe = MSABI void (*)(void*);
  auto probe = (Probe)RVA(0x13ab030);
  {
    Rng r(3);
    uint64_t bad = 0, nPending = 0, nWall = 0, nLedge = 0;
    alignas(16) static uint8_t raw[0x3b0];
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunchLocal d;
      std::memset(&d, 0, sizeof d);
      for (auto& b : d.base) b = (uint8_t)r.next();
      d.F1b0 = r.chance(80);
      const bool exact = r.chance(20);
      Vec3 p = r.v(200.0f);
      if (exact) p.y = float(int(r.next() % 64));
      Mat4 T{};
      T.r[3] = {p.x, p.y, p.z, 1.0f};
      g_w.target = T;
      Vec3 e = r.unit();
      d.ExitDir = r.chance(70) ? Vec3{e.x, 0.0f, e.z} : e;
      const float ceiling = exact ? float(2 + int(r.next() % 8)) : r.chance(30) ? r.uni(0.0f, 12.0f) : 25.0f;
      const int wallTop = int(r.next() % 10);
      for (int k = 0; k < 9; k++) {
        g_p.handles[k] = (uint32_t)r.next() | 1;
        if (k == 0) {
          g_p.hit[k] = ceiling < 21.0f && r.chance(90);
          g_p.pos[k] = {p.x + r.uni(-0.3f, 0.3f), p.y + ceiling, p.z + r.uni(-0.3f, 0.3f)};
          if (exact) g_p.hit[k] = true;
        } else {
          g_p.hit[k] = r.chance(5) ? !(k - 1 < wallTop) : k - 1 < wallTop;
          float dd = r.uni(0.0f, 16.0f);
          g_p.pos[k] = {p.x + d.ExitDir.x * dd + r.f(0.5f), p.y + 2.0f + float(k - 1), p.z + d.ExitDir.z * dd};
        }
      }
      d.UpHandle = g_p.handles[0];
      for (int k = 0; k < 8; k++) {
        d.ProbeHandle[k] = g_p.handles[k + 1];
        d.ProbeHeight[k] = r.chance(90) ? float(k) + 2.0f : r.uni(0.0f, 12.0f);
      }
      for (auto& x : d.PathDist) x = r.f(10.0f);
      d.WallDist = r.f(10.0f), d.LedgeHeight = r.f(10.0f), d.F1ac = r.f(10.0f);
      g_p.sweeps.clear();
      const uint32_t first = g_w.nextHandle;

      std::memcpy(raw, &d, sizeof d);
      probe(raw);
      ZipToPointLaunchLocal got = d;
      PortProbe q;
      q.next = first;
      ExitProbe(got, q);

      nPending += d.F1b0;
      auto* want = reinterpret_cast<ZipToPointLaunchLocal*>(raw);
      nWall += d.F1b0 && want->WallDist < 1e29f;
      nLedge += d.F1b0 && want->LedgeHeight > 0.0f && want->LedgeHeight < 1e29f;
      uint64_t f = 0;
      if (q.sweeps.size() != g_p.sweeps.size()) {
        if (bad < 8) std::printf("ExitProbe case %llu: %zu sweeps want %zu\n", (unsigned long long)i, q.sweeps.size(),
                                 g_p.sweeps.size());
        f = 1;
      } else {
        for (size_t k = 0; k < q.sweeps.size(); k++)
          f |= report_first(bad, "ExitProbe sweep", i, &q.sweeps[k].from, &g_p.sweeps[k].from, 28);
      }
      f |= report_first(bad, "ExitProbe driver", i, &got, raw, sizeof got);
      bad += f && !bad;
      fails += f;
    }
    std::printf("driver_oracle ExitProbe 0x13ab030: %llu cases (%llu reading results, %llu with a wall, %llu with "
                "a ledge), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nPending, (unsigned long long)nWall,
                (unsigned long long)nLedge, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  patch_call(0x13a6bcb, (void*)&o_base);
  patch_call(0x13a6c2b, (void*)&o_f73880);
  patch_call(0x13a6c37, (void*)&o_f73920);
  patch_call(0x13a6c43, (void*)&o_f714b0);
  patch_call(0x13a6c4f, (void*)&o_f71630);
  patch_call(0x13a6c70, (void*)&o_1062330);
  patch_call(0x13a6cac, (void*)&o_f329e0);
  patch_call(0x13a6cbc, (void*)&o_f32d20);
  patch_call(0x13a6ccd, (void*)&o_f7bfc0);
  patch_call(0x13a6ce2, (void*)&o_f7e040);
  patch_call(0x13a6d37, (void*)&o_105c380);
  patch_call(0x13a6d4e, (void*)&o_105c260);
  patch_call(0x13a6d55, (void*)&o_29bd730);
  patch_call(0x13a6d6e, (void*)&o_144c5b0);
  patch_call(0x13a6da5, (void*)&o_f017b0);
  patch_call(0x13a6dc2, (void*)&o_f32fd0);
  for (uint64_t site : {0x13a6de6, 0x13a6e57, 0x13a6f8c}) patch_call(site, (void*)&o_owner);
  for (uint64_t site : {0x13a6e3c, 0x13a6e9d, 0x13a6fd2}) patch_call(site, (void*)&o_sound);
  patch_call(0x13a6ed0, (void*)&o_f33110);
  patch_call(0x13a6ee1, (void*)&o_f33280);
  patch_call(0x13a6eed, (void*)&o_f332d0);
  patch_call(0x13a6ef9, (void*)&o_f32890);
  patch_call(0x13a6f11, (void*)&o_f32450);
  patch_call(0x13a6f3e, (void*)&o_10bfb90);
  patch_call(0x13a6f76, (void*)&o_1056b90);
  patch_call(0x13a6ff7, (void*)&o_28a8970);
  patch_call(0x13a700b, (void*)&o_28a5390);
  for (uint64_t site : {0x13a706c, 0x13a7077}) patch_call(site, (void*)&o_comp);
  patch_call(0x13a7089, (void*)&o_f9b220);
  patch_call(0x13a70aa, (void*)&o_3533d80);
  patch_call(0x13a70e3, (void*)&o_cfgT);
  patch_call(0x13a7142, (void*)&o_10f1ed0);
  patch_call(0x13a7188, (void*)&o_10ece70);
  for (uint64_t site : {0x13a71c1, 0x13a71d9}) patch_call(site, (void*)&o_cfgP);
  g_vt300[0x58 / 8] = (void*)&o_v300;
  g_vt60[0x58 / 8] = (void*)&o_v60;
  g_vtCm[0xc0 / 8] = (void*)&o_shake;
  using Exit = MSABI void (*)(void*, void*);
  auto onExit = (Exit)RVA(0x13a6ba0);
  {
    Rng r(4);
    uint64_t bad = 0, nBad = 0, nRelease = 0, nLaunch = 0, nRumble = 0, nShake = 0;
    alignas(16) static uint8_t raw[0x3b0];
    static ExitWorld w2;
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunchLocal d;
      for (size_t k = 0; k < sizeof d; k++) reinterpret_cast<uint8_t*>(&d)[k] = (uint8_t)r.next();
      d.Stick = r.f(1.0f), d.Power = r.f(2.0f), d.RiseTime = r.f(2.0f);
      d.PressTimer = r.chance(30) ? 1e30f : r.chance(3) ? __builtin_nanf("") : r.f(1.0f);
      d.BoostFx = r.chance(10) ? (uint32_t)r.next() : (uint32_t)(r.next() % 3);
      auto& x = g_x;
      for (bool* b : {&x.has300, &x.has60, &x.has68, &x.has80, &x.hasA0, &x.has100, &x.hasCm, &x.has180,
                      &x.has188, &x.has248, &x.hasTracker, &x.hasEnt, &x.hasComp, &x.flag11})
        *b = r.chance(85);
      for (auto* buf : {x.cm, x.tracker, x.ent, x.cfgT, x.cfgP})
        for (size_t k = 0; k < (buf == x.cm ? sizeof x.cm : buf == x.tracker ? sizeof x.tracker
                                : buf == x.ent ? sizeof x.ent : buf == x.cfgT ? sizeof x.cfgT : sizeof x.cfgP); k++)
          buf[k] = (uint8_t)r.next();
      void* vt = g_vtCm;
      std::memcpy(x.cm, &vt, 8);
      const uint32_t mode = r.chance(50) ? 8u : (uint32_t)(r.next() % 12);
      std::memcpy(x.cm + 0x790, &mode, 4);
      if (r.chance(40)) std::memcpy(x.cm + 0x220, &d.F1bc, 4);
      if (r.chance(40)) std::memcpy(x.cm + 0x238, &d.F1bc, 4);
      const uint16_t comps = r.chance(50) ? 1 : 0;
      std::memcpy(x.ent + 0x88, &comps, 2);
      for (int off = 0x1f58; off < 0x1f70; off += 4) {
        const float v = r.chance(10) ? 0.0f : r.uni(-1.0f, 2.0f);
        std::memcpy(x.cfgT + off, &v, 4);
      }
      if (r.chance(20)) std::memcpy(x.cfgT + 0x1f5c, x.cfgT + 0x1f58, 4);
      x.next = r.chance(15) ? nullptr : r.chance(18) ? (void*)RVA(0xb253ca0) : (void*)g_plain;
      x.log.clear();

      std::memset(g_cache, 0, sizeof g_cache);
      set_ptr(0x300, x.has300 ? &g_obj300 : nullptr);
      set_ptr(0x60, x.has60 ? &g_obj60 : nullptr);
      set_ptr(0x68, x.has68 ? g_plain + 0x6 : nullptr);
      set_ptr(0x80, x.has80 ? g_plain + 0x8 : nullptr);
      set_ptr(0xa0, x.hasA0 ? g_plain + 0xa : nullptr);
      set_ptr(0x100, x.has100 ? g_plain + 0x10 : nullptr);
      set_ptr(0x108, x.hasCm ? x.cm : nullptr);
      set_ptr(0x180, x.has180 ? g_plain + 0x17 : nullptr);
      set_ptr(0x188, x.has188 ? g_plain + 0x18 : nullptr);
      set_ptr(0x248, x.has248 ? g_plain + 0x24 : nullptr);
      set_ptr(0x250, x.hasTracker ? x.tracker : nullptr);

      static_cast<ExitState&>(w2) = x;
      w2.log.clear();
      std::memcpy(raw, &d, sizeof d);
      void* cache = g_cache;
      std::memcpy(raw + 0x128, &cache, 8);
      void* hero = g_hero;
      std::memcpy(raw + 0x10, &hero, 8);
      onExit(raw, x.next);

      ZipToPointLaunchLocal got = d;
      std::memcpy(reinterpret_cast<uint8_t*>(&got) + 0x128, &cache, 8);
      std::memcpy(reinterpret_cast<uint8_t*>(&got) + 0x10, &hero, 8);
      const uint64_t next = x.next ? (uint64_t)x.next - g_exe.base + 0x140000000ull : 0;
      PortExit q(w2, (uint64_t)x.next);
      OnExit(got, next, q);

      uint64_t f = 0;
      if (w2.log != x.log) {
        if (bad < 8) {
          std::printf("OnExit case %llu: call logs differ\n", (unsigned long long)i);
          for (size_t k = 0; k < std::max(x.log.size(), w2.log.size()); k++) {
            auto show = [](const std::vector<Ev>& l, size_t k) {
              if (k < l.size())
                std::printf(" %7llx %llx %llx", (unsigned long long)l[k].op, (unsigned long long)l[k].a,
                            (unsigned long long)l[k].b);
              else
                std::printf(" %24s", "-");
            };
            show(w2.log, k);
            std::printf("  |");
            show(x.log, k);
            std::printf("\n");
          }
        }
        f = 1;
      }
      f |= report_first(bad, "OnExit driver", i, &got, raw, sizeof got);
      f |= report_first(bad, "OnExit camera manager", i, w2.cm, x.cm, sizeof x.cm);
      f |= report_first(bad, "OnExit tracker", i, w2.tracker, x.tracker, sizeof x.tracker);
      bad += f && !bad;
      fails += f;
      nBad += f;
      for (auto& e : x.log) {
        nRelease += e.op == 0x105c380 || e.op == 0x105c260 || e.op == 0x29bd730;
        nLaunch += e.op == 0x28a8970;
        nRumble += e.op == 0x10f1ed0 || e.op == 0x10ece70;
        nShake += e.op == 0x1080c0;
      }
    }
    std::printf("driver_oracle OnExit 0x13a6ba0: %llu cases (%llu target releases, %llu launch exits, %llu rumbles, "
                "%llu shakes), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nRelease, (unsigned long long)nLaunch,
                (unsigned long long)nRumble, (unsigned long long)nShake, (unsigned long long)nBad,
                nBad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
