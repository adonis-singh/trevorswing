// Oracle test of port/mover/lift.cpp: runs MoverManager's lift setters 0x350d190 / 0x350d2f0 / 0x350d4b0 / 0x350d030,
// their zero-target forms 0x350c8e0 / 0x350cab0 / 0x350cbb0 / 0x350c7e0, the radius setter 0x899210, the body size 0x350b270 (no deferral) and the update
// 0x350daf0 (+0xe14 clear, vf40 false) from Spider-Man2.exe on random managers and movers, alone and in chains, and the
// port on the same. The identity at .data 0xa019980 is written as the game's static initializer does. Patched: the
// mover handle lookup 0x29bd7b0, actor position (including the absent actor sentinel), component flag marks,
// and the four reset vfuncs (their call order/arguments checked). Also runs the hero settle 0x10bcb40, capsule
// blend 0x10bc630/cancel 0x10ba850 and reset 0x10bae50/0x350cfe0. Compared: manager lift/body/hero blocks and the
// whole MoverStandard. Needs the game files.

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/mover_lift.h"

using namespace msm2;
using namespace msm2::mover;

#define MSABI __attribute__((ms_abi))

namespace {

pe::Image g_exe;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

void patch_entry(uint64_t rva, void* target) {
  uint8_t* s = (uint8_t*)RVA(rva);
  s[0] = 0x48, s[1] = 0xb8;
  std::memcpy(s + 2, &target, 8);
  s[10] = 0xff, s[11] = 0xe0;
}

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
  float f(float scale) {
    switch (next() % 50) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      case 4: return __builtin_nanf("");
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  uint8_t b() { return chance(50) ? 0 : chance(90) ? 1 : (uint8_t)next(); }
  // Rates around the 1e-4 snap threshold, zero, NaN and ordinary.
  float rate() {
    switch (next() % 8) {
      case 0: return 0.0f;
      case 1: return 1e-4f;
      case 2: return __builtin_bit_cast(float, 0x38d1b717u + (uint32_t)(next() % 3) - 1);
      case 3: return f(10.0f);
      default: return uni(0.0f, 10.0f);
    }
  }
};

alignas(16) uint8_t g_mgr[0xf50];
alignas(16) MoverStandard g_mover;
alignas(16) uint8_t g_actor[0x80];
void* g_actorPtr;
uint64_t g_vtable[64];
MSABI void* o_mover(void*) { return &g_mover; }
MSABI void o_nop(void*, uint32_t) {}
MSABI bool o_false(void*) { return false; }

struct ResetCall {
  uint32_t kind, rate;
};
std::vector<ResetCall> g_reset;
MSABI void o_down(void*) { g_reset.push_back({0, 0}); }
MSABI void o_ground(void*) { g_reset.push_back({1, 0}); }
MSABI void o_offsets(void*, float rate) { g_reset.push_back({2, __builtin_bit_cast(uint32_t, rate)}); }
MSABI void o_facing(void*) { g_reset.push_back({3, 0}); }
const Vec3 g_noActor{-1048580, -1048580, -1048580};  // 0x378800's thread-local absent-actor value
MSABI const Vec3* o_position(void*) {
  return g_actorPtr ? reinterpret_cast<const Vec3*>(g_actor + 0x30) : &g_noActor;
}
struct ResetWorld final : LiftResetWorld {
  std::vector<ResetCall> calls;
  void ResetDown() override { calls.push_back({0, 0}); }
  void ResetGround() override { calls.push_back({1, 0}); }
  void ResetOffsets(float rate) override { calls.push_back({2, __builtin_bit_cast(uint32_t, rate)}); }
  void ResetFacing() override { calls.push_back({3, 0}); }
};

MoverLifts& mgrLifts() { return *reinterpret_cast<MoverLifts*>(g_mgr + 0xd18); }
MoverBody& mgrBody() { return *reinterpret_cast<MoverBody*>(g_mgr + 0xdb4); }
HeroLifts& heroLifts() { return *reinterpret_cast<HeroLifts*>(g_mgr + 0xe8c); }

void randomHero(Rng& r, HeroLifts& h) {
  for (size_t i = 0; i < sizeof h; i++) reinterpret_cast<uint8_t*>(&h)[i] = uint8_t(r.next());
  h.settlePosition = r.chance(25) ? Vec3{0, 0, 0} : r.v(5.0f);
  h.settleBlend = r.chance(80) ? r.uni(0.0f, 1.0f) : r.f(2.0f);
  h.settleRestart = r.b();
  h.blendUp = r.chance(30) ? Vec3{0, 1, 0} : r.v(2.0f);
  h.blendLow = r.f(2.0f), h.blendHigh = r.f(2.0f), h.blendProbe = r.f(2.0f);
  const float phases[] = {0, 0.4f, 1.0f, 0.9999f, -0.0f, __builtin_nanf("")};
  h.blendPhase = r.chance(40) ? phases[r.next() % 6] : r.f(2.0f);
  h.blendOn = r.b();
  h.resetRate = r.chance(30) ? -1.0f : r.rate();
  h.joint = r.chance(40) ? 0 : uint32_t(r.next());
}

void randomLift(Rng& r, Lift& c) {
  c.cur = r.v(2.0f);
  c.target = r.chance(30) ? c.cur : r.v(2.0f);
  c.rate = r.rate();
  c.world = r.b(), c.b1 = r.b();
}

void randomState(Rng& r, MoverLifts& l, MoverBody& b, MoverStandard& m) {
  b.capsuleFilter = (uint32_t)r.next(), b.probeFilter = (uint32_t)r.next(), b.filterF8 = (uint32_t)r.next();
  for (uint8_t& x : b.padDc0) x = (uint8_t)r.next();
  for (uint8_t& x : b.body.pad) x = (uint8_t)r.next();
  b.body.bottom = r.f(1.0f), b.body.top = r.f(1.0f), b.body.radius = r.f(1.0f);
  b.body.upOffset = r.f(1.0f), b.body.length = r.f(1.0f), b.body.radiusCap = r.f(1.0f);
  l.capsule = r.v(2.0f);
  l.capsuleTarget = r.chance(30) ? l.capsule : r.v(2.0f);
  l.capsuleRate = r.rate();
  l.capsuleWorld = r.b(), l.capsuleB1 = r.b(), l.capsuleCeiling = r.b();
  randomLift(r, l.probe), randomLift(r, l.lift3), randomLift(r, l.lift4);
  l.radiusTarget = r.chance(80) ? r.uni(0.1f, 0.6f) : r.f(1.0f);
  l.radiusFrom = r.chance(80) ? r.uni(0.1f, 0.6f) : r.f(1.0f);
  l.radius = r.f(1.0f);
  l.radiusRate = r.chance(80) ? r.uni(0.0f, 10.0f) : r.f(10.0f);
  l.radiusScale = r.chance(70) ? 1.0f : r.f(2.0f);
  l.radiusT = r.chance(50) ? 1.0f : r.chance(90) ? r.uni(0.0f, 1.0f) : r.f(2.0f);
  l.pushSpeed = (uint32_t)r.next();
  uint8_t* p = reinterpret_cast<uint8_t*>(&m);
  for (size_t i = 0; i < sizeof m; i += 4) {
    const float x = r.f(3.0f);
    std::memcpy(p + i, &x, 4);
  }
  m.capsule.lowHeight = r.chance(80) ? r.uni(0.0f, 1.5f) : r.f(2.0f);
  m.capsule.highHeight = r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(2.0f);
  m.capsule.radius = r.chance(80) ? r.uni(0.1f, 0.6f) : r.f(1.0f);
  m.validC = r.chance(60);
  m.recordC.point = r.chance(80) ? Vec3{r.uni(-3.0f, 3.0f), r.uni(-1.0f, 4.0f), r.uni(-3.0f, 3.0f)} : r.v(5.0f);
}

void randomActor(Rng& r, LiftActor& a) {
  if (r.chance(60)) {
    const float yaw = r.uni(-3.2f, 3.2f), c = __builtin_cosf(yaw), s = __builtin_sinf(yaw);
    a.m = {{{c, 0, -s, 0}, {0, 1, 0, 0}, {s, 0, c, 0}, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50), 1}}};
    if (r.chance(30)) a.m.r[1] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), 0};
  } else {
    for (Vec4& row : a.m.r) row = {r.f(2.0f), r.f(2.0f), r.f(2.0f), r.chance(80) ? 0.0f : r.f(1.0f)};
  }
  a.scale = r.chance(80) ? Vec3{1, 1, 1} : r.v(2.0f);
}

uint64_t report(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8)
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, (const uint8_t*)got + o, 4), std::memcpy(&b, (const uint8_t*)want + o, 4);
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  return 1;
}

using SetCapsuleFn = MSABI void (*)(void*, const Vec3*, uint8_t, float, uint8_t, uint8_t);
using SetFn = MSABI void (*)(void*, const Vec3*, uint8_t, float, uint8_t);
using ZeroFn = MSABI void (*)(void*, float);
using UpdateFn = MSABI void (*)(void*, float);
using RadiusFn = MSABI void (*)(void*, float, float);
using BodySizeFn = MSABI void (*)(void*, const BodySize*, float, uint8_t, uint8_t);

struct Channel {
  const char* name;
  uint64_t set, zero;
  Lift MoverLifts::*lift;
  Vec3 MoverStandard::*offset;
  uint8_t MoverStandard::*flag;
};
const Channel kChannels[] = {
    {"probe", 0x350d2f0, 0x350cab0, &MoverLifts::probe, &MoverStandard::offset, &MoverStandard::worldOffset},
    {"lift3", 0x350d4b0, 0x350cbb0, &MoverLifts::lift3, &MoverStandard::offsetBC, &MoverStandard::worldBC},
    {"lift4", 0x350d030, 0x350c7e0, &MoverLifts::lift4, &MoverStandard::offsetE0, &MoverStandard::worldE0},
};

// One random call on both sides: a setter, a zero-target setter or the update.
// The actor the update and the body size read: a random transform and scale, or none.
const LiftActor* randomActorPtr(Rng& r, LiftActor& a) {
  randomActor(r, a);
  const bool hasActor = r.chance(85);
  std::memcpy(g_actor, &a.m, sizeof a.m), std::memcpy(g_actor + 0x70, &a.scale, 12);
  g_actorPtr = hasActor ? g_actor : nullptr;
  return hasActor ? &a : nullptr;
}

void step(Rng& r, MoverLifts& pl, MoverBody& pb, HeroLifts& ph, MoverStandard& pm, uint64_t* kinds,
          ResetWorld& reset) {
  const int k = (int)(r.next() % 16);
  kinds[k]++;
  const Vec3 v = r.chance(25) ? mgrLifts().capsuleTarget : r.v(2.0f);
  const uint8_t world = r.b(), b1 = r.b(), ceiling = r.b();
  const float rate = r.rate();
  if (k == 0) {
    ((SetCapsuleFn)RVA(0x350d190))(g_mgr, &v, world, rate, b1, ceiling);
    SetCapsuleLift(pl, pm, v, world, rate, b1, ceiling);
  } else if (k == 1) {
    ((ZeroFn)RVA(0x350c8e0))(g_mgr, rate);
    SetCapsuleLift(pl, pm, {0, 0, 0}, pl.capsuleWorld, rate, pl.capsuleB1, pl.capsuleCeiling);
  } else if (k <= 4) {
    const Channel& c = kChannels[k - 2];
    Lift& lift = pl.*c.lift;
    const Vec3 cv = r.chance(25) ? (mgrLifts().*c.lift).target : v;
    ((SetFn)RVA(c.set))(g_mgr, &cv, world, rate, b1);
    SetLift(lift, pm.*c.offset, pm.*c.flag, cv, world, rate, b1);
  } else if (k <= 7) {
    const Channel& c = kChannels[k - 5];
    Lift& lift = pl.*c.lift;
    ((ZeroFn)RVA(c.zero))(g_mgr, rate);
    SetLift(lift, pm.*c.offset, pm.*c.flag, {0, 0, 0}, lift.world, rate, lift.b1);
  } else if (k == 9) {
    static float radius = 0.4f, time = 0.0f;
    if (r.chance(70)) {
      radius = r.chance(25) ? mgrLifts().radiusTarget : r.chance(80) ? r.uni(0.1f, 0.8f) : r.f(1.0f);
      time = r.rate();
    }
    ((RadiusFn)RVA(0x899210))(g_mgr, radius, time);
    SetRadius(pl, radius, time);
  } else if (k == 10) {
    BodySize size;
    for (uint8_t& x : size.pad) x = (uint8_t)r.next();
    size.bottom = r.chance(80) ? r.uni(0.0f, 1.0f) : r.f(1.0f);
    size.top = r.chance(80) ? r.uni(0.3f, 2.0f) : r.f(2.0f);
    size.radius = r.chance(80) ? r.uni(0.0f, 0.6f) : r.f(1.0f);
    size.upOffset = r.chance(70) ? r.uni(0.0f, 3.0f) : r.f(3.0f);
    size.length = r.f(3.0f);
    size.radiusCap = r.chance(70) ? r.uni(0.0f, 0.5f) : r.f(1.0f);
    const float scale = r.chance(70) ? 1.0f : r.f(2.0f);
    LiftActor a;
    const LiftActor* actor = randomActorPtr(r, a);
    ((BodySizeFn)RVA(0x350b270))(g_mgr, &size, scale, 0, (uint8_t)r.next());
    SetBodySize(pl, pb, pm, size, scale, actor ? &actor->scale : nullptr);
  } else if (k == 8) {
    LiftActor a;
    const LiftActor* actor = randomActorPtr(r, a);
    const float dt = r.chance(90) ? r.uni(0.008f, 0.05f) : r.uni(0.0f, 0.5f);
    ((UpdateFn)RVA(0x350daf0))(g_mgr, dt);
    UpdateLifts(pl, pm, actor, dt);
  } else if (k == 13) {
    ((MSABI void (*)(void*))RVA(0x10ba850))(g_mgr);
    CancelCapsuleBlend(ph, pm);
  } else if (k == 15) {
    ((UpdateFn)RVA(0x350cfe0))(g_mgr, rate);
    ResetLiftManager(rate, reset);
  } else {
    LiftActor a;
    const LiftActor* actor = randomActorPtr(r, a);
    const Vec3 position = actor ? Vec3{a.m.r[3].x, a.m.r[3].y, a.m.r[3].z} : g_noActor;
    const float dt = r.chance(80) ? r.uni(0.008f, 0.05f) : r.rate();
    if (k == 11) {
      ((UpdateFn)RVA(0x10bcb40))(g_mgr, dt);
      SettleLifts(ph, pl, pm, position, dt);
    } else if (k == 12) {
      ((UpdateFn)RVA(0x10bc630))(g_mgr, dt);
      BlendCapsule(ph, pm, actor ? &a.m : nullptr, dt);
    } else {
      ((MSABI void (*)(void*))RVA(0x10bae50))(g_mgr);
      ResetHeroLifts(ph, pl, pm, position, reset);
    }
  }
}

const char* const kKindNames[] = {"0x350d190", "0x350c8e0", "0x350d2f0", "0x350d4b0", "0x350d030",
                                  "0x350cab0", "0x350cbb0", "0x350c7e0", "0x350daf0", "0x899210", "0x350b270",
                                  "0x10bcb40", "0x10bc630", "0x10ba850", "0x10bae50", "0x350cfe0"};

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 300000;
  g_exe = pe::map(std::string(getenv("HOME")) + "/Games/MSM2/Spider-Man2.exe");
  simd::setcsr(simd::getcsr() | 0x8040);
  const Mat4 identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy((void*)RVA(0xa019980), &identity, sizeof identity);  // filled by a static initializer in the game
  patch_entry(0x29bd7b0, (void*)&o_mover);
  patch_entry(0x29ba9f0, (void*)&o_nop);
  patch_entry(0x29ba130, (void*)&o_nop);
  patch_entry(0x378800, (void*)&o_position);
  for (uint64_t& s : g_vtable) s = (uint64_t)&o_false;
  g_vtable[0x58 / 8] = uint64_t(&o_down);
  g_vtable[0x60 / 8] = uint64_t(&o_ground);
  g_vtable[0x70 / 8] = uint64_t(&o_offsets);
  g_vtable[0x68 / 8] = uint64_t(&o_facing);
  const uint64_t vt = (uint64_t)g_vtable;
  std::memcpy(g_mgr, &vt, 8);
  void* actorSlot = &g_actorPtr;
  std::memcpy(g_mgr + 0x10, &actorSlot, 8);

  Rng r(1);
  uint64_t bad = 0, kinds[16] = {}, ceilings = 0;
  for (uint64_t i = 0; i < N; i++) {
    MoverLifts pl;
    MoverBody pb;
    HeroLifts ph;
    MoverStandard pm;
    randomState(r, pl, pb, pm);
    randomHero(r, ph);
    std::memcpy(&mgrLifts(), &pl, sizeof pl);
    std::memcpy(&mgrBody(), &pb, sizeof pb);
    std::memcpy(&heroLifts(), &ph, sizeof ph);
    std::memcpy(&g_mover, &pm, sizeof pm);
    ceilings += pl.capsuleCeiling && pm.validC;
    const int n = r.chance(50) ? 1 : 2 + (int)(r.next() % 30);
    for (int j = 0; j < n; j++) {
      ResetWorld reset;
      g_reset.clear();
      step(r, pl, pb, ph, pm, kinds, reset);
      uint64_t f = report(bad, "lifts +0xd18", i, &pl, &mgrLifts(), sizeof pl);
      f |= report(bad, "body +0xdb4", i, &pb, &mgrBody(), sizeof pb);
      f |= report(bad, "hero +0xe8c", i, &ph, &heroLifts(), sizeof ph);
      f |= report(bad, "MoverStandard", i, &pm, &g_mover, sizeof pm);
      if (reset.calls.size() != g_reset.size()) {
        if (bad++ < 8) std::printf("reset case %llu: got %zu calls want %zu\n", (unsigned long long)i,
                                 reset.calls.size(), g_reset.size());
        f = 1;
      } else {
        f |= report(bad, "reset calls", i, reset.calls.data(), g_reset.data(), g_reset.size() * sizeof(ResetCall));
      }
      if (f) break;
    }
  }
  std::printf("lift_oracle: %llu chains (%llu with the ceiling clamp armed), calls:", (unsigned long long)N,
              (unsigned long long)ceilings);
  for (int k = 0; k < 16; k++) std::printf(" %s %llu", kKindNames[k], (unsigned long long)kinds[k]);
  std::printf("; %llu mismatching chains -> %s\n", (unsigned long long)bad, bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
