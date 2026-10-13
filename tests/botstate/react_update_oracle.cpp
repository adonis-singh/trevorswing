// Oracle test of port/botstate/react_update.cpp: the update of BehaviorBotReactGraph's reaction kinds 0 and 8, 0x4bfa40, the behavior's vf12 0x4a8e00 and 0x4bc740
// (with 0x4bc4b0) from Spider-Man2.exe next to the port. Three parts of the same number of cases: 0x4bfa40 whole (its vf12 is the original 0x4a8e00 through the
// behavior's vtable), 0x4a8e00 on arguments 0x4bfa40 never makes (every flag, a direction), 0x4bc740 alone. Every callee outside the three is a logging stub over
// the same answers: the state lookup 0x327c1c0 (class 0x3f59c0), vf14 / vf13 / vf17 of the behavior, 0x4b2810, 0x4bd070, 0x4b2eb0, 0x4b6110, 0x4b2750, the
// handle lookups 0x29bd7b0 / 0x28a8970, ClassInfo_IsA, the component finds 0x29bd860 / 0x29bea20, 0x4bc510, 0x843c90, 0x4b2b00, 0x327c320.
// Compared: the returned byte and the call logs (every argument, the end record's written fields).
// Usage: botstate_react_update_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wall_hit.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2;
using namespace msm2::botstate;

namespace {
struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
enum Call : uint32_t { kState = 1, kPending, kWall, kPlummet, k4b2eb0, kSecond, k4b2750, kTimed, kComponent, kFind, kStamped, kDone, kAfter, kOver, kEnd };

std::vector<uint32_t> g_log[2];
alignas(16) uint8_t g_b[0x500], g_owner[0x200], g_holder[0x40], g_hrc[0x400], g_state[0x100], g_actor[0x100], g_comp[0x40], g_cls[0x20];
uint64_t g_vtable[40], g_hrcVtable[16];
uint64_t g_base;
struct Answers {
  bool state, pending, wall, plummet, s4b2eb0, second, s4b2750, timed, comp, stamped, done, after, over;
} g;
double* g_now;

void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
void Mine(const uint8_t* b) {
  if (b != g_b) std::abort();
}
bool Timed(int side, float a, float b, float time, const Vec3* d) {
  Put(side, {kTimed, Bits(a), Bits(b), Bits(time), d ? 1u : 0u});
  if (d) Put(side, {Bits(d->x), Bits(d->y), Bits(d->z)});
  return g.timed;
}
bool Stamped(int side, uint32_t zero, const uint8_t* comp, float quarter) {
  Put(side, {kStamped, zero, comp ? 1u : 0u, Bits(quarter)});
  if (comp && comp != g_comp) std::abort();
  return g.stamped;
}

// ---- the original's stubs
MSABI const uint8_t* s_class() { return g_cls; }
MSABI const uint8_t* s_stateOf(const uint8_t* b, const uint8_t* cls, uint32_t zero) {
  Mine(b);
  if (cls != g_cls || zero) std::abort();
  Put(0, {kState});
  return g.state ? g_state : nullptr;
}
MSABI uint8_t s_pending(const uint8_t* b) { return Mine(b), Put(0, {kPending}), g.pending; }
MSABI uint8_t s_wall(const uint8_t* b, uint8_t entity) { return Mine(b), Put(0, {kWall, entity}), g.wall; }
MSABI uint8_t s_plummet(const uint8_t* b) { return Mine(b), Put(0, {kPlummet}), g.plummet; }
MSABI uint8_t s_4b2eb0(const uint8_t* b, float v) { return Mine(b), Put(0, {k4b2eb0, Bits(v)}), g.s4b2eb0; }
MSABI uint8_t s_second(const uint8_t* b) { return Mine(b), Put(0, {kSecond}), g.second; }
MSABI uint8_t s_4b2750(const uint8_t* b) { return Mine(b), Put(0, {k4b2750}), g.s4b2750; }
MSABI uint8_t s_timed(const uint8_t* b, float a, float bb, float time, const Vec3* d) { return Mine(b), Timed(0, a, bb, time, d); }
MSABI const uint8_t* s_handle(const uint8_t* handle) {
  if (handle != g_holder + 0x1c) std::abort();
  Put(0, {kComponent});
  return g_hrc;
}
MSABI const uint8_t* s_hrcClass(const uint8_t* c) { return c == g_hrc ? g_cls + 0x10 : (std::abort(), nullptr); }
MSABI uint8_t s_isA(const uint8_t* cls, const uint8_t* want) {
  if (cls != g_cls + 0x10 || uint64_t(want) - g_base != 0xadf08f0) std::abort();
  return 1;
}
MSABI const uint8_t* s_actor(const uint8_t* handle) { return handle == g_b + 0x48 ? g_actor : (std::abort(), nullptr); }
const uint8_t* Find(int side, const uint8_t* actor, uint32_t cls) {
  if (actor != g_actor) std::abort();
  Put(side, {kFind, cls});
  return g.comp ? g_comp : nullptr;
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Find(0, p - 0x80, uint32_t(uint64_t(cls) - g_base)); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return Find(0, p - 0x58, uint32_t(uint64_t(cls) - g_base)); }
MSABI uint8_t s_stamped(const uint8_t* b, uint32_t zero, const uint8_t* comp, float quarter) { return Mine(b), Stamped(0, zero, comp, quarter); }
MSABI uint8_t s_done(const uint8_t* state) {
  if (state != g_state) std::abort();
  return Put(0, {kDone}), g.done;
}
MSABI uint8_t s_after(const uint8_t* b) { return Mine(b), Put(0, {kAfter}), g.after; }
MSABI uint8_t s_over(const uint8_t* b) { return Mine(b), Put(0, {kOver}), g.over; }
MSABI void s_end(const uint8_t* b, const uint8_t* r) {
  Mine(b);
  // the record's written fields: all zero but the two -1.0 and the byte +0x22
  const bool zero = !r[0] && !Get<uint32_t>(r, 4) && !Get<uint16_t>(r, 8) && !Get<uint32_t>(r, 0x10) && !Get<uint64_t>(r, 0x18) && !Get<uint16_t>(r, 0x20) &&
                    !Get<uint64_t>(r, 0x28) && !Get<uint64_t>(r, 0x30);
  Put(0, {kEnd, zero ? 1u : 0u, Bits(Get<float>(r, 0xc)), Bits(Get<float>(r, 0x24)), r[0x22]});
}

struct PortEnv final : ReactUpdateEnv {
  const uint8_t* HitReactState() override { return Put(1, {kState}), g.state ? g_state : nullptr; }
  bool PendingReaction() override { return Put(1, {kPending}), g.pending; }
  bool WallCheck() override { return Put(1, {kWall, 0}), g.wall; }
  bool PlummetRescue() override { return Put(1, {kPlummet}), g.plummet; }
  bool Step4b2eb0(float v) override { return Put(1, {k4b2eb0, Bits(v)}), g.s4b2eb0; }
  bool SecondResult() override { return Put(1, {kSecond}), g.second; }
  bool Step4b2750() override { return Put(1, {k4b2750}), g.s4b2750; }
  bool TimedStep(float a, float b, float time, const Vec3* d) override { return Timed(1, a, b, time, d); }
  const uint8_t* HitReactComponent() override { return Put(1, {kComponent}), g_hrc; }
  double Now() override { return *g_now; }
  const uint8_t* ActorComponent(uint32_t cls) override { return Find(1, g_actor, cls); }
  bool StampedReaction(uint32_t zero, const uint8_t* comp, float quarter) override { return Stamped(1, zero, comp, quarter); }
  bool HitReactDone(const uint8_t* state) override {
    if (state != g_state) std::abort();
    return Put(1, {kDone}), g.done;
  }
  bool AfterHitReact() override { return Put(1, {kAfter}), g.after; }
  bool StateOver() override { return Put(1, {kOver}), g.over; }
  void End(bool bit1) override { Put(1, {kEnd, 1u, Bits(-1.0f), Bits(-1.0f), bit1 ? 1u : 0u}); }
};

float Time(Rng& r) {
  static const float k[] = {0.0f, -0.0f, NAN, INFINITY, -INFINITY, 1e-30f};
  return r.chance(30) ? k[r.u(6)] : r.uni(-2.0f, 2.0f);
}
bool Has(int side, uint32_t call) {
  // a call's tag at the head of a record: the logs' records are walked by their known lengths
  const auto& l = g_log[side];
  for (size_t i = 0; i < l.size();) {
    if (l[i] == call) return true;
    switch (l[i]) {
      case kWall: case k4b2eb0: case kFind: i += 2; break;
      case kTimed: i += l[i + 4] ? 8 : 5; break;
      case kStamped: i += 4; break;
      case kEnd: i += 5; break;
      default: i += 1;
    }
  }
  return false;
}
}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = uint64_t(o.exe.base);
  g_now = &o.exe.ref<double>(0xc10e6e0);
  o.exe.patch_jump(0x3f59c0, (const void*)&s_class);
  o.exe.patch_jump(0x327c1c0, (const void*)&s_stateOf);
  o.exe.patch_jump(0x4b2810, (const void*)&s_wall);
  o.exe.patch_jump(0x4bd070, (const void*)&s_plummet);
  o.exe.patch_jump(0x4b2eb0, (const void*)&s_4b2eb0);
  o.exe.patch_jump(0x4b6110, (const void*)&s_second);
  o.exe.patch_jump(0x4b2750, (const void*)&s_4b2750);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_handle);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x4bc510, (const void*)&s_stamped);
  o.exe.patch_jump(0x843c90, (const void*)&s_done);
  o.exe.patch_jump(0x4b2b00, (const void*)&s_after);
  o.exe.patch_jump(0x327c320, (const void*)&s_over);
  const auto update = o.fn<MSABI void (*)(uint8_t*)>(0x4bfa40);
  const auto steps = o.fn<MSABI uint8_t (*)(uint8_t*, const uint8_t*)>(0x4a8e00);
  const auto stamped = o.fn<MSABI uint8_t (*)(uint8_t*)>(0x4bc740);
  g_vtable[0x60 / 8] = uint64_t(steps), g_vtable[0x68 / 8] = uint64_t(&s_end), g_vtable[0x70 / 8] = uint64_t(&s_pending), g_vtable[0x88 / 8] = uint64_t(&s_timed);
  g_hrcVtable[0x48 / 8] = uint64_t(&s_hrcClass);
  PortEnv env;
  long bad = 0, shown = 0, checks = 0;
  long reach[16] = {};
  for (int part = 0; part < 3; ++part) {
    for (long i = 0; i < n; ++i) {
      for (size_t k = 0; k < sizeof g_b; k += 8) Set<uint64_t>(g_b, k, r.next());
      for (size_t k = 0; k < sizeof g_hrc; k += 8) Set<uint64_t>(g_hrc, k, r.next());
      for (size_t k = 0; k < sizeof g_actor; k += 8) Set<uint64_t>(g_actor, k, r.next());
      Set<uint64_t>(g_b, 0, uint64_t(g_vtable));
      Set<uint64_t>(g_b, 8, uint64_t(g_owner));
      Set<uint64_t>(g_owner, 0xe8, uint64_t(g_holder));
      Set<uint64_t>(g_hrc, 0, uint64_t(g_hrcVtable));
      Set<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
      Set<float>(g_b, 0x3c8, Time(r));
      g_b[0x498] = uint8_t(r.next());
      // the game's time against the component's stamp: equal, apart, or not a number
      const double now = double(r.u(1000000)) / 60.0;
      *g_now = now;
      const int rel = int(r.u(10));
      Set<double>(g_hrc, 0x3b0, rel < 4 ? now : rel == 4 ? double(NAN) : rel == 5 ? std::nextafter(now, 1e30) : rel == 6 ? -now : now - double(r.u(600)) / 60.0);
      // most steps refuse, so the later ones are reached
      g = {r.chance(70), r.chance(12), r.chance(12), r.chance(12), r.chance(40), r.chance(12), r.chance(12), r.chance(40), r.chance(70), r.chance(40), r.chance(50), r.chance(40), r.chance(40)};
      g_log[0].clear(), g_log[1].clear();
      uint8_t want = 0, got = 0;
      if (part == 0) {
        update(g_b);
        ReactKindUpdate(g_b, env);
        reach[0] += Has(0, kWall), reach[1] += Has(0, kTimed), reach[2] += Has(0, kStamped), reach[3] += Has(0, kAfter), reach[4] += Has(0, kEnd), reach[5] += Has(0, kOver);
      } else if (part == 1) {
        alignas(8) uint8_t raw[0x18];
        Set<uint64_t>(raw, 0, r.next()), Set<uint64_t>(raw, 8, r.next()), Set<uint64_t>(raw, 0x10, r.next());
        if (r.chance(30)) Set<float>(raw, 0, Time(r));
        ReactStepArgs a;
        a.time = Get<float>(raw, 0), a.direction = Get<Vec3>(raw, 4), a.flags = raw[0x10];
        want = steps(g_b, raw);
        got = ReactSteps(g_b, a, env);
        reach[6] += Has(0, k4b2eb0), reach[7] += Has(0, kTimed), reach[8] += Has(0, kTimed) && (raw[0x10] & 2), reach[9] += want != 0;
      } else {
        want = stamped(g_b);
        got = ReactStamped(g_b, env);
        reach[10] += Has(0, kStamped), reach[11] += want != 0, reach[12] += rel == 4;
      }
      checks += 2;
      if (want != got || g_log[0] != g_log[1]) {
        ++bad;
        if (shown++ < 5) {
          std::fprintf(stderr, "part %d case %ld: ret orig %u port %u\n", part, i, want, got);
          for (int side = 0; side < 2; ++side) {
            std::fprintf(stderr, "  %s:", side ? "port" : "orig");
            for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
            std::fprintf(stderr, "\n");
          }
        }
      }
    }
  }
  std::printf("react kind update 0x4bfa40 / 0x4a8e00 / 0x4bc740: %ld cases a part, %ld checks, %ld mismatches\n", n, checks, bad);
  std::printf("  0x4bfa40: the wall check asked %ld, the timed step %ld, the stamped reaction %ld, 0x4b2b00 %ld, the state's end asked %ld, the reaction ended %ld\n", reach[0], reach[1], reach[2],
              reach[3], reach[5], reach[4]);
  std::printf("  0x4a8e00: 0x4b2eb0 asked %ld, the timed step %ld (with a direction %ld), true %ld\n", reach[6], reach[7], reach[8], reach[9]);
  std::printf("  0x4bc740: the reaction asked %ld (a difference that is not a number %ld of the cases), true %ld\n", reach[10], reach[12], reach[11]);
  return bad ? 1 : 0;
}
