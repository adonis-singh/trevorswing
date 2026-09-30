// FollowController: pivot vector 0xf7f790 (fc_f790, inputs from fc_f790_in). Camera blocks: blend 0xf7e8c0 with the output blend 0xf7fe80 (fc_blend) from the recorded
// controller, dt, snap and the camera query results nested in the call (cam_q1a8 / cam_q1ac, short-circuit
// order); the controller after the call compared bit for bit (src as an offset). Output 0xf7be60 (fc_out):
// lens FOV against the nested fov_set, mover offsets and pivot against the next mover_frame_a mover. Update
// 0xf7ee30 (fc_update): mode / override selection results from fc_cd10 / fc_d710 after the call, the other
// engine reads from fc_load / fc_pos / fc_b170 / fc_dc8 / cam_q1ac, SwingCam inputs as in camera_swingcam,
// pivot and blend inputs as above; the whole controller after the call compared bit for bit.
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
      total_u{"ctrl_update"};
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
         pm = rec.calls("fc_pivot_m"), fa = rec.calls("mover_frame_a"),
         out_calls = rec.calls("fc_out");
    auto n_q1 = camtest::nested(rec, q1), n_q2 = camtest::nested(rec, q2), n_fov = camtest::nested(rec, fov),
         n_pm = camtest::nested(rec, pm);
    ts::Checker cp{"ctrl_pivot"}, cb{"ctrl_blend"}, cf{"ctrl_fov"}, cmv{"ctrl_mover"}, cu{"ctrl_update"};
    // Blend queries (0x105e270 || 0x105e100 per blend, short-circuit) nested in one fc_blend call.
    auto blend_queries = [&](const ts::Call& c, bool snap) {
      std::vector<std::tuple<size_t, bool, bool>> all;  // (index, 0x105e100 call, result) in call order
      for (auto& [i, k] : n_q1.all_inside(rec, c)) all.push_back({i, false, (k->post_regs().rax & 0xff) != 0});
      for (auto& [i, k] : n_q2.all_inside(rec, c)) all.push_back({i, true, (k->post_regs().rax & 0xff) != 0});
      std::sort(all.begin(), all.end());
      std::array<bool, 2> q{false, false};
      size_t p = 0;
      for (int e = 0; e < 2 && !snap; e++) {
        if (std::get<2>(all.at(p++))) {
          q[e] = true;
          continue;
        }
        q[e] = std::get<2>(all.at(p++));
      }
      return q;
    };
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
      auto q = blend_queries(c, snap);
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
    camtest::SwingInputs sin(rec);
    camtest::Hook h_load{rec, "fc_load"}, h_pos{rec, "fc_pos"}, h_cd{rec, "fc_cd10"}, h_b170{rec, "fc_b170"},
        h_dc8{rec, "fc_dc8"}, h_d7{rec, "fc_d710"}, h_sc{rec, "swingcam"}, h_pv{rec, "fc_f790"}, h_bl{rec, "fc_blend"};
    static const HeroSwingCameraConfig no_cfg{};
    uint64_t unported = 0;
    std::map<std::string, uint64_t> why;
    for (auto& c : camtest::calls_if(rec, "fc_update")) {
      if (!h_load.in(rec, c)) break;  // session recorded before the update input hooks
      auto ctrl = camtest::load<FollowController>(c.pre_dump("ctrl"));
      auto want = camtest::load<FollowController>(c.post_dump("ctrl"));
      const ts::Regs& r = c.pre_regs();
      if (want.src) want.src -= r.rcx;
      if (want.module) want.module -= r.rcx;
      FollowControllerGame g;
      const ts::Call* ld = h_load.in(rec, c);
      g.clock_dt = ts::at<double>(ld->pre_dump("clock"), 0);
      g.time_scale = ts::at<float>(ld->pre_dump("scale"), 0);
      g.loading = (ld->pre_regs().rax & 0xff) != 0;
      if (const ts::Call* p = h_pos.in(rec, c)) g.pos = camtest::load<Vec3>(p->pre_dump("p"));
      const ts::Call* cd = h_cd.in(rec, c);
      auto cdp = camtest::load<FollowController>(cd->post_dump("ctrl"));
      g.sel = {(cd->post_regs().rax & 0xff) != 0, cdp.cfg, cdp.h_28, cdp.mode, cdp.z_scale, cdp.height_add, cdp.eb0,
               cdp.pos_on, cdp.eb9, cdp.ebb, cdp.ebd};
      if (g.sel.changed) {
        g.b170 = camtest::load<CamBlock>(h_b170.in(rec, c)->pre_dump("b"));
        g.dc8_live = h_dc8.in(rec, c)->pre_regs().rax != 0;
      }
      const ts::Call* d7 = h_d7.in(rec, c);
      auto d7p = camtest::load<FollowController>(d7->post_dump("ctrl"));
      g.ovr = {(d7->post_regs().rax & 0xff) != 0, d7p.out_hold, d7p.override, d7p.h_override};
      size_t after = camtest::post_index(rec, *d7);
      for (auto& [i, k] : n_q2.all_inside(rec, c))
        if (i > after) {
          g.q1ac = (k->post_regs().rax & 0xff) != 0;
          break;
        }
      bool idle = g.q1ac && !g.loading;
      int32_t mode = g.sel.mode;
      bool other = !idle && mode != 8 && camtest::module_mode(mode);
      auto st = sin.build(*h_sc.in(rec, c));
      if (ctrl.need_handles || mode == 0xf || other || st == camtest::SwingInputs::State::Air) {
        unported++;
        why[ctrl.need_handles ? "need_handles" : other || mode == 0xf ? "module of mode " + std::to_string(mode)
                                                                         : std::string("SwingCam airborne")]++;
        continue;
      }
      g.swing_cfg = st == camtest::SwingInputs::State::Ok ? &sin.cfg : &no_cfg;
      g.swing = sin.g;
      g.swing_world = sin.w;
      const ts::Call* pv = h_pv.in(rec, c);
      const ts::Call* k = n_pin.inside(rec, *pv);
      g.pivot_q = camtest::load<Quat>(k->pre_dump("q"));
      g.pivot_target = camtest::load<Vec3>(k->pre_dump("tgt"));
      const ts::Call* bl = h_bl.in(rec, c);
      auto q = blend_queries(*bl, (bl->pre_regs().r8 & 0xff) != 0);
      g.query_blend = q[0];
      g.query_out = q[1];
      FollowControllerOut out;
      FollowController_Update(ctrl, (r.r8 & 0xff) != 0, g, out);
      camtest::eq_words(cu, ctrl, want, "ctrl", c.frame);
    }
    cu.checked += unported;
    cu.failed += unported;
    for (auto& [w, n] : why) std::printf("  update: %llu calls not ported (%s), counted as mismatches\n", (unsigned long long)n, w.c_str());
    for (auto [tot, one] : {std::pair{&total_p, &cp}, {&total_b, &cb}, {&total_f, &cf}, {&total_m, &cmv}, {&total_u, &cu}}) {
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
  return rc;
}
