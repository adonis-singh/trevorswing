// Oracle test of the HeroStateZipToPointLaunch processor's batch B parts in port/launch/proc.cpp: runs the
// original IssueAirSlingValidation 0x13a00d0 from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to
// Wine's ucrtbase.dll; the real processor vtable 0x5464540, so its vf+0xb0 runs) and the port on the same random
// states. The collision query and sweep calls are patched to loggers on both sides. Needs the game files.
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
#include "msm2/launch.h"
#include "msm2/launch_proc_enter.h"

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
  std::printf("proc_oracle %s: %llu cases%s, %llu mismatches -> %s\n", what, (unsigned long long)n, extra.c_str(),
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

// ---- IssueAirSlingValidation 0x13a00d0 --------------------------------------------------------------------

alignas(16) uint8_t g_actor[0x10];
Mat4 g_heroM;
const void* g_q;
uint32_t g_handle;
const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

MSABI void o_qinit(void* q, uint32_t type) {
  g_q = q;
  elog(0x2bcdee0, type);
}
MSABI void o_qflags(void* q, uint64_t a) { elog(0x2bd6cd0, q == g_q, a); }
MSABI void o_qexclude(void* q, void* actor) { elog(0x2bd6bc0, q == g_q, actor == g_actor); }
MSABI void o_qfree(void* q) { elog(0x2bd6b90, q == g_q); }
MSABI uint32_t* o_sweep(void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to, float radius,
                        uint8_t kind, const char* name) {
  elog(0x2c00900, vbits(*from), bits(from->z));
  elog(0x2c00901, vbits(*to), bits(to->z));
  const uint64_t ok = uint64_t(q == g_q) | uint64_t(q[0x14] & 1) << 1 |
                      uint64_t(name == (const char*)RVA(0x5464ab0)) << 2 |
                      uint64_t(world == *(void**)RVA(0x9f57530)) << 3;
  elog(0x2c00902, bits(radius) | uint64_t(kind) << 32, ok);
  *out = ++g_handle;
  return out;
}

#define NO(...) __VA_ARGS__ override { std::abort(); }
struct PortProc final : ProcEngine {
  // QueryEngine
  NO(Mat4 HeroMatrix()) NO(float TimeInPhase()) NO(bool LayerDone()) NO(bool NearEnd(float))
  NO(bool TargetVelocity(Vec3*))
  // ProcEngine
  NO(float TimeToTarget()) NO(bool Layer0Phase(float*)) NO(float RequestedDuration()) NO(void ZipSpeedSetup())
  NO(void IntroAttach()) NO(Vec3 MoverVelocity()) NO(bool TrackerVelocity(Vec3*)) NO(float MoverHeight())
  NO(float MoverF6dc()) NO(void PlantedMessages()) NO(void WindowDetach()) NO(uint8_t TargetKind())
  NO(void SetGraphHash(uint32_t, uint32_t)) NO(void BendableNotify()) NO(void WarpInit()) NO(void TrackerLedge())
  NO(void GraphFlag()) NO(void HeroF32780()) NO(void ObjSetFlag(uint32_t, bool)) NO(bool TrackerPoint(Vec3*))
  NO(Quat LayerRootQuat()) NO(void GraphRootPose(Quat*, Vec3*)) NO(bool IntroProbeHit(ZipToPointLaunch&))
  NO(float TimeInState()) NO(Vec3 GraphRootVelocity()) NO(Vec3 ClipRootMotion())
  NO(bool RequestFacing(Vec3*, const FacingRequest&)) NO(void ApplyHold(const HoldStep&))
  NO(void HeroMove(const FlightStep&)) NO(void MoverMove(const RootStep&)) NO(uint32_t GraphHash(uint32_t))
  NO(bool WindowClipRange(uint32_t, float*)) NO(void FlightDoneMessage(uint32_t)) NO(WarpEngine& Warp())
  NO(void TargetNotify()) NO(void MoverTimeScales()) NO(Layer0Inst Layer0Instance()) NO(RootDelta ClipRootDelta())
  NO(RootDelta Layer0Root(float, float)) NO(RootDelta GraphRoot(float, float)) NO(Vec3 ActorPosition())
  NO(void WallNormalSet(const Vec3&)) NO(void PhaseSounds())
  // The query 0x2bcdee0(q, 5), 0x2bd6cd0(q, 0), 0x2bd6bc0(q, hero) before the first sweep; the caller logs the
  // release 0x2bd6b90 after the last.
  uint32_t SlingSweep(const Vec3& a, const Vec3& b, float r) override {
    if (g_log.empty()) {
      elog(0x2bcdee0, 5);
      elog(0x2bd6cd0, 1, 0);
      elog(0x2bd6bc0, 1, 1);
    }
    elog(0x2c00900, vbits(a), bits(a.z));
    elog(0x2c00901, vbits(b), bits(b.z));
    elog(0x2c00902, bits(r) | 2ull << 32, 0xd);
    return ++g_handle;
  }
};

// Random processor bytes (every dword a float) with the real vtable and the actor; EntryVel, Target and the hero
// matrix also take the degenerate cases of the target straight above (XZ distance 0) and just 0.2 above.
void random_sling(Rng& r, uint8_t* raw, float* dt, Mat4* hero) {
  for (size_t o = 0; o < sizeof(ZipToPointLaunch); o += 4) put(raw, o, r.f(50.0f));
  put(raw, 0, (void*)RVA(0x5464540));
  put(raw, 0x10, (void*)g_actor);
  ZipToPointLaunch p;
  std::memcpy(&p, raw, sizeof p);
  const bool noMatrix = r.chance(10);
  g_heroM = r.rot(10, 50.0f);
  put(g_actor, 0, noMatrix ? nullptr : (void*)&g_heroM);
  *hero = noMatrix ? kIdentity : g_heroM;
  *dt = r.chance(5) ? 0.0f : r.chance(5) ? r.f(1.0f) : r.uni(0.0f, 0.05f);
  p.EntryVel = r.chance(10) ? Vec3{0.0f, r.f(30.0f), 0.0f} : r.v(30.0f);
  Mat4 T = r.rot(10, 50.0f);
  const Vec4& h = hero->r[3];
  switch (r.next() % 4) {
    case 0:
      T.r[3] = {h.x + r.f(3.0f), h.y + r.f(6.0f), h.z + r.f(3.0f), 1.0f};
      break;
    case 1:
      if (r.chance(50)) p.EntryVel.x = p.EntryVel.z = 0.0f;
      T.r[3] = {h.x, h.y + r.uni(-2.0f, 8.0f), h.z, 1.0f};
      break;
    case 2: {
      const float k2 = *dt + *dt;
      T.r[3] = {h.x + r.f(3.0f), (p.EntryVel.y * k2 + (h.y + 1.0f)) + (r.chance(50) ? 0.2f : r.uni(0.19f, 0.21f)),
                h.z + r.f(3.0f), 1.0f};
      break;
    }
    default:
      break;
  }
  std::memcpy(p.Target, &T, sizeof T);
  std::memcpy(raw, &p, sizeof p);
}

// ---- OnExit 0x139a7a0 ------------------------------------------------------------------------------------

// The objects behind the cache pointers; each is null in some cases. Handles 7 (target), 9 (custom actor) and 5
// (web line) resolve.
alignas(16) uint8_t g_cache[0x300], g_hero[0x100], g_mover[0x800], g_hmm[0x10], g_tracker[0x10], g_graph[0x10],
    g_rider[0x10], g_pathc[0x10], g_exclc[0x400], g_ent[0x10], g_cact[0x10], g_wl[0x10], g_2a8[0x100], g_msg[0x140];
void* g_vtable[0x60];
struct FakeObj {
  void** vt;
} g_sig, g_obj;
void* g_sigvt[16];
void* g_objvt[16];
bool g_hasPath;
const uint32_t kHeroId = 0x1234567;

MSABI void o_base(void*, void*, void*) { elog(0x3674a80, 0, 0); }
MSABI void o_mflags(void* hero) {
  elog(0x119e210, hero == g_hero);
  g_mover[0x77c] &= 0x5f;
}
MSABI void* o_comp(void*, void* cls) {
  if (cls == (void*)RVA(0xc22b210)) return g_hmm;
  if (cls == (void*)RVA(0xae9d900)) return g_hasPath ? g_pathc : nullptr;
  if (cls == (void*)RVA(0xbe27550)) return g_exclc;
  std::abort();
}
MSABI void o_set1(void* c, float v) { elog(0x350c8e0, c == g_hmm, bits(v)); }
MSABI void o_set2(void* c, float v) { elog(0x350cab0, c == g_hmm, bits(v)); }
MSABI void o_set3(void* c, float v) { elog(0x350c7e0, c == g_hmm, bits(v)); }
MSABI void o_set4(void* c, float v) { elog(0x350cbb0, c == g_hmm, bits(v)); }
MSABI void o_up(void* dst, const Vec3* up) { elog(0x3509be0, dst == g_mover + 0x5f4, vbits(*up) ^ bits(up->z)); }
MSABI void* o_rider(void* m) { return m == g_mover ? g_rider : nullptr; }
MSABI void o_release(void* r, uint32_t keep) { elog(0x3533ce0, r == g_rider, keep); }
MSABI void* o_resolve(const uint32_t* h) { return *h == 7 ? g_ent : *h == 9 ? g_cact : nullptr; }
MSABI uint32_t* o_heroid(void*, uint32_t* out) {
  *out = kHeroId;
  return out;
}
MSABI void o_texit(void* c, uint32_t id) { elog(0xba4280, c == g_pathc, id); }
MSABI void o_mmexit(void* h) { elog(0x350cd30, h == g_hmm); }
MSABI void o_trk(void* t) { elog(0xf2f430, t == g_tracker); }
MSABI void o_restart(void* g, uint32_t layer) { elog(0x28cb150, g == g_graph, layer); }
MSABI void o_sig(void* o, uint32_t id, uint32_t b) { elog(0x60058, o == &g_sig, id | uint64_t(b) << 32); }
MSABI void o_vf36(void*, uint8_t stop) { elog(0x139cf50, stop); }
MSABI void* o_wl(const uint32_t* h) { return *h == 5 ? g_wl : nullptr; }
MSABI void o_wl1(void* h, uint32_t a) { elog(0x1465100, h == g_wl, a); }
MSABI void o_wl2(void* h, uint32_t a) { elog(0x1465110, h == g_wl, a); }
MSABI void o_cact(void* dst, void* ent) { elog(0x2bd7300, dst == g_exclc + 0x3bc, ent == g_cact); }
MSABI void o_obj(void* o, uint32_t flags) { elog(0xa8058, o == &g_obj, flags); }
MSABI void o_hash(void* g, uint32_t var, uint32_t val) { elog(0x28ce990, g == g_graph, var | uint64_t(val) << 32); }
MSABI void* o_msg(void* list, uint32_t type, uint32_t id) {
  elog(0x2a3eea0, list == (void*)RVA(0xbb51c20), type | uint64_t(id) << 32);
  return g_msg;
}

struct PortExit final : ProcExitEngine {
  static void* cache(size_t o) { return at<void*>(g_cache, o); }
  static bool resolves(uint32_t h) { return h == 7 || h == 9; }
  void BaseExit() override { elog(0x3674a80, 0, 0); }
  uint8_t* Mover() override { return (uint8_t*)cache(0xf8); }
  void MoverFlagsClear() override { o_mflags(g_hero); }
  void MoverTimeScales() override {
    for (uint64_t f : {0x350c8e0, 0x350cab0, 0x350c7e0, 0x350cbb0}) elog(f, 1, bits(3.0f));
  }
  void MoverUp(const Vec3& up) override { elog(0x3509be0, 1, vbits(up) ^ bits(up.z)); }
  void RiderRelease() override { elog(0x3533ce0, 1, 0); }
  void TargetExit() override {
    if (resolves(target) && g_hasPath) elog(0xba4280, 1, kHeroId);
  }
  void MoverManagerExit() override {
    if (cache(0xf0)) elog(0x350cd30, 1);
  }
  void TrackerExit() override {
    if (cache(0x250)) elog(0xf2f430, 1);
  }
  void GraphRestart() override {
    if (cache(0x50)) elog(0x28cb150, 1, 0);
  }
  void Signal(uint32_t id) override {
    if (cache(0x60)) elog(0x60058, 1, id | 2ull << 32);
  }
  void PhaseSounds(bool stop) override { elog(0x139cf50, stop); }
  bool WebLineRelease() override {
    if (webLine != 5) return false;
    elog(0x1465100, 1, 1);
    elog(0x1465110, 1, 0);
    return true;
  }
  void CustomActorExit() override {
    if (resolves(custom)) elog(0x2bd7300, 1, custom == 9);
  }
  void ObjClear(uint32_t flags) override {
    if (cache(0xa8)) elog(0xa8058, 1, flags);
  }
  void Flag2a8() override {
    if (uint8_t* o = (uint8_t*)cache(0x2a8)) o[0x88] |= 8;
  }
  void GraphHash(uint32_t var, uint32_t value) override {
    if (cache(0x50)) elog(0x28ce990, 1, var | uint64_t(value) << 32);
  }
  void ExitMessage(uint32_t t) override {
    elog(0x2a3eea0, 1, 0x7a29b704 | uint64_t(kHeroId) << 32);
    put(g_msg, 0x138, t);
    put(g_msg, 8, at<uint64_t>(g_msg, 8) | 0x200);
    put(g_msg, 0x18, at<uint64_t>(g_msg, 0x18) | 0x200);
  }
  uint32_t target = 0, custom = 0, webLine = 0;
};

void random_exit(Rng& r, uint8_t* raw, void** next) {
  for (size_t o = 0; o < sizeof(ZipToPointLaunch); o += 4) put(raw, o, (uint32_t)r.next());
  put(raw, 0, (void*)g_vtable);
  put(raw, 0x10, (void*)g_hero);
  put(raw, 0xf0, (void*)g_cache);
  for (size_t o : {0x4fd, 0x500, 0x507, 0x50f, 0x517})
    raw[o] = r.chance(40) ? 0 : r.chance(50) ? 1 : (uint8_t)r.next();
  put(raw, 0x100, uint32_t(r.chance(60) ? 7 : r.next() % 16));
  put(raw, 0x23c, uint32_t(r.chance(60) ? 9 : r.next() % 16));
  put(raw, 0x244, uint32_t(r.chance(60) ? 5 : r.next() % 16));
  for (size_t o = 0; o < sizeof g_hero; o += 4) put(g_hero, o, (uint32_t)r.next());
  put(g_hero, 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  for (size_t o = 0; o < sizeof g_mover; o += 4) put(g_mover, o, (uint32_t)r.next());
  for (size_t o = 0; o < sizeof g_2a8; o += 4) put(g_2a8, o, (uint32_t)r.next());
  for (size_t o = 0; o < sizeof g_msg; o += 4) put(g_msg, o, (uint32_t)r.next());
  std::memset(g_cache, 0, sizeof g_cache);
  const std::pair<size_t, void*> ptrs[] = {{0xf8, g_mover}, {0xf0, g_hmm},  {0x250, g_tracker}, {0x50, g_graph},
                                           {0x60, &g_sig},  {0xa8, &g_obj}, {0x2a8, g_2a8}};
  for (auto [o, ptr] : ptrs) put(g_cache, o, r.chance(85) ? ptr : nullptr);
  g_hasPath = r.chance(70);
  const uint64_t k = r.next() % 4;
  *next = k == 0 ? nullptr : k == 1 ? (void*)RVA(0xb244ea0) : (void*)RVA(0xb245e90);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 300000;
  load_images();
  thread_setup();
  uint64_t fails = 0;
  // Startup initialiser completing the 4x4 identity at 0xa019980 (the hero matrix without one).
  ((MSABI void (*)())RVA(0x294fa0))();

  {
    patch_call(0x13a0319, (void*)&o_qinit);
    patch_call(0x13a032a, (void*)&o_qflags);
    patch_call(0x13a0337, (void*)&o_qexclude);
    patch_call(0x13a0381, (void*)&o_sweep);
    patch_call(0x13a03c0, (void*)&o_sweep);
    patch_call(0x13a03d2, (void*)&o_qfree);
    using Fn = MSABI void (*)(void*, float);
    auto fn = (Fn)RVA(0x13a00d0);
    Rng r(1);
    uint64_t bad = 0, pulled = 0;
    PortProc e;
    for (uint64_t i = 0; i < N; i++) {
      alignas(16) uint8_t raw[sizeof(ZipToPointLaunch)];
      float dt;
      Mat4 hero;
      random_sling(r, raw, &dt, &hero);
      ZipToPointLaunch p;
      std::memcpy(&p, raw, sizeof p);
      g_log.clear();
      g_handle = 0;
      fn(raw, dt);
      const std::vector<Ev> want = g_log;
      g_log.clear();
      g_handle = 0;
      AirSlingValidation(p, hero, dt, e);
      elog(0x2bd6b90, 1);
      pulled += want.size() > 4 && uint32_t(want[4].a) != bits(p.Target[3][0]);
      uint64_t f = compare_logs(bad, "AirSlingValidation", i, g_log, want);
      if (!f) f = report_first(bad, "AirSlingValidation processor", i, &p, raw, sizeof p);
      fails += f;
    }
    result("IssueAirSlingValidation 0x13a00d0", N, bad, " (" + std::to_string(pulled) + " ends moved toward the hero)");
  }

  {
    const std::pair<uint64_t, void*> sites[] = {
        {0x139a7c4, (void*)&o_base},    {0x139a7f5, (void*)&o_mflags},  {0x139a838, (void*)&o_comp},
        {0x139a843, (void*)&o_comp},    {0x139a85a, (void*)&o_set1},    {0x139a866, (void*)&o_set2},
        {0x139a872, (void*)&o_set3},    {0x139a87e, (void*)&o_set4},    {0x139a8c7, (void*)&o_up},
        {0x139a8cf, (void*)&o_rider},   {0x139a8d9, (void*)&o_release}, {0x139a8e5, (void*)&o_resolve},
        {0x139a907, (void*)&o_comp},    {0x139a912, (void*)&o_comp},    {0x139a92a, (void*)&o_heroid},
        {0x139a934, (void*)&o_texit},   {0x139a94c, (void*)&o_mmexit},  {0x139a96d, (void*)&o_trk},
        {0x139a995, (void*)&o_restart}, {0x139a9ec, (void*)&o_wl},      {0x139aa03, (void*)&o_wl1},
        {0x139aa0d, (void*)&o_wl2},     {0x139aa20, (void*)&o_resolve}, {0x139aa4e, (void*)&o_comp},
        {0x139aa59, (void*)&o_comp},    {0x139aa68, (void*)&o_cact},    {0x139aac9, (void*)&o_hash},
        {0x139aae6, (void*)&o_heroid},  {0x139ab30, (void*)&o_msg}};
    for (auto [s, f] : sites) patch_call(s, f);
    std::memcpy(g_vtable, (void*)RVA(0x5464540), sizeof g_vtable);
    g_vtable[0x120 / 8] = (void*)&o_vf36;
    g_sigvt[0x58 / 8] = (void*)&o_sig;
    g_objvt[0x58 / 8] = (void*)&o_obj;
    g_sig.vt = g_sigvt;
    g_obj.vt = g_objvt;
    using Fn = MSABI void (*)(void*, void*, void*);
    auto fn = (Fn)RVA(0x139a7a0);
    Rng r(2);
    uint64_t bad = 0, msgs = 0;
    PortExit e;
    for (uint64_t i = 0; i < N; i++) {
      alignas(16) uint8_t raw[sizeof(ZipToPointLaunch)];
      void* next;
      random_exit(r, raw, &next);
      ZipToPointLaunch p;
      std::memcpy(&p, raw, sizeof p);
      uint8_t mover0[sizeof g_mover], a2a8[sizeof g_2a8], msg0[sizeof g_msg];
      std::memcpy(mover0, g_mover, sizeof g_mover);
      std::memcpy(a2a8, g_2a8, sizeof g_2a8);
      std::memcpy(msg0, g_msg, sizeof g_msg);
      g_log.clear();
      fn(raw, next, nullptr);
      const std::vector<Ev> want = g_log;
      uint8_t moverW[sizeof g_mover], a2a8W[sizeof g_2a8], msgW[sizeof g_msg];
      std::memcpy(moverW, g_mover, sizeof g_mover);
      std::memcpy(a2a8W, g_2a8, sizeof g_2a8);
      std::memcpy(msgW, g_msg, sizeof g_msg);
      std::memcpy(g_mover, mover0, sizeof g_mover);
      std::memcpy(g_2a8, a2a8, sizeof g_2a8);
      std::memcpy(g_msg, msg0, sizeof g_msg);
      g_log.clear();
      e.target = p.TargetHandle, e.custom = p.CustomActor, e.webLine = p.HeroComp1c;
      const ExitTo to = !next ? ExitTo::None : next == (void*)RVA(0xb244ea0) ? ExitTo::Fall : ExitTo::Other;
      ProcOnExit(p, to, {0.0f, 1.0f, 0.0f}, e);
      msgs += to != ExitTo::None;
      uint64_t f = compare_logs(bad, "ProcOnExit", i, g_log, want);
      if (!f) f = report_first(bad, "ProcOnExit processor", i, &p, raw, sizeof p);
      if (!f) f = report_first(bad, "ProcOnExit mover", i, g_mover, moverW, sizeof g_mover);
      if (!f) f = report_first(bad, "ProcOnExit [cache+0x2a8]", i, g_2a8, a2a8W, sizeof g_2a8);
      if (!f) f = report_first(bad, "ProcOnExit message", i, g_msg, msgW, sizeof g_msg);
      fails += f;
    }
    result("OnExit 0x139a7a0", N, bad, " (" + std::to_string(msgs) + " with a next state)");
  }
  return fails ? 1 : 0;
}
