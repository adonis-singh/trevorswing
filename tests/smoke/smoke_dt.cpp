// Reader check: HeroLocal::UpdateA receives (float) of the recorded f64 frame dt in xmm1 on every frame.
#include "recording.h"

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::Checker chk{"smoke_dt"};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    auto rec = ts::Recording::load(dir);
    if (!rec.hook_by_name("hero_update")) continue;
    for (auto& c : rec.calls("hero_update"))
      chk.eq_f32(c.pre_regs().xmm_f(1), (float)rec.frame(c.frame).dt_f64(), "hero dt", c.frame);
  }
  return chk.report();
}
