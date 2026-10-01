// Oracle test of PerchEnter's target 0x134d2e0 and at-target test 0x134d5d0 (port/state/beam.cpp PerchEnterTargetDir,
// PerchEnterAtTarget): the exe on a fake processor and actor, with 0x1203340 (the ledge point and normal) stubbed,
// against the port on the same random poses, points, normals and processor vectors. Needs the game files.
//
//   state_perch_target_oracle [cases]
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

// proc +0x10 actor (its +0 the transform), +0x100 the ledge ref (handle +0x34, t +0x3c), +0x178 and +0x188.
struct Proc {
  alignas(16) uint8_t b[0x1e0];
};
alignas(16) Mat4 g_xform;
const Mat4* g_actor[1] = {&g_xform};
alignas(16) ledge::Entry g_ref;
Vec3 g_point, g_normal;
int g_pathCalls;

MSABI void s_path(const void* actor, uint64_t handle, float t, Vec3* point, Vec3* normal, uint64_t a6, uint8_t a7) {
  if (actor != g_actor || handle != g_ref.handle || std::memcmp(&t, &g_ref.t, 4) || a6 || a7) std::abort();
  *point = g_point, *normal = g_normal;
  g_pathCalls++;
}

bool same(const Vec3& a, const Vec3& b) { return std::memcmp(&a, &b, sizeof a) == 0; }

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x1203340, (const void*)&s_path);
  const auto target = o.fn<MSABI void (*)(void*, Vec3*, Vec3*)>(0x134d2e0);
  const auto atTarget = o.fn<MSABI bool (*)(void*)>(0x134d5d0);
  static Proc proc;
  const uint64_t actor = (uint64_t)g_actor, ref = (uint64_t)&g_ref;
  std::memcpy(proc.b + 0x10, &actor, 8);
  std::memcpy(proc.b + 0x100, &ref, 8);
  Rng r(1);
  long failed = 0, opposed = 0, near = 0, at = 0;
  for (long n = 0; n < cases; n++) {
    // A pose: forward mostly level (so the at-target angle can pass), the target point near the actor.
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
    g_point = r.chance(5) ? pos : Vec3{pos.x + off.x * reach, pos.y + off.y * reach, pos.z + off.z * reach};
    g_normal = r.chance(50) ? Vec3{0.0f, 1.0f, 0.0f} : unit(r);
    Vec3 f178 = unit(r);
    if (r.chance(30)) f178 = Norm({r.uni(-0.5f, 0.5f), -1.0f, r.uni(-0.5f, 0.5f)});
    const Vec3 f188 = r.chance(5) ? Vec3{} : unit(r);
    std::memcpy(proc.b + 0x178, &f178, 12);
    std::memcpy(proc.b + 0x188, &f188, 12);
    g_ref.handle = r.next();
    g_ref.t = r.uni(0, 1);

    Vec3 gotPoint{}, gotDir{};
    g_pathCalls = 0;
    target(proc.b, &gotPoint, &gotDir);
    const bool gotAt = atTarget(proc.b);
    const Vec3 dir = PerchEnterTargetDir(g_xform, g_point, g_normal, f178, f188);
    const bool want = PerchEnterAtTarget(g_xform, g_point, dir);
    if (g_pathCalls != 2 || !same(gotPoint, g_point) || !same(gotDir, dir) || gotAt != want) {
      if (failed++ < 10)
        std::fprintf(stderr,
                     "case %ld: dir exe (%a %a %a) port (%a %a %a), at-target exe %d port %d, path calls %d\n", n,
                     gotDir.x, gotDir.y, gotDir.z, dir.x, dir.y, dir.z, gotAt, want, g_pathCalls);
    }
    opposed += f178.y < -0.85f;
    near += std::hypot(g_point.x - pos.x, g_point.z - pos.z) <= 0.3f;
    at += want;
  }
  std::printf("perch target: %ld cases (%ld with the processor vector down, %ld within 0.3 m, %ld at target), "
              "%ld mismatches\n",
              cases, opposed, near, at, failed);
  return failed != 0;
}
