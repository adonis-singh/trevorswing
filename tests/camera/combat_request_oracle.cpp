// Oracle test of port/camera/combat_request.cpp against Spider-Man2.exe (docs/log/claude-camhost.md round five): the hero camera manager's request for the
// combat camera 0x105eb60 and for the follow camera 0x105f0e0, with the blend time they choose.
// Run as the exe's own code: the two requests, the request constructor 0x2984ae0, the flag setter 0x29873f0, the pre-rotate's mode byte 0x9d8a90, the
// blender's full-entry test 0x9ca240, the combat mover's past-limit test 0x995030, and the camera system's layer writes 0x35ddea0 / 0x35df670 (on the
// owner object and the camera system word +0x2b4). Stubs, for what they read or do of the world: the handle resolve 0x28a8970 (answered by the call's
// place in the sequence: override, then the camera the request is for, ...), the camera system's current and pending camera 0x2985910 / 0x2985540, the
// component lookups 0x29bd860 / 0x29bea20, the camera component's weight 0x29838f0, the pivot component's copy 0x33336f0, the system's apply 0x35ddd00
// (it logs the request's defined bytes), the FollowController's update 0xf7ee30, the temporary user config's 0x1dc61a0 / 0x1dc7f30 / 0x1dc73f0 /
// 0x1dc6310 and the picker 0x107d9e0, and the follow tail 0x105def0 / 0x99a5c0 / 0x1062c30. Each logs its call and arguments; the port's RequestEnv logs the
// same. Compared: the manager's 0x1440 bytes, the owner object, the request's defined bytes at the system's apply, the user config's byte +0x80 at its
// destruction, the calls with their arguments in order.
// Half of the cases draw their time from the thresholds (0, 0.0001 and the neighbours, -1, a NaN, -0 ...). The camera system's answers, the handles and the
// presence of actors and components are drawn so that every branch is taken often. A resolve the exe does not test is never answered with null.
// Usage: combat_request_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "msm2/combat_request.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {
constexpr size_t kCmSize = 0x1440;
struct Side {
  alignas(16) uint8_t cm[kCmSize], owner[0x40];
};
Side g_exe, g_port;
alignas(16) uint8_t g_cache[0x100], g_cacheObject[0x40], g_userConfig[0x90];
alignas(16) uint8_t g_dummy[0x8ed8];
alignas(16) uint8_t g_overrideActor[0x90], g_combatActor[0x90], g_followActor[0x90];
alignas(16) uint8_t g_pre[0x70], g_blender[0x8ed8], g_pivotCombat[0x20], g_pivotFollow[0x20], g_moverCombat[0x1100], g_cameraComponent[0x60], g_moverFollow[0x20];
uint8_t* g_exeConfig;
uint8_t* g_portConfig;
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct World {
  bool follow = false;  // which request is run
  bool overridePresent = true, followPresent = true, combatFirstPresent = true, pivotCombat = true, pivotFollow = true, moverFollow = true;
  uint32_t current = 0, pending = 0;
  float weight = 0;
  int exeResolves = 0, portResolves = 0;
} g_w;

struct Event {
  int what;
  uint64_t a, b, c, d;
  uint8_t req[0x40];
  bool operator==(const Event& o) const { return std::memcmp(this, &o, sizeof *this) == 0; }
};
std::vector<Event> g_logExe, g_logPort;
enum { kResolve = 1, kCurrent, kPending, kFind, kWeight, kCopy, kApply, kUpdate, kConfigNew, kConfigDefaults, kUserConfig, kConfigCopy, kAim, kArm, kRig, kConfigDelete };
void Ev(std::vector<Event>& log, int what, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0, uint64_t d = 0, const uint8_t* req = nullptr) {
  Event e;
  std::memset(&e, 0, sizeof e);
  e.what = what, e.a = a, e.b = b, e.c = c, e.d = d;
  if (req) std::memcpy(e.req, req, sizeof e.req);
  log.push_back(e);
}
// A pointer into one side's objects as a number that is the same on both sides.
uint64_t Id(const void* p, const Side& s, const uint8_t* config) {
  if (p == s.cm) return 1;
  if (p == s.cm + kCmFollowController) return 2;
  if (p == s.owner) return 3;
  if (p == config && config) return 4;
  return reinterpret_cast<uint64_t>(p);
}
uint64_t IdExe(const void* p) { return Id(p, g_exe, g_exeConfig); }
uint64_t IdPort(const void* p) { return Id(p, g_port, g_portConfig); }
// The request's defined bytes from +0x40 on (the exe's stack holds garbage elsewhere): +0x40 .. +0x64 and +0x68 .. +0x73.
void DefinedBytes(const uint8_t* request, uint8_t* out) {
  std::memset(out, 0, 0x40);
  if (!request) return;
  for (size_t i = 0x40; i < 0x80; i++)
    if ((i <= 0x64) || (i >= 0x68 && i < 0x74)) out[i - 0x40] = request[i];
}

// ---- the world's answers, the same for both sides
uint8_t* ResolveFor(int place, const Side& s, uint32_t handle, bool check) {
  const uint32_t o = get<uint32_t>(s.cm, kCmOverride), f = get<uint32_t>(s.cm, kCmFollow), c = get<uint32_t>(s.cm, kCmCombat);
  uint32_t want;
  uint8_t* actor;
  if (!g_w.follow) {  // 0x105eb60: the override, the combat camera, the follow camera
    want = place == 0 ? o : place == 1 ? c : f;
    actor = place == 0 ? (g_w.overridePresent ? g_overrideActor : nullptr) : place == 1 ? g_combatActor : (g_w.followPresent ? g_followActor : nullptr);
  } else {  // 0x105f0e0: the override, the follow camera, the combat camera (maybe not the first time), the combat camera again
    want = place == 0 ? o : place == 1 ? f : c;
    actor = place == 0 ? (g_w.overridePresent ? g_overrideActor : nullptr)
            : place == 1 ? (g_w.followPresent ? g_followActor : nullptr)
            : place == 2 ? (g_w.combatFirstPresent ? g_combatActor : nullptr) : g_combatActor;
  }
  if (check && (place > (g_w.follow ? 3 : 2) || handle != want)) ERR;
  return actor;
}
uint8_t* FindFor(uint8_t* actor, uint64_t cls) {
  if (actor == g_combatActor) {
    switch (cls) {
      case uint64_t(Component::kPreRotate): return g_pre;
      case uint64_t(Component::kBlender): return g_blender;
      case uint64_t(Component::kPivot): return g_w.pivotCombat ? g_pivotCombat : nullptr;
      case uint64_t(Component::kCombatMover): return g_moverCombat;
    }
  } else if (actor == g_followActor) {
    switch (cls) {
      case uint64_t(Component::kPivot): return g_w.pivotFollow ? g_pivotFollow : nullptr;
      case uint64_t(Component::kCameraComponent): return g_cameraComponent;
      case uint64_t(Component::kFollowMover): return g_w.moverFollow ? g_moverFollow : nullptr;
    }
  }
  ERR;
  return g_dummy;  // not a pair the world has: the exe never asks (the exe's stubs then end the run); a port that does is a mismatch
}

// ---- the exe's stubs
MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x28a8970
  Ev(g_logExe, kResolve, *handle);
  return ResolveFor(g_w.exeResolves++, g_exe, *handle, true);
}
MSABI uint32_t* s_current(uint8_t* system, uint32_t* out, int32_t player) {  // 0x2985910
  if (reinterpret_cast<uint64_t>(system) - g_base != 0x9efee10) ERR;
  Ev(g_logExe, kCurrent, uint32_t(player));
  *out = g_w.current;
  return out;
}
MSABI uint32_t* s_pending(uint8_t* system, uint32_t* out, int32_t player) {  // 0x2985540
  if (reinterpret_cast<uint64_t>(system) - g_base != 0x9efee10) ERR;
  Ev(g_logExe, kPending, uint32_t(player));
  *out = g_w.pending;
  return out;
}
uint8_t* LookExe(uint8_t* table, const void* cls, int delta) {
  uint8_t* actor = table - delta;
  if ((get<uint16_t>(actor, 0x88) != 0) != (delta == 0x80)) ERR;
  const uint64_t rva = reinterpret_cast<uint64_t>(cls) - g_base;
  Ev(g_logExe, kFind, reinterpret_cast<uint64_t>(actor), rva);
  return FindFor(actor, rva);
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return LookExe(table, cls, 0x80); }  // 0x29bd860
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return LookExe(table, cls, 0x58); }  // 0x29bea20
MSABI float s_weight(uint8_t* component) {  // 0x29838f0
  if (component != g_cameraComponent) ERR;
  Ev(g_logExe, kWeight, reinterpret_cast<uint64_t>(component));
  return g_w.weight;
}
MSABI void s_copy(uint8_t* to, uint8_t* from) {  // 0x33336f0
  Ev(g_logExe, kCopy, reinterpret_cast<uint64_t>(to), reinterpret_cast<uint64_t>(from));
}
MSABI void s_apply(uint8_t* system, uint8_t* owner, uint8_t* request, uint64_t handle) {  // 0x35ddd00
  if (reinterpret_cast<uint64_t>(system) - g_base != 0xa196530) ERR;
  uint8_t defined[0x40];
  DefinedBytes(request, defined);
  Ev(g_logExe, kApply, IdExe(owner), request != nullptr, handle, 0, defined);
}
MSABI void s_update(uint8_t* controller, float dt, uint8_t snap, uint8_t hold) {  // 0xf7ee30
  Ev(g_logExe, kUpdate, IdExe(controller), __builtin_bit_cast(uint32_t, dt), snap, hold);
}
MSABI uint8_t* s_configNew(uint8_t* config) {  // 0x1dc61a0
  g_exeConfig = config;
  config[kUserConfigByte] = 0x5a;  // what the user config holds there until the request clears it
  Ev(g_logExe, kConfigNew, IdExe(config));
  return config;
}
MSABI uint8_t s_configDefaults(uint8_t* config) {  // 0x1dc7f30
  Ev(g_logExe, kConfigDefaults, IdExe(config));
  return 1;
}
MSABI uint8_t* s_userConfig(uint8_t* object, uint8_t flag) {  // 0x107d9e0
  if (object != g_cacheObject) ERR;
  Ev(g_logExe, kUserConfig, flag);
  return g_userConfig;
}
MSABI void s_configCopy(uint8_t* config, uint8_t* from) {  // 0x1dc73f0
  Ev(g_logExe, kConfigCopy, IdExe(config), IdExe(from));
}
MSABI void s_aim(uint8_t* cm, uint64_t target) {  // 0x105def0
  Ev(g_logExe, kAim, IdExe(cm), target);
}
MSABI void s_arm(uint8_t* mover, uint8_t on) {  // 0x99a5c0
  Ev(g_logExe, kArm, reinterpret_cast<uint64_t>(mover), on);
}
MSABI void s_rig(uint8_t* cm) {  // 0x1062c30
  Ev(g_logExe, kRig, IdExe(cm));
}
MSABI void s_configDelete(uint8_t* config) {  // 0x1dc6310
  Ev(g_logExe, kConfigDelete, IdExe(config), config[kUserConfigByte]);
}

// ---- the port's world
struct PortEnv final : RequestEnv {
  void* ResolveActor(uint32_t handle) override {
    Ev(g_logPort, kResolve, handle);
    return ResolveFor(g_w.portResolves++, g_port, handle, false);
  }
  uint32_t CurrentCamera(int32_t player) override {
    Ev(g_logPort, kCurrent, uint32_t(player));
    return g_w.current;
  }
  uint32_t PendingCamera(int32_t player) override {
    Ev(g_logPort, kPending, uint32_t(player));
    return g_w.pending;
  }
  uint8_t* FindComponent(void* actor, Component cls) override {
    Ev(g_logPort, kFind, reinterpret_cast<uint64_t>(actor), uint64_t(cls));
    return FindFor(static_cast<uint8_t*>(actor), uint64_t(cls));
  }
  float CameraWeight(uint8_t* component) override {
    Ev(g_logPort, kWeight, reinterpret_cast<uint64_t>(component));
    return g_w.weight;
  }
  void CopyPivotComponent(uint8_t* to, uint8_t* from) override { Ev(g_logPort, kCopy, reinterpret_cast<uint64_t>(to), reinterpret_cast<uint64_t>(from)); }
  uint32_t SystemSlot() override { return get<uint32_t>(reinterpret_cast<uint8_t*>(g_base + 0xa196530), 0x2b4); }
  void ApplyCamera(uint8_t* owner, const uint8_t* request, uint32_t handle) override {
    uint8_t defined[0x40];
    DefinedBytes(request, defined);
    Ev(g_logPort, kApply, IdPort(owner), request != nullptr, handle, 0, defined);
  }
  void FollowControllerUpdate(uint8_t* controller, float dt, bool snap, bool hold) override {
    Ev(g_logPort, kUpdate, IdPort(controller), __builtin_bit_cast(uint32_t, dt), snap, hold);
  }
  void ConfigConstruct(uint8_t* config) override {
    g_portConfig = config;
    config[kUserConfigByte] = 0x5a;
    Ev(g_logPort, kConfigNew, IdPort(config));
  }
  void ConfigDefaults(uint8_t* config) override { Ev(g_logPort, kConfigDefaults, IdPort(config)); }
  const uint8_t* UserConfig(uint8_t flag) override {
    Ev(g_logPort, kUserConfig, flag);
    return g_userConfig;
  }
  void ConfigCopy(uint8_t* config, const uint8_t* from) override { Ev(g_logPort, kConfigCopy, IdPort(config), IdPort(from)); }
  void AimFollowCamera(uint8_t* manager, uint64_t target) override { Ev(g_logPort, kAim, IdPort(manager), target); }
  void FollowMoverArm(uint8_t* mover, bool on) override { Ev(g_logPort, kArm, reinterpret_cast<uint64_t>(mover), on); }
  void SelectFollowRig(uint8_t* manager) override { Ev(g_logPort, kRig, IdPort(manager)); }
  void ConfigDestroy(uint8_t* config) override { Ev(g_logPort, kConfigDelete, IdPort(config), config[kUserConfigByte]); }
};

Rng* g_rng;
float Near(std::initializer_list<float> marks, float scale) {
  Rng& r = *g_rng;
  if (r.chance(30)) return r.f(scale);
  const float m = marks.begin()[r.next() % marks.size()];
  switch (r.next() % 4) {
    case 0: return std::nextafterf(m, -INFINITY);
    case 1: return std::nextafterf(m, INFINITY);
    default: return m;
  }
}
void Fill(uint8_t* p, size_t n) {
  for (size_t i = 0; i + 8 <= n; i += 8) put<uint64_t>(p, i, g_rng->next());
}
uint8_t NonZero() { return uint8_t(g_rng->next() % 255 + 1); }
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 2000000;
  ts::Checker k{"combat_request_oracle"};
  Rng r(1058560);
  g_rng = &r;
  g_base = o.exe.base;
  struct Stub {
    uint32_t rva;
    const void* f;
  };
  const Stub stubs[] = {
      {0x28a8970, (const void*)&s_resolve},      {0x2985910, (const void*)&s_current},     {0x2985540, (const void*)&s_pending},   {0x29bd860, (const void*)&s_look80},
      {0x29bea20, (const void*)&s_look58},       {0x29838f0, (const void*)&s_weight},      {0x33336f0, (const void*)&s_copy},      {0x35ddd00, (const void*)&s_apply},
      {0xf7ee30, (const void*)&s_update},        {0x1dc61a0, (const void*)&s_configNew},   {0x1dc7f30, (const void*)&s_configDefaults},
      {0x107d9e0, (const void*)&s_userConfig},   {0x1dc73f0, (const void*)&s_configCopy},  {0x105def0, (const void*)&s_aim},       {0x99a5c0, (const void*)&s_arm},
      {0x1062c30, (const void*)&s_rig},          {0x1dc6310, (const void*)&s_configDelete}};
  for (const Stub& stub : stubs) o.exe.patch_jump(stub.rva, stub.f);
  const auto oCombat = o.fn<MSABI void (*)(void*, float)>(0x105eb60);
  const auto oFollow = o.fn<MSABI void (*)(void*, float, uint32_t)>(0x105f0e0);
  uint8_t* const system = reinterpret_cast<uint8_t*>(o.exe.base + 0xa196530);
  put<uint8_t*>(g_cache, 0x80, g_cacheObject);

  // Coverage counts of the exe's runs.
  uint64_t cases[2] = {}, overrideOut[2] = {}, posted[2] = {}, copied[2] = {}, tail[2] = {}, followShown = 0;
  uint64_t timeClass[2][7] = {}, mode0Shown = 0, typeOne = 0, snapOn = 0, flagNoTime = 0, flagMode2 = 0, bit0Off = 0, configCleared = 0;
  for (int c = 0; c < n; c++) {
    const bool follow = c % 2 == 1;
    const bool marks = r.chance(50);
    g_err = 0, g_logExe.clear(), g_logPort.clear();
    g_w = World{};
    g_w.follow = follow;
    Fill(g_exe.cm, kCmSize), Fill(g_exe.owner, sizeof g_exe.owner);
    const uint32_t F = r.chance(8) ? 0 : 0x00100001u, C = r.chance(8) ? 0 : 0x00200002u, O = r.chance(25) ? 0 : 0x00300003u, X = 0x00400004u;
    put<uint32_t>(g_exe.cm, kCmFollow, F), put<uint32_t>(g_exe.cm, kCmCombat, C), put<uint32_t>(g_exe.cm, kCmOverride, O);
    put<uint8_t*>(g_exe.cm, kCmOwner, g_exe.owner), put<uint8_t*>(g_exe.cm, kCmCache, g_cache);
    g_exe.cm[kCmCut] = r.chance(88) ? 0 : NonZero(), g_exe.cm[kCmHold] = r.chance(88) ? 0 : NonZero();
    g_exe.cm[kCmControllerFlag] = r.chance(60) ? 0 : NonZero(), g_exe.cm[kCmUserConfigFlag] = r.chance(50) ? 0 : uint8_t(r.next());
    for (size_t at : {size_t(kCmSlots), size_t(kCmSlots) + 8, size_t(kCmSlots) + 0x10, size_t(kCmFallbackTarget)})
      put<uint64_t>(g_exe.cm, at, r.chance(45) ? 0 : r.next());
    const uint32_t ownerCamera[5] = {O, F, C, X, 0};
    put<uint32_t>(g_exe.owner, kOwnerCamera, r.chance(40) ? O : ownerCamera[r.next() % 5]);
    g_exe.owner[kOwnerPlayer] = r.chance(40) ? uint8_t(-3) : uint8_t(r.next());
    const uint32_t slot = uint32_t(r.next());
    put<uint32_t>(g_exe.owner, kOwnerSlot, slot);
    put<uint32_t>(system, 0x2b4, r.chance(55) ? slot : slot ^ (1u << (r.next() % 32)));
    const uint32_t pick[4] = {0, F, C, X};
    g_w.current = pick[r.next() % 4], g_w.pending = r.chance(45) ? 0 : pick[r.next() % 4];
    // The world.
    g_w.overridePresent = r.chance(55);
    g_w.pivotCombat = r.chance(80), g_w.pivotFollow = r.chance(80), g_w.moverFollow = r.chance(85), g_w.combatFirstPresent = r.chance(80);
    const bool followActive = F != 0 && (g_w.pending ? g_w.pending == F : g_w.current == F);
    g_w.followPresent = follow && followActive ? r.chance(70) : true;  // the exe does not test the follow actor where the follow camera is not shown
    switch (r.next() % 8) {
      case 0: g_w.weight = 0.0f; break;
      case 1: g_w.weight = -0.0f; break;
      case 2: g_w.weight = __builtin_bit_cast(float, 0x7fc00000u); break;
      case 3: g_w.weight = 1e-30f; break;
      case 4: g_w.weight = -1.0f; break;
      default: g_w.weight = r.chance(50) ? 1.0f : r.f(3.0f); break;
    }
    for (uint8_t* actor : {g_overrideActor, g_combatActor, g_followActor}) put<uint16_t>(actor, 0x88, uint16_t(r.next() % 2 ? r.next() : 0));
    // The components.
    put<uint8_t>(g_pre, kPreRotateMode, r.chance(55) ? 0 : NonZero());
    std::memset(g_blender, 0, sizeof g_blender);
    put<uint8_t>(g_blender, 0x7b24, r.chance(30) ? 0 : NonZero());
    for (int i = 0; i < 5; i++) {
      put<uint8_t>(g_blender, 0x7190 + i * 0x58, r.chance(50) ? 0 : NonZero());
      put<float>(g_blender, 0x7860 + i * 0x48, r.chance(60) ? 1.0f : Near({1.0f}, 2.0f));
    }
    put<uint8_t>(g_moverCombat, kPastLimit, r.chance(50) ? 0 : NonZero());
    // The time and the mode.
    float time;
    switch (r.next() % 12) {
      case 0: case 1: case 2: case 3: time = -1.0f; break;  // the selection's
      case 4: time = __builtin_bit_cast(float, 0x7fc00000u); break;
      case 5: time = -0.0f; break;
      default: time = marks ? (follow ? Near({0.0f, 0.0001f}, 3.0f) : Near({0.0f}, 3.0f)) : r.f(3.0f); break;
    }
    static const uint32_t kModes[7] = {0, 1, 2, 3, 0xffffffffu, 4, 0};
    const uint32_t mode = r.chance(30) ? uint32_t(r.next()) : kModes[r.next() % 7];

    // Both sides start from the same image (their own owner pointers).
    std::memcpy(g_port.cm, g_exe.cm, kCmSize), std::memcpy(g_port.owner, g_exe.owner, sizeof g_exe.owner);
    put<uint8_t*>(g_port.cm, kCmOwner, g_port.owner);
    g_exeConfig = g_portConfig = nullptr;
    PortEnv env;
    if (!follow) oCombat(g_exe.cm, time);
    else oFollow(g_exe.cm, time, mode);
    if (g_err) {
      std::printf("case %d: %d stub errors (line %d)\n", c, g_err, g_errLine);
      return 1;
    }
    if (!follow) RequestCombat(g_port.cm, time, env);
    else RequestFollow(g_port.cm, time, mode, env);
    if (g_err) {  // the port asked the world something the exe never does
      k.eq_u32(1, 0, "the port's call has no answer in the world", c);
      g_err = 0;
    }
    // The pointer in the manager is the side's own.
    put<uint8_t*>(g_port.cm, kCmOwner, g_exe.owner);
    k.eq_bytes({g_exe.cm, kCmSize}, {g_port.cm, kCmSize}, follow ? "0x105f0e0 the manager" : "0x105eb60 the manager", c);
    k.eq_bytes({g_exe.owner, sizeof g_exe.owner}, {g_port.owner, sizeof g_port.owner}, follow ? "0x105f0e0 the owner" : "0x105eb60 the owner", c);
    k.eq_u32(uint32_t(g_logExe.size()), uint32_t(g_logPort.size()), follow ? "0x105f0e0 the logged calls" : "0x105eb60 the logged calls", c);
    for (size_t i = 0; i < g_logExe.size() && i < g_logPort.size(); i++)
      if (!(g_logExe[i] == g_logPort[i])) {
        k.eq_u32(uint32_t(g_logPort[i].what), uint32_t(g_logExe[i].what), "a logged call", c);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&g_logPort[i]), sizeof(Event)}, {reinterpret_cast<const uint8_t*>(&g_logExe[i]), sizeof(Event)},
                   "a logged call's arguments", c);
        break;
      }

    // Coverage, from the exe's log.
    const int f = follow;
    cases[f]++;
    overrideOut[f] += g_logExe.size() == 1;
    bool didUpdate = false, didTail = false;
    for (const Event& e : g_logExe) {
      copied[f] += e.what == kCopy;
      tail[f] += e.what == kConfigNew;
      didTail |= e.what == kConfigNew;
      didUpdate |= e.what == kUpdate;
      snapOn += e.what == kUpdate && e.c;
      configCleared += e.what == kConfigDelete && e.b == 0;
      mode0Shown += f && e.what == kFind && e.b == uint64_t(Component::kCombatMover);
      if (e.what != kApply || !e.b) continue;
      posted[f]++;
      float t;
      uint32_t flags, type;
      std::memcpy(&t, e.req + (kReqTime - 0x40), 4), std::memcpy(&flags, e.req + (kReqFlags - 0x40), 4), std::memcpy(&type, e.req, 4);
      timeClass[f][t == 0.25f ? 0 : t == 0.5f ? 1 : t == 2.0f ? 2 : t == 0.75f ? 3 : t == 0.0f ? 4 : t != t ? 5 : 6]++;
      typeOne += f && type == 1, flagNoTime += f && (flags & kReqFlagNoTime) != 0, flagMode2 += f && (flags & kReqFlagMode2) != 0, bit0Off += f && !(flags & 1);
    }
    followShown += f && didTail && !didUpdate;
  }
  std::printf("0x105eb60: %llu cases, %llu left at the override camera, %llu posted a request (times 0.25 s %llu, 0.5 s %llu, 2 s %llu, 0 %llu, other %llu, NaN %llu), pivot copies %llu\n",
              (unsigned long long)cases[0], (unsigned long long)overrideOut[0], (unsigned long long)posted[0], (unsigned long long)timeClass[0][0],
              (unsigned long long)timeClass[0][1], (unsigned long long)timeClass[0][2], (unsigned long long)timeClass[0][4], (unsigned long long)timeClass[0][6],
              (unsigned long long)timeClass[0][5], (unsigned long long)copied[0]);
  std::printf("0x105f0e0: %llu cases, %llu left at the override camera, %llu posted a request (times 0.75 s %llu, 0 %llu, other %llu, NaN %llu), type 1 %llu, no-time flag %llu, mode-2 flag %llu, bit 0 off %llu, pivot copies %llu, tails %llu, controller updates with snap %llu, user config byte cleared %llu, follow camera already shown %llu, mode 0 with the combat camera shown %llu\n",
              (unsigned long long)cases[1], (unsigned long long)overrideOut[1], (unsigned long long)posted[1], (unsigned long long)timeClass[1][3],
              (unsigned long long)timeClass[1][4], (unsigned long long)timeClass[1][6], (unsigned long long)timeClass[1][5], (unsigned long long)typeOne,
              (unsigned long long)flagNoTime, (unsigned long long)flagMode2, (unsigned long long)bit0Off, (unsigned long long)copied[1], (unsigned long long)tail[1],
              (unsigned long long)snapOn, (unsigned long long)configCleared, (unsigned long long)followShown, (unsigned long long)mode0Shown);
  return k.report();
}
