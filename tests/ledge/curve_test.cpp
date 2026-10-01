// Differential test of the LedgePath curve queries as called by the LedgePathHunter filler 0xfa1bb0:
// closest point 0x29e7400 (linear), 0x29e7250 (spline), 0x29e75a0 (vertical line, segment form) and the
// tangent 0x310f410. Curves are rebuilt from the dumped curve transform and arrays of each record; each
// output (point, t, distance, tangent) is compared bit for bit. Curves longer than the dumps are skipped.
#include <cstdio>

#include "common.h"

using namespace ledgetest;

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Checker ck{"ledge_curve"};
  uint64_t n[4] = {}, skipped = 0;
  const char* names[3][5] = {{"lin.x", "lin.y", "lin.z", "lin.t", "lin.dist"},
                             {"spl.x", "spl.y", "spl.z", "spl.t", "spl.dist"},
                             {"ver.x", "ver.y", "ver.z", "ver.t", "ver.dist"}};
  for (auto& dir : ts::testset(argv[1], argv[2])) {
    const auto rec = ts::Recording::load(dir, {"lp_cpl", "lp_cps", "lp_cpv", "lp_tan"});
    const char* hooks[4] = {"lp_cpl", "lp_cps", "lp_cpv", "lp_tan"};
    for (int kind = 0; kind < 4; ++kind) {
      for (auto& c : rec.calls(hooks[kind])) {
        OwnedCurve o;
        curve_from(o, c, 0);
        if (!o.fits()) {
          ++skipped;
          continue;
        }
        ++n[kind];
        const Vec3 want = v3(c.post_dump("out"));
        if (kind == 3) {
          const Vec3 got = Tangent(o.x.curve, c.pre_regs().xmm_f(2));
          ck.eq_f32(got.x, want.x, "tangent.x", c.frame);
          ck.eq_f32(got.y, want.y, "tangent.y", c.frame);
          ck.eq_f32(got.z, want.z, "tangent.z", c.frame);
          continue;
        }
        float t = -1.0f, dist = -1.0f;
        Vec3 got;
        if (kind == 0) {
          got = ClosestPolylineWorld(o.x, v3(c.pre_dump("p")), &t, &dist);
        } else if (kind == 1) {
          got = ClosestSplineWorld(o.x, v3(c.pre_dump("p")), &t, &dist, ts::at<int32_t>(c.pre_dump("args"), 8));
        } else {
          got = ClosestToSegmentWorld(o.x, v3(c.pre_dump("a")), v3(c.pre_dump("b")), &t, &dist,
                                      ts::at<int32_t>(c.pre_dump("args"), 0x10));
        }
        const char* const* nm = names[kind];
        ck.eq_f32(got.x, want.x, nm[0], c.frame);
        ck.eq_f32(got.y, want.y, nm[1], c.frame);
        ck.eq_f32(got.z, want.z, nm[2], c.frame);
        ck.eq_f32(t, ts::at<float>(c.post_dump("t"), 0), nm[3], c.frame);
        ck.eq_f32(dist, ts::at<float>(c.post_dump("idx"), 0), nm[4], c.frame);
      }
    }
  }
  std::printf("ledge_curve: %llu linear, %llu spline, %llu vertical, %llu tangent calls; %llu skipped (over the dumps)\n",
              (unsigned long long)n[0], (unsigned long long)n[1], (unsigned long long)n[2], (unsigned long long)n[3],
              (unsigned long long)skipped);
  return ck.report();
}
