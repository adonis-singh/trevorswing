// Oracle test of HeroStateJumpLandIdle (port/state/jump_land_idle.cpp) on random object bytes and callee answers.
// Driver JumpLandIdleLocal: enter vf11 0x1366250, transitions vf12 0x1366330 (with 0x1366a50 and 0x14563b0 real),
// exit vf13 0x13667d0, vf23 0x1366840. Processor: enter vf11 0x1365b40, reset vf10 0x1365b20, exit vf13 0x1365cc0,
// move vf20 0x1365d00 (Rotate 0x31297d0 real), anim vf25 0x1365d10, event vf28 0x1365dd0. Every other callee is a
// logging stub; the Idle bases and the window calls write object bytes, so the order of the overrides' own writes
// against them shows. Compares the result, the call logs, the driver and the processor bytes.
// Needs the game files. Usage: state_jump_land_idle_oracle <recordings dir> <test set file> [cases]
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_land_idle.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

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
};

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-41f};
  return k[r.next() % 12];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }
float near(Rng& r, float t, float w) { return r.chance(10) ? t : r.chance(5) ? ext(r) : r.uni(t - w, t + w); }

enum Call : uint32_t {
  kRange, kWindowReset, kGraphTime, kGraphEvent, kTis, kLock60, kActor, kEnd2d8, kTrkMode, kAnimTrans, kVf20, kTm,
  kIdleEnter, kIdleReset, kIdleExit, kIdleAnim, kIdleEvent, kIdleVf23, kWindowInit, kLockHold, kBegin2d8, kFlag,
  kSetFlag, kClearFlag, kLimits, kGraphVar, kGraphHas, kRate, kClipFlag, kBlend, kMoverStop, kStick, kMove, kCount
};

constexpr uint32_t kSlots[] = {0x398, 0x6f8, 0x700, 0xb0, 0x7c0, 0x728, 0x2a8, 0x70, 0x68};
constexpr int kNoSlot = 0x7fff;
constexpr uint32_t kCurH = 0x6160;

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  int took[0x800 / 8] = {};
  const uint8_t* base;
  // Answers.
  int taker;
  bool curOk, gev, actor, animTrans, vf20, idleVf23, flag, graphHas, stickOk;
  int32_t trkMode;
  uint32_t idleAnim;
  uint8_t baseByte;
  float r1, r2, gt, tis[2], limFall, mag;
  int tisN;
  uint8_t window[0x20];  // what the window calls write to +0x180..+0x1a0
  const void* drvVt[0x20] = {};
  const void* tmVt[0x100] = {};
  const void* lockVt[0x10] = {};
  const void* flagsVt[0x10] = {};
  alignas(16) uint8_t drv[0x1c8] = {}, lp[0x188] = {}, data[0x54] = {}, actorObj[0x10] = {}, xform[0x40] = {},
                      tm[0x10] = {}, cache[0x2e0] = {}, graph[0x600] = {}, lock60[0x10] = {}, o2d8[0x10] = {},
                      trk[0x10] = {}, curInst[0x3d0] = {}, flags[0x10] = {}, comp2a8[0x60] = {}, owner[0x10] = {},
                      mover[0x10] = {}, msg[0x10] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

bool tm(int who, uint32_t slot) {
  call(who, kTm), val(who, slot);
  const bool took = int(slot) == c.taker;
  if (who && took) c.took[slot / 8]++;
  return took;
}
void logRequest(int who, const uint8_t* q) {
  uint8_t b[0x26];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x10, 0, 4);
  b[0x25] &= 1;
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI void* s_handleGet(uint8_t* at, uint32_t* h, uint64_t) {
  need(at == c.graph + 0x70);
  *h = kCurH;
  return h;
}
MSABI void* s_registry(void*, uint32_t h) { return need(h == kCurH), c.curOk ? c.curInst : nullptr; }
MSABI float s_range(void* actor, void* inst, uint32_t key) {
  need(actor == c.actorObj && inst == c.curInst);
  call(1, kRange), val(1, key);
  return key == 0x4e54fa8f ? c.r1 : c.r2;
}
MSABI void s_windowReset(void* actor, uint8_t* w, uint32_t z) {
  need(actor == c.actorObj && w == c.drv + 0x180 && z == 0);
  call(1, kWindowReset);
  std::memcpy(w, c.window, sizeof c.window);
}
MSABI void s_windowInit(uint8_t* w, float t) {
  need(w == c.drv + 0x180);
  call(1, kWindowInit), val(1, t);
  std::memcpy(w, c.window, sizeof c.window);
}
MSABI float s_graphTime(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphTime), c.gt;
}
MSABI bool s_graphEvent(void* g, uint64_t z) {
  need(g == c.graph && uint32_t(z) == 0);
  return call(1, kGraphEvent), c.gev;
}
MSABI float s_tis(void* d) { return need(d == c.drv), call(1, kTis), c.tis[c.tisN++ & 1]; }
MSABI void s_lock60(void* l, uint32_t a, uint32_t b) { need(l == c.lock60), call(1, kLock60), val(1, a), val(1, b); }
MSABI void s_lockHold(void* l, uint32_t a, uint32_t b, float f) {
  need(l == c.lock60), call(1, kLockHold), val(1, a), val(1, b), val(1, f);
}
MSABI bool s_actor(void* a) { return need(a == c.actorObj), call(1, kActor), c.actor; }
MSABI void s_end2d8(void* o) { need(o == c.o2d8), call(1, kEnd2d8); }
MSABI void s_begin2d8(void* o) { need(o == c.o2d8), call(1, kBegin2d8); }
MSABI int32_t s_trkMode(void* t) { return need(t == c.trk), call(1, kTrkMode), c.trkMode; }
MSABI bool s_animTrans(void* d, uint8_t* w, int32_t k, const uint8_t* q) {
  need(d == c.drv && w == c.drv + 0x180);
  call(1, kAnimTrans), val(1, k), logRequest(1, q);
  return c.animTrans;
}
MSABI bool s_vf20(void* d) { return need(d == c.drv), call(1, kVf20), c.vf20; }

MSABI void s_idleEnterD(uint8_t* d, const uint8_t* data) {
  need(d == c.drv && data == c.data);
  call(1, kIdleEnter), d[0x17d] = c.baseByte, d[0x1c3] = c.baseByte;
}
MSABI void s_idleExitD(uint8_t* d) { need(d == c.drv), call(1, kIdleExit), d[0x1c3] = c.baseByte; }
MSABI bool s_idleVf23D(uint8_t* d) { return need(d == c.drv), call(1, kIdleVf23), c.idleVf23; }
MSABI void s_idleEnterP(uint8_t* p, const uint8_t* data) {
  need(p == c.lp && data == c.data);
  call(1, kIdleEnter), p[0x160] = c.baseByte, p[0x181] = c.baseByte;
}
MSABI void s_idleResetP(uint8_t* p) { need(p == c.lp), call(1, kIdleReset), p[0x182] = c.baseByte; }
MSABI void s_idleExitP(uint8_t* p) { need(p == c.lp), call(1, kIdleExit); }
MSABI uint32_t s_idleAnimP(uint8_t* p, uint32_t arg) {
  need(p == c.lp);
  return call(1, kIdleAnim), val(1, arg), c.idleAnim;
}
MSABI void s_idleEventP(uint8_t* p, const uint8_t* m) { need(p == c.lp && m == c.msg), call(1, kIdleEvent); }
MSABI bool s_flag(void* f, uint32_t bit) { return need(f == c.flags), call(1, kFlag), val(1, bit), c.flag; }
MSABI void s_setFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kSetFlag), val(1, bit); }
MSABI void s_clearFlag(void* f, uint32_t bit) { need(f == c.flags), call(1, kClearFlag), val(1, bit); }
MSABI void s_limits(void* o, float* fall, void* speed) {
  need(o == c.owner && *fall == 0.0f && speed == nullptr);
  call(1, kLimits), *fall = c.limFall;
}
MSABI void s_graphVar(void* g, uint32_t name, uint32_t v) {
  need(g == c.graph);
  call(1, kGraphVar), val(1, name), val(1, v);
}
MSABI bool s_graphHas(void* g, uint32_t a) { return need(g == c.graph), call(1, kGraphHas), val(1, a), c.graphHas; }
MSABI void s_rate(void* g, float rate, uint32_t z) { need(g == c.graph), call(1, kRate), val(1, rate), val(1, z); }
MSABI void s_clipFlag(void* inst, uint32_t key, uint8_t b) {
  need(inst == c.curInst);
  call(1, kClipFlag), val(1, key), val(1, b);
}
MSABI void s_blend(void* o, float w, uint8_t b) { need(o == c.comp2a8), call(1, kBlend), val(1, w), val(1, b); }
MSABI void s_moverStop(void* m) { need(m == c.mover), call(1, kMoverStop); }
MSABI bool s_stick(void* a, float* mag, void* out, float x, float y) {
  need(a == c.actorObj && out != nullptr);
  call(1, kStick), val(1, x), val(1, y);
  *mag = c.mag;
  return c.stickOk;
}
MSABI void s_move(void* m, const float* disp, const float* facing, uint8_t a, uint8_t b) {
  need(m == c.mover);
  call(1, kMove), put_bytes(1, disp, 12), put_bytes(1, facing, 12), val(1, a), val(1, b);
}

MSABI bool s_tm398(void* t, uint32_t a, uint32_t b, uint8_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x398);
}
MSABI bool s_tm6f8(void* t, uint32_t a, uint32_t b) { return need(t == c.tm), val(1, a), val(1, b), tm(1, 0x6f8); }
MSABI bool s_tm700(void* t, uint32_t a, uint32_t b, uint32_t d) {
  return need(t == c.tm), val(1, a), val(1, b), val(1, d), tm(1, 0x700);
}
MSABI bool s_tmb0(void* t, const float* v, uint32_t a, uint32_t b) {
  need(t == c.tm);
  put_bytes(1, v, 12), val(1, a), val(1, b);
  return tm(1, 0xb0);
}
MSABI bool s_tm7c0(void* t) { return need(t == c.tm), tm(1, 0x7c0); }
MSABI bool s_tm728(void* t) { return need(t == c.tm), tm(1, 0x728); }
MSABI bool s_tm2a8(void* t, uint8_t type, uint32_t flags, const void* dir, const void* data, float w) {
  need(t == c.tm);
  val(1, type), val(1, flags), val(1, dir != nullptr), val(1, data != nullptr), val(1, w);
  return tm(1, 0x2a8);
}
MSABI bool s_tm68(void* t, uint8_t a, uint32_t b, uint32_t d, uint8_t bit, uint32_t anim, uint64_t q, float one,
                  uint8_t e, uint8_t f, uint8_t g, uint8_t h, float z, uint8_t i) {
  need(t == c.tm);
  val(1, a), val(1, b), val(1, d), val(1, bit), val(1, anim), val(1, q), val(1, one);
  val(1, e), val(1, f), val(1, g), val(1, h), val(1, z), val(1, i);
  return tm(1, 0x68);
}
MSABI bool s_tm70(void* t, uint32_t mode, uint32_t b, uint32_t d, uint8_t e, uint32_t h1, uint32_t h2, uint32_t h3,
                  float f1, uint8_t g, uint32_t h, float f2) {
  need(t == c.tm);
  val(1, mode), val(1, b), val(1, d), val(1, e), val(1, h1), val(1, h2), val(1, h3), val(1, f1), val(1, g);
  val(1, h), val(1, f2);
  return tm(1, 0x70);
}

// ---- the port's envs: the same calls and answers ----
struct Port final : JumpLandIdleEnv {
  void IdleOnEnter(const JumpLandIdleData&) override {
    call(0, kIdleEnter), c.drv[0x17d] = c.baseByte, c.drv[0x1c3] = c.baseByte;
  }
  void IdleOnExit() override { call(0, kIdleExit), c.drv[0x1c3] = c.baseByte; }
  bool IdleVf23() override { return call(0, kIdleVf23), c.idleVf23; }
  void WindowInit() override { call(0, kWindowInit), val(0, -1.0f), std::memcpy(c.drv + 0x180, c.window, 0x20); }
  void Lock60Hold() override { call(0, kLockHold), val(0, 0u), val(0, 2u), val(0, 0.0f); }
  bool Begin2d8() override {
    if (!get<void*>(c.cache + 0x2d8)) return false;
    return call(0, kBegin2d8), true;
  }
  bool HasGraph() override { return get<void*>(c.cache + 0x50); }
  bool CurrentClip(uint32_t* id) override {
    if (!c.curOk) return false;
    *id = get<uint32_t>(c.curInst + 0x3c8);
    return true;
  }
  float ClipRange(uint32_t key) override { return call(0, kRange), val(0, key), key == 0x4e54fa8f ? c.r1 : c.r2; }
  void WindowReset() override { call(0, kWindowReset), std::memcpy(c.drv + 0x180, c.window, sizeof c.window); }
  float GraphTime() override { return call(0, kGraphTime), c.gt; }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  bool GraphEvent() override { return call(0, kGraphEvent), c.gev; }
  float TimeInState() override { return call(0, kTis), c.tis[c.tisN++ & 1]; }
  void Lock60Release() override {
    if (get<void*>(c.cache + 0x60)) call(0, kLock60), val(0, 0u), val(0, 2u);
  }
  bool Actor3471260() override { return call(0, kActor), c.actor; }
  bool End2d8() override {
    if (!get<void*>(c.cache + 0x2d8)) return false;
    return call(0, kEnd2d8), true;
  }
  int32_t TrackerMode() override { return call(0, kTrkMode), c.trkMode; }
  bool AnimTransition(const AnimTransitionRequest& q) override {
    call(0, kAnimTrans), val(0, -1), logRequest(0, reinterpret_cast<const uint8_t*>(&q));
    return c.animTrans;
  }
  bool DriverVf20() override { return call(0, kVf20), c.vf20; }

  bool Tm398() override { return val(0, 0u), val(0, 1u), val(0, uint8_t(1)), tm(0, 0x398); }
  bool Tm6f8() override { return val(0, 0x85a6f299u), val(0, 0u), tm(0, 0x6f8); }
  bool Tm700() override { return val(0, 0u), val(0, 0u), val(0, 0u), tm(0, 0x700); }
  bool TmB0(const Vec3& v) override { return put_bytes(0, &v, 12), val(0, 0u), val(0, 0u), tm(0, 0xb0); }
  bool Tm7c0() override { return tm(0, 0x7c0); }
  bool Tm728() override { return tm(0, 0x728); }
  bool Tm2a8() override {
    val(0, uint8_t(3)), val(0, 0x22u), val(0, false), val(0, false), val(0, 0.2f);
    return tm(0, 0x2a8);
  }
  bool Tm68(uint8_t a, uint8_t b, uint32_t anim) override {
    val(0, uint8_t(a)), val(0, 0u), val(0, 0u), val(0, uint8_t(b)), val(0, anim), val(0, uint64_t(0)), val(0, 1.0f);
    for (int i = 0; i < 4; ++i) val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return tm(0, 0x68);
  }
  bool Tm70(uint32_t mode) override {
    val(0, mode), val(0, 0u), val(0, 0u), val(0, uint8_t(0)), val(0, 0xccf0abb4u), val(0, 0xbc424c14u);
    val(0, 0x6c5e4010u), val(0, 0.0f), val(0, uint8_t(0)), val(0, 0u), val(0, 0.0f);
    return tm(0, 0x70);
  }
};

struct PortProc final : JumpLandIdleProcEnv {
  uint32_t arg = 0;
  void IdleOnEnter(const JumpLandIdleData&) override {
    call(0, kIdleEnter), c.lp[0x160] = c.baseByte, c.lp[0x181] = c.baseByte;
  }
  void IdleReset() override { call(0, kIdleReset), c.lp[0x182] = c.baseByte; }
  void IdleOnExit() override { call(0, kIdleExit); }
  uint32_t IdleAnim(uint32_t a) override { return call(0, kIdleAnim), val(0, a), c.idleAnim; }
  void IdleEvent() override { call(0, kIdleEvent); }
  bool Flag(uint32_t bit) override {
    if (!get<void*>(c.cache + 0xa8)) return false;
    return call(0, kFlag), val(0, bit), c.flag;
  }
  void SetFlag(uint32_t bit) override { call(0, kSetFlag), val(0, bit); }
  void ClearFlag(uint32_t bit) override {
    if (get<void*>(c.cache + 0xa8)) call(0, kClearFlag), val(0, bit);
  }
  float RunLandMaxFall() override { return call(0, kLimits), c.limFall; }
  void SetGraphVar(uint32_t name, uint32_t v) override { call(0, kGraphVar), val(0, name), val(0, v); }
  bool GraphHas(uint32_t a) override { return call(0, kGraphHas), val(0, a), c.graphHas; }
  void SetGraphRate(float rate) override { call(0, kRate), val(0, rate), val(0, 0u); }
  void ClipFlag() override {
    if (c.curOk) call(0, kClipFlag), val(0, 0x5398d53bu), val(0, uint8_t(1));
  }
  int32_t Mode2a8() override {
    const uint8_t* w = get<uint8_t*>(c.cache + 0x2a8);
    return w ? get<int32_t>(w + 0x50) : 0;
  }
  void Blend2a8() override { call(0, kBlend), val(0, 0.25f), val(0, uint8_t(1)); }
  void MoverStop() override { call(0, kMoverStop); }
  bool StickMag(float* mag) override {
    call(0, kStick), val(0, 2.0f), val(0, 11.5f);
    *mag = c.mag;
    return c.stickOk;
  }
  const Mat4& Transform() override {
    const uint8_t* m = get<uint8_t*>(c.actorObj);
    return *reinterpret_cast<const Mat4*>(m ? m : c.base + 0xa019980);
  }
  void GraphRoot(Quat* q, Vec3* t) override {
    std::memcpy(q, c.graph + 0x538 + 4, sizeof *q);
    std::memcpy(t, c.graph + 0x538 + 0x14, sizeof *t);
  }
  void Move(const Vec3& disp, const Vec3& facing) override {
    call(0, kMove), put_bytes(0, &disp, 12), put_bytes(0, &facing, 12), val(0, uint8_t(0)), val(0, uint8_t(0));
  }
};

// f: the function under test (its unchecked pointers always exist).
void randomize(Rng& r, int f) {
  for (auto& b : c.drv) b = uint8_t(r.next());
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actorObj);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  const float t = r.uni(-0.2f, 2.0f);
  c.gt = r.chance(5) ? ext(r) : t;
  put(c.drv + 0x19c, r.chance(30) ? -1.0f : near(r, t, 0.5f));
  put(c.drv + 0x1b8, near(r, t, 0.5f));
  put(c.drv + 0x1bc, near(r, t, 0.5f));
  const uint32_t clip = uint32_t(r.next());
  put(c.curInst + 0x3c8, clip);
  put(c.drv + 0x1b0, r.chance(30) ? clip : uint32_t(r.next()));
  c.drv[0x1c0] = r.chance(40) ? 0 : uint8_t(r.next());
  c.drv[0x1c1] = r.chance(70) ? 0 : uint8_t(r.next());
  c.drv[0x1c3] = r.chance(50) ? 0 : uint8_t(r.next());

  for (auto& b : c.lp) b = uint8_t(r.next());
  put64(c.lp + 0x10, c.actorObj);
  put64(c.lp + 0xf0, c.cache);
  if (r.chance(50)) put(c.lp + 0x174, 0u);
  if (r.chance(50)) put(c.lp + 0x178, 0u);
  c.lp[0x180] = r.chance(70) ? 0 : uint8_t(r.next());
  c.lp[0x181] = r.chance(50) ? 0 : uint8_t(r.next());
  c.lp[0x182] = r.chance(50) ? 0 : uint8_t(r.next());
  c.lp[0x184] = r.chance(30) ? 0 : uint8_t(r.next());

  for (auto& b : c.data) b = uint8_t(r.next());
  put(c.data + 0x44, val(r, 0, 20));
  for (int i = 0x4d; i <= 0x51; ++i) c.data[i] = r.chance(50) ? 0 : uint8_t(r.next());

  put64(c.tm, c.tmVt);
  put64(c.lock60, c.lockVt);
  put64(c.flags, c.flagsVt);
  put64(c.cache + 0x50, f != 3 || r.chance(80) ? c.graph : nullptr);
  put64(c.cache + 0x60, f == 1 || r.chance(80) ? c.lock60 : nullptr);
  put64(c.cache + 0x80, c.owner);
  put64(c.cache + 0xa8, f == 4 || r.chance(80) ? c.flags : nullptr);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x250, c.trk);
  put64(c.cache + 0x2a8, r.chance(80) ? c.comp2a8 : nullptr);
  put<int32_t>(c.comp2a8 + 0x50, r.chance(80) ? int32_t(r.next() % 4) : int32_t(r.next()));
  put64(c.cache + 0x2d8, r.chance(60) ? c.o2d8 : nullptr);
  for (auto& b : c.graph) b = uint8_t(r.next());
  for (int i = 0; i < 7; ++i) put(c.graph + 0x538 + 4 + 4 * i, r.chance(15) ? ext(r) : r.uni(-2, 2));
  for (auto& b : c.window) b = uint8_t(r.next());
  put(c.window + 0x1c, r.chance(50) ? -1.0f : near(r, t, 0.5f));
  for (int i = 0; i < 16; ++i) put(c.xform + 4 * i, r.chance(15) ? ext(r) : r.uni(-1, 1));
  put64(c.actorObj, r.chance(90) ? c.xform : nullptr);

  const int n = sizeof kSlots / sizeof kSlots[0];
  c.taker = r.chance(25) ? kNoSlot : int(kSlots[r.next() % n]);
  c.curOk = r.chance(85), c.gev = r.chance(40), c.actor = r.chance(60), c.animTrans = r.chance(8);
  c.vf20 = r.chance(10), c.trkMode = r.chance(50) ? 1 : int32_t(r.next() % 6);
  c.r1 = r.chance(30) ? -1.0f : val(r, -1, 2), c.r2 = r.chance(30) ? -1.0f : val(r, -1, 2);
  c.tis[0] = near(r, 0.1f, 0.2f), c.tis[1] = r.chance(70) ? c.tis[0] : near(r, 0.1f, 0.2f);
  c.idleVf23 = r.chance(50), c.flag = r.chance(30), c.graphHas = r.chance(50), c.stickOk = r.chance(70);
  c.idleAnim = uint32_t(r.next()), c.baseByte = uint8_t(r.next());
  c.limFall = near(r, get<float>(c.data + 0x44), 2.0f);
  c.mag = near(r, 0.4f, 0.4f);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 300000;
  ts::Checker k{"state_jump_land_idle_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28d2480, (const void*)&s_handleGet},  {0x28b6720, (const void*)&s_registry},
      {0x3257000, (const void*)&s_range},      {0x14563e0, (const void*)&s_windowReset},
      {0x1456b20, (const void*)&s_windowInit}, {0x28cc750, (const void*)&s_graphTime},
      {0x28cb8c0, (const void*)&s_graphEvent}, {0x3673d70, (const void*)&s_tis},
      {0x3471260, (const void*)&s_actor},      {0xf20c50, (const void*)&s_end2d8},
      {0xf1ec40, (const void*)&s_begin2d8},    {0xf30370, (const void*)&s_trkMode},
      {0x11a0420, (const void*)&s_animTrans},  {0x1363450, (const void*)&s_idleEnterD},
      {0x13635d0, (const void*)&s_idleExitD},  {0x13642f0, (const void*)&s_idleVf23D},
      {0x1360320, (const void*)&s_idleEnterP}, {0x1360230, (const void*)&s_idleResetP},
      {0x1360860, (const void*)&s_idleExitP},  {0x1360fb0, (const void*)&s_idleAnimP},
      {0x13615e0, (const void*)&s_idleEventP}, {0x144c000, (const void*)&s_limits},
      {0x28ce990, (const void*)&s_graphVar},   {0x28cd810, (const void*)&s_graphHas},
      {0x28ce590, (const void*)&s_rate},       {0x28daca0, (const void*)&s_clipFlag},
      {0xf09eb0, (const void*)&s_blend},       {0x3514aa0, (const void*)&s_moverStop},
      {0xf0c660, (const void*)&s_stick},       {0x35145b0, (const void*)&s_move},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.drvVt[0xa0 / 8] = (const void*)&s_vf20;
  c.lockVt[0x50 / 8] = (const void*)&s_lockHold;
  c.lockVt[0x58 / 8] = (const void*)&s_lock60;
  c.flagsVt[0x50 / 8] = (const void*)&s_setFlag;
  c.flagsVt[0x58 / 8] = (const void*)&s_clearFlag;
  c.flagsVt[0x60 / 8] = (const void*)&s_flag;
  const std::pair<uint32_t, const void*> tms[] = {
      {0x398, (const void*)&s_tm398}, {0x6f8, (const void*)&s_tm6f8}, {0x700, (const void*)&s_tm700},
      {0xb0, (const void*)&s_tmb0},   {0x7c0, (const void*)&s_tm7c0}, {0x728, (const void*)&s_tm728},
      {0x2a8, (const void*)&s_tm2a8}, {0x70, (const void*)&s_tm70},   {0x68, (const void*)&s_tm68},
  };
  for (auto [off, fn] : tms) c.tmVt[off / 8] = fn;

  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1366330);
  auto o_denter = o.fn<MSABI void (*)(void*, void*)>(0x1366250);
  auto o_dexit = o.fn<MSABI void (*)(void*)>(0x13667d0);
  auto o_vf23 = o.fn<MSABI bool (*)(void*)>(0x1366840);
  auto o_penter = o.fn<MSABI void (*)(void*, void*)>(0x1365b40);
  auto o_preset = o.fn<MSABI void (*)(void*)>(0x1365b20);
  auto o_pexit = o.fn<MSABI void (*)(void*)>(0x1365cc0);
  auto o_move = o.fn<MSABI void (*)(void*)>(0x1365d00);
  auto o_panim = o.fn<MSABI uint32_t (*)(void*, uint32_t)>(0x1365d10);
  auto o_event = o.fn<MSABI void (*)(void*, void*)>(0x1365dd0);
  static Port port;
  static PortProc pp;
  const char* names[] = {"0x1366330", "0x1366250", "0x13667d0", "0x1366840", "0x1365b40",
                         "0x1365b20", "0x1365cc0", "0x1365d00", "0x1365d10", "0x1365dd0"};
  constexpr int kFns = sizeof names / sizeof names[0];
  int n_true = 0, n_soft = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomize(r, f);
      const uint32_t arg = uint32_t(r.next());
      alignas(16) uint8_t drv0[sizeof c.drv], lp0[sizeof c.lp];
      std::memcpy(drv0, c.drv, sizeof drv0);
      std::memcpy(lp0, c.lp, sizeof lp0);
      for (auto& l : c.log) l.clear();
      c.tisN = 0;
      uint32_t want = 0, got = 0;
      switch (f) {
        case 0: want = o_check(c.drv); break;
        case 1: o_denter(c.drv, c.data); break;
        case 2: o_dexit(c.drv); break;
        case 3: want = o_vf23(c.drv); break;
        case 4: o_penter(c.lp, c.data); break;
        case 5: o_preset(c.lp); break;
        case 6: o_pexit(c.lp); break;
        case 7: o_move(c.lp); break;
        case 8: want = o_panim(c.lp, arg); break;
        case 9: o_event(c.lp, c.msg); break;
      }
      alignas(16) uint8_t drvW[sizeof c.drv], lpW[sizeof c.lp];
      std::memcpy(drvW, c.drv, sizeof drvW);
      std::memcpy(lpW, c.lp, sizeof lpW);
      std::memcpy(c.drv, drv0, sizeof drv0);
      std::memcpy(c.lp, lp0, sizeof lp0);
      c.tisN = 0;
      auto& d = *reinterpret_cast<JumpLandIdleDriver*>(c.drv);
      auto& p = *reinterpret_cast<JumpLandIdleProc*>(c.lp);
      const auto& data = *reinterpret_cast<const JumpLandIdleData*>(c.data);
      switch (f) {
        case 0: got = JumpLandIdleCheckTransitions(d, port); break;
        case 1: JumpLandIdleDriverOnEnter(d, data, port); break;
        case 2: JumpLandIdleDriverOnExit(d, port); break;
        case 3: got = JumpLandIdleDriverVf23(port); break;
        case 4: JumpLandIdleProcOnEnter(p, data, pp); break;
        case 5: JumpLandIdleProcReset(p, pp); break;
        case 6: JumpLandIdleProcOnExit(pp); break;
        case 7: JumpLandIdleProcMove(p, pp); break;
        case 8: got = JumpLandIdleProcAnim(p, arg, pp); break;
        case 9: JumpLandIdleProcEvent(p, pp); break;
      }
      char what[64];
      std::snprintf(what, sizeof what, "%s result", names[f]);
      k.eq_u32(got, want, what, i);
      std::snprintf(what, sizeof what, "%s calls", names[f]);
      k.eq_bytes(c.log[0], c.log[1], what, i);
      std::snprintf(what, sizeof what, "%s driver", names[f]);
      k.eq_bytes({c.drv, sizeof c.drv}, {drvW, sizeof drvW}, what, i);
      std::snprintf(what, sizeof what, "%s processor", names[f]);
      k.eq_bytes({c.lp, sizeof c.lp}, {lpW, sizeof lpW}, what, i);
      if (f == 0) n_true += want;
      if (f == 4) n_soft += lpW[0x183];
    }
  }
  std::fprintf(stderr, "%d cases, check %d true, enter %d soft; original's calls: %d ranges, %d window resets, "
               "%d anim transitions, %d moves, %d mover stops, %d idle anims\n",
               n, n_true, n_soft, c.cnt[kRange], c.cnt[kWindowReset], c.cnt[kAnimTrans], c.cnt[kMove],
               c.cnt[kMoverStop], c.cnt[kIdleAnim]);
  std::fprintf(stderr, "TM slots taken:");
  for (uint32_t s : kSlots) std::fprintf(stderr, " %x:%d", s, c.took[s / 8]);
  std::fprintf(stderr, "\n");
  return k.report();
}
