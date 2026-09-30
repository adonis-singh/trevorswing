// Checks that the recorded Physics pre state is complete: the original Physics 0x1334640, run on Linux on
// the recorded pre state with the recorded world query results, reproduces the recorded post state.
#include <cstdio>

#include "compare.h"
#include "oracle.h"

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker chk{"swing_physics_oracle"};
  ts::FieldStats st;
  for (auto& dir : ts::sessions(argc, argv)) {
    auto rec = ts::Recording::load(dir);
    auto cases = ts::physics_cases(rec);
    uint64_t before = chk.failed, n0 = chk.checked;
    for (auto& c : cases) {
      auto r = ts::run_original_physics(c);
      chk.eq_u32((uint32_t)r.query_errors, 0, "world query count", c.frame);
      ts::compare_drv(chk, st, r.drv, c.drv_post, c.frame);
      for (int k = 0; k < 3; ++k) chk.eq_f32(r.disp[k], c.disp[k], "disp", c.frame);
      chk.eq_bytes(r.camhint, c.camhint_post, "camhint", c.frame);
      chk.eq_u32(r.trk76c, c.trk76c_post, "trk+0x76c", c.frame);
    }
    std::printf("%s: %zu Physics calls, %llu checks, %llu mismatches\n", dir.c_str(), cases.size(),
                (unsigned long long)(chk.checked - n0), (unsigned long long)(chk.failed - before));
  }
  st.print("swing_physics_oracle");
  return chk.report();
}
