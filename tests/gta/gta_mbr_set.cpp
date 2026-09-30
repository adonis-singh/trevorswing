// SetMoveBlendRatio 0xd692d0 (hook mbr_set, gta-re/hook/specs/mbr.spec): limits and mode from `self`, y/x in
// xmm2/xmm3, stack argument 5, the out pair before the call; the out pair after the call compared bit for bit.
#include "gta/input.h"
#include "gta_common.h"

int main(int argc, char** argv) {
  gtatest::Coverage cov;
  int rc = gtatest::run("mbr_set", "mbr_set", argc, argv, [&](const ts::Recording& rec, ts::Checker& chk) {
    for (auto& c : rec.calls("mbr_set")) {
      auto self = c.pre_dump("self");
      gta::MbrLimits lim{ts::at<float>(self, 0x64), ts::at<float>(self, 0x68), (ts::at<uint8_t>(self, 0xb0) & 0x40) != 0};
      float out[2] = {ts::at<float>(c.pre_dump("out"), 0), ts::at<float>(c.pre_dump("out"), 4)};
      const ts::Regs& r = c.pre_regs();
      bool keep_y = ts::at<uint8_t>(c.pre_dump("arg5"), 0) != 0;
      float y = r.xmm_f(2), x = r.xmm_f(3);
      cov.add(lim.vector ? (x != 0.0f ? "vector_lateral" : "vector") :
              keep_y ? "keep_y" :
              y > lim.max ? "clamp_max" :
              y < lim.min ? "clamp_min" :
              y == 0.0f ? "zero" :
              y < 1.0f ? "walk_partial" : "move");
      gta::SetMoveBlendRatio(lim, out, y, x, keep_y);
      auto want = c.post_dump("out");
      bool ok = chk.eq_u32(gtatest::bits(out[0]), ts::at<uint32_t>(want, 0), "out.x", c.frame);
      ok = chk.eq_u32(gtatest::bits(out[1]), ts::at<uint32_t>(want, 4), "out.y", c.frame) && ok;
      if (!ok && chk.failed <= 20)
        std::printf("    y %.9g x %.9g max %.9g min %.9g vector %d keep_y %d -> %.9g %.9g want %.9g %.9g\n",
                    y, x, lim.max, lim.min, lim.vector, keep_y, out[0], out[1],
                    ts::at<float>(want, 0), ts::at<float>(want, 4));
    }
  });
  cov.print();
  return rc;
}
