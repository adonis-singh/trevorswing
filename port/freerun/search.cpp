// HeroFreeRunTargeting search phase 0x109c4f0 / 0x10a4ca0 (docs/re/abilities/free-run.md).
#include <cstring>

#include "msm2/freerun.h"
#include "msm2/launch_gather.h"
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
    // comiss / ja: the lateral and vertical tests pass NaN, the along test fails it.
    if (fabs_bits((dy * q.perp.y + dx * q.perp.x) + dz * q.perp.z) > (r + q.lateral) + margin) continue;
    if (fabs_bits(dy) > (fmax_sse(fabs_bits(sf(q.dyMin)), sf(q.dyMin)) + r) + margin) continue;
    n += ledge::Collect(q, out + n, max - n, kFlatBlend0, kFlatBlend1, world);
    if (n == max) break;
  }
  if (n > 1) Qsort(out, n, sizeof(SegCandidate), ByAlong);
  return n;
}

void DirectedCandidates(FreeRunTargeting& h, const FreeRunConfig& cfg, DirectedWorld& w) {
  h.cand2Count = 0;
  const Vec3 hero{h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z};
  Vec3 dir;
  sf dist;
  if (h.directedTarget) {
    Vec3 p;
    if (!w.targetPosition(h.directedTarget, &p)) return;
    sf dx = sf(p.x) - hero.x, dz = sf(p.z) - hero.z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    dist = 0.0f;
    // comiss / jbe: NaN takes the zero branch.
    if (m > sf(0.0f)) {
      const sf s = sf(1.0f) / m;
      dz = s * dz, dx = s * dx;
      const sf l = sqrt_ss(dz * dz + dx * dx);
      const sf k = sf(1.0f) / l;
      dx = dx * k, dz = dz * k;
      dist = m * l;
    }
    dir = {float(dx), 0.0f, float(dz)};
    h.directedDir = dir;
  } else {
    // ucomiss / jne: NaN reads as zero.
    const auto set = [](float v) { return v != 0.0f && v == v; };
    if (!set(h.directedDir.x) && !set(h.directedDir.y) && !set(h.directedDir.z)) return;
    dir = h.directedDir;
    dist = cfg.directedAlong;
  }
  ledge::SegQuery q = ledge::InitQuery();
  ledge::SetLine(q, hero, dir);
  q.lateral = float(sf(1.0f) + cfg.directedLateral);
  q.dyMax = float(sf(cfg.directedDy) + sf(1.0f));
  q.dyMin = float(-sf(cfg.directedDy) - sf(1.0f));
  q.alongMax = float((cfg.directedAlong >= 0.0f ? sf(cfg.directedAlong) : dist) + sf(1.0f));
  q.alongMin = 0.0f;
  q.flat = 1;
  h.cand2Count = Candidates(h, h.cand2, kCandidateCap, q, w);
}

namespace {

Vec3 FacingSide(const SegCandidate& c) {
  return c.e.flag ? Vec3{-c.e.side.x, -c.e.side.y, -c.e.side.z} : c.e.side;
}

}  // namespace

void Score(const FreeRunTargeting& h, CandidateScore* score, SegCandidate* cand, uint32_t n, ScoreWorld& w) {
  for (uint32_t i = 0; i < n; ++i) {
    uint32_t f1c;
    bool f133;
    if (w.markup(cand[i].e.handle, &f1c, &f133)) {
      if (f133) score[i].flags |= kScoreMarkup133;
      score[i].markup = f1c;
    } else {
      if (h.flag114) score[i].flags |= kScoreNoMarkup;
      score[i].markup = 0;
    }
  }
  for (uint32_t i = 0; i < n; ++i) {
    SegCandidate& c = cand[i];
    CandidateScore& s = score[i];
    const ledge::CurveXform* x = w.transform(c.e.handle);
    uint64_t pf;
    w.pathComponent(c.compHandle, &pf, &s.kind);
    const auto flag = [pf](int bit) { return (pf >> bit & 1) != 0; };
    bool twoSided = flag(2);
    if (flag(4)) s.flags |= kScoreFlag4;
    if (flag(5)) s.flags |= kScoreFlag5;
    if (flag(0xb)) s.flags |= kScoreFlagB;
    if (flag(0xe)) s.flags |= kScoreFlagE;
    if (s.kind != 0) s.flags |= kScoreKind;
    if (s.kind == 4) {
      s.flags |= kScoreSkip | kScoreShort;
      twoSided = true;
    }
    const sf dx = sf(c.e.point.x) - h.frame.r[3].x, dy = sf(c.e.point.y) - h.frame.r[3].y,
             dz = sf(c.e.point.z) - h.frame.r[3].z;
    const Vec3& sd = c.e.side;
    if (!twoSided) {
      if (sf(0.0f) < (dy * sd.y + dx * sd.x) + sf(sd.z) * dz) s.flags |= kScoreAhead;
    } else {
      s.flags |= kScoreTwoSided;
      if (sf(0.0f) < (dx * sd.x + dy * sd.y) + dz * sd.z) {
        c.e.flag = c.e.flag != 0;
        ledge::UpdateRef(c.e, w);
      }
    }
    if ((flag(2) && flag(4)) || flag(0xd) || flag(6)) {
      s.flags |= kScoreSkip;
    } else if (x->curve.npts == 2) {
      const Vec3 a = launch::ControlPointWorld(*x, 0), b = launch::ControlPointWorld(*x, 1);
      const sf ex = sf(a.x) - b.x, ey = sf(a.y) - b.y, ez = sf(a.z) - b.z;
      if (!((ey * ey + ex * ex) + ez * ez >= sf(0.09f))) s.flags |= kScoreSkip | kScoreShort;
    }
    if (flag(0xd)) {
      s.flags |= kScoreFlagD;
      s.point = launch::ControlPointWorld(*x, 0);
    }
    // comiss / ja and jae: NaN passes every pair test.
    for (uint32_t j = i + 1; j < n; ++j) {
      if ((s.flags | score[j].flags) & kScorePairMask) continue;
      const Vec3 ti = FacingSide(c), tj = FacingSide(cand[j]);
      if ((sf(ti.x) * tj.x + sf(ti.y) * tj.y) + sf(ti.z) * tj.z > sf(-0.9f)) continue;
      const sf px = sf(c.e.point.x) - cand[j].e.point.x, py = sf(c.e.point.y) - cand[j].e.point.y,
               pz = sf(c.e.point.z) - cand[j].e.point.z;
      if (pz * pz + px * px >= sf(0.25f)) continue;
      const sf a = fabs_bits((px * tj.x + py * tj.y) + pz * tj.z);
      const sf b = fabs_bits((px * ti.x + py * ti.y) + pz * ti.z);
      if (!(fmin_sse(b, a) >= sf(0.25f)) && !(fabs_bits(py) >= sf(0.2f))) {
        s.flags |= kScoreOpposed;
        score[j].flags |= kScoreOpposed;
      }
    }
  }
}

}  // namespace msm2::freerun
