// Oracle test of port/camera/combat_enter.cpp against Spider-Man2.exe (docs/re/combat-camera.md section 7d): the combat mover's C++ constructor
// 0x991a30, its init vf0 0x98f8c0, its enter vf12 0x990180 and its frame start vf10 0x9906a0.
// Run as the exe's own code: the member constructors 0x991e00 / 0x992140, the components' enters 0x9cac70 / 0x9c2dc0 / 0x9a7530 / 0x9d7160 / 0x9d8e70
// with the state value's 0x3676910, the blender's accessors 0x9c9770 / 0x9c9730 / 0x9c9c40, and the math (0x3126910, 0x4c15d0,
// 0x3128ae0, 0x311dad0, 0x31297d0).
// Stubs that answer what they read of the world: the handle resolve 0x29bd7b0, the component lookups 0x29bd860 / 0x29bea20, the camera component's
// weight 0x29838f0 and node 0x2983930, the node's vf11 / vf20, the actor's matrix 0x3967b0 and position 0x29ba760, the component factory 0x28a42c0, the
// active test 0x3361940, the actor's id 0x29ba730.
// Stubs for the steps that are ports with oracles of their own (tests/camera/combat_camera_oracle.cpp, combat_context_blender_oracle.cpp, the hit
// effects' and the follow camera's): each logs its call and arguments and writes the case's numbers into the words the enter reads after it, and the
// port's world does the same on its side, so that the order, the arguments and what is read after are checked: the blender's update 0x9d2360 (the
// blended pitch limits), the distance step 0x996a50 (+0x564, the snap byte), the zoom entry pick 0x996910 (+0x540, +0x550), the collision source
// 0x996b40 (+0xfd4), the pivot 0x997ea0 (+0xfbc, +0xfb0), the frame points 0x997470 (+0x538), the hit effects' reset 0x9d3210, the transform's set
// 0x2cf66b0, FollowCameraMover's vf12 0x999960 and vf0 0x9998f0, LookCameraMover's 0x3346f60 and vf10 0x3344100, the three components' updates
// 0x9d7190 / 0x9a7540 / 0x9c2850; the base constructors 0x2d695d0 / 0x390a140 do nothing (below +0x3d8: not compared).
// Compared: the mover's 0x1130 bytes (from +0x3d8 for the constructor and the init), the blender's first 0x400 bytes, the framer, the pre-rotate, the
// byte the auto-rotate's enter clears, the logged calls with their arguments.
// Half of the enter's cases draw their numbers from the thresholds (the stick's idle time on the config's, the taken pitch on a blended limit, a view
// straight up or down, a zero view).
// Usage: combat_enter_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_enter.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;
using msm2::Mat4;
using msm2::Quat;
using msm2::Vec3;

#define MSABI __attribute__((ms_abi))

namespace {
constexpr size_t kAutoObj = 0xc9b0;
struct Side {  // the objects one side (the exe's or the port's) writes
  alignas(16) uint8_t mover[kMoverSize], blender[0x600], framer[0x90], pre[0x70], autoObj[kAutoObj];
};
Side g_exe, g_port;
alignas(16) uint8_t g_camera[0x80], g_node[0x40], g_hero[0x90], g_heroComp[5][0x130], g_cameraActor[0x90], g_transform[0x80], g_from[0x20], g_fromActor[0x90];
alignas(16) uint8_t g_request[0x80], g_config[0x830], g_autoRotate[0x60], g_offset[0x8], g_hitEffects[0x8], g_prius[0x100], g_initArgs[0x10], g_made[7][0x20];
uint64_t g_nodeVtable[32];
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct World {
  float weight = 0;
  bool node = false, hero = false, present[5] = {}, hasFramer = false, hasOffset = false, hasAuto = false, active = false;
  Mat4 fromMat{}, nodeMat{}, ownMat{};
  Vec3 actorPosition{};
  Quat turn{};
  // what the stubbed steps write
  float pitchMin = 0, pitchMax = 0, distance = 0;
  uint64_t zoomEntry = 0;
  uint32_t zoomName = 0;
  Vec3 source{}, pivot{};
  int32_t points = 0;
} g_w;
Mat4 g_ownNow;  // the camera actor's matrix: the enter's set replaces it

struct Event {
  int what;
  float f[16];
  uint64_t a, b, sum;
  bool operator==(const Event& o) const { return what == o.what && std::memcmp(f, o.f, sizeof f) == 0 && a == o.a && b == o.b && sum == o.sum; }
};
std::vector<Event> g_logExe, g_logPort;
enum { kEvBlender = 1, kEvDistance, kEvZoom, kEvSource, kEvPivot, kEvSet, kEvHit, kEvPoints, kEvTail, kEvBaseInit, kEvLookInit, kEvBase, kEvFramer, kEvOffset, kEvAuto };
// A logged call carries a sum of its side's mover and blender as they are at the call: a write moved across a call shows.
bool g_noSum;  // the init: its two logged calls come between its writes, which the port does at once
uint64_t Sum(const Side& s) {
  if (g_noSum) return 0;
  uint64_t h = 0xcbf29ce484222325ull;
  for (size_t i = 0; i + 8 <= kMoverSize; i += 8) h = (h ^ get<uint64_t>(s.mover, i)) * 0x100000001b3ull;
  for (size_t i = 0; i + 8 <= 0x400; i += 8) h = (h ^ get<uint64_t>(s.blender, i)) * 0x100000001b3ull;
  return h;
}
void Log(std::vector<Event>& log, int what, uint64_t a = 0, uint64_t b = 0, const float* f = nullptr, int n = 0) {
  Event e{};
  e.what = what, e.a = a, e.b = b;
  e.sum = Sum(&log == &g_logExe ? g_exe : g_port);
  if (f) std::memcpy(e.f, f, sizeof(float) * size_t(n));
  log.push_back(e);
}

// The steps' writes, the same on both sides.
void DoBlenderUpdate(Side& s) { put<float>(s.blender, 0x2b8 + 0x2c, g_w.pitchMin), put<float>(s.blender, 0x2b8 + 0x34, g_w.pitchMax); }
void DoDistance(Side& s) { put<float>(s.mover, kDistance, g_w.distance), s.mover[kDistanceSnap] = 0; }
void DoZoom(Side& s) { put<uint64_t>(s.mover, kZoomEntry, g_w.zoomEntry), put<uint32_t>(s.mover, kZoomName, g_w.zoomName); }
void DoSource(Side& s) { put<Vec3>(s.mover, kCollisionSource, g_w.source); }
void DoPivot(Side& s) { put<Vec3>(s.mover, kPivot, g_w.pivot), put<Vec3>(s.mover, kTarget, g_w.pivot); }
void DoPoints(Side& s) { put<int32_t>(s.mover, kFramePointCount, g_w.points); }

MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0
  const uint8_t* at = reinterpret_cast<const uint8_t*>(handle);
  const uint8_t* m = g_exe.mover;
  if (at == m + 0x48) return g_camera;
  if (at == m + kBlender) return g_exe.blender;
  if (at == m + kAutoRotate) return g_w.hasAuto ? g_autoRotate : nullptr;
  if (at == m + kOffsetComponent) return g_w.hasOffset ? g_offset : nullptr;
  if (at == m + kFramer) return g_w.hasFramer ? g_exe.framer : nullptr;
  if (at == m + kPreRotate) return g_exe.pre;
  if (at == m + kHitEffects) return g_hitEffects;
  ERR;
  return nullptr;
}
MSABI float s_weight(uint8_t* camera) {  // 0x29838f0
  if (camera != g_camera) ERR;
  return g_w.weight;
}
MSABI uint8_t* s_node(uint8_t* camera) {  // 0x2983930
  if (camera != g_camera) ERR;
  return g_w.node ? g_node : nullptr;
}
MSABI Mat4* s_nodeMatrix(uint8_t* node, Mat4* out) {  // the node's vf11
  if (node != g_node) ERR;
  *out = g_w.nodeMat;
  return out;
}
MSABI Quat* s_nodeTurn(uint8_t* node, Quat* out) {  // the node's vf20
  if (node != g_node) ERR;
  *out = g_w.turn;
  return out;
}
uint8_t* Lookup(uint8_t* table, const void* cls, int delta) {
  uint8_t* actor = table - delta;
  if (actor != g_hero || (get<uint16_t>(actor, 0x88) != 0) != (delta == 0x80)) ERR;
  static const uint64_t kClasses[5] = {0xc2208d0, 0xb222370, 0xb1f2fe0, 0xb1eff90, 0xc22b320};
  const uint64_t rva = reinterpret_cast<uint64_t>(cls) - g_base;
  for (int i = 0; i < 5; i++)
    if (rva == kClasses[i]) return g_w.present[i] ? g_heroComp[i] : nullptr;
  ERR;
  return nullptr;
}
MSABI uint8_t* s_look80(uint8_t* table, const void* cls) { return Lookup(table, cls, 0x80); }  // 0x29bd860
MSABI uint8_t* s_look58(uint8_t* table, const void* cls) { return Lookup(table, cls, 0x58); }  // 0x29bea20
MSABI void s_blenderUpdate(uint8_t* blender, float dt) {  // 0x9d2360
  if (blender != g_exe.blender || blender[0x7f] != 1) ERR;
  Log(g_logExe, kEvBlender, 0, 0, &dt, 1);
  DoBlenderUpdate(g_exe);
}
MSABI void s_distance(uint8_t* mover, float dt) {  // 0x996a50
  if (mover != g_exe.mover) ERR;
  Log(g_logExe, kEvDistance, 0, 0, &dt, 1);
  DoDistance(g_exe);
}
MSABI void s_zoom(uint8_t* mover) {  // 0x996910
  if (mover != g_exe.mover) ERR;
  Log(g_logExe, kEvZoom);
  DoZoom(g_exe);
}
MSABI void s_source(uint8_t* mover, uint8_t* node, uint8_t one) {  // 0x996b40
  if (mover != g_exe.mover || node != g_node) ERR;
  Log(g_logExe, kEvSource, one);
  DoSource(g_exe);
}
MSABI void s_pivot(uint8_t* mover, float dt, uint8_t* node, uint8_t snap) {  // 0x997ea0
  if (mover != g_exe.mover || node != g_node) ERR;
  Log(g_logExe, kEvPivot, snap, 0, &dt, 1);
  DoPivot(g_exe);
}
MSABI Mat4* s_actorMatrix(uint8_t* actor, Mat4* scratch) {  // 0x3967b0
  (void)scratch;
  if (actor == g_fromActor) return &g_w.fromMat;
  if (actor == g_cameraActor) return &g_ownNow;
  ERR;
  return &g_ownNow;
}
MSABI void s_setTransform(uint8_t* transform, const Mat4* matrix, uint8_t* at70) {  // 0x2cf66b0
  if (transform != g_transform || at70 != g_transform + 0x70) ERR;
  Log(g_logExe, kEvSet, 0, 0, &matrix->r[0].x, 16);
  g_ownNow = *matrix;
}
MSABI void s_hitReset(uint8_t* c) {  // 0x9d3210
  if (c != g_hitEffects) ERR;
  Log(g_logExe, kEvHit);
}
MSABI void s_points(uint8_t* mover, uint8_t* actor, uint32_t joints) {  // 0x997470
  if (mover != g_exe.mover || actor != (g_w.node && g_w.hero ? g_hero : nullptr)) ERR;
  Log(g_logExe, kEvPoints, joints);
  DoPoints(g_exe);
}
MSABI void s_tail(uint8_t* mover, uint8_t* from, uint8_t* request) {  // 0x999960
  if (mover != g_exe.mover) ERR;
  Log(g_logExe, kEvTail, from != nullptr, request != nullptr);
}
MSABI void* s_nothing(void* self) { return self; }  // 0x2d695d0, 0x390a140
MSABI void s_baseInit(uint8_t* mover, uint8_t* args) {  // 0x9998f0
  if (mover != g_exe.mover || args != g_initArgs) ERR;
  Log(g_logExe, kEvBaseInit);
}
MSABI void s_lookInit(uint8_t* mover, uint64_t data) {  // 0x3346f60
  if (mover != g_exe.mover) ERR;
  Log(g_logExe, kEvLookInit, data);
}
MSABI float* s_position(uint8_t* mover) {  // 0x29ba760
  if (mover != g_exe.mover) ERR;
  return &g_w.actorPosition.x;
}
MSABI uint8_t* s_make(uint8_t* actor, const void* cls, void* args) {  // 0x28a42c0
  (void)args;
  if (actor != g_cameraActor) ERR;
  static const uint64_t kClasses[7] = {0xae767a0, 0xae76690, 0xae76cb0, 0xae76ab0, 0xae73f70, 0xae76bb0, 0xae768b0};
  const uint64_t rva = reinterpret_cast<uint64_t>(cls) - g_base;
  for (int i = 0; i < 7; i++)
    if (rva == kClasses[i]) return g_made[i];
  ERR;
  return g_made[0];
}
uint32_t g_actorId;
MSABI uint32_t* s_ownHandle(uint8_t* mover, uint32_t* out) {  // 0x29ba730: the id of the component's actor (the oracle's own stub answers 0)
  if (mover != g_exe.mover) ERR;
  *out = g_actorId;
  return out;
}
MSABI uint8_t s_active(uint32_t id, uint8_t a, uint8_t b) {  // 0x3361940
  if (id != g_actorId || a != 1 || b != 1) ERR;
  return g_w.active;
}
MSABI void s_base(uint8_t* mover, float dt) {  // 0x3344100
  if (mover != g_exe.mover) ERR;
  Log(g_logExe, kEvBase, 0, 0, &dt, 1);
}
MSABI void s_framerUpdate(uint8_t* c, float dt) {  // 0x9d7190
  if (c != g_exe.framer) ERR;
  Log(g_logExe, kEvFramer, 0, 0, &dt, 1);
}
MSABI void s_offsetUpdate(uint8_t* c) {  // 0x9a7540
  if (c != g_offset) ERR;
  Log(g_logExe, kEvOffset);
}
MSABI void s_autoUpdate(uint8_t* c, float dt) {  // 0x9c2850
  if (c != g_autoRotate) ERR;
  Log(g_logExe, kEvAuto, 0, 0, &dt, 1);
}

double g_now;
struct PortEnterWorld final : EnterWorld {
  void BlenderEnter(bool blending) override {
    msm2::combatcam::BlenderEnter(g_port.blender, blending, [] {
      const float dt = 0.0f;
      Log(g_logPort, kEvBlender, 0, 0, &dt, 1);
      DoBlenderUpdate(g_port);
    });
  }
  void Distance(uint8_t*) override {
    const float dt = 0.0f;
    Log(g_logPort, kEvDistance, 0, 0, &dt, 1);
    DoDistance(g_port);
  }
  void PickZoom(uint8_t*) override {
    Log(g_logPort, kEvZoom);
    DoZoom(g_port);
  }
  void ComponentsEnter(bool blending) override {
    if (g_w.hasAuto && AutoRotateEnterClears(blending, get<uint64_t>(g_autoRotate, 0x58) != 0)) g_port.autoObj[0xc9ac] = 0;
    if (g_w.hasFramer) FramerEnter(g_port.framer, blending);
    PreRotateEnter(g_port.pre, g_now, float(g_now));
  }
  void CollisionSource(uint8_t*) override {
    Log(g_logPort, kEvSource, 1);
    DoSource(g_port);
  }
  void Pivot(uint8_t*) override {
    const float dt = 0.0f;
    Log(g_logPort, kEvPivot, 1, 0, &dt, 1);
    DoPivot(g_port);
  }
  Mat4 own = g_w.ownMat;
  Mat4 ViewMatrix(View which) override { return which == kFrom ? g_w.fromMat : which == kNode ? g_w.nodeMat : own; }
  void PitchLimits(float& lo, float& hi) override { lo = get<float>(g_port.blender, 0x2b8 + 0x2c), hi = get<float>(g_port.blender, 0x2b8 + 0x34); }
  void SetActor(const Mat4& matrix) override {
    Log(g_logPort, kEvSet, 0, 0, &matrix.r[0].x, 16);
    own = matrix;
  }
  void HitEffectsReset() override { Log(g_logPort, kEvHit); }
  Mat4 ActorMatrix() override { return own; }
  void FramePoints(uint8_t*) override {
    Log(g_logPort, kEvPoints, 0);
    DoPoints(g_port);
  }
};
struct PortFrameWorld final : FrameStartWorld {
  void Base(float dt) override { Log(g_logPort, kEvBase, 0, 0, &dt, 1); }
  void Framer(float dt) override {
    if (g_w.hasFramer) Log(g_logPort, kEvFramer, 0, 0, &dt, 1);
  }
  void Offset() override {
    if (g_w.hasOffset) Log(g_logPort, kEvOffset);
  }
  void AutoRotate(float dt) override {
    if (g_w.hasAuto) Log(g_logPort, kEvAuto, 0, 0, &dt, 1);
  }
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
Mat4 RandomMatrix(bool marks) {
  Rng& r = *g_rng;
  Mat4 m;
  for (auto& row : m.r) row = {r.f(2.0f), r.f(2.0f), r.f(2.0f), r.f(1.0f)};
  m.r[3] = {r.f(300.0f), r.f(300.0f), r.f(300.0f), 1.0f};
  if (marks) switch (r.next() % 8) {
      case 0: m.r[2] = {0.0f, 0.0f, 0.0f, 0.0f}; break;
      case 1: m.r[2] = {0.0f, 1.0f, 0.0f, 0.0f}; break;
      case 2: m.r[2] = {0.0f, -1.0f, 0.0f, 0.0f}; break;
      case 3: m.r[2] = {0.0f, 0.0f, 1.0f, 0.0f}; break;
      case 4: m.r[1] = {m.r[2].x, m.r[2].y, m.r[2].z, 0.0f}; break;  // the up along the view
      case 5: m.r[1] = {0.0f, 0.0f, 0.0f, 0.0f}; break;
      default: break;
    }
  return m;
}
void Same(Side& a, Side& b) { std::memcpy(&b, &a, sizeof(Side)); }
}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_enter_oracle"};
  Rng r(990180);
  g_rng = &r;
  g_base = o.exe.base;
  struct Stub {
    uint32_t rva;
    const void* f;
  };
  const Stub stubs[] = {
      {0x29bd7b0, (const void*)&s_resolve},   {0x29838f0, (const void*)&s_weight},      {0x2983930, (const void*)&s_node},        {0x29bd860, (const void*)&s_look80},     {0x29bea20, (const void*)&s_look58},
      {0x9d2360, (const void*)&s_blenderUpdate}, {0x996a50, (const void*)&s_distance},  {0x996910, (const void*)&s_zoom},         {0x996b40, (const void*)&s_source},      {0x997ea0, (const void*)&s_pivot},
      {0x3967b0, (const void*)&s_actorMatrix}, {0x2cf66b0, (const void*)&s_setTransform}, {0x9d3210, (const void*)&s_hitReset},   {0x997470, (const void*)&s_points},      {0x999960, (const void*)&s_tail},
      {0x2d695d0, (const void*)&s_nothing},   {0x390a140, (const void*)&s_nothing},     {0x9998f0, (const void*)&s_baseInit},     {0x3346f60, (const void*)&s_lookInit},   {0x29ba760, (const void*)&s_position},
      {0x28a42c0, (const void*)&s_make},      {0x3361940, (const void*)&s_active}, {0x29ba730, (const void*)&s_ownHandle},      {0x3344100, (const void*)&s_base},        {0x9d7190, (const void*)&s_framerUpdate}, {0x9a7540, (const void*)&s_offsetUpdate},
      {0x9c2850, (const void*)&s_autoUpdate}};
  for (const Stub& stub : stubs) o.exe.patch_jump(stub.rva, stub.f);
  const auto oConstruct = o.fn<MSABI void* (*)(void*)>(0x991a30);
  const auto oInit = o.fn<MSABI void (*)(void*, void*)>(0x98f8c0);
  const auto oEnter = o.fn<MSABI void (*)(void*, void*, void*)>(0x990180);
  const auto oFrameStart = o.fn<MSABI void (*)(void*, float)>(0x9906a0);
  double* const clock = reinterpret_cast<double*>(o.exe.base + 0xc10e6e0);
  const Mat4 identity = *reinterpret_cast<const Mat4*>(o.exe.base + 0xa019980);
  g_nodeVtable[11] = uint64_t(&s_nodeMatrix), g_nodeVtable[20] = uint64_t(&s_nodeTurn);
  put<uint64_t*>(g_node, 0, g_nodeVtable);
  put<uint8_t*>(g_from, 0x10, g_fromActor);
  put<uint8_t*>(g_initArgs, 8, g_prius);
  for (int i = 0; i < 7; i++) put<uint32_t>(g_made[i], 0x1c, 0x00a00000u + uint32_t(i) * 0x101);

  uint64_t blendingCases = 0, clamped = 0, fromView = 0, nodeView = 0, ownView = 0, noHero = 0, activeCases = 0;
  for (int c = 0; c < n; c++) {
    const bool marks = c % 2 == 1;
    g_err = 0, g_logExe.clear(), g_logPort.clear();
    Fill(g_exe.mover, kMoverSize), Fill(g_exe.blender, sizeof g_exe.blender), Fill(g_exe.framer, sizeof g_exe.framer), Fill(g_exe.pre, sizeof g_exe.pre);
    g_exe.autoObj[0xc9ac] = uint8_t(r.next());
    put<uint8_t*>(g_exe.mover, 0x10, g_cameraActor);
    put<uint8_t*>(g_exe.mover, kConfig, g_config);
    const bool actorNode = r.chance(90);
    put<uint8_t*>(g_cameraActor, 0, actorNode ? g_transform : nullptr);
    put<uint16_t>(g_cameraActor, 8, uint16_t(r.next())), put<uint32_t>(g_cameraActor, 0xc, uint32_t(r.next()));
    g_actorId = (uint32_t(get<uint16_t>(g_cameraActor, 8)) & 0x7ff) << 20 | (get<uint32_t>(g_cameraActor, 0xc) & 0xfffff);
    g_w = World{};
    g_w.node = r.chance(92), g_w.hero = r.chance(92);
    put<uint8_t*>(g_node, 0x10, g_w.hero ? g_hero : nullptr);
    put<uint16_t>(g_hero, 0x88, uint16_t(r.next() % 2));
    g_w.hasFramer = r.chance(90), g_w.hasOffset = r.chance(90), g_w.hasAuto = r.chance(90);
    g_w.fromMat = RandomMatrix(marks), g_w.nodeMat = RandomMatrix(marks), g_w.ownMat = RandomMatrix(marks);
    g_w.actorPosition = {r.f(300.0f), r.f(300.0f), r.f(300.0f)};
    g_w.turn = {r.f(1.0f), r.f(1.0f), r.f(1.0f), r.f(1.0f)};
    g_now = *clock = double(r.uni(0.0f, 2000.0f));
    const int which = c % 16;

    if (which == 0) {  // ---- the constructor
      Same(g_exe, g_port);
      oConstruct(g_exe.mover);
      Construct(g_port.mover);
      k.eq_bytes({g_exe.mover + 0x3d8, kMoverSize - 0x3d8}, {g_port.mover + 0x3d8, kMoverSize - 0x3d8}, "0x991a30 the mover from +0x3d8", c);
    } else if (which == 1) {  // ---- the init, on a constructed mover whose assets are not there
      Construct(g_exe.mover);
      Fill(g_exe.mover + 0x438, kMoverSize - 0x438);  // every word but the asset references random again: the init's own writes show
      Same(g_exe, g_port);
      std::memset(g_prius, 0, sizeof g_prius);
      put<uint64_t>(g_initArgs, 0, r.next());
      InitIn in;
      in.config = uint64_t(g_prius);
      in.actorMatrix = actorNode ? g_w.ownMat : identity;
      std::memcpy(g_transform, &g_w.ownMat, sizeof(Mat4));
      in.actorPosition = g_w.actorPosition;
      const uint32_t made[7] = {get<uint32_t>(g_made[0], 0x1c), get<uint32_t>(g_made[1], 0x1c), get<uint32_t>(g_made[2], 0x1c), get<uint32_t>(g_made[3], 0x1c),
                                get<uint32_t>(g_made[4], 0x1c), get<uint32_t>(g_made[5], 0x1c), get<uint32_t>(g_made[6], 0x1c)};
      in.blender = made[0], in.autoRotate = made[1], in.preRotate = made[2], in.pivotBlend = made[3], in.offsetComponent = made[4], in.framer = made[5],
      in.hitEffects = made[6];
      g_noSum = true;
      oInit(g_exe.mover, g_initArgs);
      Log(g_logPort, kEvBaseInit);
      Log(g_logPort, kEvLookInit, get<uint64_t>(g_initArgs, 0));
      Init(g_port.mover, in);
      g_noSum = false;
      k.eq_bytes({g_exe.mover + 0x3d8, kMoverSize - 0x3d8}, {g_port.mover + 0x3d8, kMoverSize - 0x3d8}, "0x98f8c0 the mover from +0x3d8", c);
    } else if (which == 2 || which == 3) {  // ---- the frame start
      g_w.active = r.chance(60);
      const float dt = r.chance(10) ? r.f(1.0f) : r.uni(0.0f, 0.05f);
      Same(g_exe, g_port);
      FrameStartIn in;
      in.active = g_w.active, in.node = g_w.node, in.nodeTurn = g_w.turn, in.blender = g_port.blender, in.dt = dt;
      oFrameStart(g_exe.mover, dt);
      PortFrameWorld world;
      FrameStart(g_port.mover, in, world);
      k.eq_bytes({g_exe.mover, kMoverSize}, {g_port.mover, kMoverSize}, "0x9906a0 the mover", c);
      activeCases += g_w.active;
    } else {  // ---- the enter
      EnterIn in;
      g_w.hasFramer = g_w.hasAuto = true;  // the enter does not test its components (a missing one faults in the exe)
      g_w.weight = r.chance(25) ? Near({0.0f}, 1.0f) : 0.0f;
      in.blending = g_w.weight > 0.0f;
      in.node = g_w.node, in.hero = g_w.node && g_w.hero;
      for (int i = 0; i < 5; i++) {
        g_w.present[i] = r.chance(85);
        put<uint32_t>(g_heroComp[i], 0x1c, uint32_t(r.next()));
        in.heroHandles[i] = g_w.present[i] ? get<uint32_t>(g_heroComp[i], 0x1c) : 0;
      }
      in.from = r.chance(70), in.request = r.chance(95);
      if (!in.request && !in.from && in.node) in.request = true;  // the exe reads a null request's byte there
      static const uint32_t kFlags[6] = {0, 0x10, 2, 0x12, 0x2000, 0x81};
      in.flags = r.chance(70) ? kFlags[r.next() % 6] : uint32_t(r.next());
      put<uint32_t>(g_request, 0x70, in.flags);
      in.noTurnTime = r.uni(0.0f, 3.0f);
      put<float>(g_config, 0xf4, in.noTurnTime);
      in.stick = g_w.present[3];
      in.stickIdle = marks ? Near({in.noTurnTime, 0.0f}, 5.0f) : r.f(5.0f);
      put<float>(g_heroComp[3], 0x128, in.stickIdle);
      in.actorNode = actorNode;
      g_ownNow = g_w.ownMat;
      g_w.distance = r.chance(10) ? r.f(10.0f) : r.uni(1.0f, 12.0f);
      g_w.zoomEntry = r.next(), g_w.zoomName = uint32_t(r.next());
      g_w.source = {r.f(300.0f), r.f(300.0f), r.f(300.0f)}, g_w.pivot = {r.f(300.0f), r.f(300.0f), r.f(300.0f)};
      g_w.points = int32_t(r.next() % 17);
      // The blended limits: on the marks half one of them is the taken pitch itself (in degrees) or a neighbour.
      const bool own = in.request && (in.flags & 0x10);
      const Mat4& view = in.from && !own ? g_w.fromMat : in.node && in.request && (in.flags & 2) ? g_w.nodeMat : g_w.ownMat;
      const float pitchDegrees = msm2::NegElev({view.r[2].x, view.r[2].y, view.r[2].z}) / 0.0174532925f;
      g_w.pitchMin = marks && r.chance(50) ? Near({pitchDegrees}, 90.0f) : r.uni(-90.0f, 20.0f);
      g_w.pitchMax = marks && r.chance(50) ? Near({pitchDegrees}, 90.0f) : r.uni(-20.0f, 90.0f);
      if (r.chance(3)) g_w.pitchMin = r.f(90.0f);
      if (r.chance(3)) g_w.pitchMax = r.f(90.0f);
      put<uint8_t*>(g_autoRotate, 0x58, r.chance(90) ? g_exe.autoObj : nullptr);
      put<double>(g_exe.pre, 0x60, marks ? g_now - 0.100000001490116 + double(r.next() % 3) * 1e-12 - 1e-12 : g_now - double(r.uni(0.0f, 0.3f)));
      g_exe.pre[0x56] &= 0xf1;  // the state value's clock: the game clock (no bit 1, 2 or 3); the other bits are kept
      Same(g_exe, g_port);
      oEnter(g_exe.mover, in.from ? g_from : nullptr, in.request ? g_request : nullptr);
      PortEnterWorld world;
      Enter(g_port.mover, in, world);
      Log(g_logPort, kEvTail, in.from, in.request);
      k.eq_bytes({g_exe.mover, kMoverSize}, {g_port.mover, kMoverSize}, "0x990180 the mover", c);
      k.eq_bytes({g_exe.blender, 0x400}, {g_port.blender, 0x400}, "0x990180 the blender", c);
      k.eq_bytes({g_exe.framer, sizeof g_exe.framer}, {g_port.framer, sizeof g_port.framer}, "0x990180 the framer", c);
      k.eq_bytes({g_exe.pre, sizeof g_exe.pre}, {g_port.pre, sizeof g_port.pre}, "0x990180 the pre-rotate", c);
      k.eq_u32(g_exe.autoObj[0xc9ac], g_port.autoObj[0xc9ac], "0x990180 the auto-rotate's byte", c);
      blendingCases += in.blending, noHero += !in.hero;
      if (!in.blending) {
        (in.from && !own ? fromView : &view == &g_w.nodeMat ? nodeView : ownView)++;
        clamped += (in.hero && in.stick ? in.stickIdle : 0.0f) > in.noTurnTime;
      }
    }
    k.eq_u32(uint32_t(g_logExe.size()), uint32_t(g_logPort.size()), "the logged calls", c);
    for (size_t i = 0; i < g_logExe.size() && i < g_logPort.size(); i++)
      if (!(g_logExe[i] == g_logPort[i])) {
        k.eq_u32(uint32_t(g_logPort[i].what), uint32_t(g_logExe[i].what), "a logged call", c);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&g_logPort[i]), sizeof(Event)}, {reinterpret_cast<const uint8_t*>(&g_logExe[i]), sizeof(Event)}, "a logged call's arguments", c);
        break;
      }
    if (g_err) {
      std::printf("case %d: %d stub errors (line %d)\n", c, g_err, g_errLine);
      return 1;
    }
  }
  std::printf("0x990180: %llu still blending, views from %llu / node %llu / own %llu, pitch clamp asked %llu, no hero %llu; 0x9906a0: active %llu\n",
              (unsigned long long)blendingCases, (unsigned long long)fromView, (unsigned long long)nodeView, (unsigned long long)ownView,
              (unsigned long long)clamped, (unsigned long long)noHero, (unsigned long long)activeCases);
  return k.report();
}
