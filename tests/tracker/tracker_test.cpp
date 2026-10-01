// HeroTraversalTracker (port/tracker/{fall_mode,momentum}.cpp, spec harness/hook/specs/testset/tracker.spec):
// every recorded SetFallMode 0xf329f0, SetReleaseBlend 0xf33110, FallMomentum 0xf2d8d0 and momentum reward
// 0xf37ca0 call, replayed from the tracker fields dumped at entry against the fields dumped at return. The anim
// tag hash SetFallMode sets on a mode change is checked against the recorded 0x28ce990 call. HeroSwingConfig
// +0xc00..+0xcc3 comes from the call's own 0x107dd00 return.
#include "../zip/zip_common.h"
#include "msm2/tracker.h"

using namespace msm2;
using namespace msm2::tracker;

namespace {

[[noreturn]] void fail(const char* what, uint64_t frame) {
  std::fflush(stdout);
  std::fprintf(stderr, "%s (frame %llu)\n", what, (unsigned long long)frame);
  std::abort();
}

struct RecHost final : TrackerHost {
  std::vector<uint32_t> tags;
  int events = 0;
  void FallModeTag(uint32_t hash) override { tags.push_back(hash); }
  void ReleaseEvent() override { events++; }
  float BonusSum(uint32_t) override { return 0.0f; }
};

void load_fall(Tracker& t, std::span<const uint8_t> d) {
  t.fallMode = ts::at<int32_t>(d, 0);
  t.fallArg = ts::at<int32_t>(d, 4);
  t.fallFlip = d[8];
  t.flip139 = d[9];
  t.flip13a = d[10];
}

void load_mom(Tracker& t, std::span<const uint8_t> d) {
  t.momentum = ts::at<float>(d, 0);
  t.momentumMin = ts::at<float>(d, 4);
  t.momentumWait = ts::at<float>(d, 8);
}

void eq_mom(ts::Checker& chk, const Tracker& t, std::span<const uint8_t> want, uint64_t f) {
  chk.eq_f32(t.momentum, ts::at<float>(want, 0), "+0x338", f);
  chk.eq_f32(t.momentumMin, ts::at<float>(want, 4), "+0x33c", f);
  chk.eq_f32(t.momentumWait, ts::at<float>(want, 8), "+0x340", f);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker fm{"tracker_fall_mode"}, rb{"tracker_release"}, mo{"tracker_momentum"};
  uint64_t nfm = 0, nchange = 0, ngated = 0, nrb = 0, nevent = 0, nfall = 0, nreward = 0, nrewardfall = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    const ts::HookDef* h = rec.hook_by_name("trk_bonus");
    if (!h) {
      std::printf("%s: skipped, recorded without tracker.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, fm, rb, mo);
    auto bonus = rec.calls("trk_bonus"), cfgs = rec.calls("GetHeroSwingConfig"), tags = rec.calls("anim_setvari");
    for (auto& c : bonus)
      if (zt::raw(rec, c.post, "comp")) fail("a 0xb6b7910 component in the bonus sum (not modelled)", c.frame);

    for (auto& c : rec.calls("zip_trk_329f0")) {
      const auto& r = c.pre_regs();
      const uint8_t flip = r.r9 & 0xff;
      if (flip > 1) fail("SetFallMode flip not a bool", c.frame);
      Tracker t;
      load_fall(t, c.pre_dump("trk"));
      t.flags76c = c.pre_dump("t76c")[0];
      RecHost host;
      SetFallMode(t, host, (int32_t)r.rdx, (int32_t)r.r8, flip != 0);
      auto want = c.post_dump("trk");
      fm.eq_u32((uint32_t)t.fallMode, ts::at<uint32_t>(want, 0), "+0x130 mode", c.frame);
      fm.eq_u32((uint32_t)t.fallArg, ts::at<uint32_t>(want, 4), "+0x134 arg", c.frame);
      fm.eq_u32(t.fallFlip | t.flip139 << 8 | t.flip13a << 16, want[8] | want[9] << 8 | want[10] << 16,
                "+0x138..+0x13a", c.frame);
      const bool gated = (t.flags76c & 0x40) && (int32_t)r.rdx != 3;
      if (!gated) fm.eq_f32(t.fall3e8, ts::at<float>(c.post_dump("t3e8"), 0), "+0x3e8", c.frame);
      std::vector<uint32_t> rec_tags;
      for (auto* x : zt::inner_all(rec, tags, c)) rec_tags.push_back((uint32_t)x->pre_regs().r8);
      fm.eq_u32((uint32_t)host.tags.size(), (uint32_t)rec_tags.size(), "anim tag calls", c.frame);
      for (size_t i = 0; i < std::min(host.tags.size(), rec_tags.size()); i++)
        fm.eq_u32(host.tags[i], rec_tags[i], "anim tag hash", c.frame);
      nfm++;
      ngated += gated;
      nchange += !host.tags.empty();
    }

    for (auto& c : rec.calls("zip_airtime")) {
      const auto& r = c.pre_regs();
      auto pb = c.pre_dump("blend"), pf = c.pre_dump("flags");
      Tracker t;
      t.blend3bc = ts::at<float>(pb, 0);
      t.blendMin = ts::at<float>(pb, 0xc);
      t.blendMax = ts::at<float>(pb, 0x10);
      t.flags76c = pf[0];
      t.flags76e = pf[2];
      t.flags770 = pf[4];
      RecHost host;
      SetReleaseBlend(t, host, r.xmm_f(1), r.xmm_f(2));
      auto wb = c.post_dump("blend"), wf = c.post_dump("flags");
      rb.eq_f32(t.blend3bc, ts::at<float>(wb, 0), "+0x3bc", c.frame);
      rb.eq_f32(t.blendMin, ts::at<float>(wb, 0xc), "+0x3c8 min", c.frame);
      rb.eq_f32(t.blendMax, ts::at<float>(wb, 0x10), "+0x3cc max", c.frame);
      rb.eq_u32(t.flags76e | t.flags770 << 8, wf[2] | wf[4] << 8, "+0x76e, +0x770", c.frame);
      nrb++;
      nevent += host.events;
    }

    auto config = [&](const ts::Call& c) {
      auto v = zt::inner_all(rec, cfgs, c);
      if (v.empty()) fail("no HeroSwingConfig call", c.frame);
      return zt::load<MomentumConfig>(v[0]->post_dump("mcfg"));
    };
    auto falls = rec.calls("trk_momentum");
    for (auto& c : falls) {
      const auto& r = c.pre_regs();
      Tracker t;
      load_mom(t, c.pre_dump("m338"));
      RecHost host;
      FallMomentum(t, host, config(c), r.xmm_f(1), r.xmm_f(2), r.xmm_f(3));
      eq_mom(mo, t, c.post_dump("m338"), c.frame);
      nfall++;
    }
    for (auto& c : rec.calls("zip_momentum")) {
      Tracker t;
      load_mom(t, c.pre_dump("m338"));
      RecHost host;
      MomentumReward(t, host, config(c), zt::vec(c.pre_dump("vin")), zt::vec(c.pre_dump("vel")));
      eq_mom(mo, t, c.post_dump("m338"), c.frame);
      nreward++;
      nrewardfall += !zt::inner_all(rec, falls, c).empty();
    }
  }
  std::printf("SetFallMode %llu (%llu mode changes, %llu locked out), release blend %llu (%llu events), "
              "FallMomentum %llu, momentum reward %llu (%llu through FallMomentum)\n",
              (unsigned long long)nfm, (unsigned long long)nchange, (unsigned long long)ngated,
              (unsigned long long)nrb, (unsigned long long)nevent, (unsigned long long)nfall,
              (unsigned long long)nreward, (unsigned long long)nrewardfall);
  return fm.report() | rb.report() | mo.report();
}
