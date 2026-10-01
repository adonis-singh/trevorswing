// Differential test of the LedgePath curve queries as called by the LedgePathHunter filler 0xfa1bb0:
// closest point 0x29e7400 (linear), 0x29e7250 (spline), 0x29e75a0 (vertical line, segment form) and the
// tangent 0x310f410. Curves are rebuilt from the dumped curve transform and arrays; each output (point,
// t, distance, tangent) is compared bit for bit. Session: dev/ledge-1s (tests/ledge/README.md).
#include <algorithm>
#include <cstdio>
#include <map>

#include "common.h"

using namespace ledgetest;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  const auto rec = ts::Recording::load(std::string(argv[1]) + "/dev/ledge-1s");
  ts::Checker ck{"ledge_curve"};
  uint64_t skipped = 0;

  struct Item {
    const ts::Call* c;
    int kind;  // 0 linear, 1 spline, 2 vertical, 3 tangent
  };
  std::vector<Item> items;
  const auto cpl = rec.calls("lp_cpl"), cps = rec.calls("lp_cps"), cpv = rec.calls("lp_cpv"), tan = rec.calls("lp_tan");
  for (auto& c : cpl) items.push_back({&c, 0});
  for (auto& c : cps) items.push_back({&c, 1});
  for (auto& c : cpv) items.push_back({&c, 2});
  for (auto& c : tan) items.push_back({&c, 3});
  std::sort(items.begin(), items.end(), [&](const Item& a, const Item& b) { return a.c->pre < b.c->pre; });

  std::map<uint32_t, const ts::Call*> last_cp;  // by thread
  for (auto& it : items) {
    const ts::Call& c = *it.c;
    if (it.kind == 3) {
      auto f = last_cp.find(c.pre->tid);
      if (f == last_cp.end() || f->second->pre_regs().rcx + 0x80 != c.pre_regs().rcx) {
        std::fprintf(stderr, "frame %llu: tangent without its closest-point call\n", (unsigned long long)c.frame);
        return 1;
      }
      OwnedCurve o;
      curve_from(o, *f->second, 0);
      if (!o.fits()) {
        ++skipped;
        continue;
      }
      const Vec3 got = Tangent(o.x.curve, c.pre_regs().xmm_f(2));
      const Vec3 want = v3(c.post_dump("out"));
      ck.eq_f32(got.x, want.x, "tangent.x", c.frame);
      ck.eq_f32(got.y, want.y, "tangent.y", c.frame);
      ck.eq_f32(got.z, want.z, "tangent.z", c.frame);
      continue;
    }
    last_cp[c.pre->tid] = &c;
    OwnedCurve o;
    curve_from(o, c, 0);
    if (!o.fits()) {
      ++skipped;
      continue;
    }
    float t = -1.0f, dist = -1.0f;
    Vec3 got;
    const char* names[3][5] = {{"lin.x", "lin.y", "lin.z", "lin.t", "lin.dist"},
                               {"spl.x", "spl.y", "spl.z", "spl.t", "spl.dist"},
                               {"ver.x", "ver.y", "ver.z", "ver.t", "ver.dist"}};
    if (it.kind == 0) {
      got = ClosestPolylineWorld(o.x, v3(c.pre_dump("p")), &t, &dist);
    } else if (it.kind == 1) {
      got = ClosestSplineWorld(o.x, v3(c.pre_dump("p")), &t, &dist, ts::at<int32_t>(c.pre_dump("args"), 8));
    } else {
      got = ClosestToSegmentWorld(o.x, v3(c.pre_dump("a")), v3(c.pre_dump("b")), &t, &dist,
                                  ts::at<int32_t>(c.pre_dump("args"), 0x10));
    }
    const Vec3 want = v3(c.post_dump("out"));
    const char* const* n = names[it.kind];
    ck.eq_f32(got.x, want.x, n[0], c.frame);
    ck.eq_f32(got.y, want.y, n[1], c.frame);
    ck.eq_f32(got.z, want.z, n[2], c.frame);
    ck.eq_f32(t, ts::at<float>(c.post_dump("t"), 0), n[3], c.frame);
    ck.eq_f32(dist, ts::at<float>(c.post_dump("idx"), 0), n[4], c.frame);
  }
  std::printf("ledge_curve: %zu linear, %zu spline, %zu vertical, %zu tangent calls; %llu skipped (over 128 points)\n",
              cpl.size(), cps.size(), cpv.size(), tan.size(), (unsigned long long)skipped);
  return ck.report();
}
