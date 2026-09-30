// FollowCameraMover position chain vf 0xb8 0x3343510 (mover_pos): pivot inputs from mover_pivot_in, the
// camera matrix from the mover_pos dump, the collision component from coll with its world query results
// (coll_query) replayed. Mover and collision component after the call compared bit for bit.
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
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
    auto pin = rec.calls("mover_pivot_in"), coll = rec.calls("coll"), q = rec.calls("coll_query"),
         spd = rec.calls("coll_spd");
    auto n_pin = camtest::nested(rec, pin), n_coll = camtest::nested(rec, coll), n_q = camtest::nested(rec, q),
         n_spd = camtest::nested(rec, spd);
    ts::Checker chk{"mover_pos"}, cc{"coll"};
    for (auto& c : rec.calls("mover_pos")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      MoverPosGame g{};
      g.look = camtest::load<Mat4>(c.pre_dump("m"));
      const ts::Call* p = n_pin.inside(rec, c);
      g.target = camtest::load<Vec3>(p->pre_dump("tp"));
      g.cam = camtest::load<Mat4>(p->pre_dump("m"));
      bool collide = ts::at<uint8_t>(c.pre_dump("collide"), 0) != 0;
      bool snap = (c.pre_regs().r9 & 0xff) != 0;
      CameraCollision comp{};
      const ts::Call* k = n_coll.inside(rec, c);
      if (k) {
        comp = camtest::load<CameraCollision>(k->pre_dump("comp"));
        g.coll = &comp;
        g.cg.gdt = ts::at<double>(k->pre_dump("gdt"), 0);
        const ts::Call* qc = n_q.inside(rec, *k);
        auto qpre = camtest::load<CameraCollision>(qc->pre_dump("comp"));
        g.cg.lim_a = qpre.lim_a;
        g.cg.lim_b = qpre.lim_b;
        g.cg.d1 = ts::at<float>(qc->post_dump("d1"), 0);
        g.cg.d2 = ts::at<float>(qc->post_dump("d2"), 0);
        if (const ts::Call* s = n_spd.inside(rec, *k)) g.cg.speed = s->pre_regs().xmm_f(0);
      }
      Vec3 pos;
      FollowCameraMover_Position(mv, snap, collide, g, &pos);
      camtest::eq_words(chk, mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      if (k) camtest::eq_words(cc, comp, camtest::load<CameraCollision>(k->post_dump("comp")), "comp", c.frame);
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
