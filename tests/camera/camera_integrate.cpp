// Yaw/pitch integration 0x3345fc0 (FollowCameraMover_Integrate): mover before the call and dt (xmm2) in, whole
// mover after the call compared bit for bit. The gyro gate is set when the mid hook mover_gyro ran inside the
// call; a CameraRotationLimiterBase component (mover_limiter rax != 0) is not ported and stops the test.
// Rotation vf 0xb0 0x33433e0 (FollowCameraMover_Rotation): mover in, matrix passed to 0x2cf64f0 (mid hook
// mover_rot_out) compared.
#include <cstdio>

#include "camera_common.h"

using namespace msm2;
using namespace msm2::camera;

#ifndef INTEGRATE_HOOK
#define INTEGRATE_HOOK "mover_integrate"
#endif

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker total_i{"mover_integrate"}, total_r{"mover_rot"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name(INTEGRATE_HOOK)) {
      std::printf("  no %s hook in this session\n", INTEGRATE_HOOK);
      rc = 1;
      continue;
    }
    auto gyro = camtest::calls_if(rec, "mover_gyro"), lim = camtest::calls_if(rec, "mover_limiter");
    auto n_gyro = camtest::nested(rec, gyro), n_lim = camtest::nested(rec, lim);
    ts::Checker ci{"mover_integrate"}, cr{"mover_rot"};
    for (auto& c : rec.calls(INTEGRATE_HOOK)) {
      const ts::Call* l = n_lim.inside(rec, c);
      if (l && l->pre_regs().rax) {
        std::fprintf(stderr, "frame %llu: CameraRotationLimiterBase present (not ported)\n",
                     (unsigned long long)c.frame);
        return 1;
      }
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto want = camtest::load<FollowCameraMover>(c.post_dump("mv"));
      FollowCameraMover_Integrate(mv, c.pre_regs().xmm_f(2), n_gyro.inside(rec, c) != nullptr);
      camtest::eq_words(ci, mv, want, "mv", c.frame);
    }
    auto rot_out = camtest::calls_if(rec, "mover_rot_out");
    auto n_out = camtest::nested(rec, rot_out);
    for (auto& c : camtest::calls_if(rec, "mover_rot")) {
      const ts::Call* o = n_out.inside(rec, c);
      if (!o) continue;
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      Mat3 got = FollowCameraMover_Rotation(mv);
      camtest::eq_words(cr, got, camtest::load<Mat3>(o->pre_dump("rot")), "rot", c.frame);
    }
    ci.report();
    if (cr.checked) cr.report();
    total_i.checked += ci.checked;
    total_i.failed += ci.failed;
    total_r.checked += cr.checked;
    total_r.failed += cr.failed;
    if (ci.failed || cr.failed) rc = 1;
  }
  std::printf("== total\n");
  total_i.report();
  total_r.report();
  return rc;
}
