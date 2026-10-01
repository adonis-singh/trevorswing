// HeroStateWallRunMoveLocal::TryWallCrawlTransition 0x1427930.
#include "msm2/wallrun_tocrawl.h"

namespace msm2::wallrun {

bool TryWallCrawlTransition(const WallRunMove& d, WallRunToCrawlCalls& c) {
  constexpr sf k0 = 0.0f, k1 = 1.0f;
  Vec3 L;
  if (!c.LedgePoint(&L)) return false;
  const Vec3 a = c.ActorPosition();
  const sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
  const sf dist = ((sf(L.x) - sf(a.x)) * nx + (sf(L.y) - sf(a.y)) * ny) + (sf(L.z) - sf(a.z)) * nz;
  if (!(dist >= sf(-1.75f))) return false;
  c.QueryBegin();

  // Side direction (n.x, -n.z) normalized with the scale m = max(|n.z|, max(|n.x|, 0)), unchanged unless m > 0.
  const sf mz = -nz;
  sf sx = nx, sz = mz;
  const sf m = fmax_sse(fabs_bits(mz), fmax_sse(fabs_bits(nx), k0));
  if (m > k0) {
    const sf inv = k1 / m;
    const sf x = inv * nx, z = inv * mz;
    const sf r = k1 / sqrt_ss(z * z + x * x);
    sx = r * x, sz = r * z;
  }
  const sf k = 0.62f;
  const sf ox = nx * k, oy = ny * k, oz = nz * k;
  const sf S[3] = {ox + sf(d.w344.x), oy + sf(d.w344.y), oz + sf(d.w344.z)};
  const sf E[3] = {ox + sf(L.x), oy + sf(L.y), oz + sf(L.z)};
  auto V = [](sf x, sf y, sf z) { return Vec3{float(x), float(y), float(z)}; };
  bool hit = c.SphereHit(V(S[0], S[1], S[2]), V(E[0], E[1], E[2]), 0.32f);
  if (!hit) {
    const sf ex = sz * sf(0.33f), ez = sx * sf(0.33f);
    const bool h1 = c.SphereHit(V(ex + S[0], S[1], ez + S[2]), V(ex + E[0], E[1], ez + E[2]), 0.32f);
    const bool h2 = c.SphereHit(V(S[0] - ex, S[1], S[2] - ez), V(E[0] - ex, E[1], E[2] - ez), 0.32f);
    hit = h1 && h2;
  }
  if (hit) {
    c.QueryEnd();
    return false;
  }
  L.y = float(fmax_sse(sf(c.ActorPosition().y) + sf(0.75f), sf(L.y)));
  const bool ok = c.TransitionWallCrawl(L, d.w374, d.wall_handle, d.vel_dir);
  c.QueryEnd();
  return ok;
}

}  // namespace msm2::wallrun
