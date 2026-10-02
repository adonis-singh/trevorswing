// Oracle test of HeroStateRunLocal 0x1306c60, the avoid-point steering of phase A (port/state/run.cpp RunAvoid),
// from Spider-Man2.exe. The bump callees 0x418b20 / 0x29ba730 / 0x2a3eea0 are stubs; a fake TEB marks the guarded
// static origin (0xac3cc60, the game's -2^20 after its first use) as initialised. Compares the driver, the motion
// and the bump calls.
// Needs the game files. Usage: state_run_avoid_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "msm2/state_run.h"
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

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 0.25f, 0.5f, 2.0f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(3) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
// Static guards read gs:[0x58][tls index] +0x160; 0x7fffffff marks every guarded static as initialised.
void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

int g_bumps = 0;
uint8_t g_bumpObj[0x40];
float g_bumpValue = 0.375f;
MSABI void s_bump(void* obj, uint32_t id, uint32_t z) {
  if (obj != g_bumpObj || id != 0xe6 || z != 0) std::abort();
  ++g_bumps;
}
MSABI const float* s_bumpValue(const void*, void*) { return &g_bumpValue; }
MSABI void s_sound(const void*, uint32_t id, uint32_t value) {
  uint32_t want;
  std::memcpy(&want, &g_bumpValue, 4);
  if (id != 0xd96ee165 || value != want) std::abort();
}

struct Env : RunAvoidEnv {
  int bumps = 0;
  void AvoidBump() override { ++bumps; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  thread_setup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_avoid_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x418b20, (const void*)&s_bump);
  o.exe.patch_jump(0x29ba730, (const void*)&s_bumpValue);
  o.exe.patch_jump(0x2a3eea0, (const void*)&s_sound);
  auto o_avoid = o.fn<MSABI void (*)(void*, float, Vec3*, Vec3*, float)>(0x1306c60);
  float* origin = &o.exe.ref<float>(0xac3cc60);
  for (int i = 0; i < 3; ++i) origin[i] = -0x1p20f;
  RunAvoidTuning& tuning = o.exe.ref<RunAvoidTuning>(0x99e8178);
  float* slow = &o.exe.ref<float>(0x99fd418);
  const RunAvoidTuning gameTuning = tuning;
  const float gameSlow[2] = {slow[0], slow[1]};

  alignas(16) static uint8_t actor[0x40], cache[0x300], list[0x200];
  alignas(16) static float xf[0x20];
  alignas(16) static AvoidPoint points[8];
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(list, 0x178, points);
  put(cache, 0x2c0, list);
  put(cache, 0x2b0, g_bumpObj);
  int pushed = 0, slowed = 0, bumped = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0x10, actor);
    put(db, 0x128, cache);
    d.sprint = r.chance(50) ? 0 : uint8_t(r.next());
    d.avoidPush = r.chance(30) ? Vec3{0, 0, 0} : Vec3{val(r, -3, 3), val(r, -0.5f, 0.5f), val(r, -3, 3)};
    d.twist = val(r, 0, 1);

    // actor: yaw rotation with a scale, at some position
    const float yaw = r.uni(-3.2f, 3.2f), scale = r.chance(80) ? 1.0f : val(r, 0, 2);
    std::memset(xf, 0, sizeof xf);
    xf[0] = std::cos(yaw) * scale, xf[2] = -std::sin(yaw) * scale;
    xf[5] = scale;
    xf[8] = std::sin(yaw) * scale, xf[10] = std::cos(yaw) * scale;
    xf[12] = r.uni(-50, 50), xf[13] = r.uni(-5, 5), xf[14] = r.uni(-50, 50), xf[15] = 1;
    for (int j = 0x1c; j <= 0x1e; ++j) xf[j] = r.chance(90) ? scale : val(r, -1, 2);
    if (r.chance(3)) for (int j = 0; j < 3; ++j) xf[j] = val(r, -1, 1);
    const bool hasXf = r.chance(97);
    put(actor, 0, hasXf ? (void*)xf : nullptr);

    // motion along the facing or anywhere
    const float step = r.chance(10) ? 0.0f : r.uni(0, 0.25f);
    const float my = r.uni(-3.2f, 3.2f);
    Vec3 motion{std::sin(my) * step, r.chance(70) ? 0.0f : r.uni(-0.05f, 0.05f), std::cos(my) * step};
    if (r.chance(3)) motion = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};

    // points mostly ahead of the motion, beside its line
    const int count = r.chance(15) ? 0 : int(r.next() % 7);
    std::memset(points, 0, sizeof points);
    for (int j = 0; j < count; ++j) {
      AvoidPoint& p = points[j];
      for (size_t b = 0; b < sizeof p; ++b) reinterpret_cast<uint8_t*>(&p)[b] = uint8_t(r.next());
      const float along = r.uni(-1, 3), lateral = r.chance(20) ? r.uni(-0.05f, 0.05f) : r.uni(-2, 2);
      const float a = r.chance(80) ? my : r.uni(-3.2f, 3.2f);
      const float ox = hasXf ? xf[12] : -0x1p20f, oy = hasXf ? xf[13] : -0x1p20f, oz = hasXf ? xf[14] : -0x1p20f;
      p.pos = {ox + std::sin(a) * along + std::cos(a) * lateral, oy + r.uni(-0.3f, 0.3f),
               oz + std::cos(a) * along - std::sin(a) * lateral};
      if (r.chance(3)) p.pos = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
      p.radius = r.chance(10) ? val(r, 0, 3) : r.uni(0.1f, 2.4f);
      p.bump = r.chance(80) ? 0 : uint8_t(r.next());
    }
    const int32_t cnt = count;
    std::memcpy(list + 0x184, &cnt, 4);

    RunAvoidTuning t = gameTuning;
    float sl[2] = {gameSlow[0], gameSlow[1]};
    if (r.chance(20)) {
      t = {val(r, 0, 0.9f), val(r, 0, 1), val(r, 1, 4), val(r, 0, 8), val(r, 0, 10), val(r, 0, 4)};
      sl[0] = val(r, 0, 1), sl[1] = val(r, 0, 1);
    }
    tuning = t, slow[0] = sl[0], slow[1] = sl[1];
    if (r.chance(5)) {
      const bool ahead = r.chance(50);
      std::memset(xf, 0, sizeof xf);
      xf[0] = xf[5] = xf[10] = xf[15] = xf[0x1c] = xf[0x1d] = xf[0x1e] = 1.0f;
      xf[12] = float(int(r.next() % 64) - 32), xf[13] = float(int(r.next() % 8)), xf[14] = float(int(r.next() % 64) - 32);
      put(actor, 0, xf);
      motion = {0.0f, 0.0f, r.uni(0.01f, 0.2f)};
      std::memcpy(list + 0x184, &(const int32_t&)int32_t(1), 4);
      AvoidPoint& p = points[0];
      p.pos = {xf[12] + (ahead ? 0.0f : 0.25f), xf[13], xf[14] + 2.0f};
      p.radius = 1.0f;
      if (ahead) t.aheadMin = 1.0f;
      else t.nearDist = 0.25f, t.aheadMin = 0.4f;
      tuning = t;
    }
    const float dt = r.chance(85) ? 1.0f / 60 : val(r, -0.01f, 0.1f);
    const float target = val(r, 0, 9);

    alignas(16) RunDriver e = d;
    Vec3 me = motion, facing{0, 0, 1};
    g_bumps = 0;
    o_avoid(&e, dt, &facing, &me, target);

    Env env;
    Vec3 mp = motion;
    int32_t cntNow;
    std::memcpy(&cntNow, list + 0x184, 4);
    void* xfNow;
    std::memcpy(&xfNow, actor, 8);
    RunAvoid(d, dt, &mp, target, static_cast<const float*>(xfNow), {points, cntNow, t, {sl[0], sl[1]}}, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&mp), 12}, {reinterpret_cast<const uint8_t*>(&me), 12}, "motion", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&env.bumps), 4}, {reinterpret_cast<const uint8_t*>(&g_bumps), 4},
               "bumps", i);
    pushed += e.avoidPush.x != d.avoidPush.x || std::fabs(e.avoidPush.x) > 0.01f;
    slowed += std::fabs(me.x * me.x + me.z * me.z - motion.x * motion.x - motion.z * motion.z) > 1e-6f;
    bumped += g_bumps;
  }
  std::fprintf(stderr, "pushed %d, speed changed %d, bumps %d\n", pushed, slowed, bumped);
  return k.report();
}
