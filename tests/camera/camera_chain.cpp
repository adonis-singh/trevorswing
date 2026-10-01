// Chained FollowController test: the controller (with its SwingCam module) is carried from one
// FollowController::Update 0xf7ee30 call (fc_update) to the next instead of being reloaded from the recording.
// Words that other engine code changes between two calls (recorded pre-state != previous recorded
// post-state) are copied into the carried state before the call; everything else comes from the port. Inputs
// as in camera_ctrl. After each call the carried controller is compared with the recorded post-state, and
// FollowController_Output's lens FOV and mover offsets with the nested fov_set and the next mover_frame_a.
// A call on an unported path breaks the chain: it is counted as a mismatch and the chain restarts from the
// recorded post-state.
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {

FollowController ctrl_of(const ts::Call& c, bool post) {
  auto k = camtest::load<FollowController>(post ? c.post_dump("ctrl") : c.pre_dump("ctrl"));
  uint64_t base = c.pre_regs().rcx;
  if (k.src) k.src -= base;
  if (k.module) k.module -= base;
  return k;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total_u{"chain_update"}, total_f{"chain_fov"}, total_m{"chain_mover"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    camtest::CtrlInputs ci(rec);
    if (!ci.present) {
      std::printf("  no FollowController update hooks in this session\n");
      rc = 1;
      continue;
    }
    auto fov = rec.calls("fov_set"), pm = rec.calls("fc_pivot_m"), fa = camtest::follow_mover_calls(rec, "mover_frame_a"),
         outs = rec.calls("fc_out");
    auto n_fov = camtest::nested(rec, fov), n_pm = camtest::nested(rec, pm), e_fa = camtest::nested(rec, fa),
         n_out = camtest::nested(rec, outs);
    ts::Checker cu{"chain_update"}, cf{"chain_fov"}, cm{"chain_mover"};
    std::map<std::string, uint64_t> why;
    uint64_t unported = 0, ext_words = 0, ext_calls = 0, restarts = 0;
    FollowController cur{};
    const ts::Call* prev = nullptr;
    bool first_bad_shown = false;
    auto calls = camtest::calls_if(rec, "fc_update");
    for (size_t idx = 0; idx < calls.size(); idx++) {
      const ts::Call& c = calls[idx];
      FollowController pre = ctrl_of(c, false), want = ctrl_of(c, true);
      if (!prev) {
        cur = pre;
      } else {
        FollowController last = ctrl_of(*prev, true);
        uint32_t w_pre[sizeof(pre) / 4], w_last[sizeof(pre) / 4], w_cur[sizeof(pre) / 4];
        std::memcpy(w_pre, &pre, sizeof(pre));
        std::memcpy(w_last, &last, sizeof(pre));
        std::memcpy(w_cur, &cur, sizeof(pre));
        size_t n = 0;
        for (size_t i = 0; i < sizeof(pre) / 4; i++)
          if (w_pre[i] != w_last[i]) w_cur[i] = w_pre[i], n++;
        std::memcpy(&cur, w_cur, sizeof(pre));
        ext_words += n;
        ext_calls += n != 0;
      }
      prev = &c;
      std::string no = ci.build(c, cur);
      if (!no.empty()) {
        unported++;
        why[no]++;
        cur = want;
        restarts++;
        continue;
      }
      FollowControllerOut out;
      FollowController_Update(cur, (c.pre_regs().r8 & 0xff) != 0, ci.g, out);
      if (out.swing.aim.op == SwingCamAimOut::Create) cur.swingcam.h_120 = want.swingcam.h_120;
      bool ok = camtest::eq_words(cu, cur, want, "ctrl", c.frame);
      if (!ok && !first_bad_shown) {
        std::printf("  chain: first mismatch at call %zu (frame %llu)\n", idx, (unsigned long long)c.frame);
        first_bad_shown = true;
      }

      const ts::Call* o = n_out.inside(rec, c);
      const ts::Call* fs = n_fov.inside(rec, *o);
      float lens = ts::at<float>(fs->pre_dump("lens"), 0x74);
      FollowCameraMover mv{};
      FollowController_Output(cur, camtest::load<Mat4>(n_pm.inside(rec, *o)->pre_dump("m")), lens, mv);
      camtest::eq_words(cf, lens, ts::at<float>(fs->post_dump("lens"), 0x74), "fov", c.frame);
      size_t b = camtest::pre_index(rec, *o);
      auto after = [&](const camtest::Nested& n) {
        return std::upper_bound(n.calls.begin(), n.calls.end(), b, [](size_t v, auto& e) { return v < e.first; });
      };
      auto it = after(e_fa), nx = after(n_out);
      if (it == e_fa.calls.end() || (nx != n_out.calls.end() && nx->first < it->first)) continue;
      auto next = camtest::load<FollowCameraMover>(it->second->pre_dump("mv"));
      struct Off {
        Vec3 pivot_off, off_level, off_neg, off_pos;
      } got{mv.pivot_off, mv.off_level, mv.off_neg, mv.off_pos},
          wm{next.pivot_off, next.off_level, next.off_neg, next.off_pos};
      camtest::eq_words(cm, got, wm, "mover", c.frame);
    }
    cu.checked += unported;
    cu.failed += unported;
    std::printf("  chain: %zu calls, %llu with external writes (%llu words), %llu restarts\n", calls.size(),
                (unsigned long long)ext_calls, (unsigned long long)ext_words, (unsigned long long)restarts);
    for (auto& [w, n] : why)
      std::printf("  chain: %llu calls not ported (%s), counted as mismatches\n", (unsigned long long)n, w.c_str());
    for (auto [tot, one] : {std::pair{&total_u, &cu}, {&total_f, &cf}, {&total_m, &cm}}) {
      std::printf("  ");
      if (one->report()) rc = 1;
      tot->checked += one->checked;
      tot->failed += one->failed;
    }
  }
  std::printf("== total\n");
  for (auto* t : {&total_u, &total_f, &total_m}) {
    std::printf("  ");
    if (t->report()) rc = 1;
  }
  return rc;
}
