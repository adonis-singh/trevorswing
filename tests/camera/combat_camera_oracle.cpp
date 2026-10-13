// Oracle test of port/camera/combat_camera.cpp against Spider-Man2.exe (docs/re/combat-camera.md): Camera2::CombatCameraMover's distance step 0x996a50
// with the fit distance's hysteresis 0x996fc0. The originals run on random mover, blender and config images (NaN, infinities, signed zeros included); the
// handle resolve 0x29bd7b0 is a stub answering the blender. The blender's getters 0x9c9c40 / 0x9c9b80 / 0x9c9710 and ExpDecay 0x3113120 run as they
// are. Compared: the mover image.
// Usage: combat_camera_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_mover[2][kMoverSize], g_blender[0x8ed8], g_entry[0x88], g_speed[0x20];
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

MSABI uint8_t* s_resolve(uint32_t* handle) {  // 0x29bd7b0 on the mover's handles: +0x1008 the context blender
  if (reinterpret_cast<uint8_t*>(handle) == g_mover[0] + 0x1008) return g_blender;
  ERR;
  return nullptr;
}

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
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  const auto oDistance = o.fn<MSABI void (*)(void*, float)>(0x996a50);
  double& clock = e.ref<double>(0xc10e6e0);
  const float dts[] = {0.0f, -0.0f, 0.0164f, 0.0167f, 0.0179f, 1.0f / 60, 0.001f, -0.01f, 0.1f};
  int noSpeed = 0, changes = 0, arrivals = 0, skipped = 0, dirs[3] = {}, eased = 0, taken = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    RandomBytes(m, kMoverSize);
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
  std::fprintf(stderr, "%d cases of 0x996a50: %d without a speed, %d with the boom modified (hysteresis skipped), %d took a change, %d arrived, direction after -1/0/1 %d/%d/%d; the blended distance taken %d, the held copy eased %d\n",
               n, noSpeed, skipped, changes, arrivals, dirs[0], dirs[1], dirs[2], taken, eased);
  return k.report();
}
