// Oracle test of LookDirection (port/camera/anim_mover.cpp, 0x9a02f0): the original function from Spider-Man2.exe and the port on random mover images
// and random engine answers; compared: the whole 0x600-byte mover image. Real in the original: SlerpDir 0x3129880, Normalize 0x38a3d0, LinearStep
// 0x424bc0, MoveTowards 0x3113c10 (and the exe's CRT). Stubbed: the hero lookup 0x28a8970, the component lookups 0x29bea20 / 0x29bd860, the synced
// manager 0x99dad0 and its check 0x36a1040, mover vf15, the hero's anim velocity 0x28cbf10; the globals are set in the exe's data.
// Usage: anim_mover_lookdir_oracle [cases]
#include <algorithm>
#include <cstdio>

#include "mover_oracle.h"

using namespace msm2;
using namespace msm2::animcam;
using namespace moveroracle;

namespace {

struct World {
  bool hero, anim, sync, syncOk, enabled;
  float up[3], driver[3], velX, velZ, scale;
  double dt;
} W;

uint64_t g_base;
alignas(16) uint8_t g_mover[0x600];
alignas(16) uint8_t g_def[0x80];
alignas(16) uint8_t g_upComp[0x700], g_animComp[0x100], g_heroActor[0x100], g_vtable[0x20 * 8];

MSABI void* s_actor(const uint32_t*) { return W.hero ? g_heroActor : nullptr; }
MSABI void* s_comp(void*, void* classInfo) {
  const uint64_t rva = uint64_t(reinterpret_cast<uintptr_t>(classInfo)) - g_base;
  if (rva == 0xc22b320) return g_upComp;
  if (rva == 0xba9e3a0) return W.anim ? g_animComp : nullptr;
  std::fprintf(stderr, "component %llx\n", (unsigned long long)rva);
  std::abort();
}
MSABI void* s_sync(void*, uint32_t, uint32_t) { return W.sync ? g_animComp : nullptr; }
MSABI uint8_t s_syncOk(void*, uint32_t) { return W.syncOk; }
MSABI void* s_vf15(void*, float* out) {
  std::memcpy(out, W.driver, 12);
  return out;
}
MSABI void s_vel(void*, uint8_t* out, float) {
  put<float>(out, 0x14, W.velX);
  put<float>(out, 0x1c, W.velZ);
}

struct PortEnv : LookDirEnv {
  bool Enabled() override { return W.enabled; }
  bool HeroExists() override { return W.hero; }
  Vec3 HeroUp() override { return {W.up[0], W.up[1], W.up[2]}; }
  bool HasAnim() override { return W.anim; }
  bool HasSync() override { return W.sync; }
  bool SyncOk() override { return W.syncOk; }
  Vec3 DriverPosition() override { return {W.driver[0], W.driver[1], W.driver[2]}; }
  void AnimVelocity(float* x, float* z) override { *x = W.velX; *z = W.velZ; }
  float GlobalScale() override { return W.scale; }
  double SimDt() override { return W.dt; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 1000000;
  ts::Checker k{"anim_mover_lookdir_oracle"};
  Rng r(31);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x28a8970, reinterpret_cast<const void*>(&s_actor));
  e.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_comp));
  e.patch_jump(0x99dad0, reinterpret_cast<const void*>(&s_sync));
  e.patch_jump(0x36a1040, reinterpret_cast<const void*>(&s_syncOk));
  e.patch_jump(0x28cbf10, reinterpret_cast<const void*>(&s_vel));
  reinterpret_cast<uint64_t*>(g_vtable)[15] = reinterpret_cast<uint64_t>(&s_vf15);
  uint8_t& cfg = e.ref<uint8_t>(0x993733a);
  float& gscale = e.ref<float>(0x9f97430);
  double& simdt = e.ref<double>(0xc10e6e8);

  PortEnv env;
  Mover pm;
  size_t zero = 0, slerp = 0, copy = 0, held = 0, early = 0;
  for (int i = 0; i < n; i++) {
    W.hero = !r.chance(5);
    W.anim = !r.chance(20);
    W.sync = !r.chance(40);
    W.syncOk = r.chance(60);
    W.enabled = !r.chance(5);
    r.dir(W.up);
    if (r.chance(60)) { W.up[0] = W.up[2] = 0.0f; W.up[1] = 1.0f; }
    for (float& v : W.driver) v = r.f(50.0f, {0.0f});
    W.velX = r.f(2.0f, {0.0f, 0.5f});
    W.velZ = r.f(2.0f, {0.0f, 0.5f});
    W.scale = r.chance(60) ? 1.0f : r.f(1.5f, {0.0f, 0.2f, 1.0f});
    W.dt = r.chance(70) ? 1.0 / 60 : r.d(0.1);
    cfg = W.enabled;
    gscale = W.scale;
    simdt = W.dt;
    put<float>(g_upComp, 0x60c, W.up[0]);
    put<float>(g_upComp, 0x610, W.up[1]);
    put<float>(g_upComp, 0x614, W.up[2]);

    // the def
    std::memset(g_def, 0, sizeof g_def);
    for (size_t off = 0x38; off <= 0x50; off += 4) put<float>(g_def, off, r.chance(10) ? r.f(3.0f, {0.0f, 1.0f}) : r.uni(0.0f, 4.0f));
    if (r.chance(10)) put<float>(g_def, 0x50, r.chance(50) ? 1.0f : r.f(2.0f, {0.0f, 1.0f}));
    else put<float>(g_def, 0x50, r.uni(-0.2f, 1.2f));
    const bool nodef = r.chance(4);

    // the mover image
    std::memset(g_mover, 0, sizeof g_mover);
    for (size_t off = 0x10; off < 0x400; off += 4) put<uint32_t>(g_mover, off, uint32_t(r.next()));
    put<uint64_t>(g_mover, 0, reinterpret_cast<uint64_t>(g_vtable));
    put<uint64_t>(g_mover, 0x128, nodef ? 0 : reinterpret_cast<uint64_t>(g_def));
    for (size_t off : {0x198, 0x19c, 0x1a0, 0x268, 0x26c, 0x270}) put<float>(g_mover, off, r.f(50.0f, {0.0f}));
    float v[3];
    r.dir(v);
    if (r.chance(15)) v[0] = v[1] = v[2] = 0.0f;
    if (r.chance(10)) v[1] = 0.0f;
    if (r.chance(4)) v[r.next() % 3] = __builtin_bit_cast(float, 0x7fc00000u + uint32_t(r.next() & 0xff));  // a NaN velocity component
    if (r.chance(5) && W.up[0] == 0.0f && W.up[1] == 1.0f && W.up[2] == 0.0f) {  // |v . up| exactly at the 0.707 limit
      v[1] = __builtin_bit_cast(float, 0x3f34fdf4u);
      v[0] = v[2] = 0.0f;
    }
    for (int j = 0; j < 3; j++) put<float>(g_mover, 0x274 + 4 * j, v[j]);
    put<float>(g_mover, 0x280, r.f(1.0f, {0.0f}));
    put<float>(g_mover, 0x284, r.f(1.0f, {0.0f}));
    put<float>(g_mover, 0x288, r.f(1.0f, {0.0f}));
    put<float>(g_mover, 0x28c, r.f(5.0f, {0.0f}));
    // make the hero-to-camera offset and the collided position near each other so the clamps of A and B are reached
    if (r.chance(50)) {
      const float t = r.uni(0.0f, 1.0f);
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x268 + 4 * j, W.driver[j] + (get<float>(g_mover, 0x198 + 4 * j) - W.driver[j]) * t);
    }
    if (r.chance(3)) {  // c1 exactly at the 0.0001 limit: A = 0 (the collided position is the driver) and the def's start is the limit
      put<float>(g_def, 0x38, __builtin_bit_cast(float, 0x38d1b717u));
      for (int j = 0; j < 3; j++) put<float>(g_mover, 0x268 + 4 * j, W.driver[j]);
    }
    std::memcpy(pm.b, g_mover, sizeof g_mover);

    reinterpret_cast<MSABI void (*)(void*)>(e.base + 0x9a02f0)(g_mover);
    LookDirection(pm, nodef ? nullptr : g_def, env);
    zero += !(get<uint32_t>(g_mover, 0x280) | get<uint32_t>(g_mover, 0x284) | get<uint32_t>(g_mover, 0x288));
    k.eq_bytes({pm.b, sizeof pm.b}, {g_mover, sizeof g_mover}, "mover image", uint64_t(i));
    if ((i & 0xfffff) == 0xfffff) std::fprintf(stderr, "%d cases\n", i + 1);
  }
  std::fprintf(stderr, "%d cases, zero velocity outputs %zu\n", n, zero);
  (void)slerp, (void)copy, (void)held, (void)early;
  return k.report();
}
