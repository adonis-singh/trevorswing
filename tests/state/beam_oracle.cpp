// Oracle test of the HeroStatePerchEnter and HeroStateBeamIdle processor functions (port/state/beam.cpp): the
// PerchEnter target 0x134d2e0, at-target test 0x134d5d0, OnEnter 0x134ca10 with its setup 0x134cda0 and update
// 0x134d700, the BeamIdle motion 0x12099b0 with its platform helpers 0x1203770 / 0x12037e0, RefreshSides 0x1203c30 and
// the perch path point 0x1203340 / 0x1203420 (curve evaluation native in the exe). The exe runs on a
// fake processor, actor, graph, clip instance and mover; its engine calls (0x1203340 ledge point, the clip probe,
// events and requests, the layer 0 instance lookup, 0x28cbd60 root motion, the mover, 0x28cc750 / 0x28ce590 clip
// time and rate, the platform queries 0x3535670 / 0x35357e0, HeroState_Move 0x119e880) go to stubs that answer and
// record, and the port runs on the same random poses, points, requests, processor states and answers. Needs the
// game files.
//
//   state_beam_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../zip/perch_curve.h"
#include "msm2/state_beam.h"
#include "oracle.h"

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

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

// The game objects: proc +0x10 actor (its +0 the transform), +0xf0 cache (+0x50 graph, +0xf8 mover), +0x100 ref.
// The actor's transform object: the matrix at +0, a flag at +0x5f and the z bias word at +0x9c.
alignas(16) uint8_t g_proc[0x1e0];
alignas(16) uint8_t g_xobj[0x100];
Mat4& g_xform = *reinterpret_cast<Mat4*>(g_xobj);
const void* g_actor[1] = {g_xobj};
alignas(16) uint8_t g_cache[0x100];
alignas(16) uint8_t g_graph[0x100];
alignas(16) uint8_t g_inst[0x410];
alignas(16) uint8_t g_mover[0x800];
alignas(16) ledge::Entry g_ref;
constexpr uint32_t kHandle = 0x5eed;

// The answers of one case and what the exe did with them.
struct World {
  Vec3 point, normal;
  float phase, duration;  // instance +0x3f4, +0x400
  launch::RootDelta root;
  float animTime;
  int pathCalls, rootCalls;
  Vec3 up, disp;
  Mat3 rot;
  int upCalls, poseCalls;
  float rate;
  int rateCalls;
  // OnEnter
  bool hasClip;
  float length, eventEnd, event2;  // instance +0x400, EntityConfig_Range of 0xfaac5e2 / 0x3bff28c9
  Vec3 moverVel;
  uint32_t requested;
  int baseCalls, probeCalls, eventCalls, velCalls, releaseCalls, requestCalls, actorCalls, biasCalls;
} g_w;
void* g_moverVt[0x20];

bool same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

MSABI void s_path(const void* actor, uint64_t handle, float t, Vec3* point, Vec3* normal, uint64_t a6, uint8_t a7) {
  if (actor != g_actor || handle != g_ref.handle || !same(&t, &g_ref.t, 4) || a6 || a7) std::abort();
  *point = g_w.point, *normal = g_w.normal;
  g_w.pathCalls++;
}
MSABI void* s_handle(const void* at, uint32_t* out, uint64_t r8) {
  if (at != g_graph + 0x70 || r8) std::abort();
  *out = kHandle;
  return out;
}
MSABI void* s_lookup(const void*, uint32_t handle) {
  if (handle != kHandle) std::abort();
  return g_w.hasClip ? g_inst : nullptr;
}
MSABI void s_baseEnter(const void* proc, const void*) {
  if (proc != g_proc) std::abort();
  g_w.baseCalls++;
}
MSABI void* s_probe(const void* graph, uint32_t* out, uint32_t anim, uint64_t r9) {
  if (graph != g_graph || !anim || r9) std::abort();
  *out = kHandle;
  g_w.probeCalls++;
  return out;
}
MSABI float s_event(const void* actor, const void* inst, uint32_t tag) {
  if (actor != g_actor || inst != g_inst) std::abort();
  g_w.eventCalls++;
  if (tag == 0xfaac5e2) return g_w.eventEnd;
  if (tag == 0x3bff28c9) return g_w.event2;
  std::abort();
}
MSABI const Vec3* s_moverVel(const void* mover, Vec3* out, uint64_t r8) {
  if (mover != g_mover || r8) std::abort();
  *out = g_w.moverVel;
  g_w.velCalls++;
  return out;
}
MSABI void s_release(const void* graph, uint32_t h) {
  if (graph != g_graph || h != kHandle) std::abort();
  g_w.releaseCalls++;
}
MSABI void s_request(const void* graph, void* h, uint32_t anim, uint64_t r9, float f, uint64_t a6) {
  if (graph != g_graph || !h || r9 || f != -1.0f || a6) std::abort();
  g_w.requested = anim;
  g_w.requestCalls++;
}
MSABI void s_actorEnter(const void* actor) {
  if (actor != g_actor) std::abort();
  g_w.actorCalls++;
}
MSABI void s_bias(const void* obj, int32_t v) {
  if (obj != g_xobj || v != -1) std::abort();
  g_w.biasCalls++;
}
MSABI void* s_root(const void* graph, uint8_t* out, float t0, float t1) {
  const float time = g_w.phase * g_w.duration;
  if (graph != g_graph || t0 != 0.0f || !same(&t1, &time, 4)) std::abort();
  std::memcpy(out + 4, &g_w.root, sizeof g_w.root);
  g_w.rootCalls++;
  return out;
}
MSABI void s_moverUp(const void* at, const Vec3* up) {
  if (at != g_mover + 0x5f4) std::abort();
  g_w.up = *up;
  g_w.upCalls++;
}
MSABI void s_moverPose(const void* mover, const Vec3* disp, const Mat3* rot) {
  if (mover != g_mover) std::abort();
  g_w.disp = *disp, g_w.rot = *rot;
  g_w.poseCalls++;
}
MSABI float s_animTime(const void* graph, uint32_t layer) {
  if (graph != g_graph || layer) std::abort();
  return g_w.animTime;
}
MSABI void s_rate(const void* graph, float rate, uint32_t r8) {
  if (graph != g_graph || r8) std::abort();
  g_w.rate = rate;
  g_w.rateCalls++;
}

struct PortEnv final : PerchEnterEnv {
  Vec3 up{}, disp{}, poseUp{};
  Mat3 rot{};
  float rate = 0.0f;
  int upCalls = 0, poseCalls = 0, rateCalls = 0;
  uint32_t requested = 0;
  int baseCalls = 0, releaseCalls = 0, requestCalls = 0, actorCalls = 0;
  Mat4 Actor() override { return g_xform; }
  void PathPoint(Vec3* point, Vec3* normal) override { *point = g_w.point, *normal = g_w.normal; }
  void BaseEnter() override { baseCalls++; }
  bool ProbeClip(uint32_t, float* length) override {
    *length = g_w.length;
    return g_w.hasClip;
  }
  float EventTime(uint32_t tag) override { return tag == 0xfaac5e2 ? g_w.eventEnd : g_w.event2; }
  Vec3 MoverVelocity() override { return g_w.moverVel; }
  void ReleaseClip() override { releaseCalls++; }
  void RequestClip(uint32_t anim) override { requested = anim, requestCalls++; }
  void ActorEnter() override { actorCalls++; }
  float ClipTime() override { return g_w.phase * g_w.duration; }
  launch::RootDelta Root(float, float) override { return g_w.root; }
  void MoverUp(const Vec3& u) override { up = u, upCalls++; }
  void MoverPose(const Vec3& u, const Vec3& d, const Mat3& r) override { poseUp = u, disp = d, rot = r, poseCalls++; }
  float AnimTime() override { return g_w.animTime; }
  void SetAnimRate(float r) override { rate = r, rateCalls++; }
};

// BeamIdle: proc +0x10 actor, +0x100 ref; the perched entity and its platform.
alignas(16) uint8_t g_beam[0x1b0];
alignas(16) ledge::Entry g_beamRef;
alignas(16) uint8_t g_ent[0x100];
struct Beam {
  Vec3 shift;  // 0x3535670
  bool turns;
  Quat q;      // platform vf+0x70
  Vec3 disp, facing;
  int resolveCalls, shiftCalls, turnCalls, moveCalls;
} g_b;
void* g_platVt[0x20];
void* g_plat[1] = {g_platVt};

bool g_entLive = true;
MSABI const void* s_resolve(const uint64_t* h) {
  if (*h != g_beamRef.handle) std::abort();
  g_b.resolveCalls++;
  return g_entLive ? g_ent : nullptr;
}

// RefreshSides: the LedgePath on the perched entity (path 0, g_ent +0 its transform) and paths 1, 3 just past its
// end and 2, 4 just past its start (found by the dynamic next-ledge search, which picks by the walk direction); the exe's walk 0xfa91e0 runs the port's WalkLength
// over the same world.
struct SidesWorld final : launch::SnapWorld {
  static constexpr int kPaths = 5;
  perchtest::TestCurve curve[kPaths];
  launch::LedgeWalkComp comp[kPaths];
  bool hasNext[kPaths];
  int path(uint64_t h) const {
    for (int i = 0; i < kPaths; i++)
      if (h == g_beamRef.handle + i && (i ? hasNext[i] : g_entLive)) return i;
    return -1;
  }
  const ledge::CurveXform* resolve(uint64_t h, Vec3* j) override {
    *j = {0.0f, 0.0f, 0.0f};
    const int i = path(h);
    return i < 0 ? nullptr : &curve[i].o.x;
  }
  launch::LedgeWalkComp* Component(uint64_t h) override {
    const int i = path(h);
    return i < 0 ? nullptr : &comp[i];
  }
  int Candidates(const ledge::Sphere&, const ledge::CurveXform** out, int) override {
    int n = 0;
    for (int i = 0; i < kPaths; i++)
      if (i == 0 || hasNext[i]) out[n++] = &curve[i].o.x;
    return n;
  }
  uint64_t Entity(const ledge::CurveXform& x) override {
    for (int i = 0; i < kPaths; i++)
      if (&x == &curve[i].o.x) return g_beamRef.handle + i;
    std::abort();
  }
} g_sides;
int32_t g_walk;
alignas(16) uint8_t g_loc[0x1d8];
alignas(16) uint8_t g_cfgObj[0x200];
int g_walkCalls;

MSABI const void* s_cfgObj(const uint32_t* h) {
  if (h != reinterpret_cast<const uint32_t*>(g_loc + 0x148)) std::abort();
  return g_cfgObj;
}
MSABI bool s_walk(const ledge::Entry* ref, int dir, const uint64_t* q, float d, uint8_t dynamic, float* avail,
                  const Vec3* dirOverride, float maxAngle, float* first) {
  g_walkCalls++;
  return launch::WalkLength(*ref, dir, *q, d, dynamic, avail, dirOverride, maxAngle, first, g_sides);
}
// PathPoint: g_ent +0 the curve transform (or null) and +0x88 the component lookup's selector; the LedgePath component
// g_comp (+0 its vtable, +0x87 the perch mode). The platform motion is asked at the computed point.
bool g_pathSection;
const void* g_compCls;
alignas(16) uint8_t g_comp[0x90];
void* g_compVt[0x10];
bool g_hasComp, g_custom;
struct Adjusted {
  Vec3 point, dir;
  int calls;
};
Adjusted g_adj;
Vec3 g_shiftAt;

MSABI const void* s_compActor(const void* at, const void* cls) {
  uint16_t sel;
  std::memcpy(&sel, g_ent + 0x88, 2);
  if (at != g_ent + 0x80 || cls != g_compCls || sel == 0) std::abort();
  return g_hasComp ? g_comp : nullptr;
}
MSABI const void* s_compList(const void* at, const void* cls) {
  uint16_t sel;
  std::memcpy(&sel, g_ent + 0x88, 2);
  if (at != g_ent + 0x58 || cls != g_compCls || sel != 0) std::abort();
  return g_hasComp ? g_comp : nullptr;
}
void adjust(Adjusted& a, Vec3* p, Vec3* d) {
  a.point = *p, a.dir = *d, a.calls++;
  *p = {p->x + 0.5f, p->y - 0.25f, p->z + 1.0f};
  *d = {d->z, d->x * 2.0f, -d->y};
}
MSABI bool s_custom(const void* comp) {
  if (comp != g_comp) std::abort();
  return g_custom;
}
MSABI void s_adjust(const void* comp, Vec3* p, Vec3* d) {
  if (comp != g_comp) std::abort();
  adjust(g_adj, p, d);
}

struct PathEnv final : PerchPathEnv {
  const ledge::CurveXform* xform;
  Adjusted adj{};
  int shifts = 0;
  Vec3 shiftAt{};
  const ledge::CurveXform* Path(uint64_t, uint8_t* mode) override {
    if (!g_entLive || !xform || uint8_t(xform->f5c >> 24) != 4 || !g_hasComp) return nullptr;
    *mode = g_comp[0x87];
    return xform;
  }
  bool Custom(uint64_t) override { return g_custom; }
  void Adjust(uint64_t, Vec3* p, Vec3* d) override { adjust(adj, p, d); }
  Vec3 PlatformMotion(uint64_t, const Vec3& p) override {
    shifts++;
    shiftAt = p;
    return g_b.shift;
  }
};

MSABI Vec3* s_shift(Vec3* out, const void* ent, const Vec3* p) {
  if (g_pathSection) {
    if (ent != (g_entLive ? g_ent : nullptr)) std::abort();
    g_shiftAt = *p;
  } else if (ent != g_ent || !same(p, &g_beamRef.point, 12)) {
    std::abort();
  }
  *out = g_b.shift;
  g_b.shiftCalls++;
  return out;
}
MSABI const void* s_platform(const void* ent) {
  if (ent != g_ent) std::abort();
  return g_b.turns ? g_plat : nullptr;
}
MSABI Quat* s_turn(const void* plat, Quat* out, const Vec3* p, int32_t frame) {
  if (plat != g_plat || !same(p, &g_beamRef.point, 12) || frame != -1) std::abort();
  *out = g_b.q;
  g_b.turnCalls++;
  return out;
}
MSABI void s_move(const void* proc, const Vec3* disp, const Vec3* facing, uint32_t flag) {
  if (proc != g_beam || flag) std::abort();
  g_b.disp = *disp, g_b.facing = *facing;
  g_b.moveCalls++;
}

struct BeamEnv final : BeamIdleMotionEnv {
  Vec3 disp{}, facing{};
  int moves = 0;
  Vec3 PlatformMotion(uint64_t, const Vec3&) override { return g_b.shift; }
  bool PlatformTurn(uint64_t, const Vec3&, Quat* q) override {
    *q = g_b.q;
    return g_b.turns;
  }
  Mat4 Actor() override { return g_xform; }
  void HeroMove(const Vec3& d, const Vec3& f) override { disp = d, facing = f, moves++; }
};

// A random pose and perch: forward mostly level, the target point near the actor.
void random_case(Rng& r, Vec3* f178, Vec3* f188) {
  Vec3 fwd = unit(r);
  if (r.chance(60)) fwd.y = r.chance(50) ? 0.0f : r.uni(-0.01f, 0.01f);
  if (r.chance(2)) fwd = {0.0f, r.uni(-1, 1), 0.0f};
  const Vec3 pos{r.uni(-500, 500), r.uni(-20, 200), r.uni(-500, 500)};
  for (int i = 0; i < 2; i++) {
    const Vec3 v = unit(r);
    g_xform.r[i] = {v.x, v.y, v.z, 0.0f};
  }
  g_xform.r[2] = {fwd.x, fwd.y, fwd.z, 0.0f};
  g_xform.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  const float reach = r.chance(30) ? r.uni(0, 0.012f) : r.chance(30) ? r.uni(0.28f, 0.32f) : r.uni(0, 3);
  const Vec3 off = unit(r);
  g_w.point = r.chance(5) ? pos : Vec3{pos.x + off.x * reach, pos.y + off.y * reach, pos.z + off.z * reach};
  g_w.normal = r.chance(50) ? Vec3{0.0f, 1.0f, 0.0f} : unit(r);
  *f178 = unit(r);
  if (r.chance(30)) *f178 = Norm({r.uni(-0.5f, 0.5f), -1.0f, r.uni(-0.5f, 0.5f)});
  if (r.chance(30)) *f178 = {0.0f, 1.0f, 0.0f};
  *f188 = r.chance(5) ? Vec3{} : unit(r);
  g_ref.handle = r.next();
  g_ref.t = r.uni(0, 1);
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  uint8_t pathCode[12], pathStub[12];
  std::memcpy(pathCode, o.exe.at(0x1203340), sizeof pathCode);
  o.exe.patch_jump(0x1203340, (const void*)&s_path);
  std::memcpy(pathStub, o.exe.at(0x1203340), sizeof pathStub);
  const auto pathPoint = o.fn<MSABI void (*)(const void*, uint64_t, float, Vec3*, Vec3*, const Vec3*, uint8_t)>(0x1203340);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compActor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  g_compCls = o.exe.at(0xb1f8b70);
  g_compVt[0x58 / 8] = (void*)&s_custom;
  g_compVt[0x60 / 8] = (void*)&s_adjust;
  const void* compVt = g_compVt;
  std::memcpy(g_comp, &compVt, 8);
  Mat4 identity4{};
  for (int i = 0; i < 4; i++) (&identity4.r[i].x)[i] = 1.0f;
  o.exe.ref<Mat4>(0xa019980) = identity4;  // filled by a static initializer in the game
  perchtest::TestCurve pathCurve;
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28cbd60, (const void*)&s_root);
  o.exe.patch_jump(0x3509be0, (const void*)&s_moverUp);
  o.exe.patch_jump(0x3514690, (const void*)&s_moverPose);
  o.exe.patch_jump(0x28cc750, (const void*)&s_animTime);
  o.exe.patch_jump(0x28ce590, (const void*)&s_rate);
  o.exe.patch_jump(0x1202d90, (const void*)&s_baseEnter);
  o.exe.patch_jump(0x28ce180, (const void*)&s_probe);
  o.exe.patch_jump(0x3257000, (const void*)&s_event);
  o.exe.patch_jump(0x28cc150, (const void*)&s_release);
  o.exe.patch_jump(0x28c7080, (const void*)&s_request);
  o.exe.patch_jump(0x13daca0, (const void*)&s_actorEnter);
  o.exe.patch_jump(0x2cf6400, (const void*)&s_bias);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x3535670, (const void*)&s_shift);
  o.exe.patch_jump(0x35357e0, (const void*)&s_platform);
  o.exe.patch_jump(0x119e880, (const void*)&s_move);
  g_platVt[0x70 / 8] = (void*)&s_turn;
  const auto beamMotion = o.fn<MSABI void (*)(void*, float)>(0x12099b0);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_cfgObj);
  o.exe.patch_jump(0xfa91e0, (const void*)&s_walk);
  const auto refreshSides = o.fn<MSABI void (*)(void*)>(0x1203c30);
  g_sides.walk = &g_walk;
  perchtest::Rng cg;
  g_moverVt[0x80 / 8] = (void*)&s_moverVel;
  const auto onEnter = o.fn<MSABI void (*)(void*, const void*)>(0x134ca10);
  const Mat3 identity{{{1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 1.0f}}};
  o.exe.ref<Mat3>(0xa019950) = identity;  // filled by a static initializer in the game
  const auto target = o.fn<MSABI void (*)(void*, Vec3*, Vec3*)>(0x134d2e0);
  const auto atTarget = o.fn<MSABI bool (*)(void*)>(0x134d5d0);
  const auto update = o.fn<MSABI void (*)(void*, float)>(0x134d700);
  const uint64_t actor = (uint64_t)g_actor, ref = (uint64_t)&g_ref, cache = (uint64_t)g_cache;
  const uint64_t graph = (uint64_t)g_graph, mover = (uint64_t)g_mover;
  std::memcpy(g_proc + 0x10, &actor, 8);
  std::memcpy(g_proc + 0xf0, &cache, 8);
  std::memcpy(g_proc + 0x100, &ref, 8);
  std::memcpy(g_cache + 0x50, &graph, 8);
  std::memcpy(g_cache + 0xf8, &mover, 8);
  const uint64_t beamRef = (uint64_t)&g_beamRef;
  Rng r(1);
  long beamFailed = 0, beamHeld = 0, beamDrops = 0, beamTurns = 0;
  long sidesFailed = 0, sidesShort = 0, sidesLoops = 0, sidesDead = 0, sidesCrossed = 0;
  long pathFailed = 0, pathFound = 0, pathMode2 = 0, pathCustom = 0;
  long targetFailed = 0, updateFailed = 0, opposed = 0, at = 0;
  long modes[3] = {}, rated = 0, enterFailed = 0, entered = 0, snapped = 0;
  for (long n = 0; n < cases; n++) {
    Vec3 f178, f188;
    random_case(r, &f178, &f188);
    std::memcpy(g_proc + 0x178, &f178, 12);
    std::memcpy(g_proc + 0x188, &f188, 12);

    // Target and at-target.
    Vec3 gotPoint{}, gotDir{};
    g_w.pathCalls = 0;
    target(g_proc, &gotPoint, &gotDir);
    const bool gotAt = atTarget(g_proc);
    const Vec3 dir = PerchEnterTargetDir(g_xform, g_w.point, g_w.normal, f178, f188);
    const bool want = PerchEnterAtTarget(g_xform, g_w.point, dir);
    if (g_w.pathCalls != 2 || !same(&gotPoint, &g_w.point, 12) || !same(&gotDir, &dir, 12) || gotAt != want) {
      if (targetFailed++ < 10)
        std::fprintf(stderr, "case %ld target: dir exe (%a %a %a) port (%a %a %a), at-target exe %d port %d\n", n,
                     gotDir.x, gotDir.y, gotDir.z, dir.x, dir.y, dir.z, gotAt, want);
    }
    opposed += f178.y < -0.85f;
    at += want;

    // OnEnter: a request for a clip (sometimes none or missing), the clip's events and the hero's velocity.
    {
      PerchEnterRequest q{};
      q.anim = r.chance(5) ? 0u : uint32_t(r.next()) | 1u;
      for (uint8_t& b : q.f3c) b = uint8_t(r.next());
      q.resetRate = r.chance(30), q.clipDriven = r.chance(50);
      g_w.hasClip = r.chance(95);
      g_w.length = r.uni(0.2f, 2.0f);
      g_w.eventEnd = r.chance(20) ? -1.0f : r.chance(5) ? r.uni(0, 0.04f) : r.uni(0.05f, 1.5f);
      g_w.event2 = r.chance(30) ? -1.0f : r.uni(0, 2);
      g_w.moverVel = {r.uni(-25, 25), r.uni(-25, 25), r.uni(-25, 25)};
      if (r.chance(5)) g_w.moverVel = {};
      std::memcpy(&g_inst[0x400], &g_w.length, 4);
      std::memset(g_proc + 0x168, 0, 0x1e0 - 0x168);
      std::memset(g_mover, 0, sizeof g_mover);
      const uint64_t vt = (uint64_t)g_moverVt;
      std::memcpy(g_mover, &vt, 8);
      const int16_t bias0 = r.chance(50) ? int16_t(-81) : int16_t(0);
      std::memcpy(g_xobj + 0x9c, &bias0, 2);
      g_xobj[0x5f] = 0;
      PerchEnterProc p;
      std::memcpy(&p, g_proc, sizeof p);
      g_w.pathCalls = g_w.rateCalls = 0;
      g_w.baseCalls = g_w.probeCalls = g_w.eventCalls = g_w.velCalls = g_w.releaseCalls = 0;
      g_w.requestCalls = g_w.actorCalls = g_w.biasCalls = 0;
      g_w.requested = 0;
      onEnter(g_proc, &q);
      PortEnv env;
      PerchEnterOnEnter(p, q, env);
      int16_t bias;
      std::memcpy(&bias, g_xobj + 0x9c, 2);
      const bool ok = same(g_proc, &p, sizeof p) && g_w.baseCalls == 1 && env.baseCalls == 1 &&
                      g_w.releaseCalls == env.releaseCalls && g_w.requestCalls == env.requestCalls &&
                      g_w.requested == env.requested && g_w.rateCalls == env.rateCalls &&
                      (!env.rateCalls || same(&g_w.rate, &env.rate, 4)) && g_w.actorCalls == 1 &&
                      env.actorCalls == 1 && bias == -81 && g_w.biasCalls == (bias0 != -81);
      entered += p.ballistic, snapped += p.snapY;
      if (!ok && enterFailed++ < 10) {
        const PerchEnterProc& e = *reinterpret_cast<const PerchEnterProc*>(g_proc);
        std::fprintf(stderr,
                     "case %ld OnEnter: vel exe (%a %a %a) port (%a %a %a), gravity %a / %a, decel %a / %a, "
                     "duration %a / %a, rate %a / %a, flags %d%d%d / %d%d%d, requests %d/%d\n",
                     n, e.vel.x, e.vel.y, e.vel.z, p.vel.x, p.vel.y, p.vel.z, e.gravity, p.gravity, e.decel, p.decel,
                     e.duration, p.duration, e.rate, p.rate, e.ballistic, e.clipDriven, e.snapY, p.ballistic,
                     p.clipDriven, p.snapY, g_w.requestCalls, env.requestCalls);
      }
    }

    // Update: the start frame is a pose near the perch (its up and forward are +0x178 / +0x188 above).
    PerchEnterProc p;
    std::memcpy(&p, g_proc, sizeof p);
    std::memcpy(&p.start.r[1], &f178, 12);
    std::memcpy(&p.start.r[2], &f188, 12);
    const Vec3 side = unit(r);
    const Vec3 spos{g_w.point.x + r.uni(-2, 2), g_w.point.y + r.uni(-3, 1), g_w.point.z + r.uni(-2, 2)};
    p.start.r[0] = {side.x, side.y, side.z, 0.0f};
    p.start.r[3] = {spos.x, spos.y, spos.z, 1.0f};
    p.vel = {r.uni(-15, 15), r.uni(-10, 10), r.uni(-15, 15)};
    if (r.chance(5)) p.vel.x = p.vel.z = 0.0f;
    p.gravity = r.chance(80) ? r.uni(-30, -5) : r.uni(-1, 10);
    p.decel = r.uni(0, 20);
    p.duration = r.chance(5) ? 0.0f : r.uni(0.1f, 1.0f);
    p.clipDriven = r.chance(34);
    p.ballistic = r.chance(50);
    p.snapY = r.chance(50);
    const int mode = p.clipDriven ? 0 : p.ballistic ? 1 : 2;
    modes[mode]++;
    g_w.phase = r.uni(0, 1.2f);
    g_w.duration = r.uni(0.1f, 1.5f);
    const Vec3 axis = unit(r);
    const Quat q = AxisAngle(axis, r.uni(-3.1f, 3.1f));
    g_w.root = {q, {r.uni(-2, 2), r.uni(-2, 2), r.uni(-2, 2)}};
    g_w.animTime = r.chance(50) ? r.uni(0, 1.5f) : p.duration;
    const float dt = r.uni(0.008f, 0.05f);
    std::memcpy(&g_inst[0x3f4], &g_w.phase, 4);
    std::memcpy(&g_inst[0x400], &g_w.duration, 4);
    std::memset(g_mover, 0, sizeof g_mover);
    g_w.pathCalls = g_w.rootCalls = g_w.upCalls = g_w.poseCalls = g_w.rateCalls = 0;
    g_w.hasClip = true;
    std::memcpy(g_proc, &p, sizeof p);
    update(g_proc, dt);

    PortEnv env;
    PerchEnterUpdate(p, dt, env);
    const uint32_t flags = 4;
    const bool ok = g_w.pathCalls == 1 && g_w.rootCalls == (mode == 0) && g_w.upCalls == 1 && env.upCalls == 1 &&
                    g_w.poseCalls == 1 && env.poseCalls == 1 && g_w.rateCalls == env.rateCalls &&
                    same(g_proc, &p, sizeof p) && same(&g_w.up, &env.up, 12) && same(&g_w.disp, &env.disp, 12) &&
                    same(&g_w.rot, &env.rot, sizeof env.rot) && same(g_mover + 0x104, &env.poseUp, 12) &&
                    same(g_mover + 0x624, &flags, 4) && same(g_mover + 0x628, &flags, 4) &&
                    same(g_mover + 0x77c, &flags, 4) && (!env.rateCalls || same(&g_w.rate, &env.rate, 4));
    rated += env.rateCalls;
    if (!ok && updateFailed++ < 10)
      std::fprintf(stderr,
                   "case %ld update (mode %d): disp exe (%a %a %a) port (%a %a %a), up exe (%a %a %a) port (%a %a %a), "
                   "proc %s, rot %s, calls path %d root %d rate %d/%d\n",
                   n, mode, g_w.disp.x, g_w.disp.y, g_w.disp.z, env.disp.x, env.disp.y, env.disp.z, g_w.up.x,
                   g_w.up.y, g_w.up.z, env.up.x, env.up.y, env.up.z, same(g_proc, &p, sizeof p) ? "same" : "differs",
                   same(&g_w.rot, &env.rot, sizeof env.rot) ? "same" : "differs", g_w.pathCalls, g_w.rootCalls,
                   g_w.rateCalls, env.rateCalls);

    // BeamIdle motion: the beam point near the hero (often within one step, often below), platform motion and
    // turn, the processor's fall speed, hold distance and flags.
    {
      for (uint8_t& b : g_beam) b = uint8_t(r.next());
      std::memcpy(g_beam + 0x10, &actor, 8);
      std::memcpy(g_beam + 0x100, &beamRef, 8);
      const Vec4& hp = g_xform.r[3];
      const float reach = r.chance(30) ? r.uni(0, 0.1f) : r.uni(0, 3);
      const float dy = r.chance(10) ? 0.0f : r.chance(30) ? r.uni(-0.05f, 0.05f) : r.uni(-3, 1);
      const Vec3 dir = Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)});
      g_beamRef = {};
      g_beamRef.point = r.chance(5) ? Vec3{hp.x, hp.y, hp.z}
                                    : Vec3{hp.x + dir.x * reach, hp.y + dy, hp.z + dir.z * reach};
      g_beamRef.tangent = r.chance(70) ? Norm({r.uni(-1, 1), 0.0f, r.uni(-1, 1)}) : unit(r);
      g_beamRef.handle = r.next();
      g_b.shift = r.chance(50) ? Vec3{} : Vec3{r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f), r.uni(-0.2f, 0.2f)};
      g_b.turns = r.chance(30);
      const float qs = r.chance(50) ? 1.0f : r.uni(0.9f, 1.1f);
      const Quat q = AxisAngle(unit(r), r.uni(-0.5f, 0.5f));
      g_b.q = {q.x * qs, q.y * qs, q.z * qs, q.w * qs};
      BeamIdleProc bp;
      std::memcpy(&bp, g_beam, sizeof bp);
      bp.fallSpeed = r.chance(30) ? 0.0f : r.uni(-20, 0);
      bp.holdDist = r.chance(60) ? 0.0f : r.uni(0, 3);
      if (r.chance(3)) {
        g_beamRef.point = {hp.x + 1.0f, hp.y, hp.z};
        g_b.shift = {};
        bp.holdDist = 1.0f;
      }
      const float bdt = r.uni(0.008f, 0.05f);
      std::memcpy(g_beam, &bp, sizeof bp);
      g_b.resolveCalls = g_b.shiftCalls = g_b.turnCalls = g_b.moveCalls = 0;
      beamMotion(g_beam, bdt);
      BeamEnv env;
      BeamIdleMotion(bp, g_beamRef, bdt, env);
      const bool ok = same(g_beam, &bp, sizeof bp) && g_b.moveCalls == 1 && env.moves == 1 &&
                      g_b.resolveCalls == 2 && g_b.shiftCalls == 1 && g_b.turnCalls == int(g_b.turns) &&
                      same(&g_b.disp, &env.disp, 12) && same(&g_b.facing, &env.facing, 12);
      beamHeld += env.disp.x == 0.0f && env.disp.y == 0.0f && env.disp.z == 0.0f;
      beamDrops += !(bp.flags & 4) && g_beamRef.point.y - g_b.shift.y < hp.y;
      beamTurns += g_b.turns;
      if (!ok && beamFailed++ < 10)
        std::fprintf(stderr, "case %ld beam motion: disp exe (%a %a %a) port (%a %a %a), facing exe (%a %a %a) port "
                     "(%a %a %a), proc %s\n", n, g_b.disp.x, g_b.disp.y, g_b.disp.z, env.disp.x, env.disp.y,
                     env.disp.z, g_b.facing.x, g_b.facing.y, g_b.facing.z, env.facing.x, env.facing.y, env.facing.z,
                     same(g_beam, &bp, sizeof bp) ? "same" : "differs");
    }

    // RefreshSides: a random LedgePath (open or looping), the perch point anywhere on it, the actor block facing
    // any way; sometimes the handle resolves to nothing.
    {
      perchtest::TestCurve& c0 = g_sides.curve[0];
      if (r.chance(40))
        c0.line(Vec3{r.uni(-50, 50), r.uni(0, 30), r.uni(-50, 50)},
                Vec3{r.uni(-50, 50), r.uni(0, 30), r.uni(-50, 50)} * (r.chance(50) ? 0.05f : 1.0f));
      else
        c0.make(cg);
      g_beamRef = {};
      g_beamRef.handle = r.next() & ~7ull;
      g_entLive = !r.chance(3);
      for (int i = 0; i < SidesWorld::kPaths; i++) {
        std::memset(&g_sides.comp[i], 0, sizeof g_sides.comp[i]);
        g_sides.comp[i].Visit = int32_t(r.next() % 4);
        g_sides.comp[i].Flags = (r.chance(70) ? 0x80u : 0u) | (r.chance(50) ? 4u : 0u) | (r.next() & 0x271u);
      }
      g_sides.hasNext[0] = false;
      for (int i = 1; i < SidesWorld::kPaths; i++) {
        g_sides.hasNext[i] = !(c0.o.x.curve.flags & 1) && r.chance(60);
        if (!g_sides.hasNext[i]) continue;
        const float te = i % 2 ? 1.0f : 0.0f, tn = i % 2 ? 0.98f : 0.02f;
        const Vec3 end = ledge::PointWorld(c0.o.x, te);
        const Vec3 out = Norm(end - ledge::PointWorld(c0.o.x, tn));
        const Vec3 a = end + out * r.uni(0.02f, 0.6f) + Vec3{r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f), r.uni(-0.1f, 0.1f)};
        const Vec3 d = Norm(out + unit(r) * r.uni(0.0f, 1.2f));
        const float len = r.uni(0.5f, 6.0f);
        if (r.chance(50))
          g_sides.curve[i].line(a, a + d * len);
        else
          g_sides.curve[i].line(a + d * len, a);
      }
      for (auto& c : g_sides.curve) c.o.x.f5c = 4u << 24;
      g_walk = int32_t(r.next() % 4);
      const ledge::CurveXform* xp = &c0.o.x;
      std::memcpy(g_ent, &xp, 8);
      if (g_entLive)
        ledge::SetRef(g_beamRef, g_beamRef.handle, r.chance(5) ? float(r.next() % 2) : r.uni(0, 1), 0, nullptr,
                      g_sides);
      for (uint8_t& b : g_loc) b = uint8_t(r.next());
      std::memcpy(g_loc + 0x140, &beamRef, 8);
      const Vec3 fwd = unit(r);
      std::memcpy(g_loc + 0x16c, &fwd, 12);
      for (uint8_t& b : g_cfgObj) b = uint8_t(r.next());
      BeamIdleLocal L;
      std::memcpy(&L, g_loc, sizeof L);
      float cfg[2];
      std::memcpy(cfg, g_cfgObj + 0x1c4, 8);
      int32_t visit0[SidesWorld::kPaths], visitExe[SidesWorld::kPaths];
      for (int i = 0; i < SidesWorld::kPaths; i++) visit0[i] = g_sides.comp[i].Visit;
      const int32_t walk0 = g_walk;
      g_walkCalls = 0;
      refreshSides(g_loc);
      for (int i = 0; i < SidesWorld::kPaths; i++) visitExe[i] = g_sides.comp[i].Visit, g_sides.comp[i].Visit = visit0[i];
      const int32_t walkExe = g_walk;
      const int walkCalls = g_walkCalls;
      g_walk = walk0;
      BeamRefreshSides(L.b, g_beamRef, cfg[0], cfg[1], g_sides);
      bool marks = walkExe == g_walk;
      for (int i = 0; i < SidesWorld::kPaths; i++) marks = marks && visitExe[i] == g_sides.comp[i].Visit;
      const bool ok = same(g_loc, &L, sizeof L) && marks;
      const bool loop = c0.o.x.curve.flags & 1;
      sidesDead += !g_entLive;
      sidesLoops += g_entLive && loop;
      sidesShort += g_entLive && !loop && (L.b.ahead < 5.0f || L.b.behind < 5.0f);
      bool crossed = false;
      for (int i = 1; i < SidesWorld::kPaths; i++) crossed = crossed || g_sides.comp[i].Visit != visit0[i];
      sidesCrossed += g_entLive && crossed;
      if (!ok && sidesFailed++ < 10)
        std::fprintf(stderr, "case %ld RefreshSides: ahead exe %a port %a, behind exe %a port %a, along %d/%d, "
                     "walks %d, marks %s\n", n, *reinterpret_cast<float*>(g_loc + 0x1b8), L.b.ahead,
                     *reinterpret_cast<float*>(g_loc + 0x1bc), L.b.behind, g_loc[0x1c4], L.b.along, walkCalls,
                     marks ? "same" : "differ");
      g_entLive = true;
    }

    // PathPoint 0x1203340: a random path (sometimes no entity, transform, type-4 byte or component), perch mode 2 or
    // another, a custom component or not, the actor's forward (or none) or an override, with or without the platform
    // motion.
    {
      g_pathSection = true;
      std::memcpy(o.exe.at(0x1203340), pathCode, sizeof pathCode);
      const Vec3 a{r.uni(-50, 50), r.uni(0, 30), r.uni(-50, 50)};
      if (r.chance(3))
        pathCurve.line(a, Vec3{a.x, r.uni(0, 30), a.z});
      else if (r.chance(30))
        pathCurve.line(a, Vec3{r.uni(-50, 50), r.uni(0, 30), r.uni(-50, 50)});
      else
        pathCurve.make(cg);
      pathCurve.o.x.f5c = (r.chance(90) ? 4u : 3u) << 24;
      const ledge::CurveXform* xp = r.chance(5) ? nullptr : &pathCurve.o.x;
      std::memcpy(g_ent, &xp, 8);
      const uint16_t sel = r.chance(50) ? uint16_t(1 + r.next() % 4) : uint16_t(0);
      std::memcpy(g_ent + 0x88, &sel, 2);
      g_entLive = !r.chance(5);
      g_hasComp = !r.chance(5);
      g_custom = r.chance(30);
      g_comp[0x87] = r.chance(60) ? 2 : uint8_t(r.next() % 8);
      g_beamRef.handle = r.next();
      const float t = r.chance(5) ? float(r.next() % 2) : r.chance(5) ? r.uni(-0.1f, 1.1f) : r.uni(0, 1);
      Vec3 fwd = unit(r);
      if (r.chance(5)) fwd = {0.0f, r.uni(-1, 1), 0.0f};
      const bool over = r.chance(40), platform = r.chance(50), noActor = r.chance(5);
      g_b.shift = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
      const void* actorObj[1] = {noActor ? nullptr : g_xobj};
      const Vec3 junk{r.uni(-9, 9), r.uni(-9, 9), r.uni(-9, 9)};
      Vec3 ep = junk, et = junk, pp = junk, pt = junk;
      g_adj = {};
      g_b.shiftCalls = 0;
      pathPoint(actorObj, g_beamRef.handle, t, &ep, &et, over ? &fwd : nullptr, platform);
      PathEnv env;
      env.xform = xp;
      PerchPathPoint(noActor ? identity4 : g_xform, g_beamRef.handle, t, &pp, &pt, over ? &fwd : nullptr, platform, env);
      const bool ok = same(&ep, &pp, 12) && same(&et, &pt, 12) && g_adj.calls == env.adj.calls &&
                      (!g_adj.calls || (same(&g_adj.point, &env.adj.point, 12) && same(&g_adj.dir, &env.adj.dir, 12))) &&
                      g_b.shiftCalls == env.shifts && (!env.shifts || same(&g_shiftAt, &env.shiftAt, 12));
      uint8_t mode;
      const bool found = env.Path(0, &mode) != nullptr;
      pathFound += found;
      pathMode2 += found && mode == 2;
      pathCustom += env.adj.calls;
      if (!ok && pathFailed++ < 10)
        std::fprintf(stderr, "case %ld PathPoint: point exe (%a %a %a) port (%a %a %a), tangent exe (%a %a %a) port (%a "
                     "%a %a), adjust %d/%d dir exe (%a %a %a) port (%a %a %a), shifts %d/%d\n", n, ep.x, ep.y, ep.z,
                     pp.x, pp.y, pp.z, et.x, et.y, et.z, pt.x, pt.y, pt.z, g_adj.calls, env.adj.calls, g_adj.dir.x,
                     g_adj.dir.y, g_adj.dir.z, env.adj.dir.x, env.adj.dir.y, env.adj.dir.z, g_b.shiftCalls, env.shifts);
      std::memcpy(o.exe.at(0x1203340), pathStub, sizeof pathStub);
      g_pathSection = false;
      g_entLive = true;
    }
  }
  std::printf("perch path point: %ld cases (%ld on a path, %ld perch mode 2, %ld adjusted), %ld mismatches\n", cases,
              pathFound, pathMode2, pathCustom, pathFailed);
  std::printf("beam refresh sides: %ld cases (%ld with a side under 5 m, %ld onto a next ledge, %ld loops, %ld dead handles), %ld "
              "mismatches\n", cases, sidesShort, sidesCrossed, sidesLoops, sidesDead, sidesFailed);
  std::printf("beam idle motion: %ld cases (%ld held, %ld dropping, %ld platform turns), %ld mismatches\n", cases,
              beamHeld, beamDrops, beamTurns, beamFailed);
  std::printf("perch enter target: %ld cases (%ld with the processor up down, %ld at target), %ld mismatches\n", cases,
              opposed, at, targetFailed);
  std::printf("perch enter OnEnter: %ld cases (%ld with the flight set up, %ld snapping), %ld mismatches\n", cases,
              entered, snapped, enterFailed);
  std::printf("perch enter update: %ld cases (%ld clip-driven, %ld ballistic, %ld move toward; %ld rate resets), "
              "%ld mismatches\n",
              cases, modes[0], modes[1], modes[2], rated, updateFailed);
  return targetFailed || enterFailed || updateFailed || beamFailed || sidesFailed || pathFailed;
}
