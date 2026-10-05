// Oracle test of HeroAimManagerLocal's update 0x104c100 (port/aimmode/manager.cpp) on random managers, components,
// globals and callee answers. The original runs from Spider-Man2.exe with its helpers 0x10471a0, 0x1047340,
// 0x104b180, 0x1047450, 0x1047780, the config lookup 0x1045390 and 0x10c0f60 real; every other callee is a logging
// stub answering from the case: the handle table 0x29bd7b0, settings 0x3603cd0, selector 0x1069280, actor handle
// 0x29ba730, 0x3362cc0, 0x34711b0, camera queries 0x105e270 / 0x105e100, input 0x29e1050 / 0x29df9b0 / 0x29df5b0 /
// 0x29de910, 0x1138610, 0xfc6450, 0x115bac0, 0xfebb40, HeroButtonCache 0x1056720 / 0x1056b90, events 0x2a3eea0, the
// camera actor 0x28a8970 / 0x29bea20 / 0x29bd860, the cut 0x105bf70, the time scale 0x2db0190, effects 0xf26f00 /
// 0xf27050 / 0xf26f10, 0x29bd730, 0xdf7820 and the lock, macro, action and SyncField virtuals. Compares the call
// logs, the whole manager and the LookCameraMover byte +0x282.
// Needs the game files. Usage: aim_manager_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/aim_manager.h"
#include "oracle.h"

using namespace msm2::aim;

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.0001f, 0.11f, 0.35f, 1e30f, -1e30f, INFINITY, NAN, 1e-41f};
  return k[r.next() % 12];
}
float tiny(Rng& r) { return r.chance(10) ? ext(r) : r.chance(30) ? 0.0f : r.uni(-0.1f, 0.6f); }

enum Call : uint32_t {
  kResolve = 1, kSetting, kSelector, kHandle, kHeld, kFree, kCamActive, kCamIdle, kBinding, kAbove, kPressed, kBand,
  k53, kTarget, kAction, kInputObj, kButton, kConsume, kEvent, kActor, kComp, kCut, kScale, kEffClear, kEffCur,
  kEffStop, kRelease, kEnd, kLockHas, kLockAdd, kLockRel, kMacro, kFlags, kPoll, kSync,
};

constexpr uint32_t kHandleValue = 0x5a5a1234;

struct Ctx {
  std::vector<uint8_t> log[2];
  // answers
  bool inputObj, hasLock, hasSelector, hasMacro, hasCombat, hasAction, camActive, camIdle, hasConfig, hasMap;
  bool bound[3], s53, pressed, hasActor, actorHasComp, hasEffects, hasPerch;
  int32_t quiet;  // -1 none, else +0x48
  uint32_t lockBits, macroBits, actionFlags, setting54, setting[2];
  int32_t selector[3];
  uint32_t selectorCalls[2];
  uint8_t heldAns, freeAns;
  int8_t above[3][2], pressedAns[3], band[3];
  int32_t effCurrent;
  float trigger;
  alignas(16) uint8_t cache[0x340] = {}, lock[0x10] = {}, macro[0x50] = {}, selectorObj[0xa0] = {}, input[0x60] = {},
                      map[0x10] = {}, b8[0x800] = {}, combat[0x10] = {}, action[0x630] = {}, cam[0x200] = {},
                      cfgOwner[0x50] = {}, cfgHost[0x908] = {}, perch[0xfa0] = {}, effects[0x10] = {},
                      target[0x10] = {}, thresholds[0x100] = {}, buttons[0x10] = {}, quietObj[0x50] = {},
                      actor[0x90] = {}, comp[2][0x290] = {};
  AimModeConfig cfg;
  const void* lockVt[0x20] = {};
  const void* macroVt[0x20] = {};
  const void* actionVt[0x80] = {};
  const void* syncVt[0x10] = {};
  AimManager* m[2];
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
int actionIndex(uint32_t a) { return a == 0x514d1888 ? 0 : a == 0xff5f38cd ? 1 : a == 0xcd07a28 ? 2 : -1; }

// ---- the original's callees ----
uint8_t* exeM() { return reinterpret_cast<uint8_t*>(c.m[1]); }
MSABI uint64_t s_resolve(const uint32_t* h) {
  const uint8_t* p = reinterpret_cast<const uint8_t*>(h);
  const uint32_t which = p == exeM() + 0xba78 ? 0 : p == exeM() + 0xba7c ? 1 : 2;
  need(which < 2);
  val(1, kResolve), val(1, which);
  if (which == 0) return c.inputObj ? uint64_t(c.input) : 0;
  return c.quiet < 0 ? 0 : uint64_t(c.quietObj);
}
MSABI uint32_t s_setting(const void*, const int32_t* id) {
  val(1, kSetting), val(1, *id);
  return *id == 0x54 ? c.setting54 : c.setting[*id == 0x53];
}
MSABI int32_t s_selector(const void* s) {
  need(s == c.selectorObj);
  val(1, kSelector);
  return c.selector[c.selectorCalls[1]++ % 3];
}
MSABI uint32_t* s_handle(const void* self, uint32_t* out) {
  need(self == exeM());
  val(1, kHandle);
  *out = kHandleValue;
  return out;
}
MSABI bool s_held(uint32_t h, uint8_t a) { return val(1, kHeld), val(1, h), val(1, a), c.heldAns; }
MSABI bool s_free(uint32_t h) { return val(1, kFree), val(1, h), c.freeAns; }
MSABI bool s_camActive(const void* cm, uint8_t a) { return need(cm == c.cam), val(1, kCamActive), val(1, a), c.camActive; }
MSABI bool s_camIdle(const void* cm, uint8_t a) { return need(cm == c.cam), val(1, kCamIdle), val(1, a), c.camIdle; }
MSABI uint64_t s_binding(const void* map, uint8_t* slot) {
  need(map == c.map);
  uint32_t action;
  std::memcpy(&action, slot + 0x14, 4);
  const int i = actionIndex(action);
  need(i >= 0);
  val(1, kBinding), val(1, action);
  return c.bound[i] ? 0x7000000000ull + uint64_t(i) : 0;
}
int bindingIndex(uint64_t b) {
  need(b >= 0x7000000000ull && b < 0x7000000003ull);
  return int(b - 0x7000000000ull);
}
MSABI bool s_above(const void* map, uint64_t b, const float* thr) {
  need(map == c.map);
  const int i = bindingIndex(b);
  val(1, kAbove), val(1, i), val(1, uint8_t(thr != nullptr));
  if (thr) put_bytes(1, thr, 20);
  return c.above[i][thr != nullptr];
}
MSABI uint64_t s_pressed(const void* map, uint64_t b, const float* thr) {
  need(map == c.map && !thr);
  const int i = bindingIndex(b);
  val(1, kPressed), val(1, i);
  return uint64_t(c.pressedAns[i]) | 0xabcd00ull;
}
MSABI uint64_t s_band(const void* map, uint64_t b, const float* thr) {
  need(map == c.map && !thr);
  const int i = bindingIndex(b);
  val(1, kBand), val(1, i);
  return uint64_t(c.band[i]) | 0xabcd00ull;
}
MSABI bool s_53(const void* b8) { return need(b8 == c.b8), val(1, k53), c.s53; }
MSABI void s_target(const void* t, float a) { need(t == c.target), val(1, kTarget), val(1, a); }
MSABI uint64_t s_action(const void* cb, uint32_t i) {
  need(cb == c.combat);
  val(1, kAction), val(1, i);
  return c.hasAction ? uint64_t(c.action) : 0;
}
MSABI bool s_inputObj(const void* o) { return need(o == c.input), val(1, kInputObj), true; }
MSABI bool s_button(const void* bc, uint32_t action, float w, uint64_t a4, uint8_t a5) {
  need(bc == c.buttons);
  val(1, kButton), val(1, action), val(1, w), val(1, a4), val(1, a5);
  return c.pressed;
}
MSABI void s_consume(const void* bc, uint32_t action, float w, uint32_t skip, uint8_t a5) {
  need(bc == c.buttons);
  val(1, kConsume), val(1, action), val(1, w), val(1, skip), val(1, a5);
}
MSABI void s_event(const void* sys, uint32_t hash, uint32_t h, const uint32_t* ph, uint32_t a5, uint8_t a6,
                   uint64_t a7, uint32_t a8, uint8_t a9, float a10, float a11, uint64_t a12, uint64_t a13) {
  need(uint64_t(sys) == ts::Oracle::get().exe.base + 0xbb51c20);
  need(a5 == 1 && a6 == 0 && a7 == 0 && a8 == 0 && a9 == 0 && a10 == 0.0f && a11 == 0.0f && a12 == 0 && a13 == 0);
  val(1, kEvent), val(1, hash), val(1, h), val(1, *ph);
}
MSABI uint64_t s_actor(const uint32_t* h) {
  val(1, kActor), val(1, *h);
  return c.hasActor ? uint64_t(c.actor) : 0;
}
MSABI uint64_t s_compA(const uint8_t* p, const void* cls) {
  need(p == c.actor + 0x58 && uint64_t(cls) == ts::Oracle::get().exe.base + 0xc200760);
  val(1, kComp);
  return c.actorHasComp ? uint64_t(c.comp[1]) : 0;
}
MSABI uint64_t s_compB(const uint8_t* p) {
  need(p == c.actor + 0x80);
  val(1, kComp);
  return c.actorHasComp ? uint64_t(c.comp[1]) : 0;
}
MSABI void s_cut(const void* cm, float t, const float* dir, uint8_t a4, uint8_t a5) {
  need(cm == c.cam);
  val(1, kCut), val(1, t), put_bytes(1, dir, 12), val(1, a4), val(1, a5);
}
MSABI void s_scale(const void* sys, uint32_t kind, float scale, float b, uint64_t a5, uint32_t a6) {
  need(uint64_t(sys) == ts::Oracle::get().exe.base + 0x9f97420 && kind == 0xc && b == -1.0f && a5 == 0 && a6 == 0);
  val(1, kScale), val(1, scale);
}
MSABI void s_effClear(const void* e, uint32_t f) { need(e == c.effects), val(1, kEffClear), val(1, f); }
MSABI int32_t* s_effCur(const void* e, int32_t* out, uint64_t a3) {
  need(e == c.effects && a3 == 0);
  val(1, kEffCur);
  *out = c.effCurrent;
  return out;
}
MSABI void s_effStop(const void* e, uint64_t a) { need(e == c.effects && a == 0), val(1, kEffStop); }
MSABI bool s_release(uint32_t* h) {
  need(reinterpret_cast<uint8_t*>(h) == exeM() + 0xba74);
  val(1, kRelease);
  return false;
}
MSABI void s_end(uint32_t id, uint64_t a) { need(a == 0), val(1, kEnd), val(1, id); }
MSABI bool s_lockHas(const void* l, uint32_t bit) {
  need(l == c.lock);
  val(1, kLockHas), val(1, bit);
  return bit < 32 && (c.lockBits >> bit & 1);
}
MSABI void s_lockAdd(const void* l, uint32_t bit, uint32_t set, float t) {
  need(l == c.lock), val(1, kLockAdd), val(1, bit), val(1, set), val(1, t);
}
MSABI void s_lockRel(const void* l, uint32_t bit, uint32_t set) {
  need(l == c.lock), val(1, kLockRel), val(1, bit), val(1, set);
}
MSABI bool s_macro(const void* mc, uint32_t bits) {
  need(mc == c.macro);
  val(1, kMacro), val(1, bits);
  return (c.macroBits & bits) != 0;
}
MSABI uint32_t s_flags(const void* a) { return need(a == c.action), val(1, kFlags), c.actionFlags; }
MSABI void s_poll(const void* a) { need(a == c.action), val(1, kPoll); }
MSABI void s_sync(const uint8_t* f, uint8_t a) { need(f == exeM() + 0x58), val(1, kSync), val(1, a); }

// ---- the port's env ----
struct Port final : AimManagerEnv {
  uint32_t selectorCalls = 0;
  bool HasLock() override { return c.hasLock; }
  bool LockHas(uint32_t bit) override { return val(0, kLockHas), val(0, bit), bit < 32 && (c.lockBits >> bit & 1); }
  void LockAdd(uint32_t bit, uint32_t set) override { val(0, kLockAdd), val(0, bit), val(0, set), val(0, 0.0f); }
  void LockRelease(uint32_t bit, uint32_t set) override { val(0, kLockRel), val(0, bit), val(0, set); }
  uint32_t GameSetting(uint32_t id) override {
    val(0, kSetting), val(0, int32_t(id));
    return id == 0x54 ? c.setting54 : c.setting[id == 0x53];
  }
  bool HasSelector() override { return c.hasSelector; }
  int32_t SelectorMode() override { return val(0, kSelector), c.selector[c.selectorCalls[0]++ % 3]; }
  uint32_t ActorHandle() override { return val(0, kHandle), kHandleValue; }
  bool ActorHeld(uint32_t h) override { return val(0, kHeld), val(0, h), val(0, uint8_t(0)), c.heldAns; }
  bool ActorFree(uint32_t h) override { return val(0, kFree), val(0, h), c.freeAns; }
  bool HasMacro() override { return c.hasMacro; }
  bool MacroHas(uint32_t bits) override { return val(0, kMacro), val(0, bits), (c.macroBits & bits) != 0; }
  bool HasCombat() override { return c.hasCombat; }
  bool CombatAction() override { return val(0, kAction), val(0, 0u), c.hasAction; }
  uint32_t ActionFlags() override { return val(0, kFlags), c.actionFlags; }
  void ActionPoll() override { val(0, kPoll); }
  uint8_t ActionF624() override { return c.action[0x624]; }
  bool HasCamera() override { return true; }
  bool CameraActive() override { return val(0, kCamActive), val(0, uint8_t(0)), c.camActive; }
  bool CameraIdle() override { return val(0, kCamIdle), val(0, uint8_t(0)), c.camIdle; }
  const AimModeConfig* Config() override { return c.hasConfig ? &c.cfg : nullptr; }
  bool HasInputMap() override { return c.hasMap; }
  int32_t lookup(uint32_t action) {
    const int i = actionIndex(action);
    val(0, kBinding), val(0, action);
    return c.bound[i] ? i : -1;
  }
  int32_t InputAbove(uint32_t action, const float* thr) override {
    const int i = lookup(action);
    if (i < 0) return -1;
    val(0, kAbove), val(0, i), val(0, uint8_t(thr != nullptr));
    if (thr) put_bytes(0, thr, 20);
    return c.above[i][thr != nullptr];
  }
  int32_t InputPressed(uint32_t action) override {
    const int i = lookup(action);
    if (i < 0) return -1;
    val(0, kPressed), val(0, i);
    return c.pressedAns[i];
  }
  int32_t InputHeld(uint32_t action) override {
    const int i = lookup(action);
    if (i < 0) return -1;
    val(0, kBand), val(0, i);
    return c.band[i];
  }
  bool Setting53() override { return val(0, k53), c.s53; }
  float TriggerB8() override { return c.trigger; }
  void TargetTick() override { val(0, kTarget), val(0, 0.0f); }
  bool HasInputObject() override { return val(0, kResolve), val(0, 0u), c.inputObj; }
  void InputObjectUpdate() override { val(0, kInputObj); }
  int32_t QuietF48() override {
    val(0, kResolve), val(0, 1u);
    return c.quiet < 0 ? -1 : c.quietObj[0x48];
  }
  bool ButtonPressed(uint32_t action) override {
    val(0, kButton), val(0, action), val(0, 0.0f), val(0, uint64_t(0)), val(0, uint8_t(0));
    return c.pressed;
  }
  void ButtonConsume(uint32_t action) override {
    val(0, kConsume), val(0, action), val(0, 0.0f), val(0, action), val(0, uint8_t(0));
  }
  const float* AnalogThresholds() override { return reinterpret_cast<const float*>(c.thresholds + 0xf0); }
  void Event(uint32_t hash, uint32_t h) override { val(0, kEvent), val(0, hash), val(0, h), val(0, h); }
  void SyncDirty() override { val(0, kSync), val(0, uint8_t(1)); }
  bool LookMoverGyro(uint8_t v) override {
    uint32_t h;
    std::memcpy(&h, c.cam + 0x1a8, 4);
    val(0, kActor), val(0, h);
    if (!c.hasActor) return false;
    val(0, kComp);
    if (!c.actorHasComp) return false;
    c.comp[0][0x282] = v;
    return true;
  }
  void CameraCut(float t) override {
    const float zero[3] = {};
    val(0, kCut), val(0, t), put_bytes(0, zero, 12), val(0, uint8_t(0)), val(0, uint8_t(0));
  }
  bool PerchTargetF9c() override { return c.hasPerch && c.perch[0xf9c] != 0; }
  void TimeScale(float s) override { val(0, kScale), val(0, s); }
  bool HasEffects() override { return c.hasEffects; }
  void EffectsClear(uint32_t f) override { val(0, kEffClear), val(0, f); }
  int32_t EffectsCurrent() override { return val(0, kEffCur), c.effCurrent; }
  void EffectsStop() override { val(0, kEffStop); }
  void ReleaseHandle() override { val(0, kRelease); }
  void EndId(uint32_t id) override { val(0, kEnd), val(0, id); }
};

void fillManager(Rng& r, AimManager& m) {
  auto* b = reinterpret_cast<uint8_t*>(&m);
  for (size_t i = 0; i < sizeof m; i++) b[i] = uint8_t(r.next());
  m.type = r.chance(80) ? int32_t(r.next() % 3) : int32_t(r.next());
  m.cameraCut = r.chance(50) ? 0 : uint8_t(r.next());
  m.entered = int32_t(r.next() % 3), m.latched = int32_t(r.next() % 3);
  m.minTime = tiny(r), m.hold = tiny(r), m.slowDelay = tiny(r), m.slowCooldown = tiny(r), m.slowMax = tiny(r);
  m.slowEnabled = r.chance(70) ? 1 : 0, m.events = r.chance(60) ? 1 : 0, m.turning = r.chance(70) ? 0 : 1;
  m.slowState = r.chance(85) ? int32_t(r.next() % 3) : int32_t(r.next());
  m.heldBand = r.chance(80) ? uint8_t(r.next() % 2) : uint8_t(r.next());
  m.released = r.chance(50) ? 0 : 1, m.skip = r.chance(85) ? 0 : 1, m.force = r.chance(85) ? 0 : 1;
  m.fc9d1 = r.chance(50) ? 0 : 1, m.fc9d8 = r.chance(50) ? 0 : uint32_t(r.next());
  m.lockOn = r.chance(80) ? 0 : int32_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"aim_manager_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd7b0, (const void*)&s_resolve}, {0x3603cd0, (const void*)&s_setting},
      {0x1069280, (const void*)&s_selector}, {0x29ba730, (const void*)&s_handle},
      {0x3362cc0, (const void*)&s_held},     {0x34711b0, (const void*)&s_free},
      {0x105e270, (const void*)&s_camActive}, {0x105e100, (const void*)&s_camIdle},
      {0x29e1050, (const void*)&s_binding},  {0x29df9b0, (const void*)&s_above},
      {0x29df5b0, (const void*)&s_pressed},  {0x29de910, (const void*)&s_band},
      {0x1138610, (const void*)&s_53},       {0xfc6450, (const void*)&s_target},
      {0x115bac0, (const void*)&s_action},   {0xfebb40, (const void*)&s_inputObj},
      {0x1056720, (const void*)&s_button},   {0x1056b90, (const void*)&s_consume},
      {0x2a3eea0, (const void*)&s_event},    {0x28a8970, (const void*)&s_actor},
      {0x29bea20, (const void*)&s_compA},    {0x29bd860, (const void*)&s_compB},
      {0x105bf70, (const void*)&s_cut},      {0x2db0190, (const void*)&s_scale},
      {0xf26f00, (const void*)&s_effClear},  {0xf27050, (const void*)&s_effCur},
      {0xf26f10, (const void*)&s_effStop},   {0x29bd730, (const void*)&s_release},
      {0xdf7820, (const void*)&s_end},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.lockVt[0x50 / 8] = (const void*)&s_lockAdd;
  c.lockVt[0x58 / 8] = (const void*)&s_lockRel;
  c.lockVt[0x70 / 8] = (const void*)&s_lockHas;
  c.macroVt[0x60 / 8] = (const void*)&s_macro;
  c.actionVt[0x70 / 8] = (const void*)&s_flags;
  c.actionVt[0x3c8 / 8] = (const void*)&s_poll;
  c.syncVt[0x20 / 8] = (const void*)&s_sync;
  put64(c.lock, c.lockVt);
  put64(c.macro, c.macroVt);
  put64(c.action, c.actionVt);
  c.m[0] = new AimManager;
  c.m[1] = new AimManager;
  auto update = o.fn<MSABI void (*)(AimManager*, float)>(0x104c100);
  Port port;
  int types[4] = {}, entries = 0, exits = 0;
  for (int i = 0; i < n; ++i) {
    fillManager(r, *c.m[1]);
    put64(exeM() + 0x48, c.cache);
    put64(exeM() + 0x58, c.syncVt);
    std::memcpy(c.m[0], c.m[1], sizeof(AimManager));
    const int32_t before = c.m[1]->type;

    c.hasLock = r.chance(80), c.hasSelector = r.chance(60), c.hasMacro = r.chance(85), c.hasCombat = r.chance(70);
    c.hasAction = r.chance(40), c.camActive = r.chance(50), c.camIdle = r.chance(30), c.hasConfig = r.chance(85);
    c.hasMap = r.chance(90), c.s53 = r.chance(25), c.pressed = r.chance(50), c.hasActor = r.chance(80);
    c.actorHasComp = r.chance(80), c.hasEffects = r.chance(70), c.hasPerch = r.chance(50);
    c.inputObj = r.chance(60);
    c.quiet = r.chance(40) ? -1 : r.chance(60) ? 0 : int32_t(1 + r.next() % 255);
    c.lockBits = r.chance(50) ? 0 : uint32_t(r.next());
    c.macroBits = r.chance(50) ? 0 : uint32_t(r.next() & r.next());
    c.actionFlags = uint32_t(r.next());
    c.setting54 = r.chance(30) ? 0x100 : uint32_t(r.next() % 3);
    c.setting[0] = uint32_t(r.next() % 3), c.setting[1] = uint32_t(r.next() % 3);
    static const int32_t modes[] = {0, 1, 2, 4, 6, 4, 6};
    for (auto& s : c.selector) s = modes[r.next() % 7];
    c.selectorCalls[0] = c.selectorCalls[1] = 0;
    c.heldAns = r.chance(20), c.freeAns = r.chance(85);
    for (int a = 0; a < 3; a++) {
      c.bound[a] = r.chance(85);
      c.above[a][0] = int8_t(r.chance(50)), c.above[a][1] = int8_t(r.chance(50));
      c.pressedAns[a] = int8_t(r.chance(50)), c.band[a] = int8_t(r.chance(50));
    }
    c.effCurrent = r.chance(50) ? c.m[1]->fc9bc : int32_t(r.next());
    c.trigger = tiny(r);
    c.action[0x624] = uint8_t(r.next() % 4);
    c.quietObj[0x48] = uint8_t(c.quiet < 0 ? 0 : c.quiet);
    c.perch[0xf9c] = uint8_t(r.chance(50) ? 0 : 1);
    c.comp[0][0x282] = c.comp[1][0x282] = 0xcc;
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 3);
    put<uint32_t>(c.cam + 0x1a8, uint32_t(r.next()));
    put<float>(c.thresholds + 0xf0, tiny(r));
    put<float>(c.thresholds + 0xf4, tiny(r));
    put<float>(c.b8 + 0x7f0, c.trigger);

    // AimSlowMotion reads +0x1d4 when its state is 0, without checking the config.
    if (c.m[1]->slowState == 0 && c.m[1]->slowEnabled) c.hasConfig = true;
    auto* cfgb = reinterpret_cast<uint8_t*>(&c.cfg);
    for (size_t b = 0; b < sizeof c.cfg; b++) cfgb[b] = uint8_t(r.next());
    c.cfg.minDuration = tiny(r), c.cfg.repress = r.chance(50) ? 0 : uint8_t(r.next());
    c.cfg.slowScale = tiny(r), c.cfg.slowDelay = r.chance(40) ? 0.0f : tiny(r), c.cfg.slowMax = tiny(r);
    const AimModeConfig* cfgp = &c.cfg;
    put64(c.cfgHost + 0x900, cfgp);
    put64(c.cfgOwner + 0x48, c.cfgHost);

    put64(c.cache + 0x60, c.hasLock ? c.lock : nullptr);
    put64(c.cache + 0x68, c.buttons);
    put64(c.cache + 0x78, c.hasSelector ? c.selectorObj : nullptr);
    put64(c.cache + 0x80, c.hasConfig ? c.cfgOwner : nullptr);
    put64(c.input + 0x50, c.hasMap ? c.map : nullptr);
    put64(c.cache + 0xa0, c.input);
    put64(c.cache + 0xa8, c.hasMacro ? c.macro : nullptr);
    put64(c.cache + 0xb8, c.b8);
    put64(c.cache + 0xd0, c.hasCombat ? c.combat : nullptr);
    put64(c.cache + 0x108, c.cam);
    put64(c.cache + 0x1a8, c.hasEffects ? c.effects : nullptr);
    put64(c.cache + 0x208, c.target);
    put64(c.cache + 0x248, c.hasPerch ? c.perch : nullptr);
    put64(c.cache + 0x328, c.thresholds);
    // The camera branch reads the macro object without a check: the hero always has one there.
    if (!c.hasMacro) c.camActive = true;

    AimGlobals g{};
    g.frameDt = r.chance(10) ? double(ext(r)) : r.chance(50) ? 1.0 / 60.0 : double(r.uni(0.0f, 0.1f));
    static const int32_t controls[] = {0, 1, 2, 3, 0, 3, 7};
    g.control = controls[r.next() % 7];
    g.g50cf8 = r.chance(30) ? 1 : 0;
    o.exe.ref<double>(0xc10e700) = g.frameDt;
    o.exe.ref<int32_t>(0x99e7514) = g.control;
    o.exe.ref<uint8_t>(0xbb50cf8) = g.g50cf8;
    const float dt = r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f);

    for (auto& l : c.log) l.clear();
    update(c.m[1], dt);
    AimManagerUpdate(*c.m[0], dt, g, port);
    k.eq_bytes(c.log[0], c.log[1], "0x104c100 calls", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(c.m[0]), sizeof(AimManager)},
               {reinterpret_cast<const uint8_t*>(c.m[1]), sizeof(AimManager)}, "0x104c100 manager", i);
    k.eq_u32(c.comp[0][0x282], c.comp[1][0x282], "LookCameraMover +0x282", i);
    const int32_t after = c.m[1]->type;
    types[after >= 0 && after < 3 ? after : 3]++;
    entries += before == 0 && after != 0;
    exits += before != 0 && after == 0;
  }
  std::fprintf(stderr, "%d cases: type 0 %d, 1 %d, 2 %d; %d entries, %d exits\n", n, types[0], types[1], types[2],
               entries, exits);
  return k.report();
}
