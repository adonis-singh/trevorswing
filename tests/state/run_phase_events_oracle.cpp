// Oracle test of HeroStateRunLocal vf 0x140 0x13055c0 and its tail 0x1307f40, the start / stop event times
// (port/state/run.cpp RunPhaseEvents), from Spider-Man2.exe. The event queries 0x3256a00 / 0x3256ed0, State_TimeInPhase,
// the clip lookup (Handle_Get, 0x28b6720), the event track (0x32566c0, 0x32577b0), 0x3256dd0 and the
// AllowIdleTransitionEvent object (ctor 0x20dd3e0, reset vf 0x50, payload decode 0x309fe10 / 0x30a38f0, dtors) are
// stubs. Compares the driver and the stub calls.
// Needs the game files. Usage: state_run_phase_events_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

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
  static const float k[] = {0.0f,   -0.0f,          1.0f,     -1.0f,      -0.0001f, -0x1.a36e2cp-14f, -0x1.a36e30p-14f,
                            0.2f,   0x1.99999cp-3f, 1e30f,    INFINITY,   -INFINITY, NAN,             -NAN};
  return r.chance(8) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

enum Ev : uint8_t { eTimes = 1, eTip, eTime, eClip, eTrack, eCfg };

constexpr uint32_t kHashes[4] = {0x3889fb34, 0x54638a5f, 0xdaec0b0d, 0xdaa19778};

struct Pay {
  int32_t value;
  uint8_t flag;
};

struct Ctx {
  std::vector<uint8_t> log;
  uint32_t n = 0;
  float times[4]{}, tip = 0, t[4]{};
  bool clip = false, track = false, cfg = false;
  bool pay[2]{};
  Pay p[2]{};
  float cfgTime = 0;
  int clipHits = 0;
  void add(Ev e, uint32_t v = 0) {
    log.push_back(e);
    const auto* q = reinterpret_cast<const uint8_t*>(&v);
    log.insert(log.end(), q, q + 4);
  }
} c;

alignas(16) uint8_t g_actor[0x40], g_drvCache[0x100], g_graph[0x100], g_clip[0x500], g_pay[2][0x20];
alignas(16) uint64_t g_trackRec[2], g_cfgRec[2];
void* g_evVt[0x10];
uint64_t g_base = 0;

MSABI uint32_t s_times(void* actor, uint32_t hash, float* out, uint32_t max, uint32_t zero) {
  if (actor != g_actor || hash != 0x3bff28c9 || max != 4 || zero != 0) std::abort();
  c.add(eTimes);
  std::memcpy(out, c.times, sizeof c.times);
  return c.n;
}
MSABI float s_tip(void*, uint32_t idx) {
  if (idx != 0) std::abort();
  return c.add(eTip), c.tip;
}
MSABI float s_time(void* actor, uint32_t hash, uint32_t zero) {
  if (actor != g_actor || zero != 0) std::abort();
  for (int i = 0; i < 4; ++i)
    if (hash == kHashes[i]) return c.add(eTime, hash), c.t[i];
  std::abort();
}
MSABI uint32_t* s_handleGet(void* h, uint32_t* out, uint32_t) {
  if (h != g_graph + 0x70) std::abort();
  return *out = 0x1234, out;
}
MSABI void* s_lookup(void* cls, uint32_t h) {
  if (uint64_t(cls) != g_base + 0xba9da60 || h != 0x1234) std::abort();
  c.add(eClip);
  if (!c.clip) return nullptr;
  return ++c.clipHits, (void*)g_clip;
}
MSABI void s_iterInit(void*, void* actor, void* clip, const float* dur) {
  if (actor != g_actor || clip != g_clip) std::abort();
  float a, b;
  std::memcpy(&a, g_clip + 0x400, 4), std::memcpy(&b, g_clip + 0x3f4, 4);
  const float want = a * b;
  if (std::memcmp(dur, &want, 4)) std::abort();
}
MSABI void* s_track(void*, uint32_t hash, float from, float) {
  if (hash != 0x372bbe14 || from != 0.0f) std::abort();
  return c.add(eTrack), c.track ? (void*)g_trackRec : nullptr;
}
MSABI void* s_cfg(void* actor, void* clip, uint32_t hash) {
  if (actor != g_actor || clip != g_clip || hash != 0x372bbe14) std::abort();
  return c.add(eCfg), c.cfg ? (void*)g_cfgRec : nullptr;
}
MSABI void s_evReset(uint8_t* ev) {
  std::memset(ev + 0x138, 0, 0x10);
  ev[0x148] = 1, ev[0x149] = 0;
}
MSABI uint64_t s_ret0(void*) { return 0; }
MSABI void* s_evCtor(uint8_t* ev) {
  void* vt = g_evVt;
  std::memcpy(ev, &vt, 8);
  std::memset(ev + 0x138, 0xab, 0x20);
  return ev;
}
MSABI void s_bufInit(uint8_t* buf, const void* payload, uint64_t, uint64_t) { std::memcpy(buf, &payload, 8); }
MSABI void s_decode(uint8_t* ev, const uint8_t* buf, uint64_t, uint64_t) {
  const uint8_t* payload;
  std::memcpy(&payload, buf, 8);
  std::memcpy(ev + 0x144, payload, 4);
  ev[0x148] = payload[4];
}
MSABI void s_noop(void*) {}

struct Env : RunPhaseEventsEnv {
  Vec3 MoverVelocity() override { std::abort(); }
  float TimeInState() override { std::abort(); }
  Mat4 ActorXform() override { std::abort(); }
  float TimeInPhase() override { return c.add(eTip), c.tip; }
  float PhaseTimerAge() override { std::abort(); }
  uint32_t EventTimes(uint32_t hash, float* out, uint32_t max) override {
    if (hash != 0x3bff28c9 || max != 4) std::abort();
    c.add(eTimes);
    std::memcpy(out, c.times, sizeof c.times);
    return c.n;
  }
  float EventTime(uint32_t hash) override {
    for (int i = 0; i < 4; ++i)
      if (hash == kHashes[i]) return c.add(eTime, hash), c.t[i];
    std::abort();
  }
  RunIdleEvents AllowIdleEvents() override {
    c.add(eClip);
    if (!c.clip) return {};
    c.add(eTrack), c.add(eCfg);
    const auto ev = [](int k) { return c.pay[k] ? RunIdleEvent{c.p[k].value, c.p[k].flag} : RunIdleEvent{0, 1}; };
    return {c.track, ev(0), c.cfg, c.cfgTime, ev(1)};
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_phase_events_oracle"};
  Rng r(1);
  g_base = o.exe.base;

  o.exe.patch_jump(0x3256a00, (const void*)&s_times);
  o.exe.patch_jump(0x3673d20, (const void*)&s_tip);
  o.exe.patch_jump(0x3256ed0, (const void*)&s_time);
  o.exe.patch_jump(0x28d2480, (const void*)&s_handleGet);
  o.exe.patch_jump(0x28b6720, (const void*)&s_lookup);
  o.exe.patch_jump(0x32566c0, (const void*)&s_iterInit);
  o.exe.patch_jump(0x32577b0, (const void*)&s_track);
  o.exe.patch_jump(0x3256dd0, (const void*)&s_cfg);
  o.exe.patch_jump(0x20dd3e0, (const void*)&s_evCtor);
  o.exe.patch_jump(0x309fe10, (const void*)&s_bufInit);
  o.exe.patch_jump(0x30a38f0, (const void*)&s_decode);
  o.exe.patch_jump(0x20ecc70, (const void*)&s_noop);
  o.exe.patch_jump(0x20df430, (const void*)&s_noop);
  for (auto& p : g_evVt) p = (void*)&std::abort;
  g_evVt[0x38 / 8] = (void*)&s_ret0;
  g_evVt[0x48 / 8] = (void*)&s_ret0;
  g_evVt[0x50 / 8] = (void*)&s_evReset;
  auto o_events = o.fn<MSABI void (*)(void*)>(0x13055c0);

  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(g_drvCache, 0x50, g_graph);
  int reset = 0, early = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0x10, g_actor);
    put(db, 0x128, g_drvCache);
    d.phase = r.chance(85) ? uint8_t(2 + r.next() % 5) : uint8_t(r.next());
    d.quickStart = r.chance(20) ? uint8_t(1 + r.next() % 255) : 0;
    for (float* f : {&d.phaseEventTime, &d.startRootEnd, &d.startTurnEnd, &d.f204, &d.phase5Hold, &d.f21c})
      *f = r.chance(50) ? -1.0f : val(r, -0.5f, 2);

    c.n = uint32_t(r.next() % 5);
    float t0 = r.uni(-0.2f, 0.5f);
    for (float& f : c.times) f = r.chance(90) ? (t0 += r.uni(0, 0.6f)) : val(r, -1, 2);
    c.tip = r.chance(10) ? c.times[r.next() % 4] : val(r, -0.2f, 2.5f);
    for (float& f : c.t) f = val(r, -0.3f, 1.5f);
    c.clip = r.chance(60), c.track = r.chance(50), c.cfg = r.chance(50);
    c.pay[0] = r.chance(60), c.pay[1] = r.chance(60);
    for (auto& p : c.p) p = {int32_t(r.next()), r.chance(50) ? uint8_t(r.next() & 1) : uint8_t(r.next())};
    c.cfgTime = val(r, -0.5f, 1.5f);
    for (int j = 0; j < 2; ++j) {
      std::memcpy(g_pay[j] + 8, &c.p[j].value, 4);
      g_pay[j][12] = c.p[j].flag;
    }
    g_trackRec[0] = c.pay[0] ? uint64_t(g_pay[0]) | 1 : uint64_t(g_pay[0]);
    g_cfgRec[0] = c.pay[1] ? uint64_t(g_pay[1]) | 1 : uint64_t(g_pay[1]);
    std::memcpy(&g_cfgRec[1], &c.cfgTime, 4);
    const float clipRate = val(r, 0, 2), clipLen = val(r, 0, 3);
    std::memcpy(g_clip + 0x400, &clipRate, 4), std::memcpy(g_clip + 0x3f4, &clipLen, 4);

    const bool wasQuick = d.quickStart && uint8_t(d.phase - 2) <= 4;
    alignas(16) RunDriver e = d;
    c.log.clear();
    o_events(&e);
    const std::vector<uint8_t> exeLog = c.log;

    c.log.clear();
    Env env;
    RunPhaseEvents(d, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    reset += wasQuick;
    early += uint8_t(d.phase - 2) > 4;
  }
  std::fprintf(stderr, "clip lookups %d, quick-start resets %d, other phases %d\n", c.clipHits, reset, early);
  return k.report();
}
