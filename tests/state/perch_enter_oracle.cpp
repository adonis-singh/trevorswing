// Oracle test of the HeroStatePerchEnter processor functions (port/state/beam.cpp): the target 0x134d2e0, the
// at-target test 0x134d5d0 and the update 0x134d700. The exe runs on a fake processor, actor, graph, clip instance and
// mover; its engine calls (0x1203340 ledge point, the layer 0 instance lookup, 0x28cbd60 root motion, 0x3509be0 /
// 0x3514690 mover, 0x28cc750 / 0x28ce590 clip time and rate) go to stubs that answer and record, and the port runs on
// the same random poses, points, processor states and answers. Needs the game files.
//
//   state_perch_enter_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
alignas(16) uint8_t g_proc[0x1e0];
alignas(16) Mat4 g_xform;
const Mat4* g_actor[1] = {&g_xform};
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
} g_w;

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
  return g_inst;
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

struct PortEnv final : PerchEnterUpdateEnv {
  Vec3 up{}, disp{}, poseUp{};
  Mat3 rot{};
  float rate = 0.0f;
  int upCalls = 0, poseCalls = 0, rateCalls = 0;
  Mat4 Actor() override { return g_xform; }
  void PathPoint(Vec3* point, Vec3* normal) override { *point = g_w.point, *normal = g_w.normal; }
  float ClipTime() override { return g_w.phase * g_w.duration; }
  launch::RootDelta Root(float, float) override { return g_w.root; }
  void MoverUp(const Vec3& u) override { up = u, upCalls++; }
  void MoverPose(const Vec3& u, const Vec3& d, const Mat3& r) override { poseUp = u, disp = d, rot = r, poseCalls++; }
  float AnimTime() override { return g_w.animTime; }
  void SetAnimRate(float r) override { rate = r, rateCalls++; }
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
  o.exe.patch_jump(0x1203340, (const void*)&s_path);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handle);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x28cbd60, (const void*)&s_root);
  o.exe.patch_jump(0x3509be0, (const void*)&s_moverUp);
  o.exe.patch_jump(0x3514690, (const void*)&s_moverPose);
  o.exe.patch_jump(0x28cc750, (const void*)&s_animTime);
  o.exe.patch_jump(0x28ce590, (const void*)&s_rate);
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
  Rng r(1);
  long targetFailed = 0, updateFailed = 0, opposed = 0, at = 0;
  long modes[3] = {}, rated = 0;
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

    // Update: the start frame is a pose near the perch (its up and forward are +0x178 / +0x188 above).
    PerchEnterProc p;
    std::memcpy(&p, g_proc, sizeof p);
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
  }
  std::printf("perch enter target: %ld cases (%ld with the processor up down, %ld at target), %ld mismatches\n", cases,
              opposed, at, targetFailed);
  std::printf("perch enter update: %ld cases (%ld clip-driven, %ld ballistic, %ld move toward; %ld rate resets), "
              "%ld mismatches\n",
              cases, modes[0], modes[1], modes[2], rated, updateFailed);
  return targetFailed || updateFailed;
}
