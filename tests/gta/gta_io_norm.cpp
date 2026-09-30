// rage::ioValue::GetNorm 0x6d7ee0 (hook io_norm, gta-re/hook/specs/mbr.spec): the ioValue and ReadOptions
// at entry in, xmm0 at return compared bit for bit.
#include <cmath>

#include "gta/input.h"
#include "gta_common.h"

int main(int argc, char** argv) {
  gtatest::Coverage cov;
  int rc = gtatest::run("io_norm", "io_norm", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    for (auto& c : rec.calls("io_norm")) {
      auto v = ts::at<gta::IoValue>(c.pre_dump("value"), 0);
      auto o = ts::at<gta::ReadOptions>(c.pre_dump("opts"), 0);
      float got = gta::IoValue_GetNorm(v, o);
      float raw = std::fabs(v.value * v.scale);
      cov.add(got == 0.0f ? (raw > 0.0f ? "zeroed_nonzero_input" : "zero") :
              std::fabs(got) == 1.0f ? "at_limit" :
              o.deadzone > 0.0f ? "deadzone_remapped" : "passthrough");
      if (!chk.eq_u32(gtatest::bits(got), c.post_regs().xmm_u(0), "norm", c.frame) && chk.failed <= 20)
        std::printf("    value %.9g scale %.9g source %u f3a %02x f3c %02x deadzone %.9g flags %x -> %.9g want %.9g\n",
                    v.value, v.scale, v.source, v.flags3a, v.flags3c, o.deadzone, o.flags, got,
                    c.post_regs().xmm_f(0));
    }
  });
  cov.print();
  return rc;
}
