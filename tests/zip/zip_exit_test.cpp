// WebZipExitVelocity 0x1395cd0 with MoverStandard GetVelocity 0x350f0e0 (exclude platform).
// Inputs: the Params block, the zip direction it points to, hero position, mover kinematics, and the
// WebZipSetupConfig returned by the getter called inside the call.
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_exitvel"};
  uint64_t n = 0;
  const char* getters[] = {"zip_cfg_340", "zip_cfg_390", "zip_cfg_3e0", "zip_cfg_430"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("zip_exitvel")) continue;
    std::vector<std::vector<ts::Call>> cfgs;
    for (auto g : getters) cfgs.push_back(rec.calls(g));
    for (auto& c : rec.calls("zip_exitvel")) {
      const ts::Call* cfgCall = nullptr;
      for (auto& v : cfgs)
        if (const ts::Call* x = zt::inner(rec, v, c)) cfgCall = x;
      if (!cfgCall) __builtin_trap();
      WebZipSetupConfig cfg = zt::load<WebZipSetupConfig>(cfgCall->post_dump("cfg"));
      ExitParams p = zt::load<ExitParams>(c.pre_dump("params"));
      const ts::Dump* d = zt::raw(rec, c.pre, "dir");
      if ((p.dir != nullptr) != (d != nullptr)) __builtin_trap();
      Vec3 zdir = d ? zt::vec(d->data) : Vec3{0, 0, 0};
      auto mv = c.pre_dump("mover");
      MoverKinematics mk{zt::vec(mv, 0x2d4 - 0x2d0), zt::vec(mv, 0x304 - 0x2d0), zt::vec(mv, 0x3c4 - 0x2d0),
                         ts::at<float>(mv, 0x44c - 0x2d0)};
      Vec3 hv = MoverVelocity(mk, true);
      hv.y = hv.y - hv.y;
      ExitResult r = ExitVelocity(cfg, p, zdir, zt::vec(c.pre_dump("pos")), hv);
      zt::eq_vec(chk, r.vel, zt::vec(c.post_dump("vel")), "vel", c.frame);
      chk.eq_f32(r.rise_gravity, ts::at<float>(c.post_dump("riseg"), 0), "rise gravity", c.frame);
      chk.eq_f32(r.ttp, ts::at<float>(c.post_dump("ttp"), 0), "ttp", c.frame);
      chk.eq_u32(r.lockout_set, 1, "rezip count 0..3", c.frame);
      chk.eq_f32(r.fall_gravity, ts::at<float>(c.post_dump("fallg"), 0), "fall gravity", c.frame);
      chk.eq_f32(r.lockout, ts::at<float>(c.post_dump("lockout"), 0), "lockout", c.frame);
      n++;
    }
  }
  std::printf("zip exit velocity calls: %llu\n", (unsigned long long)n);
  return chk.report();
}
