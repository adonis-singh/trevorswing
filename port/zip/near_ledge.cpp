// HeroTraversalTargeting near-ledge gather 0x11429c0 and its builders. docs/re/webzip.md section 3.4.
#include <cstring>
#include <stdexcept>

#include "msm2/launch_issue.h"
#include "msm2/wallcrawl_transitions.h"
#include "msm2/zip_near_ledge.h"

namespace msm2::zip {
namespace {

constexpr float kSeventh = FloatFromBits(0x3e124925), k046 = FloatFromBits(0x3eeb8520);
constexpr float k3333 = FloatFromBits(0x40555555), k0667 = FloatFromBits(0x3f2aaaab);

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
uint32_t PackedId(const PerchEntity& e) { return (uint32_t(e.index & 0x7ff) << 20) | (e.serial & 0xfffff); }

// Hunter list 5 holds LedgePath transforms only; the builders read the curve without a check.
const ledge::CurveXform& Path(const PerchEntity& e) {
  if (!e.xform || e.xform->f5c >> 24 != 4) throw std::logic_error("near-ledge gather: entity without a LedgePath transform");
  return *e.xform;
}

// The hero position, raised 0.5 along up when up is tilted off vertical (0x144eba0).
Vec3 Probe(const PerchCtx& c, bool* tilted) {
  const Vec4& up = c.hero.r[1];
  const Vec3 H = Pos(c.hero);
  *tilted = wallcrawl::Across({up.x, up.y, up.z}, {0.0f, 1.0f, 0.0f});
  if (!*tilted) return H;
  return {float(sf(0.5f) * up.x + H.x), float(sf(0.5f) * up.y + H.y), float(sf(0.5f) * up.z + H.z)};
}

// 0x1147f70: Dist = 3D distance to the target, +0x114 = facing (XZ direction . stick, 1 below magnitude 0.05),
// Score = ((1 - Sat(Dist / 5)) / 2 + Sat((facing - 0.7) 3.333)) 2/3 w.
void Score(const PerchCtx& c, launch::PerchRecord& r, float w) {
  const Vec3 H = Pos(c.hero);
  const sf dx = sf(r.Target.x) - H.x, dz = sf(r.Target.z) - H.z, dy = sf(r.Target.y) - H.y;
  const XZ n = NormXZ_MaxZ0X(dx, dz);
  const sf facing = sf(0.05f) > c.stickMag ? sf(1.0f) : n.z * c.stick.z + n.x * c.stick.x;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dy), fabs_bits(dz)), fabs_bits(dx));
  const sf s = sf(1.0f) / m;
  const sf y = s * dy, x = s * dx, z = s * dz;
  const sf dist = sf(0.0f) < m ? sqrt_ss((y * y + x * x) + z * z) * m : sf(0.0f);
  const sf f = Sat((facing - sf(0.7f)) * sf(k3333));
  const sf d = Sat(dist * sf(0.2f));
  r.Dist = float(dist);
  const float fv = float(facing);
  std::memcpy(reinterpret_cast<uint8_t*>(&r) + 0x114, &fv, 4);
  r.Score = float((((sf(1.0f) - d) * sf(0.5f) + f) * sf(k0667)) * w);
}

void SetLedge(launch::PerchRecord& r, uint64_t handle, float t, NearLedgeWorld& w) {
  ledge::Entry e = LoadEntry(r);
  ledge::SetRef(e, handle, t, 0, nullptr, w);
  StoreEntry(r, e);
  r.Target = e.point;
  r.Normal = e.side;
  r.Adjusted = e.point;
}

}  // namespace

bool BuildPerch(const PerchCtx& c, NearLedges& near, launch::PerchRecord& rec, const launch::LedgePathComponent& comp,
                const PerchEntity& ent, NearLedgeWorld& w) {
  const ledge::CurveXform& x = Path(ent);
  const Vec3 H = Pos(c.hero);
  float t, dist;
  Vec3 p = ledge::ClosestSplineWorld(x, H, &t, &dist, 4);
  if (comp.Kind == 4) {
    t = 0.5f;
    p = ledge::PointWorld(x, 0.5f);
  }
  const sf dz = sf(p.z) - H.z, dx = sf(p.x) - H.x, dy = sf(p.y) - H.y;
  const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf s = sf(1.0f) / m;
  const sf xs = s * dx, zs = s * dz;
  const sf horiz = sf(0.0f) < m ? sqrt_ss(xs * xs + zs * zs) * m : sf(0.0f);
  const sf a = sf(1.0f) - Sat((LenXZ_MaxXZ(c.vel.x, c.vel.z) - sf(1.0f)) * sf(kSeventh));
  const sf b = Sat((fabs_bits(dy) - sf(1.0f)) * sf(kSeventh));
  const sf near0 = (a + sf(1.0f)) * sf(0.5f);
  if (horiz >= ((a * sf(3.0f) + sf(1.0f)) - near0) * b + near0 || !(dy > sf(-5.0f)) || dy >= sf(0.5f)) return false;
  SetLedge(rec, w.Handle(ent), t, w);
  rec.Dist = float(horiz);
  rec.Type = 3;
  rec.Kind = comp.Kind;
  Score(c, rec, 1.0f);
  return InsertRecord(near.perch, near.nPerch, 4, &rec);
}

bool BuildCrawlPerch(const PerchCtx& c, NearLedges& near, launch::PerchRecord& rec, const PerchEntity& ent,
                     NearLedgeWorld& w) {
  const ledge::CurveXform& x = Path(ent);
  bool tilted;
  const Vec3 P = Probe(c, &tilted);
  float t;
  const Vec3 p = ledge::ClosestSplineWorld(x, P, &t, nullptr, 4);
  const Vec3 H = Pos(c.hero);
  const sf dx = sf(p.x) - H.x, dy = sf(p.y) - H.y, dz = sf(p.z) - H.z;
  const Vec4 &r0 = c.hero.r[0], &r1 = c.hero.r[1], &r2 = c.hero.r[2];
  const sf side = (dy * r0.y + dx * r0.x) + dz * r0.z;
  const sf fwd = (dy * r2.y + dx * r2.x) + dz * r2.z;
  const sf m = fmax_sse(fabs_bits(side), fabs_bits(fwd));
  const sf s = sf(1.0f) / m;
  const sf fs = s * fwd, ss = side * s;
  const sf lateral = sf(0.0f) < m ? sqrt_ss(fs * fs + ss * ss) * m : sf(0.0f);
  const sf up = (dy * r1.y + dx * r1.x) + dz * r1.z;
  if (fabs_bits(up - (tilted ? sf(0.5f) : sf(0.0f))) > sf(0.25f) || lateral > sf(2.0f)) return false;
  SetLedge(rec, w.Handle(ent), t, w);
  rec.Type = 0xc;
  rec.Id = PackedId(ent);
  rec.Dist = float(lateral);
  Score(c, rec, 1.0f);
  return InsertRecord(near.crawl, near.nCrawl, 1, &rec);
}

bool FillSlot(const PerchCtx& c, launch::PerchRecord& slot, const ledge::Entry& e, const PerchEntity& ent, bool wide) {
  const Vec3 H = Pos(c.hero);
  const Vec3 p = e.point;
  const sf dx = sf(p.x) - H.x, dy = sf(p.y) - H.y, dz = sf(p.z) - H.z;
  const XZ n = NormXZ_MaxZ0X(dx, dz);
  const Vec3& T = e.tangent;
  const sf across = fabs_bits(dx * T.z - dz * T.x);
  const sf along = fabs_bits((dy * T.y + dx * T.x) + dz * T.z);
  if (fabs_bits(dy) > sf(0.35f)) return false;
  const Vec3& f = c.stick3;
  const sf fwd = (dy * f.y + dx * f.x) + dz * f.z;
  if (!(fwd >= sf(-0.2f)) || fwd > sf(1.0f)) return false;
  const sf sideDist = fabs_bits((dy * c.side.y + dx * c.side.x) + dz * c.side.z);
  if (sideDist > (sf(Ramp(float(fwd), -0.2f, 1.0f)) + sf(1.0f)) * sf(0.3f)) return false;
  const ledge::CurveXform& x = Path(ent);
  bool atEnd = false;
  sf limAlong, limAcross;
  if (!(x.curve.flags & 1)) {
    const Vec3 p0 = launch::ControlPointWorld(x, 0), pn = launch::ControlPointWorld(x, x.curve.npts - 1);
    const sf d0 = Len(p0 - p), dn = Len(pn - p);
    if (!(fmin_sse(dn, d0) >= sf(0.2f))) {
      atEnd = true;
      limAlong = sf(0.5f);
      limAcross = sf(0.66f) - sf(Ramp(float(along), 0.3f, 0.5f)) * sf(k046);
    }
  }
  if (!atEnd) {
    limAlong = wide ? sf(0.25f) : sf(0.15f);
    limAcross = wide ? sf(1.0f) : sf(0.25f);
  }
  if (along > limAlong || across > limAcross) return false;
  if (atEnd && !(n.z * f.z + n.x * f.x >= sf(Ramp(float(along), 0.0f, 0.5f)) * sf(0.3f) + sf(0.5f))) return false;
  const sf horiz = LenXZ_MaxZX(dx, dz);
  if (slot.Selected && horiz > slot.Dist) return false;
  StoreEntry(slot, e);
  slot.Id = PackedId(ent);
  slot.Type = 0xc;
  slot.Target = e.point;
  slot.Normal = e.side;
  slot.Adjusted = e.point;
  slot.Dist = float(horiz);
  slot.Selected = 1;
  return true;
}

void GatherNearLedges(const PerchCtx& c, PerchPool& pool, NearLedges& near, LedgeSlot (&slots)[2],
                      const ledge::Entry* list, uint32_t n, NearLedgeWorld& w) {
  slots[0].rec.Selected = 0;
  slots[1].rec.Selected = 0;
  if (c.noNear) return;
  const PerchEntity* standing = w.Standing();
  for (uint32_t i = 0; i < n; ++i) {
    if (pool.count == 0x80) return;
    const launch::LedgePathComponent* comp = nullptr;
    const PerchEntity* ent = w.Entity(list[i].handle, &comp);
    if (!ent || !comp || ent == standing || PackedId(*ent) == c.skipId) continue;
    if ((comp->Flags >> 16) & 1 || !((comp->Flags >> 6) & 1)) continue;
    const uint8_t kind = comp->Kind;
    if (kind == 0 || kind == 5) continue;
    bool tilted;
    const Vec3 P = Probe(c, &tilted);
    float t;
    ledge::ClosestSplineWorld(Path(*ent), P, &t, nullptr, 4);
    ledge::Entry e = list[i];
    e.t = t;
    ledge::UpdateRef(e, w);
    if (BuildPerch(c, near, pool.rec[pool.count], *comp, *ent, w) && ++pool.count == 0x80) return;
    if (kind == 2 || kind == 3) {
      if (BuildCrawlPerch(c, near, pool.rec[pool.count], *ent, w) && ++pool.count == 0x80) return;
      if (kind == 2) FillSlot(c, slots[0].rec, e, *ent, false);
    } else if (kind != 1) {
      continue;
    }
    FillSlot(c, slots[1].rec, e, *ent, true);
  }
}

void IssueNearPerchSweeps(NearLedges& near, PerchPick& pick, const Vec3& o, launch::IssueQueries& q) {
  pick.count = 0;
  if (!near.nPerch) return;
  pick.issued = true;
  for (uint32_t i = 0; i < near.nPerch; ++i) {
    launch::PerchRecord& r = *near.perch[i];
    r.SweepCount = 0;
    launch::IssueOverTest(r, o, 1.0f, 0, q);
    launch::IssueSandTest(r, r.Target, q);
  }
}

const launch::PerchRecord* SelectNearPerch(NearLedges& near, PerchPick& pick, launch::SweepQueries& q) {
  if (pick.issued) {
    pick.count = launch::CollectSwept(near.perch, near.nPerch, &pick.rec, 1, false, q);
    pick.issued = false;
  }
  return pick.count ? &pick.rec : nullptr;
}

}  // namespace msm2::zip
