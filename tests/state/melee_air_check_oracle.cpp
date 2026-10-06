// Oracle test of HeroStateMeleeAirLocal's transitions (port/state/melee_air_check.cpp, msm2/state_melee_air_check.h):
// CheckTransitions vf12 0x1244950, vf26 0x1245de0, vf28 0x1245e80 and vf29 0x1245d90. The originals run from
// Spider-Man2.exe with the window flags 0x14568e0 / 0x108ac00 and the request constructor 0x14563b0 for real; every
// other callee is a logging stub: State_TimeInPhase, 0x3673dc0, 0x342a180, 0x28a8970, 0x36743a0 with ClassInfo_IsA,
// HeroButtonCache_Pressed / 0x1056430, 0x10b85f0 / 0x10b8180 / 0x10b7f30, the component lookups 0x29bd860 / 0x29bea20,
// 0x11a0420 / 0x119fb80, 0x29bd7b0, 0x29ba730, 0x36a1040, 0x3256ed0, HeroStateJumpLocal vf28 0x12ea100 / vf29 0x12ea620,
// the TM virtuals +0x148 / +0x2a8 / +0x700 / +0x68 and the driver's vf26..vf29. Random drivers (0x488 bytes),
// windows, processors, impacts and callee answers; compares results, call logs and the driver.
// Needs the game files. Usage: state_melee_air_check_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <utility>
#include <vector>

#include "msm2/state_melee_air_check.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.1f, 0.5f, 1e30f, -1e30f, INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}

enum Call : uint32_t {
  kTip = 1, kEnded, kPaused, kActor, kProc, kIsA, kPressed, kHeld, kN178A, kN178B, kN178C, kComp, kTm148, kAnimTr,
  kAirTr, kGround, kVf26, kVf27, kVf28, kVf29, kSwim, kResolve, kSynced, kIdle, kLanding, kValue, kFall,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t drv[2][0x488];
  alignas(16) uint8_t cache[0x300] = {}, tm[0x10] = {}, actor[0x90] = {}, impact[0x1180] = {}, mover[0x780] = {},
                      buttons[0x10] = {}, b178[0x10] = {}, stateObj[0x10] = {}, entity[0x10] = {}, resolved[0x10] = {};
  alignas(16) MeleeAirProc proc;
  const void* tmVt[0x100] = {};
  const void* drvVt[0x40] = {};
  const void* procVt[0x20] = {};
  bool ended, paused, target, hasProc, procIsA, pressed, held, hasImpact, tm148, outByte, animTr, airTr, ground,
      vf26, vf27, vf28, vf29, swim, c178, resolve, synced, idle, landing, fall;
  float tip, value;
  uint32_t handle;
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
T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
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
uint8_t* drv1() { return c.drv[1]; }
// 0x14563b0's request: +0x10..+0x13 and +0x25 bits 1..7 unwritten.
void logReq(int who, const void* q) {
  uint8_t b[0x26];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x10, 0, 4);
  b[0x25] &= 1;
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees
MSABI float s_tip(const void* d, uint32_t a) { return need(d == drv1() && a == 0), val(1, kTip), c.tip; }
MSABI bool s_ended(const void* d, uint32_t a) { return need(d == drv1() && a == 0), val(1, kEnded), c.ended; }
MSABI bool s_paused(const void* a) { return need(a == c.actor), val(1, kPaused), c.paused; }
MSABI void* s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  return c.target ? c.entity : nullptr;
}
MSABI void* s_proc(const void* s, uint32_t a) {
  need(s == c.stateObj && a == 0);
  val(1, kProc);
  return c.hasProc ? &c.proc : nullptr;
}
MSABI uint64_t s_procCls(const void*) { return 0x1234; }
MSABI bool s_isA(uint64_t cls, const void* want) {
  need(cls == 0x1234 && uint64_t(want) - img() == 0xb23ada0);
  val(1, kIsA);
  return c.procIsA;
}
MSABI bool s_pressed(const void* bc, uint32_t a, float w, uint8_t a4, uint8_t a5) {
  need(bc == c.buttons && a == 0xd69724b0);
  val(1, kPressed), val(1, w), val(1, a4), val(1, a5);
  return c.pressed;
}
MSABI bool s_held(const void* bc, uint32_t a, float minHold, float maxAge, uint8_t a5, uint8_t a6) {
  need(bc == c.buttons && a == 0xd69724b0);
  val(1, kHeld), val(1, minHold), val(1, maxAge), val(1, a5), val(1, a6);
  return c.held;
}
MSABI void s_n178A(const void* o) { need(o == c.b178), val(1, kN178A); }
MSABI void s_n178B(const void* o) { need(o == c.b178), val(1, kN178B); }
MSABI bool s_n178C(const void* o) { return need(o == c.b178), val(1, kN178C), c.c178; }
MSABI void* s_compA(const uint8_t* p, const void* cls) {
  need(p == c.actor + 0x58);
  val(1, kComp), val(1, uint32_t(uint64_t(cls) - img()));
  return uint64_t(cls) - img() == 0xae905c0 && c.hasImpact ? c.impact : nullptr;
}
MSABI void* s_compB(const uint8_t* p, const void* cls) {
  need(p == c.actor + 0x80);
  val(1, kComp), val(1, uint32_t(uint64_t(cls) - img()));
  return uint64_t(cls) - img() == 0xae905c0 && c.hasImpact ? c.impact : nullptr;
}
MSABI bool s_tm148(const void* tm, const void* e, const void* w, float t, uint8_t imp, uint8_t* out) {
  need(tm == c.tm && (e == c.entity || !e) && w == drv1() + 0x3e0);
  val(1, kTm148), val(1, uint8_t(e != nullptr)), put_bytes(1, w, sizeof(TransitionWindow)), val(1, t), val(1, imp);
  *out = c.outByte;
  return c.tm148;
}
MSABI bool s_animTr(const void* d, const void* w, uint32_t mask, const void* q) {
  need(d == drv1() && w == drv1() + 0x3e0);
  val(1, kAnimTr), put_bytes(1, w, sizeof(TransitionWindow)), val(1, mask), logReq(1, q);
  return c.animTr;
}
MSABI bool s_airTr(const void* d, const void* w, uint32_t mask, const void* q) {
  need(d == drv1() && w == drv1() + 0x3e0);
  val(1, kAirTr), put_bytes(1, w, sizeof(TransitionWindow)), val(1, mask), logReq(1, q);
  return c.airTr;
}
MSABI bool s_ground(const void* tm, uint8_t type, uint32_t flags, uint64_t a4, uint64_t a5, float w) {
  need(tm == c.tm);
  val(1, kGround), val(1, type), val(1, flags), val(1, a4), val(1, a5), val(1, w);
  return c.ground;
}
MSABI bool s_swim(const void* tm, uint32_t h, uint64_t a, uint64_t b) {
  need(tm == c.tm);
  val(1, kSwim), val(1, h), val(1, a), val(1, b);
  return c.swim;
}
MSABI bool s_vf26(const void* d) { return need(d == drv1()), val(1, kVf26), c.vf26; }
MSABI bool s_vf27(const void* d) { return need(d == drv1()), val(1, kVf27), c.vf27; }
MSABI bool s_vf28(const void* d) { return need(d == drv1()), val(1, kVf28), c.vf28; }
MSABI bool s_vf29(const void* d) { return need(d == drv1()), val(1, kVf29), c.vf29; }
// vf26's
MSABI void* s_resolve(const uint32_t* h) {
  need(h == &c.proc.target);
  val(1, kResolve), val(1, *h);
  return c.resolve ? c.resolved : nullptr;
}
MSABI uint32_t* s_drvHandle(const void* d, uint32_t* out) {
  need(d == drv1());
  *out = c.handle;
  return out;
}
MSABI bool s_synced(const void* e, uint32_t h) {
  need(e == c.resolved && h == c.handle);
  val(1, kSynced);
  return c.synced;
}
// vf28's
MSABI bool s_idle(const void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim,
                  const void* dir, float speed, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease,
                  uint8_t a14) {
  need(tm == c.tm);
  val(1, kIdle), val(1, force), val(1, a3), val(1, a4), val(1, animFlag), val(1, anim), val(1, uint8_t(dir != nullptr));
  val(1, speed), val(1, a9), val(1, a10), val(1, a11), val(1, a12), val(1, ease), val(1, a14);
  return c.idle;
}
MSABI bool s_landing(const void* d) { return need(d == drv1()), val(1, kLanding), c.landing; }
// vf29's
MSABI float s_value(const void* a, uint32_t h, uint64_t z) {
  need(a == c.actor && z == 0);
  val(1, kValue), val(1, h);
  return c.value;
}
MSABI bool s_fall(const void* d) { return need(d == drv1()), val(1, kFall), c.fall; }

// ---- the port's envs
struct CheckPort final : MeleeAirCheckEnv {
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  bool LayerEnded() override { return val(0, kEnded), c.ended; }
  bool Paused() override { return val(0, kPaused), c.paused; }
  bool TargetActor(uint32_t t) override { return val(0, kActor), val(0, t), c.target; }
  const MeleeAirProc* Processor() override {
    val(0, kProc);
    if (!c.hasProc) return nullptr;
    val(0, kIsA);
    return c.procIsA ? &c.proc : nullptr;
  }
  bool ModeB() override { return ts::Oracle::get().exe.ref<uint32_t>(0xb220430) == 3; }
  bool JumpPressed() override {
    val(0, kPressed), val(0, 0.0f), val(0, uint8_t(0)), val(0, uint8_t(0));
    return c.pressed;
  }
  bool JumpHeld() override {
    val(0, kHeld), val(0, 0.0f), val(0, -1.0f), val(0, uint8_t(0)), val(0, uint8_t(0));
    return c.held;
  }
  void Notify178A() override { val(0, kN178A); }
  void Notify178B() override { val(0, kN178B); }
  bool Impact(MeleeImpact* out) override {
    val(0, kComp), val(0, 0xae905c0u);
    if (!c.hasImpact) return false;
    std::memcpy(&out->f1164, c.impact + 0x1164, 4);
    std::memcpy(&out->f1150, c.impact + 0x1150, 4);
    std::memcpy(&out->f1078, c.impact + 0x1078, 4);
    std::memcpy(&out->f1178, c.impact + 0x1178, 4);
    return true;
  }
  bool Tm148(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out) override {
    val(0, kTm148), val(0, uint8_t(target)), put_bytes(0, &w, sizeof w), val(0, time), val(0, uint8_t(impact));
    *out = c.outByte;
    return c.tm148;
  }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
  bool AnimTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
    val(0, kAnimTr), put_bytes(0, &w, sizeof w), val(0, mask), logReq(0, &q);
    return c.animTr;
  }
  bool AirTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
    val(0, kAirTr), put_bytes(0, &w, sizeof w), val(0, mask), logReq(0, &q);
    return c.airTr;
  }
  bool GroundJump() override {
    val(0, kGround), val(0, uint8_t(0)), val(0, 4u), val(0, uint64_t(0)), val(0, uint64_t(0));
    val(0, FloatFromBits(0x3e4ccccd));
    return c.ground;
  }
  bool Vf26() override { return val(0, kVf26), c.vf26; }
  bool Vf28() override { return val(0, kVf28), c.vf28; }
  bool Swim() override { return val(0, kSwim), val(0, 0x7855324cu), val(0, uint64_t(0)), val(0, uint64_t(0)), c.swim; }
  bool Notify178C() override { return val(0, kN178C), c.c178; }
  bool Vf27() override { return val(0, kVf27), c.vf27; }
  bool Vf29() override { return val(0, kVf29), c.vf29; }
};

struct Vf26Port final : MeleeAirVf26Env {
  const MeleeAirProc* Processor() override {
    val(0, kProc);
    if (!c.hasProc) return nullptr;
    val(0, kIsA);
    return c.procIsA ? &c.proc : nullptr;
  }
  bool TargetResolve(uint32_t t) override { return val(0, kResolve), val(0, t), c.resolve; }
  bool TargetSynced() override { return val(0, kSynced), c.synced; }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
};

struct Vf28Port final : MeleeAirVf28Env {
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  bool Idle() override {
    val(0, kIdle), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint32_t(-1));
    val(0, uint8_t(0)), val(0, 1.0f), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, uint8_t(0));
    val(0, 0.0f), val(0, uint8_t(0));
    return c.idle;
  }
  bool JumpLanding() override { return val(0, kLanding), c.landing; }
};

struct Vf29Port final : MeleeAirVf29Env {
  float ActorValue(uint32_t h) override { return val(0, kValue), val(0, h), c.value; }
  bool JumpFall() override { return val(0, kFall), c.fall; }
};

void fill(Rng& r, void* p, size_t n) {
  auto* b = static_cast<uint8_t*>(p);
  for (size_t i = 0; i < n; i++) b[i] = uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 500000;
  ts::Checker k{"state_melee_air_check_oracle"};
  Rng r(11);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d20, (const void*)&s_tip},     {0x3673dc0, (const void*)&s_ended},   {0x342a180, (const void*)&s_paused},
      {0x28a8970, (const void*)&s_actor},   {0x36743a0, (const void*)&s_proc},    {0x29ba530, (const void*)&s_isA},
      {0x1056720, (const void*)&s_pressed}, {0x1056430, (const void*)&s_held},    {0x10b85f0, (const void*)&s_n178A},
      {0x10b8180, (const void*)&s_n178B},   {0x10b7f30, (const void*)&s_n178C},   {0x29bea20, (const void*)&s_compA},
      {0x29bd860, (const void*)&s_compB},   {0x11a0420, (const void*)&s_animTr}, {0x119fb80, (const void*)&s_airTr},
      {0x29bd7b0, (const void*)&s_resolve}, {0x29ba730, (const void*)&s_drvHandle},
      {0x36a1040, (const void*)&s_synced},  {0x12ea100, (const void*)&s_landing}, {0x3256ed0, (const void*)&s_value},
      {0x12ea620, (const void*)&s_fall},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tmVt[0x148 / 8] = (const void*)&s_tm148;
  c.tmVt[0x2a8 / 8] = (const void*)&s_ground;
  c.tmVt[0x700 / 8] = (const void*)&s_swim;
  c.tmVt[0x68 / 8] = (const void*)&s_idle;
  c.drvVt[0xd0 / 8] = (const void*)&s_vf26;
  c.drvVt[0xd8 / 8] = (const void*)&s_vf27;
  c.drvVt[0xe0 / 8] = (const void*)&s_vf28;
  c.drvVt[0xe8 / 8] = (const void*)&s_vf29;
  c.procVt[0x48 / 8] = (const void*)&s_procCls;
  put64(c.tm, c.tmVt);
  put64(c.cache + 0x68, c.buttons);
  put64(c.cache + 0x178, c.b178);
  put64(c.cache + 0xf8, c.mover);
  uint32_t& modeB = o.exe.ref<uint32_t>(0xb220430);
  auto tval = [&]() { return r.chance(10) ? ext(r) : r.uni(-0.5f, 2.5f); };

  auto setDriver = [&]() {
    uint8_t* d = drv1();
    fill(r, d, 0x488);
    put64(d, c.drvVt);
    put64(d + 0x10, c.actor);
    put64(d + 0x48, c.stateObj);
    put64(d + 0x110, c.tm);
    put64(d + 0x128, c.cache);
    auto& t = *reinterpret_cast<MeleeAirTail*>(d + 0x3a0);
    auto& j = *reinterpret_cast<JumpLocal*>(d);
    t.targetCount = r.chance(60) ? 1 : int32_t(r.next() % 3);
    for (auto& s : t.window.start) s = tval();
    t.window.end = tval(), t.window.lockFrom = tval(), t.window.lockTo = tval(), t.window.combo = tval();
    t.window.mask = r.chance(50) ? uint32_t(r.next()) : 0xffffffffu;
    j.f278 = r.chance(50) ? -1.0f : tval();
    j.vy = r.chance(10) ? ext(r) : r.uni(-10, 5);
    j.f304 = r.chance(10) ? ext(r) : r.uni(0, 1);
    std::memcpy(c.drv[0], c.drv[1], 0x488);
  };
  auto setAnswers = [&]() {
    fill(r, &c.proc, sizeof c.proc);
    put64(reinterpret_cast<uint8_t*>(&c.proc), c.procVt);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 2);
    put<int32_t>(c.impact + 0x1164, int32_t(r.next() % 3) - 1);
    put<uint32_t>(c.impact + 0x1150, r.chance(50) ? 0 : uint32_t(r.next()));
    put<float>(c.impact + 0x1078, tval());
    put<float>(c.impact + 0x1178, tval());
    put<float>(c.mover + 0x6dc, r.chance(10) ? ext(r) : r.uni(-1.0f, 1.0f));
    modeB = r.chance(30) ? 3 : uint32_t(r.next() % 3);
    c.tip = tval(), c.value = tval();
    c.ended = r.chance(30), c.paused = r.chance(20), c.target = r.chance(60), c.hasProc = r.chance(95);
    c.procIsA = r.chance(95), c.pressed = r.chance(40), c.held = r.chance(30), c.hasImpact = r.chance(50);
    c.tm148 = r.chance(20), c.outByte = uint8_t(r.chance(50)), c.animTr = r.chance(30), c.airTr = r.chance(30);
    c.ground = r.chance(40), c.vf26 = r.chance(50), c.vf27 = r.chance(50), c.vf28 = r.chance(50), c.vf29 = r.chance(50);
    c.swim = r.chance(20), c.c178 = r.chance(50), c.resolve = r.chance(50), c.synced = r.chance(50);
    c.idle = r.chance(50), c.landing = r.chance(50), c.fall = r.chance(50), c.handle = uint32_t(r.next());
  };
  auto port = [](int who) -> std::pair<JumpLocal&, MeleeAirTail&> {
    return {*reinterpret_cast<JumpLocal*>(c.drv[who]), *reinterpret_cast<MeleeAirTail*>(c.drv[who] + 0x3a0)};
  };

  using DrvFn = MSABI bool (*)(void*);
  auto o_check = o.fn<DrvFn>(0x1244950);
  auto o_vf26 = o.fn<DrvFn>(0x1245de0);
  auto o_vf28 = o.fn<DrvFn>(0x1245e80);
  auto o_vf29 = o.fn<DrvFn>(0x1245d90);
  int results[2] = {}, throws = 0, ground = 0;
  for (int i = 0; i < n; ++i) {
    setDriver();
    setAnswers();
    // MSM2 crashes on the ground without the processor; the port throws there (checked once below).
    const bool onGroundNoProc = !(0.0f > ld<float>(c.mover + 0x6dc)) && !(c.hasProc && c.procIsA);
    if (onGroundNoProc) c.hasProc = c.procIsA = true;
    for (auto& l : c.log) l.clear();
    const bool want = o_check(drv1());
    CheckPort cp;
    auto [j, t] = port(0);
    const bool got = MeleeAirCheckTransitions(j, t, cp);
    k.eq_u32(got, want, "0x1244950 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1244950 calls", i);
    k.eq_bytes({c.drv[0], 0x488}, {c.drv[1], 0x488}, "0x1244950 driver", i);
    if (getenv("DBG") && c.log[0] != c.log[1]) {
      std::fprintf(stderr, "case %d\n", i);
      for (int w = 0; w < 2; w++) {
        for (size_t b = 0; b < c.log[w].size(); b++) std::fprintf(stderr, "%02x", c.log[w][b]);
        std::fprintf(stderr, "\n");
      }
    }
    results[want]++;
    ground += !(0.0f > ld<float>(c.mover + 0x6dc)) && (c.proc.f4e4 & 0x40);
  }
  {
    setDriver();
    setAnswers();
    put<float>(c.mover + 0x6dc, 0.5f);
    c.hasProc = false;
    c.tm148 = false, c.target = false;
    CheckPort cp;
    auto [j, t] = port(0);
    try {
      MeleeAirCheckTransitions(j, t, cp);
    } catch (const std::logic_error&) {
      throws++;
    }
  }
  std::fprintf(stderr, "0x1244950: %d cases, %d true, %d with the ground window; throws without a processor: %d\n", n,
               results[1], ground, throws);

  int r26 = 0, r28 = 0, r29 = 0;
  for (int i = 0; i < n / 4; ++i) {
    setDriver();
    setAnswers();
    c.hasProc = c.procIsA = true;
    for (auto& l : c.log) l.clear();
    const bool w26 = o_vf26(drv1());
    Vf26Port p26;
    k.eq_u32(MeleeAirVf26(p26), w26, "0x1245de0 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1245de0 calls", i);
    r26 += w26;

    for (auto& l : c.log) l.clear();
    const bool w28 = o_vf28(drv1());
    Vf28Port p28;
    k.eq_u32(MeleeAirVf28(port(0).first, p28), w28, "0x1245e80 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1245e80 calls", i);
    r28 += w28;

    for (auto& l : c.log) l.clear();
    const bool w29 = o_vf29(drv1());
    Vf29Port p29;
    k.eq_u32(MeleeAirVf29(port(0).first, p29), w29, "0x1245d90 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1245d90 calls", i);
    k.eq_bytes({c.drv[0], 0x488}, {c.drv[1], 0x488}, "0x1245d90 driver", i);
    r29 += w29;
  }
  std::fprintf(stderr, "vf26 0x1245de0 / vf28 0x1245e80 / vf29 0x1245d90: %d cases, %d / %d / %d true\n", n / 4, r26,
               r28, r29);
  return k.report();
}
