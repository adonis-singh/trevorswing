// HeroFreeRunTargeting results phase 0x109c640 / 0x109ff00 and the getters (docs/re/abilities/free-run.md).
#include <cstring>

#include "msm2/freerun.h"

namespace msm2::freerun {
namespace {

Vec3 Hero(const FreeRunTargeting& h) { return {h.frame.r[3].x, h.frame.r[3].y, h.frame.r[3].z}; }

sf FlatDist(sf dx, sf dz) { return FlatLen(dx, dz, fmax_sse(fabs_bits(dz), fabs_bits(dx))); }

uint64_t Take(uint32_t& handle, ResultWorld& w) {
  const uint64_t r = w.result(handle);
  handle = 0xffff;
  return r;
}

// Hero-to-target sweeps: blocked when one of the first two and one of the last two hit.
bool Blocked(uint32_t sweeps[4], ResultWorld& w) {
  const uint64_t r0 = Take(sweeps[0], w), r1 = Take(sweeps[1], w), r2 = Take(sweeps[2], w), r3 = Take(sweeps[3], w);
  return (r0 || r1) && (r2 || r3);
}

// 0x109f2f0 (its origin argument unused).
void ChainResults(const FreeRunTargeting& h, FitTarget* list, ChainValidation* chains, uint32_t count,
                  ResultWorld& w) {
  for (uint32_t i = 0; i < count; ++i) {
    ChainValidation& c = chains[i];
    if (!c.issued) continue;
    c.issued = 0;
    FitTarget& t = list[i];
    const uint64_t direct = Take(c.sweeps[0], w), up = Take(c.sweeps[2], w), across = Take(c.sweeps[3], w);
    if (direct && (up || across)) {
      t.clear = 0;
      continue;
    }
    sf past = 10.0f;
    if (const uint64_t r = Take(c.sweeps[1], w)) {
      const Vec3 p = w.hitPosition(r);
      past = FlatDist(sf(p.x) - t.point.x, sf(p.z) - t.point.z);
    }
    if (past >= sf(w.config(h.indoor).chainClearance) || t.kind4)
      std::memset(t._1c, 0, sizeof t._1c);
    else
      t.clear = 0;
  }
}

// 0x109fbc0; its debug draw (.data 0xb220983) is not ported.
void StepUpResults(FreeRunTargeting& h, ResultWorld& w) {
  if (!h.stepUpIssued) return;
  h.stepUpIssued = 0;
  FitTarget& t = h.stepUp;
  if (Blocked(h.stepUpSweeps, w)) t.clear = 0;
  if (!t.clear) return;
  sf ahead = 1e30f;
  if (const uint64_t r = Take(h.stepUpRay, w)) {
    const Vec3 p = w.hitPosition(r);
    ahead = FlatDist(sf(p.x) - t.point.x, sf(p.z) - t.point.z);
  }
  t.land[0] = t.land[1] = t.land[2] = 1;
  t.land[3] = ahead > sf(7.0f);
  for (uint32_t i = 0; i < h.stepUpLandCount; ++i) {
    const sf d = h.stepUpLandDist[i];
    if (!(ahead >= d)) break;
    const uint64_t r = Take(h.stepUpLandSweeps[i], w);
    if (!r) {
      t.land[3] = 0;
      continue;
    }
    const sf drop = sf(t.point.y) - w.hitPosition(r).y;
    if (drop > sf(0.33f)) {
      if (sf(1.6f) > d) t.land[0] = 0;
      if (sf(3.1f) > d) t.land[1] = 0;
    }
    if (drop > sf(0.75f) && sf(2.1f) > d) t.land[2] = 0;
    if (drop > sf(1.5f) || (i > 2 && !(drop >= sf(0.5f)))) t.land[3] = 0;
  }
}

// 0x109f510; its debug draw (.data 0xb220988) is not ported.
void MeleeVaultResults(FreeRunTargeting& h, ResultWorld& w) {
  if (!h.meleeVaultIssued) return;
  const FreeRunConfig& cfg = w.config(h.indoor);
  h.meleeVaultLanding = {0.0f, 0.0f, 0.0f};
  h.meleeVaultIssued = 0;
  FitTarget& t = h.meleeVault;
  const bool blocked = Blocked(h.meleeVaultSweeps, w);
  const uint64_t e0 = Take(h.meleeVaultEntitySweeps[0], w), e1 = Take(h.meleeVaultEntitySweeps[1], w);
  if (blocked && (e0 || e1)) t.clear = 0;
  if (!t.clear) return;
  sf ahead = 1e30f;
  if (const uint64_t r = Take(h.meleeVaultRay, w)) {
    const Vec3 p = w.hitPosition(r);
    ahead = FlatDist(sf(p.x) - t.point.x, sf(p.z) - t.point.z);
  }
  t.markup[1] = t.markup[2] = 0;
  t.markup[0] = 1;
  t.land[0] = t.land[1] = t.land[2] = 1;
  t.land[3] = w.entityOf(h.meleeVaultEntity) != 0;
  const sf maxDrop = sf(1.0f) + cfg.meleeVaultLandDrop;
  const sf near = cfg.meleeVaultLandNear, far = cfg.meleeVaultLandFar;
  for (uint32_t i = 0; i < h.meleeVaultLandCount; ++i) {
    const sf d = h.meleeVaultLandDist[i];
    if (!(ahead >= d)) break;
    const uint64_t r = Take(h.meleeVaultLandSweeps[i], w);
    if (!r) continue;
    const sf drop = sf(t.point.y) - w.hitPosition(r).y;
    const Vec3 q = w.hitPosition(r);
    const sf flat = FlatDist(sf(t.point.x) - q.x, sf(t.point.z) - q.z);
    if (maxDrop > drop && flat >= near && !(flat >= far)) {
      t.land[3] = 1;
      h.meleeVaultLanding = w.hitPosition(r);
    }
    if (drop > sf(0.7f)) {
      if (sf(1.6f) > d) t.land[0] = 0;
      if (sf(3.1f) > d) t.land[1] = 0;
    }
    if (drop > sf(0.75f) && sf(2.1f) > d) t.land[2] = 0;
  }
  if (!t.land[3]) t.clear = 0;
}

// Whether the volume target beats a target at p: nearer the stick (flat, from the hero) by 2 degrees or more, else
// nearer.
bool VolumeWins(const FreeRunTargeting& h, const Vec3& p) {
  const Vec3 hero = Hero(h), &v = h.volumeTarget.point;
  const sf a = AngleBetween(h.stickDir, FlatDir(sf(p.x) - hero.x, sf(p.z) - hero.z));
  const sf b = AngleBetween(h.stickDir, FlatDir(sf(v.x) - hero.x, sf(v.z) - hero.z));
  if (fabs_bits(b - a) * sf(57.2957764f) >= sf(2.0f)) return a >= b;
  const sf vx = sf(v.x) - hero.x, vy = sf(v.y) - hero.y, vz = sf(v.z) - hero.z;
  const sf px = sf(p.x) - hero.x, py = sf(p.y) - hero.y, pz = sf(p.z) - hero.z;
  return !((vy * vy + vx * vx) + vz * vz >= (py * py + px * px) + pz * pz);
}

FitTarget* FirstClear(FitTarget* list, uint32_t count, bool withFlag42) {
  for (uint32_t i = 0; i < count; ++i)
    if (list[i].clear && (withFlag42 || !list[i].flag42)) return &list[i];
  return nullptr;
}

// 0x10a44f0. It calls Results again after each decision; by then every issued flag and swept are clear, so that
// call reads nothing.
void SweptResults(FreeRunTargeting& h, ResultWorld& w) {
  if (!h.swept) return;
  h.swept = 0;
  if (h.stepUp.clear && h.volumeTarget.clear) {
    if (VolumeWins(h, h.stepUp.point))
      h.stepUp.clear = 0;
    else
      h.volumeTarget.clear = 0;
  }
  Results(h, w);
  for (FitTarget* t = FirstClear(h.targets, h.targetCount, true); t && h.volumeTarget.clear;
       t = FirstClear(h.targets, h.targetCount, true)) {
    if (VolumeWins(h, t->point))
      t->clear = 0;
    else
      h.volumeTarget.clear = 0;
    Results(h, w);
  }
}

// 0x10a4320.
void DismountResults(FreeRunTargeting& h, ResultWorld& w) {
  if (!h.dismount) return;
  h.dismount = 0;
  h.dismountClear = 1;
  if (Take(h.dismountSweep, w)) h.dismountClear = 0;
  for (uint32_t& ray : h.dismountRays) {
    const uint64_t r = Take(ray, w);
    if (!r) {
      h.dismountClear = 0;
      continue;
    }
    const sf drop = sf(h.frame.r[3].y) - w.hitPosition(r).y;
    if (!(drop >= sf(-0.25f)) || drop > sf(3.1f)) h.dismountClear = 0;
  }
}

}  // namespace

void Results(FreeRunTargeting& h, ResultWorld& w) {
  ChainResults(h, h.targets, h.targetChains, h.targetCount, w);
  ChainResults(h, h.stepTargets, h.stepTargetChains, h.stepTargetCount, w);
  if (h.volumeIssued) {
    h.volumeIssued = 0;
    if (Blocked(h.volumeSweeps, w)) h.volumeTarget.clear = 0;
  }
  StepUpResults(h, w);
  if (h.launchIssued) {
    h.launchIssued = 0;
    h.fit.nearDropoff = 0;
    if (Blocked(h.launchSweeps, w)) h.fit.clear = 0;
    if (const uint64_t r = Take(h.launchDropSweep, w))
      if (!(sf(h.fit.point.y) - w.hitPosition(r).y >= sf(0.35f))) h.fit.clear = 0;
    h.fit.nearDropoff = w.nearDropoff();
  }
  MeleeVaultResults(h, w);
  SweptResults(h, w);
  DismountResults(h, w);
}

// Its debug draw (.data 0xb220980) is not ported.
void ResultsPhase(FreeRunTargeting& h, ResultWorld& w) {
  if ((h.compFlags & 2) || !(h.compFlags & 1)) return;
  h.indoor = w.indoor();
  if (h.countPending) h.runCount = h.countKeep ? h.runCount + 1 : 0;
  h.countPending = h.countKeep = 0;
  h.perchFlagB = 0;
  h.perchHandle = 0;
  if (h.perched) w.perchPath(&h.perchFlagB, &h.perchHandle);
  Results(h, w);
}

FitTarget* FirstTarget(FreeRunTargeting& h, bool withFlag42, bool checkDismount, ResultWorld& w) {
  Results(h, w);
  FitTarget* t = FirstClear(h.targets, h.targetCount, withFlag42);
  if (t && checkDismount && !t->markup[3] && t->dismount && h.dismountClear) return nullptr;
  return t;
}

FitTarget* FirstStepTarget(FreeRunTargeting& h, bool withFlag42, ResultWorld& w) {
  Results(h, w);
  return FirstClear(h.stepTargets, h.stepTargetCount, withFlag42);
}

FitTarget* StepUpTarget(FreeRunTargeting& h, ResultWorld& w) {
  Results(h, w);
  return h.stepUp.clear ? &h.stepUp : nullptr;
}

FitTarget* RunLaunchTarget(FreeRunTargeting& h, ResultWorld& w) {
  Results(h, w);
  return h.fit.clear ? &h.fit : nullptr;
}

}  // namespace msm2::freerun
