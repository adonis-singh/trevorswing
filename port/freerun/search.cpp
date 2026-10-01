// HeroFreeRunTargeting search phase 0x109c4f0 / 0x10a4ca0 (docs/re/abilities/free-run.md).
#include <cstring>
#include <utility>

#include "msm2/freerun.h"
#include "msm2/launch_gather.h"
#include "msm2/ledge.h"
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
  const bool hasMarkup = w.scoreMarkup(s.markup, mk) != 0;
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

void IssueRunLaunchValidation(FreeRunTargeting& h, ValidationWorld& w) {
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
  const Validation v = Validation::RunLaunch;
  h.launchSweeps[0] = w.issueSweep(v, from, mid, 0.2f);
  h.launchSweeps[1] = w.issueSweep(v, mid, to, 0.2f);
  const Vec3 over{from.x, fmax_sse(from.y, to.y), from.z};
  h.launchSweeps[2] = w.issueSweep(v, from, over, 0.2f);
  h.launchSweeps[3] = w.issueSweep(v, over, to, 0.2f);
  h.launchDropSweep = w.issueSweep(v, beyond, below, 0.05f);
  h.launchIssued = 1;
}

namespace {

// The sweeps of the step-up and melee vault validations from 1 m above the hero (moved back to at least 0.45 from
// the target) to 1 m above the target: through the point short of it and through the point above the hero.
void HeroToTargetSweeps(const FreeRunTargeting& h, const Vec3& target, Validation v, ValidationWorld& w,
                        uint32_t out[4], Vec3* fromOut, Vec3* toOut) {
  const sf hx = h.frame.r[3].x, hz = h.frame.r[3].z, tx = target.x, tz = target.z;
  Vec3 from{float(hx), float(sf(1.0f) + h.frame.r[3].y), float(hz)};
  const Vec3 to{float(tx), float(sf(1.0f) + target.y), float(tz)};
  const sf dz = tz - hz, dx = tx - hx;
  const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), sf(0.0f)));
  const sf z1 = dz / m, x1 = dx / m;
  const sf l = sqrt_ss(x1 * x1 + z1 * z1);
  const sf dist = sf(0.0f) < m ? l * m : sf(0.0f);
  sf ux = 0.0f, uy = 0.0f, uz = 0.0f;
  if (dist >= sf(1e-4f)) {
    ux = dx, uz = dz;
    if (m > sf(0.0f)) {
      const sf k = sf(1.0f) / l;
      ux = k * x1, uz = z1 * k;
    }
  }
  sf r = fmax_sse(dist * sf(0.5f), fmin_sse(dist, sf(1.0f)));
  if (!(r >= sf(0.45f)) && dist > sf(0.2f)) {
    const sf e = sf(0.45f) - r;
    r = 0.45f;
    from = {float(hx - e * ux), float(sf(from.y) - uy * e), float(hz - uz * e)};
  }
  const Vec3 shy{float(tx - r * ux), float(sf(to.y) - uy * r), float(tz - uz * r)};
  out[0] = w.issueSweep(v, from, shy, 0.35f);
  out[1] = w.issueSweep(v, shy, to, 0.35f);
  const Vec3 over{from.x, fmax_sse(from.y, to.y), from.z};
  out[2] = w.issueSweep(v, from, over, 0.35f);
  out[3] = w.issueSweep(v, over, to, 0.35f);
  *fromOut = from, *toOut = to;
}

}  // namespace

void IssueStepUpValidation(FreeRunTargeting& h, ValidationWorld& w) {
  if (!h.stepUp.clear) {
    h.stepUpIssued = 0;
    return;
  }
  Vec3 from, to;
  HeroToTargetSweeps(h, h.stepUp.point, Validation::StepUp, w, h.stepUpSweeps, &from, &to);
  sf dz = sf(to.z) - from.z, dx = sf(to.x) - from.x;
  const sf m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), sf(0.0f)));
  if (m > sf(0.0f)) {
    const sf k0 = sf(1.0f) / m;
    const sf z = k0 * dz, x = k0 * dx;
    const sf k = sf(1.0f) / sqrt_ss(x * x + z * z);
    dz = z * k, dx = x * k;
  }
  Vec3 top = to, bottom{to.x, float(sf(to.y) - sf(10.0f)), to.z};
  h.stepUpRay = w.issueRay(Validation::StepUp, to,
                           {float(dx * sf(10.0f) + to.x), to.y, float(sf(to.z) + dz * sf(10.0f))});
  h.stepUpLandCount = 0;
  sf d = 0.0f;
  for (uint32_t i = 0; i < 16; ++i) {
    const sf step = sf(2.1f) < d ? sf(1.0f) : sf(0.5f);
    d = d + step;
    if (d > sf(6.1f)) break;
    const sf sx = step * dx, sz = dz * step;
    top.x = float(sx + top.x), top.z = float(sz + top.z);
    bottom.x = float(sx + bottom.x), bottom.z = float(sz + bottom.z);
    h.stepUpLandDist[i] = float(d);
    h.stepUpLandSweeps[i] = w.issueSweep(Validation::StepUp, top, bottom, 0.2f);
    ++h.stepUpLandCount;
  }
  h.stepUpIssued = 1;
}

void IssueMeleeVaultValidation(FreeRunTargeting& h, MeleeVaultWorld& w) {
  h.meleeVaultFrame = w.frameCounter();
  if (!h.meleeVault.clear) {
    h.meleeVaultIssued = 0;
    return;
  }
  const Validation v = Validation::MeleeVault;
  Vec3 from, to;
  HeroToTargetSweeps(h, h.meleeVault.point, v, w, h.meleeVaultSweeps, &from, &to);
  if (const uint64_t e = w.entityOf(h.meleeVaultEntity)) {
    const Vec3 p = w.position(e);
    const sf y = sf(p.y) + sf(1.2f);
    const Vec3 above{p.x, float(fmax_sse(y, to.y)), p.z}, at{p.x, float(y), p.z};
    h.meleeVaultEntitySweeps[0] = w.issueSweep(v, to, above, 0.2f);
    h.meleeVaultEntitySweeps[1] = w.issueSweep(v, above, at, 0.2f);
  }
  const Vec3 dir = Norm({float(sf(to.x) - from.x), 0.0f, float(sf(to.z) - from.z)});
  const sf dx = dir.x, dy = dir.y, dz = dir.z;
  Vec3 top = to, bottom{to.x, float(sf(to.y) - sf(10.0f)), to.z};
  h.meleeVaultRay = w.issueRay(v, to, {float(dx * sf(10.0f) + to.x), float(dy * sf(10.0f) + to.y),
                                       float(sf(to.z) + dz * sf(10.0f))});
  h.meleeVaultLandCount = 0;
  sf d = 0.0f;
  for (uint32_t i = 0; i < 16; ++i) {
    const sf step = sf(2.1f) < d ? sf(1.0f) : sf(0.5f);
    d = d + step;
    if (d > sf(6.1f)) break;
    const sf sx = dx * step, sy = dy * step, sz = dz * step;
    top = {float(sx + top.x), float(sy + top.y), float(sz + top.z)};
    bottom = {float(sx + bottom.x), float(sy + bottom.y), float(sz + bottom.z)};
    h.meleeVaultLandDist[i] = float(d);
    h.meleeVaultLandSweeps[i] = w.issueSweep(v, top, bottom, 0.2f);
    ++h.meleeVaultLandCount;
  }
  h.meleeVaultIssued = 1;
}

void IssueDismountClearableTests(FreeRunTargeting& h, const Vec3& dir, ValidationWorld& w) {
  const Validation v = Validation::DismountClearable;
  const Vec3& p = h.targets[0].point;
  const Vec3 start{p.x, float(sf(p.y) + sf(1.0f)), p.z};
  const sf dx = dir.x, dy = dir.y, dz = dir.z;
  h.dismountSweep = w.issueSweep(
      v, start, {float(sf(10.0f) * dx + start.x), float(sf(10.0f) * dy + start.y), float(sf(10.0f) * dz + start.z)},
      0.4f);
  Vec3 top{float(sf(start.x) + dx), float(sf(start.y) + dy), float(dz + start.z)};
  Vec3 bottom{top.x, float((sf(start.y) - sf(8.0f)) + dy), top.z};
  for (uint32_t i = 0; i < 6; ++i) {
    if (i) {
      top = {float(dx + top.x), float(dy + top.y), float(dz + top.z)};
      bottom = {float(dx + bottom.x), float(dy + bottom.y), float(dz + bottom.z)};
    }
    h.dismountRays[i] = w.issueRay(v, top, bottom);
  }
}

void SelectMeleeVault(FreeRunTargeting& h, const FreeRunConfig& cfg, MeleeVaultWorld& w) {
  std::memset(&h.meleeVaultEntity, 0, sizeof h.meleeVaultEntity + sizeof h.meleeVaultDir);
  h.meleeVault.found = h.meleeVault.clear = 0;
  const uint64_t entity = w.entityOf(h.directedTarget);
  Vec3 dir, target{};
  sf alongMax, radiusSq = 0.0f;
  if (entity) {
    target = w.position(entity);
    sf dx = sf(target.x) - h.frame.r[3].x, dz = sf(target.z) - h.frame.r[3].z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    sf flat = 0.0f;
    if (m > sf(0.0f)) {
      const sf k = sf(1.0f) / m;
      const sf x = k * dx, z = k * dz;
      const sf l = sqrt_ss(x * x + z * z);
      const sf inv = sf(1.0f) / l;
      dx = x * inv, dz = inv * z, flat = l * m;
    }
    alongMax = fmax_sse(flat - sf(0.35f), sf(0.0f));
    if (sf(cfg.directedAlong) > sf(0.0f)) alongMax = fmin_sse(sf(cfg.directedAlong), alongMax);
    dir = {float(dx), 0.0f, float(dz)};
    radiusSq = sf(cfg.meleeVaultRadius) > sf(0.0f) ? sf(cfg.meleeVaultRadius) * cfg.meleeVaultRadius : sf(1e30f);
  } else {
    const auto unset = [](float x) { return !(x < 0.0f) && !(x > 0.0f); };
    if (unset(h.directedDir.x) && unset(h.directedDir.y) && unset(h.directedDir.z)) return;
    dir = h.directedDir;
    alongMax = cfg.meleeVaultAlong;
  }
  FitRequest rq{};
  rq.origin = {h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z};
  rq.dir = dir;
  rq.alongNear = 0.0f;
  rq.alongMax = float(alongMax);
  rq.dyMin = 0.42f, rq.dyMax = cfg.directedDy;
  rq.facingMin = 0.0f, rq.sideMin = 0.0f;
  rq.reachNear = cfg.meleeVaultReachNear, rq.reachFar = cfg.directedLateral, rq.reachDist = cfg.directedAlong;
  rq.reachOblique = cfg.meleeVaultReachOblique;
  rq.allowKind4 = rq.needBoth = 1;
  sf best = -1e30f;
  for (uint32_t i = 0; i < h.cand2Count; ++i) {
    const SegCandidate& c = h.cand2[i];
    if (!(alongMax >= sf(c.along))) break;
    if (h.score2[i].markup) continue;
    FitResult r{};
    if (Fit(h, rq, c, h.score2[i], i, &r, false, w) != kFit) continue;
    if (entity) {
      const sf ez = sf(target.z) - c.e.point.z, ex = sf(target.x) - c.e.point.x;
      if (ez * ez + ex * ex > radiusSq) continue;
    }
    if (!(sf(r.sideDot) > best + sf(0.005f))) continue;
    h.meleeVault = r.target;
    h.meleeVault.found = h.meleeVault.clear = 1;
    best = r.sideDot;
  }
  if (h.meleeVault.found) h.meleeVaultEntity = h.directedTarget, h.meleeVaultDir = dir;
  h.directedTarget = 0;
  h.directedDir = {};
  IssueMeleeVaultValidation(h, w);
}

void SelectStepUp(FreeRunTargeting& h, const FreeRunConfig& cfg, FitWorld& fw, ValidationWorld& vw) {
  FitRequest rq{};
  rq.origin = {h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z};
  rq.dir = h.stickDir;
  rq.alongNear = 0.0f;
  rq.alongMax = cfg.stepUpAlong;
  rq.dyMin = 0.42f;
  rq.dyMax = cfg.stepUpDy;
  rq.facingMin = 0.0f;
  rq.sideMin = 0.0f;
  rq.reachNear = cfg.reachNear, rq.reachFar = cfg.reachFar, rq.reachDist = cfg.reachDist;
  rq.reachOblique = cfg.reachOblique;
  rq.allowKind4 = 1;
  rq.needBoth = 1;
  h.stepUp.found = h.stepUp.clear = 0;
  constexpr float kNone = -1e30f;
  sf best = kNone;
  Vec3 bestPoint{};
  FitResult r{};
  const auto keep = [&](uint8_t clear) {
    std::memcpy(&h.stepUp, &r.target, sizeof(FitTarget));
    h.stepUp.found = 1;
    h.stepUp.clear = clear;
  };
  for (uint32_t i = 0; i < h.candCount; ++i) {
    // The original resolves the candidate's handle here (0x34d2d20) and drops the result.
    if (!(rq.alongMax >= h.cand[i].along)) break;
    if (Fit(h, rq, h.cand[i], h.score[i], i, &r, false, fw) != kFit) continue;
    if (!(sf(r.sideDot) > best + sf(0.005f))) continue;
    // acosf is in radians here, so the 0.5 rad (in degrees) test never passes.
    bool take = float(best) == kNone || sf(crt_acosf(r.sideDot)) - sf(crt_acosf(float(best))) >= sf(28.6478882f);
    if (!take) {
      const sf hx = h.frame.r[3].x, hy = h.frame.r[3].y, hz = h.frame.r[3].z;
      const Vec3& p = r.target.point;
      const sf dyBest = sf(bestPoint.y) - hy, dy = sf(p.y) - hy;
      const sf along = ((sf(p.x) - hx) * rq.dir.x + dy * rq.dir.y) + (sf(p.z) - hz) * rq.dir.z;
      const sf alongBest = ((sf(bestPoint.x) - hx) * rq.dir.x + dyBest * rq.dir.y) + (sf(bestPoint.z) - hz) * rq.dir.z;
      const sf further = fmin_sse(fmax_sse((along - alongBest) * sf(0.5f), sf(0.0f)), sf(1.0f));
      const sf high = fmin_sse(fmax_sse((dyBest - sf(0.5f)) * sf(0.4f), sf(0.0f)), sf(1.0f));
      const sf half = further * sf(0.5f);
      take = dy - dyBest >= ((further * sf(1.8f) + sf(0.2f)) - half) * high + half;
    }
    if (!take) continue;
    keep(1);
    best = r.sideDot;
    bestPoint = r.target.point;
  }
  if (h.stepUp.clear && !h.flag114) {
    const Vec3 across = Norm({rq.dir.z, 0.0f, -rq.dir.x});
    const float along0 = rq.alongMax;
    rq.alongMax = float(sf(along0) + sf(1.5f));
    rq.reachNear = float(sf(rq.reachNear) + sf(0.1f));
    rq.dyMax = float(sf(0.5f) + rq.dyMax);
    const bool low = !(sf(h.stepUp.point.y) - rq.origin.y >= sf(1.5f));
    const sf limit = sf(along0) + sf(0.5f);
    for (uint32_t i = h.stepUp.index + 1; i < h.candCount; ++i) {
      const SegCandidate& c = h.cand[i];
      if (!(rq.alongMax >= c.along)) break;
      const sf dx = sf(c.e.point.x) - h.stepUp.point.x, dy = sf(c.e.point.y) - h.stepUp.point.y,
               dz = sf(c.e.point.z) - h.stepUp.point.z;
      const sf ahead = (dy * rq.dir.y + dx * rq.dir.x) + dz * rq.dir.z;
      const bool inLine = sf(0.25f) > sf(c.lateral) ||
                          !(fabs_bits((sf(across.y) * dy + dx * across.x) + sf(across.z) * dz) >= sf(0.15f));
      if (!(dy >= fmin_sse(ahead, sf(0.2f)))) continue;
      if (dy > (low ? sf(1.5f) : sf(0.66f)) || ahead > (low ? sf(1.75f) : sf(0.35f)) || !inLine) continue;
      if (Fit(h, rq, c, h.score[i], i, &r, false, fw) != kFit) continue;
      keep(limit > sf(r.flatDist));
    }
  }
  IssueStepUpValidation(h, vw);
}

namespace {

// The flat length of (x, z) scaled by m, the larger magnitude; 0 unless m > 0.
sf FlatLen(sf x, sf z, sf m) {
  const sf k = sf(1.0f) / m;
  const sf zk = k * z, xk = k * x;
  const sf l = sqrt_ss(zk * zk + xk * xk);
  return sf(0.0f) < m ? l * m : sf(0.0f);
}

// (dir.z, -dir.x) normalised in XZ, unchanged when both are zero or the larger is NaN.
void Across(const Vec3& dir, sf* ax, sf* az) {
  const sf nx = -sf(dir.x), dz = dir.z;
  *ax = dz, *az = nx;
  const sf m = fmax_sse(fmax_sse(fabs_bits(nx), sf(0.0f)), fabs_bits(dz));
  if (m > sf(0.0f)) {
    const sf k = sf(1.0f) / m;
    const sf a = k * nx, b = k * dz;
    const sf inv = sf(1.0f) / sqrt_ss(a * a + b * b);
    *ax = inv * b, *az = inv * a;
  }
}

// The flat direction (dx, 0, dz) normalised by the larger magnitude first; unchanged unless that is positive.
Vec3 FlatDir(sf dx, sf dz) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
  if (!(m > sf(0.0f))) return {float(dx), 0.0f, float(dz)};
  const sf k = sf(1.0f) / m;
  const sf z = k * dz, x = k * dx;
  const sf inv = sf(1.0f) / sqrt_ss(z * z + x * x);
  return {float(inv * x), 0.0f, float(inv * z)};
}

sf Clamp01(sf x) { return fmin_sse(fmax_sse(x, sf(0.0f)), sf(1.0f)); }

// The target ranking's flat distance scale.
sf DistanceScale(const FreeRunConfig& cfg, sf d) {
  const sf near = cfg.rankNear, nearScale = cfg.rankNearScale;
  if (!(d >= near)) {
    const sf half = near * sf(0.5f), span = near - half;
    if (fabs_bits(span) > sf(1e-4f)) return Clamp01((d - half) / span) * nearScale;
    if (!(d >= half)) return sf(0.0f) * nearScale;
    return (half < d ? sf(1.0f) : sf(0.5f)) * nearScale;
  }
  const sf full = cfg.rankFull;
  if (!(d >= full)) {
    const sf span = full - near;
    const sf s = fabs_bits(span) > sf(1e-4f) ? Clamp01((d - near) / span) : near < d ? sf(1.0f) : sf(0.5f);
    return (sf(1.0f) - nearScale) * s + nearScale;
  }
  const sf mid = cfg.rankMid, midScale = cfg.rankMidScale;
  if (!(d >= mid)) return sf(Ramp(float(d), float(full), float(mid))) * (midScale - sf(1.0f)) + sf(1.0f);
  return sf(Ramp(float(d), float(mid), cfg.rankFar)) * (sf(cfg.rankFarScale) - midScale) + midScale;
}

}  // namespace

bool InsertTarget(const FreeRunTargeting& h, const FreeRunConfig& cfg, const FitRequest& rq, FitTarget* list,
                  TargetRank* ranks, uint32_t cap, uint32_t* count, const FitResult& r) {
  const sf scale = DistanceScale(cfg, r.flatDist);
  const Vec3& fd = r.flatDir;
  const sf vd = (sf(h.velDir.y) * fd.y + sf(h.velDir.x) * fd.x) + sf(h.velDir.z) * fd.z;
  const sf v = fmax_sse(vd, sf(0.0f)) * sf(0.5f);
  const sf turn = Clamp01((sf(AngleBetween(h.stickDir, fd)) - sf(5.0f)) * sf(0.025f));
  const sf prio = ((sf(1.0f) - turn) + v) * sf(0.666666687f);
  const uint8_t flagB = r.target.flagB;
  TargetRank rank{float(prio), float(scale), r.flatDist, flagB, {}};
  FitTarget add = r.target;
  add.prio = float(prio);
  add.found = add.clear = 1;
  const Vec3 o = rq.origin;
  const sf ndx = sf(add.point.x) - o.x, ndy = sf(add.point.y) - o.y, ndz = sf(add.point.z) - o.z;
  for (uint32_t i = 0; i < cap; ++i) {
    const FitTarget& e = list[i];
    const TargetRank& rk = ranks[i];
    const bool pinned =
        (h.score[e.index].flags & kScoreAhead) || sf(4.0f) > sf(rk.flatDist) || e.entity == h.perchHandle;
    bool take = i == *count || (flagB && !rk.flagB);
    if (!take) {
      if (sf(rk.prio) - prio >= sf(0.025f) || (!flagB && rk.flagB && !pinned)) continue;
      take = prio > sf(rk.prio);
      const sf tdx = sf(e.point.x) - o.x, tdy = sf(e.point.y) - o.y, tdz = sf(e.point.z) - o.z;
      const sf angle = sf(AngleBetween(FlatDir(tdx, tdz), FlatDir(ndx, ndz))) * sf(57.2957764f);
      if (!(angle >= sf(4.0f))) {
        const sf eScale = rk.scale;
        const bool higher = scale > eScale;
        const sf tAlong = (tdy * rq.dir.y + tdx * rq.dir.x) + tdz * rq.dir.z;
        const sf nAlong = (ndy * rq.dir.y + ndx * rq.dir.x) + ndz * rq.dir.z;
        const bool nearer = tAlong > nAlong;
        const sf dyDiff = ndy - tdy;
        if (higher ? !(dyDiff > sf(-0.25f)) : dyDiff >= sf(0.25f)) {
          sf bonus = 0.0f;
          if (nearer != higher) {
            if (fmin_sse(ndy, tdy) > sf(0.0f))
              bonus = Clamp01((fabs_bits(dyDiff) - sf(0.33f)) * sf(0.854700863f)) * sf(0.51f) + sf(0.15f);
          } else {
            const sf u = Clamp01((fabs_bits(tAlong - nAlong) - sf(1.0f)) * sf(0.5f));
            const sf lo = sf(0.25f) - u * sf(0.0999999940f);
            const sf w = Clamp01(fabs_bits(dyDiff) - sf(0.25f));
            bonus = ((sf(0.75f) - u * sf(0.419999987f)) - lo) * w + lo;
          }
          take = (higher ? sf(0.0f) : bonus) + scale > (higher ? bonus : sf(0.0f)) + eScale;
        } else if (nearer) {
          take = higher;
        } else {
          take = higher || !(fabs_bits(tAlong - nAlong) >= sf(1.1f));
        }
      }
    }
    if (!take) continue;
    const uint32_t n = *count + 1;
    *count = n < cap ? n : cap;
    for (uint32_t k = i; k < cap; ++k) {
      std::swap(list[k], add);
      std::swap(ranks[k], rank);
    }
    return true;
  }
  return false;
}

bool MarkupTarget(const FreeRunTargeting& h, const Vec3& origin, uint64_t entity, FitTarget* out, uint32_t* count,
                  MarkupWorld& w) {
  if (!entity) entity = w.trackerTarget();
  if (!entity) {
    if (!h.fit.clear) return false;
    entity = w.entityOf(h.fit.entity);
    if (!entity) return false;
  }
  uint8_t bytes[4];
  const uint64_t markup = w.markup(entity, bytes);
  if (!markup) return false;
  sf limit = bytes[3] == 0 ? sf(1.57079637f) : sf(1e30f);
  const uint32_t n = w.linkCount(markup);
  if (!n) return false;
  uint64_t best = 0;
  float bestT = 0.0f;
  Vec3 bestP{};
  for (uint32_t i = 0; i < n; ++i) {
    const uint64_t e = w.link(markup, i);
    if (!e) continue;
    Vec3 p = w.position(e);
    float t = 0.0f;
    Mat4 m;
    Vec3 l;
    if (w.ledgeMid(e, &m, &l)) {
      t = 0.5f;
      const sf x = l.x, y = l.y, z = l.z;
      p = {float((y * m.r[1].x + x * m.r[0].x) + (z * m.r[2].x + m.r[3].x)),
           float((y * m.r[1].y + x * m.r[0].y) + (z * m.r[2].y + m.r[3].y)),
           float((y * m.r[1].z + x * m.r[0].z) + (z * m.r[2].z + m.r[3].z))};
    }
    const sf angle = AngleBetween(FlatDir(sf(p.x) - origin.x, sf(p.z) - origin.z), h.stickDir);
    if (angle >= limit) continue;
    best = e, bestT = t, bestP = p, limit = angle;
  }
  if (!best) return false;
  const Vec3 rd = w.ledgeDir(best, bestT);
  const Vec3 f = FlatDir(sf(bestP.x) - origin.x, sf(bestP.z) - origin.z);
  const bool reversed = sf(rd.z) * f.z + sf(rd.x) * f.x > sf(0.0f);
  *out = {};
  out->entity = w.linkId(best);
  out->point = bestP;
  out->t = bestT;
  out->facing = reversed ? Vec3{float(-sf(rd.x)), float(-sf(rd.y)), float(-sf(rd.z))} : rd;
  out->found = out->clear = 1;
  out->reversed = reversed;
  out->markup[0] = bytes[0] == 0;
  out->markup[1] = bytes[1], out->markup[2] = bytes[2], out->markup[3] = bytes[3];
  *count = 1;
  return true;
}

void TargetList(const FreeRunTargeting& h, const FreeRunConfig& cfg, const Vec3& origin, const Vec3& dir,
                FitTarget out[4], uint32_t* count, TargetWorld& w) {
  if (MarkupTarget(h, origin, 0, out, count, w)) return;
  const bool first = h.runCount < 2;
  FitRequest rq{};
  rq.origin = origin, rq.dir = dir;
  rq.alongNear = 1.0f;
  rq.alongMax = cfg.searchAlong, rq.dyMin = cfg.targetDyMin, rq.dyMax = cfg.searchDy;
  rq.facingMin = 0.4f, rq.sideMin = 0.0f;
  rq.reachNear = first ? cfg.targetReachNear : cfg.targetReachNear2;
  rq.reachFar = first ? cfg.searchLateral : cfg.searchLateral2;
  rq.reachDist = first ? cfg.targetReachDist : cfg.targetReachDist2;
  rq.reachOblique = first ? cfg.targetReachOblique : cfg.targetReachOblique2;
  rq.allowKind4 = rq.needBoth = 1;
  TargetRank ranks[4];
  for (TargetRank& r : ranks) r = {-1e30f, -1e30f, 1e30f, 0, {}};
  uint32_t seen[8] = {}, seenCount = 0, fallback = 0;
  std::memset(out, 0, 4 * sizeof *out);
  *count = 0;
  for (uint32_t i = 0; i < h.candCount; ++i) {
    const SegCandidate& c = h.cand[i];
    const CandidateScore& s = h.score[i];
    const Vec3& p = c.e.point;
    const sf along = ((sf(p.x) - origin.x) * dir.x + (sf(p.y) - origin.y) * dir.y) + (sf(p.z) - origin.z) * dir.z;
    const sf extra = h.perchFlagB && (s.flags & kScoreFlagB) ? sf(4.0f) : sf(0.0f);
    if (along > extra + rq.alongMax) break;
    if (!h.perched && ((h.fit.clear && i == h.fit.index) || (h.stepUp.clear && i == h.stepUp.index))) continue;
    bool known = false;
    for (uint32_t j = 0; j < seenCount; ++j)
      if (seen[j] == w.entityId(c.e.handle)) known = true;
    rq.alongMax = float(extra + rq.alongMax);
    FitResult r{};
    const FitStatus status = Fit(h, rq, c, s, i, &r, known, w);
    rq.alongMax = float(sf(rq.alongMax) - extra);
    if (status == kFitTooClose) fallback = w.entityId(c.e.handle);
    if (status != kFit) continue;
    FitTarget& t = r.target;
    const sf dy = sf(t.point.y) - origin.y;
    bool insert;
    if (sf(r.flatDist) >= sf(1.5f))
      insert = true;
    else if (r.ahead && !t.twoSided)
      insert = false;
    else
      insert = h.perched || !(dy > sf(-0.25f)) || dy >= sf(0.42f) || r.ahead || !t.twoSided || !t.reversed;
    const sf dx = sf(t.point.x) - origin.x, dz = sf(t.point.z) - origin.z;
    const sf flat = FlatLen(dx, dz, fmax_sse(fabs_bits(dz), fabs_bits(dx)));
    if (!(dy > sf(0.42f))) {
      if (!(flat >= sf(0.5f)) && !(dy >= sf(0.42f))) continue;
      const sf high = fmin_sse(fmax_sse((dy - sf(-4.0f)) * sf(0.285714298f), sf(0.0f)), sf(1.0f));
      if (!(flat >= sf(3.0f) - (high + high))) continue;
    }
    if (!ClearOfLedgesBeyond(h, rq, t) || !ClearOfLedgesAbove(h, rq, t)) continue;
    if (insert) InsertTarget(h, cfg, rq, out, ranks, 4, count, r);
    if (seenCount >= 8 || insert) continue;
    uint8_t mk[4];
    const uint64_t markup = w.scoreMarkup(s.markup, mk);
    if (!markup || !mk[3]) continue;
    const uint64_t link = w.link(markup, 0);
    if (!link) continue;
    seen[seenCount++] = w.linkId(link);
    fallback = w.entityId(c.e.handle);
  }
  if (!*count && fallback) MarkupTarget(h, origin, w.entityOf(fallback), out, count, w);
}

bool ClearOfLedgesBeyond(const FreeRunTargeting& h, const FitRequest& rq, FitTarget& t) {
  t.flag42 = 0;
  t.blockAlong = 1e30f;
  const Vec3 o = rq.origin, p = t.point;
  const sf ex = sf(p.x) - o.x, ez = sf(p.z) - o.z;
  const sf flat = FlatLen(ex, ez, fmax_sse(fabs_bits(ez), fabs_bits(ex)));
  const sf pitch0 = sf(Atan2(float(sf(p.y) - o.y), float(flat))) * sf(-57.2957764f);
  sf ax, az;
  Across(rq.dir, &ax, &az);
  const sf base = ez * az + ex * ax;
  for (uint32_t j = 0; j < t.index; ++j) {
    const uint32_t flags = h.score[j].flags;
    if (flags & (kScorePairMask | kScoreFlagE)) continue;
    const Vec3 q = h.cand[j].e.point;
    const sf dx = sf(q.x) - o.x, dy = sf(q.y) - o.y, dz = sf(q.z) - o.z;
    const sf along = (dy * rq.dir.y + dx * rq.dir.x) + dz * rq.dir.z;
    if (!(along >= sf(3.1f))) continue;
    if (fabs_bits((ax * dx + dz * az) - base) > sf(0.5f)) continue;
    if (h.fit.clear && h.fit.index == t.index) continue;
    if (!(flags & kScoreAhead)) return true;
    float sc;
    const Vec3 c = ledge::ClosestOnSegment(o, p, q, nullptr, &sc);
    if (fmax_sse(fabs_bits(sf(c.y) - q.y), fabs_bits(dy)) > sf(1.5f)) continue;
    const sf qflat = FlatLen(dx, dz, fmax_sse(fabs_bits(dx), fabs_bits(dz)));
    const sf pitch = sf(Atan2(float(dy), float(qflat))) * sf(-57.2957764f);
    if (!(pitch - pitch0 > sf(20.0f)) || dy >= sf(-0.5f)) {
      t.blockAlong = float(along);
      t.clear = 0;
      return false;
    }
  }
  return true;
}

bool ClearOfLedgesAbove(const FreeRunTargeting& h, const FitRequest& rq, const FitTarget& t) {
  const Vec3 o = rq.origin, p = t.point;
  sf ax, az;
  Across(rq.dir, &ax, &az);
  for (uint32_t j = 0; j < t.index; ++j) {
    if (h.score[j].flags & kScorePairMask) continue;
    const Vec3 q = h.cand[j].e.point;
    const sf qdy = sf(q.y) - o.y, rise = sf(q.y) - p.y;
    const sf bx = sf(p.x) - q.x, bz = sf(p.z) - q.z;
    const sf beyond = ((sf(p.y) - q.y) * rq.dir.y + bx * rq.dir.x) + bz * rq.dir.z;
    const sf along = ((sf(q.x) - o.x) * rq.dir.x + qdy * rq.dir.y) + (sf(q.z) - o.z) * rq.dir.z;
    if (!(along >= sf(0.1f)) || !(rise >= sf(0.25f))) continue;
    const sf across = ((sf(p.x) - o.x) * ax + (sf(p.z) - o.z) * az) - (bx * ax + bz * az);
    if (fabs_bits(across) > sf(0.15f)) continue;
    if (qdy > sf(0.6f)) return false;
    sf extra = 0.0f;
    if (!(qdy >= sf(0.05f))) extra = fabs_bits(qdy) / along * beyond;
    const sf k = fmin_sse(fmax_sse((beyond - sf(1.0f)) * sf(0.2f), sf(0.0f)), sf(1.0f));
    if (rise > (k * sf(1.75f) + sf(0.25f)) + extra) return false;
  }
  return true;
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

void Search(FreeRunTargeting& h, const FreeRunConfig& cfg, SearchWorld& w) {
  const Vec3 hero{h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z};
  ledge::SegQuery q = ledge::InitQuery();
  ledge::SetLine(q, hero, h.stickDir);
  q.alongMax = float(sf(1.0f) + cfg.searchAlong);
  q.alongMin = -2.0f;
  q.dyMax = float(sf(1.0f) + cfg.searchDy);
  q.dyMin = float(-sf(cfg.searchDy) - sf(1.0f));
  q.lateral = float(sf(1.0f) + (h.runCount <= 1 ? cfg.searchLateral : cfg.searchLateral2));
  q.flat = 1;
  h.candCount = Candidates(h, h.cand, kCandidateCap, q, w);
  std::memset(h.score, 0, sizeof h.score);
  Score(h, h.score, h.cand, h.candCount, w);
  DirectedCandidates(h, cfg, w);
  std::memset(h.score2, 0, sizeof h.score2);
  Score(h, h.score2, h.cand2, h.cand2Count, w);

  h.fit.found = h.fit.clear = 0;
  if (!h.perched) {
    // ucomiss / jne: NaN reads as zero.
    const auto zero = [](float x) { return !(x < 0.0f) && !(x > 0.0f); };
    const Vec3& po = h.pointOverride;
    FitRequest rq{};
    rq.origin = hero;
    rq.dir = h.stickDir;
    rq.alongNear = -0.5f;
    rq.alongMax = zero(po.x) && zero(po.y) && zero(po.z) ? cfg.launchAlong : cfg.launchAlongOverride;
    rq.dyMin = -0.25f, rq.dyMax = 0.42f;
    rq.facingMin = 0.05f, rq.sideMin = 0.0f;
    rq.reachNear = cfg.reachNear, rq.reachFar = cfg.reachFar, rq.reachDist = cfg.reachDist;
    rq.reachOblique = cfg.reachOblique;
    rq.allowAhead = 1, rq.needBoth = 1, rq.keepPoint = 1;
    FitResult r{};
    for (uint32_t i = 0; i < h.candCount; ++i) {
      if (!(rq.alongMax >= h.cand[i].along)) break;
      if (Fit(h, rq, h.cand[i], h.score[i], i, &r, false, w) != kFit) continue;
      if (!(h.score[i].flags & (kScoreAhead | kScoreTwoSided))) break;
      std::memcpy(&h.fit, &r.target, sizeof(FitTarget));
      h.fit.found = h.fit.clear = 1;
      if (!(0.0f >= h.cand[i].along)) break;
    }
    IssueRunLaunchValidation(h, w);
  }
  SelectStepUp(h, cfg, w, w);
  TargetList(h, cfg, hero, h.stickDir, h.targets, &h.targetCount, w);
  SelectMeleeVault(h, cfg, w);

  h.dismount = h.dismountClear = 0;
  h.dismountAlong = -1.0f;
  if (h.targetCount && h.perched && !h.targets[0].markup[3]) {
    constexpr float kLevel = 0x1.7ae146p-2f;  // 0.36999997
    const sf hx = hero.x, hy = hero.y, hz = hero.z;
    const Vec3& d = h.stickDir;
    const Vec3& p0 = h.targets[0].point;
    const sf dy0 = sf(p0.y) - hy;
    sf furthest = ((sf(p0.x) - hx) * d.x + sf(d.y) * dy0) + (sf(p0.z) - hz) * d.z;
    if (!(furthest > sf(2.5f)) && !(dy0 > sf(kLevel))) {
      const sf limit = fmax_sse(furthest, sf(2.5f));
      bool within = true, level = true;
      for (uint32_t i = 1; i < h.targetCount; ++i) {
        const Vec3& p = h.targets[i].point;
        const sf along = ((sf(p.x) - hx) * d.x + (sf(p.y) - hy) * d.y) + (sf(p.z) - hz) * d.z;
        const bool beyond = along > limit;
        furthest = fmax_sse(along, furthest);
        if (beyond)
          within = false;
        else if (sf(p.y) - p0.y > sf(kLevel))
          level = false;
      }
      if (level && within) {
        h.targets[0].dismount = 1;
        h.dismount = 1;
        h.dismountAlong = float(furthest);
        IssueDismountClearableTests(h, h.stickDir, w);
      }
    }
  }

  h.stepTargetCount = 0;
  if (h.stepUp.clear) {
    h.stepTargetOrigin = h.stepUp.point;
    TargetList(h, cfg, h.stepTargetOrigin, h.stickDir, h.stepTargets, &h.stepTargetCount, w);
  }
}

void PostProcessChainTarget(const FreeRunTargeting& h, const FitTarget* list, ChainValidation* out, uint32_t count,
                            const Vec3& origin, ChainWorld& w) {
  const uint64_t tracker = w.trackerTarget();
  uint8_t bytes[4];
  const uint64_t markup = tracker ? w.markup(tracker, bytes) : 0;
  const Validation v = Validation::ChainTarget;
  for (uint32_t i = 0; i < count; ++i) {
    const FitTarget& t = list[i];
    ChainValidation& c = out[i];
    // The link test reads the entity of the hero's list for either list.
    if (!t.clear || (markup && w.linked(markup, h.targets[i].entity))) {
      c.issued = 0;
      continue;
    }
    sf step = 0.25f;
    if (!t.twoSided) {
      sf gap = 10.0f;
      for (uint32_t j = t.index + 1; j < h.candCount; ++j) {
        if (h.cand[j].compHandle == h.cand[t.index].compHandle) {
          gap = sf(h.cand[j].along) - h.cand[t.index].along;
          break;
        }
      }
      step = fmax_sse(fmin_sse(gap * sf(0.5f), sf(1.0f)), sf(0.25f));
    }
    const Vec3& p = t.point;
    sf dx = sf(p.x) - origin.x, dz = sf(p.z) - origin.z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), sf(0.0f)), fabs_bits(dx));
    if (m > sf(0.0f)) {
      const sf k0 = sf(1.0f) / m;
      const sf z = dz * k0, x = dx * k0;
      const sf k = sf(1.0f) / sqrt_ss(x * x + z * z);
      dz = z * k, dx = x * k;
    }
    const Vec3 from{origin.x, float(sf(1.0f) + origin.y), origin.z};
    const Vec3 to{p.x, float(sf(p.y) + sf(1.0f)), p.z};
    c.sweeps[0] = w.issueSweep(v, from, to, 0.2f);
    c.sweeps[1] = w.issueSweep(v, to, {float(dx * step + p.x), to.y, float(dz * step + p.z)}, 0.2f);
    const Vec3 above{p.x, float(sf(1.0f) + p.y), p.z};
    Vec3 over = from;
    if (sf(above.y) > sf(from.y)) {
      const sf rise = sf(above.y) - from.y;
      const sf ox = sf(origin.x) - p.x, oz = sf(origin.z) - p.z;
      const sf mo = fmax_sse(fabs_bits(ox), fabs_bits(oz));
      const sf ko = sf(1.0f) / mo;
      const sf zo = ko * oz, xo = ko * ox;
      const sf dist = sf(0.0f) < mo ? sqrt_ss(xo * xo + zo * zo) * mo : sf(0.0f);
      const sf far = fmin_sse(fmax_sse((dist - sf(1.0f)) * sf(0.666666687f), sf(0.0f)), sf(1.0f));
      const sf cap = fmin_sse(rise, sf(1.5f));
      over.y = float(fmin_sse((sf(0.25f) - cap) * far + cap, rise) + sf(from.y));
    }
    c.sweeps[2] = w.issueSweep(v, from, over, 0.2f);
    c.sweeps[3] = w.issueSweep(v, over, above, 0.2f);
    c.step = float(step * sf(0.333333343f));
    if (!t.twoSided) {
      const sf k[3] = {c.step, sf(c.step) + c.step, sf(3.0f) * c.step};
      const float y[3] = {over.y, over.y, float(sf(0.0f) + over.y)};
      for (int j = 0; j < 3; ++j) {
        const Vec3 a{float(dx * k[j] + over.x), y[j], float(dz * k[j] + over.z)};
        c.rays[j] = w.issueRay(v, a, {a.x, float(sf(y[j]) - sf(3.0f)), a.z});
      }
    }
    c.issued = 1;
  }
}

void SweepsPhase(FreeRunTargeting& h, ChainWorld& w) {
  if ((h.compFlags & 2) || !(h.compFlags & 1)) return;
  const Vec3 hero{h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z};
  PostProcessChainTarget(h, h.targets, h.targetChains, h.targetCount, hero, w);
  if (h.stepUp.clear)
    PostProcessChainTarget(h, h.stepTargets, h.stepTargetChains, h.stepTargetCount, h.stepUp.point, w);
  h.swept = 1;
}

}  // namespace msm2::freerun

