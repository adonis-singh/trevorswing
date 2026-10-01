// Concrete FollowCameraMover frame passes: vf 0x68 0x9999c0 (mover_frame_a) and vf 0x70 0x999a50
// (mover_frame_b), each from its recorded pre state (mover, camera transform [[mv+0x10]], lens FOV) with the
// game inputs of the nested stick input, step and position chain calls (with the FollowController late update,
// inputs.h). Mover, camera matrix, lens FOV (last nested fov_set), modifiers and collision component after each
// pass compared bit for bit.
#include <cstdio>

#include "inputs.h"

using namespace msm2;
using namespace msm2::camera;

namespace {
// Camera transform object [[mv+0x10]]: matrix, then engine transform bookkeeping that is not compared (flags
// +0x5c, frame stamp +0x6c from the clock 0xc10e6f4, scale decomposition 0x3116f10 at +0x70).
struct CamObj {
  Mat4 m;
  uint8_t rest[0x40];
};
static_assert(sizeof(CamObj) == 0x80);
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  std::string curves = std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig";
  const char* names[] = {"frame_a", "frame_a_cam", "frame_a_fov", "frame_b", "frame_b_cam", "frame_b_mods",
                         "frame_b_coll", "frame_b_fov"};
  std::vector<ts::Checker> total;
  for (auto* n : names) total.push_back(ts::Checker{n});
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_frame_a")) {
      std::printf("  no mover frame hooks in this session\n");
      rc = 1;
      continue;
    }
    camtest::MoverInputs in(rec, curves);
    camtest::Hook input{rec, "mover_input"}, pos{rec, "mover_pos"}, step{rec, "mover_step"}, q{rec, "upd_q"},
        gyro_in{rec, "mover_gyro_in"}, fov{rec, "fov_set"};
    std::vector<ts::Checker> chk;
    for (auto* n : names) chk.push_back(ts::Checker{n});
    uint64_t missing_a = 0, missing_b = 0;
    for (auto& c : camtest::follow_mover_calls(rec, "mover_frame_a")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto cam = camtest::load<CamObj>(c.pre_dump("cam"));
      auto fs = fov.n.all_inside(rec, c);
      float lens = ts::at<float>(fs.front().second->pre_dump("lens"), 0x74);
      MoverFrameAGame g{};
      g.clk = ts::at<uint32_t>(c.pre_dump("clk"), 0);
      g.clkb = ts::at<uint32_t>(c.pre_dump("clkb"), 0);
      if (const ts::Call* k = q.in(rec, c)) g.cam_q = camtest::load<Quat>(k->pre_dump("q"));
      g.input = in.stick(*input.in(rec, c));
      g.gyro_setting = gyro_in.in(rec, c) != nullptr;
      g.pos = in.pos(*pos.in(rec, c));
      if (in.late_missing) {
        missing_a++;
        continue;
      }
      FollowCameraMover_FrameA(mv, cam.m, lens, g);
      camtest::eq_words(chk[0], mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      camtest::eq_words(chk[1], cam.m, camtest::load<CamObj>(c.post_dump("cam")).m, "cam", c.frame);
      camtest::eq_words(chk[2], lens, ts::at<float>(fs.back().second->post_dump("lens"), 0x74), "fov", c.frame);
    }
    for (auto& c : camtest::follow_mover_calls(rec, "mover_frame_b")) {
      auto mv = camtest::load<FollowCameraMover>(c.pre_dump("mv"));
      auto cam = camtest::load<CamObj>(c.pre_dump("cam"));
      const ts::Call* s = step.in(rec, c);
      float lens = s->pre_regs().xmm_f(3);
      bool collide = (c.pre_regs().r8 & 0xff) != 0;
      MoverFrameBGame g{};
      g.step = in.step(*s, mv);
      g.pos = in.pos(*pos.in(rec, c));
      if (in.late_missing) {
        missing_b++;
        continue;
      }
      FollowCameraMover_FrameB(mv, c.pre_regs().xmm_f(1), collide, cam.m, lens, g);
      camtest::eq_words(chk[3], mv, camtest::load<FollowCameraMover>(c.post_dump("mv")), "mv", c.frame);
      camtest::eq_words(chk[4], cam.m, camtest::load<CamObj>(c.post_dump("cam")).m, "cam", c.frame);
      in.check_mods(chk[5], c.frame);
      if (g.pos.coll)
        camtest::eq_words(chk[6], in.comp,
                          camtest::load<CameraCollision>(in.coll.in(rec, *pos.in(rec, c))->post_dump("comp")), "comp",
                          c.frame);
      auto fs = fov.n.all_inside(rec, c);
      if (!fs.empty())
        camtest::eq_words(chk[7], lens, ts::at<float>(fs.back().second->post_dump("lens"), 0x74), "fov", c.frame);
    }
    if (missing_a + missing_b) {
      std::printf("  %llu / %llu passes ran the late update without its input hooks recorded, counted as mismatches\n",
                  (unsigned long long)missing_a, (unsigned long long)missing_b);
      chk[0].checked += missing_a;
      chk[0].failed += missing_a;
      chk[3].checked += missing_b;
      chk[3].failed += missing_b;
    }
    for (size_t i = 0; i < chk.size(); i++) {
      if (i == 7 && !chk[i].checked) continue;
      chk[i].report();
      total[i].checked += chk[i].checked;
      total[i].failed += chk[i].failed;
      if (chk[i].failed) rc = 1;
    }
  }
  std::printf("== total\n");
  for (auto& t : total)
    if (t.checked || &t != &total[7]) t.report();
  return rc;
}
