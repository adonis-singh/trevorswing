// HeroStateJumpLocal vf19 0x12e9910 and vf45 0x12ed170 (port/abilities/dive.cpp JumpCanDive, JumpDiveUpdate,
// DiveInput; spec jump_dive.spec). Every recorded vf19 call is replayed from its dumped TM +0x7c0, mover height and
// driver +0x29c with the time in phase, time in state and processor +0x3a4 recorded inside it, and its answer
// compared. Every recorded vf45 call is replayed from the 0x3a0-byte driver at entry, with the HeroButtonCache dumped
// at entry answering the dive input (compared with the recorded 0x12d4a10) and the calls recorded inside it answering
// the rest; the driver at return is compared whole. Every recorded TM_ClearDiveState 0x1136110 is replayed on the
// dumped TM and the whole TM compared.
#include <deque>

#include "../zip/zip_common.h"
#include "msm2/abilities_dive.h"
#include "msm2/buttons.h"
#include "msm2/tm_update.h"

using namespace msm2;

namespace {

constexpr uint32_t kDriverSize = 0x3a0;
constexpr float kMinHeight = 16.0f;  // .data 0x99c1880

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

struct Env final : abilities::JumpDiveEnv {
  uint64_t frame = 0;
  bool hasInput = false;
  input::ButtonCache in{};
  double now = 0.0;
  float height = 0.0f;
  std::deque<float> tip, tis, p3a4;
  int nTip = 0, nProc = 0;

  static float pop(std::deque<float>& q, const char* what, uint64_t frame) {
    if (q.empty()) fail(what, frame);
    const float v = q.front();
    q.pop_front();
    return v;
  }
  float ProcessorF3a4() override {
    nProc++;
    return pop(p3a4, "0x119f3f0 not recorded", frame);
  }
  void ProcessorSetDive() override { fail("ProcessorSetDive from the jump dive", frame); }
  bool HasInput() override { return hasInput; }
  bool Pressed(uint32_t action, float window) override {
    return input::ButtonPressed(in, action, window, false, false, now);
  }
  bool Held(uint32_t action, float minHold, float maxAge, bool mode) override {
    return input::ButtonHeld(in, action, minHold, maxAge, mode, false, now);
  }
  float HoldTime(uint32_t action) override { return input::ButtonHoldTime(in, action, now); }
  float TimeInState() override { return pop(tis, "TimeInState not recorded", frame); }
  float HeightAboveGround() override { return height; }
  void DiveEnterEffects() override { fail("DiveEnterEffects from the jump dive", frame); }
  float TimeInPhase() override {
    nTip++;
    return pop(tip, "TimeInPhase not recorded", frame);
  }
};

float heightOf(const ts::Call& c) {
  auto h = c.pre_dump("height");
  return h.size() == 4 ? ts::at<float>(h, 0) : 0.0f;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"jump_dive"};
  uint64_t n19 = 0, n19true = 0, n45 = 0, nInput = 0, nLatch = 0, nBoost = 0, nClear = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("jd_vf45")) {
      std::printf("%s: skipped, recorded without jump_dive.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    auto v19s = rec.calls("jd_vf19"), tips = rec.calls("jd_tip"), tiss = rec.calls("jd_tis"),
         procs = rec.calls("jd_proc"), inputs = rec.calls("jd_input");
    auto fill = [&](Env& e, const ts::Call& c) {
      for (auto* k : zt::inner_all(rec, tips, c)) e.tip.push_back(k->post_regs().xmm_f(0));
      for (auto* k : zt::inner_all(rec, tiss, c)) e.tis.push_back(k->post_regs().xmm_f(0));
      for (auto* k : zt::inner_all(rec, procs, c)) e.p3a4.push_back(ts::at<float>(k->post_dump("p3a4"), 0));
    };
    // 0x119f3f0 is called right after TimeInPhase; the port reads processor +0x3a4 only where it compares it.
    auto drained = [&](const Env& e, uint64_t frame) {
      chk.eq_u32((uint32_t)(e.tip.size() + e.tis.size()), 0, "recorded calls left over", frame);
      chk.eq_u32((uint32_t)(e.nProc + e.p3a4.size()), (uint32_t)e.nTip, "processor reads", frame);
    };

    for (auto& c : v19s) {
      if (!c.post) continue;
      Env e;
      e.frame = c.frame;
      e.height = heightOf(c);
      fill(e, c);
      const bool r = abilities::JumpCanDive(ts::at<float>(c.pre_dump("f29c"), 0),
                                            ts::at<uint32_t>(c.pre_dump("tm7c0"), 0), kMinHeight, e);
      chk.eq_u32(r, (uint32_t)(c.post_regs().rax & 0xff), "vf19", c.frame);
      drained(e, c.frame);
      n19++;
      n19true += r;
    }

    for (auto& c : rec.calls("jd_vf45")) {
      if (!c.post) continue;
      auto pre = c.pre_dump("drv"), want = c.post_dump("drv");
      if (pre.size() != kDriverSize || want.size() != kDriverSize) fail("driver dump", c.frame);
      std::vector<uint8_t> drv(pre.begin(), pre.end());
      Env e;
      e.frame = c.frame;
      e.now = ts::at<double>(c.pre_dump("clock"), 0x18);
      auto in = c.pre_dump("input");
      e.hasInput = in.size() >= sizeof e.in.b;
      if (e.hasInput) std::memcpy(e.in.b, in.data(), sizeof e.in.b);
      const uint8_t trk76d = c.pre_dump("trk")[0];
      uint32_t tm7c0 = 0;
      auto inner19 = zt::inner_all(rec, v19s, c);
      if (inner19.size() > 1) fail("two vf19 calls in one vf45", c.frame);
      if (inner19.size() == 1) {
        tm7c0 = ts::at<uint32_t>(inner19[0]->pre_dump("tm7c0"), 0);
        e.height = heightOf(*inner19[0]);
      }
      fill(e, c);
      auto inputCalls = zt::inner_all(rec, inputs, c);
      if (inputCalls.size() > 1) fail("two dive inputs in one vf45", c.frame);
      if (inputCalls.size() == 1) {
        chk.eq_u32(abilities::DiveInput(trk76d, e), (uint32_t)(inputCalls[0]->post_regs().rax & 0xff), "dive input",
                   c.frame);
        nInput++;
      }
      uint8_t f374 = drv[0x374];
      float gravity = ts::at<float>(pre, 0x24c);
      abilities::JumpDiveUpdate(f374, gravity, ts::at<float>(pre, 0x25c), ts::at<float>(pre, 0x29c), trk76d, tm7c0,
                                kMinHeight, e);
      drv[0x374] = f374;
      std::memcpy(drv.data() + 0x24c, &gravity, 4);
      char what[32];
      for (uint32_t off = 0; off < kDriverSize; off++) {
        std::snprintf(what, sizeof what, "driver +0x%x", off);
        chk.eq_u32(drv[off], want[off], what, c.frame);
      }
      drained(e, c.frame);
      n45++;
      nLatch += !pre[0x374] && want[0x374];
      nBoost += ts::at<float>(want, 0x24c) != ts::at<float>(pre, 0x24c);
    }

    if (!rec.hook_by_name("jd_cleardive")) continue;
    for (auto& c : rec.calls("jd_cleardive")) {
      if (!c.post) continue;
      auto pre = c.pre_dump("tm"), want = c.post_dump("tm");
      if (pre.size() != sizeof(state::TransitionManager) || want.size() != pre.size()) fail("tm dump", c.frame);
      state::TransitionManager tm;
      std::memcpy(&tm, pre.data(), sizeof tm);
      state::TmClearDiveState(tm);
      const auto* got = reinterpret_cast<const uint8_t*>(&tm);
      char what[32];
      for (uint32_t off = 0; off < sizeof tm; off++) {
        std::snprintf(what, sizeof what, "tm +0x%x", off);
        chk.eq_u32(got[off], want[off], what, c.frame);
      }
      nClear++;
    }
  }
  std::printf("jump_dive: %llu vf19 (%llu true), %llu vf45 (%llu dive inputs, %llu latched, %llu gravity boosts), "
              "%llu TM_ClearDiveState\n",
              (unsigned long long)n19, (unsigned long long)n19true, (unsigned long long)n45,
              (unsigned long long)nInput, (unsigned long long)nLatch, (unsigned long long)nBoost,
              (unsigned long long)nClear);
  return chk.report();
}
