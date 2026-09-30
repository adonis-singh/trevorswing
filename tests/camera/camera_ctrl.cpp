// FollowController: pivot vector 0xf7f790 (fc_f790, inputs from fc_f790_in). Camera blocks: blend 0xf7e8c0 with the output blend 0xf7fe80 (fc_blend) from the recorded
// controller, dt, snap and the camera query results nested in the call (cam_q1a8 / cam_q1ac, short-circuit
// order); the controller after the call compared bit for bit (src as an offset). Output 0xf7be60 (fc_out):
// lens FOV against the nested fov_set, mover offsets and pivot against the next mover_frame_a mover.
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total_p{"ctrl_pivot"}, total_b{"ctrl_blend"}, total_f{"ctrl_fov"}, total_m{"ctrl_mover"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("fc_blend")) {
      std::printf("  no FollowController hooks in this session\n");
      rc = 1;
      continue;
    }
    auto q1 = rec.calls("cam_q1a8"), q2 = rec.calls("cam_q1ac"), fov = rec.calls("fov_set"),
         pm = rec.calls("fc_pivot_m"), fa = rec.calls("mover_frame_a");
    auto n_q1 = camtest::nested(rec, q1), n_q2 = camtest::nested(rec, q2), n_fov = camtest::nested(rec, fov),
         n_pm = camtest::nested(rec, pm);
    ts::Checker cp{"ctrl_pivot"}, cb{"ctrl_blend"}, cf{"ctrl_fov"}, cmv{"ctrl_mover"};
    auto pin = rec.calls("fc_f790_in");
    auto n_pin = camtest::nested(rec, pin);
    for (auto& c : rec.calls("fc_f790")) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      const ts::Call* k = n_pin.inside(rec, c);
      FollowController_PivotVec(ctrl, r.xmm_f(1), (r.r8 & 0xff) != 0, camtest::load<Quat>(k->pre_dump("q")),
                                camtest::load<Vec3>(k->pre_dump("tgt")));
      camtest::eq_words(cp, ctrl, camtest::load<FollowController>(c.post_dump("ctrl")), "ctrl", c.frame);
    }
    for (auto& c : rec.calls("fc_blend")) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      bool snap = (r.r8 & 0xff) != 0;
      // (index, 0x105e100 call, result) of both queries in call order.
      std::vector<std::tuple<size_t, bool, bool>> all;
      for (auto& [i, k] : n_q1.all_inside(rec, c)) all.push_back({i, false, (k->post_regs().rax & 0xff) != 0});
      for (auto& [i, k] : n_q2.all_inside(rec, c)) all.push_back({i, true, (k->post_regs().rax & 0xff) != 0});
      std::sort(all.begin(), all.end());
      bool q[2] = {false, false};
      size_t p = 0;
      for (int e = 0; e < 2 && !snap; e++) {
        auto [i1, second1, v1] = all.at(p++);
        if (v1) {
          q[e] = true;
          continue;
        }
        q[e] = std::get<2>(all.at(p++));
      }
      FollowController_Blend(ctrl, r.xmm_f(1), snap, q[0], q[1]);
      auto want = camtest::load<FollowController>(c.post_dump("ctrl"));
      if (want.src) want.src -= r.rcx;
      camtest::eq_words(cb, ctrl, want, "ctrl", c.frame);
    }
    auto e_fa = camtest::nested(rec, fa);
    for (auto& c : rec.calls("fc_out")) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Call* fs = n_fov.inside(rec, c);
      const ts::Call* m = n_pm.inside(rec, c);
      float lens = ts::at<float>(fs->pre_dump("lens"), 0x74);
      FollowCameraMover mv{};
      FollowController_Output(ctrl, camtest::load<Mat4>(m->pre_dump("m")), lens, mv);
      camtest::eq_words(cf, lens, ts::at<float>(fs->post_dump("lens"), 0x74), "fov", c.frame);
      size_t b = camtest::post_index(rec, c);
      auto it = std::upper_bound(e_fa.calls.begin(), e_fa.calls.end(), b,
                                 [](size_t v, auto& e) { return v < e.first; });
      if (it == e_fa.calls.end()) continue;
      auto next = camtest::load<FollowCameraMover>(it->second->pre_dump("mv"));
      struct Off {
        Vec3 pivot_off, off_level, off_neg, off_pos;
      } got{mv.pivot_off, mv.off_level, mv.off_neg, mv.off_pos},
          want{next.pivot_off, next.off_level, next.off_neg, next.off_pos};
      camtest::eq_words(cmv, got, want, "mover", c.frame);
    }
    for (auto [tot, one] : {std::pair{&total_p, &cp}, {&total_b, &cb}, {&total_f, &cf}, {&total_m, &cmv}}) {
      one->report();
      tot->checked += one->checked;
      tot->failed += one->failed;
      if (one->failed) rc = 1;
    }
  }
  std::printf("== total\n");
  total_p.report();
  total_b.report();
  total_f.report();
  total_m.report();
  return rc;
}
