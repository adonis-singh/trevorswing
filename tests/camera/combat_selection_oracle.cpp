// Oracle test of port/camera/combat_selection.cpp against Spider-Man2.exe (docs/re/combat-camera.md section 7): the hero camera manager's selection
// 0x1065590 between the follow camera and the combat camera, and its batch update 0x105ba80 (the enemies near the hero weighed into the wanted byte).
// The originals run on a fake manager with the predicates' own code (0x1069280, 0x10cb0d0, 0x9d8a90, 0x9ca240, 0x9ca220, 0x10395d0 with 0x9d5df0,
// 0x103b5f0, 0x8b4a90 with 0x329f0b0). Stubs, for what they read of the world: the handle resolves 0x28a8970 / 0x29bd7b0, the component lookups
// 0x29bd860 / 0x29bea20, the mode table 0x1ee77f0, the state object 0x1136be0 / 0x1136bd0 and its class (vf9), ClassInfo_IsA 0x29ba530, the time in
// state 0x3673d70, the config 0x107d970, the camera system's 0x2985910 / 0x2985540, the volume's 0x33ddb20, the actor's position 0x29ba760, the hero's
// speed (vf27 of [cache+0xf0]); logged: the requests 0x105eb60 / 0x105f0e0 and the pivot blend's 0x9d60a0. Set: the clock 0xc10e6e0, the globals
// 0xc1e5a60 / 0x99e7658, the "nowhere" place 0xac3cc60. Compared: the manager's image, the requests with their blend times, the logged calls.
// Half of the cases draw their numbers from the thresholds themselves (0.0001, the frame time, 1 s, the delay, the distances, -0.7, 1 m/s, the total).
// Usage: combat_selection_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

#include "../melee/common.h"
#include "msm2/combat_selection.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;
using msm2::Vec3;

#define MSABI __attribute__((ms_abi))

namespace {
constexpr size_t kCm = 0x1440;
alignas(16) uint8_t g_cm[kCm], g_owner[0x40], g_cache[0x300], g_modeObj[0xa0], g_modeEntry[0x20], g_scriptObj[0x70], g_machine[8], g_state[0x1e0], g_config[0x100];
alignas(16) uint8_t g_macroObj[0x50], g_heroObj[0x780], g_volume[0x50], g_volumeOwner[0x300], g_volumeHero[0x780], g_volumeBody[8], g_manager[0xc8], g_pivot[0xb8];
alignas(16) uint8_t g_cameraActor[0x90], g_blender[0x8ed8], g_preRotate[0x58], g_far[0x4a8], g_farObject[0x128], g_speedObj[8], g_actors[64][0x90], g_transforms[64][0x40];
alignas(16) float g_heroPos[4], g_direction[4];
uint64_t g_stateVtable[16], g_speedVtable[32];
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct World {
  uint32_t current, pending, stateClasses;
  const void* cls;
  float timeInState, speed;
  bool inVolume, hasPivot, hasFar, hasFarObject, actorPresent[64], rider[64];
} g_w;
struct Log {
  int request = 0;
  float blendTime = 0.0f;
  uint32_t mode = 0;
  int pivotOff = 0;
} g_log;

MSABI uint8_t* s_modeEntry(uint8_t* table, uint32_t index) {  // 0x1ee77f0
  if (table != g_modeObj + 0x10 || index != 7) ERR;
  return g_modeEntry;
}
MSABI uint8_t* s_stateObject(uint8_t* machine) {  // 0x1136be0
  if (machine != g_machine) ERR;
  return g_state;
}
MSABI void s_stateTouch(uint8_t* machine) {  // 0x1136bd0
  if (machine != g_machine) ERR;
}
MSABI const void* s_stateClass(uint8_t* state) {  // the state object's vf9
  if (state != g_state) ERR;
  return g_w.cls;
}
MSABI uint8_t* s_configOf(uint8_t* handle) {  // 0x107d970
  if (handle != g_cache + 0x280) ERR;
  return g_config;
}
MSABI uint8_t s_isA(const void* cls, const void* of) {  // 0x29ba530
  if (cls != g_w.cls || cls == nullptr) ERR;
  switch (reinterpret_cast<uint64_t>(of) - g_base) {
    case 0xb23bcc0: return (g_w.stateClasses & kStateParkourPivot) != 0;
    case 0xb2544a0: return (g_w.stateClasses & kStateSwingJump) != 0;
    case 0xb244ea0: return (g_w.stateClasses & kStateFall) != 0;
    case 0xb235280: return (g_w.stateClasses & kStateSyncedAttach) != 0;
    case 0xb2550a0: return (g_w.stateClasses & kStateWebZip) != 0;
    case 0xb23f190: return (g_w.stateClasses & kStateWebLineFire) != 0;
    case 0xb25a3d0: return (g_w.stateClasses >> 8 & 1) != 0;
    case 0xb25bca0: return (g_w.stateClasses >> 9 & 1) != 0;
    case 0xb25bea0: return (g_w.stateClasses >> 10 & 1) != 0;
    case 0xb25c0a0: return (g_w.stateClasses >> 11 & 1) != 0;
    case 0xb25c2a0: return (g_w.stateClasses >> 12 & 1) != 0;
    case 0xb25cda0: return (g_w.stateClasses >> 13 & 1) != 0;
    case 0xb25c4a0: return (g_w.stateClasses >> 14 & 1) != 0;
  }
  ERR;
  return 0;
}
MSABI float s_timeInState(uint8_t* state) {  // 0x3673d70
  if (state != g_state) ERR;
  return g_w.timeInState;
}
MSABI uint32_t* s_current(uint8_t* system, uint32_t* out, int32_t player) {  // 0x2985910
  if (reinterpret_cast<uint64_t>(system) - g_base != 0x9efee10 || player != -3) ERR;
  *out = g_w.current;
  return out;
}
MSABI uint32_t* s_pending(uint8_t* system, uint32_t* out, int32_t player) {  // 0x2985540
  if (reinterpret_cast<uint64_t>(system) - g_base != 0x9efee10 || player != -3) ERR;
  *out = g_w.pending;
  return out;
}
MSABI uint8_t* s_inVolume(uint8_t* body, const void* cls) {  // 0x33ddb20
  if (body != g_volumeBody || reinterpret_cast<uint64_t>(cls) - g_base != 0xae76190) ERR;
  return g_w.inVolume ? g_volumeBody : nullptr;
}
MSABI uint8_t* s_actor(uint32_t* handle) {  // 0x28a8970: the combat camera's actor (a copy of the handle on the stack) or an enemy of the list
  const uint8_t* at = reinterpret_cast<const uint8_t*>(handle);
  if (at >= g_cm + 0x1320 && at < g_cm + 0x1420) {
    const size_t i = (at - (g_cm + 0x1320)) / 4;
    return g_w.actorPresent[i] ? g_actors[i] : nullptr;
  }
  if (*handle != get<uint32_t>(g_cm, 0x1ac)) ERR;
  return g_cameraActor;
}
uint8_t* Lookup(uint8_t* table, const void* cls, int delta) {
  const uint64_t rva = reinterpret_cast<uint64_t>(cls) - g_base;
  uint8_t* actor = table - delta;
  if ((get<uint16_t>(actor, 0x88) != 0) != (delta == 0x80)) ERR;
  if (actor == g_cameraActor) {
    if (rva == 0xae767a0) return g_blender;
    if (rva == 0xae76cb0) return g_preRotate;
  } else if (actor >= g_actors[0] && actor < g_actors[0] + sizeof g_actors && rva == 0xad98d80) {
    return g_w.rider[(actor - g_actors[0]) / sizeof g_actors[0]] ? actor : nullptr;
  }
  ERR;
  return nullptr;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return Lookup(table, cls, 0x80); }  // 0x29bd860
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return Lookup(table, cls, 0x58); }  // 0x29bea20
MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0
  const uint8_t* at = reinterpret_cast<const uint8_t*>(handle);
  if (at == g_manager + 0x60) return g_w.hasPivot ? g_pivot : nullptr;
  if (at == g_cm + 0x1314) return g_w.hasFar ? g_far : nullptr;
  if (at == g_far + 0x4a4) return g_w.hasFarObject ? g_farObject : nullptr;
  ERR;
  return nullptr;
}
MSABI void s_pivotOff(uint8_t* pivot) {  // 0x9d60a0
  if (pivot != g_pivot) ERR;
  g_log.pivotOff++;
}
MSABI void s_askCombat(uint8_t* cm, float time) {  // 0x105eb60
  if (cm != g_cm || g_log.request) ERR;
  g_log.request = SelectOut::kCombat, g_log.blendTime = time;
}
MSABI void s_askFollow(uint8_t* cm, float time, uint32_t mode) {  // 0x105f0e0
  if (cm != g_cm || g_log.request) ERR;
  g_log.request = SelectOut::kFollow, g_log.blendTime = time, g_log.mode = mode;
}
MSABI float* s_position(uint8_t* cm) {  // 0x29ba760
  if (cm != g_cm) ERR;
  return g_heroPos;
}
MSABI float s_speed(uint8_t* object, float* direction, float one, uint8_t flag, uint8_t zero) {  // vf27 of [cache+0xf0]
  if (object != g_speedObj || one != 1.0f || flag != 1 || zero != 0) ERR;
  std::memcpy(direction, g_direction, 12);
  return g_w.speed;
}

Rng* g_rng;
// A number near one of the given thresholds: the threshold, its neighbours, or anything.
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
uint32_t Handle() {  // few handles, so that equal ones meet
  static const uint32_t k[4] = {0, 0x00100001u, 0x00200002u, 0x00300003u};
  return k[g_rng->next() % 4];
}
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 2000000;
  ts::Checker k{"combat_selection_oracle"};
  Rng r(1065590);
  g_rng = &r;
  g_base = o.exe.base;
  o.exe.patch_jump(0x1ee77f0, (const void*)&s_modeEntry);
  o.exe.patch_jump(0x1136be0, (const void*)&s_stateObject);
  o.exe.patch_jump(0x1136bd0, (const void*)&s_stateTouch);
  o.exe.patch_jump(0x107d970, (const void*)&s_configOf);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x3673d70, (const void*)&s_timeInState);
  o.exe.patch_jump(0x2985910, (const void*)&s_current);
  o.exe.patch_jump(0x2985540, (const void*)&s_pending);
  o.exe.patch_jump(0x33ddb20, (const void*)&s_inVolume);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd860, (const void*)&s_look80);
  o.exe.patch_jump(0x29bea20, (const void*)&s_look58);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  o.exe.patch_jump(0x9d60a0, (const void*)&s_pivotOff);
  o.exe.patch_jump(0x105eb60, (const void*)&s_askCombat);
  o.exe.patch_jump(0x105f0e0, (const void*)&s_askFollow);
  o.exe.patch_jump(0x29ba760, (const void*)&s_position);
  const auto oSelect = o.fn<MSABI void (*)(void*, float)>(0x1065590);
  const auto oWeigh = o.fn<MSABI void (*)(void*)>(0x105ba80);
  double* const clock = reinterpret_cast<double*>(o.exe.base + 0xc10e6e0);
  uint32_t* const debugForce = reinterpret_cast<uint32_t*>(o.exe.base + 0xc1e5a60);
  uint32_t* const debugMode = reinterpret_cast<uint32_t*>(o.exe.base + 0x99e7658);
  float* const nowhere = reinterpret_cast<float*>(o.exe.base + 0xac3cc60);
  nowhere[0] = nowhere[1] = nowhere[2] = -1048576.0f;  // what the static's guarded initializer writes (0x105bccb)
  g_stateVtable[9] = uint64_t(&s_stateClass);
  g_speedVtable[27] = uint64_t(&s_speed);

  uint64_t requests[3] = {}, reasonSeen[9] = {}, wantedYes = 0, weighed = 0, skippedBehind = 0;
  for (int c = 0; c < n; c++) {
    const bool marks = r.chance(50);
    // The objects the two functions walk.
    for (uint8_t& b : g_cm) b = uint8_t(r.next());
    put<uint8_t*>(g_cm, 0x48, g_owner), put<uint8_t*>(g_cm, 0x78, g_cache);
    put<int8_t>(g_owner, 0x25, -3);
    std::memset(g_cache, 0, sizeof g_cache);
    put<uint8_t*>(g_cache, 0x78, g_modeObj), put<uint8_t*>(g_modeObj, 0x90, g_modeObj + 0x10), put<uint32_t>(g_modeObj, 0x98, 7);
    put<uint8_t*>(g_cache, 0x120, g_scriptObj), put<uint8_t*>(g_cache, 0xb8, g_machine), put<uint8_t*>(g_cache, 0x80, g_cache + 0x280);
    put<uint8_t*>(g_cache, 0xa8, g_macroObj), put<uint8_t*>(g_cache, 0x250, g_heroObj), put<uint8_t*>(g_cache, 0x110, g_manager);
    put<uint8_t*>(g_cache, 0xf0, g_speedObj), put<uint64_t*>(g_speedObj, 0, g_speedVtable), put<uint64_t*>(g_state, 0, g_stateVtable);
    put<uint16_t>(g_cameraActor, 0x88, uint16_t(r.next() % 2));

    SelectState s;
    SelectIn in;
    s.follow = Handle(), s.combat = Handle();
    in.current = Handle(), in.pending = r.chance(60) ? 0 : Handle(), in.owned = Handle();
    in.dt = marks ? Near({0.0f, 0.0001f, 1.0f / 60}, 0.1f) : r.f(0.1f);
    s.hold = r.chance(70) ? 0.0f : marks ? Near({0.0001f, in.dt, 0.0f}, 0.1f) : r.f(0.1f);
    in.cinematic = r.chance(5);
    in.script = r.chance(15) ? uint32_t(r.next()) | 1 : 0;
    // The macro flags: mostly none of the reasons' bits, so that the later tests run.
    in.macro = uint32_t(r.next()) & ~(r.chance(85) ? 0x3d5004u : 0u) & ~(r.chance(60) ? 2u : 0u);
    in.heroByte = uint8_t(r.next()) & (r.chance(70) ? 0xdf : 0xff);
    in.hasState = r.chance(85);
    in.stateClasses = 0;
    if (r.chance(55)) in.stateClasses = 1u << (r.next() % 15);  // one class; bits 8 .. 14 are the seven wall crawl classes
    if (r.chance(10)) in.stateClasses |= uint32_t(r.next()) & 0x7f7f;
    in.stateClasses &= ~0x80u;
    in.yankCollectible = in.hasState && r.chance(5);
    in.timeInState = marks ? Near({1.0f}, 3.0f) : r.f(3.0f);
    in.stateByte1d8 = uint8_t(r.next());
    in.hasVolume = r.chance(30);
    g_w.inVolume = r.chance(40);
    const bool volumeBody = r.chance(60), volumeHero = r.chance(80);
    const uint8_t byte770 = uint8_t(r.next());
    in.volumeYes = VolumeReason(volumeBody && g_w.inVolume, volumeHero, byte770);
    in.preRotate = r.chance(90) ? 0 : uint8_t(r.next());
    for (uint8_t& b : g_blender) b = 0;
    put<uint8_t>(g_blender, 0x7b24, r.chance(80) ? 0 : uint8_t(r.next()));
    for (int i = 0; i < 5; i++) {
      put<uint8_t>(g_blender, 0x7190 + i * 0x58, r.chance(50) ? 0 : uint8_t(r.next()));
      put<float>(g_blender, 0x7860 + i * 0x48, r.chance(60) ? 1.0f : Near({1.0f}, 2.0f));
    }
    put<uint32_t>(g_blender, 0x8488, r.chance(85) ? uint32_t(r.next()) & ~0x10u : uint32_t(r.next()));
    in.blenderHolds = BlenderHoldsCamera(g_blender), in.blenderLayer4 = BlenderLayerOn(g_blender, 4);
    const uint32_t managerWord = r.chance(80) ? 0 : uint32_t(r.next());
    const uint8_t pivotOn = r.chance(80) ? 0 : uint8_t(r.next());
    g_w.hasPivot = true;  // 0x10395d0 does not test the resolve's answer
    in.managerMode = ManagerMode(managerWord, pivotOn);
    in.debugForce = r.chance(92) ? 0 : uint32_t(r.next() % 3);
    in.debugMode = r.chance(85) ? 1 : uint32_t(r.next() % 4);
    in.clock = double(r.uni(0.0f, 1000.0f));
    in.deactivationDelay = marks ? (r.chance(50) ? 4.0f : 0.5f) : r.f(6.0f);
    s.lastReason = marks && r.chance(70) ? in.clock - double(Near({in.deactivationDelay}, 6.0f)) : in.clock - double(r.f(8.0f));
    // The elapsed time is compared as a float: a double a little off the delay rounds onto it.
    if (marks && r.chance(15)) s.lastReason = in.clock - (double(in.deactivationDelay) + (r.chance(50) ? 1.0e-9 : -1.0e-9));
    g_w.hasFar = r.chance(70), g_w.hasFarObject = r.chance(80);
    const int8_t farKind = int8_t(r.chance(50) ? 2 : r.next() % 5);
    in.hasFar = g_w.hasFar, in.farYes = FarReason(g_w.hasFarObject, farKind);
    s.block = r.chance(85) ? 0 : uint32_t(r.next()), s.force = r.chance(90) ? 0 : uint32_t(r.next());
    s.wanted = r.chance(60) ? 0 : uint8_t(r.next());
    s.reasons = uint32_t(r.next()), s.chosen = uint32_t(r.next()), s.byte12de = uint8_t(r.next());

    put<uint32_t>(g_cm, 0x1a8, s.follow), put<uint32_t>(g_cm, 0x1ac, s.combat), put<uint32_t>(g_cm, 0x1b8, s.chosen), put<double>(g_cm, 0x12c8, s.lastReason);
    put<float>(g_cm, 0x12d0, s.hold), put<uint8_t>(g_cm, 0x12de, s.byte12de), put<uint32_t>(g_cm, 0x1308, s.block), put<uint32_t>(g_cm, 0x130c, s.force);
    put<uint32_t>(g_cm, 0x1310, s.reasons), put<uint8_t>(g_cm, 0x142c, s.wanted);
    put<uint32_t>(g_owner, 0x20, in.owned), put<uint32_t>(g_modeEntry, 0x1c, in.cinematic ? 4 : uint32_t(r.next() % 4)), put<uint32_t>(g_scriptObj, 0x68, in.script);
    put<uint32_t>(g_macroObj, 0x4c, in.macro), put<uint8_t>(g_heroObj, 0x76f, in.heroByte), put<uint8_t>(g_state, 0x1d8, in.stateByte1d8);
    put<uint8_t*>(g_cache, 0x1c0, in.hasVolume ? g_volume : nullptr), put<uint8_t*>(g_volume, 0x48, g_volumeOwner);
    put<uint8_t*>(g_volumeOwner, 0x2f8, volumeBody ? g_volumeBody : nullptr), put<uint8_t*>(g_volumeOwner, 0x250, volumeHero ? g_volumeHero : nullptr);
    put<uint8_t>(g_volumeHero, 0x770, byte770), put<uint8_t>(g_preRotate, 0x54, in.preRotate), put<uint32_t>(g_manager, 0xc0, managerWord);
    put<uint8_t>(g_pivot, 0xb0, pivotOn), put<int8_t>(g_farObject, 0x120, farKind), put<float>(g_config, 0xc4, in.deactivationDelay);
    g_w.current = in.current, g_w.pending = in.pending, g_w.stateClasses = in.stateClasses, g_w.timeInState = in.timeInState;
    static const uint8_t other = 0;
    g_w.cls = !in.hasState ? nullptr : in.yankCollectible ? reinterpret_cast<const void*>(o.exe.base + 0xb2407a0) : &other;
    in.stateClasses = (in.stateClasses & 0x3f) | (in.stateClasses & 0x7f00 ? kStateWallCrawl : 0);
    *clock = in.clock, *debugForce = in.debugForce, *debugMode = in.debugMode;

    if (c % 2 == 0) {  // 0x1065590
      alignas(16) uint8_t want[kCm];
      std::memcpy(want, g_cm, kCm);
      g_log = {};
      const SelectOut got = Select(s, in);
      put<uint32_t>(want, 0x1b8, s.chosen), put<double>(want, 0x12c8, s.lastReason), put<float>(want, 0x12d0, s.hold), put<uint8_t>(want, 0x12de, s.byte12de);
      put<uint32_t>(want, 0x1310, s.reasons);
      oSelect(g_cm, in.dt);
      k.eq_bytes({g_cm, kCm}, {want, kCm}, "0x1065590 the manager", c);
      k.eq_u32(got.request, g_log.request, "0x1065590 request", c);
      k.eq_u32(__builtin_bit_cast(uint32_t, got.request ? got.blendTime : 0.0f), __builtin_bit_cast(uint32_t, g_log.blendTime), "0x1065590 blend time", c);
      k.eq_u32(got.pivotBlendOff, g_log.pivotOff, "0x1065590 pivot blend off", c);
      k.eq_u32(0, g_log.mode, "0x1065590 follow mode", c);
      requests[got.request]++;
      for (int b = 0; b < 9; b++) reasonSeen[b] += s.reasons >> b & 1;
    } else {  // 0x105ba80
      Activation a;
      const float dists[4] = {5.0f, 15.0f, 30.0f, 15.0001f};
      a.off.perEnemyMin = marks ? dists[r.next() % 4] : r.f(40.0f), a.off.perEnemyMax = marks ? dists[r.next() % 4] : r.f(40.0f);
      a.alreadyOn.perEnemyMin = marks ? dists[r.next() % 4] : r.f(40.0f), a.alreadyOn.perEnemyMax = marks ? dists[r.next() % 4] : r.f(40.0f);
      a.threshold = marks ? Near({0.5f, 1.0f, 0.6f, 2.0f}, 3.0f) : r.f(3.0f);
      put<float>(g_config, 0xa8, a.off.perEnemyMin), put<float>(g_config, 0xac, a.off.perEnemyMax), put<float>(g_config, 0xb8, a.alreadyOn.perEnemyMin);
      put<float>(g_config, 0xbc, a.alreadyOn.perEnemyMax), put<float>(g_config, 0xc0, a.threshold);
      ActivationIn ain;
      ActivationEnemy enemies[64];
      ain.combatActive = CameraActive(s.combat, in);
      ain.speed = g_w.speed = marks ? Near({1.0f}, 12.0f) : r.f(12.0f);
      ain.hero = marks && r.chance(70) ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{r.f(300.0f), r.f(300.0f), r.f(300.0f)};
      ain.direction = marks && r.chance(60) ? Vec3{Near({-0.7f, 0.7f}, 1.0f), r.f(1.0f), 0.0f} : Vec3{r.f(1.0f), r.f(1.0f), r.f(1.0f)};
      std::memcpy(g_heroPos, &ain.hero, 12), std::memcpy(g_direction, &ain.direction, 12);
      ain.count = r.chance(10) ? 0 : int(r.next() % (r.chance(80) ? 5 : 65));
      ain.enemies = enemies;
      put<int32_t>(g_cm, 0x1420, ain.count);
      const float picked[4] = {a.off.perEnemyMin, a.off.perEnemyMax, a.alreadyOn.perEnemyMin, a.alreadyOn.perEnemyMax};
      for (int i = 0; i < ain.count; i++) {
        ActivationEnemy& e = enemies[i];
        e.present = g_w.actorPresent[i] = r.chance(92), e.rider = g_w.rider[i] = r.chance(8), e.placed = r.chance(95);
        // On the marks half: along x (so that the flat direction is exactly (1, 0) or (-1, 0)) at one of the config's distances.
        if (marks && r.chance(75)) {
          const float d = Near({picked[r.next() % 4]}, 40.0f);
          e.position = Vec3{ain.hero.x + (r.chance(50) ? d : -d), ain.hero.y, ain.hero.z};
        } else {
          e.position = Vec3{ain.hero.x + r.f(40.0f), ain.hero.y + r.f(10.0f), ain.hero.z + r.f(40.0f)};
        }
        e.slot = uint16_t(r.next()), e.serial = uint32_t(r.next());
        put<uint8_t*>(g_actors[i], 0, e.placed ? g_transforms[i] : nullptr), put<uint16_t>(g_actors[i], 8, e.slot), put<uint32_t>(g_actors[i], 0xc, e.serial);
        put<uint16_t>(g_actors[i], 0x88, uint16_t(r.next() % 2));
        std::memcpy(g_transforms[i] + 0x30, &e.position, 12);
      }
      alignas(16) uint8_t want[kCm];
      std::memcpy(want, g_cm, kCm);
      const ActivationOut got = ActivationWeigh(a, ain);
      put<uint8_t>(want, 0x142c, got.wanted), put<int32_t>(want, 0x1424, got.counted), put<uint32_t>(want, 0x1428, got.last);
      oWeigh(g_cm);
      k.eq_bytes({g_cm, kCm}, {want, kCm}, "0x105ba80 the manager", c);
      wantedYes += got.wanted, weighed += got.counted;
      (void)skippedBehind;
    }
    if (g_err) {
      std::printf("case %d: %d stub errors (line %d)\n", c, g_err, g_errLine);
      return 1;
    }
  }
  std::printf("0x1065590: requests none %llu, combat %llu, follow %llu; reasons", (unsigned long long)requests[0], (unsigned long long)requests[1],
              (unsigned long long)requests[2]);
  for (int b = 0; b < 9; b++) std::printf(" %#x:%llu", 1 << b, (unsigned long long)reasonSeen[b]);
  std::printf("\n0x105ba80: wanted on %llu cases, %llu enemies weighed\n", (unsigned long long)wantedYes, (unsigned long long)weighed);
  return k.report();
}
