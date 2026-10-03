// Oracle test of port/launch/wall.cpp and the root motions WarpToFrame / LateRoot of port/launch/proc.cpp: runs
// the original HeroStateZipToWall processor functions (BasisFromUpRef 0x311dec0, the frame 0x13b2630, vf10, vf27,
// vf31, vf34, vf40), the warp 0x13a32d0 and the late root 0x13a3a90, and the HeroStateZipToWallLocal driver vf10
// to vf13 from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on
// the same random states. The processors use the real ZipToWall vtable 0x5464f68 (its vf+0xb0 and vf+0xc0 run);
// graph, instance, root delta, mover and HTM calls are patched to fakes the port's engines also read, and the
// driver's engine calls are logged on both sides. Needs the game files.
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
  Quat quat() {
    Quat q{uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (l < 1e-3f) return {0, 0, 0, 1};
    return {q.x / l, q.y / l, q.z / l, q.w / l};
  }
  // A rotation matrix (rows of a random quaternion) or, in `junk` percent of the cases, random rows.
  Mat4 rot(int junk, float scale) {
    Mat4 m{};
    if (chance(junk)) {
      for (int k = 0; k < 3; k++) {
        Vec3 u = v(1.5f);
        m.r[k] = {u.x, u.y, u.z, 0.0f};
      }
    } else {
      const Mat3 R = QuatToMat(quat());
      for (int k = 0; k < 3; k++) m.r[k] = {R.r[k].x, R.r[k].y, R.r[k].z, 0.0f};
    }
    Vec3 t = v(scale);
    m.r[3] = {t.x, t.y, t.z, 1.0f};
    return m;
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

void result(const char* what, uint64_t n, uint64_t bad, const std::string& extra = "") {
  std::printf("wall_oracle %s: %llu cases%s, %llu mismatches -> %s\n", what, (unsigned long long)n, extra.c_str(),
              (unsigned long long)bad, bad ? "FAIL" : "PASS");
}

struct Ev {
  uint64_t op, a, b;
  bool operator==(const Ev&) const = default;
};
std::vector<Ev> g_log;
void elog(uint64_t op, uint64_t a = 0, uint64_t b = 0) { g_log.push_back({op, a, b}); }
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
uint64_t vbits(const Vec3& v) { return bits(v.x) | uint64_t(bits(v.y)) << 32; }

uint64_t compare_logs(uint64_t& bad, const char* name, uint64_t i, const std::vector<Ev>& got,
                      const std::vector<Ev>& want) {
  if (got == want) return 0;
  if (bad++ < 8) {
    std::printf("%s case %llu: call logs differ (port | exe)\n", name, (unsigned long long)i);
    for (size_t k = 0; k < std::max(got.size(), want.size()); k++) {
      auto show = [](const std::vector<Ev>& l, size_t k) {
        if (k < l.size())
          std::printf(" %8llx %16llx %16llx", (unsigned long long)l[k].op, (unsigned long long)l[k].a,
                      (unsigned long long)l[k].b);
        else
          std::printf(" %42s", "-");
      };
      show(got, k);
      std::printf("  |");
      show(want, k);
      std::printf("\n");
    }
  }
  return 1;
}

// ---- processor world ------------------------------------------------------------------------------------

alignas(16) uint8_t g_cache[0x400], g_graph[0x700], g_mover[0x700], g_inst[0x410], g_actor[0x10];
Mat4 g_heroM;
const ledge::CurveXform* g_surface = nullptr;
float g_t, g_range;
bool g_done, g_isa;
RootDelta g_whole, g_rest, g_groot;
struct RootCall {
  float t0, t1;
};
std::vector<RootCall> g_restCalls, g_grootCalls;
struct HoldRec {
  Vec3 up, vel;
  Mat3 basis;
  int n = 0;
} g_hold;

template <class T>
T at(const uint8_t* b, size_t o) {
  T v;
  std::memcpy(&v, b + o, sizeof v);
  return v;
}
template <class T>
void put(uint8_t* b, size_t o, const T& v) {
  std::memcpy(b + o, &v, sizeof v);
}
void put_delta(uint8_t* out, const RootDelta& d) {
  std::memset(out, 0, 0x20);
  put(out, 4, d.q);
  put(out, 0x14, d.t);
}

MSABI void* o_null(const void*) { return nullptr; }
MSABI const ledge::CurveXform** o_surface(const uint32_t*) { return g_surface ? &g_surface : nullptr; }
MSABI float o_range(void* actor, void* inst, uint32_t tag) {
  elog(0x3257000, (actor == g_actor) | uint64_t(inst == g_inst) << 1, tag);
  return g_range;
}
MSABI float o_tip(void*, int layer) {
  elog(0x3673d20, layer);
  return g_t;
}
MSABI uint8_t o_layerdone(void*, int layer) {
  elog(0x3673dc0, layer);
  return g_done;
}
MSABI uint8_t o_isa(void*, void* cls) {
  elog(0x29ba530, cls == (void*)RVA(0xb259ed0));
  return g_isa;
}
MSABI uint32_t* o_handleget(void* src, uint32_t* out) {
  if (src != g_graph + 0x70) std::abort();
  *out = 0x77;
  return out;
}
MSABI void* o_lookup(void*, uint32_t h) {
  if (h != 0x77) std::abort();
  return g_inst;
}
MSABI float o_layertime(void* g, int layer) {
  if (g != g_graph || layer != 0) std::abort();
  return g_t;
}
MSABI void* o_whole(void* g, uint8_t* out) {
  if (g != g_graph) std::abort();
  put_delta(out, g_whole);
  return out;
}
MSABI void* o_rest(void* g, void* inst, uint8_t* out, float t0, float t1) {
  if (g != g_graph || inst != g_inst) std::abort();
  g_restCalls.push_back({t0, t1});
  put_delta(out, g_rest);
  return out;
}
MSABI void* o_groot(void* g, uint8_t* out, float t0, float t1) {
  if (g != g_graph) std::abort();
  g_grootCalls.push_back({t0, t1});
  put_delta(out, g_groot);
  return out;
}
MSABI void o_up(void* m, const Vec3* up) {
  if (m != g_mover + 0x5f4) std::abort();
  g_hold.up = *up;
  g_hold.n++;
}
MSABI void o_mset(void* m, const Vec3* vel, const Mat3* basis) {
  if (m != g_mover) std::abort();
  g_hold.vel = *vel;
  g_hold.basis = *basis;
  g_hold.n++;
}

struct PortFrame final : WallFrameEngine {
  const ledge::CurveXform* SurfaceCurve(uint32_t) override {
    return g_surface && g_surface->f5c >> 24 == 4 ? g_surface : nullptr;
  }
};

#define NO(...) __VA_ARGS__ override { std::abort(); }
struct PortProc final : anim::AnimGraph, ProcEngine {
  std::vector<RootCall> rest, groot;
  // AnimGraph
  NO(void SetVar(uint32_t, float))
  float LayerTime(int layer) override {
    if (layer != 0) std::abort();
    return g_t;
  }
  NO(float LayerDuration(int)) NO(float LayerPhase(int)) NO(bool NearEnd(float, int)) NO(void Restart(int))
  NO(void SetRate(float, int)) NO(uint32_t Request(uint32_t, float)) NO(bool LayerInstance(int))
  NO(bool HandleInstance(uint32_t)) NO(void SetInstanceFlag(uint32_t)) NO(void TrackerReset())
  // QueryEngine
  NO(Mat4 HeroMatrix()) NO(float TimeInPhase()) NO(bool LayerDone()) NO(bool NearEnd(float))
  NO(bool TargetVelocity(Vec3*))
  // ProcEngine
  NO(float TimeToTarget()) NO(bool Layer0Phase(float*)) NO(float RequestedDuration()) NO(void ZipSpeedSetup())
  NO(void IntroAttach()) NO(Vec3 MoverVelocity()) NO(bool TrackerVelocity(Vec3*)) NO(float MoverHeight())
  NO(float MoverF6dc()) NO(void PlantedMessages()) NO(void WindowDetach()) NO(uint8_t TargetKind())
  NO(void SetGraphHash(uint32_t, uint32_t)) NO(void BendableNotify()) NO(void WarpInit()) NO(void TrackerLedge())
  NO(void GraphFlag()) NO(void HeroF32780()) NO(void ObjSetFlag(uint32_t, bool)) NO(bool TrackerPoint(Vec3*))
  NO(Quat LayerRootQuat())
  void GraphRootPose(Quat* q, Vec3* t) override {
    *q = at<Quat>(g_graph, 0x5b4);
    *t = at<Vec3>(g_graph, 0x5c4);
  }
  NO(bool IntroProbeHit(ZipToPointLaunch&)) NO(float TimeInState())
  Vec3 GraphRootVelocity() override { return at<Vec3>(g_graph, 0x54c); }
  NO(Vec3 ClipRootMotion()) NO(bool RequestFacing(Vec3*, const FacingRequest&)) NO(void ApplyHold(const HoldStep&))
  NO(void HeroMove(const FlightStep&)) NO(void MoverMove(const RootStep&)) NO(uint32_t GraphHash(uint32_t))
  NO(bool WindowClipRange(uint32_t, float*)) NO(void FlightDoneMessage(uint32_t)) NO(WarpEngine& Warp())
  NO(void TargetNotify()) NO(void MoverTimeScales())
  Layer0Inst Layer0Instance() override {
    return {at<float>(g_inst, 0x3f0), at<float>(g_inst, 0x400), at<float>(g_inst, 0x404)};
  }
  RootDelta ClipRootDelta() override { return g_whole; }
  RootDelta Layer0Root(float t0, float t1) override {
    rest.push_back({t0, t1});
    return g_rest;
  }
  RootDelta GraphRoot(float t0, float t1) override {
    groot.push_back({t0, t1});
    return g_groot;
  }
  Vec3 ActorPosition() override { return {g_heroM.r[3].x, g_heroM.r[3].y, g_heroM.r[3].z}; }
  NO(void WallNormalSet(const Vec3&)) NO(uint32_t SlingSweep(const Vec3&, const Vec3&, float))
  NO(void WebLines())
};

// Random processor bytes (every dword a float) with the ZipToWall vtable, actor and cache pointers.
void random_proc(Rng& r, uint8_t* raw) {
  for (size_t o = 0; o < sizeof(ZipToWall); o += 4) put(raw, o, r.f(50.0f));
  put(raw, 0, (void*)RVA(0x5464f68));
  put(raw, 0x10, (void*)g_actor);
  put(raw, 0xf0, (void*)g_cache);
  ZipToWall w;
  std::memcpy(&w, raw, sizeof w);
  const Mat4 T = r.chance(30) ? Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}} : r.rot(10, 50.0f);
  std::memcpy(w.P.TargetWorld, &T, sizeof T);
  const Mat4 Ti = Inverse(T);
  std::memcpy(w.P.TargetInv, &Ti, sizeof Ti);
  const Mat4 A = r.rot(10, 50.0f), B = r.rot(10, 50.0f), C = r.rot(10, 50.0f);
  std::memcpy(w.P.Target, &A, sizeof A);
  std::memcpy(w.P.PlantedWorld, &B, sizeof B);
  std::memcpy(w.P.PlantWorld, &C, sizeof C);
  const Mat4 F = r.rot(10, 50.0f), FW = r.rot(10, 50.0f);
  std::memcpy(w.Frame, &F, sizeof F);
  std::memcpy(w.FrameWorld, &FW, sizeof FW);
  w.NormalLocal = r.chance(10) ? r.v(2.0f) : r.unit();
  if (r.chance(40)) w.NormalLocal = {r.f(0.3f), r.chance(50) ? 1.0f : -1.0f, r.f(0.3f)};
  w.RefLocal = r.chance(50) ? Vec3{0.0f, 0.0f, 0.0f} : r.chance(20) ? r.v(2e-4f) : r.unit();
  w.P.F4d0 = r.f(2.0f), w.P.F4d4 = r.f(2.0f), w.P.FlyMaxT = r.f(2.0f);
  w.LeaveT = r.chance(20) ? 1e30f : r.f(2.0f);
  w.Done = (uint8_t)r.next(), w.Leave = (uint8_t)r.next();
  std::memcpy(raw, &w, sizeof w);
}

// ---- driver world ---------------------------------------------------------------------------------------

alignas(16) uint8_t g_C[0x900];
struct FakeHtm {
  void** vt;
} g_htm;
void* g_htmVt[0xc0];
bool g_wallRun, g_entRes, g_lineRes, g_hasC;
uint32_t g_entId, g_lineId;

MSABI void* o_resolveId(const uint32_t* h) {
  const bool res = *h == g_entId ? g_entRes : *h == g_lineId ? g_lineRes : false;
  elog(0x28a8970, *h);
  return res ? (void*)g_C : nullptr;
}
uint32_t idOf(const EntHandle& h) {
  uint32_t lo;
  std::memcpy(&lo, &h, 4);
  return lo ^ 0x5a5a5a5a;
}
uint32_t g_idOut;
MSABI uint32_t* o_handleId(const EntHandle* h, uint32_t*) {
  g_idOut = idOf(*h);
  return &g_idOut;
}
MSABI void o_driverBase(void* d, void* td) { elog(0x13a5300, d != nullptr, td != nullptr); }
MSABI void o_1060870(void* c, uint8_t a, uint8_t b, uint32_t r9) {
  elog(0x1060870, (c == g_C) | uint64_t(a) << 8 | uint64_t(b) << 16, r9);
}
MSABI void o_105c530(void* c) { elog(0x105c530, c == g_C); }
MSABI void o_f7e040(void* c) { elog(0xf7e040, c == g_C + 0x3a8); }
MSABI void o_exitBase(void*) { elog(0x13a6ba0); }
alignas(16) uint8_t g_procRaw[sizeof(ZipToWall)];
MSABI void* o_proc(const void*) { return g_procRaw; }
MSABI uint8_t o_wallrun(void* htm, uint32_t flags, const Vec3* dir, uint64_t r9, float f) {
  elog(0x5c8, flags | uint64_t(htm == &g_htm) << 32 | r9 << 33, bits(f));
  elog(0x5c9, vbits(*dir), bits(dir->z));
  return g_wallRun;
}
MSABI uint8_t o_crawl540(void* htm, uint32_t ent, uint32_t anim, uint8_t f) {
  elog(0x540, ent | uint64_t(htm == &g_htm) << 32, anim | uint64_t(f) << 32);
  return 1;
}
MSABI uint8_t o_crawl530(void* htm, float a, uint32_t b, uint32_t c, uint32_t anim, uint8_t f6, uint8_t f7) {
  elog(0x530, bits(a) | uint64_t(b) << 32 | uint64_t(htm == &g_htm) << 63, c | uint64_t(anim) << 8 |
                                                                             uint64_t(f6) << 40 | uint64_t(f7) << 48);
  return 1;
}

struct PortDriver final : WallDriverEngine {
  uint32_t HandleId(const EntHandle& h) override { return idOf(h); }
  bool Resolves(uint32_t h) override {
    elog(0x28a8970, h);
    return h == g_entId ? g_entRes : h == g_lineId ? g_lineRes : false;
  }
  void HeroAttach() override {
    g_C[0x308] = 1;
    elog(0x1060870, 1 | 0 << 8 | 1 << 16, 0);
    g_C[0x866] = 1;
  }
  void HeroDetach(bool hands) override {
    if (!g_hasC) return;
    g_C[0x308] = 0;
    elog(0x1060870, 1 | 1 << 8 | 1 << 16, 0);
    g_C[0x866] = 0;
    elog(0x105c530, 1);
    if (hands) elog(0xf7e040, 1);
  }
  bool WallRun(const Vec3& dir) override {
    elog(0x5c8, 0x200 | 1ull << 32, bits(0.0f));
    elog(0x5c9, vbits(dir), bits(dir.z));
    return g_wallRun;
  }
  bool CrawlOnEntity(uint32_t ent, uint32_t anim) override {
    elog(0x540, ent | 1ull << 32, anim | 1ull << 32);
    return true;
  }
  bool CrawlIdle(uint32_t anim) override {
    elog(0x530, bits(-1.0f) | 1ull << 63, uint64_t(anim) << 8 | 1ull << 40);
    return true;
  }
  void LayerDone() override { elog(0x3673dc0, 0); }
};

void random_driver(Rng& r, uint8_t* raw) {
  for (size_t o = 0; o < sizeof(ZipToWallLocal); o += 4) put(raw, o, r.f(50.0f));
  ZipToWallLocal d;
  std::memcpy(&d, raw, sizeof d);
  const Mat4 T = r.rot(10, 50.0f);
  d.D.TargetWorld = T;
  d.Wall = r.chance(10) ? r.v(5.0f) : r.unit();
  d.D.Flags3a5 = (uint8_t)r.next(), d.D.Flags3a6 = (uint8_t)r.next(), d.D.Flags3a8 = (uint8_t)r.next();
  d.Entity = (uint32_t)r.next(), d.LineEntity = (uint32_t)r.next(), d.Anim = (uint32_t)r.next();
  std::memcpy(raw, &d, sizeof d);
  put(raw, 0x110, (void*)&g_htm);
  put(raw, 0x128, (void*)g_cache);
  put(raw, 0x1b4, (uint64_t)0x1234);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 100000;
  load_images();
  thread_setup();
  uint64_t fails = 0;
  // Startup initialisers completing the 3x3 identity at 0xa019950 (the warp's slerp start) and the 4x4 identity
  // at 0xa019980.
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  put(g_actor, 0, (void*)&g_heroM);
  put(g_cache, 0x50, (void*)g_graph);
  put(g_cache, 0xf8, (void*)g_mover);

  // BasisFromUpRef 0x311dec0(out, pos, n, f).
  {
    using Fn = MSABI Mat4* (*)(Mat4*, const Vec3*, const Vec3*, const Vec3*);
    auto fn = (Fn)RVA(0x311dec0);
    Rng r(1);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N * 10; i++) {
      const Vec3 pos = r.v(100.0f);
      Vec3 n = r.chance(10) ? r.v(3.0f) : r.unit();
      Vec3 f = r.chance(10) ? r.v(3.0f) : r.unit();
      if (r.chance(5)) f = n;
      if (r.chance(5)) f = {0.0f, 0.0f, 0.0f};
      if (r.chance(5)) n = {0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f};
      Mat4 want;
      fn(&want, &pos, &n, &f);
      const Mat4 got = BasisFromUpRef(pos, n, f);
      fails += report_first(bad, "BasisFromUpRef", i, &got, &want, sizeof want);
    }
    result("BasisFromUpRef 0x311dec0", N * 10, bad);
  }

  alignas(16) static uint8_t raw[sizeof(ZipToWall)];
  // Frame 0x13b2630(p, out) without a LedgePath surface.
  {
    patch_call(0x13b2910, (void*)&o_null);
    using Fn = MSABI Mat4* (*)(void*, Mat4*);
    auto fn = (Fn)RVA(0x13b2630);
    Rng r(2);
    uint64_t bad = 0, nRef = 0, nProj = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      Mat4 want;
      fn(raw, &want);
      PortFrame fe;
      const Mat4 got = WallFrame(w, fe);
      const Vec3& q = w.RefLocal;
      const bool ref = fabs_bits(q.x) > 1e-4f || fabs_bits(q.y) > 1e-4f || fabs_bits(q.z) > 1e-4f;
      nRef += ref;
      nProj += !ref && fabs_bits(WallNormal(w, true).y) > 0.8f;
      fails += report_first(bad, "WallFrame", i, &got, &want, sizeof want);
    }
    result("WallFrame 0x13b2630", N, bad,
           " (" + std::to_string(nRef) + " with a reference, " + std::to_string(nProj) + " floor/ceiling projections)");
  }

  // The same frame with real closest-parameter/tangent calls on straight and cubic surfaces. Only the
  // entity handle resolver is patched; 0x29e7250 and 0x310f410 run from the original exe on these curves.
  {
    patch_call(0x13b2910, (void*)&o_surface);
    using Fn = MSABI Mat4* (*)(void*, Mat4*);
    auto fn = (Fn)RVA(0x13b2630);
    Rng r(13);
    uint64_t bad = 0, nRef = 0, nStraight = 0, nOther = 0, nZero = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ledge::CurveObject curve;
      const int n = 2 + int(r.next() % 6);
      Vec3 pts[7];
      for (int j = 0; j < n; j++) pts[j] = r.v(15.0f);
      if (n == 2) {
        // Loader 0x29e7c90's two-point layout; SetFromPoints 0x29e86d0 requires at least three points.
        curve.pts.assign(pts, pts + n);
        curve.x.curve.pts = curve.pts.data();
        curve.x.curve.npts = 2;
        curve.x.curve.flags = 0x80;
        curve.x.curve.length = Len(pts[1] - pts[0]);
      } else {
        ledge::InitFromPoints(curve, pts, n, 0.0f);
      }
      curve.x.m = r.rot(0, 30.0f);
      if (r.chance(30)) {
        const float scale = r.uni(0.5f, 2.0f);
        for (int j = 0; j < 3; j++) {
          curve.x.m.r[j].x *= scale;
          curve.x.m.r[j].y *= scale;
          curve.x.m.r[j].z *= scale;
        }
      }
      curve.x.f5c = 0x04000000 | ledge::MatrixClass(curve.x.m, &curve.x.scale);
      if (r.chance(10)) curve.x.f5c &= 0x00ffffff;
      g_surface = &curve.x;
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      if (r.chance(10)) {
        // No reference and no displacement: dot zero must flip, rather than preserve, the tangent.
        const Mat4 id{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        std::memcpy(w.P.PlantedWorld, &id, sizeof id);
        std::memcpy(w.P.PlantWorld, w.P.Target, sizeof w.P.Target);
        w.RefLocal = {0.0f, 0.0f, 0.0f};
        nZero++;
      }
      std::memcpy(raw, &w, sizeof w);
      Mat4 want;
      fn(raw, &want);
      PortFrame fe;
      const Mat4 got = WallFrame(w, fe);
      nRef += fabs_bits(w.RefLocal.x) > 1e-4f || fabs_bits(w.RefLocal.y) > 1e-4f ||
              fabs_bits(w.RefLocal.z) > 1e-4f;
      nStraight += n == 2;
      nOther += curve.x.f5c >> 24 != 4;
      fails += report_first(bad, "WallFrame curve", i, &got, &want, sizeof want);
    }
    g_surface = nullptr;
    result("WallFrame curve 0x13b2630", N, bad,
           " (" + std::to_string(nStraight) + " straight, " + std::to_string(nRef) + " references, " +
               std::to_string(nOther) + " other types, " + std::to_string(nZero) + " zero displacement)");
  }

  // vf27 0x13b2360(p): the base world refresh, FrameWorld and Normal.
  {
    using Fn = MSABI void (*)(void*);
    auto fn = (Fn)RVA(0x13b2360);
    Rng r(3);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      fn(raw);
      WallWorldRefresh(w);
      fails += report_first(bad, "WallWorldRefresh", i, &w, raw, sizeof w);
    }
    result("vf27 0x13b2360", N, bad);
  }

  // vf10 0x13b1f70 after the base reset.
  {
    patch_call(0x13b1f79, (void*)&stub_void);
    using Fn = MSABI void (*)(void*);
    auto fn = (Fn)RVA(0x13b1f70);
    Rng r(4);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      fn(raw);
      WallReset(w);
      fails += report_first(bad, "WallReset", i, &w, raw, sizeof w);
    }
    result("vf10 0x13b1f70", N, bad);
  }

  // vf31 0x13b2310(p, inst, clip).
  {
    patch_call(0x13b2330, (void*)&o_range);
    using Fn = MSABI void (*)(void*, void*, uint32_t);
    auto fn = (Fn)RVA(0x13b2310);
    Rng r(5);
    uint64_t bad = 0, nSet = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      const bool inst = r.chance(90);
      const uint32_t clip = r.chance(60) ? w.P.PhasePlanted : (uint32_t)r.next();
      g_range = r.chance(30) ? -r.uni(0.0f, 2.0f) : r.f(2.0f);
      g_log.clear();
      fn(raw, inst ? g_inst : nullptr, clip);
      const std::vector<Ev> want = g_log;
      g_log.clear();
      if (inst && clip == w.P.PhasePlanted) elog(0x3257000, 3, 0x669c4718);
      if (inst) WallClipStarted(w, clip, g_range);
      nSet += !want.empty();
      uint64_t f = compare_logs(bad, "WallClipStarted", i, g_log, want);
      f |= report_first(bad, "WallClipStarted", i, &w, raw, sizeof w);
      bad += f && !bad;
      fails += f;
    }
    result("vf31 0x13b2310", N, bad, " (" + std::to_string(nSet) + " planted clip starts)");
  }

  // vf34 0x13b2160(p) in the planted phase.
  {
    patch_call(0x13b217f, (void*)&o_tip);
    patch_call(0x13b218d, (void*)&o_layerdone);
    using Fn = MSABI void (*)(void*);
    auto fn = (Fn)RVA(0x13b2160);
    Rng r(6);
    uint64_t bad = 0, nDone = 0, nLeave = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      w.P.Phase = w.P.PhasePlanted;
      g_t = r.chance(10) ? w.P.F4d4 : r.chance(10) ? w.LeaveT : r.chance(3) ? __builtin_nanf("") : r.f(2.0f);
      g_done = r.chance(20);
      std::memcpy(raw, &w, sizeof w);
      fn(raw);
      WallPhaseChange(w, g_t, g_done);
      nDone += raw[0x5ec], nLeave += raw[0x5ed] && !raw[0x5ec];
      fails += report_first(bad, "WallPhaseChange", i, &w, raw, sizeof w);
    }
    result("vf34 0x13b2160", N, bad,
           " (" + std::to_string(nDone) + " done, " + std::to_string(nLeave) + " leaving before done)");
  }

  // vf40 0x13b21f0(p, out, obj).
  {
    patch_call(0x13b2229, (void*)&o_isa);
    using Fn = MSABI Vec3* (*)(void*, Vec3*, void*);
    auto fn = (Fn)RVA(0x13b21f0);
    Rng r(7);
    uint64_t bad = 0;
    alignas(16) static uint8_t obj[16];
    for (uint64_t i = 0; i < N; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      const bool has = r.chance(80);
      g_isa = r.chance(70);
      g_log.clear();
      Vec3 want;
      fn(raw, &want, has ? obj : nullptr);
      const Vec3 got = WallNormal(w, has && g_isa);
      uint64_t f = report_first(bad, "WallNormal", i, &got, &want, sizeof want);
      if (g_log.size() != has || (has && g_log[0].a != 1)) {
        if (bad < 8) std::printf("WallNormal case %llu: class check not on 0xb259ed0\n", (unsigned long long)i);
        f = 1;
      }
      bad += f && !bad;
      fails += f;
    }
    result("vf40 0x13b21f0", N, bad);
  }

  // Warp 0x13a32d0(p, dt, frame, end) and the late root 0x13a3a90(p, dt, frame) with and without a frame.
  {
    patch_call(0x13a335f, (void*)&o_handleget);
    patch_call(0x13a3371, (void*)&o_lookup);
    patch_call(0x13a337e, (void*)&o_layertime);
    patch_call(0x13a3580, (void*)&o_whole);
    patch_call(0x13a359d, (void*)&o_rest);
    patch_call(0x13a3afc, (void*)&o_layertime);
    patch_call(0x13a3b2a, (void*)&o_groot);
    for (uint64_t site : {0x13a3a34, 0x13a3dcd}) patch_call(site, (void*)&o_up);
    for (uint64_t site : {0x13a3a46, 0x13a3ddf}) patch_call(site, (void*)&o_mset);
    using Warp = MSABI void (*)(void*, float, const Mat4*, float);
    using Late = MSABI void (*)(void*, float, const Mat4*);
    auto warp = (Warp)RVA(0x13a32d0);
    auto late = (Late)RVA(0x13a3a90);
    Rng r(8);
    uint64_t bad = 0, nLate = 0, nSmall = 0, nTiny = 0;
    for (uint64_t i = 0; i < N * 3; i++) {
      random_proc(r, raw);
      ZipToWall w;
      std::memcpy(&w, raw, sizeof w);
      if (r.chance(50)) w.P.Phase = w.P.PhasePlanted;
      w.P.LateOffset = r.chance(70) ? Vec3{0.0f, 0.0f, 0.0f} : r.v(1.0f);
      std::memcpy(raw, &w, sizeof w);
      g_heroM = r.rot(10, 50.0f);
      for (size_t o = 0; o < sizeof g_graph; o += 4) put(g_graph, o, r.f(5.0f));
      put(g_graph, 0x5b4, r.quat());
      const float dur = r.chance(5) ? 0.0f : r.uni(0.1f, 3.0f);
      put(g_inst, 0x3f0, r.chance(5) ? 1.0f : r.uni(0.0f, 1.0f));
      put(g_inst, 0x400, dur);
      put(g_inst, 0x404, r.chance(30) ? 1.0f : r.uni(0.2f, 2.5f));
      g_t = r.chance(10) ? dur : r.uni(0.0f, dur * 1.3f + 0.01f);
      const float end = r.chance(30) ? 1e30f : r.chance(10) ? g_t : r.uni(0.0f, 3.0f);
      const float dt = r.chance(10) ? 0.0f : r.uni(0.005f, 0.05f);
      g_whole = {r.quat(), r.v(3.0f)};
      g_rest = {r.quat(), r.v(3.0f)};
      g_groot = {r.quat(), r.v(3.0f)};
      const int kind = int(r.next() % 4);
      if (kind == 1) g_rest.t = {r.uni(-4e-4f, 4e-4f), r.uni(-4e-4f, 4e-4f), r.uni(-4e-4f, 4e-4f)};
      if (kind == 2) g_rest.t = g_whole.t = {r.uni(-4e-4f, 4e-4f), 0.0f, r.uni(-4e-4f, 4e-4f)};
      const int mode = int(i % 3);  // 0 warp, 1 late root with a frame, 2 late root on p.Target
      const Mat4 frame = r.rot(10, 50.0f);

      g_hold = {};
      g_restCalls.clear(), g_grootCalls.clear();
      if (mode == 0) warp(raw, dt, &frame, end);
      else late(raw, dt, mode == 1 ? &frame : nullptr);

      PortProc e;
      HoldStep s = mode == 0 ? WarpToFrame(w.P, g_heroM, dt, frame, end, e, e)
                             : LateRoot(w.P, mode == 1 ? &frame : nullptr, e, e);
      nLate += mode == 0 && !g_grootCalls.empty();
      nSmall += mode == 0 && kind == 1 && g_grootCalls.empty();
      nTiny += mode == 0 && kind == 2 && g_grootCalls.empty();
      uint64_t f = 0;
      if (g_hold.n != 2 || !s.SetUp) {
        if (bad < 8) std::printf("Warp case %llu: %d mover calls, SetUp %d\n", (unsigned long long)i, g_hold.n, s.SetUp);
        f = 1;
      }
      f |= report_first(bad, "Warp up", i, &s.Up, &g_hold.up, sizeof s.Up);
      f |= report_first(bad, "Warp vel", i, &s.Vel, &g_hold.vel, sizeof s.Vel);
      f |= report_first(bad, "Warp basis", i, &s.Basis, &g_hold.basis, sizeof s.Basis);
      if (e.rest.size() != g_restCalls.size() || e.groot.size() != g_grootCalls.size()) {
        if (bad < 8)
          std::printf("Warp case %llu: root queries %zu/%zu want %zu/%zu\n", (unsigned long long)i, e.rest.size(),
                      e.groot.size(), g_restCalls.size(), g_grootCalls.size());
        f = 1;
      } else {
        for (size_t k = 0; k < e.rest.size(); k++)
          f |= report_first(bad, "Warp 0x28cbdd0 times", i, &e.rest[k], &g_restCalls[k], sizeof(RootCall));
        for (size_t k = 0; k < e.groot.size(); k++)
          f |= report_first(bad, "Warp 0x28cbd60 times", i, &e.groot[k], &g_grootCalls[k], sizeof(RootCall));
      }
      bad += f && !bad;
      fails += f;
    }
    result("WarpToFrame 0x13a32d0 / LateRoot 0x13a3a90", N * 3, bad,
           " (" + std::to_string(nLate) + " warps past the end, " + std::to_string(nSmall) +
               " with a short remaining root, " + std::to_string(nTiny) + " with a short whole-clip root)");
  }

  // Driver vf10 0x13b2c70, vf11 0x13b2cc0, vf12 0x13b2dc0, vf13 0x13b2f90.
  alignas(16) static uint8_t draw[sizeof(ZipToWallLocal)];
  g_htm.vt = g_htmVt;
  g_htmVt[0x5c8 / 8] = (void*)&o_wallrun;
  g_htmVt[0x540 / 8] = (void*)&o_crawl540;
  g_htmVt[0x530 / 8] = (void*)&o_crawl530;
  {
    patch_call(0x13b2c79, (void*)&stub_void);
    using Fn = MSABI void (*)(void*);
    auto fn = (Fn)RVA(0x13b2c70);
    Rng r(9);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_driver(r, draw);
      ZipToWallLocal d;
      std::memcpy(&d, draw, sizeof d);
      fn(draw);
      WallDriverReset(d);
      fails += report_first(bad, "WallDriverReset", i, &d, draw, sizeof d);
    }
    result("driver vf10 0x13b2c70", N, bad);
  }
  {
    for (uint64_t site : {0x13b2cfd, 0x13b2d16}) patch_call(site, (void*)&o_handleId);
    for (uint64_t site : {0x13b2d26, 0x13b2d68}) patch_call(site, (void*)&o_resolveId);
    patch_call(0x13b2d45, (void*)&o_driverBase);
    patch_call(0x13b2d92, (void*)&o_1060870);
    using Fn = MSABI void (*)(void*, void*);
    auto fn = (Fn)RVA(0x13b2cc0);
    Rng r(10);
    uint64_t bad = 0, nAttach = 0, nLine = 0;
    alignas(16) static uint8_t td[sizeof(ZipToWallTD)];
    for (uint64_t i = 0; i < N; i++) {
      random_driver(r, draw);
      for (size_t o = 0; o < sizeof td; o += 4) put(td, o, r.f(50.0f));
      for (size_t o = 0xa0; o < 0xb4; o++) td[o] = (uint8_t)r.next();
      td[0xb0] = r.chance(30);
      ZipToWallTD t;
      std::memcpy(&t, td, sizeof t);
      g_entId = idOf(t.Surface), g_lineId = idOf(t.Line);
      g_entRes = r.chance(60), g_lineRes = r.chance(50);
      for (auto& b : g_C) b = (uint8_t)r.next();
      put(g_cache, 0x108, (void*)g_C);
      alignas(16) static uint8_t cWant[sizeof g_C];
      ZipToWallLocal d;
      std::memcpy(&d, draw, sizeof d);
      const std::vector<uint8_t> c0(g_C, g_C + sizeof g_C);
      g_log.clear();
      fn(draw, td);
      const std::vector<Ev> want = g_log;
      std::memcpy(cWant, g_C, sizeof g_C);
      std::memcpy(g_C, c0.data(), sizeof g_C);
      g_log.clear();
      PortDriver e;
      WallDriverEnterPre(d, t, e);
      elog(0x13a5300, 1, 1);
      WallDriverEnterPost(d, t, e);
      nAttach += g_entRes, nLine += draw[0x3e5] == 1;
      uint64_t f = compare_logs(bad, "WallDriverEnter", i, g_log, want);
      f |= report_first(bad, "WallDriverEnter driver", i, &d, draw, sizeof d);
      f |= report_first(bad, "WallDriverEnter hero component", i, g_C, cWant, sizeof g_C);
      bad += f && !bad;
      fails += f;
    }
    result("driver vf11 0x13b2cc0 (base OnEnter patched)", N, bad,
           " (" + std::to_string(nAttach) + " attaches, " + std::to_string(nLine) + " web lines)");
  }
  {
    patch_call(0x13b2dd9, (void*)&o_proc);
    patch_call(0x13b2e05, (void*)&o_layerdone);
    patch_call(0x13b2eee, (void*)&o_resolveId);
    using Fn = MSABI uint8_t (*)(void*);
    auto fn = (Fn)RVA(0x13b2dc0);
    Rng r(11);
    uint64_t bad = 0, nRun = 0, nCrawl = 0, nIdle = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_driver(r, draw);
      random_proc(r, g_procRaw);
      ZipToWall w;
      std::memcpy(&w, g_procRaw, sizeof w);
      w.Done = r.chance(40), w.Leave = r.chance(40);
      std::memcpy(g_procRaw, &w, sizeof w);
      ZipToWallLocal d;
      std::memcpy(&d, draw, sizeof d);
      g_entId = d.Entity, g_lineId = ~d.Entity;
      g_entRes = r.chance(60), g_wallRun = r.chance(50);
      g_log.clear();
      const bool want = fn(draw);
      const std::vector<Ev> wlog = g_log;
      g_log.clear();
      PortDriver e;
      const bool got = WallCheckTransitions(d, w, e);
      for (auto& ev : wlog) {
        nRun += ev.op == 0x5c8;
        nCrawl += ev.op == 0x540;
        nIdle += ev.op == 0x530;
      }
      uint64_t f = compare_logs(bad, "WallCheckTransitions", i, g_log, wlog);
      if (got != want) {
        if (bad < 8) std::printf("WallCheckTransitions case %llu: %d want %d\n", (unsigned long long)i, got, want);
        f = 1;
      }
      f |= report_first(bad, "WallCheckTransitions driver", i, &d, draw, sizeof d);
      bad += f && !bad;
      fails += f;
    }
    result("driver vf12 0x13b2dc0", N, bad,
           " (" + std::to_string(nRun) + " wall run tries, " + std::to_string(nCrawl) + " crawls on the entity, " +
               std::to_string(nIdle) + " idle crawls)");
  }
  {
    patch_call(0x13b2f9d, (void*)&o_exitBase);
    patch_call(0x13b2fc9, (void*)&o_1060870);
    patch_call(0x13b2fd8, (void*)&o_105c530);
    patch_call(0x13b2fed, (void*)&o_f7e040);
    using Fn = MSABI void (*)(void*);
    auto fn = (Fn)RVA(0x13b2f90);
    Rng r(12);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N; i++) {
      random_driver(r, draw);
      ZipToWallLocal d;
      std::memcpy(&d, draw, sizeof d);
      g_hasC = r.chance(80);
      put(g_cache, 0x108, g_hasC ? (void*)g_C : nullptr);
      for (auto& b : g_C) b = (uint8_t)r.next();
      const std::vector<uint8_t> c0(g_C, g_C + sizeof g_C);
      alignas(16) static uint8_t cWant[sizeof g_C];
      g_log.clear();
      fn(draw);
      const std::vector<Ev> want = g_log;
      std::memcpy(cWant, g_C, sizeof g_C);
      std::memcpy(g_C, c0.data(), sizeof g_C);
      g_log.clear();
      elog(0x13a6ba0);
      PortDriver e;
      WallDriverOnExit(d, e);
      uint64_t f = compare_logs(bad, "WallDriverOnExit", i, g_log, want);
      f |= report_first(bad, "WallDriverOnExit driver", i, &d, draw, sizeof d);
      f |= report_first(bad, "WallDriverOnExit hero component", i, g_C, cWant, sizeof g_C);
      bad += f && !bad;
      fails += f;
    }
    result("driver vf13 0x13b2f90 (base OnExit patched)", N, bad);
  }
  return fails ? 1 : 0;
}
