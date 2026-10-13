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
// Usage: combat_camera_oracle <recordings dir> <test set file> [cases]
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

MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the mover's handles
  const uint8_t* h = reinterpret_cast<uint8_t*>(handle);
  if (h == g_mover[0] + 0x1008) return g_blender;
  if (h == g_mover[0] + 0x48) return g_camera[0];
  if (h == g_mover[0] + 0x1014) return g_hitfx;
  if (h == g_mover[0] + 0xff0) return g_pitch;
  if (h == g_mover[0] + 0xfec) return S.ground ? g_ground : nullptr;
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
MSABI float* s_heroPosition(uint8_t* actor) {  // 0x378800
  if (actor != g_heroActor) ERR;
  return g_heroPosition;
}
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
  std::fprintf(stderr, "%d cases: %d 0x9945e0, %d 0x9941f0 (the point behind 0/1/2/3/more planes %d/%d/%d/%d/%d), %d 0x993100 (%d points, the pivot moved in %d)\n", n, counts[1], counts[2], behind[0],
               behind[1], behind[2], behind[3], behind[4], counts[3], points, pivotsMoved);
  std::fprintf(stderr, "%d cases of 0x996a50: %d without a speed, %d with the boom modified (hysteresis skipped), %d took a change, %d arrived, direction after -1/0/1 %d/%d/%d; the blended distance taken %d, the held copy eased %d\n",
               counts[0], noSpeed, skipped, changes, arrivals, dirs[0], dirs[1], dirs[2], taken, eased);
  std::fprintf(stderr, "%d cases of 0x990870: %d ran (%d set the lens, %d framed, %d moved the offset component, %d set a position, %d left the scale below 1)\n", counts[4], solved, lensSet, framed, offsets,
               positions, shortened);
  std::fprintf(stderr, "%d cases of 0x996910: none / the first entry / a later one %d/%d/%d; %d cases of 0x990f30 (%d with the scale held at 1)\n", counts[5], picked[0], picked[1], picked[2], counts[6], held);
  return k.report();
}
