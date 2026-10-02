// Oracle test of TransitionGroundJump 0x110f620 and the SwingJumpData fill 0xf3ba60 (port/state/ground_jump.cpp)
// on random types, flags, directions, override data, transition manager fields and callee answers. The original
// runs from Spider-Man2.exe with SwingJumpData_Ctor, the anim switch, JumpData_Ctor / SetDirection / SetType,
// RobustLength and the 0x2b request constructor real; StickCone 0x1457950 (swingoracle replaces it) is
// zip::StickCone, which zip_oracle tests against the original; every other callee is a logging stub
// (input, tracker, configs, mover velocities, the charge launch 0x1135770, events, the state requests). Compares
// the result, the call logs (with the request data bytes) and the transition manager after the call. Then
// HeroStateRun vf45 0x1305920 on random Run fields, configs and mover velocities against RunJumpRequest: the type
// and override data it passes to TM vf+0x2a8 (a stub here). Then the sprint momentum against SprintMomentum, both
// copies: the function 0x130a240 and the inline range 0x1309455-0x130966d of Run's motion processor (run in place
// with tests/math/site.h), with the config getter and the actor matrix 0x3967b0 stubbed.
// Needs the game files. Usage: state_ground_jump_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_ground_jump.h"
#include "msm2/zip_target.h"
#include "oracle.h"
#include "site.h"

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t {
  kPressed, kBufLookup, kBufQuery, kAction, kActionDown, kChargeReady, kAlt, kTarget, kVolume, kVolumeEntry, kVf138,
  kCombo280, kCombo210, kChargeState, kTrkAssist, kTrkTarget, kTrkMode, kMotion, kStick, kTravAnim, kComp2a, kGrav,
  kSpeed, kPlanar, kNormal, kVf78, kLaunch, kEvent, kRequest, kRelease, kF3d0, kF3d8, kF3f0, kConsume,
};

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  bool dataSet = false, cache1c0 = false;
  int cnt[64] = {};  // the original's calls per kind
  // Answers.
  bool pressed, bufObj, bufHit, bufResult, actionDown, chargeReady[2], alt, target, volHit, vf138, combo, chargeState,
      trkTarget, ovr, launchRet, reqJump, reqTracker, held, down514;
  int chargeReadyN = 0;
  int32_t action, trkMode, combo280, combo210;
  uint32_t volCount, ovrAnim, handle = 0x1234567, launchAnim;
  float stick, grav, launch[4];
  Vec3 planar, normal, vf78;
  const void* tm_vtable[0xc0] = {};
  const void* ssm_vtable[0x20] = {};
  const void* mover_vtable[0x20] = {};
  const void* runBlock_vtable[0x20] = {};
  const void* runMover_vtable[0x20] = {};
  const void* runTm_vtable[0x60] = {};
  bool runBlocked, gjRet;
  Vec3 runVel;
  struct {
    uint8_t type, dirSet;
    uint32_t flags;
    float window;
    SwingJumpData data;
  } gj;
  alignas(16) uint8_t tm[0xbc0] = {}, actor[0x100] = {}, comp[0x100] = {}, owner[0x10] = {}, travcfg[0x1d00] = {},
                      travanim[0x1100] = {}, run[0x300] = {}, runCache[0x1d0] = {}, runBlock[0x10] = {}, runMover[0x10] = {},
                      runTm[0x10] = {}, ssm[0xe40] = {}, buttons[0x10] = {}, motion[0x70] = {}, speed[0x30] = {},
                      cache[0x260] = {}, mover[0x700] = {}, tracker[0x400] = {}, bufHolder[0x60] = {}, bufObjMem[0x10] = {},
                      vol[0x400] = {}, combo78[0x10] = {}, targets[0x10] = {}, ovrComp[0x50] = {}, c1c0[0x10] = {};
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
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

void logJump(int who, const void* d) {
  uint8_t b[0x9c];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9b] = 0;
  b[0x9a] &= c.dataSet ? 7 : 3;
  call(who, kRequest), val(who, 0xb245e90u), put_bytes(who, b, sizeof b);
}
void logTracker(int who, const void* d) {
  uint8_t b[0x38];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0;
  call(who, kRequest), val(who, 0xb249ee0u), put_bytes(who, b, sizeof b);
}
void launchWrite(SwingJumpData& d) {
  d.anim = c.launchAnim;
  d.f10 = c.launch[0], d.f14 = c.launch[1], d.gravity = c.launch[2], d.jumpGravity = c.launch[3];
}
void logLaunch(int who, const SwingJumpData& d, float force) {
  call(who, kLaunch), val(who, force), put_bytes(who, &d, 0x3f);
  put_bytes(who, reinterpret_cast<const uint8_t*>(&d) + 0x40, 0x18);
}
// 0xfaf800's entry for count n (< 0x20), else null.
const void* volEntry() { return c.volCount < 0x20 ? c.vol + 0xc + c.volCount * 0x18 : nullptr; }

struct Port final : GroundJumpEnv {
  JumpMotionConfig MotionConfig(uint32_t type) override {
    call(0, kMotion), val(0, type);
    JumpMotionConfig m;
    std::memcpy(&m, c.motion + 0x20, sizeof m);
    return m;
  }
  float StickInput() override { return call(0, kStick), c.stick; }
  uint32_t TraversalAnim(uint32_t off) override {
    call(0, kTravAnim);
    uint32_t a;
    std::memcpy(&a, c.travanim + off, 4);
    return a;
  }
  bool OverrideAnim(uint32_t* anim) override {
    call(0, kComp2a);
    if (c.ovr) std::memcpy(anim, c.ovrComp + 0x48, 4);
    return c.ovr;
  }
  float HeroGravity() override { return call(0, kGrav), c.grav; }
  bool JumpPressed(float window) override { return call(0, kPressed), val(0, 0xd69724b0u), val(0, window), c.pressed; }
  bool InputBuffered() override {
    if (!c.bufObj) return false;
    call(0, kBufLookup);
    if (!c.bufHit) return false;
    call(0, kBufQuery);
    return c.bufResult;
  }
  int32_t DebugChargeAction() override { return call(0, kAction), c.action; }
  bool ActionDown(uint32_t a) override {
    call(0, kActionDown), val(0, a);
    return a == 0x514d1888u ? c.down514 : c.actionDown;
  }
  bool ChargeReady() override { return call(0, kChargeReady), c.chargeReady[c.chargeReadyN++ & 1]; }
  bool JumpPressedAlt() override { return call(0, kAlt), val(0, 0xd69724b0u), val(0, 0.2f), val(0, 0.2f), c.alt; }
  bool TargetInRange() override { return call(0, kTarget), c.target; }
  bool VolumeJump() override {
    call(0, kVolume);
    if (!c.volHit) return false;
    call(0, kVolumeEntry), val(0, uint64_t(volEntry()));
    call(0, kVf138), val(0, c.handle);
    return c.vf138;
  }
  bool ComboModes24() override {
    if (!c.combo) return false;
    call(0, kCombo280), call(0, kCombo210);
    return c.combo && c.combo280 == 2 && c.combo210 == 4;
  }
  bool ChargeState() override { return call(0, kChargeState), c.chargeState; }
  void TrackerStickAssist() override { call(0, kTrkAssist); }
  bool TrackerTarget() override { return call(0, kTrkTarget), c.trkTarget; }
  int32_t TrackerMode() override { return call(0, kTrkMode), c.trkMode; }
  bool RequestTrackerJump(const TrackerJumpRequest& r) override { return logTracker(0, &r), c.reqTracker; }
  GroundJumpSpeed SpeedConfig(uint32_t type) override {
    call(0, kSpeed), val(0, type);
    GroundJumpSpeed s;
    std::memcpy(&s.fullSpeed, c.speed + 0x10, 4);
    std::memcpy(&s.minSpeed, c.speed + 0x28, 4);
    std::memcpy(&s.maxSpeed, c.speed + 0x2c, 4);
    return s;
  }
  Vec3 PlanarVelocity() override { return call(0, kPlanar), c.planar; }
  Vec3 NormalVelocity() override { return call(0, kNormal), c.normal; }
  Vec3 MoverVf78() override { return call(0, kVf78), c.vf78; }
  bool ChargeLaunch(SwingJumpData& d, float force) override {
    logLaunch(0, d, force);
    launchWrite(d);
    return c.launchRet;
  }
  void Event(uint32_t hash) override { call(0, kEvent), val(0, hash), val(0, c.handle); }
  bool RequestJump(const FallData& d) override { return logJump(0, &d), c.reqJump; }
  void SetReleaseBlend(float a, float b) override { call(0, kRelease), val(0, a), val(0, b); }
  void SetF3d0(float x) override { call(0, kF3d0), val(0, x); }
  void SetF3d8(float x) override { call(0, kF3d8), val(0, x); }
  void SetF3f0(float x) override { call(0, kF3f0), val(0, x); }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume() override { call(0, kConsume), val(0, 0xd69724b0u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

// The original's side.
MSABI void* s_comp(void* list, const void* cls) {
  need(list == c.actor + 0x80 || list == c.actor + 0x58);
  const uint32_t k = uint32_t((const uint8_t*)cls - c.base);
  if (k == 0xb1f3fb0) return call(1, kComp2a), c.ovr ? c.ovrComp : nullptr;
  need(k == 0xb1f26d0);
  return c.comp;
}
MSABI void* s_travcfg(void* owner) { return need(owner == c.owner), c.travcfg; }
// 0x3967b0(actor, &m): the rows are actor +0x00..+0x3f.
MSABI void* s_actorWorld(const void* actor, void* m) { return need(actor == c.actor), std::memcpy(m, c.actor, 0x40); }
MSABI void* s_travanim(void* owner) { return need(owner == c.owner), call(1, kTravAnim), c.travanim; }
MSABI void* s_motion(void* actor, int type) { return need(actor == c.actor), call(1, kMotion), val(1, uint32_t(type)), c.motion; }
MSABI float s_grav(void* actor) { return need(actor == c.actor), call(1, kGrav), c.grav; }
MSABI float s_stick(void* actor, float, uint32_t a, uint32_t b, int) {
  need(actor == c.actor && a == 0x4453c00 && b == 0x73420c96);
  return call(1, kStick), c.stick;
}
MSABI void* s_speed(void* actor, int type) { return need(actor == c.actor), call(1, kSpeed), val(1, uint32_t(type)), c.speed; }
MSABI bool s_pressed(void* bc, uint32_t hash, float window, int a, uint8_t b) {
  need(bc == c.buttons && a == 0 && b == 0);
  return call(1, kPressed), val(1, hash), val(1, window), c.pressed;
}
MSABI void* s_bufLookup(void* obj, void* out) {
  need(obj == c.bufObjMem && out);
  return call(1, kBufLookup), c.bufHit ? (void*)c.bufObjMem : nullptr;
}
MSABI bool s_bufQuery(void* obj, void* hit, void* q) {
  need(obj == c.bufObjMem && hit == c.bufObjMem && q);
  return call(1, kBufQuery), c.bufResult;
}
MSABI int32_t s_action(void* table, int k) {
  need(uint32_t((uint8_t*)table - c.base) == 0xac3d400 && k == 0xb);
  return call(1, kAction), c.action;
}
MSABI bool s_actionDown(void* bc, uint32_t a, uint8_t one) {
  need(bc == c.buttons && one == 1);
  call(1, kActionDown), val(1, a);
  return a == 0x514d1888u ? c.down514 : c.actionDown;
}
MSABI bool s_chargeReady(void* trk) { return need(trk == c.tracker), call(1, kChargeReady), c.chargeReady[c.chargeReadyN++ & 1]; }
MSABI bool s_alt(void* bc, uint32_t hash, float a, float b, uint8_t x, uint8_t y) {
  need(bc == c.buttons && x == 0 && y == 0);
  return call(1, kAlt), val(1, hash), val(1, a), val(1, b), c.alt;
}
MSABI bool s_target(void* t) { return need(t == c.targets), call(1, kTarget), c.target; }
MSABI void* s_volume(void* v, const float* zero) {
  need(v == c.vol + 0x200 && zero[0] == 0 && zero[1] == 0 && zero[2] == 0);
  return call(1, kVolume), c.volHit ? (void*)c.vol : nullptr;
}
MSABI uint64_t s_handle(const void* entry) {
  if (entry == c.tracker + 0xfc) return call(1, kTrkTarget), c.trkTarget ? 1 : 0;
  return call(1, kVolumeEntry), val(1, uint64_t(entry)), c.handle;
}
MSABI bool s_vf138(void* tm, uint64_t h, uint8_t one, uint64_t zero) {
  need(tm == c.tm && one == 1 && zero == 0);
  return call(1, kVf138), val(1, uint32_t(h)), c.vf138;
}
MSABI int32_t s_combo280(void* p) { return need(p == c.combo78), call(1, kCombo280), c.combo280; }
MSABI int32_t s_combo210(void* p) { return need(p == c.combo78), call(1, kCombo210), c.combo210; }
MSABI bool s_chargeState(void* tm) { return need(tm == c.tm), call(1, kChargeState), c.chargeState; }
MSABI float* s_cone(float* out, const Vec3* dir, const Mat4* cam, float lim) {
  need(cam == reinterpret_cast<const Mat4*>(c.tm + 0x720) && __builtin_bit_cast(uint32_t, lim) == 0x3f490fdbu);
  const Vec3 v = zip::StickCone(*dir, *cam, lim);
  std::memcpy(out, &v, 12);
  return out;
}
MSABI void s_trkAssist(void* trk) { need(trk == c.tracker), call(1, kTrkAssist); }
MSABI int32_t s_trkMode(void* trk) { return need(trk == c.tracker), call(1, kTrkMode), c.trkMode; }
MSABI float* s_planar(uint8_t* st, float* out, uint8_t a, uint8_t b) {
  need(st == c.mover + 0x2bc && a == 0 && b == 1);
  call(1, kPlanar), std::memcpy(out, &c.planar, 12);
  return out;
}
MSABI float* s_normal(uint8_t* st, float* out, uint8_t a, uint8_t b) {
  need(st == c.mover + 0x2bc && a == 0 && b == 1);
  call(1, kNormal), std::memcpy(out, &c.normal, 12);
  return out;
}
MSABI float* s_vf78(void* m, float* out) {
  need(m == c.mover);
  call(1, kVf78), std::memcpy(out, &c.vf78, 12);
  return out;
}
MSABI bool s_launch(void* tm, SwingJumpData* d, float force) {
  need(tm == c.tm);
  logLaunch(1, *d, force);
  launchWrite(*d);
  return c.launchRet;
}
MSABI uint32_t* s_heroHandle(void* tm, uint32_t* out) {
  need(tm == c.tm);
  *out = c.handle;
  return out;
}
MSABI void s_event(void* sys, uint32_t hash, uint32_t handle) {
  need(uint32_t((uint8_t*)sys - c.base) == 0xbb51c20);
  call(1, kEvent), val(1, hash), val(1, handle);
}
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm);
  const uint32_t k = uint32_t((const uint8_t*)cls - c.base);
  if (k == 0xb249ee0) return logTracker(1, d), c.reqTracker;
  need(k == 0xb245e90);
  return logJump(1, d), c.reqJump;
}
MSABI void s_release(void* trk, float a, float b) { need(trk == c.tracker), call(1, kRelease), val(1, a), val(1, b); }
MSABI void s_f3d0(void* trk, float x) { need(trk == c.tracker), call(1, kF3d0), val(1, x); }
MSABI void s_f3d8(void* trk, float x) { need(trk == c.tracker), call(1, kF3d8), val(1, x); }
MSABI void s_f3f0(void* trk, float x) { need(trk == c.tracker), call(1, kF3f0), val(1, x); }
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, hash), val(1, t), val(1, a), val(1, b);
}

MSABI bool s_runBlocked(void* obj, int k) { return need(obj == c.runBlock && k == 6), call(1, kStick), c.runBlocked; }
MSABI float* s_runVel(void* m, float* out, uint8_t zero) {
  need(m == c.runMover && zero == 0);
  call(1, kPlanar), std::memcpy(out, &c.runVel, 12);
  return out;
}
MSABI bool s_gj(void* tm, uint8_t type, uint32_t flags, const Vec3* dir, const SwingJumpData* d, float window) {
  need(tm == c.runTm && d);
  c.gj.type = type, c.gj.flags = flags, c.gj.dirSet = dir != nullptr, c.gj.window = window;
  std::memcpy(&c.gj.data, d, sizeof c.gj.data);
  return c.gjRet;
}

struct RunPort final : RunJumpEnv {
  bool Blocked() override { return call(0, kStick), c.runBlocked; }
  Vec3 MoverVelocity() override { return call(0, kPlanar), c.runVel; }
};

Vec3 rvec(Rng& r, float a) {
  if (r.chance(5)) return {ext(r), ext(r), ext(r)};
  if (r.chance(10)) return {0.0f, 0.0f, 0.0f};
  return {r.uni(-a, a), r.uni(-a, a), r.uni(-a, a)};
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

uint8_t randomType(Rng& r) {
  static const uint8_t k[] = {0, 1, 2, 3, 3, 0x1c, 0x28, 0x2a, 0x33, 0x3d, 0x2b, 0x0b, 0x20, 0x18, 7};
  return r.chance(10) ? uint8_t(r.next() % 0x40) : k[r.next() % (sizeof k)];
}
uint32_t randomFlags(Rng& r) {
  static const uint32_t real[] = {0x22, 0x8002, 0x8003, 4, 5, 1, 0x104, 0x4a2, 0x4a0, 0};
  if (r.chance(50)) return real[r.next() % (sizeof real / 4)];
  static const uint32_t bits[] = {1, 2, 4, 8, 0x10, 0x20, 0x100, 0x400, 0x800, 0x1000, 0x4000, 0x8000, 0x10000};
  uint32_t f = 0;
  for (uint32_t b : bits)
    if (r.chance(25)) f |= b;
  return f;
}

void randomize(Rng& r, SwingJumpData& data) {
  // Transition manager.
  c.tm[0x844] = uint8_t(r.chance(15)), c.tm[0x845] = uint8_t(r.chance(15));
  put<uint32_t>(c.tm + 0x7c0, r.chance(70) ? 0u : uint32_t(r.next() & 0x60));
  put<uint32_t>(c.tm + 0x7c4, r.chance(70) ? 0u : uint32_t(r.next() & 0x4000));
  c.tm[0xae7] = uint8_t(r.chance(50));
  put(c.tm + 0x700, r.chance(90) ? unit(r) : rvec(r, 1));
  for (int i = 0; i < 4; ++i) {
    const Vec3 row = r.chance(90) ? unit(r) : rvec(r, 1);
    put(c.tm + 0x720 + i * 16, row);
    put(c.tm + 0x720 + i * 16 + 12, r.uni(-1, 1));
  }
  put(c.tm + 0x760, r.chance(90) ? unit(r) : rvec(r, 1));
  const float stickMin = 0.04f;
  put(c.tm + 0x7d4, r.chance(10) ? stickMin : r.chance(70) ? r.uni(0, 1) : r.chance(50) ? r.uni(0, 0.05f) : ext(r));
  put<uint32_t>(c.tm + 0xa8c, uint32_t(r.next()));
  // Hero objects.
  c.cache1c0 = r.chance(20);
  put64(c.cache + 0x1c0, c.cache1c0 ? c.c1c0 : nullptr);
  c.mover[0x45c] = uint8_t(r.chance(30));
  put(c.mover + 0x6dc, r.chance(50) ? r.uni(-0.2f, 0.1f) : val(r, -1, 1));
  put(c.tracker + 0x2fc, r.chance(50) ? 0.0f : r.chance(10) ? 0.0001f : val(r, 0, 2));
  put64(c.tm + 0x48, c.bufHolder);
  c.bufObj = r.chance(30);
  put64(c.bufHolder + 0x50, c.bufObj ? c.bufObjMem : nullptr);
  c.combo = r.chance(50);
  put64(c.cache + 0x78, c.combo ? c.combo78 : nullptr);
  c.ssm[0xe38] = uint8_t(r.chance(30));
  put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
  // Answers.
  c.pressed = r.chance(70), c.bufHit = r.chance(60), c.bufResult = r.chance(50);
  c.action = r.chance(70) ? 0 : int32_t(r.next() | 1);
  c.actionDown = r.chance(50), c.down514 = r.chance(10);
  c.chargeReady[0] = r.chance(40), c.chargeReady[1] = r.chance(80) ? c.chargeReady[0] : !c.chargeReady[0];
  c.chargeReadyN = 0;
  c.alt = r.chance(50), c.target = r.chance(15), c.volHit = r.chance(30), c.vf138 = r.chance(50);
  c.volCount = r.chance(80) ? uint32_t(r.next() % 0x20) : 0x20 + uint32_t(r.next() % 4);
  put(c.vol, c.volCount);
  c.combo280 = r.chance(60) ? 2 : int32_t(r.next() % 5), c.combo210 = r.chance(60) ? 4 : int32_t(r.next() % 6);
  c.chargeState = r.chance(50), c.trkTarget = r.chance(20), c.trkMode = int32_t(r.next() % 4);
  c.ovr = r.chance(50), c.ovrAnim = uint32_t(r.next());
  put(c.ovrComp + 0x48, c.ovrAnim);
  c.stick = r.chance(10) ? ext(r) : r.uni(0, 1);
  c.launchRet = r.chance(60), c.launchAnim = uint32_t(r.next());
  for (float& x : c.launch) x = val(r, -20, 20);
  c.reqJump = r.chance(80), c.reqTracker = r.chance(50);
  c.planar = rvec(r, 15), c.normal = rvec(r, 15), c.vf78 = rvec(r, 5);
  // Configs.
  for (auto& b : c.motion) b = uint8_t(r.next());
  JumpMotionConfig m{val(r, 0, 3), val(r, 0.1f, 1), r.chance(30) ? 0.0f : val(r, -0.2f, 1)};
  std::memcpy(c.motion + 0x20, &m, sizeof m);
  c.grav = r.chance(10) ? ext(r) : r.uni(-40, -5);
  for (auto& b : c.speed) b = uint8_t(r.next());
  put(c.speed + 0x10, val(r, 0, 15));
  put(c.speed + 0x28, val(r, 0, 8));
  put(c.speed + 0x2c, r.chance(30) ? -1.0f : val(r, 0, 20));
  for (auto& b : c.travanim) b = uint8_t(r.next());
  // Override data.
  data = SwingJumpData{};
  if (r.chance(50)) data.anim = uint32_t(r.next());
  data.f04 = uint32_t(r.next());
  if (r.chance(50)) data.f10 = val(r, 0, 20);
  if (r.chance(30)) data.f14 = val(r, 0, 20);
  if (r.chance(30)) data.gravity = val(r, -40, 0);
  if (r.chance(30)) data.jumpGravity = val(r, -40, 0);
  if (r.chance(30)) data.f28 = __builtin_bit_cast(uint32_t, val(r, -1, 3));
  data.f34 = val(r, -1, 2);
  data.f38 = __builtin_bit_cast(uint32_t, r.chance(50) ? 0.0f : val(r, -1, 2));
  data.f3e = uint8_t(r.next());
  const Vec3 v40 = rvec(r, 5), v4c = r.chance(50) ? Vec3{} : rvec(r, 1);
  std::memcpy(reinterpret_cast<uint8_t*>(&data) + 0x40, &v40, 12);
  std::memcpy(reinterpret_cast<uint8_t*>(&data) + 0x4c, &v4c, 12);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_ground_jump_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},       {0x29bea20, (const void*)&s_comp},     {0x107e070, (const void*)&s_travcfg},
      {0x107db10, (const void*)&s_travanim},   {0xf3c0d0, (const void*)&s_motion},    {0xf2fcf0, (const void*)&s_grav},
      {0x144da50, (const void*)&s_stick},      {0xf3c610, (const void*)&s_speed},     {0x1056720, (const void*)&s_pressed},
      {0x29e1050, (const void*)&s_bufLookup},  {0x29df0e0, (const void*)&s_bufQuery}, {0x381260, (const void*)&s_action},
      {0x1056910, (const void*)&s_actionDown}, {0xf30f00, (const void*)&s_chargeReady}, {0x10569d0, (const void*)&s_alt},
      {0x1087f70, (const void*)&s_target},     {0xfaf800, (const void*)&s_volume},    {0x28a8970, (const void*)&s_handle},
      {0x1069280, (const void*)&s_combo280},   {0x1069210, (const void*)&s_combo210}, {0xf330b0, (const void*)&s_trkAssist},    {0x1457950, (const void*)&s_cone},
      {0xf30360, (const void*)&s_trkMode},     {0x1137960, (const void*)&s_planar},   {0x1137ac0, (const void*)&s_normal},
      {0x1135770, (const void*)&s_launch},     {0x29ba730, (const void*)&s_heroHandle}, {0x2a3eea0, (const void*)&s_event},
      {0xf33110, (const void*)&s_release},     {0xf332d0, (const void*)&s_f3d0},      {0xf32890, (const void*)&s_f3d8},
      {0xf32d20, (const void*)&s_f3f0},        {0x1056b90, (const void*)&s_consume},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(c.comp + 0x80, c.owner);
  put64(c.tm, c.tm_vtable);
  put64(c.tm + 0x10, c.actor);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  put64(c.tm + 0x658, c.cache);
  c.tm_vtable[0x138 / 8] = (const void*)&s_vf138;
  c.tm_vtable[0x5c0 / 8] = (const void*)&s_chargeState;
  c.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssm_vtable);
  c.mover_vtable[0x78 / 8] = (const void*)&s_vf78;
  put64(c.mover, c.mover_vtable);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x168, c.targets);
  put64(c.cache + 0x1e8, c.vol + 0x200);
  put64(c.cache + 0x250, c.tracker);

  GroundJumpWorld w;
  w.stickMin = o.exe.ref<float>(0x99c181c);
  w.typeId = o.exe.ref<uint32_t>(0xb245f0c);
  w.trackerJumpTypeId = o.exe.ref<uint32_t>(0xb22e03c);
  auto o_jump = o.fn<MSABI bool (*)(void*, uint8_t, uint32_t, const Vec3*, const SwingJumpData*, float)>(0x110f620);

  int n_true = 0, n_data = 0;
  for (int i = 0; i < n; ++i) {
    SwingJumpData data;
    randomize(r, data);
    const uint8_t type = randomType(r);
    const uint32_t flags = randomFlags(r);
    const Vec3 dirv = rvec(r, 1);
    const Vec3* dir = r.chance(20) ? &dirv : nullptr;
    c.dataSet = r.chance(50);
    const SwingJumpData* dp = c.dataSet ? &data : nullptr;
    const float window = r.chance(80) ? 0.2f : r.uni(0, 1);
    w.cache1c0 = c.cache1c0;
    w.moverAir = c.mover[0x45c];
    std::memcpy(&w.groundGap, c.mover + 0x6dc, 4);
    std::memcpy(&w.charge, c.tracker + 0x2fc, 4);

    alignas(16) uint8_t tmPort[sizeof c.tm];
    std::memcpy(tmPort, c.tm, sizeof c.tm);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    c.chargeReadyN = 0;
    const bool want = o_jump(c.tm, type, flags, dir, dp, window);
    c.chargeReadyN = 0;
    static Port port;
    const bool got = TransitionGroundJump(*reinterpret_cast<TransitionManager*>(tmPort), type, flags, dir, dp, window, w, port);
    k.eq_u32(got, want, "0x110f620 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x110f620 calls", i);
    k.eq_bytes({tmPort, sizeof tmPort}, {c.tm, sizeof c.tm}, "0x110f620 tm", i);
    n_true += want;
    n_data += want && c.dataSet;
  }
  std::fprintf(stderr, "0x110f620: %d cases, %d true (%d with override data); calls: %d requests, %d charge launches, "
               "%d charge states, %d tracker modes, %d volume jumps, %d release blends, %d 0xf3ba60 fills, %d events\n",
               n, n_true, n_data, c.cnt[kRequest], c.cnt[kLaunch], c.cnt[kChargeState], c.cnt[kTrkMode], c.cnt[kVf138],
               c.cnt[kRelease], c.cnt[kMotion], c.cnt[kEvent]);

  // HeroStateRun vf45.
  put64(c.run + 0x110, c.runTm);
  put64(c.run + 0x128, c.runCache);
  put64(c.runTm, c.runTm_vtable);
  c.runTm_vtable[0x2a8 / 8] = (const void*)&s_gj;
  put64(c.runCache + 0x80, c.owner);
  put64(c.runCache + 0xf8, c.runMover);
  put64(c.runMover, c.runMover_vtable);
  c.runMover_vtable[0x80 / 8] = (const void*)&s_runVel;
  put64(c.runBlock, c.runBlock_vtable);
  c.runBlock_vtable[0x70 / 8] = (const void*)&s_runBlocked;
  auto o_run = o.fn<MSABI bool (*)(void*)>(0x1305920);
  int n_sprint = 0, n_type1 = 0, n_blend = 0;
  for (int i = 0; i < n; ++i) {
    RunJumpIn in;
    in.sprint = r.chance(80);
    in.cache1c0 = r.chance(20);
    const bool block = r.chance(60);
    c.runBlocked = r.chance(20);
    in.facing = r.chance(95) ? unit(r) : Vec3{0.0f, 0.0f, 0.0f};
    const bool straight = r.chance(5);
    const float mag = straight || r.chance(20) ? 1.0f : r.chance(10) ? r.uni(0, 0.003f) : r.uni(0, 1.2f);
    const float turn = straight ? 0.0f : r.chance(50) ? r.uni(-0.3f, 0.3f) : r.uni(-3.2f, 3.2f);
    in.move = {(in.facing.x * std::cos(turn) - in.facing.z * std::sin(turn)) * mag,
               straight || r.chance(80) ? 0.0f : r.uni(-0.2f, 0.2f),
               (in.facing.x * std::sin(turn) + in.facing.z * std::cos(turn)) * mag};
    if (r.chance(5)) in.move = {0.0f, 0.0f, 0.0f};
    in.maxAngle = r.chance(10) ? r.uni(-10, 0) : r.uni(0, 90);
    in.sprintMove = r.chance(10) ? 1.0f : r.chance(10) ? r.uni(0.9999f, 1.0001f) : r.chance(5) ? r.uni(-0.5f, 0.001f)
                                                                                                : r.uni(0, 1);
    // Exact boundaries: move along facing equal to the blend start, the angle equal to the limit.
    const float along = (in.move.y * in.facing.y + in.move.x * in.facing.x) + in.move.z * in.facing.z;
    if (straight || r.chance(5)) in.sprintMove = along;
    if (r.chance(10)) in.maxAngle = AngleBetween(Norm(in.move), in.facing) * 57.2957763671875f;
    c.runVel = rvec(r, 15);
    c.gjRet = r.chance(50);
    c.run[0x241] = in.sprint;
    put64(c.runCache + 0x60, block ? c.runBlock : nullptr);
    put64(c.runCache + 0x1c0, in.cache1c0 ? c.c1c0 : nullptr);
    put(c.run + 0x24c, in.move);
    put(c.run + 0x158, in.facing);
    put(c.travcfg + 0x1cd0, in.maxAngle);
    put(c.travcfg + 0x1cd4, in.sprintMove);

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    const bool want = o_run(c.run);
    struct BlockedOnly final : RunJumpEnv {
      RunPort p;
      bool block;
      bool Blocked() override { return block && p.Blocked(); }
      Vec3 MoverVelocity() override { return p.MoverVelocity(); }
    } env;
    env.block = block;
    const RunJump got = RunJumpRequest(in, env);
    k.eq_u32(want, c.gjRet, "0x1305920 result", i);
    k.eq_u32(got.type, c.gj.type, "0x1305920 type", i);
    k.eq_u32(c.gj.flags | (uint32_t(c.gj.dirSet) << 31), 0x22, "0x1305920 flags and dir", i);
    k.eq_u32(__builtin_bit_cast(uint32_t, c.gj.window), 0x3e4ccccd, "0x1305920 window", i);
    uint8_t a[sizeof(SwingJumpData)], b[sizeof(SwingJumpData)];
    std::memcpy(a, &got.data, sizeof a);
    std::memcpy(b, &c.gj.data, sizeof b);
    a[0x3f] = b[0x3f] = 0;
    k.eq_bytes({a, sizeof a}, {b, sizeof b}, "0x1305920 data", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1305920 calls", i);
    n_sprint += in.sprint;
    n_type1 += c.gj.type == 1;
    n_blend += c.gj.data.f10 != 1e30f;
  }
  std::fprintf(stderr, "0x1305920: %d cases, %d sprinting, %d sprint jumps, %d with a blended speed\n", n, n_sprint,
               n_type1, n_blend);

  o.exe.patch_jump(0x3967b0, (const void*)&s_actorWorld);
  put64(c.run + 0x10, c.actor);
  auto o_momentum = o.fn<MSABI void (*)(void*, const Vec3*, float)>(0x130a240);
  const site::Patch inlineEnd(o.exe.base + 0x130966d);
  int n_build = 0, n_decay = 0, n_zero = 0;
  for (int i = 0; i < n; ++i) {
    const bool live = r.chance(50);
    SprintMomentumConfig cfg{live ? 1.5f : val(r, 0, 5), live ? 7.0f : val(r, 0, 10), live ? 110.0f : val(r, 0, 200),
                             live ? 180.0f : val(r, 0, 300)};
    if (r.chance(5)) cfg.turnMax = cfg.turnMin;
    const Vec3 fwd = r.chance(95) ? unit(r) : rvec(r, 1);
    const Vec3 prevDir = r.chance(80) ? fwd : unit(r);
    const float mag = r.chance(10) ? 0.0f : r.chance(10) ? r.uni(0, 0.002f) : r.chance(5) ? ext(r) : r.uni(0, 1.2f);
    Vec3 mom = r.chance(5) ? rvec(r, 1) : Vec3{prevDir.x * mag, prevDir.y * mag, prevDir.z * mag};
    const float dt = r.chance(40) ? 1.0f / 30 : r.chance(30) ? 1.0f / 60 : val(r, 0, 0.1f);
    const float turn = r.chance(30) ? 0.0f : r.chance(50) ? r.uni(-0.1f, 0.1f) : r.uni(-3.2f, 3.2f);
    const float speed = r.chance(10) ? r.uni(0, 0.02f) : r.uni(0, 15);
    Vec3 disp = {(prevDir.x * std::cos(turn) - prevDir.z * std::sin(turn)) * speed * dt, prevDir.y * speed * dt,
                 (prevDir.x * std::sin(turn) + prevDir.z * std::cos(turn)) * speed * dt};
    if (r.chance(5)) disp = rvec(r, 1);
    if (r.chance(3)) mom = {r.chance(50) ? 0.001f : -0.001f, 0.0f, 0.0f};
    put(c.travcfg + 0x1cc0, cfg);
    put(c.actor + 0x20, fwd);
    const Vec3 got = SprintMomentum(mom, disp, fwd, dt, cfg);

    c.run[0x241] = 1, c.run[0x144] = 0;
    put(c.run + 0x24c, mom);
    o_momentum(c.run, &disp, dt);
    uint8_t want[12];
    std::memcpy(want, c.run + 0x24c, 12);
    k.eq_bytes({want, 12}, {reinterpret_cast<const uint8_t*>(&got), 12}, "0x130a240 momentum", i);

    put(c.run + 0x24c, mom);
    site::Ctx in = site::fresh(), out;
    in.gpr[site::RDI] = (uint64_t)c.run;
    in.gpr[site::RBP] = (uint64_t)site::scratch(0x400);
    in.gpr[site::R12] = 0;
    std::memcpy(site::scratch(0x60), &disp, 12);
    for (float& f : in.xmm[9]) f = __builtin_bit_cast(float, 0x7fffffffu);
    in.xmm[11][0] = dt, in.xmm[12][0] = 1.0f;
    site::run(o.exe.base + 0x1309455, in, out);
    std::memcpy(want, c.run + 0x24c, 12);
    k.eq_bytes({want, 12}, {reinterpret_cast<const uint8_t*>(&got), 12}, "0x1309455 momentum", i);
    const float len = Len(got), was = Len(mom);
    n_zero += len == 0.0f, n_build += len > was, n_decay += len < was && len > 0.0f;
  }
  std::fprintf(stderr, "sprint momentum: %d cases, %d building, %d decaying, %d zero\n", n, n_build, n_decay, n_zero);
  return k.report();
}
