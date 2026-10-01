// FollowCameraMover step vf 0x78 0x3345550 (mover_step) end to end: stick config refresh, stick speed, the
// ported FollowModifiers (Follower, TargetSettle) run on their recorded pre state with their game queries from
// the mid hooks, turn speed, integration and the rotation. Mover, each modifier and the rotation (mover_rot_out
// inside the step) compared bit for bit.
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  ts::Checker total{"mover_step"}, total_m{"step_mods"}, total_r{"step_rot"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("set_vel")) {
      std::printf("  no modifier input hooks in this session\n");
      rc = 1;
      continue;
    }
    camtest::MoverInputs in(rec, curves);
    camtest::Hook rot{rec, "mover_rot_out"};
    ts::Checker chk{"mover_step"}, cm{"step_mods"}, cr{"step_rot"};
    for (auto& c : camtest::follow_mover_calls(rec, "mover_step")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      const ts::Regs& r = c.pre_regs();
      MoverStepGame g = in.step(c, mv);
      Mat3 m = FollowCameraMover_Step(mv, r.xmm_f(2), r.xmm_f(3), g);
      camtest::eq_words(chk, mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      in.check_mods(cm, c.frame);
      camtest::eq_words(cr, m, camtest::load<Mat3>(rot.in(rec, c)->pre_dump("rot")), "rot", c.frame);
    }
    chk.report();
    cm.report();
    cr.report();
    for (auto [tot, one] : {std::pair{&total, &chk}, {&total_m, &cm}, {&total_r, &cr}}) {
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total.report();
  total_m.report();
  total_r.report();
  return rc;
}
