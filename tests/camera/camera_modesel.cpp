// FollowController mode selection 0xf7cd10 (fc_cd10) with the mode change 0xf7da10: recorded pre controller, dt
// (xmm1) and hold (r8b) in, with the engine reads of the mid-function hooks inside the call (ms_a: macro bits,
// tracker, state and drag queries; ms_b: aim / transition / weapon / config manager queries and the config
// holder; ms_vol: camera volume config; ms_wpn: weapon vf 0x428) and the blend table (ms_bd / ms_be, the first
// recorded; camtest::ModeSelInputs); return value and the whole controller compared bit for bit with the post
// state.
#include <cstdio>
#include <map>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"modesel"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("ms_a")) {
      std::printf("  no mode selection hooks in this session\n");
      rc = 1;
      continue;
    }
    auto sel = rec.calls("fc_cd10");
    camtest::ModeSelInputs in(rec);
    ts::Checker chk{"modesel"};
    std::map<std::pair<int32_t, int32_t>, uint64_t> changes;
    uint64_t latch = 0;
    for (auto& c : sel) {
      const ts::Regs& r = c.pre_regs();
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      ModeSelectGame g;
      in.build(c, g);
      const int32_t from = ctrl.mode;
      bool ret = FollowController_ModeSelect(ctrl, r.xmm_f(1), (r.r8 & 0xff) != 0, g);
      if (ret) changes[{from, ctrl.mode}]++;
      latch += ctrl.eb9;
      bool want = (c.post_regs().rax & 0xff) != 0;
      chk.checked++;
      if (ret != want) {
        chk.failed++;
        if (chk.failed <= 10)
          std::printf("  frame %llu: returned %d, game %d\n", (unsigned long long)c.frame, ret, want);
      }
      camtest::eq_words(chk, ctrl, camtest::load<FollowController>(c.post_dump("ctrl")), "ctrl", c.frame);
    }
    std::printf("  %zu selections (%llu with the airborne latch), blend table %s (%zu entries), changes:", sel.size(),
                (unsigned long long)latch, in.blend ? "recorded" : "absent", in.table.e.size());
    for (auto& [k, n] : changes) std::printf(" %d->%d x%llu", k.first, k.second, (unsigned long long)n);
    std::printf("\n");
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
