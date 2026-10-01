// Turn velocity vf 0x98 0x3342c50 (FollowCameraMover_TurnVel): mover before the call, target speed (xmm2,
// xmm3) and dt (xmm1 of the enclosing mover update 0x33454b0) in, whole mover after the call compared bit
// for bit.
#include <algorithm>
#include <cstdio>

#include "camera_common.h"

using namespace msm2::camera;

#ifndef TURN_HOOK
#define TURN_HOOK "mover_turn"
#endif

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total{"mover_turn"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name(TURN_HOOK)) {
      std::printf("  no %s hook in this session\n", TURN_HOOK);
      rc = 1;
      continue;
    }
    auto upd = rec.calls("mover_upd_b");
    std::vector<std::pair<size_t, size_t>> spans;
    for (auto& u : upd) spans.push_back({camtest::pre_index(rec, u), camtest::post_index(rec, u)});
    ts::Checker chk{"mover_turn"};
    for (auto& c : rec.calls(TURN_HOOK)) {
      size_t i = camtest::pre_index(rec, c);
      auto it = std::upper_bound(spans.begin(), spans.end(), i, [](size_t v, auto& e) { return v < e.first; });
      if (it == spans.end() && !spans.empty() && spans.back().second < i) break;  // the session ends inside its update
      if (it == spans.begin() || (it - 1)->second < i) {
        std::fprintf(stderr, "%s call at frame %llu outside mover_upd_b\n", TURN_HOOK, (unsigned long long)c.frame);
        return 1;
      }
      float dt = upd[it - 1 - spans.begin()].pre_regs().xmm_f(1);
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto want = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      const ts::Regs& r = c.pre_regs();
      FollowCameraMover_TurnVel(mv, r.xmm_f(2), r.xmm_f(3), dt);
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
