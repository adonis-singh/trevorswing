// HeroStateAirDiveLocal motion batch 0x12bd6e0 (port/airdive/motion.cpp, specs airdive.spec + abilities_dive.spec):
// every move message the batch sends (ad_move) replayed from the driver it passes, the batch dt (ad_batch) and the
// anim time the batch read just before (anim_ltime with its return address in the batch), displacement compared.
#include <algorithm>

#include "../zip/zip_common.h"
#include "msm2/airdive_motion.h"

using namespace msm2;

namespace {

constexpr uint64_t kBatch = 0x12bd6e0, kBatchEnd = 0x12bd911;

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"airdive_motion"};
  uint64_t nmove = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("ad_move")) {
      std::printf("%s: skipped, recorded without airdive.spec\n", dir.c_str());
      continue;
    }
    std::vector<const ts::CallRecord*> batches, times;
    for (auto& c : rec.calls("ad_batch")) batches.push_back(c.pre);
    for (auto& c : rec.calls("anim_ltime")) {
      const uint64_t ret = ts::at<uint64_t>(c.pre_dump("ret"), 0) - rec.image_base;
      if (ret > kBatch && ret < kBatchEnd) times.push_back(c.post);
    }
    auto before = [&](const std::vector<const ts::CallRecord*>& v, const ts::CallRecord* r) {
      const ts::CallRecord* found = nullptr;
      for (auto* x : v)
        if (x->tid == r->tid && zt::idx(rec, x) < zt::idx(rec, r)) found = x;
      if (!found) {
        std::fprintf(stderr, "no record before the move message (frame %llu)\n", (unsigned long long)r->frame);
        std::abort();
      }
      return found;
    };
    uint64_t n = 0;
    for (auto& c : rec.calls("ad_move")) {
      const ts::CallRecord* b = before(batches, c.pre);
      const ts::CallRecord* t = before(times, c.pre);
      if (zt::idx(rec, t) < zt::idx(rec, b)) std::abort();
      const float dt = reinterpret_cast<const ts::Regs*>(zt::raw(rec, b, "regs")->data.data())->xmm_f(2);
      const float animTime = reinterpret_cast<const ts::Regs*>(zt::raw(rec, t, "regs")->data.data())->xmm_f(0);
      const auto drv = c.pre_dump("drv");
      const auto d = zt::load<abilities::AirDiveLocal>(drv);
      const Vec3 got = airdive::Motion(d, dt, ts::at<float>(drv, 0x18), animTime);
      zt::eq_vec(chk, got, zt::vec(c.pre_dump("disp")), "displacement", c.frame);
      n++;
    }
    std::printf("%s: %llu move messages\n", dir.c_str(), (unsigned long long)n);
    nmove += n;
  }
  std::printf("airdive_motion: %llu move messages\n", (unsigned long long)nmove);
  return chk.report();
}
