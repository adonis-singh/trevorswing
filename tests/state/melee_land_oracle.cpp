// Oracle test of the melee driver's CheckTransitions 0x1249e80 and HeroStateMeleeLand / HeroStateMeleeLandIdle's
// overrides (port/state/melee_land.cpp) on random drivers, processors, components and callee answers. The originals
// run from Spider-Man2.exe with the data constructors 0x124f5a0 / 0x124f830 / 0x12507a0 (and the JumpLand / Idle ones
// under them) and 0x1456b20 real; every other callee is a logging stub: the component lookups 0x29bd860 / 0x29bea20,
// the processor lookup 0x36743a0 with ClassInfo_IsA, the graph 0x28cc750 / 0x28cc700 / 0x28f3ac0 / 0x28ce990,
// 0x342a180, 0x28a8970, HeroButtonCache_Pressed, 0x10b85f0 / 0x10b8180 / 0x10b7f30, 0xfdd430, 0xfc8c30, 0xfbe2c0,
// HeroState_RequestTransition, 0x29bd7b0, 0x1580b10 / 0x1580b50, 0x2db0240, 0x1136cb0, 0x1138820, 0x11a0420,
// 0xfcabf0, 0x119fb80, 0xfc6630, 0xf271f0, 0xfc5da0, State_TimeInState, 0x1097d70 / 0x30bcfd0, the JumpLand /
// JumpLandIdle / Run / Idle bases and the TM, driver and mover virtuals. Compares results, call logs (with request
// data bytes) and the objects written.
// Needs the game files. Usage: state_melee_land_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_melee_land.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.1f, 0.5f, 1e30f, -1e30f, INFINITY, NAN, 1e-41f, 0.04f};
  return k[r.next() % 12];
}
float tval(Rng& r) { return r.chance(10) ? ext(r) : r.uni(-0.5f, 2.5f); }

enum Call : uint32_t {
  kComp = 1, kGraphTime, kF60, kActor, kPressed, kN178A, kN178B, kFlag8, kTm138, kTm148, kLockOn, kMove, kRequest,
  kWeb, kWebTime, kTimeScale, kGround, kWebRel, kVel, kStick, kStance, kVf27, kVf25, kVf26, kAnimTr, kN178C,
  kRate, kLockTick, kWindow, kBase, kLockSet, kEffects, kLockClear, kTime, kGoto, kGotoStance, kTag, kSetVar,
  kTmIdle, kIdleMode,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  bool hasImpact, f60, target, flag8, tm138, tm148, outByte, hasLock, hasMove, outro, reqOk, web, webPressed,
      pressed, ground, vf27, vf25, vf26, animTr, c178, window, hasButtons, landCheck, landIdle, hasGoto, tmIdle;
  float graphTime, webTime, stick, rate, lockF, timeInState[2];
  int timeCalls;
  uint8_t stance, gotoStance;
  uint32_t outroV, tag;
  int32_t idleMode;
  Vec3 vel;
  MeleeMove move;
  const void* tmVt[0x100] = {};
  const void* drvVt[0x40] = {};
  const void* procVt[0x20] = {};
  const void* moverVt[0x20] = {};
  alignas(16) uint8_t cache[0x340] = {}, tm[0x10] = {}, actor[0x90] = {}, impact[0x1180] = {}, graph[0xb0] = {},
                      mover[0x780] = {}, lockOn[0x10] = {}, moveObj[0xe0] = {}, move90[0x250] = {}, m248[0x10] = {},
                      m240[0x40] = {}, webObj[0x10] = {}, buttons[0x10] = {}, b178[0x10] = {}, c208[0x10] = {},
                      c1a8[0x10] = {}, gotoObj[0x10] = {}, entity[0x10] = {};
  alignas(16) MeleeDriver drv[2];
  alignas(16) MeleeProc proc[2];
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint64_t img() { return ts::Oracle::get().exe.base; }
uint8_t* drv1() { return reinterpret_cast<uint8_t*>(&c.drv[1]); }

// Request data with the bytes the constructors leave unwritten cleared.
void logData(int who, uint32_t cls, const uint8_t* d, size_t n) {
  std::vector<uint8_t> b(d, d + n);
  for (size_t i = 0x1d; i < 0x21 && i < n; i++) b[i] = 0;
  if (cls == kMeleeLandClass) {
    for (size_t i = 0x3b; i < 0x3f; i++) b[i] = 0;
    b[0x5b] = 0;
  } else if (cls == kMeleeOutroClass) {
    b[0x23] = 0;  // 0x12507a0 leaves +0x23 as it was
  } else if (cls == kMeleeLandIdleClass) {
    b[0x3e] = b[0x3f] = 0;
    b[0x52] = b[0x53] = 0;
    b[0x5d] = b[0x5e] = b[0x5f] = 0;
  }
  val(who, kRequest), val(who, cls), put_bytes(who, b.data(), b.size());
}

// ---- the original's callees
MSABI uint64_t s_compA(const uint8_t* p, const void* cls) {
  need(p == c.actor + 0x58);
  val(1, kComp), val(1, uint32_t(uint64_t(cls) - img()));
  return uint64_t(cls) - img() == 0xae905c0 && c.hasImpact ? uint64_t(c.impact) : 0;
}
MSABI uint64_t s_compB(const uint8_t* p, const void* cls) {
  need(p == c.actor + 0x80);
  val(1, kComp), val(1, uint32_t(uint64_t(cls) - img()));
  return uint64_t(cls) - img() == 0xae905c0 && c.hasImpact ? uint64_t(c.impact) : 0;
}
MSABI uint64_t s_proc(const void*, uint64_t) { return uint64_t(&c.proc[1]); }
MSABI uint64_t s_procCls(const void*) { return 0x1234; }
MSABI bool s_isA(const void*, const void*) { return true; }
MSABI float s_graphTime(const void* g, uint32_t a) { return need(g == c.graph && a == 0), val(1, kGraphTime), c.graphTime; }
MSABI bool s_f60(const void* a) { return need(a == c.actor), val(1, kF60), c.f60; }
MSABI uint64_t s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  return c.target ? uint64_t(c.entity) : 0;
}
MSABI bool s_pressed(const void* bc, uint32_t a, float w, uint64_t a4, uint8_t a5) {
  need((bc == c.buttons || !bc) && a == 0xd69724b0 && a4 == 0 && a5 == 0);
  val(1, kPressed), val(1, w);
  return c.pressed;
}
MSABI void s_n178A(const void* o) { need(o == c.b178), val(1, kN178A); }
MSABI void s_n178B(const void* o) { need(o == c.b178), val(1, kN178B); }
MSABI bool s_n178C(const void* o) { return need(o == c.b178), val(1, kN178C), c.c178; }
MSABI bool s_flag8(const void* e, uint32_t f) { return need(e == c.entity && f == 8), val(1, kFlag8), c.flag8; }
MSABI bool s_tm138(const void* tm, const void* e, uint8_t one, uint32_t f17c) {
  need(tm == c.tm && e == c.entity);
  val(1, kTm138), val(1, one), val(1, f17c);
  return c.tm138;
}
MSABI bool s_tm148(const void* tm, const void* e, const void* w, float t, uint8_t imp, uint8_t* out) {
  need(tm == c.tm && (e == c.entity || !e));
  val(1, kTm148), val(1, uint8_t(e != nullptr)), put_bytes(1, w, sizeof(TransitionWindow)), val(1, t), val(1, imp);
  *out = c.outByte;
  return c.tm148;
}
MSABI uint64_t s_lockOn(const void* o) { return need(o == c.c208), val(1, kLockOn), c.hasLock ? uint64_t(c.lockOn) : 0; }
MSABI uint64_t s_move(const uint32_t* h) {
  val(1, kMove), val(1, *h);
  return c.hasMove ? uint64_t(c.moveObj) : 0;
}
MSABI bool s_request(const void*, const void* cls, const uint8_t* data) {
  const uint32_t k = uint32_t(uint64_t(cls) - img());
  logData(1, k, data, k == kMeleeOutroClass ? 0x28 : 0x60);
  return c.reqOk;
}
MSABI uint64_t s_web(const uint32_t* h) {
  val(1, kWeb), val(1, *h);
  return c.web ? uint64_t(c.webObj) : 0;
}
MSABI float s_webTime(const void* w) { return need(w == c.webObj), val(1, kWebTime), c.webTime; }
MSABI void s_webRel(const void* w) { need(w == c.webObj), val(1, kWebRel); }
MSABI void s_timeScale(const void* sys, uint32_t kind, uint64_t a3) {
  need(uint64_t(sys) == img() + 0x9f97420);
  val(1, kTimeScale), val(1, kind), val(1, a3);
}
MSABI bool s_ground(const void* tm, uint8_t type, uint32_t flags, uint64_t dir, uint64_t data, float w) {
  need(tm == c.tm);
  val(1, kGround), val(1, type), val(1, flags), val(1, dir), val(1, data), val(1, w);
  return c.reqOk;
}
MSABI Vec3* s_vel(const void* m, Vec3* out, uint8_t a) {
  need(m == c.mover && a == 1);
  val(1, kVel);
  *out = c.vel;
  return out;
}
MSABI float s_stick(const void* tm) { return need(tm == c.tm), val(1, kStick), c.stick; }
MSABI uint8_t s_stance(const void* tm) { return need(tm == c.tm), val(1, kStance), c.stance; }
MSABI bool s_vf27(const void* d, uint32_t mask) { return val(1, kVf27), val(1, mask), c.vf27; }
MSABI bool s_vf25(const void*) { return val(1, kVf25), c.vf25; }
MSABI bool s_vf26(const void*) { return val(1, kVf26), c.vf26; }
MSABI bool s_animTr(const void*, const void* w, uint32_t mask, uint64_t q) {
  need(q == 0);
  val(1, kAnimTr), put_bytes(1, w, sizeof(TransitionWindow)), val(1, mask);
  return c.animTr;
}
MSABI float s_rate(const void* g, uint32_t a) { return need(g == c.graph && a == 0), val(1, kRate), c.rate; }
MSABI void s_lockTick(const void* o, const void* w, uint8_t one) {
  need(o == c.c208);
  val(1, kLockTick), put_bytes(1, w, sizeof(TransitionWindow)), val(1, one);
}
MSABI bool s_window(const void*, const void* w, uint32_t mask, uint64_t q) {
  need(q == 0);
  val(1, kWindow), put_bytes(1, w, sizeof(TransitionWindow)), val(1, mask);
  return c.window;
}

// ---- the port's env for 0x1249e80
struct CheckPort final : MeleeCheckEnv {
  bool Impact(MeleeImpact* out) override {
    val(0, kComp), val(0, 0xae905c0u);
    if (!c.hasImpact) return false;
    std::memcpy(&out->f1164, c.impact + 0x1164, 4);
    std::memcpy(&out->f1150, c.impact + 0x1150, 4);
    std::memcpy(&out->f1078, c.impact + 0x1078, 4);
    std::memcpy(&out->f1178, c.impact + 0x1178, 4);
    return true;
  }
  float GraphTime() override { return val(0, kGraphTime), c.graphTime; }
  bool GraphA0() override { return c.graph[0xa0] & 1; }
  bool GraphA8() override { return c.graph[0xa8] & 1; }
  bool ActorF60() override { return val(0, kF60), c.f60; }
  bool Target() override { return val(0, kActor), val(0, c.drv[0].target), c.target; }
  float MoverF6dc() override {
    float v;
    std::memcpy(&v, c.mover + 0x6dc, 4);
    return v;
  }
  bool JumpPressed(float w) override { return val(0, kPressed), val(0, w), c.pressed; }
  void Notify178A() override { val(0, kN178A); }
  void Notify178B() override { val(0, kN178B); }
  bool TargetFlag8() override { return val(0, kFlag8), c.flag8; }
  bool Tm138(uint32_t f17c) override { return val(0, kTm138), val(0, uint8_t(1)), val(0, f17c), c.tm138; }
  bool Tm148(const TransitionWindow& w, float t, bool imp, uint8_t* out) override {
    val(0, kTm148), val(0, uint8_t(c.target)), put_bytes(0, &w, sizeof w), val(0, t), val(0, uint8_t(imp));
    *out = c.outByte;
    return c.tm148;
  }
  const float* LockOn() override {
    val(0, kLockOn);
    return c.hasLock ? &c.lockF : nullptr;
  }
  bool Move() override { return val(0, kMove), val(0, c.drv[0].move), c.hasMove; }
  bool MoveOutro(uint32_t* v) override {
    if (!c.outro) return false;
    *v = c.outroV;
    return true;
  }
  bool RequestOutro(const MeleeOutroData& d) override {
    logData(0, kMeleeOutroClass, reinterpret_cast<const uint8_t*>(&d), sizeof d);
    return c.reqOk;
  }
  bool Web() override { return val(0, kWeb), val(0, c.drv[0].web), c.web; }
  bool HasButtons() override { return c.hasButtons; }
  float WebTime() override { return val(0, kWebTime), c.webTime; }
  void TimeScaleClear() override {
    val(0, kTimeScale), val(0, 0x15u), val(0, uint64_t(0));
    val(0, kTimeScale), val(0, 0u), val(0, uint64_t(0));
  }
  bool GroundJump() override {
    val(0, kGround), val(0, uint8_t(0)), val(0, 0x4005u), val(0, uint64_t(0)), val(0, uint64_t(0));
    val(0, FloatFromBits(0x3e4ccccd));
    return c.reqOk;
  }
  void WebRelease() override { val(0, kWebRel); }
  Vec3 MoverVelocity() override { return val(0, kVel), c.vel; }
  float StickMag() override { return val(0, kStick), c.stick; }
  uint8_t TmStance() override { return val(0, kStance), c.stance; }
  bool RequestLand(const MeleeLandData& d) override {
    logData(0, kMeleeLandClass, reinterpret_cast<const uint8_t*>(&d), sizeof d);
    return c.reqOk;
  }
  bool RequestLandIdle(const MeleeLandIdleData& d) override {
    logData(0, kMeleeLandIdleClass, reinterpret_cast<const uint8_t*>(&d), sizeof d);
    return c.reqOk;
  }
  bool Vf27(uint32_t mask) override { return val(0, kVf27), val(0, mask), c.vf27; }
  bool Vf25() override { return val(0, kVf25), c.vf25; }
  bool Vf26() override { return val(0, kVf26), c.vf26; }
  bool AnimTransition(const TransitionWindow& w, uint32_t mask) override {
    val(0, kAnimTr), put_bytes(0, &w, sizeof w), val(0, mask);
    return c.animTr;
  }
  bool Notify178C() override { return val(0, kN178C), c.c178; }
  float GraphRate() override { return val(0, kRate), c.rate; }
  void LockOnTick(const TransitionWindow& w) override { val(0, kLockTick), put_bytes(0, &w, sizeof w), val(0, uint8_t(1)); }
  bool Window(const TransitionWindow& w, uint32_t mask) override {
    val(0, kWindow), put_bytes(0, &w, sizeof w), val(0, mask);
    return c.window;
  }
};

// ---- MeleeLand / MeleeLandIdle: the bases and their callees.
alignas(16) uint8_t g_land[2][0x3c8], g_idleP[2][0x198], g_idleD[2][0x1e8];

MSABI void s_base(void* self, const uint8_t* data) {
  val(1, kBase);
  if (data) val(1, data[0]);
  (void)self;
}
MSABI void s_base0(void*) { val(1, kBase); }
MSABI bool s_baseB(void*) { return val(1, kBase), c.landCheck; }
MSABI bool s_base52(void*, uint8_t a, uint32_t anim) { return val(1, kBase), val(1, a), val(1, anim), c.landIdle; }
MSABI void s_lockSet(const void* o, uint8_t one, uint32_t target, const float* q) {
  need(o == c.c208 || !o);
  val(1, kLockSet), val(1, one), val(1, target), put_bytes(1, q, 16);
}
MSABI uint64_t s_targetActor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  return c.target ? uint64_t(c.entity) : 0;
}
MSABI void s_effects(const void* o, float t) { need(o == c.c1a8), val(1, kEffects), val(1, t); }
MSABI void s_lockClear(const void* o) { need(o == c.c208), val(1, kLockClear); }
MSABI float s_time(const void*) { return val(1, kTime), c.timeInState[c.timeCalls++ & 1]; }
MSABI uint32_t s_goto(const void* g) { return need(g == c.gotoObj), val(1, kGoto), 0x55u; }
MSABI uint8_t s_gotoStance(const void*, uint32_t a) { return need(a == 0x55), val(1, kGotoStance), c.gotoStance; }
MSABI uint32_t s_tag(const void* g, uint32_t h) { return need(g == c.graph + 0x158), val(1, kTag), val(1, h), c.tag; }
MSABI void s_setVar(const void* g, uint32_t h, uint32_t v) { need(g == c.graph), val(1, kSetVar), val(1, h), val(1, v); }
MSABI uint32_t s_anim(const void*, int32_t mode) { return val(1, kBase), val(1, mode), 0x1000u + uint32_t(mode); }
MSABI uint32_t s_anim2(const void*, int32_t mode) { return val(1, kBase + 100), val(1, mode), 0x2000u + uint32_t(mode); }
MSABI bool s_tmIdle(const void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim,
                    const void* dir, float speed, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease,
                    uint8_t a14) {
  need(tm == c.tm);
  val(1, kTmIdle), val(1, force), val(1, a3), val(1, a4), val(1, animFlag), val(1, anim), val(1, uint8_t(dir != nullptr));
  val(1, speed), val(1, a9), val(1, a10), val(1, a11), val(1, a12), val(1, ease), val(1, a14);
  return c.tmIdle;
}

struct LandPort final : MeleeLandEnv, MeleeLandIdleEnv, MeleeLandIdleProcEnv {
  void LandReset() override { val(0, kBase); }
  void LandOnEnter(const MeleeLandData& d) override { val(0, kBase), val(0, reinterpret_cast<const uint8_t*>(&d)[0]); }
  bool LandCheck() override { return val(0, kBase), c.landCheck; }
  void RunOnExit() override { val(0, kBase); }
  bool LandIdle(bool a, uint32_t anim) override { return val(0, kBase), val(0, uint8_t(a)), val(0, anim), c.landIdle; }
  const MeleeMove* Move(uint32_t m) override {
    val(0, kMove), val(0, m);
    return c.hasMove ? &c.move : nullptr;
  }
  void LockOnSet(uint32_t target, float time) override {
    const float q[4] = {0.0f, 0.0f, time, 0.0f};
    val(0, kLockSet), val(0, uint8_t(1)), val(0, target), put_bytes(0, q, 16);
  }
  bool TargetActor(uint32_t t) override { return val(0, kActor), val(0, t), c.target; }
  void EffectsTime(float t) override { val(0, kEffects), val(0, t); }
  bool HasLockOn() override { return c.hasLock; }
  void LockOnClear() override { val(0, kLockClear); }
  float GraphTime() override { return val(0, kGraphTime), c.graphTime; }
  bool JumpPressed() override { return val(0, kPressed), val(0, FloatFromBits(0x3e4ccccd)), c.pressed; }
  bool Tm148(const TransitionWindow& w) override {
    val(0, kTm148), val(0, uint8_t(1)), put_bytes(0, &w, sizeof w), val(0, 0.0f), val(0, uint8_t(1));
    return c.tm148;
  }
  float TimeInState() override { return val(0, kTime), c.timeInState[c.timeCalls++ & 1]; }
  float StickMag() override { return val(0, kStick), c.stick; }
  bool HasGoto() override { return c.hasGoto; }
  uint8_t GotoStance() override { return val(0, kGoto), val(0, kGotoStance), c.gotoStance; }
  bool RequestLandIdle(const MeleeLandIdleData& d) override {
    logData(0, kMeleeLandIdleClass, reinterpret_cast<const uint8_t*>(&d), sizeof d);
    return c.reqOk;
  }
  // MeleeLandIdleEnv
  void LandOnEnter(const MeleeLandIdleData& d) override { val(0, kBase), val(0, reinterpret_cast<const uint8_t*>(&d)[0]); }
  void LandOnExit() override { val(0, kBase); }
  int32_t IdleMode() override { return c.idleMode; }
  bool TmIdle() override {
    val(0, kTmIdle), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, 0xffffffffu);
    val(0, uint8_t(0)), val(0, 1.0f), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return c.tmIdle;
  }
  // MeleeLandIdleProcEnv
  uint32_t GraphTag(uint32_t h) override { return val(0, kTag), val(0, h), c.tag; }
  uint32_t IdleAnim(int32_t mode) override { return val(0, kBase), val(0, mode), 0x1000u + uint32_t(mode); }
  uint32_t LandAnim(int32_t mode) override { return val(0, kBase + 100), val(0, mode), 0x2000u + uint32_t(mode); }
  void SetGraphVar(uint32_t h, uint32_t v) override { val(0, kSetVar), val(0, h), val(0, v); }
};

void fill(Rng& r, void* p, size_t n) {
  auto* b = static_cast<uint8_t*>(p);
  for (size_t i = 0; i < n; i++) b[i] = uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_melee_land_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bea20, (const void*)&s_compA},   {0x29bd860, (const void*)&s_compB},  {0x36743a0, (const void*)&s_proc},
      {0x29ba530, (const void*)&s_isA},     {0x28cc750, (const void*)&s_graphTime}, {0x342a180, (const void*)&s_f60},
      {0x28a8970, (const void*)&s_actor},   {0x1056720, (const void*)&s_pressed}, {0x10b85f0, (const void*)&s_n178A},
      {0x10b8180, (const void*)&s_n178B},   {0x10b7f30, (const void*)&s_n178C},  {0xfdd430, (const void*)&s_flag8},
      {0xfc8c30, (const void*)&s_lockOn},   {0xfbe2c0, (const void*)&s_move},    {0x119fac0, (const void*)&s_request},
      {0x29bd7b0, (const void*)&s_web},     {0x1580b10, (const void*)&s_webTime}, {0x1580b50, (const void*)&s_webRel},
      {0x2db0240, (const void*)&s_timeScale}, {0x1136cb0, (const void*)&s_stick}, {0x1138820, (const void*)&s_stance},
      {0x11a0420, (const void*)&s_animTr}, {0x28cc700, (const void*)&s_rate},    {0xfcabf0, (const void*)&s_lockTick},
      {0x119fb80, (const void*)&s_window},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tmVt[0x138 / 8] = (const void*)&s_tm138;
  c.tmVt[0x148 / 8] = (const void*)&s_tm148;
  c.tmVt[0x2a8 / 8] = (const void*)&s_ground;
  c.tmVt[0x68 / 8] = (const void*)&s_tmIdle;
  c.drvVt[0xd8 / 8] = (const void*)&s_vf27;
  c.drvVt[0xc8 / 8] = (const void*)&s_vf25;
  c.drvVt[0xd0 / 8] = (const void*)&s_vf26;
  c.procVt[0x48 / 8] = (const void*)&s_procCls;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
  put64(c.tm, c.tmVt);
  put64(c.mover, c.moverVt);
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x178, c.b178);
  put64(c.cache + 0x208, c.c208);
  put64(c.cache + 0x1a8, c.c1a8);
  put64(c.move90 + 0x248, c.m248);
  put64(c.move90 + 0x240, c.m240);
  put64(c.moveObj + 0x90, c.move90);
  using CheckFn = MSABI bool (*)(void*);
  auto check = o.fn<CheckFn>(0x1249e80);
  CheckPort cp;
  const MeleeCheckGlobals g{o.exe.ref<float>(0x99c181c), 0x11111111, 0x22222222, 0x33333333};
  o.exe.ref<uint32_t>(0xb23b73c) = g.landTypeId;
  o.exe.ref<uint32_t>(0xb23b83c) = g.landIdleTypeId;
  o.exe.ref<uint32_t>(0xb23bb3c) = g.outroTypeId;
  int results[2] = {}, requests = 0;

  for (int i = 0; i < n; ++i) {
    fill(r, &c.drv[1], sizeof c.drv[1]);
    fill(r, &c.proc[1], sizeof c.proc[1]);
    put64(drv1(), c.drvVt);
    put64(drv1() + 0x10, c.actor);
    put64(drv1() + 0x48, nullptr);
    put64(drv1() + 0x110, c.tm);
    put64(drv1() + 0x128, c.cache);
    put64(reinterpret_cast<uint8_t*>(&c.proc[1]), c.procVt);
    c.drv[1].count = r.chance(60) ? 1 : int32_t(r.next() % 3);
    c.drv[1].flags = uint8_t(r.next());
    c.drv[1].f198 = uint8_t(r.next());
    c.proc[1].f456 = uint8_t(r.next());
    c.proc[1].f42c = uint8_t(r.chance(50) ? 0 : 1);
    c.proc[1].f424 = tval(r);
    c.proc[1].landFrom = r.chance(20) ? ext(r) : r.uni(-0.5f, 2.0f);
    for (auto& s : c.proc[1].window.start) s = tval(r);
    c.proc[1].window.end = tval(r);
    std::memcpy(&c.drv[0], &c.drv[1], sizeof c.drv[0]);
    std::memcpy(&c.proc[0], &c.proc[1], sizeof c.proc[0]);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 2);
    c.hasImpact = r.chance(50);
    put<int32_t>(c.impact + 0x1164, int32_t(r.next() % 3) - 1);
    put<uint32_t>(c.impact + 0x1150, r.chance(50) ? 0 : uint32_t(r.next()));
    put<float>(c.impact + 0x1078, tval(r));
    put<float>(c.impact + 0x1178, tval(r));
    c.graph[0xa0] = uint8_t(r.next()), c.graph[0xa8] = uint8_t(r.next());
    put<float>(c.mover + 0x6dc, r.chance(10) ? ext(r) : r.uni(-1.0f, 1.0f));
    c.graphTime = tval(r), c.webTime = tval(r), c.stick = r.chance(10) ? ext(r) : r.uni(0.0f, 0.1f);
    c.rate = r.chance(20) ? ext(r) : r.uni(-0.5f, 2.0f), c.lockF = tval(r);
    put<float>(c.lockOn + 0xc, c.lockF);
    c.f60 = r.chance(40), c.target = r.chance(60), c.flag8 = r.chance(50), c.tm138 = r.chance(30);
    c.tm148 = r.chance(30), c.outByte = uint8_t(r.chance(50)), c.hasLock = r.chance(50), c.hasMove = r.chance(70);
    c.outro = r.chance(20), c.reqOk = r.chance(60), c.web = r.chance(40), c.pressed = r.chance(50);
    c.vf27 = r.chance(20), c.vf25 = r.chance(60), c.vf26 = r.chance(60), c.animTr = r.chance(40), c.c178 = r.chance(50);
    c.window = r.chance(50), c.hasButtons = r.chance(80);
    c.stance = uint8_t(r.next() % 3), c.outroV = uint32_t(r.next());
    c.vel = {r.chance(10) ? ext(r) : r.uni(-3, 3), r.uni(-10, 2), r.chance(10) ? ext(r) : r.uni(-3, 3)};
    put<uint32_t>(c.m248 + 8, c.outro ? 0xfc4681f2 : 0x1234);
    put<uint32_t>(c.m240 + 0x34, c.outroV);
    put64(c.move90 + 0x248, r.chance(10) ? nullptr : c.m248);
    if (!*reinterpret_cast<const uint64_t*>(c.move90 + 0x248)) c.outro = false;
    put64(c.cache + 0x68, c.hasButtons ? c.buttons : nullptr);

    for (auto& l : c.log) l.clear();
    const bool want = check(drv1());
    const bool got = MeleeCheckTransitions(c.drv[0], c.proc[0], g, cp);
    k.eq_u32(got, want, "0x1249e80 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1249e80 calls", i);
    if (getenv("DBG") && c.log[0] != c.log[1]) {
      std::fprintf(stderr, "t %a w0 %a w1 %a end %a\n", c.graphTime, c.proc[0].window.start[0], c.proc[0].window.start[1], c.proc[0].window.end);
      for (int w = 0; w < 2; w++) {
        for (size_t b = 0; b < c.log[w].size(); b++) std::fprintf(stderr, "%02x", c.log[w][b]);
        std::fprintf(stderr, "\n");
      }
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&c.drv[0]) + 0x140, 0x60},
               {reinterpret_cast<const uint8_t*>(&c.drv[1]) + 0x140, 0x60}, "0x1249e80 driver", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&c.proc[0]) + 0x100, 0x30},
               {reinterpret_cast<const uint8_t*>(&c.proc[1]) + 0x100, 0x30}, "0x1249e80 window", i);
    results[want]++;
  }
  std::fprintf(stderr, "0x1249e80: %d cases, %d true\n", n, results[1]);

  // ---- MeleeLand / MeleeLandIdle
  const std::pair<uint32_t, const void*> landPatches[] = {
      {0x12e6010, (const void*)&s_base0}, {0x12e6080, (const void*)&s_base}, {0x12e61d0, (const void*)&s_baseB},
      {0x1302bf0, (const void*)&s_base0}, {0x12e69f0, (const void*)&s_base52}, {0xfc6630, (const void*)&s_lockSet},
      {0x28a8970, (const void*)&s_targetActor}, {0xf271f0, (const void*)&s_effects}, {0xfc5da0, (const void*)&s_lockClear},
      {0x3673d70, (const void*)&s_time}, {0x1097d70, (const void*)&s_goto}, {0x30bcfd0, (const void*)&s_gotoStance},
      {0x1365b20, (const void*)&s_base0}, {0x1365b40, (const void*)&s_base}, {0x28f3ac0, (const void*)&s_tag},
      {0x1360fb0, (const void*)&s_anim}, {0x1365d10, (const void*)&s_anim2}, {0x28ce990, (const void*)&s_setVar},
      {0x1366250, (const void*)&s_base}, {0x1366330, (const void*)&s_baseB}, {0x13667d0, (const void*)&s_base0},
  };
  for (auto [rva, fn] : landPatches) o.exe.patch_jump(rva, fn);
  const MeleeLandGlobals lg{o.exe.ref<float>(0x99e8018), o.exe.ref<float>(0x99c1820), g.landIdleTypeId};
  const MeleeLandIdleGlobals ig{o.exe.ref<float>(0x99e8018), o.exe.ref<uint8_t>(0x99e8014)};
  using VoidFn = MSABI void (*)(void*);
  using DataFn = MSABI void (*)(void*, const void*);
  using BoolFn = MSABI bool (*)(void*);
  using V52Fn = MSABI bool (*)(void*, uint8_t, uint32_t);
  using AnimFn = MSABI uint32_t (*)(void*, int32_t);
  auto lReset = o.fn<VoidFn>(0x124fe90);
  auto lEnter = o.fn<DataFn>(0x124fed0);
  auto lCheck = o.fn<BoolFn>(0x1250000);
  auto lExit = o.fn<VoidFn>(0x12500e0);
  auto l52 = o.fn<V52Fn>(0x1250120);
  auto pEnter = o.fn<DataFn>(0x124f500);
  auto ipReset = o.fn<VoidFn>(0x124f690);
  auto ipEnter = o.fn<DataFn>(0x124f6c0);
  auto ipAnim = o.fn<AnimFn>(0x124f760);
  auto ip32 = o.fn<VoidFn>(0x124f730);
  auto idEnter = o.fn<DataFn>(0x124f930);
  auto idCheck = o.fn<BoolFn>(0x124fa90);
  auto idExit = o.fn<VoidFn>(0x124fc40);
  LandPort lp;
  // MeleeLand processor vf11's base (JumpLand vf11) runs in a separate check: here it is stubbed too.
  o.exe.patch_jump(0x12e5cf0, (const void*)&s_base);
  struct JlProcPort final : JumpLandProcEnv {
    void RunOnEnter(const JumpLandData&) override {}
    void RunReset() override {}
    void RunOnExit() override {}
    uint32_t RunAnim() override { return 0; }
    bool RunVf25(float*) override { return false; }
    int32_t Mode2a8() override { return 0; }
    bool Flag(uint32_t) override { return false; }
    void SetFlag(uint32_t) override {}
    void ClearFlag(uint32_t) override {}
    bool Combat() override { return false; }
    void RunLandLimits(float*, float*) override {}
    void SetGraphVar(uint32_t, uint32_t) override {}
    bool GraphHas(uint32_t) override { return false; }
    void Clear2d8() override {}
  };
  for (int i = 0; i < n; ++i) {
    uint8_t* L = g_land[1];
    fill(r, L, sizeof g_land[1]);
    put64(L, c.drvVt);
    put64(L + 0x110, c.tm);
    put64(L + 0x128, c.cache);
    put64(L + 0x10, c.actor);
    put64(c.cache + 0x68, c.buttons);
    put64(c.cache + 0x2c8, r.chance(30) ? c.gotoObj : nullptr);
    c.hasGoto = *reinterpret_cast<const uint64_t*>(c.cache + 0x2c8) != 0;
    put64(c.cache + 0x208, r.chance(80) ? c.c208 : nullptr);
    c.hasLock = *reinterpret_cast<const uint64_t*>(c.cache + 0x208) != 0;
    auto* Ld = reinterpret_cast<MeleeLandDriver*>(L);
    Ld->count = r.chance(60) ? 1 : int32_t(r.next() % 3);
    for (auto& s : Ld->window.start) s = tval(r);
    c.hasMove = r.chance(70);
    c.move.count = int32_t(r.next() % 4) - 1;
    c.move.targets[0] = uint32_t(r.next()), c.move.targets[1] = uint32_t(r.next());
    std::memcpy(c.moveObj + 0x60, c.move.targets, 8);
    put<int32_t>(c.moveObj + 0x68, c.move.count);
    c.graphTime = tval(r), c.pressed = r.chance(50), c.target = r.chance(60), c.tm148 = r.chance(40);
    c.landCheck = r.chance(50), c.landIdle = r.chance(50), c.reqOk = r.chance(60), c.gotoStance = uint8_t(r.next());
    c.stick = r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f);
    c.timeInState[0] = tval(r), c.timeInState[1] = tval(r);
    std::memcpy(g_land[0], g_land[1], sizeof g_land[0]);
    auto& Lp = *reinterpret_cast<MeleeLandDriver*>(g_land[0]);
    MeleeLandData data{};
    fill(r, &data, sizeof data);

    for (auto& l : c.log) l.clear();
    lReset(L);
    MeleeLandDriverReset(Lp, lg, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124fe90 calls", i);
    k.eq_bytes({g_land[0] + 0x378, 0x50}, {g_land[1] + 0x378, 0x50}, "0x124fe90 driver", i);
    std::memcpy(g_land[0] + 0x378, g_land[1] + 0x378, 0x50);
    for (auto& l : c.log) l.clear();
    lEnter(L, &data);
    MeleeLandDriverOnEnter(Lp, data, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124fed0 calls", i);
    k.eq_bytes({g_land[0] + 0x378, 0x50}, {g_land[1] + 0x378, 0x50}, "0x124fed0 driver", i);
    std::memcpy(g_land[0] + 0x378, g_land[1] + 0x378, 0x50);
    for (auto& l : c.log) l.clear();
    k.eq_u32(MeleeLandCheckTransitions(Lp, lp), lCheck(L), "0x1250000 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1250000 calls", i);
    k.eq_bytes({g_land[0] + 0x378, 0x50}, {g_land[1] + 0x378, 0x50}, "0x1250000 driver", i);
    for (auto& l : c.log) l.clear();
    lExit(L);
    MeleeLandDriverOnExit(Lp, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x12500e0 calls", i);
    const bool a = r.chance(50);
    const uint32_t anim = uint32_t(r.next());
    for (auto& l : c.log) l.clear();
    c.timeCalls = 0;
    const bool w52 = l52(L, a, anim);
    c.timeCalls = 0;
    k.eq_u32(MeleeLandIdleRequest(Lp, a, anim, lg, lp), w52, "0x1250120 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1250120 calls", i);
    requests += w52;

    // processor vf11 0x124f500
    alignas(16) uint8_t pp[2][0x1b0];
    fill(r, pp[1], sizeof pp[1]);
    std::memcpy(pp[0], pp[1], sizeof pp[0]);
    for (auto& l : c.log) l.clear();
    pEnter(pp[1], &data);
    // The port's processor vf11 runs JumpLand's port, which the stub stands for here: +0x1ac only.
    JlProcPort jp;
    MeleeLandProcOnEnter(*reinterpret_cast<MeleeLandProc*>(pp[0]), data, jp);
    k.eq_bytes({pp[0] + 0x1ac, 4}, {pp[1] + 0x1ac, 4}, "0x124f500 +0x1ac", i);

    // MeleeLandIdle processor
    uint8_t* P = g_idleP[1];
    fill(r, P, sizeof g_idleP[1]);
    put64(P + 0xf0, c.cache);
    std::memcpy(g_idleP[0], g_idleP[1], sizeof g_idleP[0]);
    auto& Pp = *reinterpret_cast<MeleeLandIdleProc*>(g_idleP[0]);
    MeleeLandIdleData idata{};
    fill(r, &idata, sizeof idata);
    c.tag = uint32_t(r.next());
    for (auto& l : c.log) l.clear();
    ipReset(P);
    MeleeLandIdleProcReset(Pp, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124f690 calls", i);
    k.eq_bytes({g_idleP[0], 0x198}, {g_idleP[1], 0x198}, "0x124f690 processor", i);
    for (auto& l : c.log) l.clear();
    ipEnter(P, &idata);
    MeleeLandIdleProcOnEnter(Pp, idata, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124f6c0 calls", i);
    k.eq_bytes({g_idleP[0], 0x198}, {g_idleP[1], 0x198}, "0x124f6c0 processor", i);
    const int32_t mode = int32_t(r.next() % 5);
    for (auto& l : c.log) l.clear();
    k.eq_u32(MeleeLandIdleProcAnim(Pp, mode, lp), ipAnim(P, mode), "0x124f760 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x124f760 calls", i);
    for (auto& l : c.log) l.clear();
    ip32(P);
    MeleeLandIdleProcVf32(Pp, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124f730 calls", i);

    // MeleeLandIdle driver
    uint8_t* D = g_idleD[1];
    fill(r, D, sizeof g_idleD[1]);
    put64(D, c.drvVt);
    put64(D + 0x110, c.tm);
    put64(D + 0x128, c.cache);
    put64(D + 0x10, c.actor);
    auto* Dd = reinterpret_cast<MeleeLandIdleDriver*>(D);
    Dd->count = r.chance(60) ? 1 : int32_t(r.next() % 3);
    for (auto& s : Dd->land.window.start) s = tval(r);
    idata.time = r.chance(30) ? ext(r) : r.uni(-0.5f, 1.0f);
    c.idleMode = r.chance(30) ? 3 : int32_t(r.next() % 3);
    c.tmIdle = r.chance(50);
    std::memcpy(g_idleD[0], g_idleD[1], sizeof g_idleD[0]);
    auto& Dp = *reinterpret_cast<MeleeLandIdleDriver*>(g_idleD[0]);
    // 0x124fa90 reads the actor's HeroStateIdle component +0x110: the lookup answers this processor image.
    static uint8_t idleComp[0x120];
    put<int32_t>(idleComp + 0x110, c.idleMode);
    struct IdleLookup {
      static MSABI uint64_t a(const uint8_t*, const void*) { return uint64_t(idleComp); }
      static MSABI uint64_t b(const uint8_t*, const void*) { return uint64_t(idleComp); }
    };
    o.exe.patch_jump(0x29bea20, (const void*)&IdleLookup::a);
    o.exe.patch_jump(0x29bd860, (const void*)&IdleLookup::b);
    for (auto& l : c.log) l.clear();
    idEnter(D, &idata);
    MeleeLandIdleDriverOnEnter(Dp, idata, ig, lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124f930 calls", i);
    k.eq_bytes({g_idleD[0] + 0x1c8, 0x20}, {g_idleD[1] + 0x1c8, 0x20}, "0x124f930 driver", i);
    std::memcpy(g_idleD[0] + 0x1c8, g_idleD[1] + 0x1c8, 0x20);
    for (auto& l : c.log) l.clear();
    c.timeCalls = 0;
    const bool wi = idCheck(D);
    c.timeCalls = 0;
    k.eq_u32(MeleeLandIdleCheckTransitions(Dp, ig, lp), wi, "0x124fa90 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x124fa90 calls", i);
    k.eq_bytes({g_idleD[0] + 0x1c8, 0x20}, {g_idleD[1] + 0x1c8, 0x20}, "0x124fa90 driver", i);
    for (auto& l : c.log) l.clear();
    idExit(D);
    MeleeLandIdleDriverOnExit(lp);
    k.eq_bytes(c.log[0], c.log[1], "0x124fc40 calls", i);
    o.exe.patch_jump(0x29bea20, (const void*)&s_compA);
    o.exe.patch_jump(0x29bd860, (const void*)&s_compB);
  }
  std::fprintf(stderr, "landings: %d cases, %d MeleeLandIdle requests from vf52\n", n, requests);

  // ---- HeroStateMeleeTweakSyncLocal vf27 0x125c110
  static uint8_t tsProc[0x5c8];
  static bool rootOk, synced, d0, g668, moveOk;
  static uint32_t moveFlags;
  struct Vf27Stubs {
    static MSABI uint64_t comp(const uint8_t*, const void* cls) {
      need(uint64_t(cls) == ts::Oracle::get().exe.base + 0xb23c3e0);
      return uint64_t(tsProc);
    }
    static MSABI uint64_t move(const uint32_t*) {
      val(1, kMove);
      return moveOk ? uint64_t(c.moveObj) : 0;
    }
    static MSABI uint64_t root(const uint8_t* h) {
      need(h == tsProc + 0x458);
      val(1, kWeb);
      return rootOk ? uint64_t(c.webObj) : 0;
    }
    static MSABI uint32_t* handle(const void*, uint32_t* out) {
      *out = 0x77;
      return out;
    }
    static MSABI bool synced_(const void* r, uint32_t h) {
      need(r == c.webObj && h == 0x77);
      val(1, kWebTime);
      return synced;
    }
    static MSABI bool tmD0(const void* tm) { return need(tm == c.tm), val(1, kTm138), d0; }
    static MSABI bool tm668(const void* tm, float a, uint8_t p3, float p4, uint8_t p5) {
      need(tm == c.tm);
      val(1, kTmIdle), val(1, a), val(1, p3), val(1, p4), val(1, p5);
      return g668;
    }
  };
  struct Vf27Port final : TweakSyncVf27Env {
    bool Move() override { return val(0, kMove), moveOk; }
    uint32_t MoveFlags() override { return moveFlags; }
    bool RootResolve() override { return val(0, kWeb), rootOk; }
    bool RootSynced() override { return val(0, kWebTime), synced; }
    bool TmD0() override { return val(0, kTm138), d0; }
    bool Tm668(float a, uint8_t p3, float p4, uint8_t p5) override {
      val(0, kTmIdle), val(0, a), val(0, p3), val(0, p4), val(0, p5);
      return g668;
    }
  } vp;
  o.exe.patch_jump(0x29bea20, (const void*)&Vf27Stubs::comp);
  o.exe.patch_jump(0x29bd860, (const void*)&Vf27Stubs::comp);
  o.exe.patch_jump(0xfbe2c0, (const void*)&Vf27Stubs::move);
  o.exe.patch_jump(0x29bd7b0, (const void*)&Vf27Stubs::root);
  o.exe.patch_jump(0x29ba730, (const void*)&Vf27Stubs::handle);
  o.exe.patch_jump(0x36a1040, (const void*)&Vf27Stubs::synced_);
  c.tmVt[0xd0 / 8] = (const void*)&Vf27Stubs::tmD0;
  c.tmVt[0x668 / 8] = (const void*)&Vf27Stubs::tm668;
  const TweakSyncVf27Globals vg{o.exe.ref<float>(0x99e8048), o.exe.ref<float>(0x99e804c), o.exe.ref<uint8_t>(0x99e8050)};
  auto vf27 = o.fn<BoolFn>(0x125c110);
  int took = 0;
  for (int i = 0; i < n; ++i) {
    fill(r, &c.drv[1], sizeof c.drv[1]);
    put64(drv1(), c.drvVt);
    put64(drv1() + 0x10, c.actor);
    put64(drv1() + 0x110, c.tm);
    put64(drv1() + 0x128, c.cache);
    c.drv[1].target = r.chance(50) ? 0 : uint32_t(r.next());
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 2);
    tsProc[0x560] = uint8_t(int8_t(r.next() % 5) - 1);
    moveOk = r.chance(80), rootOk = r.chance(60), synced = r.chance(50), d0 = r.chance(40), g668 = r.chance(50);
    moveFlags = uint32_t(r.next());
    put<uint32_t>(c.moveObj + 0xd0, moveFlags);
    for (auto& l : c.log) l.clear();
    const bool want = vf27(drv1());
    const bool got = TweakSyncVf27(c.drv[1], int8_t(tsProc[0x560]), vg, vp);
    k.eq_u32(got, want, "0x125c110 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x125c110 calls", i);
    took += want;
  }
  std::fprintf(stderr, "0x125c110: %d cases, %d true\n", n, took);
  return k.report();
}
