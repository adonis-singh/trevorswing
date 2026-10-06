// Differential test of WingsLevelingSettle (port/abilities/web_wings.cpp), the TargetSettle description the glide
// update 0x143fbe0 passes to HeroCameraManager 0x105fce0 0.2 s after the deploy. Every recorded 0x105fce0 call from
// 0x143fbe0 (cm_ovr_ctx with return address 0x143fdcd) is replayed: its vf16 matrix is 0x143fbe0's local at
// rbp-0x40, which the call's stack dump holds at +0xc8. The slot (r8) must be 0 and the description (r9) must match
// in +0x00..+0x38 and the mode +0x40; the debug name pointer +0x38 is not kept and +0x44 is not written.
// Usage: abilities_wings_leveling <recordings> <session list> (tests/abilities/wings_leveling_sessions.txt)
#include <cstdio>
#include <cstring>

#include "../state/tree.h"
#include "msm2/abilities_web_wings.h"

using namespace msm2;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  st::SessionChecks all{"abilities_wings_leveling"};
  int total = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir, {"cm_ovr_ctx"});
    ts::Checker chk{"abilities_wings_leveling"};
    int n = 0;
    for (const ts::Call& c : rec.calls("cm_ovr_ctx")) {
      auto stk = c.pre_dump("stk");
      if (st::load<uint64_t>(stk, 0) - rec.image_base != 0x143fdcd) continue;
      const camera::CameraSettleDesc got = abilities::WingsLevelingSettle(st::load<Mat4>(stk, 0xc8));
      auto want = c.pre_dump("desc");
      chk.eq_u32(uint32_t(c.pre_regs().r8), 0, "0x105fce0 slot", c.frame);
      const auto* g = reinterpret_cast<const uint8_t*>(&got);
      chk.eq_bytes({g, 0x38}, want.subspan(0, 0x38), "0x143fbe0 desc +0x00..+0x38", c.frame);
      chk.eq_bytes({g + 0x40, 4}, want.subspan(0x40, 4), "0x143fbe0 desc mode", c.frame);
      n++;
    }
    std::fprintf(stderr, "%s: %d wings leveling requests\n", st::session_name(dir).c_str(), n);
    total += n;
    all.add(chk, st::session_name(dir));
  }
  if (!total) {
    std::fprintf(stderr, "no wings leveling request in the sessions\n");
    return 1;
  }
  return all.report();
}
