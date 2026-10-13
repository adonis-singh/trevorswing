// Oracle test of port/camera/combat_camera.cpp against Spider-Man2.exe (docs/re/combat-camera.md): Camera2::CombatCameraMover's distance step 0x996a50
// with the fit distance's hysteresis 0x996fc0; the solve's framing push 0x993100 with its frustum 0x994f50, planes 0x9945e0 and plane push 0x9941f0
// (the last two also on their own); the solve vf23 0x990870 whole; the zoom entry pick 0x996910; vf20 0x990f30 (its base 0x3343200 a stub). The originals run on random mover, blender, config, camera, viewport, actor and
// component images (NaN, infinities, signed zeros included). Stubs: the handle resolve 0x29bd7b0 (the blender, the camera, the hit effects, the
// component at +0xff0), the camera's node 0x2983930, the default viewport 0x2c97530, the actor's position 0x29ba760 and component lookups 0x29bd860 /
// 0x29bea20, the camera collision 0x334ae60 (it answers a random length and scale and logs its arguments; CameraCollision_Update has its own oracle)
// and the node's position 0x2cf6a30 (logged). The blender's getters 0x9c9c40 / 0x9c9b80 / 0x9c9710 / 0x9c9760, ExpDecay 0x3113120, the hit effects'
// lens 0x9d3df0, the camera's lens 0x2983b20, the yaw / pitch direction 0x3128ae0 / 0x3128d80, the offset component's 0x3333a70 / 0x3333fc0 and the
// CRT's tanf run as they are. Compared: the mover image, the pivot, the planes, the camera's lens, the offset component, the collision's arguments,
// the position.
// And vf13's last step 0x996b40 with the height limit 0x993460 (a fifth as many cases again, after the others): the collision source. Stubs: the
// target's vf11 (the hero's matrix) and actor, the actor's components 0xc22b320 and 0xb1f1e20 (its vf12), the actor's position 0x378800, the
// component at the mover's handle +0xfec; the blender's getter 0x9c9740 runs.
// And vf13's other two steps and the frame points (round thirteen; each a fifth as many cases again): 0x9975b0 (the framing targets; stubs: the actor
// of a handle 0x28a8970, the main target's place 0x9952d0, the framing target component's add 0x28a42c0; the three components' predicates 0x9d8a90 /
// 0x9d8ab0 / 0x9d9300 / 0x9d6e30 / 0xf271a0 / 0xf27050 and the engine's atan2 run as they are, the port's inputs of them are the exe's own answers),
// 0x997ea0 (the pivot; stubs: the node's vf11, the camera actor's place 0x3333780; ProfileStep, ExpDecay, tanf, the blender's getters, 0x3333910,
// 0x9d5ea0 and 0x993460 run), 0x997470 and 0x992d10 (stubs: the joints' matrices 0x2b15fe0 / 0x2b15dc0 and Mat4_Mul, which answers the joint's).
// And the zoom-to-fit rules' frame 0x998350 with 0x994b50 (round fourteen; a fifth as many cases again): the rules' conditions 0x996760 and actions
// 0x993500 are stubs that answer from the case and log their calls (they are not ported); the rule arrays' getters, the framing frustum 0x994f50 and
// the planes 0x9945e0 run. Compared: the mover, the rules' bytes (their DebugState), the order of the stubs' calls; 0x994b50 also on its own.
// Usage: combat_camera_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;
using msm2::Vec3;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_mover[2][kMoverSize], g_blender[0x8ed8], g_entry[0x88], g_speed[0x20], g_camera[2][0x80], g_viewport[0x420], g_config[0x830];
alignas(16) uint8_t g_hitfx[0x120], g_pitch[0x400], g_node[0x40], g_actor[0x100], g_xf[0x80], g_offset[2][0x60], g_limits[0x300], g_target[0x20], g_targetActor[0x20], g_zero[0x10];
alignas(16) uint8_t g_entries[8][0x88];
uint64_t g_base;
int g_err, g_errLine, g_baseCalls;
#define ERR (g_err++, g_errLine = __LINE__)

// The collision source's scene: the target (the hero), its actor and two components, the ground component at the mover's handle +0xfec.
alignas(16) uint8_t g_hero[0x20], g_heroActor[0x100], g_offsetComp[0x100], g_stateComp[0x10], g_ground[0x480];
alignas(16) float g_heroMatrix[16], g_heroPosition[4];
uint64_t g_heroVtable[16], g_stateVtable[16];
struct SourceWorld {
  bool offsetComp, stateComp, ground;
  uint8_t held;
} S;
struct World {
  bool node, offsetComp, actorNode;
  Vec3 collOut;
  float collScale;
} W;
struct Log {
  uint32_t id;
  float v[12];
};
std::vector<Log> g_log[2];
enum : uint32_t { kLCollide = 1, kLPosition };

// ---- round thirteen's scenes: the framing targets, the pivot, the frame points ----
alignas(16) uint8_t g_lock[0x100], g_framer[0x400], g_attack[0x100], g_targetComp[2][40][0x60], g_addedComp[2][8][0x60], g_actors[8][0x20];
alignas(16) uint8_t g_pivotComp[0x100], g_pivotCfg[0x80], g_skel[0x80];
alignas(16) float g_actorPos[8][4], g_mainPos[8][4], g_base3[4], g_joint[3][16];
struct TrackScene {
  bool framer, attack, lockActor, comp[40], state;
  uint8_t* skel;
} T;
MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the mover's handles
  const uint8_t* h = reinterpret_cast<uint8_t*>(handle);
  if (h == g_mover[0] + 0x1008) return g_blender;
  if (h == g_mover[0] + 0x48) return g_camera[0];
  if (h == g_mover[0] + 0x1014) return g_hitfx;
  if (h == g_mover[0] + 0xff0) return g_pitch;
  if (h == g_mover[0] + 0xfec) return S.ground ? g_ground : nullptr;
  if (h == g_mover[0] + 0x1010) return g_lock;
  if (h == g_mover[0] + 0xff8) return T.framer ? g_framer : nullptr;
  if (h == g_mover[0] + 0x1000) return T.attack ? g_attack : nullptr;
  if (h == g_mover[0] + 0x100c) return g_pivotComp;
  if (h >= g_mover[0] + kSources && h < g_mover[0] + kSources + 0x14 * 40 && (h - (g_mover[0] + kSources)) % 0x14 == 0) {
    const size_t i = size_t(h - (g_mover[0] + kSources)) / 0x14;
    return T.comp[i] ? g_targetComp[0][i] : nullptr;
  }
  ERR;
  return nullptr;
}
MSABI uint8_t* s_viewport(const void* table, uint32_t index) {  // 0x2c97530(0xc0b50e0, 0): the viewport of a camera without one
  if (reinterpret_cast<uint64_t>(table) - g_base != 0xc0b50e0 || index != 0 || get<uint64_t>(g_camera[0], 0x50) != 0) ERR;
  return g_viewport;
}
MSABI uint8_t* s_cameraNode(uint8_t* camera) {  // 0x2983930
  if (camera != g_camera[0]) ERR;
  return W.node ? g_node : nullptr;
}
MSABI const uint8_t* s_actorPosition(uint8_t* component) {  // 0x29ba760: [[component +0x10]] +0x30, a zero vector without a node
  if (component != g_mover[0]) ERR;
  return W.actorNode ? g_xf + 0x30 : g_zero;
}
uint8_t* LookupOf(uint8_t* table, const void* cls, int delta) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  if (table - delta == g_heroActor) {  // the collision source's two components of the hero's actor
    if ((get<uint16_t>(g_heroActor, 0x88) != 0) != (delta == 0x80)) ERR;
    if (c == 0xc22b320) return S.offsetComp ? g_offsetComp : nullptr;
    if (c == 0xb1f1e20) return S.stateComp ? g_stateComp : nullptr;
    if (c == 0xb244ea0) return T.state ? g_stateComp : nullptr;
    ERR;
    return nullptr;
  }
  if (table - delta != g_actor || (get<uint16_t>(g_actor, 0x88) != 0) != (delta == 0x80)) ERR;
  if (c == 0xc1fe940) return W.offsetComp ? g_offset[0] : nullptr;
  if (c == 0xc200c50) return g_limits;
  ERR;
  return nullptr;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x80); }
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return LookupOf(table, cls, 0x58); }
MSABI void s_collide(uint8_t* actor, uint8_t snap, float dt, const float* offset, float* out, float* scale, uint8_t* node, const float* from, float minDist) {  // 0x334ae60
  if (actor != g_actor || snap != 0 || scale != reinterpret_cast<float*>(g_mover[0] + kCollisionScale) || node != (W.node ? g_node : nullptr) || __builtin_bit_cast(uint32_t, minDist) != 0) ERR;
  g_log[0].push_back({kLCollide, {from[0], from[1], from[2], offset[0], offset[1], offset[2], out[0], out[1], out[2], *scale, dt, 0}});
  std::memcpy(out, &W.collOut, 12);
  *scale = W.collScale;
}
MSABI void s_setPosition(uint8_t* node, const float* p) {  // 0x2cf6a30
  if (node != g_xf) ERR;
  g_log[0].push_back({kLPosition, {p[0], p[1], p[2]}});
}
MSABI void s_refreshStick(uint8_t* mover, float) {  // 0x3343200, FollowCameraMover's vf20 (FollowCameraMover_RefreshStickConfig: its own oracle)
  if (mover != g_mover[0]) ERR;
  g_baseCalls++;
}
MSABI float* s_heroMatrix(uint8_t* hero, float* out) {  // the target's vf11
  if (hero != g_hero) ERR;
  std::memcpy(out, g_heroMatrix, sizeof g_heroMatrix);
  return out;
}
MSABI uint8_t s_stateAsk(uint8_t* comp, uint32_t flags) {  // the component 0xb1f1e20's vf12
  if (comp != g_stateComp || flags != 0x180800) ERR;
  return S.held;
}
float* ActorPositionOf(uint8_t* actor);
MSABI float* s_heroPosition(uint8_t* actor) {  // 0x378800
  return actor == g_heroActor ? g_heroPosition : ActorPositionOf(actor);
}
MSABI uint8_t* s_actorOf(uint32_t* handle) {  // 0x28a8970
  if (reinterpret_cast<uint8_t*>(handle) == g_lock + 0x74) return T.lockActor ? g_actors[0] : nullptr;
  return g_actors[*handle & 7];
}
int ActorIndex(const uint8_t* actor) {
  const ptrdiff_t d = actor - g_actors[0];
  if (d < 0 || d >= ptrdiff_t(sizeof g_actors) || d % 0x20) {
    ERR;
    return 0;
  }
  return int(d / 0x20);
}
float* ActorPositionOf(uint8_t* actor) { return g_actorPos[ActorIndex(actor)]; }
MSABI float* s_mainPosition(uint8_t* mover, float*, uint8_t* actor, const float* hero) {  // 0x9952d0
  if (mover != g_mover[0] || std::memcmp(hero, g_heroPosition, 12) != 0) ERR;
  return g_mainPos[ActorIndex(actor)];
}
MSABI uint8_t* s_addTarget(uint8_t* actor, const void* cls, const uint8_t* prius) {  // 0x28a42c0
  if (reinterpret_cast<uint64_t>(cls) - g_base != 0xae71e80 || prius[0x10] != 1 || get<uint32_t>(prius, 8) != 0) ERR;
  return g_addedComp[0][ActorIndex(actor)];
}
MSABI float* s_cameraBase(float* out, uint8_t* actor) {  // 0x3333780
  if (actor != g_actor) ERR;
  std::memcpy(out, g_base3, 12);
  return out;
}
MSABI float* s_jointA(uint8_t* skel, float*, uint32_t hash) {  // 0x2b15fe0
  if (skel != T.skel || (hash != 0x96811de1 && hash != 0x6c8e2082)) ERR;
  return g_joint[hash == 0x6c8e2082];
}
MSABI float* s_jointB(uint8_t* skel, float*, uint32_t hash) {  // 0x2b15dc0
  if (skel != T.skel || hash != 0x37519912) ERR;
  return g_joint[2];
}
MSABI float* s_matMul(const float* a, float* out, const uint8_t* b) {  // 0x31151c0 as 0x992d10 calls it: the joint's matrix times the node's
  if (b != T.skel) ERR;
  std::memcpy(out, a, 64);
  return out;
}
struct PortTrackWorld final : TrackWorld {
  FramingTarget comp[40], added[8];
  static FramingTarget Load(const uint8_t* c) {
    FramingTarget t;
    t.kind = get<uint32_t>(c, 0x1c), t.stamp = get<double>(c, 0x48), t.held = get<float>(c, 0x58), t.skip = c[0x5c];
    return t;
  }
  static void Store(uint8_t* c, const FramingTarget& t) { put<uint32_t>(c, 0x1c, t.kind), put<double>(c, 0x48, t.stamp), put<float>(c, 0x58, t.held), c[0x5c] = t.skip; }
  static int Actor(uint32_t source) { return int(get<uint32_t>(g_mover[1], kSources + 0x14 * size_t(source) + 8) & 7); }
  Vec3 Position(uint8_t*, uint32_t source, bool main, const Vec3&) override {
    const float* p = main ? g_mainPos[Actor(source)] : g_actorPos[Actor(source)];
    return {p[0], p[1], p[2]};
  }
  FramingTarget& Target(uint32_t source) override { return T.comp[source] ? comp[source] : added[Actor(source)]; }
  uint32_t ActorId(uint32_t source) override {
    const uint8_t* a = g_actors[Actor(source)];
    return (uint32_t(get<uint16_t>(a, 8)) & 0x7ffu) << 20 | (get<uint32_t>(a, 0xc) & 0xfffffu);
  }
};
MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
alignas(16) uint8_t g_threadData[0x2000];
MSABI void* s_tls(uint32_t) { return g_threadData; }  // the CRT's per-thread block: tanf's domain error writes errno into it

struct PortWorld final : SolveWorld {
  void Collide(const Vec3& from, const Vec3& offset, float dt, Vec3& out, float& scale) override {
    g_log[1].push_back({kLCollide, {from.x, from.y, from.z, offset.x, offset.y, offset.z, out.x, out.y, out.z, scale, dt, 0}});
    out = W.collOut;
    scale = W.collScale;
  }
};

Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
float Pick(std::initializer_list<float> values) { return values.begin()[g_rng->next() % values.size()]; }
void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}
ZoomSpeed SpeedAt(const uint8_t* p) { return {get<float>(p, 8), get<float>(p, 0xc), get<float>(p, 0x10), get<float>(p, 0x14), get<float>(p, 0x18)}; }

double* g_clock;
ZoomSpeed g_portSpeed;
// The distance step's world: the speeds, the mover's distance words, the blender's three channels. Returns what the port reads of it.
DistanceIn RandomDistance(uint8_t* m) {
  Rng& r = *g_rng;
  RandomBytes(g_entry, sizeof g_entry);
  RandomBytes(g_speed, sizeof g_speed);
  for (size_t b : {size_t(0x4e8), size_t(0x590), size_t(0x270), size_t(0x228)}) RandomBytes(g_blender + b, 0x58);
  *g_clock = 100.0 + double(r.next() % 100000) * 0.01;
  // The speeds: bands of some centimetres, a cooldown round the time since the last change.
  for (uint8_t* s : {g_speed, g_entry + 0x58}) {
    put<float>(s, 8, r.chance(85) ? r.uni(0.0f, 0.6f) : F(1.0f));
    put<float>(s, 0xc, r.chance(85) ? r.uni(0.0f, 0.6f) : F(1.0f));
    put<float>(s, 0x10, r.chance(85) ? r.uni(-4.0f, 0.0f) : F(4.0f));
    put<float>(s, 0x14, r.chance(85) ? r.uni(-4.0f, 0.0f) : F(4.0f));
    put<float>(s, 0x18, r.chance(85) ? r.uni(0.0f, 1.0f) : F(1.0f));
  }
  const int which = int(r.next() % 10);  // the rule's speed, the entry's, none
  put<uint64_t>(m, kZoomSpeed, which < 3 ? reinterpret_cast<uint64_t>(g_speed) : 0);
  put<uint64_t>(m, kZoomEntry, which < 9 ? reinterpret_cast<uint64_t>(g_entry) : 0);
  const float held = r.chance(90) ? r.uni(2.0f, 10.0f) : F(10.0f);
  const float edges[] = {0.0f, 0.0001f, -0.0001f, 0.2f, -0.2f, get<float>(g_entry, 0x58 + 0xc), -get<float>(g_entry, 0x58 + 8)};
  put<float>(m, kHeldDistance, held);
  put<float>(m, kFitDistance, r.chance(10) ? F(10.0f) : r.chance(25) ? held + edges[r.next() % 7] : held + r.uni(-1.0f, 1.0f));
  for (size_t off : {kHeldBlend, kDistance, kDistanceGoal}) put<float>(m, off, r.chance(90) ? r.uni(2.0f, 10.0f) : F(10.0f));
  put<float>(m, kDistanceGain, r.chance(90) ? r.uni(-4.0f, 0.0f) : F(4.0f));
  put<double>(m, kDistanceTime, r.chance(95) ? *g_clock - double(r.uni(0.0f, 1.5f)) : double(F(100.0f)));
  put<int32_t>(m, kDistanceDir, r.chance(95) ? int32_t(r.next() % 3) - 1 : int32_t(r.next()));
  m[kDistanceSnap] = uint8_t(r.chance(80) ? 0 : r.chance(80) ? 1 : r.next());
  g_blender[0x4e8 + 0x48] = uint8_t(r.chance(80) ? 0 : r.chance(80) ? 1 : r.next());
  g_blender[0x590 + 0x2c] = uint8_t(r.chance(70) ? 0 : r.chance(80) ? 1 : r.next());
  g_blender[0x270 + 0x2c] = uint8_t(r.chance(60) ? 0 : r.chance(80) ? 1 : r.next());
  put<float>(g_blender, 0x590 + 0x28, F(10.0f));
  put<float>(g_blender, 0x270 + 0x28, F(10.0f));
  g_portSpeed = SpeedAt(which < 3 ? g_speed : g_entry + 0x58);
  DistanceIn in;
  in.speed = which < 9 ? &g_portSpeed : nullptr;
  in.boomModified = g_blender[0x4e8 + 0x48] != 0;
  in.setDistanceModified = g_blender[0x590 + 0x2c] != 0, in.setDistance = get<float>(g_blender, 0x590 + 0x28);
  in.distanceModified = g_blender[0x270 + 0x2c] != 0, in.distance = get<float>(g_blender, 0x270 + 0x28);
  in.now = *g_clock;
  return in;
}

// The framing's world: the frame matrix, the camera's lens and viewport, the config's multipliers. special: any float, else finite ones.
alignas(32) msm2::Mat4 g_frame;
void RandomFraming(uint8_t* m, bool special) {
  Rng& r = *g_rng;
  const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
  if (r.chance(75)) {  // orthonormal, or any numbers
    const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-1.0f, 1.0f);
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    g_frame = {{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {r.uni(-50.0f, 50.0f), r.uni(0.0f, 30.0f), r.uni(-50.0f, 50.0f), 1}}};
    if (special) (&g_frame.r[0].x)[r.next() % 16] = F(3.0f);
  } else {
    for (int q = 0; q < 16; q++) (&g_frame.r[0].x)[q] = f(3.0f);
  }
  std::memcpy(m + kFrameMatrix, &g_frame, sizeof g_frame);
  RandomBytes(g_camera[0], sizeof g_camera[0]);
  RandomBytes(g_viewport, sizeof g_viewport);
  RandomBytes(g_config, sizeof g_config);
  put<uint64_t>(g_camera[0], 0x50, r.chance(70) ? reinterpret_cast<uint64_t>(g_viewport) : 0);
  put<float>(g_camera[0], 0x74, r.chance(85) ? r.uni(0.5f, 1.8f) : F(2.0f));
  put<float>(g_viewport, 0x41c, r.chance(85) ? r.uni(1.2f, 2.4f) : F(2.0f));
  for (size_t off = 0x198; off < 0x1a8; off += 4) put<float>(g_config, off, r.chance(85) ? r.uni(0.5f, 1.0f) : F(1.0f));
  put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config));
  std::memcpy(g_camera[1], g_camera[0], sizeof g_camera[0]);
}
// A point in front of the frame, round the frustum's edges: some inside, some out by a side, some behind.
Vec3 RandomPoint(bool special) {
  Rng& r = *g_rng;
  if (special && r.chance(30)) return {F(20.0f), F(20.0f), F(20.0f)};
  const msm2::Mat4& a = g_frame;
  const float depth = r.chance(85) ? r.uni(1.0f, 15.0f) : r.uni(-3.0f, 25.0f);
  const float side = depth * get<float>(g_camera[0], 0x74) * r.uni(-0.8f, 0.8f), rise = depth * r.uni(-0.6f, 0.6f);
  return {a.r[3].x + depth * a.r[2].x + side * a.r[0].x + rise * a.r[1].x, a.r[3].y + depth * a.r[2].y + side * a.r[0].y + rise * a.r[1].y,
          a.r[3].z + depth * a.r[2].z + side * a.r[0].z + rise * a.r[1].z};
}
void RandomPoints(uint8_t* m, bool special) {
  Rng& r = *g_rng;
  put<int32_t>(m, kFramePointCount, int32_t(r.next() % 17));
  for (int32_t q = 0; q < 16; q++) {
    const Vec3 p = RandomPoint(special);
    put<float>(m, kFramePoints + 0x10 * size_t(q), r.chance(80) ? r.uni(0.0f, 1.0f) : F(1.0f));
    std::memcpy(m + kFramePoints + 0x10 * size_t(q) + 4, &p, 12);
  }
}

// 0x998350's rules: the entry's three arrays of ZoomToFitRuleContainer and what the stubs of 0x996760 (the conditions) and 0x993500 (the action) answer.
alignas(16) uint8_t g_rules[3][8][0x78];
struct FitCase {
  uint8_t applies[3][8], acts[3][8], writes[3][8];
  float fits[3][8];
} Z;
bool RuleOf(const uint8_t* rule, int* list, int* index) {
  for (int l = 0; l < 3; l++)
    for (int q = 0; q < 8; q++)
      if (rule == g_rules[l][q]) return *list = l, *index = q, true;
  return false;
}
enum { kLApplies = 100, kLAct };
MSABI uint8_t s_ruleApplies(uint8_t* mover, uint8_t* rule, uint8_t* node) {  // 0x996760
  int l = 0, q = 0;
  if (!(mover == g_mover[0] && RuleOf(rule, &l, &q) && node == (W.node ? g_node : nullptr))) ERR;
  g_log[0].push_back({kLApplies, {float(l), float(q)}});
  return Z.applies[l][q];
}
MSABI uint8_t s_ruleAct(uint8_t* mover, float* fit, uint8_t* rule, uint8_t* node) {  // 0x993500
  int l = 0, q = 0;
  if (!(mover == g_mover[0] && RuleOf(rule, &l, &q) && node == (W.node ? g_node : nullptr))) ERR;
  g_log[0].push_back({kLAct, {float(l), float(q), *fit}});
  if (Z.writes[l][q]) *fit = Z.fits[l][q];
  return Z.acts[l][q];
}
struct FitStubs final : FitWorld {
  bool Applies(int l, int q) override {
    g_log[1].push_back({kLApplies, {float(l), float(q)}});
    return Z.applies[l][q] != 0;
  }
  bool Act(int l, int q, float& fit) override {
    g_log[1].push_back({kLAct, {float(l), float(q), fit}});
    if (Z.writes[l][q]) fit = Z.fits[l][q];
    return Z.acts[l][q] != 0;
  }
};

bool SameLogs() {
  bool same = g_log[0].size() == g_log[1].size();
  for (size_t q = 0; same && q < g_log[0].size(); q++) same = g_log[0][q].id == g_log[1][q].id && std::memcmp(g_log[0][q].v, g_log[1][q].v, sizeof g_log[0][q].v) == 0;
  return same;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_camera_oracle"};
  Rng r(53);
  g_rng = &r;
  const auto& e = o.exe;
  g_base = e.base;
  // The CRT's error path of tanf (an infinite argument) reaches kernel32 through Wine's debug channel: answered as launch_camera_oracle does.
  for (uint8_t* q = o.ucrt.at(0); q + 8 < o.ucrt.at(o.ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  for (auto& [key, slot] : o.ucrt.iat) {
    const std::string name = key.substr(key.find('!') + 1);
    if (name == "IsBadStringPtrA" || name == "GetLastError" || name == "__wine_dbg_get_channel_flags") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_zero);
    if (name == "SetLastError") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_void);
    if (name == "TlsGetValue") *reinterpret_cast<uint64_t*>(slot) = uint64_t(&s_tls);
  }
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0x2c97530, (const void*)&s_viewport);
  e.patch_jump(0x2983930, (const void*)&s_cameraNode);
  e.patch_jump(0x29ba760, (const void*)&s_actorPosition);
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29bea20, (const void*)&s_look58);
  e.patch_jump(0x334ae60, (const void*)&s_collide);
  e.patch_jump(0x2cf6a30, (const void*)&s_setPosition);
  const auto oDistance = o.fn<MSABI void (*)(void*, float)>(0x996a50);
  const auto oFrame = o.fn<MSABI float* (*)(void*, float*, const float*, float)>(0x993100);
  const auto oPlanes = o.fn<MSABI void (*)(const void*, float, float, float, float, float, float, void*)>(0x9945e0);
  const auto oPush = o.fn<MSABI float* (*)(float*, const void*, const float*)>(0x9941f0);
  e.patch_jump(0x3343200, (const void*)&s_refreshStick);
  const auto oPick = o.fn<MSABI void (*)(void*)>(0x996910);
  const auto oStick = o.fn<MSABI void (*)(void*, float)>(0x990f30);
  uint8_t& fixedStick = e.ref<uint8_t>(0x99e765c);
  const auto oSolve = o.fn<MSABI void (*)(void*, void*, float, uint8_t, uint8_t)>(0x990870);
  g_clock = &e.ref<double>(0xc10e6e0);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int noSpeed = 0, changes = 0, arrivals = 0, skipped = 0, dirs[3] = {}, eased = 0, taken = 0, counts[7] = {}, points = 0, pivotsMoved = 0, behind[5] = {};
  int picked[3] = {}, held = 0;
  int solved = 0, lensSet = 0, framed = 0, offsets = 0, positions = 0, shortened = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    for (auto& l : g_log) l.clear();
    const int kind = int(r.next() % 100);
    const bool special = r.chance(20);  // NaN, infinities and signed zeros among the vectors
    const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
    const float dt = r.chance(60) ? dts[r.next() % 9] : f(0.05f);
    if (kind < 6) {  // 0x996910
      counts[5]++;
      RandomBytes(g_config, sizeof g_config);
      for (auto& en : g_entries) RandomBytes(en, sizeof en);
      const uint32_t names[6] = {0, 0x1111, 0x2222, 0x3333, 0x4444, uint32_t(r.next())};
      Config config;
      const uint32_t count = uint32_t(r.next() % 9);
      for (uint32_t q = 0; q < 8; q++) {
        put<uint32_t>(g_entries[q], 0x14, names[r.next() % 6]);
        if (q < count) config.zoom.push_back({get<uint32_t>(g_entries[q], 0x14), {}, {}});
      }
      put<uint64_t>(g_config, 0xd8, reinterpret_cast<uint64_t>(g_entries));  // 0x3098730: a non-negative qword is the array's address
      put<uint32_t>(g_config, 0xe0, count);
      put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config));
      RandomBytes(g_blender + 0x98, 0x320);
      g_blender[0x98 + 0x2b8] = uint8_t(r.chance(30) ? 0 : r.chance(80) ? 1 : r.next());
      put<uint32_t>(g_blender, 0x98 + 0x2f4, names[r.next() % 6]);
      std::memcpy(g_mover[1], m, kMoverSize);
      oPick(m);
      const int index = PickZoomEntry(g_mover[1], g_blender[0x98 + 0x2b8] != 0, get<uint32_t>(g_blender, 0x98 + 0x2f4), config);
      if (index >= 0) put<uint64_t>(g_mover[1], kZoomEntry, reinterpret_cast<uint64_t>(g_entries[index]));
      picked[index < 0 ? 0 : index == 0 ? 1 : 2]++;
      k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x996910", uint64_t(i));
    } else if (kind < 12) {  // 0x990f30
      counts[6]++;
      put<float>(m, kStickScale, r.chance(30) ? 1.0f : r.chance(85) ? r.uni(0.5f, 3.0f) : F(3.0f));
      m[kStickPlain] = uint8_t(r.chance(45) ? 0 : r.chance(80) ? 1 : r.next());
      for (size_t off = 0x30; off < 0xa0; off += 4) put<float>(m, kStickCopy + off, r.chance(90) ? r.uni(0.0f, 400.0f) : F(400.0f));
      fixedStick = uint8_t(r.chance(85) ? 0 : r.chance(80) ? 1 : r.next());
      std::memcpy(g_mover[1], m, kMoverSize);
      g_baseCalls = 0;
      oStick(m, dt);
      ScaleStick(g_mover[1], dt, fixedStick != 0);
      held += fixedStick != 0;
      k.eq_u32(uint32_t(g_baseCalls), 1, "0x990f30 base call", uint64_t(i));
      k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x990f30", uint64_t(i));
    } else if (kind < 25) {  // 0x996a50 with 0x996fc0
      counts[0]++;
      const DistanceIn in = RandomDistance(m);
      std::memcpy(g_mover[1], m, kMoverSize);
      oDistance(m, dt);
      uint8_t* p = g_mover[1];
      const int32_t dirBefore = get<int32_t>(p, kDistanceDir);
      const double timeBefore = get<double>(p, kDistanceTime);
      DistanceStep(p, dt, in);
      noSpeed += !in.speed;
      skipped += in.speed && in.boomModified;
      const int32_t dir = get<int32_t>(p, kDistanceDir);
      changes += std::memcmp(&timeBefore, p + kDistanceTime, 8) != 0;
      arrivals += dirBefore != 0 && dir == 0;
      if (dir >= -1 && dir <= 1) dirs[dir + 1]++;
      eased += !in.setDistanceModified && in.distanceModified;
      taken += in.distanceModified;
      k.eq_bytes({p, kMoverSize}, {m, kMoverSize}, "0x996a50", uint64_t(i));
    } else if (kind < 35) {  // 0x9945e0
      counts[1]++;
      RandomFraming(m, special);
      alignas(16) msm2::Vec4 planesExe[6], planes[6];
      const float a[6] = {r.chance(70) ? 1.0f : f(3.0f), r.chance(70) ? 20.0f : f(30.0f), f(2.0f), f(2.0f), f(2.0f), f(2.0f)};
      std::memset(planesExe, 0xcc, sizeof planesExe), std::memset(planes, 0xcc, sizeof planes);
      oPlanes(&g_frame, a[0], a[1], a[2], a[3], a[4], a[5], planesExe);
      FrustumPlanes(g_frame, a[0], a[1], a[2], a[3], a[4], a[5], planes);
      k.eq_bytes({reinterpret_cast<const uint8_t*>(planes), sizeof planes}, {reinterpret_cast<const uint8_t*>(planesExe), sizeof planesExe}, "0x9945e0", uint64_t(i));
    } else if (kind < 45) {  // 0x9941f0
      counts[2]++;
      RandomFraming(m, special);
      const Frustum fr = FramingFrustum(get<float>(g_camera[0], 0x74), get<float>(g_viewport, 0x41c), reinterpret_cast<const float*>(g_config + 0x198));
      alignas(16) msm2::Vec4 planes[6];
      if (r.chance(80)) FrustumPlanes(g_frame, fr.nearDist, fr.farDist, fr.left, -fr.right, fr.top, -fr.bottom, planes);
      else
        for (auto& pl : planes) pl = {f(1.0f), f(1.0f), f(1.0f), f(10.0f)};
      const Vec3 p = RandomPoint(special);
      alignas(16) float outExe[4] = {7, 7, 7, 7};
      oPush(outExe, planes, &p.x);
      const Vec3 out = PlanePush(planes, p);
      int hit = 0;
      for (int q = 0; q < 6; q++) hit += q != 1 && !(planes[q].x * p.x + planes[q].y * p.y + planes[q].z * p.z + planes[q].w >= 0);
      behind[hit < 4 ? hit : 4]++;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, {reinterpret_cast<const uint8_t*>(outExe), 12}, "0x9941f0", uint64_t(i));
    } else if (kind < 65) {  // 0x993100 with 0x994f50
      counts[3]++;
      RandomFraming(m, special);
      RandomPoints(m, special);
      const Frustum fr = FramingFrustum(get<float>(g_camera[0], 0x74), get<float>(g_viewport, 0x41c), reinterpret_cast<const float*>(g_config + 0x198));
      // The pivot: near the frame's position (the planes are in the frame; the points are taken relative to the pivot).
      const msm2::Mat4& a = g_frame;
      const Vec3 pivot = r.chance(85) ? Vec3{a.r[3].x * r.uni(-0.2f, 0.2f), a.r[3].y * r.uni(-0.2f, 0.2f), a.r[3].z * r.uni(-0.2f, 0.2f)} : Vec3{f(20.0f), f(20.0f), f(20.0f)};
      std::memcpy(g_mover[1], m, kMoverSize);
      alignas(16) float outExe[4] = {7, 7, 7, 7};
      const float* ret = oFrame(m, outExe, &pivot.x, dt);
      const Vec3 out = FramePivot(g_mover[1], pivot, dt, fr);
      points += get<int32_t>(m, kFramePointCount);
      pivotsMoved += std::memcmp(&out, &pivot, 12) != 0;
      k.eq_u32(ret == outExe, 1, "0x993100 result", uint64_t(i));
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, {reinterpret_cast<const uint8_t*>(outExe), 12}, "0x993100 pivot", uint64_t(i));
      k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x993100 mover", uint64_t(i));
    } else {  // 0x990870
      counts[4]++;
      SolveIn in;
      in.distance = RandomDistance(m);
      RandomFraming(m, special);
      RandomPoints(m, special);
      if (r.chance(4)) put<uint64_t>(m, kConfig, 0);
      m[kFraming] = uint8_t(r.chance(40) ? 0 : r.chance(80) ? 1 : r.next());
      // The angles and the basis they turn in; the target a boom's length ahead of the frame; the collision's source near it.
      put<float>(m, kYaw, r.chance(90) ? r.uni(-3.2f, 3.2f) : F(3.0f));
      put<float>(m, kPitch, r.chance(90) ? r.uni(-1.2f, 1.2f) : F(1.5f));
      if (r.chance(80)) {
        const float basis[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        std::memcpy(m + kBasis, basis, sizeof basis);
      } else {
        for (int q = 0; q < 9; q++) put<float>(m, kBasis + 4 * size_t(q), f(1.5f));
      }
      const msm2::Mat4& a = g_frame;
      for (int q = 0; q < 3; q++) {
        const float at = (&a.r[3].x)[q] + (&a.r[2].x)[q] * r.uni(3.0f, 9.0f);
        put<float>(m, kTarget + 4 * size_t(q), special && r.chance(20) ? F(50.0f) : at + r.uni(-1.0f, 1.0f));
        put<float>(m, kCollisionSource + 4 * size_t(q), special && r.chance(20) ? F(50.0f) : at + r.uni(-1.0f, 1.0f));
        put<float>(m, kWanted + 4 * size_t(q), f(50.0f));
        put<float>(g_xf, 0x30 + 4 * size_t(q), special && r.chance(20) ? F(50.0f) : (&a.r[3].x)[q] + r.uni(-0.5f, 0.5f));
      }
      put<float>(m, kBoomOffset, r.chance(85) ? r.uni(-2.0f, 3.0f) : F(3.0f));
      put<float>(m, kSideOffset, r.chance(50) ? 0.0f : r.chance(85) ? r.uni(-1.0f, 1.0f) : F(1.0f));
      put<float>(m, kCollisionScale, r.chance(40) ? 1.0f : r.chance(85) ? r.uni(0.0f, 1.0f) : F(1.0f));
      W.node = r.chance(92), W.offsetComp = r.chance(85), W.actorNode = r.chance(92);
      const bool nodeActor = r.chance(92), target = r.chance(96), targetActor = r.chance(95);
      for (uint8_t* p : {g_hitfx, g_node, g_actor, g_offset[0], g_target, g_targetActor}) RandomBytes(p, 0x20);
      RandomBytes(g_offset[0] + 0x40, 0x20), RandomBytes(g_blender + 0x228, 0x40);
      put<float>(g_hitfx, 0xe0, r.chance(60) ? 0.0f : r.chance(85) ? r.uni(-0.3f, 0.3f) : F(1.0f));
      put<float>(g_blender, 0x228 + 0x28, r.chance(85) ? r.uni(40.0f, 110.0f) : F(100.0f));
      put<float>(g_pitch, 0x360, r.chance(50) ? 0.0f : r.chance(85) ? r.uni(-0.3f, 0.3f) : F(1.0f));
      put<float>(g_limits, 0x2bc, r.chance(85) ? r.uni(0.0f, 1.0f) : F(1.0f));
      for (int q = 0; q < 3; q++) put<float>(g_offset[0], 0x48 + 4 * size_t(q), f(2.0f));
      put<uint64_t>(g_node, 0x10, nodeActor ? reinterpret_cast<uint64_t>(g_actor) : 0);
      put<uint64_t>(g_actor, 0, W.actorNode ? reinterpret_cast<uint64_t>(g_xf) : 0);
      put<uint16_t>(g_actor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
      put<uint64_t>(m, 0x10, reinterpret_cast<uint64_t>(g_actor));
      put<uint64_t>(g_target, 0x10, targetActor ? reinterpret_cast<uint64_t>(g_targetActor) : 0);
      put<uint32_t>(g_targetActor, 0x10, (uint32_t(r.next()) & ~0x400u) | (r.chance(5) ? 0x400u : 0));
      W.collOut = {f(8.0f), f(8.0f), f(8.0f)};
      W.collScale = r.chance(40) ? 1.0f : r.chance(85) ? r.uni(0.0f, 1.0f) : F(1.0f);
      std::memcpy(g_mover[1], m, kMoverSize);
      std::memcpy(g_camera[1], g_camera[0], sizeof g_camera[0]);
      std::memcpy(g_offset[1], g_offset[0], sizeof g_offset[0]);
      in.snap = r.chance(15), in.collide = r.chance(85);

      oSolve(m, target ? g_target : nullptr, dt, in.snap, in.collide);

      in.target = target, in.targetActor = targetActor, in.targetActorFlags = get<uint32_t>(g_targetActor, 0x10);
      in.node = W.node && nodeActor;
      in.fovDegrees = get<float>(g_blender, 0x228 + 0x28), in.hitEffects = g_hitfx;
      float lens = get<float>(g_camera[1], 0x74);
      in.cameraLens = &lens, in.viewport41c = get<float>(g_viewport, 0x41c), in.frustumMult = reinterpret_cast<const float*>(g_config + 0x198);
      in.pitchOffset = get<float>(g_pitch, 0x360);
      in.actorPosition = W.actorNode ? get<Vec3>(g_xf, 0x30) : Vec3{0, 0, 0};
      in.offsetComponent = W.offsetComp, in.offset = get<Vec3>(g_offset[1], 0x48);
      in.scaleLimit = get<float>(g_limits, 0x2bc), in.actorNode = W.actorNode;
      PortWorld world;
      const SolveOut out = Solve(g_mover[1], dt, in, world);
      put<float>(g_camera[1], 0x74, lens);
      if (out.offsetSet) std::memcpy(g_offset[1] + 0x48, &out.offset, 12);
      if (out.positionSet) g_log[1].push_back({kLPosition, {out.position.x, out.position.y, out.position.z}});
      solved += out.ran, lensSet += out.ran && in.node, framed += out.ran && m[kFraming], offsets += out.offsetSet, positions += out.positionSet;
      shortened += out.ran && g_mover[1][kShortened];
      k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x990870 mover", uint64_t(i));
      k.eq_bytes({g_camera[1], sizeof g_camera[1]}, {g_camera[0], sizeof g_camera[0]}, "0x990870 camera lens", uint64_t(i));
      k.eq_bytes({g_offset[1], sizeof g_offset[1]}, {g_offset[0], sizeof g_offset[0]}, "0x990870 offset component", uint64_t(i));
      k.eq_u32(SameLogs(), 1, "0x990870 collision arguments and position", uint64_t(i));
    }
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  // 0x996b40 with 0x993460.
  e.patch_jump(0x378800, (const void*)&s_heroPosition);
  const auto oSource = o.fn<MSABI void (*)(void*, void*, uint64_t)>(0x996b40);
  for (auto& slot : g_heroVtable) slot = uint64_t(&s_zero);
  for (auto& slot : g_stateVtable) slot = uint64_t(&s_zero);
  g_heroVtable[11] = uint64_t(&s_heroMatrix), g_stateVtable[12] = uint64_t(&s_stateAsk);
  put<uint64_t>(g_hero, 0, reinterpret_cast<uint64_t>(g_heroVtable)), put<uint64_t>(g_hero, 0x10, reinterpret_cast<uint64_t>(g_heroActor));
  put<uint64_t>(g_stateComp, 0, reinterpret_cast<uint64_t>(g_stateVtable));
  int sources = 0, offsetsUsed = 0, heldCases = 0, jointBlends = 0, limited = 0;
  for (int i = 0; i < n / 5; ++i) {
    ++sources;
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    const bool special = r.chance(20);
    const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
    RandomBytes(g_blender, 0x200), RandomBytes(g_offsetComp, sizeof g_offsetComp), RandomBytes(g_ground, sizeof g_ground), RandomBytes(g_config, 0x200);
    put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config));
    SourceIn in;
    for (int q = 0; q < 16; q++) g_heroMatrix[q] = q < 12 ? (r.chance(40) ? Pick({0.0f, 1.0f, -1.0f, -0.0f}) : f(1.0f)) : f(700.0f);
    std::memcpy(&in.hero, g_heroMatrix, sizeof in.hero);
    put<uint16_t>(g_heroActor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
    S.offsetComp = r.chance(80), S.stateComp = r.chance(85), S.ground = r.chance(85), S.held = uint8_t(r.chance(65) ? 0 : r.chance(85) ? 1 : r.next());
    g_offsetComp[0x89] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    for (int q = 0; q < 3; q++) put<float>(g_offsetComp, 0x4c + 4 * size_t(q), r.chance(45) ? Pick({0.0f, -0.0f}) : f(2.0f));
    in.offsetComponent = S.offsetComp, in.offsetInWorld = g_offsetComp[0x89] != 0, in.offset = get<Vec3>(g_offsetComp, 0x4c), in.held = S.stateComp && S.held != 0;
    put<float>(g_blender, 0x160 + 0x28, r.chance(85) ? r.uni(0.5f, 2.0f) : F(2.0f));
    put<float>(g_blender, 0x160 + 0x48, r.chance(30) ? -1.0f : r.chance(15) ? Pick({0.0f, -0.0f}) : r.chance(85) ? r.uni(0.5f, 2.0f) : F(2.0f));
    in.height = get<float>(g_blender, 0x160 + 0x28), in.heightOfJoint = get<float>(g_blender, 0x160 + 0x48);
    put<float>(m, kCollisionScale, r.chance(40) ? 1.0f : r.chance(85) ? r.uni(0.2f, 1.0f) : F(1.0f));
    put<float>(m, kDistance, r.chance(20) ? Pick({1.0f, 2.5f, 4.0f}) : r.chance(88) ? r.uni(0.5f, 5.0f) : F(5.0f));
    for (int q = 0; q < 3; q++) g_heroPosition[q] = special ? F(700.0f) : g_heroMatrix[12 + q] + r.uni(-1.0f, 1.0f);
    in.actorPosition = {g_heroPosition[0], g_heroPosition[1], g_heroPosition[2]};
    uint8_t* ground = g_ground + 0x2bc;
    ground[0x1a5] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next()), ground[0x1a3] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(ground, 0xf4, special ? F(700.0f) : g_heroMatrix[13] + r.uni(0.0f, 6.0f)), put<float>(ground, 0xc4, special ? F(700.0f) : g_heroMatrix[13] - r.uni(0.0f, 6.0f));
    put<float>(g_config, 0x1b0, r.chance(85) ? r.uni(0.0f, 1.5f) : F(1.5f)), put<float>(g_config, 0x1b4, r.chance(85) ? r.uni(0.0f, 1.5f) : F(1.5f));
    in.ceiling = S.ground && ground[0x1a5] != 0, in.ceilingY = get<float>(ground, 0xf4), in.floor = ground[0x1a3] != 0, in.floorY = get<float>(ground, 0xc4);
    in.groundLimit = get<float>(g_config, 0x1b0), in.ceilingLimit = get<float>(g_config, 0x1b4);
    std::memcpy(g_mover[1], m, kMoverSize);
    oSource(m, g_hero, 0);
    CollisionSourceStep(g_mover[1], in);
    offsetsUsed += in.offsetComponent && (in.offset.x != 0.0f || in.offset.y != 0.0f || in.offset.z != 0.0f), heldCases += in.held, jointBlends += !in.held && in.heightOfJoint > 0.0f;
    limited += in.ceiling;
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x996b40", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases of 0x996b40: the offset component's offset read in %d, held in %d, the height on its way to the joint's in %d, under a ceiling in %d\n", sources, offsetsUsed, heldCases, jointBlends, limited);

  // 0x9975b0: the framing targets.
  e.patch_jump(0x28a8970, (const void*)&s_actorOf);
  e.patch_jump(0x9952d0, (const void*)&s_mainPosition);
  e.patch_jump(0x28a42c0, (const void*)&s_addTarget);
  const auto oTrack = o.fn<MSABI void (*)(void*)>(0x9975b0);
  const auto oLockValid = o.fn<MSABI uint8_t (*)(void*)>(0x9d9300);
  const auto oFramer = o.fn<MSABI uint32_t* (*)(void*, uint32_t*)>(0x9d6e30);
  const auto oAttackOn = o.fn<MSABI uint8_t (*)(void*)>(0xf271a0);
  const auto oAttackTarget = o.fn<MSABI uint32_t* (*)(void*, uint32_t*, uint8_t)>(0xf27050);
  double& frameTime = e.ref<double>(0xc10e6e8);
  uint32_t& frameNumber = e.ref<uint32_t>(0xc10e6f4);
  uint8_t &lockGlobalA = e.ref<uint8_t>(0x99374d8), &lockGlobalB = e.ref<uint8_t>(0x99374b2);
  int tracks = 0, noEntry = 0, staleList = 0, picks[5] = {}, targetsBuilt = 0, mains = 0, full = 0, pitches = 0, dropped = 0;
  for (int i = 0; i < n / 5; ++i) {
    ++tracks;
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    const bool special = r.chance(12);
    const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
    RandomBytes(g_config, 0x200), RandomBytes(g_entry, sizeof g_entry), RandomBytes(g_lock, sizeof g_lock), RandomBytes(g_framer, sizeof g_framer), RandomBytes(g_attack, sizeof g_attack);
    RandomBytes(g_actors[0], sizeof g_actors), RandomBytes(g_targetComp[0][0], sizeof g_targetComp[0]), RandomBytes(g_addedComp[0][0], sizeof g_addedComp[0]);
    put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config));
    put<uint64_t>(m, kZoomEntry, r.chance(96) ? reinterpret_cast<uint64_t>(g_entry) : 0);
    put<float>(g_config, 0xbc, r.chance(88) ? r.uni(5.0f, 60.0f) : F(60.0f));
    put<float>(g_entry, 0x1c, r.chance(88) ? r.uni(5.0f, 60.0f) : F(60.0f)), put<float>(g_entry, 0x20, r.chance(88) ? r.uni(1.0f, 30.0f) : F(30.0f));
    uint32_t pool[8];
    for (uint32_t q = 0; q < 8; q++) pool[q] = (uint32_t(r.next()) & ~7u) | q;
    if (r.chance(30)) pool[0] = 0;
    const auto handle = [&] { return pool[r.next() % 8]; };
    *g_clock = 100.0 + double(r.next() % 100000) * 0.01;
    const auto when = [&] { return r.chance(92) ? *g_clock + double(r.uni(-1.0f, 1.0f)) : r.chance(50) ? *g_clock : double(F(100.0f)); };
    frameTime = r.chance(92) ? double(r.uni(0.0f, 0.05f)) : double(F(1.0f));
    frameNumber = uint32_t(r.next());
    put<uint32_t>(m, kSourceFrame, r.chance(88) ? frameNumber : uint32_t(r.next()));
    const uint32_t count = r.chance(85) ? uint32_t(r.next() % 33) : uint32_t(r.next() % 41);
    for (uint32_t q = 0; q < 32; q++) {
      const size_t en = kSources + 0x14 * size_t(q);
      put<uint32_t>(m, en + 8, handle());
      for (size_t byte : {size_t(0x10), size_t(0x11), size_t(0x12)}) m[en + byte] = uint8_t(r.chance(45) ? 0 : r.chance(85) ? 1 : r.next());
    }
    put<uint32_t>(m, kSourceCount, count);
    put<double>(m, kTargetTime, when()), put<double>(m, kLastTargetTime, when());
    put<uint32_t>(m, kLastTarget, r.chance(45) ? 0 : handle());
    // The three components that name a main target.
    T.framer = r.chance(70), T.attack = r.chance(70), T.lockActor = r.chance(70);
    g_lock[0x54] = uint8_t(r.chance(90) ? r.next() % 6 : r.next());
    put<uint32_t>(g_lock, 0x74, r.chance(40) ? 0 : handle()), put<double>(g_lock, 0x60, when()), put<float>(g_lock, 0xbc, r.chance(80) ? r.uni(-1.0f, 1.0f) : F(1.0f));
    lockGlobalA = r.chance(50), lockGlobalB = r.chance(50);
    const int framerIndex = r.chance(30) ? -1 : r.chance(90) ? int(r.next() % 10) : 70;
    put<int32_t>(g_framer, 0xb4, framerIndex);
    if (framerIndex >= 0 && r.chance(80)) put<uint32_t>(g_framer, 0x7c + 12 * size_t(framerIndex), r.chance(20) ? 0 : handle());
    if (framerIndex >= 0 && r.chance(70)) put<uint64_t>(g_framer, 0x70 + 8 * size_t(framerIndex >> 6), get<uint64_t>(g_framer, 0x70 + 8 * size_t(framerIndex >> 6)) | 1ull << (framerIndex & 63));
    for (size_t q = 0; q < 3; q++) {
      put<uint32_t>(g_attack, 0x58 + 4 * q, r.chance(50) ? uint32_t(r.next()) & ~0x1d0000u : uint32_t(r.next()));
      put<float>(g_attack, 0x7c + 4 * q, r.chance(88) ? r.uni(-1.0f, 1.0f) : F(1.0f));
      g_attack[0x98 + q] = uint8_t(r.chance(60) ? 0 : r.next());
    }
    put<uint32_t>(g_attack, 0x50, r.chance(20) ? 0 : handle()), put<double>(g_attack, 0x88, when());
    // The hero, the actors, their framing target components, the basis the pitch is measured in.
    W.node = true;
    put<uint64_t>(g_node, 0x10, reinterpret_cast<uint64_t>(g_heroActor));
    const float reach = Pick({3.0f, 30.0f, 30.0f, 80.0f});
    for (int q = 0; q < 3; q++) g_heroPosition[q] = special ? F(700.0f) : r.uni(-700.0f, 700.0f);
    for (int a = 0; a < 8; a++)
      for (int q = 0; q < 3; q++) {
        g_actorPos[a][q] = special && r.chance(30) ? F(700.0f) : g_heroPosition[q] + (r.chance(4) ? 0.0f : r.uni(-reach, reach));
        g_mainPos[a][q] = special && r.chance(30) ? F(700.0f) : g_heroPosition[q] + (r.chance(4) ? 0.0f : r.uni(-reach, reach));
      }
    if (r.chance(6)) std::memcpy(g_actorPos[r.next() % 8], g_heroPosition, 12);
    if (r.chance(70)) {
      const float yaw = r.uni(-3.2f, 3.2f), cy = std::cos(yaw), sy = std::sin(yaw);
      const float basis[9] = {cy, 0, -sy, 0, 1, 0, sy, 0, cy};
      std::memcpy(m + kBasis, basis, sizeof basis);
    } else if (r.chance(30)) {
      std::memset(m + kBasis, 0, 36);
    } else {
      for (int q = 0; q < 9; q++) put<float>(m, kBasis + 4 * size_t(q), r.chance(30) ? Pick({0.0f, -0.0f, 1.0f}) : f(1.5f));
    }
    PortTrackWorld world;
    for (int q = 0; q < 40; q++) {
      T.comp[q] = r.chance(80);
      uint8_t* c = g_targetComp[0][q];
      c[0x5c] = uint8_t(r.chance(85) ? 0 : r.chance(70) ? 1 : r.next());
      put<float>(c, 0x58, r.chance(88) ? r.uni(0.0f, 3.0f) : F(3.0f));
      world.comp[q] = PortTrackWorld::Load(c);
    }
    for (int q = 0; q < 8; q++) {
      uint8_t* c = g_addedComp[0][q];
      c[0x5c] = uint8_t(r.chance(92) ? 0 : 1);
      put<float>(c, 0x58, r.chance(88) ? 0.0f : F(3.0f));
      world.added[q] = PortTrackWorld::Load(c);
    }
    std::memcpy(g_targetComp[1], g_targetComp[0], sizeof g_targetComp[0]), std::memcpy(g_addedComp[1], g_addedComp[0], sizeof g_addedComp[0]);
    std::memcpy(g_mover[1], m, kMoverSize);
    TrackIn in;
    in.lockMode = g_lock[0x54], in.lockTarget = get<uint32_t>(g_lock, 0x74), in.lockTime = get<double>(g_lock, 0x60), in.lockValid = oLockValid(g_lock) != 0;
    uint32_t answer = 0;
    if (T.framer) in.framerTarget = *oFramer(g_framer, &answer);
    in.attack = T.attack && oAttackOn(g_attack) != 0, in.attackTime = get<double>(g_attack, 0x88), in.attackTarget = *oAttackTarget(g_attack, &answer, 1);
    in.hero = {g_heroPosition[0], g_heroPosition[1], g_heroPosition[2]};
    in.now = *g_clock, in.frameTime = float(frameTime), in.frame = frameNumber;
    in.maxDistance = get<float>(g_config, 0xbc), in.entryMaxDistance = get<float>(g_entry, 0x1c), in.entryMaxVertical = get<float>(g_entry, 0x20);
    oTrack(m);
    TrackTargets(g_mover[1], in, world);
    for (int q = 0; q < 40; q++) PortTrackWorld::Store(g_targetComp[1][q], world.comp[q]);
    for (int q = 0; q < 8; q++) PortTrackWorld::Store(g_addedComp[1][q], world.added[q]);
    const bool entry = get<uint64_t>(m, kZoomEntry) != 0, fresh = entry && get<uint32_t>(m, kSourceFrame) == frameNumber;
    const uint32_t built = fresh ? get<uint32_t>(m, kTargetCount) : 0;
    noEntry += !entry, staleList += entry && !fresh, targetsBuilt += int(built), full += built == 0x20, dropped += fresh ? int(std::min(count, 40u)) - int(built) : 0;
    if (entry) picks[in.framerTarget && get<double>(m, kTargetTime) == *g_clock ? 0 : in.lockTarget && in.lockValid && get<double>(m, kTargetTime) == in.lockTime ? 1 : in.attack && get<double>(m, kTargetTime) == in.attackTime ? 2 : get<uint32_t>(m, kLastTarget) ? 3 : 4]++;
    for (uint32_t q = 0; q < built; q++) mains += m[kTargets + 0x24 * q + 0x21], pitches += get<float>(m, kTargets + 0x24 * q + 0x18) != 0.0f;
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x9975b0 mover", uint64_t(i));
    k.eq_bytes({g_targetComp[1][0], sizeof g_targetComp[1]}, {g_targetComp[0][0], sizeof g_targetComp[0]}, "0x9975b0 framing target components", uint64_t(i));
    k.eq_bytes({g_addedComp[1][0], sizeof g_addedComp[1]}, {g_addedComp[0][0], sizeof g_addedComp[0]}, "0x9975b0 added components", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases of 0x9975b0: %d without a zoom entry, %d with a stale source list; the main target by the framer / the lock / the attack component / kept or none / none kept roughly %d/%d/%d/%d/%d; %d targets built (%d main, %d with a pitch), %d sources dropped, the list full in %d\n",
               tracks, noEntry, staleList, picks[0], picks[1], picks[2], picks[3], picks[4], targetsBuilt, mains, pitches, dropped, full);

  // 0x997ea0: the pivot.
  e.patch_jump(0x3333780, (const void*)&s_cameraBase);
  const auto oPivot = o.fn<MSABI void (*)(void*, float, void*, uint8_t)>(0x997ea0);
  int pivots = 0, grounded = 0, snapped = 0, lowered = 0, clampedToGround = 0, blends = 0, pivotLimited = 0, shifted = 0;
  for (int i = 0; i < n / 5; ++i) {
    ++pivots;
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    const bool special = r.chance(15);
    const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
    RandomBytes(g_blender, 0x200), RandomBytes(g_ground, sizeof g_ground), RandomBytes(g_config, 0x200), RandomBytes(g_pivotComp, sizeof g_pivotComp), RandomBytes(g_pivotCfg, sizeof g_pivotCfg);
    RandomBytes(g_offset[0], sizeof g_offset[0]), RandomBytes(g_camera[0], sizeof g_camera[0]), RandomBytes(g_actor, 0x20);
    put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config)), put<uint64_t>(m, 0x10, reinterpret_cast<uint64_t>(g_actor));
    put<uint16_t>(g_actor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
    PivotIn in;
    SourceIn limit;
    for (int q = 0; q < 16; q++) g_heroMatrix[q] = q < 12 ? (r.chance(40) ? Pick({0.0f, 1.0f, -1.0f, -0.0f}) : f(1.0f)) : f(700.0f);
    std::memcpy(&in.hero, g_heroMatrix, sizeof in.hero);
    for (int q = 0; q < 3; q++) g_base3[q] = special ? F(700.0f) : r.uni(-700.0f, 700.0f);
    in.base = {g_base3[0], g_base3[1], g_base3[2]};
    for (int q = 0; q < 3; q++) put<float>(g_blender, 0x110 + 0x20 + 4 * size_t(q), r.chance(30) ? 0.0f : f(2.0f));
    in.pivotOffset = get<Vec3>(g_blender, 0x130);
    put<float>(g_blender, 0xe8 + 0x58, r.chance(20) ? 0.0f : r.chance(85) ? r.uni(0.0f, 0.6f) : F(1.0f));
    in.groundInfluence = get<float>(g_blender, 0x140);
    S.ground = r.chance(88);
    g_ground[0x24c] = uint8_t(r.chance(30) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(g_ground, 0x1b8, special ? F(700.0f) : g_base3[1] - r.uni(-0.5f, 8.0f));
    in.ground = S.ground, in.groundFound = g_ground[0x24c] != 0, in.groundY = get<float>(g_ground, 0x1b8);
    uint8_t* ground = g_ground + 0x2bc;
    ground[0x1a5] = uint8_t(r.chance(55) ? 0 : r.chance(85) ? 1 : r.next()), ground[0x1a3] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(ground, 0xf4, special ? F(700.0f) : g_base3[1] + r.uni(0.0f, 6.0f)), put<float>(ground, 0xc4, special ? F(700.0f) : g_base3[1] - r.uni(0.0f, 6.0f));
    put<float>(g_config, 0x1b0, r.chance(85) ? r.uni(0.0f, 1.5f) : F(1.5f)), put<float>(g_config, 0x1b4, r.chance(85) ? r.uni(0.0f, 1.5f) : F(1.5f));
    limit.ceiling = S.ground && ground[0x1a5] != 0, limit.ceilingY = get<float>(ground, 0xf4), limit.floor = ground[0x1a3] != 0, limit.floorY = get<float>(ground, 0xc4);
    limit.groundLimit = get<float>(g_config, 0x1b0), limit.ceilingLimit = get<float>(g_config, 0x1b4);
    put<uint64_t>(g_camera[0], 0x50, r.chance(50) ? reinterpret_cast<uint64_t>(g_viewport) : 0);
    put<float>(g_camera[0], 0x74, r.chance(88) ? r.uni(0.5f, 2.0f) : F(2.0f)), put<float>(g_viewport, 0x41c, r.chance(88) ? r.uni(1.0f, 2.5f) : F(2.0f));
    in.lens = get<float>(g_camera[0], 0x74), in.viewport41c = get<float>(g_viewport, 0x41c);
    W.offsetComp = r.chance(85);
    put<float>(g_offset[0], 0x58, r.chance(40) ? Pick({0.0f, -0.0f}) : r.chance(88) ? r.uni(-1.0f, 1.0f) : F(1.0f));
    in.offsetComponent = W.offsetComp, in.offsetY = get<float>(g_offset[0], 0x58);
    put<uint64_t>(g_pivotComp, 0xa8, reinterpret_cast<uint64_t>(g_pivotCfg));
    g_pivotComp[0xb0] = uint8_t(r.chance(40) ? 0 : r.chance(85) ? 1 : r.next());
    put<float>(g_pivotCfg, 0x58, r.chance(15) ? -1.0f : r.chance(85) ? r.uni(0.0f, 1.2f) : F(1.0f)), put<float>(g_pivotCfg, 0x5c, r.chance(30) ? -1.0f : r.chance(85) ? r.uni(0.0f, 3.0f) : F(3.0f));
    put<float>(g_pivotComp, 0xbc, r.chance(88) ? r.uni(0.0f, 1.0f) : F(1.0f));
    for (int q = 0; q < 3; q++) {
      put<float>(g_pivotComp, 0x7c + 4 * size_t(q), special ? F(700.0f) : g_base3[q] + r.uni(-2.0f, 2.0f));
      put<float>(g_pivotComp, 0x90 + 4 * size_t(q), special ? F(700.0f) : r.chance(8) ? get<float>(g_pivotComp, 0x7c + 4 * size_t(q)) : g_base3[q] + r.uni(-2.0f, 2.0f));
    }
    in.blend = {g_pivotComp[0xb0] != 0, get<float>(g_pivotCfg, 0x58), get<float>(g_pivotCfg, 0x5c), get<float>(g_pivotComp, 0xbc), get<Vec3>(g_pivotComp, 0x7c), get<Vec3>(g_pivotComp, 0x90)};
    put<float>(m, kGroundY, special ? F(700.0f) : g_base3[1] - r.uni(-0.5f, 8.0f)), put<float>(m, kGroundSpeed, r.chance(88) ? r.uni(-5.0f, 5.0f) : F(5.0f));
    put<float>(m, kGroundOffset, r.chance(88) ? r.uni(-3.0f, 0.5f) : F(3.0f)), put<float>(m, kBoomExtra, r.chance(88) ? r.uni(-1.0f, 3.0f) : F(3.0f));
    put<float>(m, kDistanceGoal, r.chance(88) ? r.uni(0.0f, 10.0f) : F(10.0f)), put<float>(m, kSideHold, r.chance(60) ? Pick({0.0f, -0.0f}) : F(1.0f));
    const uint8_t snap = uint8_t(r.chance(85) ? 0 : r.chance(80) ? 1 : r.next());
    in.snap = snap != 0;
    const float dt = r.chance(8) ? F(0.1f) : r.chance(10) ? 0.0f : r.uni(0.001f, 0.05f);
    std::memcpy(g_mover[1], m, kMoverSize);
    oPivot(m, dt, g_hero, snap);
    PivotTrack(g_mover[1], dt, in, limit);
    grounded += in.ground, snapped += in.ground && in.snap, lowered += in.ground && get<float>(m, kGroundOffset) < 0.0f, blends += in.blend.on && in.blend.fraction >= 0.0f, pivotLimited += limit.ceiling;
    clampedToGround += in.ground && in.groundFound && get<float>(m, kGroundOffset) < 0.0f && std::fabs(get<float>(m, kPivot + 4) - (in.groundY + 0.0001f)) < 1e-5f;
    shifted += in.ground && in.offsetComponent && in.offsetY != 0.0f;
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x997ea0 mover", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases of 0x997ea0: %d with a ground component (%d snapped, the pivot lowered in %d, held on the ground in %d, an offset component's shift in %d), the pivot blend on in %d, under a ceiling in %d\n",
               pivots, grounded, snapped, lowered, clampedToGround, shifted, blends, pivotLimited);

  // 0x997470 and 0x992d10: the frame points.
  e.patch_jump(0x2b15fe0, (const void*)&s_jointA);
  e.patch_jump(0x2b15dc0, (const void*)&s_jointB);
  e.patch_jump(0x31151c0, (const void*)&s_matMul);
  const auto oPoints = o.fn<MSABI void (*)(void*, void*, uint8_t)>(0x997470);
  const auto oPointsOf = o.fn<MSABI void (*)(void*, void*, const float*, float, uint8_t, uint8_t)>(0x992d10);
  int pointCases = 0, direct = 0, pointsAdded[3] = {}, jointCases = 0, singles = 0;
  for (int i = 0; i < n / 5; ++i) {
    ++pointCases;
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    const bool special = r.chance(12);
    RandomBytes(g_heroActor, sizeof g_heroActor), RandomBytes(g_skel, sizeof g_skel);
    for (auto& joint : g_joint)
      for (float& v : joint) v = special ? F(700.0f) : r.uni(-700.0f, 700.0f);
    for (int q = 0; q < 3; q++) g_heroPosition[q] = special ? F(700.0f) : r.uni(-700.0f, 700.0f);
    put<uint16_t>(g_heroActor, 0x88, r.chance(50) ? uint16_t(1 + r.next() % 5) : uint16_t(0));
    g_skel[0x5f] = uint8_t(r.chance(85) ? 0 : r.next());
    const bool skel = r.chance(92);
    put<uint64_t>(g_heroActor, 0, skel ? reinterpret_cast<uint64_t>(g_skel) : 0);
    T.skel = skel && g_skel[0x5f] == 0 ? g_skel : nullptr;
    T.state = r.chance(60);
    put<float>(m, kDistance, r.chance(15) ? Pick({4.0f, 0.0f, -0.0f}) : r.chance(88) ? r.uni(0.5f, 9.0f) : F(9.0f));
    const uint8_t joints = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    PointsIn in;
    in.actor = r.chance(96), in.stateComponent = T.state, in.position = {g_heroPosition[0], g_heroPosition[1], g_heroPosition[2]}, in.joints = joints != 0;
    for (int q = 0; q < 2; q++) in.mid[q] = {g_joint[q][12], g_joint[q][13], g_joint[q][14]};
    in.top = {g_joint[2][12], g_joint[2][13], g_joint[2][14]};
    const bool whole = r.chance(50);
    if (!whole) put<int32_t>(m, kFramePointCount, r.chance(90) ? int32_t(r.next() % 21) - 2 : 16);
    std::memcpy(g_mover[1], m, kMoverSize);
    if (whole) {
      oPoints(m, in.actor ? g_heroActor : nullptr, joints);
      FramePoints(g_mover[1], in);
    } else {
      ++direct;
      const float reach = get<float>(m, kDistance) * Pick({0.5f, 1.0f, 2.0f});
      float at[3];
      for (int q = 0; q < 3; q++) at[q] = special ? F(700.0f) : r.chance(6) ? g_heroPosition[q] : g_heroPosition[q] + r.uni(-reach, reach);
      const float weight = r.chance(15) ? Pick({0.0f, -0.0f, 1.0f}) : r.chance(88) ? r.uni(-0.2f, 1.0f) : F(1.0f);
      const uint8_t single = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
      oPointsOf(m, g_heroActor, at, weight, single, joints);
      FramePointsOf(g_mover[1], {at[0], at[1], at[2]}, weight, single != 0, in);
      singles += single != 0;
    }
    jointCases += in.joints;
    if (whole && in.actor) pointsAdded[std::min(2, std::max(0, get<int32_t>(m, kFramePointCount)))]++;
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, whole ? "0x997470 mover" : "0x992d10 mover", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases of the frame points: %d of 0x992d10 on its own (%d single), 0x997470 left 0/1/2 points %d/%d/%d; the joints asked in %d\n", pointCases, direct, singles, pointsAdded[0],
               pointsAdded[1], pointsAdded[2], jointCases);
  // 0x998350 with 0x994b50: the zoom-to-fit rules' frame and the bonus for the targets off the screen. The conditions and the actions are stubs.
  e.patch_jump(0x996760, (const void*)&s_ruleApplies);
  e.patch_jump(0x993500, (const void*)&s_ruleAct);
  const auto oFit = o.fn<MSABI void (*)(void*)>(0x998350);
  const auto oPlaneFit = o.fn<MSABI float (*)(const void*, const float*, const float*)>(0x994b50);
  int fitCases = 0, fitDirect = 0, fitNoEntry = 0, fitDefault = 0, fitClose = 0, fitGrown = 0, fitRuleSpeed = 0, fitBehind = 0, fitTargets = 0, fitNear = 0, fitEdges = 0;
  for (int i = 0; i < n / 5; ++i) {
    ++fitCases;
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    for (auto& l : g_log) l.clear();
    const bool special = r.chance(12);
    const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
    RandomFraming(m, special);
    W.node = r.chance(90);
    if (r.chance(15)) {  // 0x994b50 on its own
      ++fitDirect;
      msm2::Vec4 planes[6];
      const Frustum fr = FramingFrustum(get<float>(g_camera[0], 0x74), get<float>(g_viewport, 0x41c), reinterpret_cast<const float*>(g_config + 0x198));
      FrustumPlanes(g_frame, fr.nearDist, fr.farDist, fr.left, -fr.right, fr.top, -fr.bottom, planes);
      if (special) (&planes[0].x)[r.next() % 24] = F(3.0f);
      const Vec3 p = RandomPoint(special);
      const Vec3 d = r.chance(70) ? Vec3{g_frame.r[2].x, g_frame.r[2].y, g_frame.r[2].z} : Vec3{f(1.0f), f(1.0f), f(1.0f)};
      const float got = PlaneFit(planes, p, d), want = oPlaneFit(planes, &p.x, &d.x);
      fitBehind += std::memcmp(&want, &g_zero, 4) != 0;
      k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 4}, {reinterpret_cast<const uint8_t*>(&want), 4}, "0x994b50", uint64_t(i));
      continue;
    }
    RandomBytes(g_entry, sizeof g_entry), RandomBytes(reinterpret_cast<uint8_t*>(g_rules), sizeof g_rules), RandomBytes(reinterpret_cast<uint8_t*>(&Z), sizeof Z);
    FitEntry entry;
    const float near = r.chance(50) ? 1.0f : 0.05f;  // half the cases with distances the targets off the screen can beat
    const bool held = r.chance(94);
    put<uint64_t>(m, kZoomEntry, held ? reinterpret_cast<uint64_t>(g_entry) : 0);
    fitNoEntry += !held;
    for (int l = 0; l < 3; l++) {
      const uint32_t count = r.chance(15) ? 0 : uint32_t(1 + r.next() % 8);
      put<uint64_t>(g_entry, 0x28 + 0x10 * size_t(l), reinterpret_cast<uint64_t>(g_rules[l]));  // 0x3098730: a non-negative qword is the array's address
      put<uint32_t>(g_entry, 0x30 + 0x10 * size_t(l), count);
      for (uint32_t q = 0; q < 8; q++) {
        uint8_t* rule = g_rules[l][q];
        rule[0x38] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next()), rule[0x60] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
        put<float>(rule, 0x64, r.chance(15) ? Pick({0.0f, -0.0f, -1.0f}) : r.chance(88) ? r.uni(0.0f, 6.0f) : F(6.0f));
        Z.applies[l][q] = uint8_t(r.chance(l == 2 ? 60 : 70) ? 0 : r.chance(85) ? 1 : r.next());
        Z.acts[l][q] = uint8_t(r.chance(25) ? 0 : r.chance(85) ? 1 : r.next());
        Z.writes[l][q] = r.chance(80);
        Z.fits[l][q] = r.chance(8) ? Pick({0.0f, -0.0f, -1.0f}) : r.chance(90) ? r.uni(2.0f, 12.0f) * near : F(12.0f);
        if (q < count) entry.rules[l].push_back({rule[0x38] != 0, rule[0x60] != 0, get<float>(rule, 0x64), {}, {}});
      }
    }
    put<float>(g_entry, 0x18, r.chance(88) ? r.uni(2.0f, 8.0f) * near : F(8.0f));
    put<float>(g_entry, 0x24, r.chance(10) ? Pick({0.0f, 1.0e9f}) : r.chance(88) ? r.uni(3.0f, 40.0f) : F(40.0f));
    put<float>(g_entry, 0x78, r.chance(15) ? Pick({0.0f, -0.0f, -1.0f}) : r.chance(88) ? r.uni(0.0f, 6.0f) : F(6.0f));
    entry.defaultDistance = get<float>(g_entry, 0x18), entry.offScreenMaxIgnore = get<float>(g_entry, 0x24), entry.defaultBonus = get<float>(g_entry, 0x78);
    // The pivot at the frame's position or near it; the targets round the frustum's edges, 1 m lower than the points fitted.
    const msm2::Mat4& a = g_frame;
    const Vec3 pivot = r.chance(80) ? Vec3{a.r[3].x, a.r[3].y, a.r[3].z} : Vec3{a.r[3].x + f(2.0f), a.r[3].y + f(2.0f), a.r[3].z + f(2.0f)};
    std::memcpy(m + kPivot, &pivot, 12);
    const uint32_t targets = r.chance(10) ? 0 : r.chance(90) ? uint32_t(1 + r.next() % 12) : uint32_t(r.next() % 70);
    const bool edge = r.chance(6);  // targets at exactly EnemyOffScreenMaxIgnoreDist (8 m) of a pivot of whole numbers
    const Vec3 at = edge ? Vec3{float(int(r.next() % 9) - 4), float(int(r.next() % 9)), float(int(r.next() % 9) - 4)} : pivot;
    if (edge) put<float>(g_entry, 0x24, 8.0f), entry.offScreenMaxIgnore = 8.0f;
    for (uint32_t t = 0; t < 70; t++) {  // 0x998350 does not cap the count: past 32 it reads the source list and the words behind as places
      Vec3 p = RandomPoint(special);
      p.y -= 1.0f;
      if (edge) {
        const float reach = r.chance(70) ? 8.0f : Pick({7.999999f, 8.000001f});
        const int axis = int(r.next() % 3);
        p = {at.x + (axis == 0 ? reach : 0.0f) * (r.chance(50) ? 1.0f : -1.0f), at.y - 1.0f + (axis == 1 ? reach : 0.0f) * (r.chance(50) ? 1.0f : -1.0f), at.z + (axis == 2 ? reach : 0.0f) * (r.chance(50) ? 1.0f : -1.0f)};
      }
      std::memcpy(m + kTargets + 0x24 * size_t(t) + 0xc, &p, 12);
    }
    put<uint32_t>(m, kTargetCount, edge ? uint32_t(1 + r.next() % 3) : targets);
    std::memcpy(m + kPivot, &at, 12);
    m[kCloseMode] = uint8_t(r.chance(50) ? 0 : r.chance(85) ? 1 : r.next());
    *g_clock = r.uni(0.0f, 4000.0f);
    FitIn in;
    in.entry = held ? &entry : nullptr, in.now = *g_clock;
    in.frustum = FramingFrustum(get<float>(g_camera[0], 0x74), get<float>(g_viewport, 0x41c), reinterpret_cast<const float*>(g_config + 0x198));
    std::memcpy(g_mover[1], m, kMoverSize);
    uint8_t rulesBefore[sizeof g_rules];
    std::memcpy(rulesBefore, g_rules, sizeof g_rules);
    oFit(m);
    FitStubs world;
    const FitOut out = ZoomFit(g_mover[1], in, world);
    if (out.ran) put<uint64_t>(g_mover[1], kZoomSpeed, reinterpret_cast<uint64_t>(out.speedList < 0 ? g_entry + 0x58 : g_rules[out.speedList][out.speedIndex] + 0x40));
    for (int l = 0; l < 3 && out.ran; l++)  // the rules' DebugState, and nothing else of the rules
      for (size_t q = 0; q < out.state[l].size(); q++) put<uint32_t>(rulesBefore + (g_rules[l][q] - g_rules[0][0]), 0x68, out.state[l][q]);
    fitDefault += out.ran && get<float>(m, kRuleFit) != -1.0f, fitClose += out.ran && m[kCloseMode] != 0, fitRuleSpeed += out.speedList >= 0;
    fitTargets += out.ran ? int(get<uint32_t>(m, kTargetCount)) : 0, fitEdges += out.ran && edge;
    if (out.ran) {
      float last = -1.0f;
      for (const auto& l : g_log[1])
        if (l.id == kLAct && Z.writes[int(l.v[0])][int(l.v[1])]) last = Z.fits[int(l.v[0])][int(l.v[1])];
      const float base = last >= 0.0f ? last : entry.defaultDistance;
      fitGrown += get<float>(m, kFitDistance) > base, fitNear += get<float>(m, kFitDistance) == base;
    }
    k.eq_u32(SameLogs(), 1, "0x998350 calls of the conditions and the actions", uint64_t(i));
    k.eq_bytes({rulesBefore, sizeof rulesBefore}, {reinterpret_cast<const uint8_t*>(g_rules), sizeof g_rules}, "0x998350 rules", uint64_t(i));
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x998350 mover", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases of the zoom-to-fit rules: %d of 0x994b50 on its own (not 0 in %d), 0x998350 without an entry %d, a default rule gave +0x1088 in %d, the close mode on after in %d, a rule's speed in %d, %d targets (%d cases with targets at the reach's edge), the fit distance above the rules' in %d and the rules' own in %d\n",
               fitCases, fitDirect, fitBehind, fitNoEntry, fitDefault, fitClose, fitRuleSpeed, fitTargets, fitEdges, fitGrown, fitNear);
  std::fprintf(stderr, "%d cases: %d 0x9945e0, %d 0x9941f0 (the point behind 0/1/2/3/more planes %d/%d/%d/%d/%d), %d 0x993100 (%d points, the pivot moved in %d)\n", n, counts[1], counts[2], behind[0],
               behind[1], behind[2], behind[3], behind[4], counts[3], points, pivotsMoved);
  std::fprintf(stderr, "%d cases of 0x996a50: %d without a speed, %d with the boom modified (hysteresis skipped), %d took a change, %d arrived, direction after -1/0/1 %d/%d/%d; the blended distance taken %d, the held copy eased %d\n",
               counts[0], noSpeed, skipped, changes, arrivals, dirs[0], dirs[1], dirs[2], taken, eased);
  std::fprintf(stderr, "%d cases of 0x990870: %d ran (%d set the lens, %d framed, %d moved the offset component, %d set a position, %d left the scale below 1)\n", counts[4], solved, lensSet, framed, offsets,
               positions, shortened);
  std::fprintf(stderr, "%d cases of 0x996910: none / the first entry / a later one %d/%d/%d; %d cases of 0x990f30 (%d with the scale held at 1)\n", counts[5], picked[0], picked[1], picked[2], counts[6], held);
  return k.report();
}
