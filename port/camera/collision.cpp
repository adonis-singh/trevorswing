// CameraCollisionLine world query: vf 0x58 0x334bcd0 (GetMaxAvailableDistance), its sample list post-pass 0x334c7d0,
// and vf 0x60 0x334a440 that calls it with the filters.
#include <cstring>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;

void CollisionLine_Finish(CollisionLine& l) {
  const uint32_t n = l.n;
  if (n == 0) return;
  for (uint32_t i = 0; i + 1 < n; i++)
    for (uint32_t j = i + 1; j < n; j++)
      if (!(l.e[j].v >= l.e[i].v)) {
        CollisionLine::Sample t = l.e[i];
        l.e[i] = l.e[j];
        l.e[j] = t;
      }
  // Samples inside another entry / exit pair (depth > 0) are dropped; the last sample is not visited.
  int32_t depth = 0;
  for (uint32_t i = 0; i + 1 < n; i++) {
    uint8_t h = l.e[i].hit;
    if (h == 0) {
      if (depth > 0) h = l.e[i].hit = 2;
      depth++;
    }
    if (h == 1) {
      depth = depth != 0 ? depth - 1 : 0;
      if (depth > 0) l.e[i].hit = 2;
    }
  }
  CollisionLine::Sample keep[64];
  uint32_t k = 0;
  for (uint32_t i = 0; i < n; i++)
    if (l.e[i].hit != 2) keep[k++] = l.e[i];
  std::memset(l.e, 0, sizeof l.e);
  std::memcpy(l.e, keep, k * sizeof keep[0]);
  l.n = k;
  for (uint32_t i = 0; i < k; i++)
    if (l.e[i].hit == 0) {
      l.first = l.e[i].v;
      break;
    }
  for (uint32_t s = 0; s < k; s++)
    if (l.e[k - s - 1].hit == 1) {
      l.lim = l.e[k - s - 1].v;
      break;
    }
}

void CameraCollisionLine_Query(CollisionLine& line, const CollisionLineCfg& cfg, const Vec3& from, const Vec3& dir,
                               float margin, float min_dist, SweepSet set, float& a, float& b, CollisionSweeps& w) {
  const float zero = 0.0f, one = F(0x3f800000), soft = F(0x3eb33333);
  const float dist = Len(dir);
  a = dist;
  b = dist;
  line.first = one;
  line.lim = F(0x40000000);
  line.n = 0;
  if (!cfg.enabled) return;
  const Vec3 cam = dir + from;
  const Vec3 near = SetLen(dir, cfg.r_target) + from;
  const Vec3 n = Norm(dir);
  // Distance of a hit along the line, measured from `from`.
  auto along = [&](const CollisionHit& h) { return Len(Proj(h.pos - from, n)); };
  // Soft geometry (hit flag bit 6) only counts within 0.35 of the full distance.
  auto near_end = [&](float d) { return d > (dist - soft) - margin; };
  std::vector<CollisionHit> hits;

  const bool first = w.sweep(near, cam, cfg.r_target, set, hits);
  if (first)
    for (const CollisionHit& h : hits) {
      float d = along(h);
      if (!(d >= min_dist)) continue;
      float x = d - margin;
      if (h.flags & 0x40) {
        bool cl = near_end(d);
        if (line.n < 64) {
          line.e[line.n].v = fmin_sse(fmax_sse(x, zero) / dist, one);
          line.e[line.n].hit = 0;
          line.n++;
        }
        if (!cl) continue;
      }
      a = fmin_sse(fmax_sse(x, zero), a);
    }
  if (w.sweep(cam, near, cfg.r_target, set, hits))
    for (const CollisionHit& h : hits) {
      float d = along(h);
      if (!(d >= min_dist)) continue;
      if (!(h.flags & 0x40) || line.n >= 64) continue;
      line.e[line.n].v = fmin_sse((d + margin) / dist, one);
      line.e[line.n].hit = 1;
      line.n++;
    }
  if (first && w.sweep(near, cam, cfg.r_limit, set, hits))
    for (const CollisionHit& h : hits) {
      float d = along(h);
      if (!(d >= min_dist)) continue;
      if ((h.flags & 0x40) && !near_end(d)) continue;
      b = fmin_sse(fmax_sse(d - margin, zero), b);
    }
  CollisionLine_Finish(line);
}

void CameraCollision_Query(CollisionLine& line, const CollisionLineCfg& cfg, const CollisionQueryGame& g,
                           const Vec3& from, const Vec3& dir, float margin, float min_dist, float& d_target,
                           float& d_limit, CollisionSweeps& w) {
  CameraCollisionLine_Query(line, cfg, from, dir, margin, min_dist, g.platform ? SweepSet::NotPlatform : SweepSet::All,
                            d_target, d_limit, w);
  if (!g.platform) return;
  float a, b;
  CameraCollisionLine_Query(line, cfg, from - g.offset, dir, margin, min_dist, SweepSet::Platform, a, b, w);
  d_target = fmin_sse(d_target, a);
  d_limit = fmin_sse(d_limit, b);
}

}  // namespace msm2::camera
