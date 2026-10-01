// Wall crawl entry: TransitionWallCrawlEnter 0x1122ad0, the air entry 0x112bed0 and the history check 0x1138ab0.
#include "msm2/wallcrawl_entry.h"

#include "util.h"

namespace msm2::wallcrawl {

using util::Abs;
using util::D;
using util::F;

bool HistoryWithin(const CrawlEntryInput& in, const Vec3& dir, float maxDeg, float maxAge, bool slowOk) {
  for (int32_t i = 0; i < 60; i++) {
    int32_t k = in.head - i;
    if (k < 0) k += 60;
    const VelSample& s = in.hist[k];
    float age = float(narrow(sd(in.now) - s.time));
    if (age > maxAge) return true;
    if (0.05f > s.speed) {
      if (!slowOk) return false;
      continue;
    }
    if (float(sf(AngleBetweenUnnorm(s.dir, dir)) * F(0x42652ee0)) > maxDeg) return false;
  }
  return true;
}

bool TransitionEnter(const CrawlEntryInput& in, const Vec3& point, const Vec3& normal, uint32_t entity,
                     const Vec3& up, uint32_t u5c, float f58, CrawlEntryCalls& c) {
  if ((in.f7c0 >> 30) & 1) {
    if ((in.f7c8 >> 9) & 1) return false;
    if (AngleBetween(normal, c.Mover88()) > F(0x3f060a92)) return false;
  }
  if (c.NoCrawlVolume(point, normal)) return false;
  const float eps = F(0x3c23d70a);
  if (!(Abs(normal.x) > eps || Abs(normal.y) > eps || Abs(normal.z) > eps)) return false;

  CrawlEnterRequest q{};
  uint8_t type = 0;
  bool known = false;
  if (c.HasState()) {
    known = true;
    if (c.StateIsA(0xb233950)) {  // HeroStateInteractWallTunnelEnter
      if (c.Tm538()) return true;
      if (c.Tm530()) return true;
      type = 5;
    } else if (c.StateIsA(0xb237140)) {  // HeroStateBeamBase
      type = 2;
    } else if (c.StateIsA(0xb25b030)) {  // HeroStateWallCrawlPerch
      q.perch = 1;
      if (c.HasPerchObj()) {
        Vec3 r2;
        float s78;
        sf x = 0.0f, y = 0.0f, z = 1.0f;
        if (c.ActorRow2(&r2, &s78)) {
          sf s = s78 > 0.0f ? sf(1.0f) / s78 : sf(0.0f);
          y = s * r2.y, z = s * r2.z, x = s * r2.x;
        }
        sf k = c.PerchObjSpeed();
        q.perchVel = {float(x * k), float(y * k), float(z * k)};
      }
      if (!(in.f7ff & 0x20)) {
        if (c.Pressed(0xd69724b0)) {
          q.jump = 1;
          c.Consume(0xd69724b0);
        }
        if (!(in.f7ff & 0x20) && c.Pressed(0x5f911068)) {
          q.zip = 1;
          c.Consume(0x5f911068);
        }
      }
      type = 3;
    } else if (c.StateIsA(0xb258e80)) {  // HeroStateCeilingHang
      type = 4;
    } else if (c.StateIsA(0xb24be40)) {  // HeroStateWallGrasp
      type = 5;
    } else {
      known = false;
    }
  }
  if (!known) type = 0.0f >= c.MoverF6dc();

  q.point = c.EntityPoint(entity, point);
  q.normal = c.EntityDir(entity, normal);
  q.entity = entity;
  q.type = type;
  q.up = up;
  q.u5c = u5c;
  q.f58 = f58;

  Vec3 p, n;
  if (c.Cylinder(point, &p, &n)) {
    sf dx = sf(point.x) - p.x, dy = sf(point.y) - p.y, dz = sf(point.z) - p.z;
    sf t = D(float(dy), n.y, float(dx), n.x, float(dz), n.z);
    Vec3 d = {float(dx - sf(n.x) * t), float(dy - sf(n.y) * t), float(dz - sf(n.z) * t)};
    q.normal = Norm(d);
    q.up = D(n.y, in.f700.y, n.x, in.f700.x, n.z, in.f700.z) > 0.0f ? n : -n;
    q.cylinder = true;
  }
  return c.RequestEnter(q);
}

bool AirEntry(const CrawlEntryInput& in, const Vec3& vel, CrawlEntryCalls& c) {
  if (F(0x3d4ccccd) > in.f7d4) return false;
  if (in.f802 & 0x10) return false;
  const CrawlAirConfig& k = c.AirConfig();
  if (vel.y > k.maxVy) return false;
  if (!(vel.y >= k.minVy)) return false;
  Vec3 P{}, N{};
  uint32_t h = 0;
  if (!c.HunterSurface(&P, &N, &h)) return false;
  sf dx = sf(P.x) - in.pos.x, dz = sf(P.z) - in.pos.z;
  sf m = fmax_sse(sf(Abs(float(dz))), sf(Abs(float(dx))));
  sf inv = sf(1.0f) / m;
  sf xs = inv * dx, zs = inv * dz;
  Vec3 away = -N;
  sf ang = AngleBetween(in.f76c, away);
  sf len = SqrtSS(zs * zs + xs * xs) * m;
  float dist = sf(0.0f) < m ? float(len) : 0.0f;
  if (dist > k.maxDist) return false;
  if (float(ang * F(0x42652ee0)) > k.maxAngle) return false;
  if (F(0x3eb33333) > in.fa8c) return false;
  c.SetAf4();
  if (k.minAf0 > in.faf0) return false;
  if (!HistoryWithin(in, away, k.maxAngle, k.histTime, false)) return false;
  return TransitionEnter(in, P, N, h, {0.0f, 1.0f, 0.0f}, 0, -1.0f, c);
}

}  // namespace msm2::wallcrawl
