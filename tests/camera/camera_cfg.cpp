// Stick config refresh vf 0xa0 0x3343200 (FollowCameraMover_RefreshStickConfig): mover before the call and the
// source config (mid hook mover_cfg_src) in, whole mover after the call compared bit for bit.
#include <cstdio>

#include "camera_common.h"

using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"mover_cfg"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_cfg_src")) {
      std::printf("  no mover_cfg_src hook in this session\n");
      rc = 1;
      continue;
    }
    auto src = rec.calls("mover_cfg_src");
    auto n_src = camtest::nested(rec, src);
    ts::Checker chk{"mover_cfg"};
    for (auto& c : rec.calls("mover_cfg")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto want = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      auto cfg = camtest::load<CameraStickConfig>(n_src.inside(rec, c)->pre_dump("cfg"));
      uint64_t str[3];
      camtest::curve_str(want, str);
      FollowCameraMover_RefreshStickConfig(mv, cfg, str);
      camtest::eq_words(chk, mv, want, "mv", c.frame);
    }
    chk.report();
    total.checked += chk.checked;
    total.failed += chk.failed;
    if (chk.failed) rc = 1;
  }
  std::printf("== total\n");
  total.report();
  return rc;
}
