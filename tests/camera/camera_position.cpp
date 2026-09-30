// FollowCameraMover position chain vf 0xb8 0x3343510 (mover_pos): pivot inputs from mover_pivot_in, the
// camera matrix from the mover_pos dump, the collision component from coll with its world query results
// (coll_query) replayed. Mover and collision component after the call compared bit for bit.
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  ts::Checker total{"mover_pos"}, total_c{"coll"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_pos")) {
      std::printf("  no position chain hooks in this session\n");
      rc = 1;
      continue;
    }
    camtest::MoverInputs in(rec, curves);
    ts::Checker chk{"mover_pos"}, cc{"coll"};
    for (auto& c : rec.calls("mover_pos")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      MoverPosGame g = in.pos(c);
      bool collide = ts::at<uint8_t>(c.pre_dump("collide"), 0) != 0;
      bool snap = (c.pre_regs().r9 & 0xff) != 0;
      Vec3 pos;
      FollowCameraMover_Position(mv, snap, collide, g, &pos);
      camtest::eq_words(chk, mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      if (g.coll)
        camtest::eq_words(cc, in.comp, camtest::load<CameraCollision>(in.coll.in(rec, c)->post_dump("comp")), "comp",
                          c.frame);
    }
    chk.report();
    cc.report();
    for (auto [tot, one] : {std::pair{&total, &chk}, {&total_c, &cc}}) {
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total.report();
  total_c.report();
  return rc;
}
