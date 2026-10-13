// Oracle test of BotStateKnockUp (port/bot/knock_up.cpp): the original functions from Spider-Man2.exe beside the ports.
//  - 0x8484f0 (OnEnter), 0x847f00 (vf28, the plan), 0x8496e0 (the communicator's point), 0x84a6b0 (the phase), 0x849a60 (the motion), 0x8494b0 (the
//    clip's rate), 0x8497e0 (Update) on random states, params, movers and callee answers; values at every threshold are drawn often.
//  - The engine callees are stubs answering from the case, the same answers for both sides, logging their calls. The exe's own run: 0x3676910 (the
//    timed value), 0xfdd410 (the WAMTarget's bit), vf28 inside OnEnter and the motion, 0x8496e0 inside OnEnter and Update, the math (0x31297d0,
//    0x3113b60, 0x3113120, expf).
//  - Compared: the logs, and every byte of the state, the mover, the communicator, the AirCombatMotion, the WAMTarget and the two anim instances; a NaN
//    is compared as "a NaN".
//  - Not covered: 0x3676910's clocks of flag bits 1 and 3, a null communicator in the phase and the motion (the exe reads it unchecked).
// Needs the game files. Usage: bot_knockup_oracle <recordings> <test set> [cases]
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
  // (None is large: ucrtbase's expf, mapped without its kernel32, cannot report an overflow or underflow.)
  float any(float lo, float hi) {
    static const float kSpecial[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.033f, 1e-4f, -1e-4f, 0.4f, 0.5f, 2.0f, 4.0f, 0.1f, 0.25f, 1.01f, 0.2f};
    const uint64_t k = next() % 16;
    if (k == 0) return std::nanf("");
    if (k < 5) return kSpecial[next() % (sizeof kSpecial / sizeof kSpecial[0])];
    return range(lo, hi);
  }
};

enum Id : uint32_t {
  kNote = 1, kAddComm, kSetTag, kRequest, kEventTime, kSetTime, kPauseShare, kClipFacing, kAnimTime, kAnimEnd, kRootBetween, kApplyShader, kPaused,
  kDamagerTime, kRequestLoop, kXorshift, kSetting, kAirStep, kCushion, kSpeed, kMove, kOther, kVelocity, kImpact, kNow, kSetRate,
};
using W = bot::KnockUpEnv;
constexpr int32_t kLive = 0x1234, kLoop = 0x2345;

// What a run may write: one block, so a case is saved, restored and compared whole.
struct Mut {
  alignas(16) uint8_t st[0x170], mover[0x780], comm[0x90], air[0x100], target[0x120], inst[0x410], loopInst[0x410];
};
struct Ctx {
  std::vector<uint8_t> log[2];
  Mut m;
  alignas(16) uint8_t owner[0x100] = {}, actor[0x100] = {}, cache[0x140] = {}, anim[0x600] = {}, xf[0x90] = {}, params[0x90] = {}, modifier[0x80] = {};
  alignas(16) uint8_t obj[0x100] = {}, obj8[0x100] = {}, hitReact[0x40] = {}, base[0x100] = {}, baseObj[0x40] = {}, damagerActor[0x40] = {}, vt[0x280] = {};
  alignas(16) uint8_t comp[0x40] = {}, floatObj[0x60] = {}, classInfo[0x20] = {}, otherObj[0x20] = {};
  bool hasComm = true, hasAir = false, hasModifier = false, hasTarget = true, hasShader = false, hasFloat = false, hasCushion = false, hasHitReact = false;
  bool isHitReact = false, hasBase = false, hasBaseObj = false, hasSm = true, hasDamager = true, hasInst = true, hasMover = true, paused = false;
  bool airStep = false, carrierOk = false;
  uint32_t damagerId = 0, smId = 0, draw = 0, carrier = 0;
  int32_t requestHandle = 0, playing = 0, loopHandle = 0;
  float pos[3] = {}, dpos[3] = {}, eventTimes[2] = {}, clipFacing[3] = {}, animTime = 0, animEnd = 0, rootTravel[3] = {}, damagerTime = 0, setting = 0;
  float airDy = 0, cushioned[3] = {}, speed = 0, vel[3] = {};
  double clockA = 0, clockB = 0, now = 0;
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

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
void b_note(int w, uint32_t what, uint32_t arg) { val(w, uint32_t(kNote)), val(w, what), val(w, arg); }
void b_id(int w, uint32_t id) { val(w, id); }
void b_setTag(int w, uint32_t tag, uint32_t v) { val(w, uint32_t(kSetTag)), val(w, tag), val(w, v); }
int32_t b_request(int w, uint32_t cls, float blend) { return val(w, uint32_t(kRequest)), val(w, cls), valf(w, blend), c.requestHandle; }
float b_eventTime(int w, uint32_t event) { return val(w, uint32_t(kEventTime)), val(w, event), c.eventTimes[event == bot::kEventSyncedAnimImpact ? 0 : 1]; }
void b_float(int w, uint32_t id, float v) { val(w, id), valf(w, v); }
void b_pauseShare(int w, uint32_t id, bool damager) { val(w, uint32_t(kPauseShare)), val(w, id), val(w, uint8_t(damager)); }
uint8_t* b_instance(int32_t handle) { return !c.hasInst ? nullptr : handle == kLive ? c.m.inst : handle == kLoop ? c.m.loopInst : nullptr; }
void b_clipFacing(int w, const float* dir, bool xf, bool inst, uint8_t flag, float f) {
  val(w, uint32_t(kClipFacing)), vec(w, dir), val(w, uint8_t(xf)), val(w, uint8_t(inst)), val(w, flag), valf(w, f);
}
float b_animTime(int w) { return b_id(w, kAnimTime), c.animTime; }
float b_animEnd(int w) { return b_id(w, kAnimEnd), c.animEnd; }
void b_rootBetween(int w, float t0, float t1, float* out) { val(w, uint32_t(kRootBetween)), valf(w, t0), valf(w, t1), std::memcpy(out, c.rootTravel, 12); }
void b_applyShader(int w, uint64_t target, float a, float b, float one) { val(w, uint32_t(kApplyShader)), val(w, target), valf(w, a), valf(w, b), valf(w, one); }
float b_damagerTime(int w) { return b_id(w, kDamagerTime), c.damagerTime; }
int32_t b_requestLoop(int w, uint32_t cls, float blend) { return val(w, uint32_t(kRequestLoop)), val(w, cls), valf(w, blend), c.loopHandle; }
bool b_airStep(int w, float* dy) {
  b_id(w, kAirStep);
  if (c.airStep) *dy = c.airDy;
  return c.airStep;
}
void b_cushion(int w, float* delta, float dt) { val(w, uint32_t(kCushion)), vec(w, delta), valf(w, dt), std::memcpy(delta, c.cushioned, 12); }
void b_move(int w, const float* delta, const float* facing, float dt, uint8_t flag) { val(w, uint32_t(kMove)), vec(w, delta), vec(w, facing), valf(w, dt), val(w, flag); }
const uint8_t* b_other(int w, uint32_t handle) { return val(w, uint32_t(kOther)), val(w, handle), (handle & 1) ? c.otherObj : nullptr; }
void b_impact(int w, bool other, const float* up, const float* v, uint32_t arg) { val(w, uint32_t(kImpact)), val(w, uint8_t(other)), vec(w, up), vec(w, v), val(w, arg); }

// ---- the original's stubs ----
MSABI uint8_t* s_handle(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.m.st + 0x110) return c.hasComm ? c.m.comm : nullptr;
  if (h == c.m.st + 0x114) return c.hasAir ? c.m.air : nullptr;
  if (h == c.obj8 + 0x1c) return c.hasHitReact ? c.hitReact : nullptr;
  if (h == c.base + 0x8c) return c.hasBaseObj ? c.baseObj : nullptr;
  if (h == c.owner + 0xc4) return c.hasSm ? c.comp : nullptr;
  std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
}
MSABI uint8_t* s_find(const uint8_t*, const uint8_t* key) {  // 0x29bd860 / 0x29bea20
  switch (uint32_t(reinterpret_cast<uint64_t>(key) - c.base0)) {
    case 0xb215ce0: return c.hasAir ? c.m.air : nullptr;
    case 0xad93410: return c.hasModifier ? c.modifier : nullptr;
    case 0xb2173d0: return c.hasTarget ? c.m.target : nullptr;
    case 0xae88ed0: return c.hasShader ? c.comp : nullptr;
    case 0xad97e60: return c.hasFloat ? c.floatObj : nullptr;
    case 0xae90720: return c.hasCushion ? c.comp : nullptr;
  }
  std::fprintf(stderr, "a component of an unknown class asked\n"), std::abort();
}
MSABI void s_baseEnter(void*, void*) { b_note(1, W::kBaseEnter, 0); }
MSABI const float* s_position(const uint8_t* actor) { return actor == c.actor ? c.pos : c.dpos; }
MSABI void s_cushionOn(void*) { b_note(1, W::kCushionOn, 0); }
MSABI uint8_t* s_add(void*, const uint8_t* key, const uint8_t* arg) {  // 0x28a42c0
  if (uint32_t(reinterpret_cast<uint64_t>(key) - c.base0) == 0xae3caf0) return b_id(1, kAddComm), c.m.comm;
  b_applyShader(1, get<uint64_t>(arg + 8), get<float>(arg + 0x10), get<float>(arg + 0x14), get<float>(arg + 0x18));
  return c.comp;
}
MSABI void s_targetTags(void*, void*) { b_note(1, W::kTargetTags, 0); }
MSABI void s_setTag(void*, uint32_t tag, uint32_t v) { b_setTag(1, tag, v); }
MSABI float s_eventTime(void*, uint32_t event, int) { return b_eventTime(1, event); }
MSABI void s_setTime(void*, float t, int) { b_float(1, kSetTime, t); }
MSABI int32_t* s_playing(void*, int32_t* out) { return *out = c.playing, out; }
MSABI const uint8_t* s_damager(void*) { return c.hasDamager ? c.damagerActor : nullptr; }
MSABI void s_pauseShare(const uint8_t* damager, uint32_t id) { b_pauseShare(1, id, damager != nullptr); }
MSABI uint8_t* s_instance(void*, int32_t handle) { return b_instance(handle); }
MSABI const float* s_clipFacing(void*, const float* dir, const uint8_t* xf, const uint8_t* inst, uint8_t flag, float f) {
  return b_clipFacing(1, dir, xf == c.xf, inst != nullptr, flag, f), c.clipFacing;
}
MSABI uint8_t s_isA(void*, void*) { return c.isHitReact; }
MSABI uint32_t* s_damagerId(void*, uint32_t* out) { return *out = c.damagerId, out; }
MSABI void s_hitReactDamager(void*, uint32_t id) { b_note(1, W::kHitReactDamager, id); }
MSABI float s_animTime(void*, int) { return b_animTime(1); }
MSABI float s_animEnd(void*, int) { return b_animEnd(1); }
MSABI void s_rootBetween(void*, uint8_t* out, float t0, float t1) { b_rootBetween(1, t0, t1, reinterpret_cast<float*>(out + 0x14)); }
MSABI void s_shaderOff(void*, int) { b_note(1, W::kShaderOff, 0); }
MSABI void* s_self(void* self) { return self; }
MSABI void s_actorFlag(void*, uint32_t v) { b_note(1, W::kActorFlag, v); }
MSABI void s_attacker(void*, void*) { b_note(1, W::kAttacker, 0); }
MSABI const uint8_t* s_moverBase(void*) { return c.hasBase ? c.base : nullptr; }
MSABI void s_moverLimits(void*, float a, float b, float lim) { b_note(1, W::kMoverLimits, (a == -10.0f && b == -10.0f && canon(lim) == 0x41490fdbu) ? 0 : 1); }
MSABI void s_ignoreDamager(void*, void*) { b_note(1, W::kIgnoreDamager, 0); }
MSABI uint32_t* s_machineId(void*, uint32_t*) { return &c.smId; }
MSABI void* s_message(void*, uint32_t hash) { return b_note(1, W::kMessage, hash), nullptr; }
MSABI void* s_landed(void*, uint32_t hash, uint32_t, const uint32_t* ground) { return b_note(1, hash == 0x46ec60fc ? W::kLanded : 0u, *ground), nullptr; }
MSABI uint8_t s_paused(void*) { return c.paused; }
MSABI float s_damagerTime(void*, uint32_t) { return b_damagerTime(1); }
MSABI int32_t* s_requestLoop(void*, int32_t* out, uint32_t cls, uint32_t, float blend, uint64_t) { return *out = b_requestLoop(1, cls, blend), out; }
MSABI uint32_t s_xorshift() { return b_id(1, kXorshift), c.draw; }
MSABI float s_setting(void*, int) { return b_id(1, kSetting), c.setting; }
MSABI uint8_t s_airStep(void*, float* dy) { return b_airStep(1, dy); }
MSABI const float* s_cushion(void*, void*, float dt, float* delta) {
  static float out[3];
  float d[3];
  std::memcpy(d, delta, 12);
  b_cushion(1, d, dt);
  return std::memcpy(out, d, 12), out;
}
MSABI float s_speed(void*) { return b_id(1, kSpeed), c.speed; }
MSABI void s_fast(void*) { b_note(1, W::kFast, 0); }
MSABI void s_slow(void*) { b_note(1, W::kSlow, 0); }
MSABI const uint8_t* s_other(const uint32_t* h) { return b_other(1, *h); }
MSABI uint8_t s_carrierOk(void*) { return c.carrierOk; }
MSABI uint32_t* s_carrier(void*, uint32_t* out) { return *out = c.carrier, out; }
MSABI void s_impact(void*, const uint8_t* other, const float* up, const float* v, uint32_t arg) { b_impact(1, other != nullptr, up, v, arg); }
MSABI double s_now(void*) { return b_id(1, kNow), c.now; }
MSABI void s_setRate(void*, float rate, int) { b_float(1, kSetRate, rate); }
// The fake vtable's slots.
MSABI const uint8_t* v_classInfo(void*) { return c.classInfo; }
MSABI void v_velocity(void*, float* out, int) { b_id(1, kVelocity), std::memcpy(out, c.vel, 12); }
MSABI void v_paused(void*, float dt, uint8_t) { b_float(1, kPaused, dt); }
MSABI void v_move(void*, const float* delta, const float* facing, float dt, uint8_t flag) { b_move(1, delta, facing, dt, flag); }
MSABI void v_request(uint8_t* st, uint32_t cls, uint64_t, float blend) { put<int32_t>(st + bot::kKuAnim, b_request(1, cls, blend)); }
MSABI void v_vf46(void*, int) { b_note(1, W::kMoverVf46, 0); }

struct Port final : bot::KnockUpEnv {
  void Note(uint32_t what, uint32_t arg) override { b_note(0, what, arg); }
  float Clock(uint8_t flags) override { return float((flags & 4) ? c.clockB : c.clockA); }
  void BotPosition(float* out) override { std::memcpy(out, c.pos, 12); }
  const uint8_t* Transform() override { return get<const uint8_t*>(c.actor); }
  uint32_t AirMotionHandle() override { return c.hasAir ? get<uint32_t>(c.m.air + 0x1c) : 0; }
  uint8_t* AirMotion() override { return c.hasAir ? c.m.air : nullptr; }
  const uint8_t* LauncherModifier() override { return c.hasModifier ? c.modifier : nullptr; }
  uint8_t* AddCommunicator() override { return b_id(0, kAddComm), c.m.comm; }
  uint8_t* Communicator() override { return c.hasComm ? c.m.comm : nullptr; }
  uint8_t* Target() override { return c.hasTarget ? c.m.target : nullptr; }
  void SetTag(uint32_t tag, uint32_t v) override { b_setTag(0, tag, v); }
  int32_t Request(uint32_t cls, float blend) override { return b_request(0, cls, blend); }
  float EventTime(uint32_t event) override { return b_eventTime(0, event); }
  void SetTime(float t) override { b_float(0, kSetTime, t); }
  int32_t Playing() override { return c.playing; }
  void PauseShare() override { b_pauseShare(0, BotId(), c.hasDamager); }
  uint8_t* Instance(int32_t handle) override { return b_instance(handle); }
  void ClipFacing(const float* dir, const uint8_t* inst, float* out) override {
    b_clipFacing(0, dir, Transform() != nullptr, inst != nullptr, 1, 0.5f), std::memcpy(out, c.clipFacing, 12);
  }
  bool Movable() override { return get<const uint8_t*>(c.cache + 0xe8) != nullptr; }
  bool HitReact() override { return c.hasHitReact && c.isHitReact; }
  uint32_t DamagerId() override { return c.damagerId; }
  uint8_t* Mover() override { return c.hasMover ? c.m.mover : nullptr; }
  float AnimTime() override { return b_animTime(0); }
  float AnimEnd() override { return b_animEnd(0); }
  void RootBetween(float t0, float t1, float* out) override { b_rootBetween(0, t0, t1, out); }
  bool Shader() override { return c.hasShader; }
  void ApplyShader(uint64_t target, float a, float b) override { b_applyShader(0, target, a, b, 1.0f); }
  bool MoverBase(uint32_t* handle) override { return c.hasBase && c.hasBaseObj ? (*handle = get<uint32_t>(c.baseObj + 0x1c), true) : false; }
  bool Machine() override { return c.hasSm; }
  bool HitPaused() override { return c.paused; }
  void Paused(float dt) override { b_float(0, kPaused, dt); }
  float DamagerTime() override { return b_damagerTime(0); }
  int32_t RequestLoop(uint32_t cls) override { return b_requestLoop(0, cls, -1.0f); }
  uint32_t Xorshift() override { return b_id(0, kXorshift), c.draw; }
  float Setting() override { return b_id(0, kSetting), c.setting; }
  bool Floating() override { return c.hasFloat && c.floatObj[0x48]; }
  bool AirMotionStep(float* dy) override { return c.hasAir && b_airStep(0, dy); }
  const uint8_t* RootBlock() override { return c.anim + 0x538; }
  bool Damager() override { return c.hasDamager; }
  void DamagerPosition(float* out) override { std::memcpy(out, c.dpos, 12); }
  bool Cushion(float* delta, float dt) override { return c.hasCushion ? (b_cushion(0, delta, dt), true) : false; }
  float Speed() override { return b_id(0, kSpeed), c.speed; }
  void Move(const float* delta, const float* facing, float dt, bool flag) override { b_move(0, delta, facing, dt, flag); }
  const uint8_t* Other(uint32_t handle) override { return b_other(0, handle); }
  bool Carrier(uint32_t* handle) override { return c.carrierOk ? (*handle = c.carrier, true) : false; }
  void MoverVelocity(float* out) override { b_id(0, kVelocity), std::memcpy(out, c.vel, 12); }
  void Impact(const uint8_t* other, const float* v, uint32_t arg) override {
    const float up[3] = {0.0f, 1.0f, 0.0f};
    b_impact(0, other != nullptr, up, v, arg);
  }
  double Now() override { return b_id(0, kNow), c.now; }
  void SetRate(float rate) override { b_float(0, kSetRate, rate); }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
// Every NaN in a block's 4-byte slots made the one NaN.
void Canon(uint8_t* p, size_t n) {
  for (size_t off = 0; off + 4 <= n; off += 4) put<uint32_t>(p + off, canon(get<float>(p + off)));
}
uint8_t ValueFlags(Rng& r) { return uint8_t((r.next() & 1) | (r.chance(40) ? 4 : 0)); }
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_knockup_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_knockup_oracle"};
  Rng r(53);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x29bd7b0, (const void*)&s_handle},     {0x29bd860, (const void*)&s_find},          {0x29bea20, (const void*)&s_find},
      {0x32e8060, (const void*)&s_baseEnter},  {0x378800, (const void*)&s_position},       {0xafa480, (const void*)&s_cushionOn},
      {0x28a42c0, (const void*)&s_add},        {0xfde140, (const void*)&s_targetTags},     {0x28ce990, (const void*)&s_setTag},
      {0x3256ed0, (const void*)&s_eventTime},  {0x28ce660, (const void*)&s_setTime},       {0x28d2480, (const void*)&s_playing},
      {0x34d2d20, (const void*)&s_damager},    {0xaf6010, (const void*)&s_pauseShare},     {0x28b6720, (const void*)&s_instance},
      {0x32cf230, (const void*)&s_clipFacing}, {0x29ba530, (const void*)&s_isA},           {0x34d2e50, (const void*)&s_damagerId},
      {0x69caf0, (const void*)&s_hitReactDamager}, {0x28cc750, (const void*)&s_animTime},  {0x28cc330, (const void*)&s_animEnd},
      {0x28cbd60, (const void*)&s_rootBetween}, {0x29ba570, (const void*)&s_shaderOff},    {0x1a94550, (const void*)&s_self},
      {0x1a947c0, (const void*)&s_self},       {0x1a94700, (const void*)&s_self},          {0x1a94570, (const void*)&s_self},
      {0xf6cc40, (const void*)&s_actorFlag},   {0xa27300, (const void*)&s_attacker},       {0x35139d0, (const void*)&s_moverBase},
      {0x3514e50, (const void*)&s_moverLimits}, {0x351f9a0, (const void*)&s_ignoreDamager}, {0x29ba730, (const void*)&s_machineId},
      {0x2a3eea0, (const void*)&s_message},    {0x2a3f080, (const void*)&s_landed},        {0x342a180, (const void*)&s_paused},
      {0xae1dd0, (const void*)&s_damagerTime}, {0x28c7080, (const void*)&s_requestLoop},   {0x307ec20, (const void*)&s_xorshift},
      {0x2daf300, (const void*)&s_setting},    {0xfaa950, (const void*)&s_airStep},        {0xafa230, (const void*)&s_cushion},
      {0x351feb0, (const void*)&s_speed},      {0x3520520, (const void*)&s_fast},          {0x351fd90, (const void*)&s_slow},
      {0x28a8970, (const void*)&s_other},      {0x351f0e0, (const void*)&s_carrierOk},     {0x351f070, (const void*)&s_carrier},
      {0x849190, (const void*)&s_impact},      {0x28a5340, (const void*)&s_now},           {0x28ce590, (const void*)&s_setRate}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x8484f0);
  auto o_plan = o.fn<MSABI void (*)(uint8_t*)>(0x847f00);
  auto o_aim = o.fn<MSABI void (*)(uint8_t*, float)>(0x8496e0);
  auto o_phase = o.fn<MSABI void (*)(uint8_t*)>(0x84a6b0);
  auto o_motion = o.fn<MSABI void (*)(uint8_t*, float)>(0x849a60);
  auto o_rate = o.fn<MSABI void (*)(uint8_t*, float)>(0x8494b0);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0x8497e0);
  static Port port;
  const std::pair<int, const void*> slots[] = {{9, (const void*)&v_classInfo}, {16, (const void*)&v_velocity}, {19, (const void*)&v_paused},
                                               {21, (const void*)&v_move},     {26, (const void*)&v_request},  {28, o.fn<const void*>(0x847f00)},
                                               {46, (const void*)&v_vf46}};
  for (const auto& [slot, fn] : slots) put<const void*>(c.vt + slot * 8, fn);
  for (uint8_t* obj : {c.obj, c.hitReact}) put<const void*>(obj, c.vt);
  put<const void*>(c.cache + 0x50, c.anim), put<const void*>(c.cache + 0x98, c.obj), put<const void*>(c.cache + 0xc0, c.obj);
  static Mut m0, mO;

  // A state of every kind: the phase and its flags as they are, the floats of every kind.
  const auto randomState = [&](bool needMover) {
    Fill(r, c.m.st, sizeof c.m.st), Fill(r, c.m.mover, sizeof c.m.mover), Fill(r, c.m.comm, sizeof c.m.comm), Fill(r, c.m.air, sizeof c.m.air);
    Fill(r, c.m.target, sizeof c.m.target), Fill(r, c.m.inst, sizeof c.m.inst), Fill(r, c.m.loopInst, sizeof c.m.loopInst);
    uint8_t* s = c.m.st;
    for (size_t off = 0xb8; off < 0x100; off += 4) put<float>(s + off, r.any(-3.0f, 3.0f));
    for (size_t off = 0xc4; off < 0xd0; off += 4) put<float>(s + off, r.chance(50) ? 0.0f : r.any(-30.0f, 30.0f));
    if (r.chance(10)) put<float>(s + 0xc4, 0.0f), put<float>(s + 0xc8, r.chance(50) ? 20.0f : -20.0f), put<float>(s + 0xcc, 0.0f);  // |push| at the cap
    if (r.chance(15)) put<float>(s + 0xb8, 0.0f), put<float>(s + 0xbc, r.chance(80) ? 0.0f : std::nanf("")), put<float>(s + 0xc0, 0.0f);
    put<float>(s + 0xe8, r.chance(40) ? 0.0f : r.any(-3.0f, 1.0f));
    put<float>(s + 0xf4, r.chance(40) ? r.any(-1e-4f, 2e-4f) : r.any(-1.0f, 2.0f));
    s[0x100] = uint8_t(r.next() & r.next()), s[0x101] = uint8_t(r.next() & r.next());
    if (r.chance(30)) s[0x100] = uint8_t(r.next());
    put<uint32_t>(s + 0xac, r.chance(40) ? 0 : uint32_t(r.next()));
    put<uint32_t>(s + 0xa8, r.chance(70) ? 0 : uint32_t(r.next()));
    s[0x104] = uint8_t(r.chance(92) ? r.next() % 4 : r.next()), s[0x106] = ValueFlags(r);
    for (size_t off = 0x120; off < 0x16c; off += 4) put<float>(s + off, r.any(-3.0f, 3.0f));
    for (size_t off : {0x124, 0x128}) put<float>(s + off, r.chance(50) ? r.any(0.0f, 0.06f) : r.any(-0.5f, 2.0f));
    put<float>(s + 0x134, r.chance(50) ? 0.0f : r.any(-1.0f, 2.0f));
    put<int32_t>(s + bot::kKuAnim, r.chance(60) ? kLive : r.chance(50) ? 0 : int32_t(r.next()));
    put<int32_t>(s + bot::kKuLoop, r.chance(30) ? kLoop : r.chance(50) ? 0 : int32_t(r.next()));
    put<double>(s + bot::kKuStart, c.now - double(r.any(0.0f, 0.3f)));
    put<const void*>(s, c.vt), put<const void*>(s + 8, c.owner), put<const void*>(s + 0x18, c.actor), put<const void*>(s + 0x40, c.cache);
    c.m.comm[0x4c] = uint8_t(r.chance(90) ? r.next() % 6 : r.next()), c.m.comm[0x62] = ValueFlags(r);
    put<float>(c.m.comm + 0x58, r.any(0.0f, 2.0f));
    put<const void*>(c.m.mover, c.vt);
    for (size_t off : {0x440, 0x6dc}) put<float>(c.m.mover + off, r.any(-0.2f, 0.2f));
    for (uint8_t* inst : {c.m.inst, c.m.loopInst}) {
      put<float>(inst + 0x3f4, r.any(0.0f, 1.0f)), put<float>(inst + 0x400, r.any(0.1f, 3.0f));
      inst[4] = uint8_t(r.chance(60) ? 4 : r.next());
    }
    c.hasMover = needMover || r.chance(90);
    put<const void*>(c.cache + 0xf8, c.hasMover ? c.m.mover : nullptr);
    m0 = c.m;
  };
  const auto reset = [&] { c.log[0].clear(), c.log[1].clear(); };
  const auto same = [&](const char* what, int i) {
    Mut a = c.m, b = mO;
    Canon(reinterpret_cast<uint8_t*>(&a), sizeof a), Canon(reinterpret_cast<uint8_t*>(&b), sizeof b);
    k.eq_bytes({a.st, sizeof a.st}, {b.st, sizeof b.st}, what, i);
    k.eq_bytes({a.mover, sizeof a.mover}, {b.mover, sizeof b.mover}, what, i);
    k.eq_bytes({a.comm, sizeof a.comm}, {b.comm, sizeof b.comm}, what, i);
    k.eq_bytes({a.air, sizeof a.air}, {b.air, sizeof b.air}, what, i);
    k.eq_bytes({a.target, sizeof a.target}, {b.target, sizeof b.target}, what, i);
    k.eq_bytes({a.inst, 2 * sizeof a.inst}, {b.inst, 2 * sizeof b.inst}, what, i);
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
  for (int i = 0; i < n; ++i) {
    // ---- the case's world ----
    Fill(r, c.xf, sizeof c.xf), Fill(r, c.anim, sizeof c.anim), Fill(r, c.modifier, sizeof c.modifier), Fill(r, c.baseObj, sizeof c.baseObj);
    for (size_t off = 0; off < 0x40; off += 4) put<float>(c.xf + off, r.chance(4) ? std::nanf("") : r.range(-2.0f, 2.0f));
    for (size_t off = 0x70; off < 0x7c; off += 4) put<float>(c.xf + off, r.any(0.2f, 3.0f));
    put<const void*>(c.actor, r.chance(85) ? c.xf : nullptr);
    put<uint16_t>(c.actor + 8, uint16_t(r.next())), put<uint32_t>(c.actor + 0xc, uint32_t(r.next())), put<uint16_t>(c.actor + 0x88, uint16_t(r.next() % 2));
    for (size_t off = 0x538; off < 0x5b0; off += 4) put<float>(c.anim + off, r.chance(4) ? std::nanf("") : r.chance(15) ? 0.0f : r.range(-1.0f, 1.0f));
    put<float>(c.modifier + 0x64, r.any(-0.1f, 1.0f));
    c.floatObj[0x48] = uint8_t(r.chance(60) ? 1 : 0);
    c.hasAir = r.chance(40), c.hasModifier = r.chance(25), c.hasTarget = r.chance(85), c.hasShader = r.chance(50), c.hasFloat = r.chance(30);
    c.hasCushion = r.chance(40), c.hasHitReact = r.chance(70), c.isHitReact = r.chance(80), c.hasBase = r.chance(60), c.hasBaseObj = r.chance(60);
    c.hasSm = r.chance(85), c.hasDamager = r.chance(85), c.hasInst = r.chance(85), c.paused = false, c.airStep = r.chance(60), c.carrierOk = r.chance(50);
    put<const void*>(c.cache + 0xe8, r.chance(85) ? c.obj8 : nullptr);
    c.damagerId = uint32_t(r.next()), c.draw = uint32_t(r.next()), c.carrier = uint32_t(r.next());
    c.requestHandle = r.chance(70) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.playing = r.chance(70) ? kLive : r.chance(50) ? 0 : int32_t(r.next());
    c.loopHandle = r.chance(80) ? kLoop : r.chance(50) ? 0 : int32_t(r.next());
    for (float* v : {c.pos, c.dpos, c.clipFacing, c.cushioned}) v[0] = r.range(-50.0f, 50.0f), v[1] = r.range(-5.0f, 50.0f), v[2] = r.range(-50.0f, 50.0f);
    for (float& v : c.eventTimes) v = r.any(-0.5f, 2.0f);
    for (float& v : c.rootTravel) v = r.chance(20) ? 0.0f : r.chance(20) ? r.any(-2e-4f, 2e-4f) : r.any(-3.0f, 3.0f);
    for (float& v : c.vel) v = r.chance(25) ? r.any(-0.6f, 0.6f) : r.any(-6.0f, 6.0f);
    c.animTime = r.any(0.0f, 2.0f), c.animEnd = r.any(0.5f, 3.0f), c.damagerTime = r.any(-0.5f, 1.0f), c.setting = r.any(0.0f, 1.0f);
    c.airDy = r.any(-0.3f, 0.3f), c.speed = r.chance(30) ? 1.01f : r.any(0.5f, 1.5f);
    c.clockA = r.range(0.0f, 1000.0f), c.clockB = r.range(0.0f, 1000.0f), c.now = r.range(1.0f, 1000.0f);
    put<double>(o.fn<uint8_t*>(0xc10e6e0), c.clockA), put<double>(o.fn<uint8_t*>(0xc10e6f8), c.clockB);
    float dt = r.chance(70) ? 1.0f / 60.0f : r.any(0.0f, 0.05f);

    // ---- 0x8484f0: OnEnter ----
    alignas(16) uint8_t pO[0x90];
    Fill(r, c.params, sizeof c.params);
    if (r.chance(50)) {
      bot::KnockUpParamsInit(pO), std::memcpy(c.params, pO, bot::kKnockUpParamsSize);
      c.params[bot::kKpFlags] = uint8_t(r.next() & r.next()), c.params[bot::kKpFlagsB] = uint8_t(r.next() & r.next());
    }
    for (size_t off = 0x40; off < 0x88; off += 4) put<float>(c.params + off, r.any(-3.0f, 3.0f));
    if (r.chance(30)) put<float>(c.params + 0x40, 0.0f), put<float>(c.params + 0x44, r.chance(80) ? 0.0f : std::nanf("")), put<float>(c.params + 0x48, 0.0f);
    put<float>(c.params + bot::kKpPeak, r.any(0.0f, 4.0f)), put<float>(c.params + bot::kKpTimeToPeak, r.any(0.0f, 1.0f));
    put<float>(c.params + bot::kKpRisen, r.chance(40) ? get<float>(c.params + bot::kKpPeak) : r.any(-0.5f, 3.0f));
    put<float>(c.params + bot::kKpTravel, r.chance(30) ? -1.0f : r.any(0.0f, 3.0f));
    put<float>(c.params + bot::kKpDrag, r.chance(50) ? 0.0f : r.any(-3.0f, 0.5f));
    put<uint32_t>(c.params + 0x30, r.chance(60) ? 0 : uint32_t(r.next()));
    randomState((c.params[bot::kKpFlagsB] & 4) != 0);
    c.hasComm = r.chance(90);
    run("0x8484f0 OnEnter", i, [&] { o_enter(c.m.st, c.params); }, [&] { bot::KnockUpEnter(c.m.st, c.params, port); });

    // ---- 0x847f00: vf28 ----
    randomState(false);
    run("0x847f00 vf28", i, [&] { o_plan(c.m.st); }, [&] { bot::KnockUpPlan(c.m.st, port); });

    // ---- 0x8496e0 ----
    randomState(false);
    run("0x8496e0 point", i, [&] { o_aim(c.m.st, 0.0f); }, [&] { bot::KnockUpAim(c.m.st, port); });

    // ---- 0x84a6b0: the phase ----
    c.hasComm = true;
    randomState(false);
    run("0x84a6b0 phase", i, [&] { o_phase(c.m.st); }, [&] { bot::KnockUpPhase(c.m.st, port); });

    // ---- 0x849a60: the motion; the times left around the frame's ----
    randomState(false);
    if (r.chance(30)) put<float>(c.m.st + bot::kKuUpLeft, dt), put<float>(c.m.st + bot::kKuPullLeft, dt), m0 = c.m;
    if (r.chance(20)) put<float>(c.m.comm + 0x58, get<float>(c.m.st + bot::kKuUpLeft)), m0 = c.m;
    run("0x849a60 motion", i, [&] { o_motion(c.m.st, dt); }, [&] { bot::KnockUpMotion(c.m.st, dt, port); });

    // ---- 0x8494b0: the rate ----
    randomState(false);
    if (r.chance(30)) put<float>(c.m.st + (r.chance(50) ? bot::kKuUpLeft : bot::kKuDownLeft), dt), m0 = c.m;
    if (r.chance(15)) c.damagerTime = dt;
    run("0x8494b0 rate", i, [&] { o_rate(c.m.st, dt); }, [&] { bot::KnockUpRate(c.m.st, dt, port); });

    // ---- 0x8497e0: Update ----
    randomState(false);
    c.paused = r.chance(20);
    run("0x8497e0 Update", i, [&] { o_update(c.m.st, dt); }, [&] { bot::KnockUpUpdate(c.m.st, dt, port); });
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
