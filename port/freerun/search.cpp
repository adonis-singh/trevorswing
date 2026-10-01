// HeroFreeRunTargeting search phase 0x109c4f0 / 0x10a4ca0 (docs/re/abilities/free-run.md).
#include <cstring>

#include "msm2/freerun.h"
#include "msm2/qsort.h"

namespace msm2::freerun {
namespace {

// 0x10a30f0: by along; NaN compares equal.
int ByAlong(const void* a, const void* b) {
  const float x = static_cast<const SegCandidate*>(a)->along, y = static_cast<const SegCandidate*>(b)->along;
  if (x > y) return 1;
  return y <= x ? 0 : -1;
}

}  // namespace

uint32_t Candidates(const FreeRunTargeting& h, SegCandidate* out, uint32_t max, ledge::SegQuery& q,
                    ledge::SegLookup& world) {
  uint32_t n = 0;
  const sf margin = 0.1f;
  for (uint32_t i = 0; i < h.pathCount; ++i) {
    ledge::Bind(q, h.paths[i], world);
    if (!q.path.comp || (q.path.flags78 >> 12 & 1)) continue;
    sf cx = 0.0f, cy = -1048576.0f, cz = 0.0f, r = 0.0f;
    if (const ledge::CurveXform* o = q.path.owner) {
      const Mat4& m = o->m;
      const sf x = o->center.x, y = o->center.y, z = o->center.z;
      r = fmax_sse(fmax_sse(fabs_bits(sf(o->scale.z)), fabs_bits(sf(o->scale.y))), fabs_bits(sf(o->scale.x))) *
          o->radius;
      cx = ((y * m.r[1].x + x * m.r[0].x) + z * m.r[2].x) + m.r[3].x;
      cz = ((y * m.r[1].z + x * m.r[0].z) + z * m.r[2].z) + m.r[3].z;
      cy = ((y * m.r[1].y + x * m.r[0].y) + z * m.r[2].y) + m.r[3].y;
    }
    const sf dx = cx - q.origin.x, dz = cz - q.origin.z, dy = cy - q.origin.y;
    if (!((sf(q.alongMin) - r) - margin <= (dy * q.flatDir.y + dx * q.flatDir.x) + dz * q.flatDir.z)) continue;
    if (!(fabs_bits((dy * q.perp.y + dx * q.perp.x) + dz * q.perp.z) <= (r + q.lateral) + margin)) continue;
    if (!(fabs_bits(dy) <= (fmax_sse(fabs_bits(sf(q.dyMin)), sf(q.dyMin)) + r) + margin)) continue;
    n += ledge::Collect(q, out + n, max - n, kFlatBlend0, kFlatBlend1, world);
    if (n == max) break;
  }
  if (n > 1) Qsort(out, n, sizeof(SegCandidate), ByAlong);
  return n;
}

}  // namespace msm2::freerun
