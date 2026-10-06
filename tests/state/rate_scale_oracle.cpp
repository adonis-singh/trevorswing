// RateScaleToMatchIncomingSpeed 0x1248fc0 against the exe: component lookups, the mover's vf16, positions, the graph
// calls and the rate set are stubs answering from one random context and logging in call order.
#include "msm2/state_rate_scale.h"
#include "oracle.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace msm2;
using namespace msm2::state;
#define MSABI __attribute__((ms_abi))
namespace {
struct Rng {
  uint64_t v = 0x2b1e6f0d93a4c857ull;
  uint64_t next() {
    v ^= v << 13;
    v ^= v >> 7;
    return v ^= v << 17;
  }
  float number() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc021ab, 0x3f000000};
    return next() % 6 ? float(int(next() % 4001) - 2000) * 0.01f
                      : std::bit_cast<float>(special[next() % std::size(special)]);
  }
  Vec3 vec() { return {number(), number(), number()}; }
};
struct Comp {
  uint8_t b[0xc00];
};
struct Mover {
  const void* vtbl;
};
struct Context {
  uint8_t hero[0x90]{}, target[0x90]{}, loc[0x28]{};
  Mat4 heroM;
  Comp rateWin, manager;
  Mover mover;
  uint8_t graph[0x100];
  bool hasRateWin, hasManager, heroHasM;
  Vec3 vel, tpos, lpos, hpos, root;
  float animTime;
  std::vector<uint32_t> log[2];
} c;
const void* moverVtbl[32];
void val(int s, uint32_t v) { c.log[s].push_back(v); }
void valf(int s, float f) { c.log[s].push_back(std::bit_cast<uint32_t>(f)); }
void valv(int s, const Vec3& v) { valf(s, v.x), valf(s, v.y), valf(s, v.z); }
MSABI void* s_find(void* list, void* ci) {
  if (list != c.hero + 0x58 && list != c.hero + 0x80) std::abort();
  const uint64_t off = uint64_t(ci) - ts::Oracle::get().exe.base;
  switch (off) {
    case 0xad68900: val(1, 1); return c.hasRateWin ? &c.rateWin : nullptr;
    case 0xc22b320: return &c.mover;
    case 0xba9e3a0: return c.graph;
    case 0xc24eb60: val(1, 6); return c.hasManager ? &c.manager : nullptr;
  }
  std::abort();
}
MSABI Vec3* s_vel(Mover*, Vec3* out, bool b) {
  if (!b) std::abort();
  val(1, 2);
  *out = c.vel;
  return out;
}
MSABI const Vec3* s_pos(void* a) {
  if (a == c.target) { val(1, 3); return &c.tpos; }
  if (a == c.hero) { val(1, 5); return &c.hpos; }
  std::abort();
}
MSABI Vec3* s_loc(void* l, Vec3* out) {
  if (l != c.loc) std::abort();
  val(1, 4);
  *out = c.lpos;
  return out;
}
MSABI float s_time(void* g, uint32_t layer) {
  if (g != c.graph || layer) std::abort();
  val(1, 7);
  return c.animTime;
}
MSABI void* s_root(void* g, uint8_t* out, float t0, float t1) {
  if (g != c.graph) std::abort();
  val(1, 8);
  valf(1, t0);
  valf(1, t1);
  std::memset(out, 0, 0x20);
  std::memcpy(out + 0x14, &c.root, 12);
  return out;
}
float setRate;
bool setCalled;
MSABI void s_rate(void* g, float r, uint32_t layer) {
  if (g != c.graph || layer) std::abort();
  setCalled = true;
  setRate = r;
}
struct Env final : RateScaleEnv {
  bool RateWindow() override {
    val(0, 1);
    return c.hasRateWin;
  }
  Vec3 MoverVelocity() override {
    val(0, 2);
    return c.vel;
  }
  Vec3 TargetPosition() override {
    val(0, 3);
    return c.tpos;
  }
  Vec3 LocationPos() override {
    val(0, 4);
    return c.lpos;
  }
  Vec3 HeroPosition() override {
    val(0, 5);
    return c.hpos;
  }
  bool Manager(uint32_t* f) override {
    val(0, 6);
    if (!c.hasManager) return false;
    std::memcpy(f, c.manager.b + 0xbb4, 4);
    return true;
  }
  float AnimTime() override {
    val(0, 7);
    return c.animTime;
  }
  Vec3 AnimRootDelta(float t0, float t1) override {
    val(0, 8);
    valf(0, t0);
    valf(0, t1);
    return c.root;
  }
  Mat4 HeroMatrix() override {
    if (c.heroHasM) return c.heroM;
    return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  }
};
}  // namespace

int main() {
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  o.exe.patch_jump(0x29bd860, reinterpret_cast<const void*>(&s_find));
  o.exe.patch_jump(0x29bea20, reinterpret_cast<const void*>(&s_find));
  o.exe.patch_jump(0x378800, reinterpret_cast<const void*>(&s_pos));
  o.exe.patch_jump(0x2afa310, reinterpret_cast<const void*>(&s_loc));
  o.exe.patch_jump(0x28cc750, reinterpret_cast<const void*>(&s_time));
  o.exe.patch_jump(0x28cbd60, reinterpret_cast<const void*>(&s_root));
  o.exe.patch_jump(0x28ce590, reinterpret_cast<const void*>(&s_rate));
  Mat4& ident = o.exe.ref<Mat4>(0xa019980);
  ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  moverVtbl[16] = reinterpret_cast<const void*>(&s_vel);
  c.mover.vtbl = moverVtbl;
  auto fn = o.fn<MSABI bool (*)(void*, void*, float, void*)>(0x1248fc0);
  ts::Checker check{"state_rate_scale_oracle"};
  Rng r;
  Env e;
  uint64_t set = 0, viaRoot = 0;
  for (uint64_t i = 0; i < 300000; ++i) {
    std::memset(c.hero, 0, sizeof c.hero);
    const uint16_t list = r.next() & 1 ? 1 : 0;
    std::memcpy(c.hero + 0x88, &list, 2);
    c.heroHasM = r.next() % 4 != 0;
    for (int k = 0; k < 4; ++k) c.heroM.r[k] = {r.number(), r.number(), r.number(), 0.0f};
    void* mp = c.heroHasM ? static_cast<void*>(&c.heroM) : nullptr;
    std::memcpy(c.hero, &mp, 8);
    c.hasRateWin = r.next() & 1;
    c.hasManager = r.next() & 1;
    const uint32_t fbb4 = r.next() % 3 == 0 ? 1u : 0u;
    std::memcpy(c.manager.b + 0xbb4, &fbb4, 4);
    c.vel = r.vec();
    c.tpos = r.vec();
    c.lpos = r.vec();
    c.hpos = r.vec();
    c.root = r.vec();
    c.animTime = r.number();
    const bool hasTarget = r.next() % 6 != 0;
    const bool hasLoc = r.next() & 1;
    const float t = r.next() % 5 ? float(r.next() % 200) * 0.01f : r.number();
    c.log[0].clear();
    c.log[1].clear();
    c.rateWin.b[0x158] = 7;
    setCalled = false;
    const bool want = fn(c.hero, hasTarget ? c.target : nullptr, t, hasLoc ? c.loc : nullptr);
    const uint8_t winAfter = c.rateWin.b[0x158];
    const bool wantSet = setCalled;
    const float wantRate = setRate;
    float gotRate = 0.0f;
    const bool got = RateScaleToMatchIncomingSpeed(hasTarget, t, hasLoc, &gotRate, e);
    check.eq_u32(got, want, "result", i);
    check.eq_u32(got, wantSet, "rate set", i);
    if (want) check.eq_u32(std::bit_cast<uint32_t>(gotRate), std::bit_cast<uint32_t>(wantRate), "rate", i);
    check.eq_u32(winAfter, (want && c.hasRateWin) ? 0u : 7u, "rate window +0x158", i);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(c.log[0].data()), c.log[0].size() * 4},
                   {reinterpret_cast<const uint8_t*>(c.log[1].data()), c.log[1].size() * 4}, "calls", i);
    set += want;
    viaRoot += want && c.hasManager && !fbb4;
    if (check.failed >= 20) return check.report();
  }
  std::printf("300000 cases; rate set %llu (from the clip root %llu)\n", (unsigned long long)set,
              (unsigned long long)viaRoot);
  return check.report();
}
