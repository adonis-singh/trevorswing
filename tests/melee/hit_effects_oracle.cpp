// Oracle test of port/melee/hit_effects.cpp against Spider-Man2.exe (docs/re/hit-effects.md): the AnimImpactEventManager's vibration event 0xaf6f70 and camera
// shake 0xaf6870, and Camera2::CombatCameraHitEffects' move start 0x9d3570 (with 0x9d36c0, 0x9d33b0, 0x9d3420), its update 0x9d4930 (with the FOV state machine
// 0x9d4060 and the reset 0x9d3210), its end 0x9d3fe0, the lens 0x9d3df0, the joint tracking's sample 0x9d43b0 and the camera's turn 0x9d3e00 (with the solve
// 0x9d28e0 and the two rotations 0x311b050 / 0x311a840). The originals run on random manager, payload, move, config and component images (NaN,
// infinities, signed zeros included); the engine callees are stubs: the component lookups 0x29bd860 / 0x29bea20, the impact record 0x16eded0, the move 0xfbe2c0,
// the event post 0x2a3eea0, the shake spawn 0x3361a80, the camera node 0x2983930, the clip handle 0x28d2480 and record 0x28b6720, the clip's event lookup
// 0x3256dd0, the two event objects' constructors and destructors (0x20dedf0 / 0x20ed640 / 0x20dfba0, 0x3a79670 / 0x3a7afd0 / 0x3a798f0: the stub constructor
// writes the reflected fields the function reads, so the payload deserialization 0x309fe10 / 0x30a38f0 is not run), the handle resolve 0x29bd7b0 and the
// component's update-list and event calls 0x29ba130 / 0x29ba9f0 / 0x29ba930 / 0x29b9ef0, the joint's matrix 0x2b15dc0 and the clip's pose of it 0x28da300. The StateValue words 0x3676910 / 0x3676890, LinearStep 0x424bc0,
// ExpDecay 0x3113120 and the context read 0x9c97f0 run as they are. Compared: the component image, the posts and spawns, the lens.
// Usage: hit_effects_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "common.h"
#include "msm2/hit_effects.h"
#include "oracle.h"

using namespace msm2::hitfx;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_mgr[0x1730], g_actor[2][0x100], g_local[0x20], g_payload[0x100], g_move[0x200], g_def[0x480], g_event[0x200];
alignas(16) uint8_t g_comp[2][kSize], g_cfg[0x98], g_fov[8][0x40], g_joint[8][0x40];
alignas(16) uint8_t g_camera[0x40], g_node[0x40], g_tracked[0x100], g_camActor[0x100], g_animCtrl[0x80], g_record[0x440], g_mover[0x570], g_found[0x10],
    g_trackObj[0x160], g_context[0x57d0], g_anim[0x640], g_model[0x60], g_jointA[0x40], g_jointB[0x40];
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct World {
  bool hasPayload, hasMove, targetLocal;
  bool camera, node, tracked, record, track, impact, impactPayload, mover, context;
  bool model;
  uint32_t clipHandle;
} W;

struct Log {
  uint32_t id;
  uint64_t a, b;
};
std::vector<Log> g_log[2];
int g_run;
void L(uint32_t id, uint64_t a = 0, uint64_t b = 0) { g_log[g_run].push_back({id, a, b}); }
enum : uint32_t { kLPost = 1, kLSpawn, kLMove };

// ---- stubs
MSABI uint8_t* LookupOf(uint8_t* table, const void* cls, int delta) {
  uint8_t* actor = table - delta;
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  if ((*reinterpret_cast<uint16_t*>(actor + 0x88) != 0) != (delta == 0x80)) ERR;
  if (c == 0xb1eff90) {  // HeroLocal on the target
    if (actor != g_actor[1]) ERR;
    return W.targetLocal ? g_local : nullptr;
  }
  if (c == 0xba9e3a0) {  // the tracked actor's AnimControllerComponent
    if (actor != g_tracked) ERR;
    return g_animCtrl;
  }
  if (c == 0xae73370) {  // the camera actor's CombatCameraMover
    if (actor != g_camActor) ERR;
    return W.mover ? g_mover : nullptr;
  }
  ERR;
  return nullptr;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x80); }
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x58); }
uint8_t* g_impactAt;  // the SyncedAnimImpactEvent object 0x9d36c0 built (on its stack)
MSABI uint8_t* s_record(uint8_t* rec) {  // 0x16eded0: an impact record's payload, or the SyncedAnimImpactEvent object's
  if (rec == g_impactAt) return W.impactPayload ? g_payload : nullptr;
  if (rec < g_mgr || rec >= g_mgr + sizeof g_mgr) ERR;
  return W.hasPayload ? g_payload : nullptr;
}
MSABI uint8_t* s_move(uint8_t* handlePtr) {  // 0xfbe2c0
  L(kLMove);
  (void)handlePtr;
  return W.hasMove ? g_move : nullptr;
}
MSABI uint8_t* s_send(void* rcx, uint64_t key, uint64_t handle, uint32_t* r9, uint64_t a5, uint64_t a6, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {  // 0x2a3eea0
  if (*r9 != uint32_t(handle) || reinterpret_cast<uint64_t>(rcx) - g_base != 0xbb51c20 || uint32_t(a5) != 1) ERR;
  (void)a6;
  std::memset(g_event, 0, sizeof g_event);
  L(kLPost, uint32_t(key), uint32_t(handle));
  return g_event;
}
MSABI uint32_t* s_spawn(uint32_t* out, int32_t which, uint64_t asset, uint64_t params) {  // 0x3361a80
  if (which != -1 || params != 0) ERR;
  L(kLSpawn, asset);
  *out = 0;
  return out;
}
MSABI uint8_t* s_cameraNode(uint8_t* camera) {  // 0x2983930
  if (camera != g_camera) ERR;
  return W.node ? g_node : nullptr;
}
MSABI void s_handleGet(uint8_t* slot, uint32_t* out, uint64_t z) {  // 0x28d2480(animCtrl + 0x70, &out, 0)
  if (slot != g_animCtrl + 0x70 || z) ERR;
  *out = W.clipHandle;
}
MSABI uint8_t* s_registry(const void* table, uint32_t id) {  // 0x28b6720(0xba9da60, id)
  if (reinterpret_cast<uint64_t>(table) - g_base != 0xba9da60) ERR;
  (void)id;
  return W.record ? g_record : nullptr;
}
MSABI uint8_t* s_findEvent(uint8_t* actor, uint8_t* record, uint32_t key) {  // 0x3256dd0
  if (actor != g_tracked || record != g_record) ERR;
  if (key == 0x9ea2ec8c) return W.track ? g_found : nullptr;
  if (key == 0x5c8c0ec0) return W.impact ? g_found : nullptr;
  ERR;
  return nullptr;
}
MSABI void s_nothing() {}
void* g_vtable[16];
MSABI uint8_t* s_trackCtor(uint8_t* obj) {  // 0x20dedf0: a MeleeCameraTrackJointEvent with the fields the function reads
  std::memcpy(obj, g_trackObj, sizeof g_trackObj);
  void* vt = g_vtable;
  std::memcpy(obj, &vt, 8);
  return obj;
}
MSABI uint8_t* s_impactCtor(uint8_t* obj) {  // 0x3a79670: 0x16eded0 is then asked for this object's payload
  g_impactAt = obj;
  void* vt = g_vtable;
  std::memcpy(obj, &vt, 8);
  return obj;
}
MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the component's handles: +0x68 the camera node, +0x6c the context blender, +0x70 the AnimController
  for (auto& c : g_comp) {
    const uint8_t* h = reinterpret_cast<uint8_t*>(handle);
    if (h == c + kContext) return W.context ? g_context : nullptr;
    if (h == c + kNode) return W.node ? g_node : nullptr;
    if (h == c + kAnimController) return g_anim;
  }
  ERR;
  return nullptr;
}
MSABI void s_jointMatrix(uint8_t* model, uint8_t* out, uint32_t hash) {  // 0x2b15dc0: the joint's matrix
  if (model != (W.model && g_model[0x5f] == 0 ? g_model : nullptr) || hash != 0x6fa4c3e9) ERR;  // the model only while its +0x5f is 0
  std::memcpy(out, g_jointA, 0x40);
}
MSABI void s_clipPose(uint8_t* record, uint8_t* out, uint8_t* model, float time, uint32_t hash, uint64_t) {  // 0x28da300: the clip's own pose of the joint
  if (record != g_record || model != (W.model && g_model[0x5f] == 0 ? g_model : nullptr) || hash != 0x6fa4c3e9) ERR;
  if (__builtin_bit_cast(uint32_t, time) != __builtin_bit_cast(uint32_t, get<float>(g_record, 0x400) * get<float>(g_record, 0x3f4))) ERR;
  std::memcpy(out, g_jointB, 0x40);
}
MSABI uint64_t s_zero() { return 0; }

double g_clock, g_clock6f8;
struct PortEnv final : Env {
  float Clock(uint8_t flags) override { return float((flags & 4) ? g_clock6f8 : g_clock); }
};

Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
uint32_t U() { return uint32_t(g_rng->next()); }
void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}
uint32_t Handle(const uint8_t* a) { return (get<uint16_t>(a, 8) & 0x7ffu) << 20 | (get<uint32_t>(a, 0xc) & 0xfffffu); }

// The config image in MSM2's layout and the port's Config of it.
Config g_config;
uint32_t g_names[12];
void RandomConfig() {
  Rng& r = *g_rng;
  RandomBytes(g_cfg, sizeof g_cfg);
  g_config = {};
  const uint32_t nf = uint32_t(r.next() % 9), nj = uint32_t(r.next() % 9);
  for (uint32_t i = 0; i < 8; i++) {
    RandomBytes(g_fov[i], 0x40);
    RandomBytes(g_joint[i], 0x40);
    put<uint32_t>(g_fov[i], 0x14, g_names[r.next() % 12]);
    put<uint32_t>(g_joint[i], 0x14, g_names[r.next() % 12]);
    for (int o : {0x18, 0x28, 0x2c, 0x30, 0x34}) put<float>(g_fov[i], o, F(20.0f));
    g_fov[i][0x1c] = uint8_t(r.chance(40) ? r.next() : 0);
    for (int o : {0x18, 0x1c, 0x20, 0x24, 0x2c, 0x30}) put<float>(g_joint[i], o, F(5.0f));
    g_joint[i][0x29] = uint8_t(r.chance(40) ? r.next() : 0);
    if (i < nf) g_config.fov.push_back({get<uint32_t>(g_fov[i], 0x14), get<float>(g_fov[i], 0x18), g_fov[i][0x1c], get<float>(g_fov[i], 0x28), get<float>(g_fov[i], 0x2c), get<float>(g_fov[i], 0x30), get<float>(g_fov[i], 0x34)});
    if (i < nj) g_config.joint.push_back({get<uint32_t>(g_joint[i], 0x14), get<float>(g_joint[i], 0x18), get<float>(g_joint[i], 0x1c), get<float>(g_joint[i], 0x20), get<float>(g_joint[i], 0x24), g_joint[i][0x28], g_joint[i][0x29], get<float>(g_joint[i], 0x2c), get<float>(g_joint[i], 0x30)});
  }
  put<uint64_t>(g_cfg, 0x30, reinterpret_cast<uint64_t>(g_fov));  // 0x3098730: a non-negative qword is the array's address
  put<uint32_t>(g_cfg, 0x38, nf);
  put<uint64_t>(g_cfg, 0x40, reinterpret_cast<uint64_t>(g_joint));
  put<uint32_t>(g_cfg, 0x48, nj);
  for (int o : {0x58, 0x5c, 0x60, 0x64, 0x70, 0x74, 0x88, 0x8c, 0x90}) put<float>(g_cfg, o, F(3.0f));
  g_config.relStart = get<float>(g_cfg, 0x58), g_config.blendIn = get<float>(g_cfg, 0x5c), g_config.relEnd = get<float>(g_cfg, 0x60), g_config.blendOut = get<float>(g_cfg, 0x64);
  g_config.resetGain = get<float>(g_cfg, 0x70), g_config.resetRollGain = get<float>(g_cfg, 0x74);
  g_config.phaseStart = get<float>(g_cfg, 0x88), g_config.phaseFull = get<float>(g_cfg, 0x8c), g_config.phasePercent = get<float>(g_cfg, 0x90);
}

void RandomComponent() {
  Rng& r = *g_rng;
  uint8_t* c = g_comp[0];
  RandomBytes(c, kSize);
  put<uint64_t>(c, 0x48, reinterpret_cast<uint64_t>(g_cfg));
  for (int o : {0xb0, 0xb4, 0xb8, 0x110, 0x11c, 0xdc, 0xe0, 0xe4, 0xe8, 0xec, 0xf0, 0xf4, 0xf8, 0xfc}) put<float>(c, o, r.chance(15) ? 0.00005f : F(2.0f));
  c[kTrackHold] = uint8_t(r.chance(20));
  const bool returned = r.chance(10);  // everything back at rest: the reset's case
  if (returned)
    for (int o : {0xb4, 0xb8, 0x110, 0xe0}) put<float>(c, o, r.uni(-0.00009f, 0.00009f));
  for (size_t s : {kJointState, kFovState}) {
    c[s] = uint8_t(returned ? 0 : r.chance(85) ? r.next() % 4 : r.next());
    c[s + 2] = uint8_t((r.chance(50) ? 1 : 0) | (r.chance(20) ? 4 : 0));  // the flags: set once, the clock 0xc10e6f8 instead of 0xc10e6e0
    put<float>(c, s + 4, float(g_clock) - std::fabs(F(1.0f)));
  }
  std::memcpy(g_comp[1], c, kSize);
}

// The joint tracking's world: the controller's two transforms, the joint's two sources, the tracked actor's matrix, the component's samples and scales, the
// config's four numbers. special: any float (NaN, infinities, signed zeros), else finite ones.
void RandomTracking(bool special) {
  Rng& r = *g_rng;
  const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
  RandomBytes(g_anim, sizeof g_anim);
  for (size_t o = 0x5b4; o < 0x628; o += 4) put<float>(g_anim, o, f(2.0f));
  for (uint8_t* m : {g_jointA, g_jointB, g_model})
    for (int q = 0; q < 16; q++) put<float>(m, size_t(4 * q), f(3.0f));
  g_model[0x5f] = uint8_t(r.chance(85) ? 0 : r.next());
  W.model = r.chance(90);
  put<uint64_t>(g_tracked, 0, W.model ? reinterpret_cast<uint64_t>(g_model) : 0);
  put<uint64_t>(g_node, 0x10, reinterpret_cast<uint64_t>(g_tracked));
  uint8_t* c = g_comp[0];
  for (size_t o : {size_t(0x7c), size_t(0x80), size_t(0x84), size_t(0x88), size_t(0x8c), size_t(0x90), size_t(0x94), size_t(0x98), size_t(0x9c), size_t(0xa0), size_t(0xa4), size_t(0xa8)}) put<float>(c, o, f(2.0f));
  for (size_t o : {kTrackYaw, kTrackPitch, kRoll, kYawScale, kPitchScale, kRollScale, kMaxRoll}) put<float>(c, o, f(2.0f));
  c[kStepSet] = uint8_t(r.chance(75) ? 1 : r.chance(50) ? 0 : r.next());
  c[kSampled] = uint8_t(r.chance(75) ? 1 : r.chance(50) ? 0 : r.next());
  c[kCameraSpace] = uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next());
  c[kTrackHold] = uint8_t(r.chance(20));
  c[kJointState] = uint8_t(r.chance(85) ? 2 : r.next() % 3);
  std::memcpy(g_comp[1], c, kSize);
  for (int o : {0x68, 0x6c, 0x74, 0x78}) put<float>(g_cfg, size_t(o), f(4.0f));
  if (r.chance(40)) put<float>(g_cfg, 0x68, r.uni(100.0f, 2000.0f));  // the install's 1000: the angles pass unclamped
  g_config.maxDegreesPerFrame = get<float>(g_cfg, 0x68), g_config.yawSpeedToRoll = get<float>(g_cfg, 0x6c);
  g_config.resetRollGain = get<float>(g_cfg, 0x74), g_config.minDistance = get<float>(g_cfg, 0x78);
}

Gate RandomGate(uint8_t bit) {
  Rng& r = *g_rng;
  RandomBytes(g_mgr, sizeof g_mgr);
  for (auto& a : g_actor) {
    RandomBytes(a, sizeof a);
    put<uint16_t>(a, 0x88, r.chance(50) ? uint16_t(1 + U() % 5) : uint16_t(0));
  }
  Gate g;
  g.enabled = r.chance(85), g.ownerLocalHero = r.chance(60), g.owner = r.chance(90), g.target = r.chance(85), g.targetLocalHero = r.chance(50);
  g_mgr[0x1188] = uint8_t((g_mgr[0x1188] & ~bit) | (g.enabled ? bit : 0));
  g_mgr[0x1189] = uint8_t((g_mgr[0x1189] & ~4) | (g.ownerLocalHero ? 4 : 0));
  put<uint64_t>(g_mgr, 0x10, g.owner ? reinterpret_cast<uint64_t>(g_actor[0]) : 0);
  W.targetLocal = g.targetLocalHero;
  W.hasPayload = r.chance(75);
  W.hasMove = r.chance(85);
  RandomBytes(g_payload, sizeof g_payload);
  RandomBytes(g_move, sizeof g_move);
  RandomBytes(g_def, sizeof g_def);
  put<uint64_t>(g_move, 0x90, reinterpret_cast<uint64_t>(g_def));
  g_payload[0xc8] = uint8_t(r.chance(50) ? 0 : r.next());
  put<uint32_t>(g_payload, 0xcc, r.chance(70) ? uint32_t(r.next() % 5) : U());
  put<uint32_t>(g_def, 0x420, r.chance(70) ? uint32_t(r.next() % 5) : U());
  put<uint32_t>(g_payload, 0x4c, r.chance(80) ? uint32_t(r.next() % 6) : U());
  put<uint64_t>(g_payload, 0xdc, r.chance(40) ? 0 : r.chance(50) ? (r.next() | 0x8000000000000000ull) : (r.next() & 0x7fffffffffffffffull));
  return g;
}

bool SameLogs() {
  bool same = g_log[0].size() == g_log[1].size();
  for (size_t q = 0; same && q < g_log[0].size(); q++) {
    const Log &x = g_log[0][q], &y = g_log[1][q];
    same = x.id == y.id && x.a == y.a && x.b == y.b;
  }
  return same;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"hit_effects_oracle"};
  Rng r(47);
  g_rng = &r;
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29bea20, (const void*)&s_look58);
  e.patch_jump(0x16eded0, (const void*)&s_record);
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x2a3eea0, (const void*)&s_send);
  e.patch_jump(0x3361a80, (const void*)&s_spawn);
  e.patch_jump(0x2983930, (const void*)&s_cameraNode);
  e.patch_jump(0x28d2480, (const void*)&s_handleGet);
  e.patch_jump(0x28b6720, (const void*)&s_registry);
  e.patch_jump(0x3256dd0, (const void*)&s_findEvent);
  e.patch_jump(0x20dedf0, (const void*)&s_trackCtor);
  e.patch_jump(0x3a79670, (const void*)&s_impactCtor);
  for (uint64_t rva : {0x20ed640ull, 0x20dfba0ull, 0x3a7afd0ull, 0x3a798f0ull, 0x29ba130ull, 0x29ba9f0ull, 0x29ba930ull, 0x29b9ef0ull}) e.patch_jump(rva, (const void*)&s_nothing);
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0x2b15dc0, (const void*)&s_jointMatrix);
  e.patch_jump(0x28da300, (const void*)&s_clipPose);
  for (uint64_t rva : {0x2b16f20ull, 0x2af4760ull}) e.patch_jump(rva, (const void*)&s_zero);
  for (auto& v : g_vtable) v = (void*)&s_nothing;
  // The four static shake configs of 0xaf6870 (their guards count as initialised: common.h's thread block).
  const uint64_t kShake[4] = {0x1111000000000001ull, 0x1111000000000002ull, 0x1111000000000003ull, 0x1111000000000004ull};
  for (int i = 0; i < 4; i++) e.ref<uint64_t>(0xae906c8 + 0x10 * uint64_t(i)) = kShake[i];
  e.ref<uint8_t>(0xae768a0) = 0;  // the component's debug text
  // The static identity matrix .data 0xa019980 (the tracked actor's matrix when it has none): the game's initializers fill it; the file has its first float only.
  const float identity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  std::memcpy(e.at(0xa019980), identity, sizeof identity);
  const auto oVibration = o.fn<MSABI void (*)(void*, uint32_t, void*)>(0xaf6f70);
  const auto oShake = o.fn<MSABI void (*)(void*, uint32_t, void*)>(0xaf6870);
  const auto oMoveStart = o.fn<MSABI uint8_t (*)(void*, void*, uint32_t)>(0x9d3570);
  const auto oUpdate = o.fn<MSABI uint8_t (*)(void*, float)>(0x9d4930);
  const auto oEnd = o.fn<MSABI void (*)(void*)>(0x9d3fe0);
  const auto oLens = o.fn<MSABI float (*)(const void*, float)>(0x9d3df0);
  const auto oTrack = o.fn<MSABI void (*)(void*)>(0x9d43b0);
  const auto oTurn = o.fn<MSABI void* (*)(void*, void*, float, const void*)>(0x9d3e00);
  // The name tables the start reads: the ImpactLevel names ([0xa77f8e0] +0x20) and the selector tags' ([0xaa4d5f0] +0x20).
  static uint8_t levelEnum[0x30], tagEnum[0x30];
  static uint32_t levelNames[5], tagNames[35];
  put<uint64_t>(levelEnum, 0x20, reinterpret_cast<uint64_t>(levelNames));
  put<uint64_t>(tagEnum, 0x20, reinterpret_cast<uint64_t>(tagNames));
  e.ref<uint64_t>(0xa77f8e0) = reinterpret_cast<uint64_t>(levelEnum);
  e.ref<uint64_t>(0xaa4d5f0) = reinterpret_cast<uint64_t>(tagEnum);
  double& clock = e.ref<double>(0xc10e6e0);
  double& clock6f8 = e.ref<double>(0xc10e6f8);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int counts[7] = {}, posts = 0, spawns = 0, kicks = 0, phased = 0, resets = 0, states[5] = {}, steps = 0, solved = 0, cameraSpace = 0;
  for (int i = 0; i < n; ++i) {
    W = {};
    for (auto& l : g_log) l.clear();
    g_clock = clock = 100.0 + double(r.next() % 100000) * 0.01;
    g_clock6f8 = clock6f8 = 50.0 + double(r.next() % 100000) * 0.01;
    g_names[0] = 0;
    for (int q = 1; q < 12; q++) g_names[q] = U() | 1;
    for (int q = 0; q < 5; q++) levelNames[q] = g_names[r.next() % 12];
    for (int q = 0; q < 35; q++) tagNames[q] = g_names[r.next() % 12];
    const int kind = int(r.next() % 100);
    const bool special = r.chance(25);  // NaN, infinities and signed zeros among the tracking's matrices and vectors too
    PortEnv env;
    if (kind < 10) {  // 0xaf6f70
      counts[0]++;
      const Gate g = RandomGate(0x20);
      const uint32_t rec = uint32_t(r.next() % 12);
      g_run = 0;
      oVibration(g_mgr, rec, g.target ? g_actor[1] : nullptr);
      const bool posted = !g_log[0].empty() && g_log[0].back().id == kLPost;
      const uint32_t level = get<uint32_t>(g_event, 0x138);
      const uint64_t f8 = get<uint64_t>(g_event, 8), f18 = get<uint64_t>(g_event, 0x18);
      g_run = 1;
      const Vibration v = ImpactVibration(g, W.hasPayload ? g_payload : nullptr, W.hasMove ? g_def : nullptr);
      if (v.moveRead) L(kLMove);
      if (v.to != Receiver::None) L(kLPost, 0x6845dc9d, Handle(g_actor[v.to == Receiver::Owner ? 0 : 1]));
      k.eq_u32(SameLogs(), 1, "0xaf6f70 calls", uint64_t(i));
      if (posted) {
        posts++;
        k.eq_u32(v.level, level, "0xaf6f70 level", uint64_t(i));
        k.eq_u32(uint32_t(f8 == 0x200 && f18 == 0x200), 1, "0xaf6f70 event flags", uint64_t(i));
      }
    } else if (kind < 20) {  // 0xaf6870
      counts[1]++;
      const Gate g = RandomGate(0x10);
      const uint32_t rec = uint32_t(r.next() % 12);
      g_run = 0;
      oShake(g_mgr, rec, g.target ? g_actor[1] : nullptr);
      g_run = 1;
      const Shake s = ImpactShake(g, W.hasPayload ? g_payload : nullptr);
      if (s.spawn) L(kLSpawn, s.level ? kShake[s.level - 1] : s.asset), spawns++;
      k.eq_u32(SameLogs(), 1, "0xaf6870 spawn", uint64_t(i));
    } else if (kind < 40) {  // 0x9d3570 / 0x9d36c0
      counts[2]++;
      RandomConfig();
      RandomComponent();
      W.hasMove = r.chance(92);
      W.camera = r.chance(95), W.node = r.chance(95), W.tracked = r.chance(95), W.record = r.chance(92);
      W.track = r.chance(30), W.impact = r.chance(70), W.impactPayload = r.chance(85), W.mover = r.chance(70);
      W.clipHandle = U();
      for (uint8_t* p : {g_camera, g_node, g_tracked, g_camActor, g_animCtrl, g_record, g_mover, g_found, g_trackObj, g_payload, g_move, g_def}) RandomBytes(p, 0x40);
      RandomBytes(g_record + 0x400, 0x40);
      RandomBytes(g_trackObj + 0x130, 0x30);
      RandomBytes(g_def + 0x340, 0x60);
      RandomBytes(g_move + 0xc0, 0x20);
      put<uint64_t>(g_move, 0x90, reinterpret_cast<uint64_t>(g_def));
      put<uint64_t>(g_camera, 0x10, reinterpret_cast<uint64_t>(g_camActor));
      put<uint64_t>(g_node, 0x10, W.tracked ? reinterpret_cast<uint64_t>(g_tracked) : 0);
      for (uint8_t* a : {g_tracked, g_camActor}) put<uint16_t>(a, 0x88, r.chance(50) ? uint16_t(1 + U() % 5) : uint16_t(0));
      put<uint64_t>(g_found, 0, r.next() & ~1ull);  // bit 0: a serialized payload follows (not run)
      put<float>(g_found, 8, r.chance(70) ? std::fabs(F(1.0f)) : F(1.0f));
      put<float>(g_mover, 0x568, F(6.0f));
      // The move's camera properties: levels inside the enum, the name one of the config's or none.
      uint8_t* cam = g_def + 0x348;
      for (int off : {0x28, 0x30, 0x38}) cam[off] = uint8_t(r.chance(50) ? 0 : r.next());
      for (int off : {0x2c, 0x34}) put<int32_t>(cam, size_t(off), int32_t(r.next() % 5));
      put<uint32_t>(g_def, 0x34, g_names[r.next() % 12]);
      put<uint32_t>(g_record, 0, g_names[r.next() % 12]);
      g_trackObj[0x138] = uint8_t(r.chance(50) ? 0 : r.next());
      put<uint32_t>(g_trackObj, 0x14c, g_names[r.next() % 12]);
      put<int32_t>(g_trackObj, 0x150, int32_t(r.next() % 5));
      put<int32_t>(g_payload, 0x4c, int32_t(r.next() % 5));
      const bool fovOn = r.chance(85), jointOn = r.chance(85), rollOn = r.chance(85);
      e.ref<uint8_t>(0x9937488) = fovOn, e.ref<uint8_t>(0x993748a) = jointOn, e.ref<uint8_t>(0x9937489) = rollOn;
      const uint32_t move = U();
      g_run = 0;
      const uint8_t ret = oMoveStart(g_comp[0], W.camera ? g_camera : nullptr, move);
      g_run = 1;
      uint8_t* c = g_comp[1];
      bool started = false;
      put<uint32_t>(c, kMove, move);
      if (W.hasMove) {
        StartIn in;
        MoveStart(c, g_config, move, g_def, get<uint64_t>(g_move, 0xd0), tagNames[9], tagNames[3], &in);
        if (W.camera && W.node && W.tracked && W.record) {
          in.cameraNode = get<uint32_t>(g_node, 0x1c);
          in.animController = get<uint32_t>(g_animCtrl, 0x1c);
          in.clipName = get<uint32_t>(g_record, 0), in.clipId = get<uint32_t>(g_record, 0x42c);
          in.trackEvent = W.track, in.useNamedEntry = g_trackObj[0x138] != 0, in.trackName = get<uint32_t>(g_trackObj, 0x14c), in.trackLevel = get<int32_t>(g_trackObj, 0x150);
          in.impactEvent = W.impact, in.impactPayload = W.impactPayload, in.impactLevel = get<int32_t>(g_payload, 0x4c);
          in.eventTime = get<float>(g_found, 8);
          in.mover = W.mover, in.distance = get<float>(g_mover, 0x568);
          in.fovOn = fovOn, in.jointOn = jointOn, in.rollOn = rollOn;
          std::memcpy(in.levelName, levelNames, sizeof levelNames);
          const uint32_t phaseBefore = get<uint32_t>(c, kPhase), nameBefore = get<uint32_t>(c, kFovName);
          Start(c, g_config, in, env);
          started = true;
          const bool entry = get<uint32_t>(c, kPhase) != phaseBefore || get<uint32_t>(c, kFovName) != nameBefore;  // the entry branch wrote its words
          kicks += entry;
          phased += entry && get<float>(c, kPhase) != 1.0f;
        }
      }
      k.eq_u32(ret, started, "0x9d3570 result", uint64_t(i));
      k.eq_bytes({g_comp[1], kSize}, {g_comp[0], kSize}, "0x9d3570", uint64_t(i));
    } else if (kind < 62) {  // 0x9d4930
      counts[3]++;
      RandomConfig();
      RandomComponent();
      W.record = r.chance(90), W.context = r.chance(80);
      RandomBytes(g_record, 0x10);
      put<uint32_t>(g_record, 4, (U() & ~0x200000u) | (r.chance(8) ? 0x200000u : 0));
      put<float>(g_record, 0x400, r.chance(80) ? std::fabs(F(1.0f)) : F(1.0f));
      put<float>(g_record, 0x3f4, r.chance(80) ? std::fabs(F(2.0f)) : F(2.0f));
      put<uint32_t>(g_context, 0x57c8, r.chance(85) ? 0 : U());
      const bool hasConfig = r.chance(95);
      for (auto& c : g_comp) put<uint64_t>(c, 0x48, hasConfig ? reinterpret_cast<uint64_t>(g_cfg) : 0);
      // Times around the state machine's edges: the clip a little before or after the blend's start, its end and the hold's end.
      if (r.chance(60)) {
        uint8_t* c = g_comp[0];
        const float impact = std::fabs(F(1.0f)), rs = r.uni(-0.1f, 0.2f), bi = r.uni(0.0f, 0.2f), re = r.uni(0.1f, 0.8f);
        put<float>(c, kImpactTime, impact), put<float>(c, kRelStart, rs), put<float>(c, kBlendIn, bi), put<float>(c, kRelEnd, re), put<float>(c, kBlendOut, r.uni(0.0f, 1.5f));
        const float edges[] = {impact + rs, impact + rs + bi, impact + re, impact + rs + 0.5f * bi};
        put<float>(g_record, 0x400, edges[r.next() % 4] + (r.chance(30) ? 0.0f : r.uni(-0.05f, 0.05f)));
        put<float>(g_record, 0x3f4, 1.0f);
        std::memcpy(g_comp[1], c, kSize);
      }
      const float dt = r.chance(60) ? dts[r.next() % 9] : F(0.05f);
      states[g_comp[0][kFovState] < 4 ? g_comp[0][kFovState] : 4]++;
      g_run = 0;
      oUpdate(g_comp[0], dt);
      const float lensExe = oLens(g_comp[0], 1.3962634f);
      g_run = 1;
      UpdateIn in;
      in.clip = W.record, in.clipFlags = get<uint32_t>(g_record, 4), in.clipTime = get<float>(g_record, 0x400) * get<float>(g_record, 0x3f4);
      in.hasConfig = hasConfig, in.context = W.context, in.contextCustom = get<uint32_t>(g_context, 0x57c8);
      Update(g_comp[1], dt, in, env);
      resets += get<float>(g_comp[1], kPhase) == 1.0f && get<float>(g_comp[1], kImpactTime) == -1.0f && get<uint32_t>(g_comp[1], kFov) == 0;
      k.eq_bytes({g_comp[1], kSize}, {g_comp[0], kSize}, "0x9d4930", uint64_t(i));
      k.eq_u32(__builtin_bit_cast(uint32_t, Lens(g_comp[1], 1.3962634f)), __builtin_bit_cast(uint32_t, lensExe), "0x9d3df0", uint64_t(i));
    } else if (kind < 66) {  // 0x9d3fe0
      counts[4]++;
      RandomComponent();
      g_run = 0;
      oEnd(g_comp[0]);
      g_run = 1;
      End(g_comp[1], env);
      k.eq_bytes({g_comp[1], kSize}, {g_comp[0], kSize}, "0x9d3fe0", uint64_t(i));
    } else if (kind < 82) {  // 0x9d43b0
      counts[5]++;
      RandomConfig();
      RandomComponent();
      RandomTracking(special);
      W.record = r.chance(92), W.node = true;
      RandomBytes(g_record, 0x10);
      put<uint32_t>(g_record, 4, (U() & ~0x300000u) | (r.chance(15) ? 0x100000u << (r.next() % 2) : 0));
      put<float>(g_record, 0x400, F(1.0f)), put<float>(g_record, 0x3f4, F(2.0f));
      const uint32_t mode = r.chance(15) ? 2 : uint32_t(r.next() % 4);
      e.ref<uint32_t>(0x9efc0e4) = mode;
      g_run = 0;
      oTrack(g_comp[0]);
      g_run = 1;
      TrackIn in;
      in.clip = W.record, in.animFlags = get<uint32_t>(g_anim, 0x48);
      const uint8_t* jm = ((get<uint32_t>(g_record, 4) & 0x300000u) || mode == 2) ? g_jointB : g_jointA;
      in.joint = {get<float>(jm, 0x30), get<float>(jm, 0x34), get<float>(jm, 0x38)};
      std::memcpy(&in.qa, g_anim + 0x5b4, 16), std::memcpy(&in.pa, g_anim + 0x5c4, 12);
      std::memcpy(&in.qb, g_anim + 0x5d4, 16), std::memcpy(&in.pb, g_anim + 0x5e4, 12);
      Track(g_comp[1], in);
      steps += g_comp[1][kStepSet] != 0;
      k.eq_bytes({g_comp[1], kSize}, {g_comp[0], kSize}, "0x9d43b0", uint64_t(i));
    } else {  // 0x9d3e00 with 0x9d28e0, 0x311b050, 0x311a840
      counts[6]++;
      RandomConfig();
      RandomComponent();
      RandomTracking(special);
      W.node = r.chance(95);
      alignas(32) static uint8_t camera[0x40], outExe[0x40];
      for (int q = 0; q < 16; q++) put<float>(camera, size_t(4 * q), special ? F(3.0f) : r.uni(-3.0f, 3.0f));
      const float dt = r.chance(70) ? dts[r.next() % 9] : (special ? F(0.05f) : r.uni(0.0f, 0.05f));
      const bool pending = g_comp[0][kStepSet] != 0;
      g_run = 0;
      std::memset(outExe, 0xcc, sizeof outExe);
      oTurn(g_comp[0], outExe, dt, camera);
      g_run = 1;
      SolveIn in;
      in.node = W.node;
      if (W.model) std::memcpy(&in.hero, g_model, 0x40);
      else in.hero = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      std::memcpy(&in.camera, camera, 0x40);
      const msm2::Mat4 out = Turn(g_comp[1], g_config, dt, in);
      solved += pending && g_comp[1][kStepSet] == 0;
      cameraSpace += pending && g_comp[1][kStepSet] == 0 && g_comp[1][kCameraSpace] != 0;
      k.eq_bytes({g_comp[1], kSize}, {g_comp[0], kSize}, "0x9d3e00 component", uint64_t(i));
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 0x40}, {outExe, 0x40}, "0x9d3e00 matrix", uint64_t(i));
    }
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d 0xaf6f70 (%d posted), %d 0xaf6870 (%d spawned), %d 0x9d3570 (%d took a FOV entry, %d of them phased out), %d 0x9d4930 (FOV state 0/1/2/3/other %d/%d/%d/%d/%d, %d resets), %d 0x9d3fe0, %d 0x9d43b0 (%d left a step), %d 0x9d3e00 (%d solved a step, %d of them in camera space)\n",
               n, counts[0], posts, counts[1], spawns, counts[2], kicks, phased, counts[3], states[0], states[1], states[2], states[3], states[4], resets, counts[4], counts[5], steps, counts[6], solved, cameraSpace);
  return k.report();
}
