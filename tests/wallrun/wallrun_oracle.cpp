// Oracle test of the wall run helpers: the original 0x1426cc0, 0x1426590, 0x14237c0, 0x1413b90 and 0x1414020
// from Spider-Man2.exe (tests/swing/oracle.h) and the port on the same random inputs, every output byte
// compared. Inputs mix rotations, arbitrary matrices, zeros, signed zeros, NaNs and huge values.
// Needs the game files. Usage: wallrun_oracle <recordings dir> <test set file> [cases per function]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/wallrun.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::wallrun;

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
  // Mostly ordinary values, sometimes the special ones.
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("0x123");
      case 4: return 1e30f;
      case 5: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

WallRunSpeedPair g_a, g_b;
WallRunConfig g_run;
WallRunAngleConfig g_angle;
MSABI const void* cfg_a(void*, uint8_t, uint8_t) { return &g_a; }
MSABI const void* cfg_b(void*, uint8_t, uint8_t) { return &g_b; }
MSABI const void* cfg_run(void*) { return &g_run; }
MSABI const void* cfg_angle(void*, uint8_t) { return &g_angle; }

void fill_frame(Rng& r, Mat4& m, bool rigid) {
  if (rigid) {
    Vec3 axis = Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    Mat3 rot = AxisAngleToMat(axis, r.uni(-3.2f, 3.2f));
    for (int i = 0; i < 3; ++i) m.r[i] = {rot.r[i].x, rot.r[i].y, rot.r[i].z, 0.0f};
    m.r[3] = {r.uni(-3000, 3000), r.uni(-100, 600), r.uni(-3000, 3000), 1.0f};
  } else {
    for (auto& row : m.r) row = {r.any(2), r.any(2), r.any(2), r.any(2)};
  }
}

void fill_driver(Rng& r, WallRunMove& d) {
  auto* f = reinterpret_cast<float*>(&d);
  for (size_t i = 0; i < sizeof d / 4; ++i) f[i] = r.chance(5) ? r.any(1e4f) : r.uni(-200, 200);
  bool rigid = !r.chance(20);
  fill_frame(r, d.to_world, rigid);
  if (rigid) {
    const Vec4* w = d.to_world.r;
    d.to_local.r[0] = {w[0].x, w[1].x, w[2].x, 0.0f};
    d.to_local.r[1] = {w[0].y, w[1].y, w[2].y, 0.0f};
    d.to_local.r[2] = {w[0].z, w[1].z, w[2].z, 0.0f};
  } else
    fill_frame(r, d.to_local, false);
  if (r.chance(10)) d.normal = {r.chance(50) ? 0.0f : -0.0f, r.any(1), r.chance(50) ? 0.0f : -0.0f};
  if (r.chance(10)) d.l_normal = {0.0f, r.any(1), 0.0f};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_oracle"};
  Rng r(1);

  auto o_world = o.fn<MSABI void (*)(void*)>(0x1426cc0);
  auto o_local = o.fn<MSABI void (*)(void*)>(0x1426590);
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    b = a;
    o_world(&a);
    ToWorld(b);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1426cc0", i);
    fill_driver(r, a);
    b = a;
    o_local(&a);
    ToLocal(b);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1426590", i);
  }

  auto o_lerp = o.fn<MSABI void (*)(float*, const float*, const float*, float)>(0x14237c0);
  for (int i = 0; i < n; ++i) {
    float a[16], b[16], want[16], got[16];
    for (int j = 0; j < 16; ++j) a[j] = r.any(100), b[j] = r.any(100), want[j] = got[j] = r.any(1);
    float t = r.chance(10) ? r.any(2) : r.uni(0, 1);
    o_lerp(want, a, b, t);
    Lerp14(got, a, b, t);
    k.eq_bytes(span_of(got, 64), span_of(want, 64), "0x14237c0", i);
  }

  auto o_turn = o.fn<MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*)>(0x1413b90);
  for (int i = 0; i < n; ++i) {
    Vec3 a = {r.any(2), r.any(2), r.any(2)}, b = {r.any(2), r.any(2), r.any(2)};
    if (r.chance(70)) a = Norm(a), b = Norm({b.x, r.chance(50) ? 0.0f : b.y, b.z});
    Vec3 want;
    o_turn(&want, &a, &b);
    Vec3 got = TurnAway(a, b);
    k.eq_bytes(span_of(&got, 12), span_of(&want, 12), "0x1413b90", i);
  }

  // 0x1414020(cache): cfg = [[cache+0x80]+0x48]+0x6c0.
  auto o_clear = o.fn<MSABI float (*)(void*)>(0x1414020);
  for (int i = 0; i < n; ++i) {
    alignas(16) uint8_t cache[0x300] = {}, holder[0x100] = {}, inner[0x700] = {}, cfg[0x100] = {}, mover[0x100] = {},
                        w[0x1d00] = {};
    float b0 = r.any(50), b4 = r.any(50), m78 = r.any(500), w84 = r.any(10);
    std::memcpy(cfg + 0xb0, &b0, 4);
    std::memcpy(cfg + 0xb4, &b4, 4);
    std::memcpy(mover + 0x78, &m78, 4);
    std::memcpy(w + 0x1c84, &w84, 4);
    uint64_t p;
    p = (uint64_t)holder, std::memcpy(cache + 0x80, &p, 8);
    p = (uint64_t)inner, std::memcpy(holder + 0x48, &p, 8);
    p = (uint64_t)cfg, std::memcpy(inner + 0x6c0, &p, 8);
    p = (uint64_t)mover, std::memcpy(cache + 0xf8, &p, 8);
    bool has_w = r.chance(50);
    p = has_w ? (uint64_t)w : 0, std::memcpy(cache + 0x290, &p, 8);
    float want = o_clear(cache);
    float got = Clearance(b0, b4, m78, has_w ? &w84 : nullptr);
    k.eq_bytes(span_of(&got, 4), span_of(&want, 4), "0x1414020", i);
  }

  // 0x1423940 / 0x14249a0 with the config getters answered by test blocks.
  o.exe.patch_jump(0x107c6f0, (const void*)&cfg_a);
  o.exe.patch_jump(0x107ce90, (const void*)&cfg_b);
  o.exe.patch_jump(0x107dd60, (const void*)&cfg_run);
  o.exe.patch_jump(0x107d060, (const void*)&cfg_angle);
  auto o_speed = o.fn<MSABI float (*)(void*, float)>(0x1423940);
  alignas(16) static uint8_t cache[0x100];
  for (int i = 0; i < n; ++i) {
    for (WallRunSpeedPair* p : {&g_a, &g_b})
      for (WallRunSpeedSetup* s : {&p->lo, &p->hi}) {
        auto* f = &s->total_min;
        for (int j = 0; j < 14; ++j) f[j] = r.chance(3) ? r.any(50) : r.uni(0, 30);
      }
    g_run.stick_lo = r.chance(10) ? r.any(1) : r.uni(0, 0.5f);
    g_run.stick_hi = r.chance(10) ? g_run.stick_lo : r.uni(0.5f, 1);
    g_angle.angle_min = r.chance(5) ? r.any(90) : r.uni(0, 45);
    g_angle.angle_max = r.chance(10) ? g_angle.angle_min : r.uni(45, 90);
    g_angle.target_scale = r.chance(5) ? r.any(2) : r.uni(0.5f, 1.5f);
    g_angle.rate_scale = r.chance(5) ? r.any(2) : r.uni(0.5f, 1.5f);
    alignas(16) WallRunMove a, b;
    fill_driver(r, a);
    a.cache = (uint64_t)cache;
    a.speed_init = r.chance(20) ? 0 : 1;
    a.speed = r.chance(5) ? r.any(50) : r.uni(0, 30);
    a.settle_hold = r.chance(50) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(-0.1f, 0.5f);
    a.settle_time = r.chance(10) ? 0.0f : r.chance(5) ? r.any(1) : r.uni(0, 2);
    a.settle_ramp = r.chance(20) ? (r.chance(50) ? 0.0f : 1e-5f) : r.chance(5) ? r.any(1) : r.uni(0, 1);
    a.speed_angle = r.chance(5) ? r.any(4) : r.uni(-1.6f, 1.6f);
    a.vel_dir.y = r.chance(5) ? r.any(1) : r.uni(-1, 1);
    a.stick_mag = r.chance(5) ? r.any(1) : r.uni(0, 1);
    float dt = r.chance(10) ? 0.0f : r.chance(5) ? r.any(0.1f) : r.uni(0, 0.05f);
    if (r.chance(5)) a.settle_time = -dt;
    b = a;
    float want = o_speed(&a, dt);
    SpeedConfigs c{&g_a, &g_b, &g_run, &g_angle};
    float got = Speed(b, c, dt);
    k.eq_bytes(span_of(&b, sizeof b), span_of(&a, sizeof a), "0x1423940 driver", i);
    k.eq_bytes(span_of(&got, 4), span_of(&want, 4), "0x1423940 return", i);
  }
  return k.report();
}
