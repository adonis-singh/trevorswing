// Oracle test of port/melee/just_frame.cpp against Spider-Man2.exe (docs/re/just-frame.md): Hero::HeroJustFrameTracker's move start 0xfac120, its update
// 0xfac310 (the presses' rings and the judgement), its tick 0xfac790 (the timed impact's event, the impact's mark 0xaf8410 and the web strike's condition
// 0xfc2f60) and its AttackFailedEvent handler 0xfac0a0. The originals run on random tracker images (rings in any state, record times around the clock, NaN and
// infinite times and timers included), moves, impact components and clocks; the engine callees are stubs: the handle resolve 0x29bd7b0, the move 0xfbe2c0,
// the two input reads 0x1056720 / 0x1056290, the melee config 0x10b7370, the target 0x28a8970, the event post 0x2a3eea0 (with 0x29ba730), the mark 0xaf8410,
// the conditions 0xfc2f60 / 0xfc36d0, the component lookups 0x29bd860 / 0x29bea20 and the user config 0xfb9dc0 (absent: no suit flash; +0x240 is kept at 0).
// Compared: the tracker's image with its records, the event posts, the marks and the condition calls.
// Usage: just_frame_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "common.h"
#include "msm2/just_frame.h"
#include "oracle.h"

using namespace msm2::justframe;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

alignas(16) uint8_t g_comp[2][kSize], g_input[0x10], g_mgr[0x80], g_impact[0x1190], g_move[0x1c0], g_def[0x300], g_cfg[0x700], g_target[0x100], g_hero[0x100], g_cond[0x10];
bool g_moveOk, g_impactOk, g_targetOk, g_condOk, g_pressed[kButtons];
float g_since[kButtons];
struct Log {
  int posts = 0, marks = 0, conds = 0, clears = 0;
  uint32_t event = 0, markIndex = 0;
  bool operator==(const Log&) const = default;
} g_exe;
int g_err;

int ButtonOf(uint32_t id) { return id == 0x2221b6d3 ? 0 : id == 0x5f911068 ? 1 : id == 0xd69724b0 ? 2 : -1; }
// 0x29bd7b0(handle*): the tracker's +0x4c input, +0x50 manager, +0x48 owner; the manager's +0x60 impact component.
MSABI void* s_resolve(void* h) {
  for (int k = 0; k < 2; k++) {
    if (h == g_comp[k] + 0x4c) return g_input;
    if (h == g_comp[k] + 0x50) return g_mgr;
    if (h == g_comp[k] + 0x48) return g_hero;
  }
  if (h == g_mgr + 0x60) return g_impactOk ? g_impact : nullptr;
  g_err = __LINE__;
  return nullptr;
}
MSABI void* s_move(uint32_t* h) { return *h && g_moveOk ? g_move : nullptr; }
MSABI uint8_t s_pressed(void* input, uint32_t id, float window, uint8_t a4, uint8_t a5) {
  if (input != g_input || ButtonOf(id) < 0 || window != 0.0f || a4 != 1 || a5 != 1) return g_err = __LINE__, 0;
  return g_pressed[ButtonOf(id)];
}
MSABI float s_since(void* input, uint32_t id) {
  if (input != g_input || ButtonOf(id) < 0) return g_err = __LINE__, 0.0f;
  return g_since[ButtonOf(id)];
}
MSABI void* s_config(void* mgr) { return mgr == g_mgr ? g_cfg : (g_err = __LINE__, nullptr); }
MSABI void* s_target(void* h) { return h == g_move + 0x60 ? (g_targetOk ? g_target : nullptr) : (g_err = __LINE__, nullptr); }
MSABI uint32_t* s_handle(void*, uint32_t* out) { return *out = 0x1234, out; }  // 0x29ba730: the component's actor handle
MSABI void s_post(void*, uint32_t event, uint32_t actor) {
  g_exe.posts++, g_exe.event = event;
  if (actor != 0x1234) g_err = __LINE__;
}
MSABI void s_mark(void* impact, uint32_t index) {
  if (impact != g_impact) g_err = __LINE__;
  g_exe.marks++, g_exe.markIndex = index;
}
MSABI void* s_lookup(void*, void*) { return g_condOk ? g_cond : nullptr; }
MSABI void s_cond(void* c, uint32_t id) {
  if (c != g_cond || id != 0x12) g_err = __LINE__;
  g_exe.conds++;
}
MSABI void s_clear(void* c, uint32_t id) {
  if (c != g_cond || id != 0x12) g_err = __LINE__;
  g_exe.clears++;
}
MSABI void* s_null(void*) { return nullptr; }

struct OracleEnv final : Env {
  double now, dt, scale;
  double Now() override { return now; }
  double FrameDt() override { return dt; }
  double TimeScale() override { return scale; }
  bool Pressed(int b) override { return g_pressed[b]; }
  float SinceConsumed(int b) override { return g_since[b]; }
  const uint8_t* Move(uint32_t h) override { return h && g_moveOk ? g_move : nullptr; }
  const uint8_t* ImpactComponent() override { return g_impactOk ? g_impact : nullptr; }
  float WindowTime() override { return get<float>(g_cfg, 0x6f4); }
};

// The two images hold pointers into themselves (the rings' storage, the judged record): compared with those taken as offsets.
bool SameImage(std::vector<size_t>* where) {
  bool same = true;
  for (size_t o = 0x58; o < kSize; o++) {
    bool pointer = o == kJudged;
    for (int b = 0; b < kButtons; b++) pointer = pointer || o == kRing + kRingSize * size_t(b) + 0x10;
    if (pointer) {
      const uint64_t a = get<uint64_t>(g_comp[0], o), p = get<uint64_t>(g_comp[1], o);
      const uint64_t ra = a ? a - reinterpret_cast<uint64_t>(g_comp[0]) : ~0ull, rp = p ? p - reinterpret_cast<uint64_t>(g_comp[1]) : ~0ull;
      if (ra != rp) same = false, where->push_back(o);
      o += 7;
    } else if (g_comp[0][o] != g_comp[1][o]) {
      same = false, where->push_back(o);
    }
  }
  return same;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"just_frame_oracle"};
  Rng r(53);
  const auto& e = o.exe;
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x1056720, (const void*)&s_pressed);
  e.patch_jump(0x1056290, (const void*)&s_since);
  e.patch_jump(0x10b7370, (const void*)&s_config);
  e.patch_jump(0x28a8970, (const void*)&s_target);
  e.patch_jump(0x29ba730, (const void*)&s_handle);
  e.patch_jump(0x2a3eea0, (const void*)&s_post);
  e.patch_jump(0xaf8410, (const void*)&s_mark);
  e.patch_jump(0x29bd860, (const void*)&s_lookup);
  e.patch_jump(0x29bea20, (const void*)&s_lookup);
  e.patch_jump(0xfc2f60, (const void*)&s_cond);
  e.patch_jump(0xfc36d0, (const void*)&s_clear);
  e.patch_jump(0xfb9dc0, (const void*)&s_null);
  const auto oStart = o.fn<MSABI void (*)(void*, uint32_t)>(0xfac120);
  const auto oUpdate = o.fn<MSABI void (*)(void*)>(0xfac310);
  const auto oTick = o.fn<MSABI void (*)(void*, float)>(0xfac790);
  const auto oEnded = o.fn<MSABI void (*)(void*, const void*)>(0xfac0a0);
  double& now = e.ref<double>(0xc10e6f8);
  double& frameDt = e.ref<double>(0xc10e6e8);
  double& timeScale = e.ref<double>(0xc10e6a0);

  int counts[4] = {}, judged[3] = {}, timedPosts = 0, pushes = 0, windows = 0, closes = 0;
  OracleEnv env;
  for (int i = 0; i < n; i++) {
    // ---- the clock and the tracker
    now = r.chance(3) ? double(r.f(100.0f)) : double(r.uni(1.0f, 500.0f)) + double(r.uni(0.0f, 1.0f));
    frameDt = r.chance(5) ? double(r.f(1.0f)) : double(r.uni(0.001f, 0.05f));
    timeScale = r.chance(10) ? double(r.f(2.0f)) : r.chance(70) ? 1.0 : double(r.uni(0.05f, 1.5f));
    env.now = now, env.dt = frameDt, env.scale = timeScale;
    uint8_t* c = g_comp[0];
    for (size_t b = 0; b < kSize; b++) c[b] = uint8_t(r.next());
    Init(c);
    put<uint8_t*>(c, 0x10, g_hero);  // the component's actor (its component lists are the lookups' stubs)
    for (int b = 0; b < kButtons; b++) {
      uint8_t* ring = c + kRing + kRingSize * size_t(b);
      const uint16_t count = uint16_t(r.next() % 9);
      put<uint16_t>(ring, 0, uint16_t(r.next() % 8));
      put<uint16_t>(ring, 4, count);
      for (int j = 0; j < 8; j++) {
        uint8_t* rec = c + kRecords + (size_t(b) * 8 + size_t(j)) * kRecordSize;
        // presses around the clock, at it, and odd ones
        const double t = r.chance(4) ? double(r.f(100.0f)) : r.chance(15) ? now : now - double(r.uni(-0.05f, 0.6f));
        put<double>(rec, 0, t);
        put<int32_t>(rec, 8, r.chance(70) ? 0 : int32_t(r.next() % 4));
      }
      g_pressed[b] = r.chance(30);
      g_since[b] = r.chance(8) ? r.f(2.0f) : r.chance(30) ? 0.0f : r.uni(0.0f, 1.0f);
    }
    put<uint32_t>(c, kMove, r.chance(85) ? uint32_t(r.next() | 1) : 0);
    put<double>(c, kStart, r.chance(4) ? double(r.f(100.0f)) : now - double(r.uni(-0.02f, 0.8f)));
    put<double>(c, kUpdated, now - frameDt);
    put<float>(c, kTimer, r.chance(8) ? r.f(1.0f) : r.chance(50) ? -1.0f : r.uni(0.0f, 0.2f));
    put<int32_t>(c, kImpact, int32_t(r.next() % 5) - 1);
    put<float>(c, kFlash, r.chance(50) ? 0.0f : -r.uni(0.0f, 1.0f));
    const int judgedAt = int(r.next() % 26);  // a record, or none
    put<uint8_t*>(c, kJudged, judgedAt < 24 ? c + kRecords + size_t(judgedAt) * kRecordSize : nullptr);
    put<uint32_t>(c, kButton, uint32_t(r.next() % 3));
    c[kFromWebLine] = r.chance(20), c[kEnabled] = r.chance(85);
    // ---- the move, its def, the impact component, the config
    for (uint8_t& b : g_move) b = uint8_t(r.next());
    for (uint8_t& b : g_def) b = uint8_t(r.next());
    put<const uint8_t*>(g_move, 0x90, g_def);
    put<int32_t>(g_move, 0x68, r.chance(75) ? 1 : int32_t(r.next() % 4) - 1);
    g_move[0x19c] = r.chance(70), g_def[0x2cc] = r.chance(70);
    put<int32_t>(g_impact, 0x1184, int32_t(r.next() % 6) - 1);
    put<float>(g_cfg, 0x6f4, r.chance(8) ? r.f(1.0f) : r.uni(0.0f, 0.6f));
    g_moveOk = r.chance(90), g_impactOk = r.chance(92), g_targetOk = r.chance(85), g_condOk = r.chance(85);
    std::memcpy(g_comp[1], g_comp[0], kSize);
    for (size_t off : {kJudged, kRing + 0x10, kRing + kRingSize + 0x10, kRing + 2 * kRingSize + 0x10}) {
      const uint64_t p = get<uint64_t>(g_comp[0], off);
      if (p) put<uint64_t>(g_comp[1], off, p - reinterpret_cast<uint64_t>(g_comp[0]) + reinterpret_cast<uint64_t>(g_comp[1]));
    }
    g_exe = Log{};
    Log port;
    uint8_t* x = g_comp[0];  // the exe's
    uint8_t* p = g_comp[1];  // the port's
    const int which = int(r.next() % 10);
    std::vector<size_t> where;
    if (which < 2) {
      counts[0]++;
      const uint32_t move = uint32_t(r.next());
      oStart(x, move);
      Start(p, move, env);
      k.eq_u32(SameImage(&where), 1, "0xfac120 image", uint64_t(i));
    } else if (which < 7) {
      counts[1]++;
      const uint16_t before[3] = {get<uint16_t>(p, kRing + 4), get<uint16_t>(p, kRing + kRingSize + 4), get<uint16_t>(p, kRing + 2 * kRingSize + 4)};
      const float timerBefore = get<float>(p, kTimer);
      oUpdate(x);
      Update(p, env);
      k.eq_u32(SameImage(&where), 1, "0xfac310 image", uint64_t(i));
      for (int b = 0; b < kButtons; b++) pushes += g_pressed[b];
      (void)before;
      if (const uint8_t* rec = get<const uint8_t*>(p, kJudged)) judged[std::min(get<int32_t>(rec, 8), 2)]++;
      windows += get<float>(p, kTimer) > 0.0f && !(timerBefore > 0.0f);
    } else if (which < 9) {
      counts[2]++;
      const float dt = r.uni(0.0f, 0.05f);
      oTick(x, dt);
      const Timed t = Tick(p, env);
      if (t.timed) port.posts = 1, port.event = kTimedImpactEvent;
      if (t.timed && t.oneTarget && g_targetOk && g_impactOk) port.marks = 1, port.markIndex = uint32_t(t.impact);
      if (t.timed && t.webStrike && g_targetOk && g_condOk) port.conds = 2;
      k.eq_u32(SameImage(&where), 1, "0xfac790 image", uint64_t(i));
      k.eq_u32(uint32_t(port == g_exe), 1, "0xfac790 posts, marks and conditions", uint64_t(i));
      timedPosts += t.timed;
    } else {
      counts[3]++;
      uint8_t msg[0x140] = {};
      const uint32_t move = r.chance(60) ? get<uint32_t>(p, kMove) : uint32_t(r.next());
      const int32_t kind = int32_t(r.next() % 9) - 1;
      put<uint32_t>(msg, 0x13c, move), put<int32_t>(msg, 0x138, kind);
      oEnded(x, msg);
      const bool closed = AttackFailed(p, move, kind);
      // 0xfac250: the condition's removal on the target (a move with a target that resolves) and on the hero
      if (closed && g_moveOk) port.clears = (get<int32_t>(g_move, 0x68) > 0 && g_targetOk && g_condOk) + (g_condOk ? 1 : 0);
      k.eq_u32(SameImage(&where), 1, "0xfac0a0 image", uint64_t(i));
      k.eq_u32(uint32_t(port == g_exe), 1, "0xfac0a0 condition removals", uint64_t(i));
      closes += closed;
    }
    if (!where.empty() && k.failed < 12) {
      std::fprintf(stderr, "case %d (kind %d): differs at", i, which);
      for (size_t w : where) std::fprintf(stderr, " +0x%zx", w);
      std::fprintf(stderr, "\n");
    }
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_err);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d 0xfac120, %d 0xfac310 (%d presses pushed, %d windows opened, judged timed %d / missed %d), %d 0xfac790 (%d timed impacts), %d 0xfac0a0 (%d closed)\n",
               n, counts[0], counts[1], pushes, windows, judged[1], judged[2], counts[2], timedPosts, counts[3], closes);
  return k.report();
}
