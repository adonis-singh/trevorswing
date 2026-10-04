// Oracle test: web-zip functions that are pure math, run as original machine code (Spider-Man2.exe mapped by
// tests/math/pe.h) against the port on generated inputs, bit for bit. Needs the game files.

#include <cstdio>
#include <array>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>

#include "../math/pe.h"
#include "msm2/zip.h"
#include "msm2/zip_ledge_crest.h"
#include "msm2/zip_stick_lock.h"
#include "msm2/zip_target.h"
#include "msm2/web_aim.h"
#include "recording.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

// Mostly unit-range values, with zeros, exact axes, large, denormal and NaN inputs mixed in.
struct Gen {
  std::mt19937_64 r{0x7a1b};
  float f() {
    const uint32_t k = r() % 64;
    if (k == 0) return 0.0f;
    if (k == 1) return -0.0f;
    if (k == 2) return __builtin_bit_cast(float, 0x7fc00000u | (uint32_t)(r() & 0x803fffff));
    if (k == 3) return __builtin_bit_cast(float, (uint32_t)(r() & 0x807fffff));
    if (k == 4) return (r() & 1 ? 1.0f : -1.0f) * 1e30f;
    if (k == 5) return r() & 1 ? 1.0f : -1.0f;
    return std::uniform_real_distribution<float>(-1.0f, 1.0f)(r);
  }
  Vec3 v() { return {f(), f(), f()}; }
};

// The ledge reference for both sides: 0xfa5300(out, handle, t, flag, 0) fills point +4 and direction +0x10.
struct Ledges : zip::LedgeCrestWorld {
  static inline zip::LedgeRef ref;
  static MSABI uint8_t* Stub(uint8_t* out, uint64_t, float, bool, uint64_t) {
    std::memcpy(out + 4, &ref.point, 12);
    std::memcpy(out + 0x10, &ref.dir, 12);
    return out;
  }
  zip::LedgeRef Ledge(const uint32_t*, float, bool) override { return ref; }
  bool Clip(uint32_t) override { __builtin_trap(); }
  float ClipRange(uint32_t) override { __builtin_trap(); }
  float ClipDuration() override { __builtin_trap(); }
  void Request(uint32_t) override { __builtin_trap(); }
  void ClipRate(float) override { __builtin_trap(); }
};

// MoverStandard_Move 0x35145b0(mover, &disp, &facing, 0, 0) and the clip rate 0x28ce590(graph, rate, 0) as the
// original motion calls them, and the port's side of the clip rate.
struct Moves : Ledges {
  static inline Vec3 disp, face;
  static inline int moves, rates;
  static inline float rate;
  static MSABI void Move(void*, const Vec3* d, const Vec3* f, uint64_t, uint64_t) {
    disp = *d, face = *f;
    moves++;
  }
  static MSABI void Rate(void*, float r, uint64_t) {
    rate = r;
    rates++;
  }
  int port_rates = 0;
  float port_rate = 0.0f;
  void ClipRate(float r) override {
    port_rate = r;
    port_rates++;
  }
};

// The driver OnExit's calls as tokens: the exe's callees are redirected to Stubs, the port's ExitWorld writes
// the same tokens.
struct Exits : zip::ExitWorld {
  static inline std::string log;
  static inline const void *drv, *next, *actor, *c88, *c1b0, *events;
  static inline uint32_t id = 0x5a17e1du;
  static void put(const char* fmt, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0) {
    char s[96];
    std::snprintf(s, sizeof s, fmt, (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
                  (unsigned long long)d);
    log += s;
  }
  static MSABI void Base(const void* d, const void* n) { put("B%llu ", d == drv && n == next); }
  static inline uint8_t* cam;
  static inline const uint8_t *htm, *cfg;
  static inline const void* c80;
  static inline bool active;
  static MSABI void ClearMode(const uint8_t* f, uint64_t slot) {
    uint32_t m80, m84;
    std::memcpy(&m80, cam + 0x80, 4), std::memcpy(&m84, cam + 0x84, 4);
    put("F%llu,%llu,%llu,%llu ", f == cam + 0x3a8, slot & 0xff, m80, m84);
  }
  static MSABI void Release(const void* c, uint64_t dl, uint64_t r8) { put("R%llu,%llu,%llu ", c == cam, dl & 0xff, r8 & 0xff); }
  static MSABI bool Active(const void* c, uint64_t dl) {
    put("A%llu,%llu ", c == cam, dl & 0xff);
    return active;
  }
  static MSABI void ZOverride(const void* s, const uint32_t* p) {
    put("Z%llu,%llx,%llx,%llx ", s == cam + 0xc98, p[0] | (uint64_t)p[1] << 32, p[2] | (uint64_t)p[3] << 32,
        p[4] | (uint64_t)p[5] << 32);
    put("%llx ", p[6] | (uint64_t)p[7] << 32);
  }
  static MSABI const uint8_t* Config(const void* c) { return c == c80 ? cfg : nullptr; }
  static MSABI void Shake(const void* c, void*, uint64_t r8, const char* name, uint64_t a5, uint64_t a6) {
    put("K%llu,%llx,%llu,%llu ", c == cam, r8, std::strcmp(name, "Web Zip Exit") == 0, (a5 & 0xff) | (a6 & 0xff) << 8);
  }
  static MSABI void Off88(const void* c, uint64_t dl, uint64_t r8) { put("8%llu,%llu,%llu ", c == c88, dl & 0xff, r8 & 0xff); }
  static MSABI void Off1b0(const void* c) { put("1%llu ", c == c1b0); }
  static MSABI const uint32_t* Id(const void* d, void*) { return d == drv ? &id : nullptr; }
  static MSABI void Event(const void* g, uint64_t e, uint64_t who, uint64_t r9) {
    put("E%llu,%llx,%llx,%llu ", g == events, e & 0xffffffff, who & 0xffffffff, r9);
  }
  static MSABI void Clamp(const void* a, const Vec3* dir, float lim, uint64_t flag) {
    put("S%llu,%llx,%llx,%llx", a == actor, __builtin_bit_cast(uint32_t, dir->x) | (uint64_t)__builtin_bit_cast(uint32_t, dir->y) << 32,
        __builtin_bit_cast(uint32_t, dir->z) | (uint64_t)__builtin_bit_cast(uint32_t, lim) << 32, flag & 0xff);
  }
  void BaseExit() override { put("B%llu ", 1); }
  bool CameraPresent() override { return cam; }
  void ClearForcedMode() override { put("F%llu,%llu,%llu,%llu ", 1, 1, 1, 2); }
  void ReleaseTarget() override { put("R%llu,%llu,%llu ", 1, 0, 0); }
  bool CameraActive() override {
    put("A%llu,%llu ", 1, 0);
    return active;
  }
  bool HtmF7ffBit2() override { return htm[0x7ff] >> 2 & 1; }
  uint32_t FollowMode() override {
    uint32_t m;
    std::memcpy(&m, cam + 0x788, 4);
    return m;
  }
  void SwingCamZOverride() override {
    put("Z%llu,%llx,%llx,%llx ", 1, 0x3faa3d713fcccccdull, 0xc1a00000bf800000ull, 0xc10000003fc00000ull);
    put("%llx ", 0x41000000c1c80000ull);
  }
  void ExitShake() override {
    if (!c80) return;
    uint64_t r8;
    std::memcpy(&r8, cfg + 0x26c, 8);
    put("K%llu,%llx,%llu,%llu ", 1, r8, 1, 0x100);
  }
  bool Component88Off() override {
    if (!c88) return false;
    put("8%llu,%llu,%llu ", 1, 0, 0);
    return true;
  }
  bool Component1b0Off() override {
    if (!c1b0) return false;
    put("1%llu ", 1);
    return true;
  }
  void ExitEvent() override { put("E%llu,%llx,%llx,%llu ", 1, 0x568f249b, id, 0); }
  void StickClamp(const Vec3& dir) override {
    put("S%llu,%llx,%llx,%llx", 1, __builtin_bit_cast(uint32_t, dir.x) | (uint64_t)__builtin_bit_cast(uint32_t, dir.y) << 32,
        __builtin_bit_cast(uint32_t, dir.z) | (uint64_t)0x3f800000u << 32, 0);
  }
  static MSABI void SwingCam(const void* s) { put(" W%llu", s == cam + 0xc98); }
  void SwingCamExit() override {
    if (cam) put(" W%llu", 1);
  }
};

// HeroInputWorldLockToAngle: the component lookups (0x29bd860 / 0x29bea20), its creation 0x28a42c0, the stick reads
// 0x144e060 / 0x144db50, the removal schedule 0x29b9ef0 and the removal 0x29ba570 log tokens and answer from here.
struct Locks {
  static inline std::string log;
  static inline const void* ci;
  static inline uint64_t remover;       // 0x145f1a0
  static inline uint8_t *found, *made;  // what the lookup and the creation return
  static inline uint8_t* inst[3];       // the batch update's instances
  static inline float mag[3], angle[3];
  static void put(const char* fmt, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0) {
    char s[96];
    std::snprintf(s, sizeof s, fmt, (unsigned long long)a, (unsigned long long)b, (unsigned long long)c,
                  (unsigned long long)d);
    log += s;
  }
  static MSABI void* Find(const void*, const void* c) {
    put("f%llu ", c == ci);
    return found;
  }
  static MSABI void* Make(const void*, const void* c, uint64_t r8) {
    put("m%llu,%llu ", c == ci, r8 & 0xffffffff);
    return made;
  }
  static void stick_args(const stick::Args& a) {
    put("s%llu,%x,%x,%llu ", a.realign, __builtin_bit_cast(uint32_t, a.window), __builtin_bit_cast(uint32_t, a.deadzone),
        a.up == nullptr);
    put("%llx,%llx,%llu,%llu ", a.hashX, a.hashY, a.noOverride * 2 + a.snap, a.halveAction);
  }
  static MSABI Vec3* Stick(Vec3* out, const void*, float* m, float* an, uint64_t realign, float window, float dz,
                           const Vec3* up, uint64_t hx, uint64_t hy, uint64_t noov, uint64_t snap, uint64_t halve) {
    stick_args({(realign & 0xff) != 0, window, dz, up, (uint32_t)hx, (uint32_t)hy, (noov & 0xff) != 0,
                (snap & 0xff) != 0, (uint32_t)halve});
    *m = mag[0], *an = angle[0];
    return out;
  }
  static void schedule(const void* c, uint64_t fn, uint64_t delay, uint64_t flags) {
    put("t%llu,%llu,%llu,%llx ", c == (found ? found : made), fn == remover, delay, flags);
  }
  static MSABI uint64_t Schedule(const void* c, const uint8_t* desc) {
    uint64_t fn, ctx;
    uint32_t delay, flags;
    std::memcpy(&fn, desc, 8), std::memcpy(&ctx, desc + 8, 8), std::memcpy(&delay, desc + 0x10, 4);
    std::memcpy(&flags, desc + 0x28, 4);
    schedule(c, ctx ? 0 : fn, delay, flags);
    return 1;
  }
  // The instance whose actor (instance + 0x100) is read.
  static void polar(uint64_t k, uint64_t hx, uint64_t hy) { put("p%llu,%llx,%llx ", k, hx, hy); }
  static MSABI void Polar(const void* actor, float* m, float* a, uint64_t hx, uint64_t hy) {
    uint64_t k = 0;
    while (k < 3 && inst[k] + 0x100 != actor) k++;
    polar(k, hx & 0xffffffff, hy & 0xffffffff);
    if (k < 3) *m = mag[k], *a = angle[k];
  }
  static MSABI void Remove(const void* c, uint64_t dl) {
    uint64_t k = 0;
    while (k < 3 && inst[k] != c) k++;
    put("r%llu,%llu ", k, dl & 0xff);
  }
};

// The batch callbacks' platform: 0x35139d0(mover) -> platform, its yaw 0x3534300(platform, &q) and
// Platform_TransformPoint 0x3533c10(platform, &out, &p) answer the original and the port alike. The driver
// batch's base-state calls 0x29ba030 / 0x119fae0 do nothing.
struct Plats : zip::ZipPlatform {
  alignas(16) static inline uint8_t platform[0x100];
  static inline const void* mover;
  static inline Quat q;
  static inline Vec3 shift;
  static inline uint64_t lookups;
  static Vec3 point(const Vec3& p) { return {p.x + shift.x, p.y * shift.y, p.z - shift.z}; }
  static MSABI void* Lookup(const void* m) {
    if (m != mover) __builtin_trap();
    lookups++;
    return platform;
  }
  static MSABI Quat* Yaw(const void* p, Quat* out) {
    if (p != platform) __builtin_trap();
    *out = q;
    return out;
  }
  static MSABI Vec3* Point(const void* p, Vec3* out, const Vec3* in) {
    if (p != platform) __builtin_trap();
    *out = point(*in);
    return out;
  }
  static MSABI void Base4(void*, uint64_t, uint64_t, float) {}
  static MSABI void Base1(void*) {}
  Quat PlatformYaw() override { return q; }
  Vec3 PlatformPoint(const Vec3& p) override { return point(p); }
};

void redirect(pe::Image& exe, uint64_t rva, uint64_t to) {
  uint8_t* at = (uint8_t*)exe.va(rva);
  at[0] = 0x48, at[1] = 0xb8, at[10] = 0xff, at[11] = 0xe0;  // movabs rax, to; jmp rax
  std::memcpy(at + 2, &to, 8);
}

bool same(const Vec3& a, const Vec3& b) { return std::memcmp(&a, &b, sizeof a) == 0; }
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// Original 0x11618c0 retains matrix inverse/atan/normalization/spring; only its four graph writes are terminal.
struct AimGraph final : anim::AnimGraph {
  struct Write { uint32_t key, value; };
  std::array<Write, 4> writes{};
  size_t count = 0;
  static inline AimGraph* native;
  void SetVar(uint32_t key, float value) override {
    if (count == writes.size()) __builtin_trap();
    writes[count++] = {key, bits(value)};
  }
  static MSABI bool WriteNative(void* graph, uint32_t key, float value) {
    if (graph != native) __builtin_trap();
    native->SetVar(key, value);
    return true;
  }
  float LayerTime(int) override { __builtin_trap(); }
  float LayerDuration(int) override { __builtin_trap(); }
  float LayerPhase(int) override { __builtin_trap(); }
  bool NearEnd(float, int) override { __builtin_trap(); }
  void Restart(int) override { __builtin_trap(); }
  void SetRate(float, int) override { __builtin_trap(); }
  uint32_t Request(uint32_t, float) override { __builtin_trap(); }
  bool LayerInstance(int) override { __builtin_trap(); }
  bool HandleInstance(uint32_t) override { __builtin_trap(); }
  void SetInstanceFlag(uint32_t) override { __builtin_trap(); }
  void TrackerReset() override { __builtin_trap(); }
};

uint64_t aimOracle(pe::Image& exe) {
  const pe::Image ucrt = pe::map(std::string(getenv("HOME")) + "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
  pe::bind_imports(exe, [&](const std::string& dll, const std::string& name) -> uint64_t {
    const auto it = ucrt.exports.find(name);
    return dll.rfind("api-ms-win-crt-math", 0) == 0 && it != ucrt.exports.end() ? it->second : 0;
  });
  redirect(exe, 0x28cebc0, (uint64_t)&AimGraph::WriteNative);
  using Original = MSABI void (*)(void*, float, const Vec3*, bool);
  const Original original = (Original)exe.va(0x11618c0);
  Gen g;
  std::uniform_real_distribution<float> finite(-1.0f, 1.0f);
  uint64_t bad = 0, reset = 0, springs = 0;
  constexpr uint64_t n = 300000;
  for (uint64_t i = 0; i < n; ++i) {
    // Same caller-owned manager bytes on both sides, including unrelated flags/padding and retained velocities.
    webline::AimState state;
    state.flags = uint8_t(g.r());
    state.unused = uint32_t(g.r());
    for (auto& v : state.pad) v = uint8_t(g.r());
    float dt = 0.0f;
    if (i % 3 == 0) state.flags |= 1;
    else {
      state.flags &= ~1u;
      state.yaw = finite(g.r);
      state.pitch = finite(g.r);
      state.yawVelocity = finite(g.r) * 5.0f;
      state.pitchVelocity = finite(g.r) * 5.0f;
      if (i % 3 == 2) dt = 1.0f / float(30 + g.r() % 120);
    }
    if (i % 7 == 0) state.yawMin = state.yawMax = finite(g.r) * 90.0f;
    if (i % 11 == 0) state.pitchMin = state.pitchMax = finite(g.r) * 90.0f;
    if (i % 13 == 0) state.yawMax = state.yawMin - 90.0f;
    if (i % 17 == 0) state.pitchMax = state.pitchMin + 0.00001f;
    Mat4 actor = QuatToMat4(AxisAngle({0.0f, 1.0f, 0.0f}, finite(g.r) * 3.14f));
    for (unsigned row = 0; row < 3; ++row) {
      const float scale = 0.5f + float(g.r() % 300) / 100.0f;
      actor.r[row].x *= scale; actor.r[row].y *= scale; actor.r[row].z *= scale;
    }
    actor.r[3] = {finite(g.r) * 500.0f, finite(g.r) * 500.0f, finite(g.r) * 500.0f, 1.0f};
    Vec3 target{finite(g.r) * 500.0f, finite(g.r) * 500.0f, finite(g.r) * 500.0f};
    const bool chest = (i & 1) != 0;
    if (i % 19 == 0) target = {actor.r[3].x, actor.r[3].y + (chest ? 1.0f : 0.0f), actor.r[3].z};
    if (i % 23 == 0) actor.r[0] = actor.r[1];  // singular inverse keeps the original zero matrix.
    if (i % 3 == 0 && i % 5 == 0) {
      target = g.v();  // NaNs/denormals/huge inputs never enter the CRT spring branch.
      state.yaw = g.f();
    }
    AimGraph want, got;
    AimGraph::native = &want;
    alignas(16) std::array<uint8_t, 0x100> manager{};
    std::array<uint8_t, 0x58> cache{};
    const Mat4* matrix = &actor;
    const void* actorPtr = &matrix;
    const void* cachePtr = cache.data();
    const void* graphPtr = &want;
    std::memcpy(manager.data() + 0x10, &actorPtr, 8);
    std::memcpy(manager.data() + 0x48, &cachePtr, 8);
    std::memcpy(cache.data() + 0x50, &graphPtr, 8);
    std::memcpy(manager.data() + 0xd4, &state, sizeof state);
    const auto before = manager;
    original(manager.data(), dt, &target, chest);
    webline::AimUpdate(state, actor, target, dt, chest, got);
    const bool equal = std::memcmp(&state, manager.data() + 0xd4, sizeof state) == 0 && want.count == 4 && got.count == 4 &&
                       std::memcmp(want.writes.data(), got.writes.data(), sizeof want.writes) == 0 &&
                       std::memcmp(before.data(), manager.data(), 0xd4) == 0 &&
                       std::memcmp(before.data() + 0xfc, manager.data() + 0xfc, 4) == 0;
    reset += (before[0xf8] & 1) != 0 || bits(state.yaw) == bits(1e30f);
    springs += dt > 0;
    if (!equal && bad++ < 5)
      std::printf("web aim mismatch %llu: yaw %08x/%08x pitch %08x/%08x\n", (unsigned long long)i,
                  bits(state.yaw), *(const uint32_t*)(manager.data() + 0xd4), bits(state.pitch),
                  *(const uint32_t*)(manager.data() + 0xdc));
  }
  std::printf("zip_oracle_web_aim: %llu cases (%llu reset/%llu spring), %llu mismatches -> %s\n",
              (unsigned long long)n, (unsigned long long)reset, (unsigned long long)springs,
              (unsigned long long)bad, bad ? "FAIL" : "PASS");
  return bad;
}

}  // namespace

int main() {
  ts::set_game_mxcsr();
  pe::Image exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  pe::bind_imports(exe, [](const std::string&, const std::string&) -> uint64_t { return 0; });

  using Cone = MSABI Vec3* (*)(Vec3*, const Vec3*, const Mat4*, float);
  const Cone cone = (Cone)exe.va(0x1457950);
  Gen g;
  const float lims[3] = {__builtin_bit_cast(float, 0x3e32b8c2u), __builtin_bit_cast(float, 0x3f490fdbu), 0.0f};
  const uint64_t N = 4000000;
  uint64_t bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    Mat4 cam{};
    const Vec3 fw = g.v();
    cam.r[2] = {fw.x, fw.y, fw.z, 0.0f};
    const Vec3 dir = g.v();
    const float lim = i % 4 == 3 ? g.f() : lims[i % 3];
    Vec3 want;
    cone(&want, &dir, &cam, lim);
    const Vec3 got = zip::StickCone(dir, cam, lim);
    if (!same(got, want) && bad++ < 10)
      std::printf("StickCone mismatch: dir %08x %08x %08x fwd %08x %08x lim %08x: got %08x %08x %08x want %08x %08x %08x\n",
                  __builtin_bit_cast(uint32_t, dir.x), __builtin_bit_cast(uint32_t, dir.y),
                  __builtin_bit_cast(uint32_t, dir.z), __builtin_bit_cast(uint32_t, fw.x),
                  __builtin_bit_cast(uint32_t, fw.z), __builtin_bit_cast(uint32_t, lim),
                  __builtin_bit_cast(uint32_t, got.x), __builtin_bit_cast(uint32_t, got.y),
                  __builtin_bit_cast(uint32_t, got.z), __builtin_bit_cast(uint32_t, want.x),
                  __builtin_bit_cast(uint32_t, want.y), __builtin_bit_cast(uint32_t, want.z));
  }
  std::printf("zip_oracle_cone: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  uint64_t fails = bad + aimOracle(exe);

  // 0x1380750(driver, Vec3* vel, float* rise, float* fall, float* ttp): hero position [[driver+0x10]]+0x30.
  using Sling = MSABI void (*)(const zip::WebZipDrv*, Vec3*, float*, float*, float*);
  const Sling sling = (Sling)exe.va(0x1380750);
  const float scales[3] = {1.0f, 8.0f, 40.0f};
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) float hero[16] = {};
    const Vec3 pos = g.v();
    hero[12] = pos.x * s, hero[13] = pos.y * s, hero[14] = pos.z * s;
    const float* actor = hero;
    zip::WebZipDrv d{};
    const float** pa = &actor;
    std::memcpy((uint8_t*)&d + 0x10, &pa, 8);
    const Vec3 t = g.v(), vin = g.v();
    d.target = {t.x * s, t.y * s, t.z * s};
    d.dir = g.v();
    d.vin = {vin.x * 30.0f, vin.y * 30.0f, vin.z * 30.0f};
    Vec3 vel;
    float rise, fall, ttp;
    sling(&d, &vel, &rise, &fall, &ttp);
    const zip::ExitResult r = zip::SlingExitVelocity(d, {hero[12], hero[13], hero[14]});
    const bool ok = same(r.vel, vel) && bits(r.rise_gravity) == bits(rise) && bits(r.fall_gravity) == bits(fall) &&
                    bits(r.ttp) == bits(ttp);
    if (!ok && bad++ < 10)
      std::printf("SlingExitVelocity mismatch %llu: got %08x %08x %08x %08x %08x %08x want %08x %08x %08x %08x %08x %08x\n",
                  (unsigned long long)i, bits(r.vel.x), bits(r.vel.y), bits(r.vel.z), bits(r.rise_gravity),
                  bits(r.fall_gravity), bits(r.ttp), bits(vel.x), bits(vel.y), bits(vel.z), bits(rise), bits(fall),
                  bits(ttp));
  }
  std::printf("zip_oracle_sling: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x1392d20(zip type, tracker state, +0x315, +0x315 && +0x316), all small values and the wrap-around edges.
  using Anim = MSABI uint32_t (*)(uint32_t, uint32_t, bool, bool);
  const Anim anim = (Anim)exe.va(0x1392d20);
  const uint32_t vals[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 16, 0x7fffffff, 0x80000000, 0xfffffffe, 0xffffffff};
  uint64_t n = 0;
  bad = 0;
  for (uint32_t type : vals)
    for (uint32_t st : vals)
      for (int ab = 0; ab < 4; ab++) {
        const uint32_t want = anim(type, st, ab & 1, ab >> 1), got = zip::JumpAnimId(type, st, ab & 1, ab >> 1);
        n++;
        if (got != want && bad++ < 10)
          std::printf("JumpAnimId(%u, %u, %d, %d): got %08x want %08x\n", type, st, ab & 1, ab >> 1, got, want);
      }
  std::printf("zip_oracle_anim: %llu checks, %llu mismatches -> %s\n", (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0xf3ba10(T, H, dy, &g, &v).
  using Arc = MSABI void (*)(float, float, float, float*, float*);
  const Arc arc = (Arc)exe.va(0xf3ba10);
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float T = g.f() * 2.0f, H = g.f() * 10.0f, dy = g.f() * 10.0f;
    float wg, wv, pg, pv;
    arc(T, H, dy, &wg, &wv);
    zip::JumpArcSolve(T, H, dy, pg, pv);
    if ((bits(pg) != bits(wg) || bits(pv) != bits(wv)) && bad++ < 10)
      std::printf("JumpArcSolve(%08x, %08x, %08x): got %08x %08x want %08x %08x\n", bits(T), bits(H), bits(dy),
                  bits(pg), bits(pv), bits(wg), bits(wv));
  }
  std::printf("zip_oracle_arc: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x1216e50(proc): LedgeCrest time to the arc's end, through 0x1216d30 and BasisFromDirectionPos, with the
  // ledge reference 0xfa5300 sent to Ledges::Stub.
  redirect(exe, 0xfa5300, (uint64_t)&Ledges::Stub);
  using TimeToEnd = MSABI float (*)(const zip::LedgeCrestProc*);
  const TimeToEnd tte = (TimeToEnd)exe.va(0x1216e50);
  bad = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) float hero[16] = {};
    const Vec3 pos = g.v();
    hero[12] = pos.x * s, hero[13] = pos.y * s, hero[14] = pos.z * s;
    const float* actor = hero;
    const float** pa = &actor;
    zip::LedgeCrestProc p{};
    std::memcpy(p.base + 0x10, &pa, 8);
    p.ledge_h[0] = (uint32_t)g.r(), p.ledge_h[1] = (uint32_t)g.r();
    p.ledge_t = g.f();
    p.ledge_flag = g.r() & 1;
    p.dir = g.v();
    p.yoff = g.f();
    p.vy = g.f() * 20.0f;
    p.g = g.f() * 40.0f;
    const Vec3 lp = g.v();
    Ledges::ref = {{lp.x * s, lp.y * s, lp.z * s}, g.v()};
    const float want = tte(&p);
    Ledges w;
    const float got = zip::LedgeCrestTimeToEnd(p, zip::LedgeCrestEnd(p, w), {hero[12], hero[13], hero[14]});
    if (bits(got) != bits(want) && bad++ < 10)
      std::printf("LedgeCrestTimeToEnd %llu: vy %08x g %08x yoff %08x: got %08x want %08x\n", (unsigned long long)i,
                  bits(p.vy), bits(p.g), bits(p.yoff), bits(got), bits(want));
  }
  std::printf("zip_oracle_lcrest_time: %llu checks, %llu mismatches -> %s\n", (unsigned long long)N,
              (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x12171e0(proc, dt): LedgeCrest batch motion; hero matrix [[proc+0x10]], mover [[proc+0xf0]+0xf8], graph
  // [[proc+0xf0]+0x50].
  redirect(exe, 0x35145b0, (uint64_t)&Moves::Move);
  redirect(exe, 0x28ce590, (uint64_t)&Moves::Rate);
  using Motion = MSABI void (*)(zip::LedgeCrestProc*, float);
  const Motion motion = (Motion)exe.va(0x12171e0);
  const float dts[3] = {1.0f / 30.0f, 1.0f / 60.0f, 0.0f};
  bad = 0;
  uint64_t nreset = 0;
  for (uint64_t i = 0; i < N; i++) {
    const float s = scales[i % 3];
    alignas(16) Mat4 hero{};
    for (auto& r : hero.r) r = {g.f(), g.f(), g.f(), g.f()};
    const Vec3 pos = g.v();
    hero.r[3] = {pos.x * s, pos.y * s, pos.z * s, 1.0f};
    const Mat4* actor = &hero;
    const Mat4** pa = &actor;
    alignas(16) uint8_t mover[0x80] = {}, owner[0x100] = {};
    const float m74 = g.f(), m78 = g.f();
    std::memcpy(mover + 0x74, &m74, 4);
    std::memcpy(mover + 0x78, &m78, 4);
    const uint8_t* pm = mover;
    std::memcpy(owner + 0xf8, &pm, 8);
    const uint8_t* po = owner;
    zip::LedgeCrestProc p{};
    std::memcpy(p.base + 0x10, &pa, 8);
    std::memcpy(p.base + 0xf0, &po, 8);
    p.ledge_h[0] = (uint32_t)g.r(), p.ledge_h[1] = (uint32_t)g.r();
    p.ledge_t = g.f();
    p.ledge_flag = g.r() & 1;
    p.dir = g.v();
    p.yoff = g.f();
    p.vy = g.f() * 20.0f;
    p.g = g.f() * 40.0f;
    p.rate = i % 5 == 0 ? 1.0f : g.f() * 3.0f;
    const Vec3 lp = g.v();
    Ledges::ref = {{lp.x * s, lp.y * s, lp.z * s}, g.v()};
    const float dt = i % 4 == 3 ? g.f() : dts[i % 3];
    zip::LedgeCrestProc q = p;
    Moves::moves = Moves::rates = 0;
    motion(&p, dt);
    Moves w;
    const Vec3 disp = zip::LedgeCrestMotion(q, dt, hero, m74, m78, w);
    const bool ok = Moves::moves == 1 && same(disp, Moves::disp) && same(q.dir, Moves::face) &&
                    std::memcmp(&p, &q, sizeof p) == 0 && w.port_rates == Moves::rates &&
                    (!w.port_rates || bits(w.port_rate) == bits(Moves::rate));
    nreset += Moves::rates;
    if (!ok && bad++ < 10)
      std::printf("LedgeCrestMotion %llu: dt %08x vy %08x: got %08x %08x %08x vy %08x want %08x %08x %08x vy %08x\n",
                  (unsigned long long)i, bits(dt), bits(q.vy), bits(disp.x), bits(disp.y), bits(disp.z), bits(q.vy),
                  bits(Moves::disp.x), bits(Moves::disp.y), bits(Moves::disp.z), bits(p.vy));
  }
  std::printf("zip_oracle_lcrest_motion: %llu checks (%llu rate resets), %llu mismatches -> %s\n",
              (unsigned long long)N, (unsigned long long)nreset, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // HeroInputWorldLockToAngle set 0x145f1f0, read 0x145e9d0 and batch update 0x145c210 on random component bytes.
  // Weights, magnitudes and angles sit around the tests' edges (0, 0.01, 10 degrees).
  redirect(exe, 0x29bd860, (uint64_t)&Locks::Find);
  redirect(exe, 0x29bea20, (uint64_t)&Locks::Find);
  redirect(exe, 0x28a42c0, (uint64_t)&Locks::Make);
  redirect(exe, 0x144e060, (uint64_t)&Locks::Stick);
  redirect(exe, 0x29b9ef0, (uint64_t)&Locks::Schedule);
  redirect(exe, 0x144db50, (uint64_t)&Locks::Polar);
  redirect(exe, 0x29ba570, (uint64_t)&Locks::Remove);
  Locks::ci = (const void*)exe.va(0xb2620d0);
  Locks::remover = (uint64_t)exe.va(0x145f1a0);
  using LockSet = MSABI void (*)(void*, const Vec3*, float, uint64_t);
  using LockRead = MSABI bool (*)(void*, Vec3*);
  using LockBatch = MSABI void (*)(uint8_t**, int, float);
  const LockSet lock_set = (LockSet)exe.va(0x145f1f0);
  const LockRead lock_read = (LockRead)exe.va(0x145e9d0);
  const LockBatch lock_batch = (LockBatch)exe.va(0x145c210);
  alignas(16) static uint8_t lock_actor[0x100], lock_comp[4][0x200];
  const auto edge = [&g](float at) {
    const uint32_t k = g.r() % 4;
    const uint32_t b = __builtin_bit_cast(uint32_t, at);
    return k == 0 ? at : k == 1 ? __builtin_bit_cast(float, b + 1) : k == 2 ? __builtin_bit_cast(float, b - 1) : g.f();
  };
  const auto randomize = [&g](uint8_t* c) {
    for (int k = 0; k < 0x200; k++) c[k] = (uint8_t)g.r();
  };
  const auto lock_of = [](const uint8_t* c) {
    zip::StickLock l;
    std::memcpy(&l, c + 0x48, sizeof l);
    return l;
  };
  const uint64_t NL = 1000000;
  uint64_t nmade = 0, nsched = 0, nlocked = 0, nremoved = 0;
  bad = 0;
  for (uint64_t i = 0; i < NL; i++) {
    const uint64_t way = i % 3;  // set, read, batch update
    Locks::log.clear();
    std::string want;
    bool ok = true;
    if (way == 0) {
      randomize(lock_comp[0]), randomize(lock_comp[1]);
      const uint16_t sel = g.r() & 1;
      std::memcpy(lock_actor + 0x88, &sel, 2);
      Locks::found = g.r() % 4 ? lock_comp[0] : nullptr;
      Locks::made = lock_comp[1];
      Locks::mag[0] = edge(0.01f), Locks::angle[0] = g.f();
      const Vec3 dir = g.v();
      const float weight = g.r() & 1 ? g.f() : 500.0f;
      const uint64_t remove = g.r() & 1 ? 0 : (g.r() & 1 ? 1 : 0x100 | (g.r() & 0xfe));
      lock_set(lock_actor, &dir, weight, remove);
      want = Locks::log;
      uint8_t* c = Locks::found ? Locks::found : Locks::made;
      zip::StickLock wl = lock_of(c);
      Locks::log.clear();
      Locks::put("f%llu ", 1);
      if (!Locks::found) Locks::put("m%llu,%llu ", 1, 0);
      Locks::stick_args(zip::kStickLockArgs);
      zip::StickLock l = lock_of(c);
      zip::StickLockSet(l, dir, weight, Locks::mag[0], Locks::angle[0]);
      if (remove & 0xff) Locks::schedule(c, Locks::remover, 0, 0x10101);
      ok = std::memcmp(&l, &wl, sizeof l) == 0;
      nmade += Locks::found == nullptr;
      nsched += (remove & 0xff) != 0;
    } else if (way == 1) {
      randomize(lock_comp[0]);
      const float w = edge(0.0f);
      std::memcpy(lock_comp[0] + 0x58, &w, 4);
      Locks::found = g.r() % 4 ? lock_comp[0] : nullptr;
      Vec3 got = g.v(), wd = got;
      const bool wr = lock_read(lock_actor, &wd);
      want = Locks::log + (wr ? "1" : "0");
      Locks::log.clear();
      Locks::put("f%llu ", 1);
      const bool gr = Locks::found && zip::StickLockRead(lock_of(Locks::found), got);
      Locks::log += gr ? "1" : "0";
      ok = same(got, wd);
      nlocked += wr;
    } else {
      const int n = 1 + (int)(g.r() % 3);
      uint8_t* list[4];
      uint8_t saved[3][0x200];
      const float dt = g.r() % 8 ? std::uniform_real_distribution<float>(0.0f, 0.05f)(g.r) : g.f();
      for (int k = 0; k < n; k++) {
        uint8_t* c = lock_comp[k];
        randomize(c);
        c[0x25] = g.r() % 4 ? 1 : (uint8_t)g.r();
        const float scale = g.r() % 4 ? 1.0f : g.f();
        const float w = g.r() % 4 ? std::uniform_real_distribution<float>(0.0f, 0.1f)(g.r) : edge(dt * scale);
        uint8_t* actor = c + 0x100;
        std::memcpy(c + 0x10, &actor, 8);
        std::memcpy(c + 0x18, &scale, 4), std::memcpy(c + 0x58, &w, 4);
        float a0;
        std::memcpy(&a0, c + 0x54, 4);
        if (g.r() % 4) a0 = g.f() * 3.0f, std::memcpy(c + 0x54, &a0, 4);
        Locks::inst[k] = c, list[k] = c;
        Locks::mag[k] = edge(0.01f);
        const float deg10 = FloatFromBits(0x3e32b8c2);  // 10 / 57.2957764
        const float turns = (float)((int)(g.r() % 5) - 2) * FloatFromBits(0x40c90fdb);
        Locks::angle[k] = g.r() % 4 ? a0 + (g.r() & 1 ? 1.0f : -1.0f) * edge(deg10) + turns : g.f() * 4.0f;
        std::memcpy(saved[k], c, 0x200);
      }
      list[n] = lock_comp[3];
      for (int k = n; k < 3; k++) Locks::inst[k] = nullptr;
      lock_batch(list, n, dt);
      want = Locks::log;
      uint8_t wantc[3][0x200];
      for (int k = 0; k < n; k++) std::memcpy(wantc[k], lock_comp[k], 0x200), std::memcpy(lock_comp[k], saved[k], 0x200);
      Locks::log.clear();
      for (int k = 0; k < n; k++) {
        uint8_t* c = lock_comp[k];
        if ((c[0x25] & 2) || !(c[0x25] & 1)) continue;
        float scale;
        std::memcpy(&scale, c + 0x18, 4);
        zip::StickLock l = lock_of(c);
        Locks::polar(k, stick::kMoveX, stick::kMoveY);
        const bool keep = zip::StickLockUpdate(l, float(sf(dt) * sf(scale)), Locks::mag[k], Locks::angle[k]);
        std::memcpy(c + 0x48, &l, sizeof l);
        if (!keep) Locks::put("r%llu,%llu ", (uint64_t)k, 0), nremoved++;
      }
      for (int k = 0; k < n; k++) ok = ok && std::memcmp(wantc[k], lock_comp[k], 0x200) == 0;
    }
    if ((Locks::log != want || !ok) && bad++ < 10)
      std::printf("StickLock %llu (way %llu): got '%s' want '%s'%s\n", (unsigned long long)i, (unsigned long long)way,
                  Locks::log.c_str(), want.c_str(), ok ? "" : " (state differs)");
  }
  std::printf("zip_oracle_stick_lock: %llu checks (%llu created, %llu removals scheduled, %llu locked reads, %llu "
              "removed), %llu mismatches -> %s\n",
              (unsigned long long)NL, (unsigned long long)nmade, (unsigned long long)nsched,
              (unsigned long long)nlocked, (unsigned long long)nremoved, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // 0x1394af0(driver, next, data): driver OnExit on random driver bytes; the vf21 slot, actor +0x10 and cache
  // +0x128 point at fakes, the 0x88 / 0x1b0 components are present or not, the flag bytes random.
  redirect(exe, 0x119f330, (uint64_t)&Exits::Base);
  redirect(exe, 0x34717c0, (uint64_t)&Exits::Off88);
  redirect(exe, 0xf2a4f0, (uint64_t)&Exits::Off1b0);
  redirect(exe, 0x29ba730, (uint64_t)&Exits::Id);
  redirect(exe, 0x2a3eea0, (uint64_t)&Exits::Event);
  redirect(exe, 0x145f1f0, (uint64_t)&Exits::Clamp);
  redirect(exe, 0xf73920, (uint64_t)&Exits::SwingCam);
  redirect(exe, 0xf7bfc0, (uint64_t)&Exits::ClearMode);
  redirect(exe, 0x105c380, (uint64_t)&Exits::Release);
  redirect(exe, 0x105e270, (uint64_t)&Exits::Active);
  redirect(exe, 0xf745f0, (uint64_t)&Exits::ZOverride);
  redirect(exe, 0x107dad0, (uint64_t)&Exits::Config);
  using OnExit = MSABI void (*)(zip::WebZipDrv*, const void*, const void*);
  using CamExit = MSABI void (*)(zip::WebZipDrv*, const void*, uint64_t);
  const OnExit on_exit = (OnExit)exe.va(0x1394af0), sling_exit = (OnExit)exe.va(0x1380400);
  const CamExit cam_exit = (CamExit)exe.va(0x1395370);
  alignas(16) static uint8_t camera[0x1000], htm[0x800], cfg[0x280];
  Exits::htm = htm, Exits::cfg = cfg;
  Exits::events = (const void*)exe.va(0xbb51c20);
  uint64_t vt[0x20] = {}, cvt[0x20] = {};
  vt[0xa8 / 8] = (uint64_t)cam_exit;
  cvt[0xc0 / 8] = (uint64_t)&Exits::Shake;
  const uint64_t pcvt = (uint64_t)cvt;
  std::memcpy(camera, &pcvt, 8);
  alignas(16) uint8_t cache[0x200] = {}, actor[0x10] = {}, comp[2][0x10] = {}, comp80[0x10] = {}, next[0x10] = {};
  const uint64_t NE = 200000;
  uint64_t nclamp = 0, nevent = 0, nsling = 0, ntweak = 0, nshake = 0;
  bad = 0;
  for (uint64_t i = 0; i < NE; i++) {
    zip::WebZipDrv d;
    auto* db = (uint8_t*)&d;
    for (size_t k = 0; k < sizeof d; k++) db[k] = (uint8_t)g.r();
    const uint64_t pvt = (uint64_t)vt, pa = (uint64_t)actor, pc = (uint64_t)cache, ph = (uint64_t)htm;
    std::memcpy(db, &pvt, 8);
    std::memcpy(db + 0x10, &pa, 8);
    std::memcpy(db + 0x110, &ph, 8);
    std::memcpy(db + 0x128, &pc, 8);
    const uint8_t pick[4] = {0, 1, 0x80, (uint8_t)g.r()};
    d.f311 = pick[g.r() % 4], d.f30c = pick[g.r() % 4], d.exited = pick[g.r() % 4], d.f310 = pick[g.r() % 4];
    // vf21's tweak needs +0x312 and five clear flags: mostly 0.
    for (uint8_t* f : {&d.f2fc, &d.f2fd, &d.f301, &d.f309, &d.f30a}) *f = g.r() % 8 < 6 ? 0 : pick[g.r() % 4];
    d.f312 = pick[g.r() % 4];
    d.dir = g.v();
    Exits::active = g.r() & 1;
    htm[0x7ff] = (uint8_t)g.r();
    const uint32_t mode = g.r() & 1 ? 8 : (uint32_t)g.r() % 12;
    std::memcpy(camera + 0x788, &mode, 4);
    std::memset(camera + 0x80, 0, 8);
    for (int k = 0; k < 8; k++) cfg[0x26c + k] = (uint8_t)g.r();
    Exits::c80 = g.r() & 1 ? comp80 : nullptr;
    std::memcpy(cache + 0x80, &Exits::c80, 8);
    Exits::c88 = g.r() & 1 ? comp[0] : nullptr;
    Exits::c1b0 = g.r() & 1 ? comp[1] : nullptr;
    std::memcpy(cache + 0x88, &Exits::c88, 8);
    std::memcpy(cache + 0x1b0, &Exits::c1b0, 8);
    Exits::cam = g.r() & 1 ? camera : nullptr;
    std::memcpy(cache + 0x108, &Exits::cam, 8);
    Exits::drv = &d, Exits::next = next, Exits::actor = actor;
    zip::WebZipDrv q = d;
    const uint64_t way = i % 4;  // OnExit, sling OnExit, vf21 alone with full 0 / 1
    Exits::log.clear();
    if (way < 2)
      (way ? sling_exit : on_exit)(&d, next, nullptr);
    else
      cam_exit(&d, next, way - 2);
    const std::string want = Exits::log;
    Exits w;
    std::memset(camera + 0x80, 0, 8);
    Exits::log.clear();
    if (way == 0)
      zip::DriverExit(q, w);
    else if (way == 1)
      zip::SlingExit(q, w);
    else
      zip::ZipCameraExit(q, way == 3, w);
    nsling += way == 1 && Exits::cam;
    nclamp += want.find('S') != std::string::npos;
    nevent += want.find('E') != std::string::npos;
    ntweak += want.find('Z') != std::string::npos;
    nshake += want.find('K') != std::string::npos;
    if ((Exits::log != want || std::memcmp(&d, &q, sizeof d) != 0) && bad++ < 10)
      std::printf("DriverExit %llu: got '%s' want '%s'%s\n", (unsigned long long)i, Exits::log.c_str(), want.c_str(),
                  std::memcmp(&d, &q, sizeof d) ? " (driver differs)" : "");
  }
  std::printf("zip_oracle_exit: %llu checks (%llu exit events, %llu stick clamps, %llu sling SwingCam exits, %llu "
              "camera Z overrides, %llu shakes), %llu mismatches -> %s\n",
              (unsigned long long)NE, (unsigned long long)nevent, (unsigned long long)nclamp, (unsigned long long)nsling,
              (unsigned long long)ntweak, (unsigned long long)nshake, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // Platform callbacks: processor batch 0x1392610 and driver batch 0x1395ad0 on random state bytes, the live
  // flags +0x25 mostly 1, unit and random yaws.
  redirect(exe, 0x35139d0, (uint64_t)&Plats::Lookup);
  redirect(exe, 0x3534300, (uint64_t)&Plats::Yaw);
  redirect(exe, 0x3533c10, (uint64_t)&Plats::Point);
  redirect(exe, 0x29ba030, (uint64_t)&Plats::Base4);
  redirect(exe, 0x119fae0, (uint64_t)&Plats::Base1);
  using Batch = MSABI void (*)(void**, int, float);
  const Batch proc_batch = (Batch)exe.va(0x1392610), drv_batch = (Batch)exe.va(0x1395ad0);
  alignas(16) static uint8_t plat_cache[0x100], plat_mover[0x10];
  Plats::mover = plat_mover;
  const uint64_t pm = (uint64_t)plat_mover, pcache = (uint64_t)plat_cache;
  std::memcpy(plat_cache + 0xf8, &pm, 8);
  const uint64_t NP = 400000;
  uint64_t nlive = 0;
  bad = 0;
  for (uint64_t i = 0; i < NP; i++) {
    const bool proc = i & 1;
    const uint8_t flags = g.r() % 4 ? 1 : (uint8_t)g.r();
    const bool live = (flags & 3) == 1;
    Plats::q = g.r() & 1 ? AxisAngle(g.v(), 3.0f * g.f()) : Quat{g.f(), g.f(), g.f(), g.f()};
    Plats::shift = g.v();
    Plats w;
    const uint64_t looked = Plats::lookups;
    bool same_bytes;
    if (proc) {
      zip::WebZipProc p;
      auto* b = (uint8_t*)&p;
      for (size_t k = 0; k < sizeof p; k++) b[k] = (uint8_t)g.r();
      std::memcpy(b + 0xf0, &pcache, 8);
      b[0x25] = flags;
      zip::WebZipProc o = p;
      void* list[2] = {&p, nullptr};  // the loop reads the next entry for its prefetch
      proc_batch(list, 1, g.f());
      if (live) zip::ProcPlatformMoved(o, w);
      same_bytes = std::memcmp(&p, &o, sizeof p) == 0;
    } else {
      zip::WebZipDrv d;
      auto* b = (uint8_t*)&d;
      for (size_t k = 0; k < sizeof d; k++) b[k] = (uint8_t)g.r();
      std::memcpy(b + 0x128, &pcache, 8);
      b[0x25] = flags;
      zip::WebZipDrv o = d;
      void* list[2] = {&d, nullptr};  // the loop reads the next entry for its prefetch
      drv_batch(list, 1, g.f());
      if (live) zip::DriverPlatformMoved(o, w);
      same_bytes = std::memcmp(&d, &o, sizeof d) == 0;
    }
    nlive += live;
    if ((!same_bytes || (Plats::lookups != looked) != live) && bad++ < 10)
      std::printf("platform %llu (%s, flags %02x): %s\n", (unsigned long long)i, proc ? "processor" : "driver", flags,
                  same_bytes ? "platform looked up on a skipped state" : "state differs");
  }
  std::printf("zip_oracle_platform: %llu checks (%llu live), %llu mismatches -> %s\n", (unsigned long long)NP,
              (unsigned long long)nlive, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;
  return fails ? 1 : 0;
}
