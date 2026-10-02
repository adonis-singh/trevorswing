// Oracle test of HeroStateRunLocal vf 0x98 0x1302e50, the frame's speed table (port/state/run.cpp RunInput), from
// Spider-Man2.exe. The table callees 0x1452450 / 0x10bac20, the actor transform 0x3967b0, 0x10badb0 and 0x10a7a00
// are stubs. Compares the driver, the speeds and the stub calls.
// Needs the game files. Usage: state_run_input_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/mover.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.25f, 0.38f, 0.6f, 2.0f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(3) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

enum Ev : uint8_t { eOverride = 1, eMgrTable, eXf, eFull, eCut };

alignas(16) uint8_t g_actor[0x40], g_mgr[0x40], g_cut[0x40], g_tracker[0x400], g_cache[0x300];
alignas(16) RunSpeedTable g_tbl[3];

struct Ctx {
  std::vector<uint8_t> log;
  bool override = false, mgrTable = false, full = false;
  float cut = 0;
  Mat4 xf{};
  void add(Ev e) { log.push_back(e); }
} c;

MSABI const void* s_override(void* actor) {
  if (actor != g_actor) std::abort();
  return c.add(eOverride), c.override ? &g_tbl[0] : nullptr;
}
MSABI const void* s_mgrTable(void* mgr) {
  if (mgr != g_mgr) std::abort();
  return c.add(eMgrTable), c.mgrTable ? &g_tbl[1] : nullptr;
}
MSABI Mat4* s_xf(void* actor, Mat4* out) {
  if (actor != g_actor) std::abort();
  return c.add(eXf), *out = c.xf, out;
}
MSABI bool s_full(void* mgr) {
  if (mgr != g_mgr) std::abort();
  return c.add(eFull), c.full;
}
MSABI float s_cut(void* p) {
  if (p != g_cut) std::abort();
  return c.add(eCut), c.cut;
}

struct Env : RunInputEnv {
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { std::abort(); }
  float TimeInPhase() override { std::abort(); }
  float PhaseTimerAge() override { std::abort(); }
  Mat4 ActorXform() override { return c.add(eXf), c.xf; }
  const RunSpeedTable& SpeedTable() override {
    c.add(eOverride), c.add(eMgrTable);
    return c.override ? g_tbl[0] : c.mgrTable ? g_tbl[1] : g_tbl[2];
  }
  bool WalkStickFull() override { return c.add(eFull), c.full; }
  float TrackerSprintBonus() override {
    float f;
    std::memcpy(&f, g_tracker + 0x32c, 4);
    return f;
  }
  float RunSpeedCut() override { return c.add(eCut), c.cut; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_input_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x1452450, (const void*)&s_override);
  o.exe.patch_jump(0x10bac20, (const void*)&s_mgrTable);
  o.exe.patch_jump(0x3967b0, (const void*)&s_xf);
  o.exe.patch_jump(0x10badb0, (const void*)&s_full);
  o.exe.patch_jump(0x10a7a00, (const void*)&s_cut);
  auto o_input = o.fn<MSABI void (*)(void*, RunSpeeds*, const RunSpeedTable*, float)>(0x1302e50);

  alignas(16) static mover::MoverStandard mv;
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_cache, 0xf0, g_mgr);
  put(g_cache, 0xf8, &mv);
  put(g_cache, 0x98, g_cut);
  put(g_cache, 0x250, g_tracker);
  int blendUp = 0, blendDown = 0, phase8 = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0x10, g_actor);
    put(db, 0x128, g_cache);
    d.straightBlend = r.chance(10) ? (r.chance(50) ? 1.0f : 0.0f) : val(r, -0.2f, 1.2f);
    d.straightRate = val(r, 0.1f, 0.5f);
    d.f17c = r.chance(50) ? 0 : uint8_t(r.next());
    d.phase = r.chance(30) ? 8 : uint8_t(r.next());

    for (auto& t : g_tbl)
      for (size_t j = 0x20; j < sizeof t; j += 4) {
        const float f = val(r, 0, 12);
        std::memcpy(reinterpret_cast<uint8_t*>(&t) + j, &f, 4);
      }
    if (r.chance(20)) g_tbl[0].walkStick = g_tbl[1].walkStick = g_tbl[2].walkStick = 0x1.00418ap+0f;

    for (int j = 0; j < 4; ++j)
      for (int m = 0; m < 4; ++m) (&c.xf.r[j].x)[m] = r.uni(-1, 1);
    const Vec3 fwd = unit(r);
    c.xf.r[2].x = fwd.x, c.xf.r[2].y = fwd.y, c.xf.r[2].z = fwd.z;
    std::memset(&mv, 0, sizeof mv);
    if (r.chance(15)) {
      mv.facing = fwd;
    } else if (r.chance(30)) {
      const float a = std::atan2(fwd.z, fwd.x) + (r.chance(50) ? 1 : -1) * r.uni(0.1f, 0.7f);
      mv.facing = {std::cos(a), r.uni(-1, 1), std::sin(a)};
    } else {
      mv.facing = r.chance(90) ? unit(r) : Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    }
    const float bonus = val(r, -1, 2.5f);
    std::memcpy(g_tracker + 0x32c, &bonus, 4);
    c.override = r.chance(20), c.mgrTable = r.chance(30), c.full = r.chance(20);
    c.cut = r.chance(40) ? 0.0f : val(r, -1, 6);
    const float dt = r.chance(70) ? 1.0f / 60 : val(r, 0, 0.1f);

    alignas(16) RunDriver e = d;
    RunSpeeds se, sp;
    std::memset(&se, 0xcd, sizeof se);
    std::memset(&sp, 0xcd, sizeof sp);
    c.log.clear();
    o_input(&e, &se, &g_tbl[2], dt);
    const std::vector<uint8_t> exeLog = c.log;

    c.log.clear();
    Env env;
    RunInput(d, sp, dt, mv, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&sp), sizeof sp}, {reinterpret_cast<const uint8_t*>(&se), sizeof se},
               "speeds", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    blendUp += e.straightRate != 0.25f;
    blendDown += e.straightRate == 0.25f;
    phase8 += d.phase == 8;
  }
  std::fprintf(stderr, "blend up %d, down %d, phase 8 %d\n", blendUp, blendDown, phase8);
  return k.report();
}
