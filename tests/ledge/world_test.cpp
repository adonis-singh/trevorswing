// Host-side LedgePaths check on the Los Santos file (volumes/runtime/ledgeworld.h over port/ledge):
//  - every path's curve object, built by InitFromBaked from the embedded MSM2 records, has the file's point
//    count and world points (tslp::Point, within 1e-3 m);
//  - the candidate query (an XZ grid) returns what a scan of every path's world bounding sphere returns, in path
//    order, for spheres of 1 to 300 m around sampled paths;
//  - HunterFrame (Update spheres, LedgeWorld candidate query, filler) above sampled paths: every entry lies on
//    its path (tslp::View::closest within 1e-3 m) and satisfies its list's limits; AssignRef of the entry
//    (LedgeRef refresh) puts it back on its path at the same point, with a unit tangent along the entry's.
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

  uint64_t queries = 0, hits = 0;
  std::vector<const CurveXform*> got(512), want;
  for (uint32_t i = 0; i < npaths; i += 7)
    for (float r : {1.0f, 6.0f, 40.0f, 300.0f}) {
      const tslp::Path& p = v.paths[i];
      Sphere s{};
      s.center = {p.center[0] + 3.0f, p.center[1], p.center[2] - 2.0f};
      s.radius = r;
      const int n = world.query(s, 4, got.data(), 512);
      want.clear();
      for (uint32_t k = 0; k < npaths && want.size() < 512; ++k) {
        const CurveXform& x = world.xform(k);
        const Mat4& m = x.m;
        const float sc = std::fmax(std::fmax(x.scale.x, x.scale.y), x.scale.z) * x.radius;
        const float c[3] = {m.r[0].x * x.center.x + m.r[1].x * x.center.y + m.r[2].x * x.center.z + m.r[3].x,
                            m.r[0].y * x.center.x + m.r[1].y * x.center.y + m.r[2].y * x.center.z + m.r[3].y,
                            m.r[0].z * x.center.x + m.r[1].z * x.center.y + m.r[2].z * x.center.z + m.r[3].z};
        const float dx = c[0] - s.center.x, dy = c[1] - s.center.y, dz = c[2] - s.center.z, reach = r + sc;
        if (dx * dx + dy * dy + dz * dz <= reach * reach) want.push_back(&x);
      }
      if (!ck.eq_u32(uint32_t(n), uint32_t(want.size()), "query count", i)) continue;
      for (int k = 0; k < n; ++k) ck.eq_u32(got[k] == want[k], 1, "query path order", i);
      ++queries;
      hits += uint64_t(n);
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
        Entry r;
        std::memset(&r, 0xff, sizeof(r));
        AssignRef(r, e, world);
        const float rp[3] = {r.point.x, r.point.y, r.point.z};
        ck.eq_u32(v.closest(uint32_t(e.handle - 1), rp).dist2 <= 1e-6f, 1, "refreshed point on its path", i);
        const float dx = r.point.x - e.point.x, dyr = r.point.y - e.point.y, dz = r.point.z - e.point.z;
        ck.eq_u32(dx * dx + dyr * dyr + dz * dz <= 1e-6f, 1, "refreshed point at the entry", i);
        const Vec3& T = r.tangent;
        const float tl = std::sqrt(T.x * T.x + T.y * T.y + T.z * T.z);
        ck.eq_u32(std::fabs(tl - 1.0f) <= 1e-5f, 1, "refreshed tangent unit", i);
        if (!lim.vertical) {
          const Vec3& E = e.tangent;
          const float el = std::sqrt(E.x * E.x + E.y * E.y + E.z * E.z);
          ck.eq_u32((E.x * T.x + E.y * T.y + E.z * T.z) / el >= 0.9999f, 1, "refreshed tangent along the entry's", i);
        }
        ck.eq_u32(r.f00 & 0xff, 0, "assigned byte 0", i);
      }
    }
  }
  std::printf("ledge_world: %u paths (%llu straight), %llu queries (%llu paths found), %llu hunter frames, entries per "
              "list:", npaths, (unsigned long long)straight, (unsigned long long)queries, (unsigned long long)hits,
              (unsigned long long)frames);
  for (int l = 0; l < kLists; ++l) std::printf(" %llu", (unsigned long long)entries[l]);
  std::printf("\n");
  delete h;
  return ck.report();
}
