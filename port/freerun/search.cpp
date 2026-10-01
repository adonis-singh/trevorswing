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

FitStatus Fit(const FreeRunTargeting& h, const FitRequest& rq, const SegCandidate& c, const CandidateScore& s,
              uint32_t index, FitResult* out, bool force, FitWorld& w) {
  const uint32_t fl = s.flags;
  if (fl & kScorePairMask) return kFitRejected;
  const sf dx = sf(c.e.point.x) - rq.origin.x, dy = sf(c.e.point.y) - rq.origin.y, dz = sf(c.e.point.z) - rq.origin.z;
  // The comiss branches decide each NaN case: jb rejects it, ja / jae let it through.
  if (!force) {
    if (!(dy >= sf(rq.dyMin)) || dy > sf(rq.dyMax)) return kFitRejected;
    const sf extra = h.perched && (fl & kScoreFlagB) ? 2.0f : 0.0f;
    const sf along = (dy * rq.dir.y + dx * rq.dir.x) + dz * rq.dir.z;
    if (along > extra + rq.alongMax) return kFitRejected;
    if (!(along >= sf(0.05f))) return kFitTooClose;
    if (!(along >= sf(rq.alongNear)) && !(dy >= sf(0.42f))) return kFitTooClose;
  }
  const bool kind4 = s.kind == 4;
  if (!(fl & (kScoreFlag4 | kScoreFlag5)) && (!rq.allowKind4 || !kind4)) return kFitRejected;
  if (!force) {
    if (!rq.allowAhead && (fl & kScoreAhead)) return kFitRejected;
    if (rq.onlyAhead && !(fl & kScoreAhead)) return kFitRejected;
  }
  const sf adx = fabs_bits(dx), adz = fabs_bits(dz);
  const sf m = fmax_sse(fmax_sse(adz, sf(0.0f)), adx);
  sf nx = dx, nz = dz;
  if (m > sf(0.0f)) {
    const sf k0 = sf(1.0f) / m;
    const sf z = dz * k0, x = dx * k0;
    const sf k = sf(1.0f) / sqrt_ss(z * z + x * x);
    nz = k * z, nx = k * x;
  }
  const Vec3 facing = (fl & kScoreSkip) ? Vec3{float(-nx), -0.0f, float(-nz)} : c.e.side;
  const sf m2 = fmax_sse(adz, adx);
  const sf z2 = dz * (sf(1.0f) / m2), x2 = dx * (sf(1.0f) / m2);
  const sf flatDist = sf(0.0f) < m2 ? sqrt_ss(z2 * z2 + x2 * x2) * m2 : sf(0.0f);
  const sf sideDot = nz * rq.dir.z + nx * rq.dir.x;
  const sf fdot = (sf(facing.x) * rq.dir.x + sf(facing.y) * rq.dir.y) + sf(rq.dir.z) * facing.z;
  bool ahead = fdot > sf(0.0f);
  const sf fe = ahead ? -fdot : fdot;
  if (!ahead && (fl & kScoreSkip)) ahead = nz * c.e.side.z + nx * c.e.side.x > sf(0.0f);
  const bool facingOk = -fe >= sf(rq.facingMin) && sideDot >= sf(rq.sideMin);
  const sf wgt = fmin_sse(fmax_sse((fabs_bits(fe) - sf(0.92f)) * sf(0x1.0aaaaap+4f), sf(0.0f)), sf(1.0f));
  const Vec3 across = Norm({rq.dir.z, 0.0f, -rq.dir.x});
  const sf lateral = (dx * across.x + dy * across.y) + dz * across.z;
  const sf reach = (sf(Ramp(float(flatDist), 0.0f, rq.reachDist)) * (sf(rq.reachFar) - rq.reachNear) + rq.reachNear) *
                       ((sf(1.0f) - rq.reachOblique) * wgt + rq.reachOblique) +
                   ((fl & kScoreShort) ? sf(0.15f) : sf(0.0f));
  const bool reached = reach > fabs_bits(lateral);
  const bool pass = rq.needBoth ? facingOk && reached : facingOk || (reached && sideDot > sf(0.0f));
  if (!pass && !force) return kFitRejected;
  Vec3 point = c.e.point;
  float t = c.e.t;
  if (!rq.keepPoint && (fl & kScoreFlagD)) {
    point = s.point, t = 0.0f;
    const sf d = ((sf(point.x) - rq.origin.x) * rq.dir.x + (sf(point.y) - rq.origin.y) * rq.dir.y) +
                 (sf(point.z) - rq.origin.z) * rq.dir.z;
    if (!(d >= sf(0.0f))) return kFitRejected;
  }
  uint8_t mk[4];
  const bool hasMarkup = w.markupBytes(s.markup, mk);
  out->target.entity = w.entityId(c.e.handle);
  out->target.facing = facing;
  out->target.point = point;
  out->target.t = t;
  out->target.index = index;
  out->target.reversed = ahead ? c.e.flag == 0 : c.e.flag;
  out->target.kind4 = kind4;
  out->target.twoSided = fl >> 5 & 1;
  out->target.flagB = fl >> 2 & 1;
  if (hasMarkup) {
    out->target.markup[0] = mk[0] == 0, out->target.markup[1] = mk[1], out->target.markup[2] = mk[2],
    out->target.markup[3] = mk[3];
  } else {
    std::memset(out->target.markup, 0, sizeof out->target.markup);
  }
  out->flatOffset = {float(dx), 0.0f, float(dz)};
  out->flatDir = {float(nx), 0.0f, float(nz)};
  out->facingDot = float(fe);
  out->sideDot = float(sideDot);
  out->lateral = float(lateral);
  out->flatDist = float(flatDist);
  out->ahead = fl & kScoreAhead;
  return kFit;
}

void IssueRunLaunchValidation(FreeRunTargeting& h, LaunchSweepWorld& w) {
  if (!h.fit.clear) {
    h.launchIssued = 0;
    return;
  }
  const sf hx = h.frame.r[3].x, hz = h.frame.r[3].z, px = h.fit.point.x, pz = h.fit.point.z;
  const Vec3 from{float(hx), float(sf(1.0f) + h.frame.r[3].y), float(hz)};
  const Vec3 to{float(px), float(sf(1.0f) + h.fit.point.y), float(pz)};
  sf dx = px - hx, dz = pz - hz;
  const Vec3 mid{float(dx * sf(0.5f) + hx), fmax_sse(to.y, from.y), float(dz * sf(0.5f) + hz)};
  const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), sf(0.0f)));
  if (m > sf(0.0f)) {
    const sf k0 = sf(1.0f) / m;
    const sf z = k0 * dz, x = k0 * dx;
    const sf k = sf(1.0f) / sqrt_ss(x * x + z * z);
    dz = z * k, dx = x * k;
  }
  const Vec3 beyond{float(dx * sf(0.66f) + px), to.y, float(dz * sf(0.66f) + pz)};
  const Vec3 below{beyond.x, float(sf(to.y) - sf(10.0f)), beyond.z};
  h.launchSweeps[0] = w.issueSweep(from, mid, 0.2f);
  h.launchSweeps[1] = w.issueSweep(mid, to, 0.2f);
  const Vec3 over{from.x, fmax_sse(from.y, to.y), from.z};
  h.launchSweeps[2] = w.issueSweep(from, over, 0.2f);
  h.launchSweeps[3] = w.issueSweep(over, to, 0.2f);
  h.launchDropSweep = w.issueSweep(beyond, below, 0.05f);
  h.launchIssued = 1;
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
