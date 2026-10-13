// Oracle test of BotStateHitReactGame (port/bot/hit_react.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - 0x843cf0 (OnEnter, with the base's 0x32ffac0), 0x843fe0 (vf28, with 0x33003a0), 0x32e9220 (the markers), 0x843960 (vf31), 0x3300690 (Update,
//    with 0x32e8ec0), 0x8441b0 (vf12, with 0x3300e00), 0x843bb0 (the abort event's handler), 0x843c20 (vf7, with 0x32ff8a0) on random states, params,
//    instances and callee answers; values at every threshold are drawn often.
//  - The engine callees are stubs answering from the case, the same answers for both sides, logging their calls. The exe's own run: 0xfdd410 (the
//    WAMTarget's bit), vf28 and vf31 inside OnEnter and vf21 0x843ef0 inside Update (through the fake vtable), 0x33003a0, 0x32e9220, 0x32e8ec0,
//    0x3300e00, 0x32ff8a0, 0x336d100, RotateVector 0x31297d0.
//  - Compared: the logs, and every byte of the state, the mover, the mover manager, the WAMTarget and the anim instance; a NaN is compared as "a NaN".
//  - Not covered: vf26 0x32e8b20 (a stub that leaves the instance and its markers in the state), the Update of a state with +0xb4 above 0 and no
//    instance (the exe reads the null instance), a null mover manager in vf31 (read unchecked).
// Needs the game files. Usage: bot_hitreact_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
  // A float of every kind a comparison can meet: the functions' own thresholds among them.
  float any(float lo, float hi) {
    static const float kSpecial[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e30f, 0.01f, 20.0f, -20.0f, 4.0f, 0.05f, 1e-45f, 0.5f, 0.25f, 2.0f, 3e-8f, 4e-8f};
    const uint64_t k = next() % 16;
    if (k == 0) return std::nanf("");
    if (k < 5) return kSpecial[next() % (sizeof kSpecial / sizeof kSpecial[0])];
    return range(lo, hi);
  }
};

enum Id : uint32_t {
  kNote = 1, kAbortLookup, kAbortReg, kSpeed, kSetFloat, kTag, kTurn, kTurnByTag, kStartAt, kSetTime, kEventOf, kMarker, kRootBetween, kAddArc, kHitPause,
  kPauseShare, kEventTime, kRequest, kRootAll, kLiftFeet, kArcStep, kFaceTarget, kFace, kMove, kSetSpeed, kNow, kBreakout, kClipOver, kBad, kResult,
};
using W = bot::HitReactEnv;
constexpr int32_t kLive = 0x1234;

// What a run may write: one block, so a case is saved, restored and compared whole.
struct Mut {
  alignas(16) uint8_t st[0x100], mover[0x780], manager[0xdb0], target[0x120], inst[0x410];
};
struct Ctx {
  std::vector<uint8_t> log[2];
  int rootCalls[2] = {}, requests[2] = {};
  Mut m;
  alignas(16) uint8_t owner[0x100] = {}, actor[0x100] = {}, cache[0x140] = {}, anim[0x600] = {}, xf[0x90] = {}, params[0x100] = {};
  alignas(16) uint8_t obj[0x100] = {}, hitReact[0x40] = {}, damagerActor[0x40] = {}, vt[0x280] = {}, comp[0x40] = {}, arcObj[0x40] = {}, event[0x20] = {};
  const void* breakoutVt[1] = {};
  bool hasTarget = true, hasSm = true, hasInst = true, hasMover = true, hasAnim = true, hasEvent = true, has78 = true, has130 = true, hasD8 = true;
  bool paused = false, arcWanted = false, hasArc = false, faceWrites = false, breakout = false, clipOver = false;
  uint32_t smId = 0, tagValue = 0, arcHandle = 0, pauseHandle = 0;
  int32_t requestHandle[3] = {}, playing = 0;
  float pos[3] = {}, speed = 0, eventOf[4] = {}, markers[4] = {}, reqMarkers[4] = {}, root[2][3] = {}, rootAll[3] = {}, eventTime = 0, arcDelta[3] = {};
  float faceTarget[3] = {}, faced[3] = {};
  double now = 0, clock = 0;
  uint64_t base0 = 0;
} c;
uint32_t canon(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return (b & 0x7f800000u) == 0x7f800000u && (b & 0x7fffffu) ? 0x7fc00000u : b;
}
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void valf(int who, float v) { val(who, canon(v)); }
void vec(int who, const float* v) { valf(who, v[0]), valf(who, v[1]), valf(who, v[2]); }
uint32_t BotId() { return ((get<uint16_t>(c.actor + 8) & 0x7ffu) << 20) | (get<uint32_t>(c.actor + 0xc) & 0xfffffu); }
bool Resolves(uint64_t handle) { return (handle & 1) != 0; }               // the rule of 0x34d2d20's stub
uint32_t IdOf(uint64_t handle) { return uint32_t(handle >> 3) ^ 0x5a5au; }  // the rule of 0x34d2e50's stub
int EventIndex(uint32_t event) {
  switch (event) {
    case bot::kEventAllowEarlyTransition: case bot::kEventScaleTranslationOn: return 0;
    case bot::kEventAnimReReact: case bot::kEventScaleTranslationOff: return 1;
    case bot::kEventScaleToDistanceEnd: case bot::kEventScaleRotationOn: return 2;
    case bot::kEventReactBreakout: case bot::kEventScaleRotationOff: return 3;
  }
  std::fprintf(stderr, "an unknown event asked: %08x\n", event), std::abort();
}

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
void b_note(int w, uint32_t what, uint32_t arg) { val(w, uint32_t(kNote)), val(w, what), val(w, arg); }
void b_id(int w, uint32_t id) { val(w, id); }
void b_float(int w, uint32_t id, float v) { val(w, id), valf(w, v); }
bool b_abortLookup(int w, uint32_t event) { return val(w, uint32_t(kAbortLookup)), val(w, event), c.hasEvent; }
void b_abortReg(int w, uint32_t handler, uint64_t a, uint32_t b, uint32_t id) { val(w, uint32_t(kAbortReg)), val(w, handler), val(w, a), val(w, b), val(w, id); }
void b_setFloat(int w, uint32_t tag, float v) { val(w, uint32_t(kSetFloat)), val(w, tag), valf(w, v); }
uint32_t b_tag(int w, uint32_t tag) { return val(w, uint32_t(kTag)), val(w, tag), c.tagValue; }
uint8_t* b_instance(int32_t handle) { return c.hasInst && handle == kLive ? c.m.inst : nullptr; }
void b_turn(int w, const float* dir, bool inst) { val(w, uint32_t(kTurn)), vec(w, dir), val(w, uint8_t(inst)); }
void b_turnByTag(int w, const float* dir, uint32_t tag, uint32_t zero) { val(w, uint32_t(kTurnByTag)), vec(w, dir), val(w, tag), val(w, zero); }
void b_startAt(int w, bool inst, float from, float t, uint32_t zero) { val(w, uint32_t(kStartAt)), val(w, uint8_t(inst)), valf(w, from), valf(w, t), val(w, zero); }
float b_eventOf(int w, bool inst, uint32_t event) { return val(w, uint32_t(kEventOf)), val(w, uint8_t(inst)), val(w, event), c.eventOf[EventIndex(event)]; }
float b_marker(int w, uint32_t event) { return val(w, uint32_t(kMarker)), val(w, event), c.markers[EventIndex(event)]; }
void b_rootBetween(int w, bool inst, float t0, float t1, float* out) {
  val(w, uint32_t(kRootBetween)), val(w, uint8_t(inst)), valf(w, t0), valf(w, t1);
  std::memcpy(out, c.root[c.rootCalls[w]++ & 1], 12);
}
uint32_t b_addArc(int w, int32_t handle, float xz, float y, float rate, uint8_t flag) {
  return val(w, uint32_t(kAddArc)), val(w, handle), valf(w, xz), valf(w, y), valf(w, rate), val(w, flag), c.arcHandle;
}
uint32_t b_hitPause(int w, float time, const float* shake, uint8_t flag) { return val(w, uint32_t(kHitPause)), valf(w, time), vec(w, shake), val(w, flag), c.pauseHandle; }
void b_pauseShare(int w, uint32_t id, bool damager) { val(w, uint32_t(kPauseShare)), val(w, id), val(w, uint8_t(damager)); }
float b_eventTime(int w, uint32_t event) { return val(w, uint32_t(kEventTime)), val(w, event), c.eventTime; }
void b_request(int w, uint8_t* st, uint32_t cls, uint8_t one, float blend) {
  val(w, uint32_t(kRequest)), val(w, cls), val(w, one), valf(w, blend);
  const int32_t h = c.requestHandle[c.requests[w]++ % 3];
  put<int32_t>(st + bot::kHrAnim, h);
  if (b_instance(h)) std::memcpy(st + bot::kHrScaleOn, c.reqMarkers, 16);
}
void b_rootAll(int w, float a, float* out) { val(w, uint32_t(kRootAll)), valf(w, a), std::memcpy(out, c.rootAll, 12); }
void b_liftFeet(int w, const float* v, uint32_t zero, float q, uint8_t a, uint8_t b) { val(w, uint32_t(kLiftFeet)), vec(w, v), val(w, zero), valf(w, q), val(w, a), val(w, b); }
void b_arcStep(int w, int32_t handle, float* delta) { val(w, uint32_t(kArcStep)), val(w, handle), vec(w, delta), std::memcpy(delta, c.arcDelta, 12); }
void b_faceTarget(int w, const float* facing, uint64_t a, uint8_t kind, float* out) {
  val(w, uint32_t(kFaceTarget)), vec(w, facing), val(w, a), val(w, kind), std::memcpy(out, c.faceTarget, 12);
}
void b_face(int w, float* facing, const float* target, float rate, float on, float off, uint8_t a, uint8_t b, uint8_t d) {
  val(w, uint32_t(kFace)), vec(w, facing), vec(w, target), valf(w, rate), valf(w, on), valf(w, off), val(w, a), val(w, b), val(w, d);
  if (c.faceWrites) std::memcpy(facing, c.faced, 12);
}
void b_move(int w, const float* delta, const float* facing, float dt, uint8_t flag) { val(w, uint32_t(kMove)), vec(w, delta), vec(w, facing), valf(w, dt), val(w, flag); }

// ---- the original's stubs ----
MSABI uint8_t* s_handle(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.m.st + bot::kHrArc) return c.hasArc ? c.arcObj : nullptr;
  std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
}
MSABI uint8_t* s_find(const uint8_t*, const uint8_t* key) {  // 0x29bd860 / 0x29bea20
  switch (uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)) {
    case 0xadf08f0: return c.hitReact;
    case 0xb2173d0: return c.hasTarget ? c.m.target : nullptr;
    case 0xc1e8aa0: return c.comp;
  }
  std::fprintf(stderr, "a component of an unknown class asked\n"), std::abort();
}
MSABI uint32_t s_reactKind(void*) { return 0x77; }
MSABI void s_reactBegin(void*, uint32_t kind, uint8_t one) { b_note(1, W::kReactBegin, kind == 0x77 && one == 1 ? 0 : 1); }
MSABI uint32_t* s_damagerId(const uint8_t* h, uint32_t* out) { return *out = IdOf(get<uint64_t>(h)), out; }
MSABI void s_reactDamager(void*, uint32_t id) { b_note(1, W::kReactDamager, id); }
MSABI void s_baseEnter(void*, void*) { b_note(1, W::kBaseEnter, 0); }
MSABI void s_refused(void*, void*, void*, void*) { b_note(1, W::kAbortRefused, 0); }
MSABI const uint8_t* s_event(void*, uint32_t event) { return b_abortLookup(1, event) ? c.event : nullptr; }
MSABI uint8_t* s_machine(void*) { return c.hasSm ? c.owner : nullptr; }
MSABI void s_abortReg(void*, void*, const uint64_t* d, uint32_t id) { b_abortReg(1, uint32_t(d[0] - c.base0), d[1], uint32_t(d[2]), id); }
MSABI const uint8_t* s_resolve(const uint8_t* h) { return Resolves(get<uint64_t>(h)) ? c.damagerActor : nullptr; }
MSABI void s_attacker(void*, void*) { b_note(1, W::kAttacker, 0); }
MSABI float s_speed(void*) { return b_id(1, kSpeed), c.speed; }
MSABI void s_dirTags(void*, void*, void*) { b_note(1, W::kDirTags, 0); }
MSABI void s_setFloat(void*, uint32_t tag, float v) { b_setFloat(1, tag, v); }
MSABI uint32_t s_tag(void*, uint32_t tag) { return b_tag(1, tag); }
MSABI uint8_t* s_instance(void*, int32_t handle) { return b_instance(handle); }
MSABI void s_turn(void*, const float* dir, const uint8_t* inst) { b_turn(1, dir, inst != nullptr); }
MSABI void s_turnByTag(void*, const float* dir, uint32_t tag, uint32_t zero) { b_turnByTag(1, dir, tag, zero); }
MSABI void s_startAt(void*, const uint8_t* inst, float from, float t, uint32_t zero) { b_startAt(1, inst != nullptr, from, t, zero); }
MSABI void s_setTime(void*, float t, int) { b_float(1, kSetTime, t); }
MSABI float s_eventOf(void*, const uint8_t* inst, uint32_t event) { return b_eventOf(1, inst != nullptr, event); }
MSABI void* s_markerBegin(void* ctx, void*, const uint8_t* inst, float from, float to) {
  if (!inst || canon(from) != 0 || to != 1e30f) b_id(1, kBad);
  return ctx;
}
MSABI float s_marker(void*, uint32_t event) { return b_marker(1, event); }
MSABI void s_rootBetween(void*, const uint8_t* inst, uint8_t* out, float t0, float t1) { b_rootBetween(1, inst != nullptr, t0, t1, reinterpret_cast<float*>(out + 0x14)); }
MSABI void s_animSettle(void*, int) { b_note(1, W::kAnimSettle, 0); }
MSABI const float* s_position(void*) { return c.pos; }
MSABI void s_obj130(void*, int) { b_note(1, W::kObj130, 0); }
MSABI uint8_t s_arcWanted(void*, const uint8_t* inst) { return c.arcWanted && inst; }
MSABI uint8_t* s_add(void*, const uint8_t* key, const uint8_t* arg) {  // 0x28a42c0
  if (uint32_t(reinterpret_cast<uint64_t>(key) - c.base0) != 0xc204020) std::fprintf(stderr, "a component of an unknown class added\n"), std::abort();
  put<uint32_t>(c.comp + 0x1c, b_addArc(1, get<int32_t>(arg), get<float>(arg + 4), get<float>(arg + 8), get<float>(arg + 0xc), arg[0x10]));
  return c.comp;
}
MSABI uint32_t* s_hitPause(uint32_t* out, void*, float time, const float* shake, uint8_t flag) { return *out = b_hitPause(1, time, shake, flag), out; }
MSABI uint32_t* s_machineId(void*, uint32_t*) { return &c.smId; }
MSABI void* s_message(void*, uint32_t hash) { return b_note(1, W::kStartEvent, hash == 0xe95628ac ? 0 : 1), nullptr; }
MSABI void s_pauseShare(const uint8_t* damager, uint32_t id) { b_pauseShare(1, id, damager != nullptr); }
MSABI uint8_t s_paused(void*) { return c.paused; }
MSABI float s_eventTime(void*, uint32_t event, int) { return b_eventTime(1, event); }
MSABI int32_t* s_playing(void*, int32_t* out) { return *out = c.playing, out; }
MSABI void s_breakoutSetup(void*, const uint8_t* inst) { b_note(1, W::kBreakoutSetup, inst != nullptr); }
MSABI void s_rootAll(void*, uint8_t* out, float a) { b_rootAll(1, a, reinterpret_cast<float*>(out + 0x14)); }
MSABI void s_managerTouch(void*, int one) { b_note(1, W::kManagerTouch, one == 1 ? 0 : 1); }
MSABI void s_liftFeet(void*, const float* v, uint32_t zero, float q, uint8_t a, uint8_t b) { b_liftFeet(1, v, zero, q, a, b); }
MSABI void s_arcStep(void*, float* delta, const int32_t* handle) { b_arcStep(1, *handle, delta); }
MSABI float* s_faceTarget(const uint8_t* ctx, float* out, void*, const float* facing) { return b_faceTarget(1, facing, get<uint64_t>(ctx), ctx[8], out), out; }
MSABI void s_face(void*, float* facing, const uint8_t* s) {
  b_face(1, facing, reinterpret_cast<const float*>(s), get<float>(s + 0xc), get<float>(s + 0x10), get<float>(s + 0x14), s[0x18], s[0x19], s[0x1a]);
}
MSABI void s_move(void*, const float* delta, const float* facing, float dt, uint8_t flag) { b_move(1, delta, facing, dt, flag); }
MSABI void s_setSpeed(void*, float speed) { b_float(1, kSetSpeed, speed); }
MSABI double s_now(void*) { return b_id(1, kNow), c.now; }
MSABI uint8_t s_clipOver(void*) { return b_id(1, kClipOver), c.clipOver; }
MSABI void s_reReact(void*, int) { b_note(1, W::kReReact, 0); }
// The fake vtable's slots.
MSABI void v_level(void*, uint32_t level) { b_note(1, W::kLevel, level); }
MSABI void v_vf11(void*) { b_note(1, W::kMovableVf11, 0); }
MSABI void v_request(uint8_t* st, uint32_t cls, uint8_t one, float blend) { b_request(1, st, cls, one, blend); }
MSABI void v_push(void*) { b_note(1, W::kPush, 0); }
MSABI void v_vf46(void*, int) { b_note(1, W::kMoverVf46, 0); }
MSABI void v_vf71(void*, float v) { b_note(1, W::kVf71, v == -1.0f ? 0 : 1); }
MSABI uint8_t v_breakout(void*) { return b_id(1, kBreakout), c.breakout; }

struct Port final : bot::HitReactEnv {
  void Note(uint32_t what, uint32_t arg) override {
    if ((what == kVf71 && !c.has78) || (what == kObj130 && !c.has130)) return;
    b_note(0, what, arg);
  }
  uint32_t DamagerId(uint64_t handle) override { return IdOf(handle); }
  uint8_t* Target() override { return c.hasTarget ? c.m.target : nullptr; }
  void AbortOn(uint32_t event) override {
    if (b_abortLookup(0, event) && c.hasSm) b_abortReg(0, 0x843bb0, 0, 0, get<uint32_t>(c.m.st + 0x10));
  }
  float Speed() override { return b_id(0, kSpeed), c.speed; }
  bool Anim() override { return c.hasAnim; }
  bool Movable() override { return get<const uint8_t*>(c.cache + 0xe8) != nullptr; }
  void SetFloat(uint32_t tag, float v) override { b_setFloat(0, tag, v); }
  uint32_t Tag(uint32_t tag) override { return b_tag(0, tag); }
  uint8_t* Instance(int32_t handle) override { return b_instance(handle); }
  void Turn(const float* dir, const uint8_t* inst) override { b_turn(0, dir, inst != nullptr); }
  void TurnByTag(const float* dir, uint32_t tag) override { b_turnByTag(0, dir, tag, 0); }
  void StartAt(const uint8_t* inst, float t) override { b_startAt(0, inst != nullptr, 0.0f, t, 0), b_float(0, kSetTime, t); }
  float EventOf(const uint8_t* inst, uint32_t event) override { return b_eventOf(0, inst != nullptr, event); }
  float Marker(const uint8_t*, uint32_t event) override { return b_marker(0, event); }
  void RootBetween(const uint8_t* inst, float t0, float t1, float* out) override { b_rootBetween(0, inst != nullptr, t0, t1, out); }
  const uint8_t* Transform() override { return get<const uint8_t*>(c.actor); }
  uint8_t* Mover() override { return c.hasMover ? c.m.mover : nullptr; }
  void BotPosition(float* out) override { std::memcpy(out, c.pos, 12); }
  bool ArcWanted(const uint8_t* inst) override { return c.arcWanted && inst; }
  uint32_t AddArc(int32_t handle, float xz, float y, float rate, bool flag) override { return b_addArc(0, handle, xz, y, rate, flag); }
  uint32_t HitPause(float time, const float* shake) override { return b_hitPause(0, time, shake, 0); }
  bool Machine() override { return c.hasSm; }
  void PauseShare(uint64_t damager) override { b_pauseShare(0, BotId(), Resolves(damager)); }
  bool HitPaused() override { return c.paused; }
  float EventTime(uint32_t event) override { return b_eventTime(0, event); }
  void SetTime(float t) override { b_float(0, kSetTime, t); }
  int32_t Playing() override { return c.playing; }
  void Request(uint8_t* st, uint32_t cls, float blend) override { b_request(0, st, cls, 1, blend); }
  uint8_t* Manager() override { return c.m.manager; }
  void RootAll(float* out) override { b_rootAll(0, -1.0f, out); }
  void LiftFeet(const float* v) override { b_liftFeet(0, v, 0, 0.25f, 1, 0); }
  const uint8_t* RootBlock() override { return c.anim + 0x538; }
  bool ArcStep(float* delta) override { return c.hasArc ? (b_arcStep(0, get<int32_t>(c.m.st + bot::kHrAnim), delta), true) : false; }
  void FaceTarget(const float* facing, float* out) override { b_faceTarget(0, facing, 0, 6, out); }
  void Face(float* facing, const float* target, float on, float off) override { b_face(0, facing, target, 100000.0f, on, off, 0, 0, 1); }
  void Move(const float* delta, const float* facing, float dt) override { b_move(0, delta, facing, dt, 1); }
  void SetSpeed(float speed) override { b_float(0, kSetSpeed, speed); }
  double Now() override { return b_id(0, kNow), c.now; }
  bool Breakout() override { return c.hasD8 ? (b_id(0, kBreakout), c.breakout) : false; }
  bool ClipOver() override { return b_id(0, kClipOver), c.clipOver; }
  double Clock() override { return c.clock; }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
// Every NaN in a block's 4-byte slots made the one NaN.
void Canon(uint8_t* p, size_t n) {
  for (size_t off = 0; off + 4 <= n; off += 4) put<uint32_t>(p + off, canon(get<float>(p + off)));
}
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_hitreact_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_hitreact_oracle"};
  Rng r(61);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x29bd7b0, (const void*)&s_handle},     {0x29bd860, (const void*)&s_find},        {0x29bea20, (const void*)&s_find},
      {0x69acb0, (const void*)&s_reactKind},   {0x69cb80, (const void*)&s_reactBegin},   {0x34d2e50, (const void*)&s_damagerId},
      {0x69caf0, (const void*)&s_reactDamager}, {0x32e8060, (const void*)&s_baseEnter},  {0x3c6900, (const void*)&s_refused},
      {0x2a3d8f0, (const void*)&s_event},      {0x36751d0, (const void*)&s_machine},     {0x367ae10, (const void*)&s_abortReg},
      {0x34d2d20, (const void*)&s_resolve},    {0xa27300, (const void*)&s_attacker},     {0x351feb0, (const void*)&s_speed},
      {0x32ceed0, (const void*)&s_dirTags},    {0x28cebc0, (const void*)&s_setFloat},    {0x28f3ac0, (const void*)&s_tag},
      {0x28b6720, (const void*)&s_instance},   {0x32cf790, (const void*)&s_turn},        {0x32cf730, (const void*)&s_turnByTag},
      {0x32564a0, (const void*)&s_startAt},    {0x28ce660, (const void*)&s_setTime},     {0x3257000, (const void*)&s_eventOf},
      {0x3256630, (const void*)&s_markerBegin}, {0x3256e90, (const void*)&s_marker},     {0x28cbdd0, (const void*)&s_rootBetween},
      {0x28cb150, (const void*)&s_animSettle}, {0x378800, (const void*)&s_position},     {0x32cfef0, (const void*)&s_obj130},
      {0x336d760, (const void*)&s_arcWanted},  {0x28a42c0, (const void*)&s_add},         {0x342a450, (const void*)&s_hitPause},
      {0x29ba730, (const void*)&s_machineId},  {0x2a3eea0, (const void*)&s_message},     {0xaf6010, (const void*)&s_pauseShare},
      {0x342a180, (const void*)&s_paused},     {0x3256ed0, (const void*)&s_eventTime},   {0x28d2480, (const void*)&s_playing},
      {0x3b5fd0, (const void*)&s_breakoutSetup}, {0x28cbf10, (const void*)&s_rootAll},   {0x29ba9f0, (const void*)&s_managerTouch},
      {0x350d190, (const void*)&s_liftFeet},   {0x336d540, (const void*)&s_arcStep},     {0x32d6d60, (const void*)&s_faceTarget},
      {0x28c8f30, (const void*)&s_face},       {0x32e85d0, (const void*)&s_move},        {0x3520520, (const void*)&s_setSpeed},
      {0x28a5340, (const void*)&s_now},        {0x32e81e0, (const void*)&s_clipOver},    {0x28cba40, (const void*)&s_reReact}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // The engine's identity transform is written at start-up, not in the file image.
  for (int i = 0; i < 16; ++i) put<float>(o.fn<uint8_t*>(0xa019980) + 4 * i, i % 5 == 0 ? 1.0f : 0.0f);
  auto o_enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x843cf0);
  auto o_start = o.fn<MSABI void (*)(uint8_t*, uint8_t*, uint8_t*, const uint8_t*)>(0x843fe0);
  auto o_ranges = o.fn<MSABI void (*)(uint8_t*)>(0x32e9220);
  auto o_shove = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x843960);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0x3300690);
  auto o_tick = o.fn<MSABI void (*)(uint8_t*, float)>(0x8441b0);
  auto o_abort = o.fn<MSABI void (*)(uint8_t*)>(0x843bb0);
  auto o_over = o.fn<MSABI uint8_t (*)(uint8_t*)>(0x843c20);
  static Port port;
  const std::pair<int, const void*> slots[] = {{10, (const void*)&v_level},        {11, (const void*)&v_vf11},         {21, o.fn<const void*>(0x843ef0)},
                                               {26, (const void*)&v_request},      {28, o.fn<const void*>(0x843fe0)},  {29, (const void*)&v_push},
                                               {31, o.fn<const void*>(0x843960)},  {46, (const void*)&v_vf46},         {71, (const void*)&v_vf71}};
  for (const auto& [slot, fn] : slots) put<const void*>(c.vt + slot * 8, fn);
  put<const void*>(c.obj, c.vt);
  c.breakoutVt[0] = (const void*)&v_breakout;
  put<const void*>(c.obj + 0x48, c.breakoutVt);
  static Mut m0, mO;

  // A state of every kind: the flags' bytes as they are, the floats of every kind.
  const auto randomState = [&] {
    Fill(r, c.m.st, sizeof c.m.st), Fill(r, c.m.mover, sizeof c.m.mover), Fill(r, c.m.manager, sizeof c.m.manager);
    Fill(r, c.m.target, sizeof c.m.target), Fill(r, c.m.inst, sizeof c.m.inst);
    uint8_t* s = c.m.st;
    for (size_t off = 0x64; off < 0x74; off += 4) put<float>(s + off, r.any(0.0f, 3.0f));
    if (r.chance(25)) put<float>(s + bot::kHrScaleOn, -1.0f), put<float>(s + bot::kHrScaleOff, r.chance(80) ? 1e30f : std::nanf(""));
    for (size_t off = 0x84; off < 0x98; off += 4) put<float>(s + off, r.any(-2.0f, 2.0f));
    if (r.chance(15)) put<float>(s + 0x84, r.any(-4e-8f, 4e-8f)), put<float>(s + 0x88, 0.0f), put<float>(s + 0x8c, 0.0f);
    for (size_t off = 0xa4; off < 0xc8; off += 4) put<float>(s + off, r.any(-1.0f, 3.0f));
    for (size_t off : {0x78, 0x9c, 0x9d, 0x9e, 0x9f, 0xa0, 0xa1, 0xa2}) s[off] = uint8_t(r.chance(45) ? 0 : r.chance(80) ? 1 : r.next());
    put<int32_t>(s + bot::kHrPush, r.chance(40) ? 0 : r.chance(50) ? int32_t(r.next() % 5) - 2 : int32_t(r.next()));
    put<float>(s + bot::kHrEnd, r.chance(40) ? 0.0f : r.chance(50) ? (r.chance(50) ? 0.25f : 0.5f) : r.any(-0.5f, 2.0f));
    put<float>(s + bot::kHrBreakout, r.any(-1.0f, 2.0f)), put<float>(s + bot::kHrAbortDelay, r.chance(40) ? 0.0f : r.any(-0.5f, 1.0f));
    put<double>(s + bot::kHrAbortAt, r.chance(30) ? -1.0 : r.chance(20) ? 0.0 : r.chance(15) ? double(std::nanf(""))
                                                   : r.chance(40) ? c.clock : c.clock - double(r.range(-0.5f, 1.0f)));
    put<int32_t>(s + bot::kHrAnim, r.chance(70) ? kLive : r.chance(50) ? 0 : int32_t(r.next()));
    put<double>(s + bot::kHrStart, r.chance(50) ? c.now - double(get<float>(s + bot::kHrEnd)) : c.now - double(r.any(0.0f, 1.0f)));
    put<const void*>(s, c.vt), put<const void*>(s + 8, c.owner), put<const void*>(s + 0x18, c.actor), put<const void*>(s + 0x40, c.cache);
    put<const void*>(c.m.manager, c.vt);
    put<float>(c.m.manager + 0xd98, r.any(-1.0f, 1.0f)), put<float>(c.m.manager + 0xda4, r.chance(50) ? 4.0f : r.any(0.0f, 5.0f));
    uint8_t* inst = c.m.inst;
    put<float>(inst + 0x3f4, r.any(0.0f, 1.0f)), put<float>(inst + 0x400, r.any(0.1f, 3.0f)), put<float>(inst + 0x404, r.any(0.0f, 2.0f));
    // The clip's time at a threshold: the scale window's ends, the early transition's and the re-react's times.
    const float t = get<float>(inst + 0x400) * get<float>(inst + 0x3f4);
    for (size_t off : {size_t(bot::kHrScaleOn), size_t(bot::kHrScaleOff), size_t(bot::kHrEarly), size_t(bot::kHrReReact)})
      if (r.chance(12)) put<float>(s + off, t);
    if (r.chance(10)) put<float>(s + bot::kHrScaleOff, get<float>(inst + 0x400));
    for (size_t off : {size_t(bot::kHrEarly), size_t(bot::kHrReReact)})
      if (r.chance(15)) put<float>(s + off, -1.0f);
    c.hasMover = r.chance(88);
    put<const void*>(c.cache + 0xf8, c.hasMover ? c.m.mover : nullptr);
    m0 = c.m;
  };
  const auto reset = [&] { c.log[0].clear(), c.log[1].clear(), c.rootCalls[0] = c.rootCalls[1] = 0, c.requests[0] = c.requests[1] = 0; };
  const auto same = [&](const char* what, int i) {
    Mut a = c.m, b = mO;
    Canon(reinterpret_cast<uint8_t*>(&a), sizeof a), Canon(reinterpret_cast<uint8_t*>(&b), sizeof b);
    k.eq_bytes({a.st, sizeof a.st}, {b.st, sizeof b.st}, what, i);
    k.eq_bytes({a.mover, sizeof a.mover}, {b.mover, sizeof b.mover}, what, i);
    k.eq_bytes({a.manager, sizeof a.manager}, {b.manager, sizeof b.manager}, what, i);
    k.eq_bytes({a.target, sizeof a.target}, {b.target, sizeof b.target}, what, i);
    k.eq_bytes({a.inst, sizeof a.inst}, {b.inst, sizeof b.inst}, what, i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, what, i);
  };
  // One function on the case's state: the original, the state put back, the port.
  const auto run = [&](const char* what, int i, auto&& original, auto&& ported) {
    reset();
    original();
    mO = c.m, c.m = m0;
    ported();
    same(what, i);
  };
  // The Update of a state without an instance: the exe reads the instance unchecked when +0xb4 is above 0.
  const auto noTailWithoutInstance = [&] {
    if (!b_instance(get<int32_t>(c.m.st + bot::kHrAnim)) && get<float>(c.m.st + bot::kHrTail) > 0.0f)
      put<float>(c.m.st + bot::kHrTail, r.chance(50) ? 0.0f : -1.0f), m0 = c.m;
  };
  uint64_t boundary[11] = {}, boundaryOver[11] = {};
  for (int i = 0; i < n; ++i) {
    // ---- the case's world ----
    Fill(r, c.xf, sizeof c.xf), Fill(r, c.anim, sizeof c.anim);
    for (size_t off = 0; off < 0x40; off += 4) put<float>(c.xf + off, r.chance(4) ? std::nanf("") : r.range(-2.0f, 2.0f));
    for (size_t off = 0x70; off < 0x7c; off += 4) put<float>(c.xf + off, r.any(0.2f, 3.0f));
    put<const void*>(c.actor, r.chance(85) ? c.xf : nullptr);
    put<uint16_t>(c.actor + 8, uint16_t(r.next())), put<uint32_t>(c.actor + 0xc, uint32_t(r.next())), put<uint16_t>(c.actor + 0x88, uint16_t(r.next() % 2));
    for (size_t off = 0x538; off < 0x5b0; off += 4) put<float>(c.anim + off, r.chance(4) ? std::nanf("") : r.chance(15) ? 0.0f : r.range(-1.0f, 1.0f));
    c.hasTarget = r.chance(85), c.hasSm = r.chance(85), c.hasInst = r.chance(88), c.hasAnim = true, c.hasEvent = r.chance(80), c.has78 = r.chance(70);
    c.has130 = r.chance(70), c.hasD8 = r.chance(80), c.paused = r.chance(20), c.arcWanted = r.chance(70), c.hasArc = r.chance(25), c.faceWrites = r.chance(50);
    c.breakout = r.chance(15), c.clipOver = r.chance(30);
    put<const void*>(c.cache + 0x50, c.anim), put<const void*>(c.cache + 0x98, c.m.manager), put<const void*>(c.cache + 0xe8, r.chance(88) ? c.obj : nullptr);
    put<const void*>(c.cache + 0x78, c.has78 ? c.obj : nullptr), put<const void*>(c.cache + 0x130, c.has130 ? c.obj : nullptr);
    put<const void*>(c.cache + 0xd8, c.hasD8 ? c.obj : nullptr);
    c.smId = uint32_t(r.next()), c.tagValue = uint32_t(r.next()), c.arcHandle = uint32_t(r.next()), c.pauseHandle = uint32_t(r.next());
    for (int32_t& h : c.requestHandle) h = r.chance(55) ? kLive : r.chance(60) ? 0 : int32_t(r.next());
    c.playing = r.chance(75) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.pos[0] = r.range(-50.0f, 50.0f), c.pos[1] = r.range(-5.0f, 50.0f), c.pos[2] = r.range(-50.0f, 50.0f);
    c.speed = r.any(0.5f, 1.5f), c.eventTime = r.any(-0.5f, 2.0f);
    for (float& v : c.eventOf) v = r.chance(35) ? -1.0f : r.any(0.0f, 3.0f);
    for (float& v : c.markers) v = r.chance(35) ? -1.0f : r.any(0.0f, 3.0f);
    for (float& v : c.reqMarkers) v = r.any(0.0f, 3.0f);
    for (auto& v : c.root)
      for (float& x : v) x = r.chance(20) ? 0.0f : r.any(-3.0f, 3.0f);
    for (float* v : {c.rootAll, c.arcDelta, c.faceTarget, c.faced})
      for (int j = 0; j < 3; ++j) v[j] = r.chance(20) ? 0.0f : r.any(-3.0f, 3.0f);
    c.now = double(int(r.range(1.0f, 1000.0f))), c.clock = double(r.range(1.0f, 1000.0f));
    put<double>(o.fn<uint8_t*>(0xc10e6e0), c.clock);
    const float dt = r.chance(70) ? 1.0f / 60.0f : r.any(0.0f, 0.05f);

    // ---- the params ----
    Fill(r, c.params, sizeof c.params);
    if (r.chance(50)) {
      bot::HitReactParamsInit(c.params);
      put<uint32_t>(c.params + bot::kHpFlags, uint32_t(r.next() & r.next()) & 0xffffu);
    }
    if (r.chance(30)) put<uint32_t>(c.params + bot::kHpFlags, uint32_t(r.next() & r.next() & r.next()));
    for (size_t off = 0x24; off < 0x30; off += 4) put<float>(c.params + off, r.any(-1.0f, 1.0f));
    for (size_t off = 0x58; off < 0x7c; off += 4)
      if (off != bot::kHpFlags) put<float>(c.params + off, r.chance(40) ? 0.0f : r.any(-0.5f, 3.0f));
    put<float>(c.params + bot::kHpScale, r.chance(40) ? 1.0f : r.any(0.0f, 2.0f));
    put<float>(c.params + bot::kHpAbortDelay, r.any(-0.5f, 1.0f));
    put<uint32_t>(c.params + bot::kHpAbortEvent, r.chance(25) ? bot::kEventBase : uint32_t(r.next()));
    c.params[bot::kHpAbort] = uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next());
    put<uint32_t>(c.params + bot::kHpFlags84, uint32_t(r.next() & 3) | (r.chance(20) ? uint32_t(r.next()) : 0u));
    for (size_t off : {size_t(bot::kHpCustomClass), size_t(bot::kHpClass)})
      put<uint32_t>(c.params + off, r.chance(40) ? 0 : r.chance(30) ? bot::kClassReactKnockback : uint32_t(r.next()));

    // ---- 0x843cf0: OnEnter ----
    randomState();
    c.hasAnim = r.chance(92);
    put<const void*>(c.cache + 0x50, c.hasAnim ? c.anim : nullptr);
    if (r.chance(25)) put<float>(c.params + bot::kHpPlayTime, get<float>(c.m.inst + 0x400));
    run("0x843cf0 OnEnter", i, [&] { o_enter(c.m.st, c.params); }, [&] { bot::HitReactEnter(c.m.st, c.params, port); });
    c.hasAnim = true, put<const void*>(c.cache + 0x50, c.anim);

    // ---- 0x843fe0: vf28 ----
    randomState();
    if (r.chance(20)) put<float>(c.m.st + bot::kHrBlend, 0.01f), m0 = c.m;
    run("0x843fe0 vf28", i, [&] { o_start(c.m.st, c.anim, c.obj, c.params); }, [&] { bot::HitReactStart(c.m.st, c.params, port); });

    // ---- 0x32e9220: the markers ----
    randomState();
    run("0x32e9220 markers", i, [&] { o_ranges(c.m.st); }, [&] { bot::HitReactRanges(c.m.st, port); });

    // ---- 0x843960: vf31 ----
    randomState();
    if (r.chance(25)) put<float>(c.m.manager + 0xd98, 0.0f), m0 = c.m;
    run("0x843960 vf31", i, [&] { o_shove(c.m.st, c.params); }, [&] { bot::HitReactShove(c.m.st, port); });

    // ---- 0x3300690: Update ----
    randomState();
    noTailWithoutInstance();
    run("0x3300690 Update", i, [&] { o_update(c.m.st, dt); }, [&] { bot::HitReactUpdate(c.m.st, dt, port); });

    // ---- 0x8441b0: vf12 ----
    randomState();
    run("0x8441b0 vf12", i, [&] { o_tick(c.m.st, dt); }, [&] { bot::HitReactTick(c.m.st, port); });

    // ---- 0x843bb0: the abort event ----
    randomState();
    run("0x843bb0 abort", i, [&] { o_abort(c.m.st); }, [&] { bot::HitReactAbort(c.m.st, port); });

    // ---- 0x843c20: vf7 ----
    randomState();
    // The play time's test is float(now - start) >= end (vsubsd, vcvtsd2ss, vcomiss; jae): cases where the true double difference is end plus or minus a
    // quarter, a half, three quarters, one and two float steps of end (the step below or above end), and end itself. start is a whole number, now is exact.
    if (r.chance(5)) {
      static const int kQuarters[] = {-8, -4, -3, -2, -1, 0, 1, 2, 3, 4, 8};  // in quarters of a float step
      const int bin = int(r.next() % (sizeof kQuarters / sizeof kQuarters[0]));
      const float end = r.range(0.05f, 2.0f);
      const int q = kQuarters[bin];
      const double step = q < 0 ? double(end) - double(std::nextafter(end, 0.0f)) : double(std::nextafter(end, 4.0f)) - double(end);
      const double start = double(int(r.range(1.0f, 500.0f)));
      c.now = start + (double(end) + step * q / 4.0);
      put<double>(c.m.st + bot::kHrStart, start), put<float>(c.m.st + bot::kHrEnd, end);
      c.m.st[bot::kHrOver] = 0, c.m.st[bot::kHrEnded] = 0, c.breakout = false, c.clipOver = false;
      m0 = c.m;
      ++boundary[bin];
      boundaryOver[bin] += float(c.now - start) >= end;
    }
    run("0x843c20 vf7", i, [&] { val(1, uint32_t(kResult)), val(1, uint8_t(o_over(c.m.st) != 0)); },
        [&] { val(0, uint32_t(kResult)), val(0, uint8_t(bot::HitReactOver(c.m.st, port))); });
  }
  std::fprintf(stderr, "%d cases\n", n);
  static const char* const kNames[] = {"-2 steps", "-1 step", "-3/4", "-1/2", "-1/4", "exactly end", "+1/4", "+1/2", "+3/4", "+1 step", "+2 steps"};
  std::fprintf(stderr, "0x843c20 boundary cases (now - start against end), bins of the true difference: ");
  for (size_t b = 0; b < 11; ++b) std::fprintf(stderr, "%s: %llu (%llu over)%s", kNames[b], (unsigned long long)boundary[b], (unsigned long long)boundaryOver[b], b < 10 ? ", " : "\n");
  return k.report();
}
