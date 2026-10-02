// Oracle test of port/camerashake: runs the original camera shake reset 0x2989e90 (with the config constructor
// 0x3050360), init 0x2989f80 (with the config copy 0x304fdc0), stop 0x2989a40 / 0x298a130, tick 0x298a170, envelope
// 0x2989700 (with EngineCos 0x3126af0 and apply) and apply 0x2989090 (with MatrixToQuat 0x3123850,
// QuatFromAxisAngle 0x31235c0, QuatToMatrix4 0x311e5a0 and ucrtbase sinf) from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to
// Wine's ucrtbase.dll), and the port on the same random instances. Patched: Xorshift128, the name copy 0x30822a0,
// the source entity lookup 0x28a8970 and the viewport camera 0x2985240. Compared: the instance's values (config
// fields, +0x250..+0x2b0), the camera transform and tick's result. Then the traversal shaker 0xf812e0, 0xf80e00
// and 0xf80e50 with the hero's objects and the camera manager faked at their call sites. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../math/pe.h"
#include "msm2/camera_shake.h"
#include "msm2/traversal_shaker.h"

using namespace msm2;
using namespace msm2::camerashake;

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
};

uint64_t report_first(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8) {
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a = 0, b = 0;
      std::memcpy(&a, (const uint8_t*)got + o, std::min<size_t>(4, n - o));
      std::memcpy(&b, (const uint8_t*)want + o, std::min<size_t>(4, n - o));
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  }
  return 1;
}

// The instance's values: the config fields (headers and padding are the original's change masks) and
// +0x250..+0x2b0.
struct Values {
  uint8_t config[0x18];
  float curves[27];
  uint8_t state[0x60];
};
Values values(const void* inst) {
  const auto* b = static_cast<const uint8_t*>(inst);
  Values v;
  std::memcpy(v.config, b + 0x20, sizeof v.config);
  std::memset(v.config + 0x16, 0, 2);
  int k = 0;
  for (int axis : {0x40, 0xf0, 0x1a0})
    for (int curve : {0x20, 0x50, 0x80}) {
      std::memcpy(&v.curves[k], b + axis + curve + 0x20, 12);
      k += 3;
    }
  std::memcpy(v.state, b + 0x250, sizeof v.state);
  return v;
}

void randomData(Rng& r, Data& d) {
  for (size_t k = 0; k < sizeof d; k++) reinterpret_cast<uint8_t*>(&d)[k] = (uint8_t)r.next();
  d.FadeinDuration = r.chance(10) ? 0.0f : r.pos(0.5f);
  d.Duration = r.chance(40) ? -1.0f : r.pos(3.0f);
  d.FadeoutDuration = r.chance(10) ? r.uni(0.0f, 0.0002f) : r.pos(1.0f);
  d.ReferenceFOV = r.chance(50) ? 0.0f : r.chance(5) ? r.uni(0.0f, 0.02f) : r.pos(90.0f);
  d.ReferenceScaleMax = r.pos(3.0f);
  d.UseRandomBaseOffset = r.chance(50), d.OverrideViewportBlocking = r.chance(50);
  d.FilterType = (uint32_t)r.next() % 3;
  for (CurveData* a : {&d.X, &d.Y, &d.Z})
    for (Curve* c : {&a->One, &a->Two, &a->Three}) {
      c->Magnitude = r.chance(20) ? 0.0f : r.chance(1) ? r.f(1.0f) : r.uni(-1.0f, 1.0f);
      c->Frequency = r.chance(1) ? r.f(1000.0f) : r.uni(0.0f, 20.0f);
      c->Offset = r.chance(1) ? r.f(1.0f) : r.uni(-1.0f, 1.0f);
    }
}

void randomInstance(Rng& r, Instance& s) {
  for (size_t k = 0; k < sizeof s; k++) reinterpret_cast<uint8_t*>(&s)[k] = (uint8_t)r.next();
  randomData(r, s.Config);
  for (int i = 0; i < 4; i++) {
    s.Clock[i] = r.chance(10) ? 0.0f : r.pos(5.0f);
    s.Time[i] = r.chance(10) ? r.f(100.0f) : r.pos(5.0f);
  }
  s.Amplitude = r.chance(30) ? 1.0f : r.f(1.5f);
  s.TimeRate = r.chance(30) ? 1.0f : r.f(2.0f);
  s.BaseOffset = r.chance(5) ? r.f(1.0f) : r.uni(0.0f, 1.0f);
  s.TickFrame = (int32_t)(r.next() % 4);
  s.PendingDt = r.chance(30) ? 0.0f : r.pos(0.05f);
  s.FadeIn = r.chance(10) ? 0.0f : r.pos(0.5f);
  if (r.chance(50)) {
    s.InnerRadius = s.OuterRadius = -1.0f;
  } else {
    s.InnerRadius = r.chance(10) ? -1.0f : r.pos(30.0f);
    s.OuterRadius = r.chance(15) ? s.InnerRadius + r.uni(-0.0001f, 0.0001f) : r.chance(10) ? -1.0f : r.pos(60.0f);
  }
  s.Source = r.chance(10) ? r.v(100.0f) : Vec3{r.uni(-50, 50), r.uni(-50, 50), r.uni(-50, 50)};
}

Mat4 randomTransform(Rng& r) {
  Mat4 m;
  if (r.chance(10)) {
    for (auto& row : m.r) row = {r.f(2.0f), r.f(2.0f), r.f(2.0f), r.f(2.0f)};
    return m;
  }
  Quat q{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = __builtin_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (l > 1e-3f) q = {q.x / l, q.y / l, q.z / l, q.w / l};
  m = QuatToMat4(q);
  m.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), r.chance(90) ? 1.0f : r.f(2.0f)};
  return m;
}

uint32_t g_random;
MSABI uint32_t o_random() { return g_random; }

alignas(16) uint8_t g_entity[0x40];
void* g_entitySlot;
bool g_entityLive;
MSABI void* o_entity(const uint32_t*) { return g_entityLive ? &g_entitySlot : nullptr; }
alignas(16) uint8_t g_camera[0x40];
uint32_t g_cameraViewport;
MSABI void* o_camera(void* mgr, void*, uint32_t vp, uint32_t a, uint8_t b) {
  if (mgr != (void*)RVA(0x9efee10) || a != 0 || b != 1) std::abort();
  g_cameraViewport = vp;
  return g_camera;
}

// ---- HeroTraversalCameraShaker 0xf812e0: the hero's objects as the update reads them ----

// The camera manager calls of one update, logged by both sides.
struct ShakerCall {
  int kind;  // 0 resolve, 1 spawn, 2 dive-to-swing spawn, 3 release, 4 stop flagged
  uint32_t handle, fade;
  bool operator==(const ShakerCall&) const = default;
};
struct FakeWorld final : ShakerWorld {
  Instance pool[4];
  uint32_t handles[4];
  uint32_t next;
  ShakerCall log[16];
  int nLog;
  void add(int kind, uint32_t h, float fade) {
    if (nLog == 16) std::abort();
    log[nLog++] = {kind, h, __builtin_bit_cast(uint32_t, fade)};
  }
  Instance* Resolve(uint32_t h) override {
    add(0, h, 0.0f);
    for (int k = 0; k < 4; k++)
      if (h && handles[k] == h) return &pool[k];
    return nullptr;
  }
  uint32_t Spawn(bool diveToSwing) override {
    const uint32_t h = next;
    next += 2;
    add(diveToSwing ? 2 : 1, h, 0.0f);
    for (int k = 0; k < 4; k++)
      if (!handles[k]) {
        handles[k] = h;
        break;
      }
    return h;
  }
  void Release(uint32_t h, float fade) override { add(3, h, fade); }
  void StopFlagged() override { add(4, 0, 0.0f); }
};

FakeWorld* g_world;
const ShakerIn* g_in;
alignas(16) uint8_t g_shCfg[0x200], g_shHtm[0x900], g_shTracker[0x800], g_shSwing[0x600], g_shGlide[0x600],
    g_shSling[0x200], g_shRumble[0x40], g_shMsg[0x200], g_shState[0x10];
uint64_t g_shAssetLoop, g_shAssetDive;
uint32_t g_shActorHandle, g_shRumbleCalls, g_shRumbleValue, g_shMsgCalls;
Vec3 g_shVel;

MSABI void* o_shConfig(void*) { return g_shCfg; }
MSABI void* o_shState(void*) { return g_shState; }
MSABI uint8_t o_shIsA(void* obj, uint64_t cls) {
  if (obj != g_shState) std::abort();
  if (cls == RVA(0xb24b740)) return g_in->Swing;
  if (cls == RVA(0xb2492b0)) return g_in->Slingshot;
  std::abort();
}
MSABI uint8_t o_shHeroCamera(void*) { return g_in->HeroCamera; }
MSABI void* o_shVel(void*, void*, uint64_t) {
  g_shVel = g_in->Velocity;
  return &g_shVel;
}
MSABI float o_shSpeed(void*, float window, uint8_t a, uint64_t b) {
  if (window != 3.0f || a != 1 || b != 0) std::abort();
  return g_in->Speed;
}
MSABI float o_shBlendProgress(void* mgr, int vp, uint32_t) {
  if (mgr != (void*)RVA(0x9efee10) || vp != 0) std::abort();
  return g_in->BlendProgress;
}
MSABI float o_shBlendRemaining(void* mgr, int vp) {
  if (mgr != (void*)RVA(0x9efee10) || vp != 0) std::abort();
  return g_in->BlendRemaining;
}
MSABI void o_shRelease(void*, uint32_t h, float fade) { g_world->add(3, h, fade); }
MSABI void o_shStopFlagged(void* mgr) {
  if (mgr != (void*)RVA(0x9efee10)) std::abort();
  g_world->add(4, 0, 0.0f);
}
MSABI uint32_t* o_shSpawn(void*, uint32_t* out, uint64_t asset, const char*, uint8_t stopPrev, uint8_t flag) {
  const bool dive = asset == g_shAssetDive;
  if ((!dive && asset != g_shAssetLoop) || stopPrev != dive || flag != 0) std::abort();
  *out = g_world->Spawn(dive);
  return out;
}
MSABI void* o_shResolve(const uint32_t* h) { return g_world->Resolve(*h); }
MSABI void* o_shComponent(void*, uint64_t cls) {
  if (cls == RVA(0xb24b850)) return g_in->HasSwing ? g_shSwing : nullptr;
  if (cls == RVA(0xb2600d0)) return g_in->HasGlide ? g_shGlide : nullptr;
  if (cls == RVA(0xb2493b0)) return g_in->HasSlingshot ? g_shSling : nullptr;
  if (cls == RVA(0xc0db720)) return g_in->HasRumble ? g_shRumble : nullptr;
  std::abort();
}
MSABI void o_shSweep(void* comp, uint64_t* out, float* angle, uint8_t, uint64_t) {
  if (comp != g_shSwing) std::abort();
  *out = 0;
  *angle = g_in->SwingAngle;
}
MSABI uint32_t* o_shActorHandle(void*, uint32_t*) { return &g_shActorHandle; }
MSABI void* o_shMessage() {
  g_shMsgCalls++;
  return g_shMsg;
}
void* g_shHpc;
MSABI void* o_shPointerCache(void*) { return g_shHpc; }
MSABI void o_shRumble(void* comp, uint32_t, float value) {
  if (comp != g_shRumble) std::abort();
  g_shRumbleCalls++;
  g_shRumbleValue = __builtin_bit_cast(uint32_t, value);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 1000000;
  load_images();
  thread_setup();
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  patch_call(0x2989eb1, (void*)&o_random);
  for (uint64_t site : {0x298a0da, 0x298a0fb}) patch_call(site, (void*)&stub_void);
  patch_call(0x2989766, (void*)&o_entity);
  patch_call(0x29897d3, (void*)&o_camera);
  g_entitySlot = g_entity;
  auto reset = (MSABI void (*)(void*))RVA(0x2989e90);
  auto init = (MSABI void (*)(void*, uint32_t, const void*, const void*, uint8_t))RVA(0x2989f80);
  auto stop = (MSABI void (*)(void*, float))RVA(0x2989a40);
  auto stopKeep = (MSABI void (*)(void*))RVA(0x298a130);
  auto tick = (MSABI uint64_t (*)(void*, int, float))RVA(0x298a170);
  auto envelope = (MSABI void (*)(void*, uint32_t, void*, float))RVA(0x2989700);
  auto apply = (MSABI void (*)(void*, void*, int, float))RVA(0x2989090);
  int32_t* frameCounter = (int32_t*)RVA(0xc10e708);
  uint64_t fails = 0;

  {
    Rng r(1);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N / 10; i++) {
      Instance s;
      randomInstance(r, s);
      alignas(16) Instance o = s;
      g_random = (uint32_t)r.next();
      reset(&o);
      Reset(s, g_random);
      const Values got = values(&s), want = values(&o);
      fails += report_first(bad, "0x2989e90 Reset", i, &got, &want, sizeof got);
    }
    std::printf("shake_oracle reset 0x2989e90: %llu cases, %llu mismatches -> %s\n", (unsigned long long)(N / 10),
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(2);
    uint64_t bad = 0, nRestart = 0, nParams = 0;
    for (uint64_t i = 0; i < N; i++) {
      Instance s;
      randomInstance(r, s);
      s.ViewportMask = r.chance(70) ? (uint32_t)(r.next() % 16) : (uint32_t)r.next();
      Data d;
      randomData(r, d);
      const uint32_t mask = r.chance(10) ? 0u : r.chance(80) ? 1u << (r.next() % 4) : (uint32_t)r.next();
      const bool restart = r.chance(50);
      // 0x2987410's parameter block: scale, inner, outer, source, entity, name, flag.
      alignas(8) uint8_t block[0x30] = {};
      const bool withParams = r.chance(70);
      Params p{r.f(1.5f), r.chance(50) ? -1.0f : r.pos(20.0f), r.chance(50) ? -1.0f : r.pos(40.0f),
               r.v(100.0f), (uint32_t)r.next(), r.chance(50)};
      std::memcpy(block, &p.Scale, 4), std::memcpy(block + 4, &p.InnerRadius, 4);
      std::memcpy(block + 8, &p.OuterRadius, 4), std::memcpy(block + 0xc, &p.Source, 12);
      std::memcpy(block + 0x18, &p.SourceEntity, 4);
      const char* name = r.chance(50) ? "Point Launch Flight" : nullptr;
      std::memcpy(block + 0x20, &name, 8);
      block[0x28] = p.Flag;
      alignas(16) Instance o = s;
      init(&o, mask, &d, withParams ? block : nullptr, restart);
      Init(s, mask, d, withParams ? &p : nullptr, restart);
      const Values got = values(&s), want = values(&o);
      fails += report_first(bad, "0x2989f80 Init", i, &got, &want, sizeof got);
      nRestart += mask && restart && o.FadeIn != d.FadeinDuration;
      nParams += mask && withParams;
    }
    std::printf("shake_oracle init 0x2989f80: %llu cases (%llu restarted fade-ins, %llu with parameters), %llu "
                "mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nRestart, (unsigned long long)nParams,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(6);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N / 10; i++) {
      Instance s;
      randomInstance(r, s);
      const float fadeout = r.pos(1.0f);
      alignas(16) Instance o = s, k = s;
      stop(&o, fadeout);
      stopKeep(&k);
      Instance sk = s;
      Stop(s, fadeout);
      Stop(sk, sk.Config.FadeoutDuration);
      const Values got = values(&s), want = values(&o), gotKeep = values(&sk), wantKeep = values(&k);
      fails += report_first(bad, "0x2989a40 Stop", i, &got, &want, sizeof got);
      fails += report_first(bad, "0x298a130 Stop", i, &gotKeep, &wantKeep, sizeof gotKeep);
    }
    std::printf("shake_oracle stop 0x2989a40 / 0x298a130: %llu cases, %llu mismatches -> %s\n",
                (unsigned long long)(N / 10), (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(3);
    uint64_t bad = 0, nDone = 0, nStep = 0;
    for (uint64_t i = 0; i < N; i++) {
      Instance s;
      randomInstance(r, s);
      const int vp = (int)(r.next() % 4);
      if (r.chance(20)) s.Clock[vp] = s.FadeIn + s.Config.FadeoutDuration + s.Config.Duration;
      const float dt = r.chance(10) ? r.f(0.001f) : r.uni(0.0f, 0.05f);
      const int32_t frame = r.chance(30) ? s.TickFrame : (int32_t)(r.next() % 4);
      *frameCounter = frame;
      const int32_t lastFrame = s.TickFrame;
      alignas(16) Instance o = s;
      const uint8_t want = (uint8_t)tick(&o, vp, dt);
      const uint8_t got = Tick(s, vp, dt, frame);
      uint64_t f = report_first(bad, "0x298a170 Tick result", i, &got, &want, 1);
      const Values gv = values(&s), wv = values(&o);
      f |= report_first(bad, "0x298a170 Tick", i, &gv, &wv, sizeof gv);
      fails += f;
      nDone += want;
      nStep += !want && frame != lastFrame;
    }
    std::printf("shake_oracle tick 0x298a170: %llu cases (%llu done, %llu clock steps), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nDone, (unsigned long long)nStep, (unsigned long long)bad,
                bad ? "FAIL" : "PASS");
  }

  {
    Rng r(4);
    uint64_t bad = 0, nIdentity = 0;
    for (uint64_t i = 0; i < N; i++) {
      Instance s;
      randomInstance(r, s);
      const int vp = (int)(r.next() % 4);
      const float a = r.chance(10) ? r.f(3.0f) : r.uni(0.0f, 1.0f);
      Mat4 m = randomTransform(r), want = m;
      alignas(16) Instance o = s;
      apply(&o, &want, vp, a);
      Apply(s, m, vp, a);
      fails += report_first(bad, "0x2989090 Apply", i, &m, &want, sizeof m);
      nIdentity += want.r[0].x == 1.0f && want.r[1].y == 1.0f && want.r[2].z == 1.0f;
    }
    std::printf("shake_oracle apply 0x2989090: %llu cases (%llu identity rotations), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nIdentity, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    Rng r(5);
    uint64_t bad = 0, nShaken = 0, nDistance = 0, nFov = 0, nFadeIn = 0, nFadeOut = 0;
    for (uint64_t i = 0; i < N; i++) {
      Instance s;
      randomInstance(r, s);
      const uint32_t vp = r.chance(5) ? (uint32_t)(r.next() % 8) : (uint32_t)(r.next() % 4);
      const float fov = r.chance(30) ? r.f(2.0f) : r.uni(0.5f, 1.5f);
      Mat4 m = randomTransform(r), want = m;
      const Mat4 before = m;
      g_entityLive = r.chance(30);
      const Vec3 entityPos = r.v(100.0f), cameraPos = r.chance(30) ? s.Source : r.v(100.0f);
      std::memcpy(g_entity + 0x30, &entityPos, 12);
      std::memset(g_camera, 0, sizeof g_camera);
      std::memcpy(g_camera + 0x30, &cameraPos, 12);
      g_cameraViewport = ~0u;
      alignas(16) Instance o = s;
      envelope(&o, vp, &want, fov);
      Envelope(s, vp, m, fov, g_entityLive ? entityPos : s.Source, cameraPos);
      uint64_t f = report_first(bad, "0x2989700 Envelope transform", i, &m, &want, sizeof m);
      const Values gv = values(&s), wv = values(&o);
      f |= report_first(bad, "0x2989700 Envelope", i, &gv, &wv, sizeof gv);
      if (g_cameraViewport != ~0u && g_cameraViewport != vp) {
        if (bad++ < 8) std::printf("0x2989700 case %llu: camera of viewport %u\n", (unsigned long long)i, g_cameraViewport);
        f = 1;
      }
      fails += f;
      nShaken += std::memcmp(&want, &before, sizeof want) != 0;
      nDistance += vp < 4 && s.InnerRadius >= 0.0f && s.OuterRadius >= 0.0f;
      nFov += vp < 4 && fov > 0.0001f && s.Config.ReferenceFOV > 0.01f;
      nFadeIn += vp < 4 && s.Clock[vp] < s.FadeIn;
      nFadeOut += vp < 4 && s.Config.Duration != -1.0f && s.Clock[vp] > s.FadeIn + s.Config.Duration;
    }
    std::printf("shake_oracle envelope 0x2989700: %llu cases (%llu transforms changed, %llu with distance, "
                "%llu fov-scaled, %llu fading in, %llu fading out), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nShaken, (unsigned long long)nDistance,
                (unsigned long long)nFov, (unsigned long long)nFadeIn, (unsigned long long)nFadeOut,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  {
    for (uint64_t site : {0xf814ef, 0xf81a37, 0xf80f86}) patch_call(site, (void*)&o_shConfig);
    patch_call(0xf817f2, (void*)&o_shState);
    for (uint64_t site : {0xf81804, 0xf81816}) patch_call(site, (void*)&o_shIsA);
    patch_call(0xf8183d, (void*)&o_shHeroCamera);
    patch_call(0xf818ea, (void*)&o_shBlendProgress);
    patch_call(0xf81904, (void*)&o_shBlendRemaining);
    for (uint64_t site : {0xf8194c, 0xf81a7b, 0xf81aa9, 0xf81ae1, 0xf81b18}) patch_call(site, (void*)&o_shRelease);
    patch_call(0xf81960, (void*)&o_shStopFlagged);
    for (uint64_t site : {0xf80f65, 0xf80fc3}) patch_call(site, (void*)&o_shResolve);
    for (uint64_t site : {0xf8144f, 0xf816ff, 0xf81c4d, 0xf82037}) patch_call(site, (void*)&o_shComponent);
    patch_call(0xf81c9e, (void*)&o_shSweep);
    patch_call(0xf81632, (void*)&o_shActorHandle);
    patch_call(0xf81687, (void*)&o_shMessage);
    patch_call(0xf8175a, (void*)&o_shRumble);
    // "Swing_Rumble" id: the function-static guard 0xb1f6ff8 at or below the thread's epoch (TLS +0x160) skips init.
    static void* tlsSlots[64];
    static uint8_t tlsData[0x200];
    for (void*& p : tlsSlots) p = tlsData;
    void* tlsArray = tlsSlots;
    std::memcpy(g_teb + 0x58, &tlsArray, 8);
    *(uint32_t*)RVA(0xc349cf0) = 0;
    *(int32_t*)RVA(0xb1f6ff8) = 0;

    void* cmVtable[0x20] = {}, *velVtable[0x20] = {}, *speedVtable[0x20] = {};
    cmVtable[0xc0 / 8] = (void*)&o_shSpawn;
    velVtable[0x80 / 8] = (void*)&o_shVel;
    speedVtable[0xd0 / 8] = (void*)&o_shSpeed;
    void* cm[2] = {cmVtable}, *velObj[2] = {velVtable}, *speedObj[2] = {speedVtable};
    alignas(16) uint8_t actor[0x100] = {}, hpc[0x300] = {};
    auto put = [](uint8_t* b, size_t o, const auto& v) { std::memcpy(b + o, &v, sizeof v); };
    put(hpc, 0x80, (void*)g_shState), put(hpc, 0xb8, (void*)g_shHtm), put(hpc, 0x108, (void*)cm);
    put(hpc, 0x250, (void*)g_shTracker), put(hpc, 0xf8, (void*)velObj), put(hpc, 0xf0, (void*)speedObj);
    g_shAssetLoop = 0x5d1f2c0aull, g_shAssetDive = 0x9a33b17eull;
    put(g_shCfg, 0x174, g_shAssetLoop), put(g_shCfg, 0x18c, g_shAssetDive);
    auto update = (MSABI void (*)(void*, float))RVA(0xf812e0);
    double* clock = (double*)RVA(0xc10e6e0);

    Rng r(7);
    uint64_t bad = 0, nMode[7] = {}, nChanged = 0, nSpawn = 0, nDiveSwing = 0, nRelease = 0, nStop = 0, nMsg = 0,
             nRumble = 0;
    for (uint64_t i = 0; i < N; i++) {
      alignas(16) uint8_t comp[0x88];
      for (uint8_t& b : comp) b = (uint8_t)r.next();
      put(comp, 0x10, (void*)actor), put(comp, 0x48, (void*)hpc);
      Shaker s;
      std::memcpy(&s, comp + 0x50, sizeof s);
      s.Mode.Value = r.chance(92) ? (int8_t)(r.next() % 6) : r.chance(50) ? (int8_t)-1 : (int8_t)r.next();
      s.Mode.Flags &= ~0x0e;
      *clock = r.chance(5) ? (double)r.f(1000.0f) : r.uni(0.0f, 1000.0f) + r.uni(0.0f, 1.0f) * 1e-6;
      const float now = (float)*clock;
      s.Mode.Since = r.chance(90) ? now - (r.chance(30) ? r.uni(0.0f, 0.3f) : r.uni(0.0f, 3.0f)) : r.f(10.0f);
      for (bool* b : {&s.Dive, &s.Swing, &s.Glide, &s.Slingshot, &s.Traversal, &s.RumbleOn, &s.RumbleDirty,
                      &s.Suppressed, &s.HeroCamera})
        *b = r.chance(50);
      s.GlideAmount = r.chance(20) ? r.f(2.0f) : r.uni(0.0f, 1.3f);
      s.RumbleSent = r.chance(30) ? 0.0f : r.f(1.0f);

      FakeWorld base{};
      for (Instance& k : base.pool) k.Amplitude = r.f(2.0f), k.TimeRate = r.f(2.0f);
      base.handles[0] = 0x101, base.next = 0x201;
      s.Handle = r.chance(30) ? 0u : r.chance(60) ? 0x101u : 0xf1u;

      ShakerIn in{};
      in.Now = now;
      in.Dt = r.chance(5) ? r.f(0.1f) : r.uni(0.0f, 0.05f);
      in.Swing = r.chance(35), in.Glide = r.chance(25), in.Slingshot = r.chance(15), in.Traversal = r.chance(25);
      in.Suppressed = r.chance(8), in.HeroCamera = r.chance(90);
      in.Velocity = r.chance(10) ? r.v(5.0f) : r.v(80.0f);
      in.Speed = r.chance(50) ? r.pos(80.0f) : r.f(5.0f);
      in.BlendProgress = r.chance(50) ? r.uni(0.999f, 1.0f) : r.f(1.0f);
      in.BlendRemaining = r.chance(50) ? r.uni(0.0f, 0.004f) : r.f(1.0f);
      in.Dive.RampStart = r.chance(10) ? r.f(1.0f) : r.uni(0.0f, 1.0f);
      in.Dive.RampEnd = in.Dive.RampStart + (r.chance(20) ? r.uni(-0.0002f, 0.0002f) : r.uni(0.0f, 1.5f));
      in.Dive.AmplitudeFrom = r.f(2.0f), in.Dive.AmplitudeTo = r.f(2.0f);
      in.Dive.TimeRateFrom = r.f(2.0f), in.Dive.TimeRateTo = r.f(2.0f);
      in.HasSwing = r.chance(85), in.HasGlide = r.chance(70), in.HasSlingshot = r.chance(85), in.HasRumble = r.chance(80);
      in.SwingVelocity = r.chance(10) ? r.v(5.0f) : r.v(60.0f);
      in.SwingAngle = r.chance(10) ? r.f(200.0f) : r.uni(-20.0f, 200.0f);
      in.GlideVelocity = r.v(60.0f);
      in.GlideForward = r.chance(10) ? r.v(1.0f) : Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
      in.GlideF5f0 = r.chance(10) ? r.f(5.0f) : r.uni(0.0f, 5.0f);
      in.SlingshotF164 = r.chance(10) ? r.f(2.0f) : r.uni(-0.3f, 1.3f);

      const uint32_t flags7d0 = ((uint32_t)r.next() & ~(1u << 28)) | (uint32_t)in.Glide << 28;
      put(g_shHtm, 0x7d0, flags7d0);
      g_shHtm[0x801] = (uint8_t)((r.next() & ~2u) | (uint32_t)in.Suppressed << 1);
      g_shTracker[0x76f] = (uint8_t)((r.next() & ~0x20u) | (uint32_t)in.Traversal << 5);
      put(g_shCfg, 0x198, in.Dive);
      put(g_shSwing, 0x598, in.SwingVelocity);
      put(g_shGlide, 0x530, in.GlideVelocity), put(g_shGlide, 0x548, in.GlideForward);
      put(g_shGlide, 0x5f0, in.GlideF5f0);
      put(g_shSling, 0x164, in.SlingshotF164);
      std::memcpy(comp + 0x50, &s, sizeof s);
      std::memset(g_shMsg, 0, sizeof g_shMsg);
      g_shMsgCalls = g_shRumbleCalls = 0;

      FakeWorld ow = base, pw = base;
      g_world = &ow, g_in = &in;
      const int8_t before = s.Mode.Value;
      update(comp, in.Dt);
      const ShakerOut out = Update(s, in, pw);

      uint64_t f = report_first(bad, "0xf812e0 component", i, &s, comp + 0x50, sizeof s);
      if (pw.nLog != ow.nLog || !std::equal(pw.log, pw.log + pw.nLog, ow.log)) {
        if (bad++ < 8) {
          std::printf("0xf812e0 case %llu camera calls: got", (unsigned long long)i);
          for (int k = 0; k < pw.nLog; k++) std::printf(" %d:%x:%08x", pw.log[k].kind, pw.log[k].handle, pw.log[k].fade);
          std::printf(" want");
          for (int k = 0; k < ow.nLog; k++) std::printf(" %d:%x:%08x", ow.log[k].kind, ow.log[k].handle, ow.log[k].fade);
          std::printf("\n");
        }
        f = 1;
      }
      for (int k = 0; k < 4; k++) {
        f |= report_first(bad, "0xf812e0 instance amplitude/rate", i, &pw.pool[k].Amplitude, &ow.pool[k].Amplitude, 8);
        f |= report_first(bad, "0xf812e0 handles", i, &pw.handles[k], &ow.handles[k], 4);
      }
      const uint8_t gotRumble[2] = {out.RumbleMessage, out.RumbleSet},
                    wantRumble[2] = {(uint8_t)g_shMsgCalls, (uint8_t)g_shRumbleCalls};
      f |= report_first(bad, "0xf812e0 rumble calls", i, gotRumble, wantRumble, 2);
      if (g_shMsgCalls) f |= report_first(bad, "0xf812e0 rumble message", i, &s.RumbleOn, g_shMsg + 0x138, 1);
      if (g_shRumbleCalls) f |= report_first(bad, "0xf812e0 rumble value", i, &s.RumbleSent, &g_shRumbleValue, 4);
      fails += f;
      const int8_t after = (int8_t)comp[0x50];
      nMode[after >= 0 && after < 6 ? after : 6]++;
      nChanged += after != before;
      for (int k = 0; k < ow.nLog; k++) {
        nSpawn += ow.log[k].kind == 1, nDiveSwing += ow.log[k].kind == 2;
        nRelease += ow.log[k].kind == 3, nStop += ow.log[k].kind == 4;
      }
      nMsg += g_shMsgCalls, nRumble += g_shRumbleCalls;
    }
    std::printf("shake_oracle traversal shaker 0xf812e0: %llu cases (modes after 0..5: %llu %llu %llu %llu %llu %llu, "
                "other %llu; %llu mode changes, %llu spawns, %llu dive-to-swing, %llu releases, %llu stop-flagged, "
                "%llu rumble messages, %llu rumble sets), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nMode[0], (unsigned long long)nMode[1],
                (unsigned long long)nMode[2], (unsigned long long)nMode[3], (unsigned long long)nMode[4],
                (unsigned long long)nMode[5], (unsigned long long)nMode[6], (unsigned long long)nChanged,
                (unsigned long long)nSpawn, (unsigned long long)nDiveSwing, (unsigned long long)nRelease,
                (unsigned long long)nStop, (unsigned long long)nMsg, (unsigned long long)nRumble,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");

    patch_call(0xf80e0d, (void*)&o_shPointerCache);
    patch_call(0xf80e6f, (void*)&o_shRelease);
    patch_call(0xf80e82, (void*)&o_shStopFlagged);
    g_shHpc = hpc;
    auto start = (MSABI void (*)(void*))RVA(0xf80e00);
    auto stop = (MSABI void (*)(void*))RVA(0xf80e50);
    bad = 0;
    for (uint64_t i = 0; i < N / 10; i++) {
      alignas(16) uint8_t comp[0x88];
      for (uint8_t& b : comp) b = (uint8_t)r.next();
      comp[0x52] &= ~0x0e;
      for (int k = 0x7c; k <= 0x84; k++) comp[k] &= 1;
      if (r.chance(30)) std::memset(comp + 0x5c, 0, 4);
      *clock = r.uni(0.0f, 1000.0f);
      const float now = (float)*clock;
      Shaker s;
      std::memcpy(&s, comp + 0x50, sizeof s);
      FakeWorld ow{}, pw{};
      g_world = &ow;
      const bool starting = r.chance(50);
      if (starting) {
        start(comp);
        Start(s, now);
      } else {
        put(comp, 0x48, (void*)hpc);
        stop(comp);
        Stop(s, now, pw);
      }
      uint64_t f = report_first(bad, "0xf80e00 / 0xf80e50 component", i, &s, comp + 0x50, sizeof s);
      f |= report_first(bad, "0xf80e50 camera calls", i, pw.log, ow.log, sizeof pw.log);
      if (starting) f |= report_first(bad, "0xf80e00 pointer cache", i, comp + 0x48, &g_shHpc, 8);
      fails += f;
    }
    std::printf("shake_oracle traversal shaker start 0xf80e00 / stop 0xf80e50: %llu cases, %llu mismatches -> %s\n",
                (unsigned long long)(N / 10), (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
