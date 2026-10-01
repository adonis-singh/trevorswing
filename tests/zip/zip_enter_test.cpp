// HeroStateWebZip processor OnEnter (0x1390520): the fields that feed the motion, compared with the
// recorded post-state (duration and motion setup, called inside OnEnter, are checked by zip_motion).
#include "zip_common.h"

using namespace msm2;
using namespace msm2::zip;

int main(int argc, char** argv) {
  if (argc != 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker enter{"zip_p_enter"};
  uint64_t n = 0;
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    zt::SessionLines lines(dir, enter);
    auto rec = ts::Recording::load(dir, {"zip_p_enter"});
    if (!rec.hook_by_name("zip_p_enter")) continue;
    for (auto& c : rec.calls("zip_p_enter")) {
      WebZipProc p = zt::load<WebZipProc>(c.pre_dump("proc"));
      auto mv = c.pre_dump("mover");  // MoverStandard +0x2c0
      Vec3 vin = MoverVelocity(zt::mover_kin(mv.subspan(0x10)), true);
      ProcEnter(p, c.pre_dump("td").data(), zt::load<Mat4>(c.pre_dump("xform")), zt::vec(mv, 0x600 - 0x2c0), vin);
      WebZipProc w = zt::load<WebZipProc>(c.post_dump("proc"));
      uint64_t f = c.frame;
      zt::eq_vec(enter, p.target, w.target, "target", f);
      zt::eq_vec(enter, p.dir, w.dir, "dir", f);
      zt::eq_vec(enter, p.up0, w.up0, "up0", f);
      zt::eq_vec(enter, p.vin, w.vin, "vin", f);
      enter.eq_u32(p.has168, w.has168, "has168", f);
      enter.eq_u32(p.has174, w.has174, "has174", f);
      if (w.has168) zt::eq_vec(enter, p.p168, w.p168, "p168", f);
      if (w.has174) zt::eq_vec(enter, p.p174, w.p174, "p174", f);
      enter.eq_u32(p.td_2b, w.td_2b, "td_2b", f);
      enter.eq_u32(p.td_8b, w.td_8b, "td_8b", f);
      enter.eq_u32(p.td_8f, w.td_8f, "td_8f", f);
      enter.eq_u32(p.rezip_count, w.rezip_count, "rezip_count", f);
      enter.eq_u32(p.sling_kind, w.sling_kind, "sling_kind", f);
      auto* g = (const uint8_t*)&p;
      auto* e = (const uint8_t*)&w;
      enter.eq_bytes({g + 0x1b0, 8}, {e + 0x1b0, 8}, "flags 0x1b0..0x1b8", f);
      enter.eq_u32(p.b1ba, w.b1ba, "b1ba", f);
      enter.eq_u32(p.b1bb, w.b1bb, "b1bb", f);
      enter.eq_u32(p.root_motion, w.root_motion, "root_motion", f);
      n++;
    }
  }
  std::printf("zip processor enters: %llu\n", (unsigned long long)n);
  return enter.report();
}
