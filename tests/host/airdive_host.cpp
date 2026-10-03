// The host's swing-fail dive data (gta/plugin/src/msm2host/air.cpp) against every recorded dive: the .tad snapshot
// (SwingFailDiveData FailTime and MinGroundHeight, request type, Air_ToDive exit time) against each
// TransitionAirDive 0x111c4e0 and AirDive OnEnter 0x12bd2e0, and airDiveFallRequest against the request of each
// fall TransitionFall the AirDive CheckTransitions 0x12bd530 made (all 0xa0 bytes except those 0x1134e30 leaves
// unwritten: +0x55..+0x57, +0x9a..+0x9f, bits 4..7 of +0x99). Printed, not checked: the host's stand-in for the
// Air_ToDive anim time (the time in state) against the recorded one at each CheckTransitions.
//
//   airdive_host <recordings> <testset> <.tsair15>
#include <cmath>

#include "../zip/zip_common.h"
#include "air.h"

using namespace msm2;

namespace {

const std::set<std::string> kHooks = {"dv_tm_airdive", "dv_airdive_enter", "dv_airdive_check", "TM_TransitionFall",
                                      "anim_ltime"};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"airdive_host"};
  const auto tun = msm2host::loadAirTuning(argv[3]);
  const auto& dive = tun->airDive;
  uint64_t ntm = 0, nenter = 0, nfall = 0;
  float maxAnimDiff = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, kHooks);
    if (!rec.hook_by_name("dv_airdive_check")) {
      std::printf("%s: skipped, recorded without abilities_dive.spec\n", dir.c_str());
      continue;
    }
    zt::SessionLines lines(dir, chk);
    for (auto& c : rec.calls("dv_tm_airdive")) {
      if (!c.post) continue;
      auto cfg = c.pre_dump("cfg");
      const std::span<const uint8_t> mine(reinterpret_cast<const uint8_t*>(&dive.cfg), sizeof dive.cfg);
      for (uint32_t off = offsetof(abilities::SwingFailDiveData, FailTime); off < sizeof dive.cfg; off += 4)
        chk.eq_u32(ts::at<uint32_t>(mine, off), ts::at<uint32_t>(cfg, off), "SwingFailDiveData", c.frame);
      chk.eq_u32(ts::at<uint32_t>(c.pre_dump("w0"), 0), dive.requestType, "request type", c.frame);
      ntm++;
    }
    for (auto& c : rec.calls("dv_airdive_enter")) {
      if (!c.post) continue;
      chk.eq_f32(dive.exitTime, ts::at<float>(c.post_dump("drv"), 0x144), "exit time", c.frame);
      nenter++;
    }
    auto falls = rec.calls("TM_TransitionFall"), anims = rec.calls("anim_ltime");
    for (auto& c : rec.calls("dv_airdive_check")) {
      if (!c.post) continue;
      auto drv = c.pre_dump("drv");
      const double now = ts::at<double>(c.pre_dump("clock"), 0);
      const float hostAnim = static_cast<float>(now - ts::at<double>(drv, 0xe0));
      for (auto* a : zt::inner_all(rec, anims, c))
        maxAnimDiff = std::fmax(maxAnimDiff, std::fabs(a->post_regs().xmm_f(0) - hostAnim));
      if (!(c.post_regs().rax & 0xff)) continue;
      auto inner = zt::inner_all(rec, falls, c);
      if (inner.size() != 1) {
        chk.eq_u32((uint32_t)inner.size(), 1, "fall transitions in a taken CheckTransitions", c.frame);
        continue;
      }
      auto want = inner[0]->pre_dump("data");
      abilities::AirDiveFall x{};
      x.entity = ts::at<uint32_t>(want, 0);
      x.type = 0xb;
      x.startY = ts::at<float>(c.pre_dump("posy"), 0);
      x.time = ts::at<float>(want, 0x60);
      x.f68 = ts::at<float>(want, 0x68);
      const state::FallRequest got = msm2host::airDiveFallRequest(x);
      const auto* g = reinterpret_cast<const uint8_t*>(&got);
      char what[40];
      for (uint32_t off = 0; off < sizeof got; off++) {
        if ((off >= 0x55 && off <= 0x57) || off >= 0x9a) continue;
        const uint8_t mask = off == 0x99 ? 0x0f : 0xff;
        std::snprintf(what, sizeof what, "fall request +0x%x", off);
        chk.eq_u32(g[off] & mask, want[off] & mask, what, c.frame);
      }
      nfall++;
    }
  }
  std::printf("airdive_host: %llu TransitionAirDive, %llu OnEnter, %llu fall requests; anim time stand-in max diff %.4f s\n",
              (unsigned long long)ntm, (unsigned long long)nenter, (unsigned long long)nfall, maxAnimDiff);
  return chk.report();
}
