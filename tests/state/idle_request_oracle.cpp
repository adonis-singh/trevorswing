// Oracle test of HeroTransitionManager +0x68 TransitionIdle 0x1103080 and +0x88 PathBlockedStop 0x1103a90
// (port/state/idle.cpp) on random arguments, TM, cache and callee answers. The original runs from Spider-Man2.exe with the IdleData constructor 0x1361be0, the base
// 0x3674cd0 and the facing setter 0x1361f90 real; TM vf+0x2a0 / vf+0x298, the gate 0x1138320, ClassInfo_IsA
// 0x29ba530, the goto driver's 0x1097d70 / 0x30bcfd0 / 0x10981e0 and the state request [tm+0x50] vf+0x50 are logging
// stubs; PathBlockedStop runs with the path probe 0xf31740 and TM vf+0x68 as logging stubs. Compares the result and
// the call logs, the request's class and data bytes among them.
// Needs the game files. Usage: state_idle_request_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_idle.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.0001f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}

enum Call : uint32_t { kTmA0, kTmA298, kGate, kIsA, kGotoAnim, kGotoStance, kGotoDone, kRequest, kProbe, kIdle };

constexpr uint64_t kChargeJumpState = 0x51d0;

struct Ctx {
  std::vector<uint8_t> log[2];
  bool a0, a298, gate, isA, gotoDone, reqOk;
  uint32_t gotoAnim;
  uint8_t gotoStance;
  uint32_t requested;
  float charge;
  int32_t stance;
  bool hasCombat, hasGoto, alerted, probeHit;
  Vec3 probeA, probeB;
  uint32_t tm7c0;
  const void* tmVt[0x60] = {};
  const void* ssmVt[0x10] = {};
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, ssm[0x10] = {}, lock128[0x70] = {}, trk[0x300] = {},
                      combat[0x60] = {}, gotoDrv[0x10] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

// The request data with the bytes the constructors leave unwritten cleared.
void logRequest(int who, uint32_t cls, const void* d) {
  uint8_t b[sizeof(IdleData)];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x3e] = b[0x3f] = 0;
  val(who, kRequest), val(who, cls), put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI bool s_tmA0(void* tm, uint32_t anim) { return need(tm == c.tm), val(1, kTmA0), val(1, anim), c.a0; }
MSABI bool s_tmA298(void* tm, uint32_t anim, uint8_t force) {
  return need(tm == c.tm), val(1, kTmA298), val(1, anim), val(1, force), c.a298;
}
MSABI bool s_gate(void* tm) { return need(tm == c.tm), val(1, kGate), c.gate; }
MSABI bool s_isA(const void* obj, const void* cls) {
  need(uint64_t(obj) == kChargeJumpState);
  val(1, kIsA), val(1, uint32_t(uint64_t(cls) - uint64_t(ts::Oracle::get().exe.base)));
  return c.isA;
}
MSABI uint32_t s_gotoAnim(void* g) { return need(g == c.gotoDrv), val(1, kGotoAnim), c.gotoAnim; }
MSABI uint8_t s_gotoStance(void*, uint32_t anim) { return val(1, kGotoStance), val(1, anim), c.gotoStance; }
MSABI bool s_gotoDone(void* g) { return need(g == c.gotoDrv), val(1, kGotoDone), c.gotoDone; }
MSABI bool s_request(void* ssm, const void* cls, const void* data) {
  need(ssm == c.ssm);
  c.requested = uint32_t(uint64_t(cls) - uint64_t(ts::Oracle::get().exe.base));
  logRequest(1, c.requested, data);
  return c.reqOk;
}

MSABI bool s_probe(void* trk, const void* at, Vec3* a, Vec3* b, uint8_t, uint64_t, uint64_t, uint8_t, uint8_t,
                   float w, uint8_t) {
  need(trk == c.trk && at == c.tm + 0x710 && w == 0.7f);
  val(1, kProbe), val(1, *a), val(1, *b);
  if (c.probeHit) *a = c.probeA, *b = c.probeB;
  return c.probeHit;
}
void logIdle(int who, const TransitionIdleArgs& a) {
  val(who, kIdle), val(who, a.force), val(who, a.a3), val(who, a.a4), val(who, a.animFlag), val(who, a.anim);
  val(who, a.dir ? *a.dir : Vec3{-7, -7, -7}), val(who, a.speedScale), val(who, a.a9), val(who, a.a10);
  val(who, a.a11), val(who, a.a12), val(who, a.ease), val(who, a.a14);
}
MSABI bool s_tmIdle(void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim, const Vec3* dir,
                    float speedScale, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease, uint8_t a14) {
  need(tm == c.tm);
  logIdle(1, {bool(force), bool(a3), bool(a4), bool(animFlag), anim, dir, speedScale, bool(a9), bool(a10), bool(a11),
              bool(a12), ease, bool(a14)});
  return c.reqOk;
}

// ---- the port's env ----
struct Port final : TransitionIdleEnv {
  bool TmA0(uint32_t anim) override { return val(0, kTmA0), val(0, anim), c.a0; }
  bool Alerted() override { return c.alerted; }
  bool TmA298(uint32_t anim, bool force) override {
    return val(0, kTmA298), val(0, anim), val(0, uint8_t(force)), c.a298;
  }
  bool Gate() override { return val(0, kGate), c.gate; }
  float TrackerCharge() override { return c.charge; }
  bool InChargeJump() override {
    if (!ts::Oracle::get().exe.ref<uint64_t>(0xb223c48)) return false;
    return val(0, kIsA), val(0, kIdleChargeJumpClass), c.isA;
  }
  const int32_t* CombatStance() override { return c.hasCombat ? &c.stance : nullptr; }
  bool HasGoto() override { return c.hasGoto; }
  uint8_t GotoStance() override {
    val(0, kGotoAnim);
    return val(0, kGotoStance), val(0, c.gotoAnim), c.gotoStance;
  }
  bool GotoDone() override { return val(0, kGotoDone), c.gotoDone; }
  bool Request(uint32_t cls, const IdleData& d) override { return logRequest(0, cls, &d), c.reqOk; }
};

struct PortBlocked final : PathBlockedEnv {
  bool PathProbe(Vec3* a, Vec3* b) override {
    val(0, kProbe), val(0, *a), val(0, *b);
    if (c.probeHit) *a = c.probeA, *b = c.probeB;
    return c.probeHit;
  }
  bool Idle(const TransitionIdleArgs& a) override { return logIdle(0, a), c.reqOk; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_idle_request_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x1138320, (const void*)&s_gate},     {0x29ba530, (const void*)&s_isA},
      {0x1097d70, (const void*)&s_gotoAnim}, {0x30bcfd0, (const void*)&s_gotoStance},
      {0x10981e0, (const void*)&s_gotoDone},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.tmVt[0x2a0 / 8] = (const void*)&s_tmA0;
  c.tmVt[0x298 / 8] = (const void*)&s_tmA298;
  c.ssmVt[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssmVt);
  using Fn = MSABI bool (*)(void*, uint8_t, uint8_t, uint8_t, uint8_t, uint32_t, const Vec3*, float, uint8_t, uint8_t,
                            uint8_t, uint8_t, float, uint8_t);
  auto orig = o.fn<Fn>(0x1103080);
  Port port;
  int classes[3] = {}, results = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.tm) b = uint8_t(r.next());
    put64(c.tm, c.tmVt);
    put64(c.tm + 0x50, c.ssm);
    put64(c.tm + 0x658, c.cache);
    c.tm7c0 = r.chance(60) ? 0 : uint32_t(r.next());
    put(c.tm + 0x7c0, c.tm7c0);
    c.alerted = r.chance(30);
    put64(c.cache + 0x128, c.lock128);
    put<int32_t>(c.lock128 + 0x68, c.alerted ? int32_t(r.next() | 1) : 0);
    put64(c.cache + 0x250, c.trk);
    c.charge = r.chance(10) ? ext(r) : r.chance(50) ? 0.0f : r.uni(-0.001f, 0.002f);
    put(c.trk + 0x2fc, c.charge);
    c.hasCombat = r.chance(70);
    c.stance = r.chance(80) ? int32_t(r.next() % 4) : int32_t(r.next());
    put(c.combat + 0x50, c.stance);
    put64(c.cache + 0x2a8, c.hasCombat ? c.combat : nullptr);
    c.hasGoto = r.chance(25);
    put64(c.cache + 0x2c8, c.hasGoto ? c.gotoDrv : nullptr);
    o.exe.ref<uint64_t>(0xb223c48) = r.chance(50) ? kChargeJumpState : 0;
    const uint32_t typeId = uint32_t(r.next());
    o.exe.ref<uint32_t>(0xb25044c) = typeId;
    c.a0 = r.chance(10), c.a298 = r.chance(30), c.gate = r.chance(30), c.isA = r.chance(50);
    c.gotoDone = r.chance(50), c.reqOk = r.chance(80);
    c.gotoAnim = uint32_t(r.next()), c.gotoStance = uint8_t(r.next());

    TransitionIdleArgs a{};
    const auto b = [&] { return r.chance(50); };
    a.force = b(), a.a3 = b(), a.a4 = b(), a.animFlag = b();
    a.anim = r.chance(30) ? 0xffffffffu : uint32_t(r.next());
    const Vec3 dir{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    a.dir = r.chance(50) ? &dir : nullptr;
    a.speedScale = r.chance(10) ? ext(r) : r.uni(0, 2);
    a.a9 = b(), a.a10 = b(), a.a11 = b(), a.a12 = b();
    a.ease = r.chance(10) ? ext(r) : r.uni(-1, 2);
    a.a14 = b();

    for (auto& l : c.log) l.clear();
    c.requested = 0;
    const bool want = orig(c.tm, a.force, a.a3, a.a4, a.animFlag, a.anim, a.dir, a.speedScale, a.a9, a.a10, a.a11,
                           a.a12, a.ease, a.a14);
    const bool got = TransitionIdle(a, c.tm7c0, typeId, port);
    k.eq_u32(got, want, "0x1103080 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1103080 calls", i);
    results += want;
    if (c.requested) classes[c.requested == kIdleClass ? 0 : c.requested == kAlertedIdleClass ? 1 : 2]++;
  }
  std::fprintf(stderr, "%d cases, %d true; requests Idle %d, AlertedIdle %d, IdleChargeJump %d\n", n, results,
               classes[0], classes[1], classes[2]);

  o.exe.patch_jump(0xf31740, (const void*)&s_probe);
  c.tmVt[0x68 / 8] = (const void*)&s_tmIdle;
  auto blocked = o.fn<MSABI bool (*)(void*, uint8_t, const Vec3*)>(0x1103a90);
  auto* tmv = reinterpret_cast<TransitionManager*>(c.tm);
  static_assert(sizeof(TransitionManager) <= sizeof(c.tm));
  PortBlocked pb;
  int stops = 0;
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.tm) b = uint8_t(r.next());
    put64(c.tm, c.tmVt);
    put64(c.tm + 0x658, c.cache);
    put64(c.cache + 0x250, c.trk);
    put(c.tm + 0x7c0, r.chance(70) ? 0u : uint32_t(r.next()));
    put(c.tm + 0x7d4, r.chance(10) ? ext(r) : r.uni(0.0f, 0.05f));
    put(c.tm + 0x68, Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)});
    if (r.chance(60)) c.tm[0x7d3] &= 0xfe;
    c.probeHit = r.chance(50), c.reqOk = r.chance(80);
    c.probeA = r.chance(5) ? Vec3{ext(r), 0, 0} : Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    c.probeB = Vec3{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const bool stick = r.chance(50);
    const Vec3 dir{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const Vec3* d = r.chance(30) ? &dir : nullptr;
    for (auto& l : c.log) l.clear();
    const bool want = blocked(c.tm, stick, d);
    const bool got = PathBlockedStop(*tmv, stick, d, FloatFromBits(0x3ca3d70a), pb);
    k.eq_u32(got, want, "0x1103a90 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1103a90 calls", i);
    stops += want;
  }
  std::fprintf(stderr, "%d cases, %d blocked stops\n", n, stops);
  return k.report();
}
