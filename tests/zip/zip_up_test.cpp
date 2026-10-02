// Batch A 0x1392450's mover up (BatchUp): per zip_up call, the processor after this frame's vf25 and the
// TimeInState of the same frame in, the up passed to SetUp 0x3509be0 compared bit for bit.
#include <map>

#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker up{"zip_up"};
  uint64_t n = 0, tilted = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, up);
    auto rec = ts::Recording::load(dir, {"zip_motion", "zip_up_tis", "zip_up"});
    if (!rec.hook_by_name("zip_up")) continue;
    std::map<uint64_t, const ts::Call*> motions, times;  // call seq numbers are per hook: pair by frame
    const std::vector<ts::Call> mv = rec.calls("zip_motion"), tv = rec.calls("zip_up_tis");
    for (auto& c : mv)
      if (!motions.emplace(c.frame, &c).second) __builtin_trap();
    for (auto& c : tv)
      if (!times.emplace(c.frame, &c).second) __builtin_trap();
    for (auto& c : rec.calls("zip_up")) {
      const ts::Call& t = *times.at(c.frame);
      const WebZipProc p = zt::load<WebZipProc>(motions.at(c.frame)->post_dump("proc"));
      if (p.up0.y != 1.0f) tilted++;
      zt::eq_vec(up, BatchUp(p, t.post_regs().xmm_f(0)), zt::vec(c.pre_dump("up")), "up", c.frame);
      n++;
    }
  }
  std::printf("zip mover up: %llu frames (%llu with a tilted entry up)\n", (unsigned long long)n,
              (unsigned long long)tilted);
  return up.report();
}
