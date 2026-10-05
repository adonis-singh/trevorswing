// Oracle test of 0x119fb80, the air side of the anim transition window (port/state/transition_window_air.cpp), on
// random windows, times, requests and callee answers: 0x119fb80 runs from Spider-Man2.exe with 0x14568e0, the
// request constructors 0x1134ee0 / 0x1134e30 / 0xf3b840 real and as logging stubs TimeInPhase 0x3673d20, the layer
// check 0x3673dc0, the combat query 0xfc9d20 / 0xfc5590 / 0xfc7740 / 0x10b6c30 / 0xfbe2c0, the TM stamp 0x113df70,
// the anim tag 0x28f3ac0, the override key 0x28d2480 / 0x28b6720, the mover's vf+0x80 and every TM slot it calls.
// Compares results and the call logs (with the requests' bytes the exe writes). DUMP=1 prints the first differing
// pair of logs and stops. Needs the game files.
// Usage: state_transition_window_air_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/transition_window_air.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.05f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}

enum Call : uint32_t {
  kTip, kEnded, kCombatOn, kCombat, kAttack, kKind, kVel, kF6dc, kTag, kKey, kStamp, kSwim, k1c0, kParry, kRoll,
  kMelee, k1f8, k688, k98, k170, k260, k4b0, k140, kYank, kZip, kJump, kPerch, kSwing, kFall, kIdle,
};
constexpr int kSlots = 0x720 / 8;

struct Ctx {
  std::vector<uint8_t> log[2];
  bool ans[kSlots];  // TM slot answers by vf offset / 8
  float tip, f6dc, combatStart;
  bool ended, hasCombat, combatOn, combatHit, hasActor, hasKey;
  int32_t combatKind;
  uint32_t tag[2], key;
  int tagCall;
  Vec3 vel, row2;
  float scale;
  const void* tmVt[kSlots] = {};
  const void* drvVt[0x20] = {};
  const void* moverVt[0x20] = {};
  alignas(16) uint8_t tm[0xc00] = {}, drv[0x200] = {}, cache[0x300] = {}, mover[0x700] = {}, actor[0x10] = {},
                      xform[0x80] = {}, graph[0x200] = {}, combat[0x100] = {}, kindObj[0xb0] = {}, m178[0x10] = {};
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
bool slot(int who, uint32_t vf, Call id) { return val(who, id), c.ans[vf / 8]; }

// The request bytes 0x119fb80 writes: the SwingJumpData without its unwritten +0x3f, the FallRequest without the
// bytes 0x1134e30 leaves (0xfa5480's +0x15..+0x17 and +0x55..+0x57, +0x99 bits 4-7, +0x9a..), the SwingRequest
// without +0x36.
void logJump(int who, const SwingJumpData& d) {
  uint8_t b[sizeof d];
  std::memcpy(b, &d, sizeof d);
  b[0x3f] = 0;
  put_bytes(who, b, sizeof b);
}
void logFall(int who, const FallRequest* r) {
  val(who, uint8_t(r != nullptr));
  if (!r) return;
  uint8_t b[sizeof *r];
  std::memcpy(b, r, sizeof *r);
  std::memset(b + 0x15, 0, 3);
  std::memset(b + 0x55, 0, 3);
  b[0x99] &= 0xf;
  std::memset(b + 0x9a, 0, sizeof b - 0x9a);
  put_bytes(who, b, sizeof b);
}

// ---- the original's callees ----
MSABI float s_tip(void* d, uint32_t layer) { return need(d == c.drv && layer == 0), val(1, kTip), c.tip; }
MSABI bool s_ended(void* d, uint32_t layer) { return need(d == c.drv && layer == 0), val(1, kEnded), c.ended; }
MSABI bool s_combatOn(void* comp) { return need(comp == c.combat), val(1, kCombatOn), c.combatOn; }
MSABI void s_combatInit(uint8_t*) {}
MSABI bool s_combatQuery(void* comp, uint8_t* buf, uint64_t a, uint64_t b, uint64_t d, uint32_t e, uint64_t f) {
  need(comp == c.combat && !a && !b && !d && !e && !f);
  val(1, kCombat);
  put(buf + 4, c.combatStart);
  return c.combatHit;
}
MSABI void s_attack(void* m) { need(m == c.m178), val(1, kAttack); }
MSABI const void* s_kindObj(uint8_t*) { return val(1, kKind), put(c.kindObj + 0xac, c.combatKind), c.kindObj; }
MSABI const Vec3* s_vel(void* m, Vec3* out, uint8_t ex) {
  need(m == c.mover && ex == 1);
  val(1, kVel);
  *out = c.vel;
  return out;
}
MSABI uint32_t s_tag(void* g, uint32_t key) {
  need(g == c.graph + 0x158 && key == 0x3b8958d4);
  val(1, kTag);
  return c.tag[c.tagCall++ & 1];
}
MSABI void* s_handle(void* g, uint32_t* out, uint64_t z) {
  need(g == c.graph + 0x70 && z == 0);
  *out = 0x5a5a1234;
  return out;
}
MSABI const uint32_t* s_lookup(void* reg, uint32_t h) {
  need(reg == (void*)(ts::Oracle::get().exe.base + 0xba9da60) && h == 0x5a5a1234);
  val(1, kKey);
  return c.hasKey ? &c.key : nullptr;
}
MSABI void s_stamp(void* tm) { need(tm == c.tm), val(1, kStamp); }

MSABI bool t_swim(void* tm, uint32_t a, uint64_t b, uint64_t d) {
  return need(tm == c.tm && a == 0x7855324c && !b && !d), slot(1, 0x700, kSwim);
}
MSABI bool t_1c0(void* tm) { return need(tm == c.tm), slot(1, 0x1c0, k1c0); }
MSABI bool t_parry(void* tm, uint8_t a) { return need(tm == c.tm), val(1, kParry), val(1, a), c.ans[0xf8 / 8]; }
MSABI bool t_roll(void* tm, float w, uint64_t z, uint32_t flags) {
  need(tm == c.tm && z == 0);
  return val(1, kRoll), val(1, w), val(1, flags), c.ans[0xc8 / 8];
}
MSABI bool t_melee(void* tm, void*) { return need(tm == c.tm), slot(1, 0x168, kMelee); }
MSABI bool t_1f8(void* tm) { return need(tm == c.tm), slot(1, 0x1f8, k1f8); }
MSABI bool t_688(void* tm, uint32_t a, uint64_t b, uint64_t d) {
  return need(tm == c.tm && a == 2 && !b && !d), slot(1, 0x688, k688);
}
MSABI bool t_98(void* tm) { return need(tm == c.tm), slot(1, 0x98, k98); }
MSABI bool t_170(void* tm, float t) { return need(tm == c.tm), val(1, k170), val(1, t), c.ans[0x170 / 8]; }
MSABI bool t_260(void* tm, uint64_t a, uint8_t b) { return need(tm == c.tm && !a && b == 1), slot(1, 0x260, k260); }
MSABI bool t_4b0(void* tm) { return need(tm == c.tm), slot(1, 0x4b0, k4b0); }
MSABI bool t_140(void* tm, uint64_t a, uint64_t b, uint64_t d) {
  return need(tm == c.tm && !a && !b && !d), slot(1, 0x140, k140);
}
MSABI bool t_yank(void* tm) { return need(tm == c.tm), slot(1, 0x270, kYank); }
MSABI bool t_zip(void* tm, uint32_t m, uint32_t f04, uint64_t b) {
  need(tm == c.tm && m == 0x20 && !b);
  return val(1, kZip), val(1, f04), c.ans[0x3e0 / 8];
}
MSABI bool t_jump(void* tm, float w, uint64_t a, uint64_t b, uint32_t flags, const SwingJumpData* d, uint64_t e,
                  float f, uint32_t g) {
  need(tm == c.tm && !a && !b && flags == 0x800 && !e && f == -1.0f && g == 0xffffffff);
  val(1, kJump), val(1, w), logJump(1, *d);
  return c.ans[0xe0 / 8];
}
MSABI bool t_perch(void* tm, uint8_t a) { return need(tm == c.tm && a == 0), slot(1, 0x6d0, kPerch); }
void logSwing(int who, const SwingRequest& r) { put_bytes(who, &r, 0x36); }
MSABI bool t_swing(void* tm, const SwingRequest* r) {
  need(tm == c.tm);
  return val(1, kSwing), logSwing(1, *r), c.ans[0x3b8 / 8];
}
MSABI bool t_fall(void* tm, const Vec3* v, uint8_t force, const FallRequest* r) {
  need(tm == c.tm);
  val(1, kFall), val(1, *v), val(1, force), logFall(1, r);
  return c.ans[0xb0 / 8];
}
MSABI bool t_idle(void* tm, uint8_t force, uint8_t a3, uint8_t a4, uint8_t animFlag, uint32_t anim, const Vec3* dir,
                  float speed, uint8_t a9, uint8_t a10, uint8_t a11, uint8_t a12, float ease, uint8_t a14) {
  need(tm == c.tm && force == 1 && !a3 && !a4 && !animFlag && anim == 0xffffffff && !dir && speed == 1.0f && !a9 &&
       !a10 && !a11 && !a12 && ease == 0.0f && !a14);
  return val(1, kIdle), c.ans[0x68 / 8];
}

// ---- the port's env ----
struct Port final : AirTransitionEnv {
  float TimeInPhase() override { return val(0, kTip), c.tip; }
  bool LayerEnded() override { return val(0, kEnded), c.ended; }
  bool ModeB() override { return ts::Oracle::get().exe.ref<int32_t>(0xb220430) == 3; }
  bool CombatActive() override { return c.hasCombat && (val(0, kCombatOn), c.combatOn); }
  bool CombatQuery(float* start) override { return val(0, kCombat), *start = c.combatStart, c.combatHit; }
  void AttackStart() override { val(0, kAttack); }
  int32_t CombatKind() override { return val(0, kKind), c.combatKind; }
  Vec3 MoverVelocity() override { return val(0, kVel), c.vel; }
  float MoverF6dc() override { return c.f6dc; }
  uint32_t AnimTag(uint32_t key) override {
    need(key == 0x3b8958d4);
    return val(0, kTag), c.tag[c.tagCall++ & 1];
  }
  bool ActorForward(Vec3* row2, float* scale) override {
    if (!c.hasActor) return false;
    *row2 = c.row2, *scale = c.scale;
    return true;
  }
  const uint32_t* AnimOverrideKey() override { return val(0, kKey), c.hasKey ? &c.key : nullptr; }
  void TmStamp() override { val(0, kStamp); }

  bool Swim() override { return slot(0, 0x700, kSwim); }
  bool Tm1c0() override { return slot(0, 0x1c0, k1c0); }
  bool Parry(bool a) override { return val(0, kParry), val(0, uint8_t(a)), c.ans[0xf8 / 8]; }
  bool Roll(float w, uint32_t f) override { return val(0, kRoll), val(0, w), val(0, f), c.ans[0xc8 / 8]; }
  bool Melee() override { return slot(0, 0x168, kMelee); }
  bool Tm1f8() override { return slot(0, 0x1f8, k1f8); }
  bool Tm688() override { return slot(0, 0x688, k688); }
  bool Tm98() override { return slot(0, 0x98, k98); }
  bool Tm170(float t) override { return val(0, k170), val(0, t), c.ans[0x170 / 8]; }
  bool WebLineFire() override { return slot(0, 0x260, k260); }
  bool Tm4b0() override { return slot(0, 0x4b0, k4b0); }
  bool Tm140() override { return slot(0, 0x140, k140); }
  bool WebYank() override { return slot(0, 0x270, kYank); }
  bool WebZip(uint32_t f04) override { return val(0, kZip), val(0, f04), c.ans[0x3e0 / 8]; }
  bool Jump(float w, const SwingJumpData& d) override { return val(0, kJump), val(0, w), logJump(0, d), c.ans[0xe0 / 8]; }
  bool Perch() override { return slot(0, 0x6d0, kPerch); }
  bool Swing(const SwingRequest& r) override { return val(0, kSwing), logSwing(0, r), c.ans[0x3b8 / 8]; }
  bool Fall(const Vec3& v, bool force, const FallRequest* r) override {
    return val(0, kFall), val(0, v), val(0, uint8_t(force)), logFall(0, r), c.ans[0xb0 / 8];
  }
  bool Idle() override { return val(0, kIdle), c.ans[0x68 / 8]; }
};

float near(Rng& r, float t) {
  if (r.chance(5)) return ext(r);
  if (r.chance(10)) return t;
  return t + r.uni(-0.5f, 0.5f);
}

void randomWindow(Rng& r, TransitionWindow& w, float t) {
  for (float& s : w.start) s = near(r, t);
  w.end = near(r, t);
  w.lockFrom = r.chance(70) ? 1e30f : near(r, t);
  w.lockTo = r.chance(70) ? 1e30f : near(r, t);
  w.combo = near(r, t);
  w.mask = uint32_t(r.next());
}

float comp(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }

// A velocity for the fall's projection test: some on its |xz|^2 = 4 boundary, some inside, some outside.
Vec3 fallVel(Rng& r) {
  static const float edge[][2] = {{2.0f, 0.0f}, {0.0f, -2.0f}, {-2.0f, 0.0f}, {0.0f, 2.0f}};
  if (r.chance(10)) {
    const auto& e = edge[r.next() % 4];
    return {e[0], comp(r, -5, 5), e[1]};
  }
  if (r.chance(45)) return {comp(r, -1.5f, 1.5f), comp(r, -5, 5), comp(r, -1.5f, 1.5f)};
  return {comp(r, -8, 8), comp(r, -8, 8), comp(r, -8, 8)};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 500000;
  ts::Checker k{"state_transition_window_air_oracle"};
  Rng r(7);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x3673d20, (const void*)&s_tip},        {0x3673dc0, (const void*)&s_ended},
      {0xfc9d20, (const void*)&s_combatOn},    {0xfc5590, (const void*)&s_combatInit},
      {0xfc7740, (const void*)&s_combatQuery}, {0x10b6c30, (const void*)&s_attack},
      {0xfbe2c0, (const void*)&s_kindObj},     {0x28f3ac0, (const void*)&s_tag},
      {0x28d2480, (const void*)&s_handle},     {0x28b6720, (const void*)&s_lookup},
      {0x113df70, (const void*)&s_stamp},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  const std::pair<uint32_t, const void*> tmSlots[] = {
      {0x700, (const void*)&t_swim},   {0x1c0, (const void*)&t_1c0},   {0xf8, (const void*)&t_parry},
      {0xc8, (const void*)&t_roll},    {0x168, (const void*)&t_melee}, {0x1f8, (const void*)&t_1f8},
      {0x688, (const void*)&t_688},    {0x98, (const void*)&t_98},     {0x170, (const void*)&t_170},
      {0x260, (const void*)&t_260},    {0x4b0, (const void*)&t_4b0},   {0x140, (const void*)&t_140},
      {0x270, (const void*)&t_yank},   {0x3e0, (const void*)&t_zip},   {0xe0, (const void*)&t_jump},
      {0x6d0, (const void*)&t_perch},  {0x3b8, (const void*)&t_swing}, {0xb0, (const void*)&t_fall},
      {0x68, (const void*)&t_idle},
  };
  for (auto [off, fn] : tmSlots) c.tmVt[off / 8] = fn;
  c.moverVt[0x80 / 8] = (const void*)&s_vel;
  put64(c.drv, c.drvVt);
  put64(c.drv + 0x10, c.actor);
  put64(c.drv + 0x110, c.tm);
  put64(c.drv + 0x128, c.cache);
  put64(c.tm, c.tmVt);
  put64(c.mover, c.moverVt);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x50, c.graph);
  put64(c.cache + 0x178, c.m178);

  using Fn = MSABI bool (*)(void*, const TransitionWindow*, uint32_t, const AnimTransitionRequest*);
  auto orig = o.fn<Fn>(0x119fb80);
  Port port;
  int results = 0, combats = 0;
  for (int i = 0; i < n; ++i) {
    for (bool& a : c.ans) a = r.chance(i % 2 ? 15 : 3);
    c.tip = r.chance(5) ? ext(r) : r.uni(-0.5f, 2.0f);
    c.ended = r.chance(30);
    c.hasCombat = r.chance(40), c.combatOn = r.chance(60), c.combatHit = r.chance(60);
    c.combatStart = r.chance(30) ? -1.0f : near(r, c.tip);
    c.combatKind = int32_t(r.next() % 7);
    put64(c.cache + 0x208, c.hasCombat ? c.combat : nullptr);
    c.vel = fallVel(r);
    c.f6dc = r.chance(5) ? ext(r) : r.uni(-1.0f, 1.0f);
    put(c.mover + 0x6dc, c.f6dc);
    c.tag[0] = uint32_t(r.next());
    c.tag[1] = r.chance(50) ? 0x28320e0eu : uint32_t(r.next());
    c.tagCall = 0;
    c.hasActor = r.chance(85);
    c.row2 = {comp(r, -1, 1), comp(r, -1, 1), comp(r, -1, 1)};
    c.scale = r.chance(10) ? ext(r) : r.chance(10) ? 0.0f : r.uni(0.5f, 2.0f);
    put(c.xform + 0x20, c.row2);
    put(c.xform + 0x78, c.scale);
    put64(c.actor, c.hasActor ? c.xform : nullptr);
    c.hasKey = r.chance(50), c.key = uint32_t(r.next());
    const int32_t mode = r.chance(50) ? 3 : int32_t(r.next() % 5);
    o.exe.ref<int32_t>(0xb220430) = mode;
    const float defaultWindow = r.chance(80) ? 0.2f : r.uni(0.0f, 1.0f);
    o.exe.ref<float>(0x99e7aac) = defaultWindow;

    AnimTransitionRequest q;
    q.anim = uint32_t(r.next());
    q.f04 = r.chance(50) ? 0x3eu : uint32_t(r.next());
    q.window = r.chance(50) ? -1.0f : r.chance(10) ? ext(r) : r.uni(-0.5f, 1.0f);
    q.time = r.chance(50) ? -1.0f : r.chance(10) ? ext(r) : r.uni(-0.5f, 2.0f);
    q.jumpFlags = uint32_t(r.next());
    q.vel = fallVel(r);
    q.flags = uint8_t(r.next());
    q.f25 = uint8_t(r.next());
    const AnimTransitionRequest* qp = r.chance(60) ? &q : nullptr;
    const float t = qp && q.time >= 0.0f ? q.time : c.tip;
    TransitionWindow w;
    randomWindow(r, w, t);
    const uint32_t allow = r.chance(40) ? 0xffffffffu : r.chance(30) ? 0x1200u : uint32_t(r.next());

    for (auto& l : c.log) l.clear();
    c.tagCall = 0;
    const bool want = orig(c.drv, &w, allow, qp);
    c.tagCall = 0;
    const bool got = AirTransition(w, allow, qp, defaultWindow, port);
    k.eq_u32(got, want, "0x119fb80 result", i);
    if (!k.eq_bytes(c.log[0], c.log[1], "0x119fb80 calls", i) && getenv("DUMP")) {
      for (int who = 0; who < 2; ++who) {
        std::fprintf(stderr, who ? "exe : " : "port: ");
        for (uint8_t b : c.log[who]) std::fprintf(stderr, "%02x", b);
        std::fprintf(stderr, "\n");
      }
      std::fprintf(stderr, "allow %08x q %d flags %02x f25 %02x\n", allow, qp != nullptr, q.flags, q.f25);
      return 1;
    }
    results += want;
    combats += c.hasCombat && c.combatOn && (allow >> 10 & 1);
  }
  std::fprintf(stderr, "%d cases, %d true, %d with a combat query\n", n, results, combats);
  return k.report();
}
