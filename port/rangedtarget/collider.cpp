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

void IssueDirectPaths(uint8_t* c, Engine& e) {
  const sf zero(0.0f), one(1.0f);
  const sf scale = C(0x3dcccccd);  // 0.1 (.rdata 0x52f7de8; the register is the start add's too and is loaded again at 0x10d3569 for the next slot)
  for (uint32_t k = 0; k < 0x80; ++k) {
    uint8_t* slot = c + 0x58 + size_t(k) * 0x568;
    if (rd<uint32_t>(slot, 0) != rd<uint32_t>(c, 0x2b54c)) continue;
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(slot, 0xc));
    if (!actor) continue;
    const uint32_t flags = rd<uint32_t>(slot, 4);
    if (flags & ~0xfu) NotPorted("0x10d2f80: a collider request other than the direct paths (bits 1, 2, 4, 8)");
    const uint8_t* xf = e.ActorTransform(actor);
    std::memcpy(slot + 0x14, xf ? xf : e.DefaultTransform(), 0x40);
    const sf dz = rdf(slot, 0x4c) - rdf(c, 0x2b490), dy = rdf(slot, 0x48) - rdf(c, 0x2b48c), dx = rdf(slot, 0x44) - rdf(c, 0x2b488);
    const sf m = fmax_sse(Abs(dx), Abs(dz));
    const sf inv = one / m;
    const sf nz = inv * dz, nx = inv * dx;
    const sf flat = m * sqrt_ss(nx * nx + nz * nz);
    const sf elevation = sf(Atan2(float(dy), float(zero < m ? flat : zero))) * C(0xc2652ee0);  // degrees, negative for a target above (.rdata 0x531efd8)
    const sf add = fmin_sse(fmax_sse(Abs(elevation) * scale, zero), one) * C(0x3f000000);
    const sf endAdd = elevation < zero ? add : zero, startAdd = zero < elevation ? add : zero;
    const struct {
      uint32_t bit;
      size_t check;
      uint32_t height;
    } paths[3] = {{1, 0x78, 0x3f19999a}, {2, 0x98, 0x3f99999a}, {4, 0xb8, 0x3fd9999a}};  // 0.6, 1.2, 1.7 (.rdata 0x530c28c, 0x52f995c, 0x53059b4)
    for (const auto& path : paths)
      if (flags & path.bit) IssueDirectPath(c, kDirectPathRequest, slot, slot + path.check, -1.0f, float(startAdd + C(path.height)), float(endAdd + C(path.height)), e);
    if (flags & 8) IssueDirectPath(c, kDirectPathRequest, slot, slot + 0xd8, -1.0f, FloatFromBits(0x400ccccd), FloatFromBits(0x400ccccd), e);  // 2.2 (.rdata 0x53b88ec)
  }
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
