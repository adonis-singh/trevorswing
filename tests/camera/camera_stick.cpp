// Stick to turn speed 0x3361230 (CameraStick_Speed): the mover's stick config copy (rcx), hold time, stick x/y
// in; the two output speeds compared bit for bit. The three curves named by the config's asset refs are read
// from <recordings>/../msm2/configs/configs/followcamerastickconfig/*.config.values.json (the host's job).
#include <cstdio>
#include <cstdlib>

#include "camera_common.h"

using namespace msm2::camera;

namespace {

uint32_t bits(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  camtest::CurveDb db(std::string(argv[1]) + "/../msm2/configs/configs/followcamerastickconfig");
  ts::Checker total{"mover_stick"};
  int rc = 0;
  for (auto& dir : camtest::sessions(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    std::printf("== %s\n", dir.c_str());
    if (!rec.hook_by_name("mover_stick")) {
      std::printf("  no mover_stick hook in this session\n");
      rc = 1;
      continue;
    }
    ts::Checker chk{"mover_stick"};
    for (auto& c : rec.calls("mover_stick")) {
      auto cfg = camtest::load<CameraStickConfig>(c.pre_dump("cfg"));
      CameraStickCurves cv{db.find(cfg.HorizontalSpeedCurve), db.find(cfg.VerticalSpeedCurve),
                           db.find(cfg.DiagonalSpeedCurve)};
      const ts::Regs& r = c.pre_regs();
      float ox, oy;
      CameraStick_Speed(cfg, cv, r.xmm_f(1), r.xmm_f(2), r.xmm_f(3), &ox, &oy);
      uint32_t wx = ts::at<uint32_t>(c.post_dump("ox"), 0), wy = ts::at<uint32_t>(c.post_dump("oy"), 0);
      chk.checked++;
      if (bits(ox) != wx || bits(oy) != wy) {
        if (chk.failed < 20)
          std::printf("  frame %llu stick (%.9g, %.9g) hold %.9g: got %08x %08x want %08x %08x\n",
                      (unsigned long long)c.frame, r.xmm_f(2), r.xmm_f(3), r.xmm_f(1), bits(ox), bits(oy), wx, wy);
        chk.failed++;
      }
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
