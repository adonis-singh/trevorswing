// Oracle test of HeroStateRunLocal's gait and target speed 0x1307780 (port/state/run.cpp RunSpeed) from
// Spider-Man2.exe, with State_TimeInPhase 0x3673d20 and the phase timer age 0x3676890 patched to stubs, on random
// drivers (phase, stick, gait and its timers, hold flags, input mode, sprint, forced gait), speed tables, dt and the
// global stick minimum 0x99c1820. Compares the returned speed and the whole driver after the call.
// Needs the game files. Usage: state_run_speed_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.3f, 0.25f, 0.15f, 0.02f, 0.03f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(8) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

struct Ctx {
  float timeInPhase = 0, age = 0;
  const void* drv = nullptr;
  int tip = 0, ages = 0;
} c;

MSABI float s_time_in_phase(const void* drv, uint32_t idx) {
  if (drv != c.drv || idx != 0) std::abort();
  c.tip++;
  return c.timeInPhase;
}

MSABI float s_age(const void* timer) {
  if (timer != static_cast<const uint8_t*>(c.drv) + 0x144) std::abort();
  c.ages++;
  return c.age;
}

struct Env : RunStateEnv {
  int tip = 0, ages = 0;
  float TimeInPhase() override { return tip++, c.timeInPhase; }
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { std::abort(); }
  Mat4 ActorXform() override { std::abort(); }
  float PhaseTimerAge() override { return ages++, c.age; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_speed_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x3673d20, (const void*)&s_time_in_phase);
  o.exe.patch_jump(0x3676890, (const void*)&s_age);
  auto o_speed = o.fn<MSABI float (*)(void*, float, const RunSpeeds*)>(0x1307780);
  float& stickMin = o.exe.ref<float>(0x99c1820);
  static const uint8_t phases[] = {0, 1, 2, 3, 4, 5, 6, 9};
  static const int32_t gaits[] = {-1, kGaitWalk, kGaitRun, kGaitSprint, 0, 5, 0x1a};

  std::map<int32_t, int> outGait;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    d.phase = r.chance(90) ? phases[r.next() % 8] : uint8_t(r.next());
    d.stick = val(r, -0.2f, 1.2f);
    d.startFade = val(r, -0.1f, 0.3f);
    d.walkTime = val(r, -0.1f, 0.6f);
    d.slowTime = val(r, -0.1f, 0.6f);
    d.gait = r.chance(95) ? gaits[r.next() % 7] : int32_t(r.next());
    d.gaitHold = r.chance(20) ? uint8_t(1 + r.next() % 255) : 0;
    d.phase5Hold = val(r, -0.5f, 1.5f);
    d.slowStop = r.chance(50) ? 0 : uint8_t(r.next());
    d.quickStart = r.chance(70) ? 0 : uint8_t(r.next());
    d.reverseTime = r.chance(70) ? 0.0f : val(r, -0.1f, 0.5f);
    d.inputMode = r.chance(95) ? int32_t(r.next() % 7) : int32_t(r.next());
    d.runHeld = r.chance(50) ? 0 : uint8_t(r.next());
    d.sprint = r.chance(60) ? 0 : uint8_t(r.next());
    d.forcedTime = r.chance(60) ? 0.0f : val(r, -1, 2);
    d.forcedGait = r.chance(90) ? gaits[r.next() % 7] : int32_t(r.next());
    d.forcedSprint = val(r, -0.5f, 1.5f);
    RunSpeeds s;
    s.walkMin = val(r, 0, 2), s.walkMax = val(r, 1, 3), s.runMin = val(r, 2, 4), s.runMax = val(r, 3, 6);
    s.sprintMin = val(r, 5, 7), s.sprintMax = val(r, 6, 9);
    s.walkStick = r.chance(10) ? (r.chance(50) ? 1.0f : 0.0f) : val(r, 0, 1);
    const float dt = r.chance(80) ? 1.0f / 60 : val(r, 0, 0.1f);
    const float sm = r.chance(80) ? 0.02f : val(r, -0.1f, 0.5f);
    c.timeInPhase = val(r, -0.5f, 2);
    c.age = val(r, -0.1f, 0.4f);

    alignas(16) RunDriver e = d;
    c.drv = &e;
    c.tip = c.ages = 0;
    stickMin = sm;
    const float want = o_speed(&e, dt, &s);
    Env env;
    const float got = RunSpeed(d, dt, s, sm, env);
    k.eq_u32(__builtin_bit_cast(uint32_t, got), __builtin_bit_cast(uint32_t, want), "speed", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_u32(env.tip, c.tip, "TimeInPhase calls", i);
    k.eq_u32(env.ages, c.ages, "phase timer age calls", i);
    outGait[e.gait == kGaitWalk || e.gait == kGaitRun || e.gait == kGaitSprint ? e.gait : 0]++;
  }
  for (auto& [g, m] : outGait) std::fprintf(stderr, "gait %#x: %d\n", g, m);
  return k.report();
}
