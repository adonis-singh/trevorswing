// Differential test of the point launch's tracker momentum 0xf32450 (port/launch/tracker_launch.cpp). Each recorded
// call runs on the whole tracker dumped at entry (0x780 bytes) with the HeroSwingConfig its 0x107dd00 call returned
// (tables +0xe10..+0xeaf, MomentumConfig +0xc00) and the bonus components FallMomentum's helpers 0xf2fe00 (+8) and
// 0xf30000 (+0xc) read inside it (trk_bonus, tracker.spec); the whole tracker is compared at return.
#include <cstdio>
#include <cstring>
#include <optional>

#include "../zip/zip_common.h"
#include "msm2/launch_tracker.h"

using namespace msm2;

namespace {

[[noreturn]] void fail(uint64_t frame, const char* what) {
  std::fflush(stdout);
  std::fprintf(stderr, "frame %llu: %s\n", (unsigned long long)frame, what);
  std::abort();
}

// Component values in read order and the number read per helper run (tests/tracker/tracker_test.cpp).
struct Host final : tracker::TrackerHost {
  uint64_t frame = 0;
  std::vector<std::optional<float>> v8, vc;
  size_t n8 = 0, nc = 0, i8 = 0, ic = 0;
  void FallModeTag(uint32_t) override { fail(frame, "0xf32450 changed the fall mode"); }
  void ReleaseEvent() override { fail(frame, "0xf32450 sent a release event"); }
  float BonusSum(uint32_t off) override {
    auto& v = off == 8 ? v8 : vc;
    size_t& i = off == 8 ? i8 : ic;
    const size_t n = off == 8 ? n8 : nc;
    if (i + n > v.size()) fail(frame, "more bonus helper runs than recorded");
    sf sum = 0.0f;
    for (size_t k = i; k < i + n; k++)
      if (v[k]) sum = sum + *v[k];
    i += n;
    return float(sum);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  uint64_t total = 0;
  int rc = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("trk_launch")) {
      std::printf("%s: no trk_launch hook in spec, skipped\n", dir.c_str());
      continue;
    }
    ts::Checker chk{"launch_tracker " + dir};
    auto calls = rec.calls("trk_launch"), cfgs = rec.calls("trk_launch_cfg"), bonus = rec.calls("trk_bonus");
    int nBlend = 0;
    for (auto& c : calls) {
      const auto cfg = zt::inner_all(rec, cfgs, c);
      tracker::Tracker t;
      const auto pre = c.pre_dump("trk");
      std::memcpy(&t, pre.data(), sizeof t);
      const bool blends = 1e-4f > ts::at<float>(pre, 0x354);
      if (cfg.size() != (blends ? 1u : 0u)) fail(c.frame, "0x107dd00 calls do not match +0x354");
      Host h;
      h.frame = c.frame;
      for (auto* b : zt::inner_all(rec, bonus, c)) {
        const uint64_t ret = zt::ret_rva(rec, *b);
        const ts::Dump* d = zt::raw(rec, b->post, "comp");
        if (ret >= 0xf2fe00 && ret < 0xf2feda) h.v8.push_back(d ? std::optional(ts::at<float>(d->data, 0)) : std::nullopt);
        else if (ret >= 0xf30000 && ret < 0xf300da) h.vc.push_back(d ? std::optional(ts::at<float>(d->data, 4)) : std::nullopt);
        else fail(c.frame, "bonus component read from another caller");
      }
      h.n8 = h.vc.empty() ? h.v8.size() / 2 : h.v8.size();
      h.nc = h.vc.size() / 2;
      tracker::MomentumConfig mc{};
      const uint8_t* g = nullptr;
      std::vector<uint8_t> cfgBytes;
      if (blends) {
        const auto d = cfg[0]->post_dump("cfg");
        cfgBytes.assign(d.begin(), d.end());
        g = cfgBytes.data();
        std::memcpy(&mc, g + 0xc00, sizeof mc);
      }
      launch::TrackerLaunchMomentum(t, h, mc, g, c.pre_regs().xmm_f(1), c.pre_regs().xmm_f(2));
      chk.eq_u32((uint32_t)(h.i8 | h.ic << 16), (uint32_t)(h.v8.size() | h.vc.size() << 16), "bonus components read",
                 c.frame);
      const auto want = c.post_dump("trk");
      const auto* got = reinterpret_cast<const uint8_t*>(&t);
      for (size_t i = 0; i < sizeof t; i += 4) {
        uint32_t a, b;
        std::memcpy(&a, got + i, 4);
        std::memcpy(&b, want.data() + i, 4);
        char what[32];
        std::snprintf(what, sizeof what, "tracker +%#zx", i);
        chk.eq_u32(a, b, what, c.frame);
      }
      nBlend += blends;
    }
    std::printf("%s: %zu calls, %d blended\n", dir.c_str(), calls.size(), nBlend);
    total += chk.checked;
    rc |= chk.report();
  }
  if (total == 0) {
    std::printf("launch_tracker: no trk_launch calls in the test set\n");
    return 1;
  }
  return rc;
}
