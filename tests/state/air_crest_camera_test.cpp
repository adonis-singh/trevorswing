// Differential test of OverLedgeCameraSettle (port/state/air_crest.cpp), the TargetSettle description the
// OverLedge OnEnter's camera request 0x12f4be0 passes to HeroCameraManager 0x105fce0. Every recorded 0x105fce0 call
// from 0x12f4be0 (cm_ovr_ctx with return address 0x12f4dd1) is replayed: its vf16 matrix is 0x12f4be0's local at
// rbp-0x70, which the call's stack dump holds at +0x98. The slot (r8) must be 0 and the description (r9) must match
// in +0x00..+0x38 and the mode +0x40; the debug name pointer +0x38 is not kept and +0x44 is not written.
// Usage: state_air_crest_camera <recordings> <test set>
#include <cstdio>
#include <cstring>

#include "msm2/state_air_crest.h"
#include "tree.h"

using namespace msm2;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"state_air_crest_camera"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, {"cm_ovr_ctx"});
    ts::Checker chk{"state_air_crest_camera"};
    int n = 0, other = 0;
    for (const ts::Call& c : rec.calls("cm_ovr_ctx")) {
      auto stk = c.pre_dump("stk");
      if (st::load<uint64_t>(stk, 0) - rec.image_base != 0x12f4dd1) {
        other++;
        continue;
      }
      const Mat4 m = st::load<Mat4>(stk, 0x98);
      const camera::CameraSettleDesc got = state::OverLedgeCameraSettle(m);
      auto want = c.pre_dump("desc");
      chk.eq_u32(uint32_t(c.pre_regs().r8), 0, "0x105fce0 slot", c.frame);
      const auto* g = reinterpret_cast<const uint8_t*>(&got);
      chk.eq_bytes({g, 0x38}, want.subspan(0, 0x38), "0x12f4be0 desc +0x00..+0x38", c.frame);
      chk.eq_bytes({g + 0x40, 4}, want.subspan(0x40, 4), "0x12f4be0 desc mode", c.frame);
      n++;
    }
    std::fprintf(stderr, "%s: %d OverLedge camera requests (%d other 0x105fce0 calls)\n",
                 st::session_name(dir).c_str(), n, other);
    all.add(chk, st::session_name(dir));
  }
  return all.report();
}
