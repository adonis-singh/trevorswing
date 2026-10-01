// FollowController: pivot vector 0xf7f790 (fc_f790, inputs from fc_f790_in). Camera blocks: blend 0xf7e8c0 with the output blend 0xf7fe80 (fc_blend) from the recorded
// controller, dt, snap and the camera query results nested in the call (cam_q1a8 / cam_q1ac, short-circuit
// order); the controller after the call compared bit for bit (src as an offset). Output 0xf7be60 (fc_out):
// lens FOV against the nested fov_set, mover offsets and pivot against the next mover_frame_a mover. Update
// 0xf7ee30 (fc_update): mode / override selection results from fc_cd10 / fc_d710 after the call, the other
// engine reads from fc_load / fc_pos / fc_b170 / fc_dc8 / cam_q1ac, SwingCam inputs as in camera_swingcam,
// pivot and blend inputs as above; the whole controller after the call compared bit for bit. Camera block from
// config 0xf7b8b0 (fc_blockcfg): the block written against the port. Mode 2 up-check (ctrl_upcheck): the module reads
// every recorded hit, and each hit lies on Mode2_UpCheckSegment's x / z of the pending or the immediate query.
#include <array>
#include <map>
#include <string>
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total_p{"ctrl_pivot"}, total_b{"ctrl_blend"}, total_f{"ctrl_fov"}, total_m{"ctrl_mover"},
      total_u{"ctrl_update"}, total_bc{"ctrl_blockcfg"}, total_up{"ctrl_upcheck"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("fc_blend")) {
      std::printf("  no FollowController hooks in this session\n");
      rc = 1;
      continue;
    }
    auto fov = rec.calls("fov_set"),
         pm = rec.calls("fc_pivot_m"), fa = camtest::follow_mover_calls(rec, "mover_frame_a"),
         out_calls = rec.calls("fc_out");
    auto n_fov = camtest::nested(rec, fov), n_pm = camtest::nested(rec, pm);
    ts::Checker cp{"ctrl_pivot"}, cb{"ctrl_blend"}, cf{"ctrl_fov"}, cmv{"ctrl_mover"}, cu{"ctrl_update"}, cbc{"ctrl_blockcfg"},
        cup{"ctrl_upcheck"};
    camtest::CtrlInputs ci(rec);
    std::map<std::string, uint64_t> why_p;
    for (auto& c : rec.calls("fc_f790")) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      PivotGame pg;
      if (auto no = ci.piv.build(c, ctrl, pg); !no.empty()) {
        why_p[no]++;
        continue;
      }
      FollowController_PivotVec(ctrl, r.xmm_f(1), (r.r8 & 0xff) != 0, pg);
      camtest::eq_words(cp, ctrl, camtest::load<FollowController>(c.post_dump("ctrl")), "ctrl", c.frame);
    }
    for (auto& [w, n] : why_p) {
      std::printf("  pivot: %llu calls not ported (%s), counted as mismatches\n", (unsigned long long)n, w.c_str());
      cp.checked += n;
      cp.failed += n;
    }
    for (auto& c : rec.calls("fc_blend")) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      bool snap = (r.r8 & 0xff) != 0;
      auto q = ci.blend_queries(c, snap || ctrl.frozen);
      if (ctrl.src) ctrl.src -= r.rcx;
      FollowController_Blend(ctrl, r.xmm_f(1), snap, q[0], q[1]);
      auto want = camtest::load<FollowController>(c.post_dump("ctrl"));
      if (want.src) want.src -= r.rcx;
      camtest::eq_words(cb, ctrl, want, "ctrl", c.frame);
    }
    auto e_fa = camtest::nested(rec, fa), e_out = camtest::nested(rec, out_calls);
    for (auto& c : out_calls) {
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      const ts::Call* fs = n_fov.inside(rec, c);
      const ts::Call* m = n_pm.inside(rec, c);
      float lens = ts::at<float>(fs->pre_dump("lens"), 0x74);
      FollowCameraMover mv{};
      FollowController_Output(ctrl, camtest::load<Mat4>(m->pre_dump("m")), lens, mv);
      camtest::eq_words(cf, lens, ts::at<float>(fs->post_dump("lens"), 0x74), "fov", c.frame);
      // The mover reads the output at its next FrameA, unless another controller update comes first.
      size_t b = camtest::pre_index(rec, c);
      auto after = [&](const camtest::Nested& n) {
        return std::upper_bound(n.calls.begin(), n.calls.end(), b, [](size_t v, auto& e) { return v < e.first; });
      };
      auto it = after(e_fa), no = after(e_out);
      if (it == e_fa.calls.end() || (no != e_out.calls.end() && no->first < it->first)) continue;
      auto next = camtest::load<FollowCameraMover>(it->second->pre_dump("mv"));
      struct Off {
        Vec3 pivot_off, off_level, off_neg, off_pos;
      } got{mv.pivot_off, mv.off_level, mv.off_neg, mv.off_pos},
          want{next.pivot_off, next.off_level, next.off_neg, next.off_pos};
      camtest::eq_words(cmv, got, want, "mover", c.frame);
    }
    for (auto& c : camtest::calls_if(rec, "fc_blockcfg")) {
      const ts::Regs& r = c.pre_regs();
      auto a = camtest::load<CamBlockConfig>(c.pre_dump("a"));
      CamBlockConfig b{};
      if (r.r8) b = camtest::load<CamBlockConfig>(c.pre_dump("b"));
      CamBlock got = CamBlock_FromConfig(a, r.r8 ? &b : nullptr, r.xmm_f(3));
      camtest::eq_words(cbc, got, camtest::load<CamBlock>(c.post_dump("blk")), "block", c.frame);
    }
    uint64_t unported = 0;
    std::map<std::string, uint64_t> why;
    for (auto& c : camtest::calls_if(rec, "fc_update")) {
      if (!ci.present) break;  // session recorded before the update input hooks
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      auto want = camtest::load<FollowController>(c.post_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      if (want.src) want.src -= r.rcx;
      if (want.module) want.module -= r.rcx;
      if (ctrl.src) ctrl.src -= r.rcx;
      if (ctrl.module) ctrl.module -= r.rcx;
      std::string no = ci.build(c, ctrl);
      if (!no.empty()) {
        unported++;
        why[no]++;
        continue;
      }
      FollowControllerOut out;
      FollowController_Update(ctrl, (r.r8 & 0xff) != 0, ci.g, out);
      camtest::eq_words(cu, ctrl, want, "ctrl", c.frame);
      if (ci.m2calls.call == &c && ci.m2calls.issued) ci.m2calls.check(cup);
    }
    cu.checked += unported;
    cu.failed += unported;
    for (auto& [w, n] : why) std::printf("  update: %llu calls not ported (%s), counted as mismatches\n", (unsigned long long)n, w.c_str());
    for (auto [tot, one] : {std::pair{&total_p, &cp}, {&total_b, &cb}, {&total_f, &cf}, {&total_m, &cmv}, {&total_u, &cu}, {&total_bc, &cbc}, {&total_up, &cup}}) {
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
  total_u.report();
  total_bc.report();
  total_up.report();
  return rc;
}
