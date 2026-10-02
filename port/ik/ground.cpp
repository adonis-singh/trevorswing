// Chain-target component: ground probes, foot fit and the per-frame target update (docs/re/ik.md).
#include "msm2/ik.h"

namespace msm2::ik {

namespace {

Vec3 V3(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }

}  // namespace

void GroundProbe(const TargetComponent& c, TargetRecord& rec, const Mat4& target, const Mat4& reference,
                 const Mat4& actor, GroundRay rays[4]) {
  const Mat4& m = c.mode == 1 ? reference : target;
  const sf px = m.r[3].x, py = m.r[3].y, pz = m.r[3].z;
  const Vec4& a2 = actor.r[2];
  const Vec4& a3 = actor.r[3];
  const sf d = ((px - a3.x) * a2.x + sf(a2.y) * (py - a3.y)) + sf(a2.z) * (pz - a3.z);
  if (!(d >= 0.0f)) rec.below = 1;

  const sf sx = sf(m.r[0].x) + m.r[2].x, sy = sf(m.r[2].y) + m.r[0].y, sz = sf(m.r[2].z) + m.r[0].z;
  const sf fx = sx * 0.05f, fy = sy * 0.05f, fz = sz * 0.05f;
  const sf bx = sx * -0.05f, by = sy * -0.05f, bz = sz * -0.05f;
  const sf ux = c.up.x, uy = c.up.y, uz = c.up.z;
  const sf up = rec.probeUp, down = rec.probeDown;
  const sf hx = up * ux + px, hy = up * uy + py, hz = up * uz + pz;
  const sf lx = px - down * ux, ly = py - down * uy, lz = pz - down * uz;
  rays[0] = {V3(hx, hy, hz), V3(lx, ly, lz), c.filter};
  rays[1] = {V3(hx + fx, fy + hy, fz + hz), V3(lx + fx, fy + ly, fz + lz), c.filter};
  rays[2] = {V3(hx + bx, by + hy, bz + hz), V3(lx + bx, by + ly, bz + lz), c.filter};

  sf under = down;
  if (c.mode == 1 && c.state == 3) {
    const sf h = ((sf(a3.x) - px) * ux + (sf(a3.y) - py) * uy) + (sf(a3.z) - pz) * uz;
    under = fmax_sse(fmin_sse(under, h), sf(0.0f));
  }
  rays[3] = {V3(hx, hy, hz), V3(px - ux * under, py - uy * under, pz - uz * under), 6};
}

}  // namespace msm2::ik
