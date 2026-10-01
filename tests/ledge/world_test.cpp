// Host-side LedgePaths check on the Los Santos file (volumes/runtime/ledgeworld.h over port/ledge):
//  - every path's curve object, built by InitFromBaked from the embedded MSM2 records, has the file's point
//    count and world points (tslp::Point, within 1e-3 m);
//  - HunterFrame (Update spheres, LedgeWorld candidate query, filler) above sampled paths: every entry lies on
//    its path (tslp::View::closest within 1e-3 m) and satisfies its list's limits.
// Usage: ledge_world <file.tslp>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <vector>

#include "ledgeworld.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::ledge;

int main(int argc, char** argv) {
  if (argc < 2) return 2;
  ts::set_game_mxcsr();
  std::ifstream f(argv[1], std::ios::binary);
  const std::vector<char> file((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
  tslp::LedgeWorld world(file.data());
  const tslp::View& v = world.view();
  const uint32_t npaths = v.header->path_count;
  ts::Checker ck{"ledge_world"};

  uint64_t straight = 0;
  for (uint32_t i = 0; i < npaths; ++i) {
    const tslp::Path& p = v.paths[i];
    const CurveXform& x = world.xform(i);
    ck.eq_u32(x.curve.npts, p.point_count, "point count", i);
    straight += (x.curve.flags & 0x80) != 0;
    for (uint32_t k = 0; k < p.point_count; ++k) {
      const float* w = v.points[p.first_point + k].pos;
      const Vec3& l = x.curve.pts[k];
      const float got[3] = {l.x + x.m.r[3].x, l.y + x.m.r[3].y, l.z + x.m.r[3].z};
      for (int a = 0; a < 3; ++a) ck.eq_u32(std::fabs(got[a] - w[a]) <= 1e-3f, 1, "world point", i);
    }
  }

  auto* h = new Hunter;
  InitHunter(*h, {8.0f, 0.5f, 4.0f, -2.0f}, {3.0f, 1.0f, 0.1f, 12.0f});
  uint64_t frames = 0, entries[kLists] = {};
  for (uint32_t i = 0; i < npaths; i += 17) {
    const tslp::Path& p = v.paths[i];
    const Vec3 P{p.center[0] + 1.5f, p.center[1] + 1.0f, p.center[2] - 1.0f};
    HunterFrame(*h, P, {0.0f, 0.0f, 1.0f}, world, world);
    ++frames;
    for (int l = 0; l < kLists; ++l) {
      const ListLimits lim = Limits(h->cfg, l);
      for (int k = 0; k < h->count[l]; ++k) {
        const Entry& e = h->lists[l][k];
        ++entries[l];
        const bool known = e.handle >= 1 && e.handle <= npaths;
        if (!ck.eq_u32(known, 1, "entry handle", i)) continue;
        const float pt[3] = {e.point.x, e.point.y, e.point.z};
        const tslp::Closest c = v.closest(uint32_t(e.handle - 1), pt);
        ck.eq_u32(c.dist2 <= 1e-6f, 1, "entry point on its path", i);
        const float dy = std::fabs(e.point.y - P.y);
        ck.eq_u32(dy > lim.dyMin && dy < lim.dyMax, 1, "entry height band", i);
      }
    }
  }
  std::printf("ledge_world: %u paths (%llu straight), %llu hunter frames, entries per list:", npaths,
              (unsigned long long)straight, (unsigned long long)frames);
  for (int l = 0; l < kLists; ++l) std::printf(" %llu", (unsigned long long)entries[l]);
  std::printf("\n");
  delete h;
  return ck.report();
}
