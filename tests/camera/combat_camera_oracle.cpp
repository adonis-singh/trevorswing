// Oracle test of port/camera/combat_camera.cpp against Spider-Man2.exe (docs/re/combat-camera.md): Camera2::CombatCameraMover's distance step 0x996a50
// with the fit distance's hysteresis 0x996fc0, and the solve's framing push 0x993100 with its frustum 0x994f50, planes 0x9945e0 and plane push
// 0x9941f0 (the last two also on their own). The originals run on random mover, blender, config, camera and viewport images (NaN, infinities, signed
// zeros included); the handle resolve 0x29bd7b0 is a stub answering the blender and the camera, the default viewport 0x2c97530 a stub. The blender's
// getters 0x9c9c40 / 0x9c9b80 / 0x9c9710, ExpDecay 0x3113120 and the CRT's tanf run as they are. Compared: the mover image, the pivot, the planes.
// Usage: combat_camera_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_mover[2][kMoverSize], g_blender[0x8ed8], g_entry[0x88], g_speed[0x20], g_camera[0x80], g_viewport[0x420], g_config[0x830];
uint64_t g_base;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the mover's handles: +0x1008 the context blender
  if (reinterpret_cast<uint8_t*>(handle) == g_mover[0] + 0x1008) return g_blender;
  if (reinterpret_cast<uint8_t*>(handle) == g_mover[0] + 0x48) return g_camera;
  ERR;
  return nullptr;
}
MSABI uint8_t* s_viewport(const void* table, uint32_t index) {  // 0x2c97530(0xc0b50e0, 0): the viewport of a camera without one
  if (reinterpret_cast<uint64_t>(table) - g_base != 0xc0b50e0 || index != 0 || get<uint64_t>(g_camera, 0x50) != 0) ERR;
  return g_viewport;
}

MSABI uint64_t s_zero() { return 0; }
MSABI void s_void() {}
alignas(16) uint8_t g_threadData[0x2000];
MSABI void* s_tls(uint32_t) { return g_threadData; }  // the CRT's per-thread block: tanf's domain error writes errno into it

Rng* g_rng;
float F(float scale) { return g_rng->f(scale); }
void RandomBytes(uint8_t* p, size_t n) {
  for (size_t i = 0; i < n; i++) p[i] = uint8_t(g_rng->next());
}
ZoomSpeed SpeedAt(const uint8_t* p) { return {get<float>(p, 8), get<float>(p, 0xc), get<float>(p, 0x10), get<float>(p, 0x14), get<float>(p, 0x18)}; }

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
  const auto oDistance = o.fn<MSABI void (*)(void*, float)>(0x996a50);
  const auto oFrame = o.fn<MSABI float* (*)(void*, float*, const float*, float)>(0x993100);
  const auto oPlanes = o.fn<MSABI void (*)(const void*, float, float, float, float, float, float, void*)>(0x9945e0);
  const auto oPush = o.fn<MSABI float* (*)(float*, const void*, const float*)>(0x9941f0);
  double& clock = e.ref<double>(0xc10e6e0);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int noSpeed = 0, changes = 0, arrivals = 0, skipped = 0, dirs[3] = {}, eased = 0, taken = 0, counts[4] = {}, points = 0, pivotsMoved = 0, behind[5] = {};
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
    const int kind = int(r.next() % 100);
    if (kind >= 40) {  // the framing push and its parts
      const bool special = r.chance(20);  // NaN, infinities and signed zeros among the vectors
      const auto f = [&](float scale) { return special ? F(scale) : r.uni(-scale, scale); };
      // A camera frame: orthonormal with the forward level, or any numbers.
      alignas(32) msm2::Mat4 mat;
      if (r.chance(75)) {
        const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-1.0f, 1.0f);
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        mat = {{{cy, 0, -sy, 0}, {sy * sp, cp, cy * sp, 0}, {sy * cp, -sp, cy * cp, 0}, {r.uni(-50.0f, 50.0f), r.uni(0.0f, 30.0f), r.uni(-50.0f, 50.0f), 1}}};
        if (special) (&mat.r[0].x)[r.next() % 16] = F(3.0f);
      } else {
        for (int q = 0; q < 16; q++) (&mat.r[0].x)[q] = f(3.0f);
      }
      std::memcpy(m + kFrameMatrix, &mat, sizeof mat);
      RandomBytes(g_camera, sizeof g_camera);
      RandomBytes(g_viewport, sizeof g_viewport);
      RandomBytes(g_config, sizeof g_config);
      const bool ownViewport = r.chance(70);
      put<uint64_t>(g_camera, 0x50, ownViewport ? reinterpret_cast<uint64_t>(g_viewport) : 0);
      put<float>(g_camera, 0x74, r.chance(85) ? r.uni(0.5f, 1.8f) : F(2.0f));
      put<float>(g_viewport, 0x41c, r.chance(85) ? r.uni(1.2f, 2.4f) : F(2.0f));
      for (size_t off = 0x198; off < 0x1a8; off += 4) put<float>(g_config, off, r.chance(85) ? r.uni(0.5f, 1.0f) : F(1.0f));
      put<uint64_t>(m, kConfig, reinterpret_cast<uint64_t>(g_config));
      const Frustum fr = FramingFrustum(get<float>(g_camera, 0x74), get<float>(g_viewport, 0x41c), reinterpret_cast<const float*>(g_config + 0x198));
      // Points in front of the camera, round the frustum's edges: some inside, some out by a side, some behind.
      const auto point = [&]() -> msm2::Vec3 {
        if (special && r.chance(30)) return {F(20.0f), F(20.0f), F(20.0f)};
        const float depth = r.chance(85) ? r.uni(1.0f, 15.0f) : r.uni(-3.0f, 25.0f);
        const float side = depth * get<float>(g_camera, 0x74) * r.uni(-0.8f, 0.8f), rise = depth * r.uni(-0.6f, 0.6f);
        return {mat.r[3].x + depth * mat.r[2].x + side * mat.r[0].x + rise * mat.r[1].x, mat.r[3].y + depth * mat.r[2].y + side * mat.r[0].y + rise * mat.r[1].y,
                mat.r[3].z + depth * mat.r[2].z + side * mat.r[0].z + rise * mat.r[1].z};
      };
      alignas(16) msm2::Vec4 planesExe[6], planes[6];
      if (kind < 55) {  // 0x9945e0
        counts[1]++;
        const float a[6] = {r.chance(70) ? 1.0f : f(3.0f), r.chance(70) ? 20.0f : f(30.0f), f(2.0f), f(2.0f), f(2.0f), f(2.0f)};
        std::memset(planesExe, 0xcc, sizeof planesExe), std::memset(planes, 0xcc, sizeof planes);
        oPlanes(&mat, a[0], a[1], a[2], a[3], a[4], a[5], planesExe);
        FrustumPlanes(mat, a[0], a[1], a[2], a[3], a[4], a[5], planes);
        k.eq_bytes({reinterpret_cast<const uint8_t*>(planes), sizeof planes}, {reinterpret_cast<const uint8_t*>(planesExe), sizeof planesExe}, "0x9945e0", uint64_t(i));
      } else if (kind < 70) {  // 0x9941f0
        counts[2]++;
        if (r.chance(80)) FrustumPlanes(mat, fr.nearDist, fr.farDist, fr.left, -fr.right, fr.top, -fr.bottom, planes);
        else
          for (auto& pl : planes) pl = {f(1.0f), f(1.0f), f(1.0f), f(10.0f)};
        const msm2::Vec3 p = point();
        alignas(16) float outExe[4] = {7, 7, 7, 7};
        oPush(outExe, planes, &p.x);
        const msm2::Vec3 out = PlanePush(planes, p);
        int hit = 0;
        for (int q = 0; q < 6; q++) hit += q != 1 && !(planes[q].x * p.x + planes[q].y * p.y + planes[q].z * p.z + planes[q].w >= 0);
        behind[hit < 4 ? hit : 4]++;
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, {reinterpret_cast<const uint8_t*>(outExe), 12}, "0x9941f0", uint64_t(i));
      } else {  // 0x993100 with 0x994f50
        counts[3]++;
        const int32_t count = int32_t(r.next() % 17);
        put<int32_t>(m, kFramePointCount, count);
        for (int32_t q = 0; q < 16; q++) {
          const msm2::Vec3 p = point();
          put<float>(m, kFramePoints + 0x10 * size_t(q), r.chance(80) ? r.uni(0.0f, 1.0f) : F(1.0f));
          std::memcpy(m + kFramePoints + 0x10 * size_t(q) + 4, &p, 12);
        }
        // The pivot: near the frame's position (the planes are in the frame; the points are taken relative to the pivot).
        const msm2::Vec3 pivot = r.chance(85) ? msm2::Vec3{mat.r[3].x * r.uni(-0.2f, 0.2f), mat.r[3].y * r.uni(-0.2f, 0.2f), mat.r[3].z * r.uni(-0.2f, 0.2f)} : msm2::Vec3{f(20.0f), f(20.0f), f(20.0f)};
        std::memcpy(g_mover[1], m, kMoverSize);
        const float dt = r.chance(60) ? dts[r.next() % 9] : f(0.05f);
        alignas(16) float outExe[4] = {7, 7, 7, 7};
        const float* ret = oFrame(m, outExe, &pivot.x, dt);
        const msm2::Vec3 out = FramePivot(g_mover[1], pivot, dt, fr);
        points += count;
        pivotsMoved += std::memcmp(&out, &pivot, 12) != 0;
        k.eq_u32(ret == outExe, 1, "0x993100 result", uint64_t(i));
        k.eq_bytes({reinterpret_cast<const uint8_t*>(&out), 12}, {reinterpret_cast<const uint8_t*>(outExe), 12}, "0x993100 pivot", uint64_t(i));
        k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x993100 mover", uint64_t(i));
      }
      if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
      k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
      g_err = 0;
      continue;
    }
    counts[0]++;
    RandomBytes(g_entry, sizeof g_entry);
    RandomBytes(g_speed, sizeof g_speed);
    for (size_t b : {size_t(0x4e8), size_t(0x590), size_t(0x270)}) RandomBytes(g_blender + b, 0x58);
    clock = 100.0 + double(r.next() % 100000) * 0.01;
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
    put<double>(m, kDistanceTime, r.chance(95) ? clock - double(r.uni(0.0f, 1.5f)) : double(F(100.0f)));
    put<int32_t>(m, kDistanceDir, r.chance(95) ? int32_t(r.next() % 3) - 1 : int32_t(r.next()));
    m[kDistanceSnap] = uint8_t(r.chance(80) ? 0 : r.chance(80) ? 1 : r.next());
    g_blender[0x4e8 + 0x48] = uint8_t(r.chance(80) ? 0 : r.chance(80) ? 1 : r.next());
    g_blender[0x590 + 0x2c] = uint8_t(r.chance(70) ? 0 : r.chance(80) ? 1 : r.next());
    g_blender[0x270 + 0x2c] = uint8_t(r.chance(60) ? 0 : r.chance(80) ? 1 : r.next());
    put<float>(g_blender, 0x590 + 0x28, F(10.0f));
    put<float>(g_blender, 0x270 + 0x28, F(10.0f));
    std::memcpy(g_mover[1], m, kMoverSize);
    const float dt = r.chance(60) ? dts[r.next() % 9] : F(0.05f);

    oDistance(m, dt);

    uint8_t* p = g_mover[1];
    const ZoomSpeed speed = SpeedAt(which < 3 ? g_speed : g_entry + 0x58);
    DistanceIn in;
    in.speed = which < 9 ? &speed : nullptr;
    in.boomModified = g_blender[0x4e8 + 0x48] != 0;
    in.setDistanceModified = g_blender[0x590 + 0x2c] != 0, in.setDistance = get<float>(g_blender, 0x590 + 0x28);
    in.distanceModified = g_blender[0x270 + 0x2c] != 0, in.distance = get<float>(g_blender, 0x270 + 0x28);
    in.now = clock;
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
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d 0x9945e0, %d 0x9941f0 (the point behind 0/1/2/3/more planes %d/%d/%d/%d/%d), %d 0x993100 (%d points, the pivot moved in %d)\n", n, counts[1], counts[2], behind[0],
               behind[1], behind[2], behind[3], behind[4], counts[3], points, pivotsMoved);
  std::fprintf(stderr, "%d cases of 0x996a50: %d without a speed, %d with the boom modified (hysteresis skipped), %d took a change, %d arrived, direction after -1/0/1 %d/%d/%d; the blended distance taken %d, the held copy eased %d\n",
               counts[0], noSpeed, skipped, changes, arrivals, dirs[0], dirs[1], dirs[2], taken, eased);
  return k.report();
}
