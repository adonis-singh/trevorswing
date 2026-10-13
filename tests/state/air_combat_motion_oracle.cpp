// Oracle test of AirCombatMotion (port/state/air_combat_motion.cpp): Spider-Man2.exe's 0xfaa440 (a curve's step), 0xfaacb0 (the frame), 0xfaa380
// (the rate by the mover's height), 0xfaa7b0 (the end phase's step), 0xfaa920, 0xfaac60, 0xfaac80, 0xfaaca0, 0xfaa950 and the two config readers
// 0xfaaa00 / 0xfaa960 beside the ports, each on a random component image.
//  - Values: random floats, a grid of quarters (so that a step lands exactly on its stop, a delay equals dt and the timer equals hold + blend),
//    0, -0, 1e30 (no stop), a NaN; a stop one float above and below the value it is compared with.
//  - The engine callees are stubs answering from the case, the same answers for both sides: 0x29bd7b0 (the owner, the character component and
//    the mover by the handle's address), 0x342a180 (paused), 0x3eeea0 (no downward step), 0x29ba570 (the component removed). The order of the
//    owner / paused / character / removed calls is compared. LinearStep 0x424bc0 runs in the exe.
//  - The update and 0xfaa380 read the mover's height without a test for the mover (0xfaae62, 0xfaa3bd): the stub always has one there.
//  - Hand mutants that cannot be told apart, by the arithmetic: the acceleration's `to >= stop` as `>` (the mean with the old value is stored, and
//    the two differ only in a zero's sign; the speed's is told apart by a stop at the other zero), curve B's and A's steps added in the other order (the sum is the same), the
//    no downward step as max(step, 0) alone (the exe's min with |step| changes nothing), the rate ramp at a timer of exactly 0 (the timer is
//    never 0 there: it was below 0 or has dt added).
//  - Not covered: vf0 0xfaa1b0 and 0xfaa600's params for the target (AirCombatMotionInit, AirCombatMotionParamsForTarget).
// Needs the game files. Usage: state_air_combat_motion_oracle [cases] [seed]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/air_combat_motion.h"
#include "oracle.h"

using namespace msm2;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  float range(float lo, float hi) { return lo + (hi - lo) * (float(next() >> 40) * (1.0f / 16777216.0f)); }
};
const float kNone = 1e30f;
float Get(const uint8_t* p) {
  float v;
  std::memcpy(&v, p, 4);
  return v;
}
void Put(uint8_t* p, float v) { std::memcpy(p, &v, 4); }
uint32_t Bits(float v) {
  uint32_t b;
  std::memcpy(&b, &v, 4);
  return b;
}
float Near(Rng& r, float v) { return std::nextafter(v, r.chance(50) ? INFINITY : -INFINITY); }
float Grid(Rng& r) { return 0.25f * float(int(r.next() % 33) - 16); }
float Value(Rng& r, bool grid) {
  if (grid) return r.chance(90) ? Grid(r) : r.chance(50) ? kNone : 0.0f;
  const int k = int(r.next() % 100);
  if (k < 60) return r.range(-8.0f, 8.0f);
  if (k < 80) return Grid(r);
  if (k < 86) return 0.0f;
  if (k < 92) return kNone;
  if (k < 94) return std::nanf("");
  if (k < 96) return -0.0f;
  return r.range(-1000.0f, 1000.0f);
}
float Dt(Rng& r, bool grid) {
  if (grid) return 0.25f * float(r.next() % 5);
  const int k = int(r.next() % 100);
  if (k < 70) return r.range(0.001f, 0.05f);
  if (k < 85) return 0.25f * float(r.next() % 5);
  if (k < 90) return 0.0f;
  if (k < 94) return r.range(-0.05f, 0.0f);
  if (k < 96) return std::nanf("");
  return r.range(0.0f, 1.0f);
}
// A curve (0x24 bytes): every float a value; the stops often none, at the value they are compared with or one float beside it; the delay often
// 0, dt or one float beside dt.
void Curve(Rng& r, uint8_t* c, float dt, bool grid) {
  for (int at = 0; at < 0x20; at += 4) Put(c + at, Value(r, grid));
  const uint32_t pad = uint32_t(r.next());
  std::memcpy(c + 0x20, &pad, 4);
  c[0x20] = r.chance(88);
  c[0x21] = r.chance(8);
  int k = int(r.next() % 100);
  if (k < 35) Put(c + 0xc, 0.0f);
  else if (k < 55) Put(c + 0xc, dt);
  else if (k < 65) Put(c + 0xc, Near(r, dt));
  const float a = Get(c), to = dt * Get(c + 4) + a;
  k = int(r.next() % 100);
  if (k < 30) Put(c + 8, kNone);
  else if (k < 40) Put(c + 8, a);
  else if (k < 48) Put(c + 8, Near(r, a));
  else if (k < 58) Put(c + 8, to);
  else if (k < 66) Put(c + 8, Near(r, to));
  const float v = Get(c + 0x10);
  k = int(r.next() % 100);
  if (k < 30) Put(c + 0x14, kNone);
  else if (k < 40) Put(c + 0x14, v);
  else if (k < 48) Put(c + 0x14, Near(r, v));
  if (r.chance(12)) {  // the acceleration still delayed, so the speed's step is known here: its stop there, one float beside, or at the other zero
    Put(c + 0xc, std::fabs(dt) + 1.0f);
    const float tv = dt * a + v;
    Put(c + 0x14, r.chance(35) ? Near(r, tv) : tv == 0.0f && r.chance(60) ? -tv : tv);
  }
}

struct Case {
  uint8_t* cur = nullptr;  // the image the exe runs on
  bool ownerAlive = false, paused = false, hasChar = false, noDown = false, hasMover = false, moverAlways = false;
  uint32_t nodeType = 0;
  alignas(16) uint8_t mover[0x700] = {};
  uint8_t dummy[16] = {};
  char log[2][32];
  int n[2] = {0, 0};
  void note(int who, char what) {
    if (n[who] < 31) log[who][n[who]++] = what;
  }
} c;

MSABI uint8_t* s_handle(const uint8_t* h) {  // 0x29bd7b0
  if (h == c.cur + 0x4c) return c.note(1, 'O'), c.ownerAlive ? c.dummy : nullptr;
  if (h == c.cur + 0xe8) return c.note(1, 'N'), c.hasChar ? c.dummy : nullptr;
  if (h == c.cur + 0xec) return c.moverAlways || c.hasMover ? c.mover : nullptr;
  std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
}
MSABI uint8_t s_paused(const uint8_t* actor) {  // 0x342a180
  uint64_t want;
  std::memcpy(&want, c.cur + 0x10, 8);
  if (reinterpret_cast<uint64_t>(actor) != want) std::fprintf(stderr, "0x342a180 of another actor\n"), std::abort();
  return c.note(1, 'P'), c.paused;
}
MSABI uint8_t s_noDown(const uint8_t*) { return c.noDown; }  // 0x3eeea0
MSABI void s_remove(uint8_t* comp, uint32_t zero) {          // 0x29ba570
  if (comp != c.cur || zero) std::fprintf(stderr, "0x29ba570 of something else\n"), std::abort();
  c.note(1, 'R');
}
MSABI uint32_t s_nodeType(const uint8_t*) { return c.nodeType; }  // a config node's vf1

struct Port final : AirCombatMotionEnv {
  bool OwnerAlive() override { return c.note(0, 'O'), c.ownerAlive; }
  bool ActorPaused() override { return c.note(0, 'P'), c.paused; }
  bool NoDown() override { return c.note(0, 'N'), c.hasChar && c.noDown; }
  bool HasMover() override { return c.hasMover; }
  float MoverHeight() override { return Get(c.mover + 0x6e0); }
  void Remove() override { c.note(0, 'R'); }
};
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  Rng r(argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 71);
  ts::Oracle& o = ts::Oracle::get();
  ts::Checker k{"state_air_combat_motion_oracle"};
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x342a180, (const void*)&s_paused);
  o.exe.patch_jump(0x3eeea0, (const void*)&s_noDown);
  o.exe.patch_jump(0x29ba570, (const void*)&s_remove);
  auto o_curve = o.fn<MSABI float (*)(uint8_t*, uint8_t*, float)>(0xfaa440);
  auto o_update = o.fn<MSABI void (*)(uint8_t*, float)>(0xfaacb0);
  auto o_rate = o.fn<MSABI float (*)(uint8_t*, float)>(0xfaa380);
  auto o_endStep = o.fn<MSABI uint8_t (*)(const uint8_t*, float*, float, float, float)>(0xfaa7b0);
  auto o_holdLeft = o.fn<MSABI float (*)(const uint8_t*)>(0xfaa920);
  auto o_endBegin = o.fn<MSABI void (*)(uint8_t*, uint32_t)>(0xfaac60);
  auto o_end = o.fn<MSABI void (*)(uint8_t*)>(0xfaac80);
  auto o_releaseB = o.fn<MSABI void (*)(uint8_t*)>(0xfaaca0);
  auto o_step = o.fn<MSABI uint8_t (*)(const uint8_t*, float*)>(0xfaa950);
  auto o_curveNode = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0xfaaa00);
  auto o_rampNode = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0xfaa960);
  const void* vtable[2] = {nullptr, (const void*)&s_nodeType};
  Port port;
  long removed = 0, pausedOrNoDt = 0, ended = 0, ran = 0, noDown = 0, ramped = 0, stopA = 0, stopV = 0, delayed = 0, endBlend = 0, endHold = 0, endNone = 0;
  long atSum = 0;
  for (long i = 0; i < n; ++i) {
    const bool grid = r.chance(25);
    const float dt = Dt(r, grid);
    alignas(16) uint8_t c0[0xf0], cO[0xf0], cP[0xf0];
    for (size_t at = 0; at < sizeof c0; at += 8) {
      const uint64_t v = r.next();
      std::memcpy(c0 + at, &v, 8);
    }
    Curve(r, c0 + 0x50, dt, grid), Curve(r, c0 + 0x74, dt, grid), Curve(r, c0 + 0x98, dt, grid);
    Put(c0 + 0xbc, Value(r, grid)), Put(c0 + 0xc0, r.chance(60) ? r.range(0.1f, 6.0f) : Value(r, grid));
    c0[0xc4] = r.chance(60);
    Put(c0 + 0xc8, r.chance(30) ? Grid(r) : Value(r, grid));
    c0[0xcc] = r.chance(60);
    Put(c0 + 0xd0, r.chance(70) ? std::fabs(Value(r, true)) : Value(r, grid));
    Put(c0 + 0xd4, r.chance(70) ? std::fabs(Value(r, true)) : Value(r, grid));
    Put(c0 + 0xd8, Value(r, grid)), Put(c0 + 0xdc, Value(r, grid));
    Put(c0 + 0xe0, r.chance(45) ? -1.0f : r.chance(60) ? std::fabs(Value(r, true)) : Value(r, grid));
    if (r.chance(6)) Put(c0 + 0xd0, Near(r, Get(c0 + 0xe0)));   // the hold one float beside the timer
    if (r.chance(6)) Put(c0 + 0xd4, Near(r, Get(c0 + 0xd0) + 1e-4f));  // the blend one float beside the hold + 1e-4
    c0[0xe4] = r.chance(55);
    c0[0xe5] = r.chance(6);
    c.ownerAlive = r.chance(88), c.paused = r.chance(6), c.hasChar = r.chance(60), c.noDown = r.chance(50), c.hasMover = r.chance(70);
    Put(c.mover + 0x6e0, r.chance(70) ? r.range(0.0f, 6.0f) : Value(r, grid));

    const auto begin = [&](bool moverAlways) {
      std::memcpy(cO, c0, sizeof c0), std::memcpy(cP, c0, sizeof c0);
      c.cur = cO, c.n[0] = c.n[1] = 0, c.moverAlways = moverAlways;
    };
    const auto same = [&](const char* what) {
      k.eq_bytes({cP, sizeof cP}, {cO, sizeof cO}, what, uint64_t(i));
      k.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[0]), size_t(c.n[0])}, {reinterpret_cast<const uint8_t*>(c.log[1]), size_t(c.n[1])}, what, uint64_t(i));
    };

    // 0xfaa440 on curve A
    begin(true);
    {
      const float want = o_curve(cO, cO + 0x50, dt), got = AirCombatCurveStep(cP + 0x50, dt);
      k.eq_u32(Bits(got), Bits(want), "0xfaa440 step", uint64_t(i)), same("0xfaa440 curve");
      if (c0[0x70] && !c0[0x71]) {
        delayed += Get(cO + 0x5c) != 0.0f;
        stopA += Get(c0 + 0x58) != kNone && Get(cO + 0x50) == (Get(c0 + 0x58) + Get(c0 + 0x50)) * 0.5f;
        stopV += Get(c0 + 0x64) != kNone && Get(cO + 0x60) == Get(c0 + 0x64);
      }
    }
    // 0xfaacb0
    begin(true);
    o_update(cO, dt), AirCombatMotionUpdate(cP, dt, port);
    same("0xfaacb0 update");
    {
      const bool gone = c.n[1] && c.log[1][c.n[1] - 1] == 'R';
      const bool noDt = !gone && (c.paused || !(dt > 0.0f));
      removed += gone, pausedOrNoDt += noDt, ran += !gone && !noDt;
      if (!gone && !noDt) {
        ended += Get(c0 + 0xe0) >= 0.0f;
        noDown += c.hasChar && c.noDown;
        ramped += Get(cO + 0xdc) != 1.0f;
      }
      atSum += Get(c0 + 0xe0) >= 0.0f && Get(c0 + 0xe0) + dt == Get(c0 + 0xd4) + Get(c0 + 0xd0);
    }
    // 0xfaa380
    begin(true);
    {
      const float x = Value(r, grid);
      const float want = o_rate(cO, x), got = AirCombatMotionRate(cP, x, port);
      k.eq_u32(Bits(got), Bits(want), "0xfaa380 result", uint64_t(i)), same("0xfaa380 component");
    }
    // 0xfaa7b0
    begin(false);
    {
      const float gravity = Value(r, grid), speed = Value(r, grid);
      float want = 12345.0f, got = 12345.0f;
      const bool okO = o_endStep(cO, &want, gravity, speed, dt) != 0, okP = AirCombatMotionEndStep(cP, &got, gravity, speed, dt, port);
      k.eq_u32(okP, okO, "0xfaa7b0 result", uint64_t(i)), k.eq_u32(Bits(got), Bits(want), "0xfaa7b0 step", uint64_t(i)), same("0xfaa7b0 component");
      !okO ? ++endNone : Get(c0 + 0xe0) > Get(c0 + 0xd0) ? ++endBlend : ++endHold;
    }
    // the small ones
    begin(false);
    k.eq_u32(Bits(AirCombatMotionHoldLeft(cP)), Bits(o_holdLeft(cO)), "0xfaa920", uint64_t(i));
    {
      const uint32_t owner = uint32_t(r.next());
      o_endBegin(cO, owner), AirCombatMotionEndBegin(cP, owner);
      same("0xfaac60");
    }
    begin(false);
    o_end(cO), AirCombatMotionEnd(cP, port);
    same("0xfaac80");
    begin(false);
    o_releaseB(cO), AirCombatMotionReleaseB(cP);
    same("0xfaaca0");
    {
      float want = 0.0f;
      k.eq_u32(o_step(cO, &want), 1, "0xfaa950 result", uint64_t(i));
      k.eq_u32(Bits(AirCombatMotionStep(cP)), Bits(want), "0xfaa950", uint64_t(i));
    }
    // 0xfaaa00: a curve from its node
    {
      static const uint32_t kTypes[] = {0x7c95d2b7, 0xafaab1f0, 0xafb071d8};
      alignas(8) uint8_t node[0x28];
      const void* table = vtable;
      std::memcpy(node, &table, 8);
      AirCombatCurveNode pn{};
      pn.type = c.nodeType = r.chance(90) ? kTypes[r.next() % 3] : uint32_t(r.next());
      pn.enabled = node[8] = r.chance(90);
      pn.f10 = Value(r, grid), pn.f14 = r.chance(70) ? std::fabs(Value(r, grid)) : Value(r, grid), pn.f18 = Value(r, grid);
      pn.f1c = Bits(Value(r, grid)), pn.f20 = Value(r, grid);
      Put(node + 0x10, pn.f10), Put(node + 0x14, pn.f14), Put(node + 0x18, pn.f18), std::memcpy(node + 0x1c, &pn.f1c, 4), Put(node + 0x20, pn.f20);
      const bool none = r.chance(4);
      begin(false);
      o_curveNode(cO + 0x50, none ? nullptr : node), AirCombatCurveFromNode(cP + 0x50, none ? nullptr : &pn);
      same("0xfaaa00");
    }
    // 0xfaa960: the ramp from its node
    {
      alignas(8) uint8_t node[0x10];
      const void* table = vtable;
      std::memcpy(node, &table, 8);
      AirCombatRampNode pn{};
      pn.type = c.nodeType = r.chance(45) ? 0xd47b6d68 : r.chance(80) ? 0x52e7b3dd : uint32_t(r.next());
      pn.f8 = uint32_t(r.next()), pn.fc = uint32_t(r.next());
      std::memcpy(node + 8, &pn.f8, 4), std::memcpy(node + 0xc, &pn.fc, 4);
      const bool none = r.chance(4);
      begin(false);
      o_rampNode(cO + 0xbc, none ? nullptr : node), AirCombatRampFromNode(cP + 0xbc, none ? nullptr : &pn);
      same("0xfaa960");
    }
  }
  std::fprintf(stderr,
               "%ld cases. 0xfaa440: the acceleration stopped %ld, the speed stopped %ld, still delayed %ld. 0xfaacb0: removed %ld, paused or no dt %ld, "
               "ran %ld (in the end phase %ld, no downward step %ld, the rate not 1 %ld), the timer exactly at hold + blend %ld. 0xfaa7b0: none %ld, the "
               "hold %ld, the blend %ld\n",
               n, stopA, stopV, delayed, removed, pausedOrNoDt, ran, ended, noDown, ramped, atSum, endNone, endHold, endBlend);
  return k.report();
}
