// Stage 4 (0x10e5140): the view of the hero's camera (docs/re/ranged-target.md): the up vector tilted by the input config's angle (+0xa0e8), the screen position of the point
// ahead of the camera (+0x9f70) and, unless the macro bit 0 is set, the look-through direction found by unprojecting it, the closest approach of that line to the hero's
// aim point (0x30d4650: pure arithmetic, not a world cast), the aim point itself (+0xa0b8 .. +0xa0cc), the hero-side points (+0xa0dc ..) and the smoothed view basis
// (+0xa074 .. +0xa098) filtered with a 0.001 dead zone. Comparisons are the original's vcomiss branches.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::Abs;
using detail::C;
}  // namespace

float ClosestOnSegment(Vec3* out, const Vec3& p0, const Vec3& p1, const Vec3& q, const Vec3& d) {
  const sf x0 = p0.x, y0 = p0.y, z0 = p0.z, dx = d.x, dy = d.y, dz = d.z;
  const sf ax = sf(p1.x) - x0, bx = sf(q.x) - x0, bz = sf(q.z) - z0, ay = sf(p1.y) - y0, az = sf(p1.z) - z0, by = sf(q.y) - y0;
  const sf ad = ((ax * dx) + (ay * dy)) + (az * dz);
  const sf bd = ((bx * dx) + (by * dy)) + (bz * dz);
  const sf ax2 = ax - dx * ad, ay2 = ay - dy * ad, az2 = az - dz * ad;
  const sf t1 = (by - dy * bd) * ay2;
  const sf t2 = t1 + (bx - dx * bd) * ax2;
  const sf num = t2 + (bz - dz * bd) * az2;
  const sf den = ((ax2 * ax2) + (ay2 * ay2)) + (az2 * az2);
  const sf t = fmin_sse(fmax_sse(num / fmax_sse(den, C(0x24e69595)), sf(0.0f)), C(0x3f800000));
  const sf oy = ((ay2 + y0) - y0) * t + y0, oz = ((az2 + z0) - z0) * t + z0, ox = ((ax2 + x0) - x0) * t + x0;
  *out = {float(ox), float(oy), float(oz)};
  return float(t);
}

Vec3 NormalizeLength(const Vec3& v, float* length) {
  const sf x = v.x, y = v.y, z = v.z;
  const sf m = fmax_sse(fmax_sse(Abs(z), Abs(y)), Abs(x));
  if (!(m > sf(0.0f))) {  // no length: the vector as it is, length 0
    *length = 0.0f;
    return v;
  }
  const sf inv = C(0x3f800000) / m;
  const sf yn = y * inv, zn = z * inv, xn = x * inv;
  const sf len = sqrt_ss((yn * yn + xn * xn) + zn * zn);
  const sf k = C(0x3f800000) / len;
  *length = float(len * m);
  return {float(xn * k), float(yn * k), float(zn * k)};
}

void ViewStage(uint8_t* p, Engine& e) {
  const uint8_t* cam = rd<const uint8_t*>(p, 0x9eb8);
  if (!cam) return;
  const sf zero(0.0f), one = C(0x3f800000);
  const uint64_t holder = rd<uint64_t>(rd<const uint8_t*>(p, 0x48), 0x70);

  // the input config's pair (hashes 0x5404c1eb, 0x2303f17d): its magnitude (+0xa070) and angle
  const sf first = e.NamedFloat(holder, 0x5404c1eb);
  const sf second = e.NamedFloat(holder, 0x2303f17d);
  const sf angle = sf(Atan2(first.v, second.v));
  const sf magnitude = fmin_sse(sqrt_ss(fmax_sse(second * second + first * first, zero)), one);
  wrf(p, 0xa070, magnitude);
  if (magnitude > C(0x3dcccccd)) {
    wr<Vec3>(p, 0xa0e8, RotateAxisAngle({0.0f, 1.0f, 0.0f}, rd<Vec3>(p, 0x9f54), (-angle).v));
  } else {
    wr<Vec3>(p, 0xa0e8, rd<Vec3>(p, 0x9f20));
  }

  const Vec4 ahead = Project(cam, rd<Vec3>(p, 0x9f70));
  const Vec3 forward = rd<Vec3>(p, 0x9f20);
  const sf proj1x = ahead.x, proj1y = ahead.y, proj1z = ahead.z, proj1w = ahead.w;
  Vec3 dir = forward;  // the direction through the screen point (the forward when nothing better is found)
  const sf camX = rdf(p, 0x9f30), camY = rdf(p, 0x9f34), camZ = rdf(p, 0x9f38);
  if (proj1z > zero && !(p[0x9fd8] & 1)) {
    const Vec4 above = Project(cam, rd<Vec3>(p, 0x9f7c));
    const sf dxs = proj1x - sf(above.x), dys = proj1y - sf(above.y);
    const sf limit = rdf(rd<const uint8_t*>(p, off::kSelection), 0xd0), margin = rdf(rd<const uint8_t*>(p, off::kSelection), 0xcc);
    const sf m1 = fmax_sse(Abs(dys), Abs(dxs));
    const sf inv1 = one / m1;
    const sf nx = inv1 * dxs, ny = inv1 * dys;
    const sf m2 = fmax_sse(Abs(proj1y), Abs(proj1x));
    const sf inv2 = one / m2;
    const sf px = inv2 * proj1x, py = inv2 * proj1y;
    if (limit > zero) {
      const sf l1 = zero < m2 ? sqrt_ss(py * py + px * px) * m2 : zero;
      const sf l2 = zero < m1 ? sqrt_ss(ny * ny + nx * nx) * m1 : zero;
      if (!(l1 >= l2 + margin)) {
        sf lowered = zero;
        if (!(proj1y >= zero)) {  // below the screen centre: the head clearance follows the point above it
          const sf old = rdf(p, 0xa0b4);
          lowered = fmin_sse(fmax_sse(sf(above.y) + margin, zero), limit);
          if (Abs(lowered - old) > C(0x3a83126f))
            wrf(p, 0xa0b4, lowered);
          else
            lowered = old;
        }
        const sf a = lowered * proj1w;
        const sf w = proj1w, z = proj1z;
        const sf rx = ((w * z) * rdf(cam, 0x220) + a * rdf(cam, 0x210)) + w * rdf(cam, 0x230) - camX;
        const sf ry = ((w * z) * rdf(cam, 0x224) + a * rdf(cam, 0x214)) + w * rdf(cam, 0x234) - camY;
        const sf rz = ((w * z) * rdf(cam, 0x228) + a * rdf(cam, 0x218)) + w * rdf(cam, 0x238) - camZ;
        dir = Norm({rx.v, ry.v, rz.v});
      }
    }
  }
  const sf big = C(0x42c80000);
  const sf dx = dir.x, dy = dir.y, dz = dir.z;
  const Vec3 start = {float(camX - dx * big), float(camY - dy * big), float(camZ - dz * big)};
  const Vec3 end = {float(camX + dx * big), float(camY + dy * big), float(camZ + dz * big)};
  Vec3 closest;
  const sf t = ClosestOnSegment(&closest, start, end, rd<Vec3>(p, 0x9f70), rd<Vec3>(p, 0x9ed0));
  const sf sy = ((sf(end.y) - sf(start.y)) * t) + sf(start.y);
  const sf sx = ((sf(end.x) - sf(start.x)) * t) + sf(start.x);
  const sf sz = ((sf(end.z) - sf(start.z)) * t) + sf(start.z);
  const sf depth = (((sy - camY) * dy) + ((sx - camX) * dx)) + ((sz - camZ) * dz);
  const sf s = fmax_sse(depth - C(0x3eb33333), C(0x3dcccccd));
  const sf ax = dx * s + camX, ay = dy * s + camY, az = dz * s + camZ;
  const Vec3 fwd = forward;
  wrf(p, 0xa0dc, s * fwd.x + camX), wrf(p, 0xa0e0, s * fwd.y + camY), wrf(p, 0xa0e4, sf(fwd.z) * s + camZ);
  sf hx = s * rdf(p, 0x9f20) + camX, hy = s * rdf(p, 0x9f24) + camY, hz = s * rdf(p, 0x9f28) + camZ;
  if (!(p[0x9fd8] & 1)) {  // pull the hero-side point toward the aim point as the camera looks down
    const Vec3 q = rd<Vec3>(p, 0x9f70);
    const sf b = fmin_sse(fmax_sse(sf(NegElev(forward)) * C(0x3f8557c8) - C(0x3f22e8ba), zero), one);
    const sf nhx = (sf(q.x) - hx) * b + hx, nhy = (sf(q.y) - hy) * b + hy, nhz = (sf(q.z) - hz) * b + hz;
    hx = nhx, hy = nhy, hz = nhz;
  }
  const Quat rotation = rd<Quat>(p, 0x9f40);
  // the aim point and the hero-side point as seen from the camera, divided by their depth
  const auto seen = [&](sf x, sf y, sf z, sf* ox, sf* oy, uint32_t* oz) {
    const Vec3 r = Rotate({float(x - camX), float(y - camY), float(z - camZ)}, rotation);
    const sf rz = r.z;
    if (rz < zero || rz > zero) {  // vucomiss / je: equal or unordered takes the raw side
      const sf k = one / rz;
      *ox = k * sf(r.x), *oy = k * sf(r.y), *oz = __builtin_bit_cast(uint32_t, float(rz * k));
    } else {
      *ox = r.x, *oy = r.y, *oz = __builtin_bit_cast(uint32_t, r.z);
    }
  };
  sf aimX, aimY, handX, handY;
  uint32_t aimZ, handZ;
  seen(ax, ay, az, &aimX, &aimY, &aimZ);
  seen(hx, hy, hz, &handX, &handY, &handZ);
  const sf dead = C(0x3a83126f);
  if (Abs(aimX - rdf(p, 0xa09c)) > dead || Abs(aimY - rdf(p, 0xa0a0)) > dead) {
    wrf(p, 0xa074, aimX), wrf(p, 0xa078, aimY), wr<uint32_t>(p, 0xa07c, aimZ);
    wrf(p, 0xa09c, aimX), wrf(p, 0xa0a0, aimY), wr<uint32_t>(p, 0xa0a4, aimZ);
  } else {
    std::memcpy(p + 0xa074, p + 0xa09c, 12);
  }
  if (Abs(handX - rdf(p, 0xa0a8)) > dead || Abs(handY - rdf(p, 0xa0ac)) > dead) {
    wrf(p, 0xa080, handX), wrf(p, 0xa084, handY), wr<uint32_t>(p, 0xa088, handZ);
    wrf(p, 0xa0a8, handX), wrf(p, 0xa0ac, handY), wr<uint32_t>(p, 0xa0b0, handZ);
  } else {
    std::memcpy(p + 0xa080, p + 0xa0a8, 12);
  }
  float length;
  const Vec3 view = NormalizeLength({float(rdf(p, 0xa080) - rdf(p, 0xa074)), float(rdf(p, 0xa084) - rdf(p, 0xa078)), float(sf(__builtin_bit_cast(float, rd<uint32_t>(p, 0xa088))) - sf(__builtin_bit_cast(float, rd<uint32_t>(p, 0xa07c))))}, &length);
  wr<float>(p, 0xa098, length);
  wr<Vec3>(p, 0xa08c, view);
  wrf(p, 0xa0b8, ax), wrf(p, 0xa0bc, ay), wrf(p, 0xa0c0, az);
  wr<float>(p, 0xa0c4, dir.x), wr<float>(p, 0xa0c8, dir.y), wr<float>(p, 0xa0cc, dir.z);
}
}  // namespace msm2::rt
