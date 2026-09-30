// WebZipExitVelocity 0x1395cd0 with MoverStandard GetVelocity 0x350f0e0 (exclude platform).
// Inputs: the Params block, the zip direction it points to, hero position, mover kinematics, and the
// WebZipSetupConfig returned by the getter called inside the call. Also the launch solver 0x1396590 with the
// HeroSlingshotConfig read inside the call and the TraversalChargeBoostPerk lookup in the actor's components.
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

namespace {

// Actor_FindComponent 0x29bd860 on the dumped table: linear probing from (ClassInfo >> 4) & (n - 1).
bool has_component(std::span<const uint8_t> comps, uint16_t n, uint64_t classinfo) {
  if (n == 0) __builtin_trap();  // the original then searches [actor+0x58] (0x29bea20)
  const uint32_t mask = n - 1u;
  uint32_t i = (uint32_t)(classinfo >> 4) & mask;
  for (;;) {
    uint64_t key = ts::at<uint64_t>(comps, i * 16u);
    if (key == classinfo) return ts::at<uint64_t>(comps, i * 16u + 8) != 0;
    uint32_t next = (i + 1) & mask;
    if (key == 0 || next == i) return false;
    i = next;
  }
}

void check_launch(const ts::Recording& rec, ts::Checker& chk, uint64_t& n, uint64_t& nperk) {
  auto cfgs = rec.calls("zip_slingcfg");
  for (auto& c : rec.calls("zip_launchvel")) {
    const ts::Call* cc = zt::inner(rec, cfgs, c);
    if (!cc) __builtin_trap();
    auto cfg = cc->post_dump("cfg");
    auto args = c.pre_dump("args");
    const float w = ts::at<float>(args, 0x18);
    const bool super = ts::at<uint8_t>(args, 0x20) != 0;
    const bool perk = has_component(c.pre_dump("comps"), ts::at<uint16_t>(c.pre_dump("ncomp"), 0),
                                    rec.image_base + 0xb6b8510);
    const size_t zero = super ? 0x108 : 0x40;
    const size_t full = super ? (perk ? 0x158 : 0x130) : (perk ? 0x90 : 0x68);
    ExitResult r = LaunchVelocity(zt::load<SlingshotData>(cfg.subspan(zero)), zt::load<SlingshotData>(cfg.subspan(full)),
                                  w, zt::vec(c.pre_dump("dir")));
    zt::eq_vec(chk, r.vel, zt::vec(c.post_dump("vel")), "vel", c.frame);
    chk.eq_f32(r.rise_gravity, ts::at<float>(c.post_dump("riseg"), 0), "rise gravity", c.frame);
    chk.eq_f32(r.fall_gravity, ts::at<float>(c.post_dump("fallg"), 0), "fall gravity", c.frame);
    chk.eq_f32(r.lockout, ts::at<float>(c.post_dump("lockout"), 0), "lockout", c.frame);
    chk.eq_f32(r.ttp, ts::at<float>(c.post_dump("ttp"), 0), "ttp", c.frame);
    n++;
    if (perk) nperk++;
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"zip_exitvel"}, launch{"zip_launchvel"};
  uint64_t n = 0, nl = 0, nperk = 0;
  const char* getters[] = {"zip_cfg_340", "zip_cfg_390", "zip_cfg_3e0", "zip_cfg_430"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("zip_exitvel")) continue;
    if (rec.hook_by_name("zip_launchvel")) check_launch(rec, launch, nl, nperk);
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
      Vec3 hv = MoverVelocity(zt::mover_kin(c.pre_dump("mover")), true);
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
  std::printf("zip exit velocity calls: %llu; launch solver calls: %llu (%llu with the charge boost perk)\n",
              (unsigned long long)n, (unsigned long long)nl, (unsigned long long)nperk);
  return chk.report() | (nl ? launch.report() : 0);
}
