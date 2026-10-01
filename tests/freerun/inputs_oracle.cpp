// Oracle test of the HeroFreeRunTargeting inputs phase (port/freerun/inputs.cpp) against the original
// 0x109c800 (with 0x109d230) in Spider-Man2.exe on one component: StickWorldDirection 0x144e060 and the
// LedgePathHunter list getter 0xfa1840 are stubbed, the camera ([cache+0x108] vf+0x78) and mover
// ([cache+0xf8] vf+0x80) are fake objects. The whole 0x6328-byte component is compared.
// Needs the game files. Usage: freerun_inputs_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/freerun.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::freerun;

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
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }
Vec3 vec(Rng& r, float a) { return {pick(r, -a, a), pick(r, -a, a), pick(r, -a, a)}; }

struct Case {
  bool hasFrame;
  alignas(16) Mat4 frame;
  Vec3 stick;
  float mag;
  float cam[9];
  Vec3 vel;
  bool hasFlags;
  uint32_t f7c4;
  std::vector<Entry> paths;
} g;
int g_errors;

MSABI Vec3* s_stick(Vec3* out, void*, float* mag, float* ang, uint8_t realign, float window, float deadzone,
                    const Vec3* up, uint32_t hx, uint32_t hy, uint8_t noOverride, uint8_t snap, uint32_t halve) {
  const stick::Args& a = kStickArgs;
  if (ang || bool(realign) != a.realign || window != a.window || deadzone != a.deadzone || up || hx != a.hashX ||
      hy != a.hashY || bool(noOverride) != a.noOverride || bool(snap) != a.snap || halve != a.halveAction)
    ++g_errors;
  *mag = g.mag;
  *out = g.stick;
  return out;
}
MSABI const Entry* s_paths(void*, int list, uint32_t* count) {
  if (list != 8) ++g_errors;
  *count = uint32_t(g.paths.size());
  return g.paths.data();
}
MSABI float* s_camera(void*, float* buf) {
  std::memcpy(buf, g.cam, sizeof g.cam);
  return buf;
}
MSABI Vec3* s_velocity(void*, Vec3* out, uint8_t one) {
  if (one != 1) ++g_errors;
  *out = g.vel;
  return out;
}

struct World final : InputWorld {
  const Mat4* frame() override { return g.hasFrame ? &g.frame : nullptr; }
  msm2::Vec3 stick(const msm2::stick::Args& a, float* mag) override {
    if (std::memcmp(&a, &kStickArgs, sizeof a)) ++g_errors;
    *mag = g.mag;
    return g.stick;
  }
  Mat3 camera() override {
    Mat3 m;
    std::memcpy(&m, g.cam, sizeof m);
    return m;
  }
  Vec3 velocity() override { return g.vel; }
  bool flags7c4(uint32_t* out) override {
    *out = g.f7c4;
    return g.hasFlags;
  }
  std::span<const Entry> paths() override { return g.paths; }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"freerun_inputs_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x144e060, (const void*)&s_stick);
  o.exe.patch_jump(0xfa1840, (const void*)&s_paths);
  auto o_phase = o.fn<MSABI void (*)(void* const*, uint32_t)>(0x109c800);
  // The startup initialiser completing the 4x4 identity at 0xa019980 (the frame without an actor transform).
  o.fn<MSABI void (*)()>(0x294fa0)();

  static void* camVt[32];
  static void* movVt[32];
  camVt[0x78 / 8] = (void*)&s_camera;
  movVt[0x80 / 8] = (void*)&s_velocity;
  alignas(16) static void* camObj[4] = {camVt};
  alignas(16) static void* movObj[4] = {movVt};
  alignas(16) static uint8_t flagsObj[0x800];
  alignas(16) static uint8_t cache[0x300];
  alignas(16) static uint8_t lph[0x10];
  alignas(16) static const Mat4* actor[2];
  void* p;
  p = camObj, std::memcpy(cache + 0x108, &p, 8);
  p = movObj, std::memcpy(cache + 0xf8, &p, 8);
  p = lph, std::memcpy(cache + 0x270, &p, 8);

  static FreeRunTargeting oh, ph;
  World world;
  int n_run = 0, n_stick = 0, n_vel = 0, n_ovr = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof oh; b += 8) {
      const uint64_t v = r.next();
      std::memcpy(reinterpret_cast<uint8_t*>(&oh) + b, &v, std::min<size_t>(8, sizeof oh - b));
    }
    oh.compFlags = r.chance(80) ? 1 : uint8_t(r.next());
    g.hasFrame = r.chance(90);
    for (auto& row : g.frame.r) row = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    g.frame.r[3] = {pick(r, -3000, 3000), pick(r, -50, 500), pick(r, -3000, 3000), r.chance(90) ? 1.0f : pick(r, -1, 1)};
    actor[0] = g.hasFrame ? &g.frame : nullptr;
    p = actor, std::memcpy(reinterpret_cast<uint8_t*>(&oh) + 0x10, &p, 8);
    p = cache, std::memcpy(reinterpret_cast<uint8_t*>(&oh) + 0x48, &p, 8);
    g.stick = vec(r, 1);
    g.mag = r.chance(20) ? 0.01f * (r.chance(50) ? 1.0f : r.uni(0.9f, 1.1f)) : pick(r, 0, 1);
    if (r.chance(30)) oh.pointOverride = {0.0f, r.chance(50) ? -0.0f : 0.0f, 0.0f};
    else if (r.chance(10)) oh.pointOverride = {0.0f, 0.0f, ext(r)};
    else oh.pointOverride = vec(r, 3000);
    for (float& c : g.cam) c = pick(r, -1, 1);
    if (r.chance(5)) g.cam[6] = g.cam[8] = r.chance(50) ? 0.0f : -0.0f;
    const float sp = r.chance(30) ? r.uni(0.09f, 0.11f) : r.uni(0, 20);
    const float yaw = r.uni(-3.2f, 3.2f);
    g.vel = {sp * std::sin(yaw), pick(r, -10, 10), sp * std::cos(yaw)};
    if (r.chance(5)) g.vel = vec(r, 1e-3f);
    if (r.chance(3)) g.vel = r.chance(50) ? Vec3{r.chance(50) ? 0.1f : -0.1f, g.vel.y, 0.0f}
                                          : Vec3{0.0f, g.vel.y, r.chance(50) ? 0.1f : -0.1f};
    g.hasFlags = r.chance(80);
    g.f7c4 = uint32_t(r.next());
    p = g.hasFlags ? flagsObj : nullptr, std::memcpy(cache + 0xb8, &p, 8);
    std::memcpy(flagsObj + 0x7c4, &g.f7c4, 4);
    g.paths.resize(r.chance(10) ? 128 + r.next() % 100 : r.next() % 40);
    for (Entry& e : g.paths)
      for (size_t b = 0; b < sizeof e; ++b) reinterpret_cast<uint8_t*>(&e)[b] = uint8_t(r.next());

    std::memcpy(&ph, &oh, sizeof oh);
    void* comps[1] = {&oh};
    o_phase(comps, 1);
    InputsPhase(ph, world);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "component", i);
    const bool ran = !(ph.compFlags & 2) && (ph.compFlags & 1);
    n_run += ran;
    n_stick += ran && g.mag >= 0.01f;
    n_vel += ran && LenXZ_MaxXZ(sf(g.vel.x), sf(g.vel.z)) >= sf(0.1f);
    n_ovr += ran && std::memcmp(&ph.frame.r[3], &ph.pointOverride, 12) == 0;
  }
  k.eq_u32(uint32_t(g_errors), 0, "stub argument errors", 0);
  std::fprintf(stderr, "%d cases: %d ran, %d with the stick, %d moving, %d with the point override\n", n, n_run,
               n_stick, n_vel, n_ovr);
  return k.report();
}
