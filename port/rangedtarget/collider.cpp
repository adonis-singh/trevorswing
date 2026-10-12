// The HeroRangedTargetCollider's direct checks (docs/re/ranged-target.md "Sixth round" / "Seventh round"): 0x10d4340 IssueDirectPath and 0x10d6a70, the test of a
// resolved check, from the disassembly (Hex-Rays drops 0x10d4340's default-radius branch).
#include "internal.h"
#include "msm2/ranged_target.h"

namespace msm2::rt {
using namespace detail;

namespace {
// The vector scaled to unit length the way both normalizations of 0x10d4340 do it (by the largest component first); the length, 0 when no component is above 0.
sf Normalize(sf& x, sf& y, sf& z) {
  const sf m = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
  if (!(m > sf(0.0f))) return sf(0.0f);
  const sf inv = sf(1.0f) / m;
  y = inv * y, z = inv * z, x = inv * x;
  const sf s = sqrt_ss((y * y + x * x) + z * z);
  const sf q = sf(1.0f) / s;
  x = q * x, y = q * y, z = q * z;
  return s * m;
}
}  // namespace

void IssueDirectPath(const uint8_t* c, uint64_t request, const uint8_t* slot, uint8_t* check, float radiusIn, float startUp, float endUp, Engine& e) {
  const sf zero(0.0f), half = C(0x3f000000), defaultUp = C(0x3f99999a);  // .rdata 0x52f7df0, 0x52f995c (1.2)
  const sf radius = (sf(radiusIn) > zero ? sf(radiusIn) : rdf(c, 0x2b544)) * rdf(slot, 0x54);
  const sf tx = rdf(slot, 0x44), ty = rdf(slot, 0x48), tz = rdf(slot, 0x4c);
  const sf up = (zero < sf(startUp) ? sf(startUp) : defaultUp) + radius;
  sf sx = up * rdf(c, 0x2b4a8) + rdf(c, 0x2b4c8);
  sf sy = rdf(c, 0x2b4ac) * up + rdf(c, 0x2b4cc);
  sf sz = up * rdf(c, 0x2b4b0) + rdf(c, 0x2b4d0);
  const sf ey = (zero < sf(endUp) ? sf(endUp) + radius : radius + defaultUp) + ty;
  if (c[0x2b548] & 0x40) {
    const sf cx = rdf(c, 0x2b524), cz = rdf(c, 0x2b52c);
    const sf d = (tz - sz) * cz + (tx - sx) * cx;
    sf vx = cx * d, vy = d * rdf(c, 0x2b528), vz = cz * d;
    const sf lean = fmin_sse(fmax_sse(Normalize(vx, vy, vz), C(0x3e800000)), half);  // 0.25 .. 0.5 (.rdata 0x52f8510)
    sx = vx * lean + sx;
    sz = vz * lean + sz;
    sy = vy * lean + sy;
  }
  sf dx = tx - sx, dy = ey - sy, dz = tz - sz;
  const sf back = fmin_sse(Normalize(dx, dy, dz) * half, radius);
  dx = dx * back, dy = dy * back, dz = dz * back;
  const Vec3 from = {float(dx + sx), float(dy + sy), float(dz + sz)};
  const Vec3 to = {float(tx - dx), float(ey - dy), float(tz - dz)};
  const uint32_t handle = e.IssueSweep(request, from, to, float(radius));
  check[0x1c] |= 1;
  wr<Vec3>(check, 4, from);
  wr<Vec3>(check, 0x10, to);
  wr<uint32_t>(check, 0, handle);
}

bool ResolveDirectCheck(const uint8_t* slot, uint8_t* check, Engine& e) {
  const uint64_t result = e.CollResult(check);
  uint64_t hitActor = 0;
  bool beyond = false;
  uint64_t target;
  if (result) {
    hitActor = e.CollHitActor(result, 0);
    target = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
    if (target) {
      const sf ax = rdf(check, 4), ay = rdf(check, 8), az = rdf(check, 0xc), bx = rdf(check, 0x10), by = rdf(check, 0x14), bz = rdf(check, 0x18);
      const Vec3 t = e.ActorPosition(target);
      const Vec3 h = e.CollHitPosition(result, 0);
      beyond = ((sf(h.y) - t.y) * (by - ay) + (sf(h.x) - t.x) * (bx - ax)) + (sf(h.z) - t.z) * (bz - az) > sf(0.0f);
    }
  } else {
    target = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
  }
  if (!result || hitActor == target || beyond) check[0x1d] = 1;
  return beyond;
}

}  // namespace msm2::rt
