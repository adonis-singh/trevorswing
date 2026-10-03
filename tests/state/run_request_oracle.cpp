// Oracle test of HeroTransitionManager +0x70 TransitionRun 0x1103340 (port/state/run_request.cpp) on random
// arguments, TM fields and callee answers. The original runs from Spider-Man2.exe with the HeroStateRun data
// constructor 0x1301d00 (on TransitionData_InitBase 0x3674cd0) and 0x1302190 real; the component lookup 0x29bea20,
// the stick gate 0x144ec00, the graph tag 0x28cc260, the packed direction 0x13020c0 (its frame 0x28a8970) and the state request [tm+0x50]
// vf+0x50 are logging stubs. Compares the result, the call logs and the request's Run fields.
// Needs the game files. Usage: state_run_request_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_run_request.h"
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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 0.02f, 0.0200001f, 1.0f, -1.0f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 10];
}

enum Call : uint32_t { kStopTarget, kStick, kGraphTag, kForcedDir, kRequest };

constexpr float kStickMin = 0.02f;
const Vec3 kDir{0.25f, -0.5f, 0.75f};

struct Ctx {
  std::vector<uint8_t> log[2];
  bool hasStop, stick, hasGraph, reqOk, force;
  int32_t stopAnim;
  uint32_t graphTag;
  const void* ssmVt[0x10] = {};
  alignas(16) uint8_t actor[0x100] = {}, cache[0x300] = {}, ssm[0x10] = {}, mover[0x500] = {}, comp[0x60] = {},
                      graph[0x10] = {};
  RunEnterData got{};
} c;

template <class T>
void val(int who, T v) {
  const auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

// The request's Run fields as the exe writes them (tests/state/run_test.cpp enter_data); dir from 0x13020c0's stub.
void logRequest(int who, const RunEnterData& e) {
  val(who, kRequest), val(who, e.startClip), val(who, e.clip2a8), val(who, e.turnClip), val(who, e.idleAnim);
  val(who, e.forcedTime), val(who, e.forcedGait), val(who, e.forcedSprint), val(who, e.timer), val(who, e.gaitIndex);
  val(who, e.flags), val(who, e.dir);
}

// ---- the original's callees ----
MSABI void* s_component(void* list, const void* cls) {
  need(list == c.actor + 0x58);
  val(1, kStopTarget), val(1, uint32_t(uint64_t(cls) - uint64_t(ts::Oracle::get().exe.base)));
  return c.hasStop ? c.comp : nullptr;
}
MSABI bool s_stick(void* actor, const Vec3* stick) {
  need(actor == c.actor);
  return val(1, kStick), val(1, *stick), c.stick;
}
MSABI uint32_t s_graphTag(void* g, uint32_t hash) {
  need(g == c.graph);
  return val(1, kGraphTag), val(1, hash), c.graphTag;
}
MSABI void s_forcedDir(uint8_t* block, const float*, void*) {
  val(1, kForcedDir);
  block[0x43] = 0x5a;
  block[0x44] = 0xa5;
}
MSABI void* s_frame(void*) { return nullptr; }
MSABI bool s_request(void* ssm, const void* cls, const uint8_t* b) {
  need(ssm == c.ssm && uint64_t(cls) - uint64_t(ts::Oracle::get().exe.base) == kRunClass);
  const auto ld = [&](auto& v, int off) { std::memcpy(&v, b + off, sizeof v); };
  RunEnterData e{};
  ld(e.startClip, 0x23), ld(e.clip2a8, 0x27), ld(e.turnClip, 0x2b), ld(e.idleAnim, 0x2f), ld(e.forcedTime, 0x33);
  ld(e.forcedGait, 0x37), ld(e.forcedSprint, 0x3b), ld(e.timer, 0x3f), ld(e.gaitIndex, 0x45), ld(e.flags, 0x46);
  if (!c.force) e.forcedSprint = 0.0f;  // +0x3b..+0x3e not written by 0x1301d00
  uint16_t packed;
  ld(packed, 0x43);
  e.dir = packed == 0xa55a ? kDir : Vec3{0, 0, 0};
  logRequest(1, e);
  return c.reqOk;
}

// ---- the port's env ----
struct Port final : TransitionRunEnv {
  bool MoverHeld() override { return c.mover[0x45c] == 1; }
  const int32_t* StopTarget() override {
    val(0, kStopTarget), val(0, uint32_t(0xb1f8210));
    return c.hasStop ? &c.stopAnim : nullptr;
  }
  bool StickGate(const Vec3& stick) override { return val(0, kStick), val(0, stick), c.stick; }
  bool HasGraph() override { return c.hasGraph; }
  uint32_t GraphTag(uint32_t hash) override { return val(0, kGraphTag), val(0, hash), c.graphTag; }
  Vec3 ForcedDir() override { return val(0, kForcedDir), kDir; }
  bool Request(const RunEnterData& d) override { return logRequest(0, d), c.reqOk; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_run_request_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bea20, (const void*)&s_component}, {0x144ec00, (const void*)&s_stick},
      {0x28cc260, (const void*)&s_graphTag},  {0x13020c0, (const void*)&s_forcedDir},
      {0x28a8970, (const void*)&s_frame},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssmVt);
  using Fn = MSABI bool (*)(TransitionManager*, int32_t, uint8_t, uint8_t, uint8_t, uint32_t, uint32_t, uint32_t,
                            float, uint8_t, int32_t, float);
  auto orig = o.fn<Fn>(0x1103340);
  o.exe.ref<uint32_t>(0xb24880c) = 0x1234;
  auto* tm = new TransitionManager{};
  Port port;
  int results = 0;
  for (int i = 0; i < n; ++i) {
    std::memset(static_cast<void*>(tm), 0, sizeof *tm);
    TmSet<uint64_t>(*tm, 0x10, uint64_t(c.actor));
    TmSet<uint64_t>(*tm, 0x50, uint64_t(c.ssm));
    TmSet<uint64_t>(*tm, 0x658, uint64_t(c.cache));
    put64(c.cache + 0xf8, c.mover);
    c.hasGraph = r.chance(70);
    put64(c.cache + 0x50, c.hasGraph ? c.graph : nullptr);
    put64(c.actor, nullptr);
    c.mover[0x45c] = r.chance(5) ? 1 : uint8_t(r.next() % 3 == 0 ? 2 : 0);
    tm->f7c0 = r.chance(80) ? 0 : int32_t(r.next());
    tm->f7d4 = r.chance(20) ? ext(r) : r.uni(0.0f, 1.0f);
    TmSet<Vec3>(*tm, 0x760, Vec3{r.uni(-1, 1), 0.0f, r.uni(-1, 1)});
    c.hasStop = r.chance(20);
    c.stopAnim = r.chance(50) ? 0 : int32_t(r.next());
    std::memcpy(c.comp + 0x58, &c.stopAnim, 4);
    c.stick = r.chance(70), c.reqOk = r.chance(80);
    c.graphTag = r.chance(50) ? 0xdbbbceafu : uint32_t(r.next());

    TransitionRunArgs a{};
    a.mode = r.chance(90) ? int32_t(r.next() % 8) : int32_t(r.next());
    a.force = r.chance(30), a.a4 = r.chance(50), a.a5 = r.chance(50), a.a10 = r.chance(50);
    a.startClip = uint32_t(r.next()), a.clip2a8 = uint32_t(r.next()), a.turnClip = uint32_t(r.next());
    a.timer = r.chance(50) ? 0.0f : r.chance(20) ? ext(r) : r.uni(-1.0f, 2.0f);
    a.forcedGait = r.chance(50) ? -1 : int32_t(r.next());
    a.forcedSprint = r.uni(-1.0f, 2.0f);
    c.force = a.force;

    for (auto& l : c.log) l.clear();
    const bool want = orig(tm, a.mode, a.force, a.a4, a.a5, a.startClip, a.clip2a8, a.turnClip, a.timer, a.a10,
                           a.forcedGait, a.forcedSprint);
    const bool got = TransitionRun(a, *tm, kStickMin, port);
    k.eq_u32(got, want, "0x1103340 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1103340 calls", i);
    results += want;
  }
  std::fprintf(stderr, "%d cases, %d requested\n", n, results);
  return k.report();
}
