#include "msm2/wallhunter.h"

#include <bit>

#include "../math/sse.h"

namespace msm2::wallprobe {

namespace {
const sf kAngleScale = msm2::detail::F(0x3ef47645);  // 1.5 / pi
}  // namespace

void collect_fans(WallHunter& h, World& w) {
  if (!h.fansPending) return;
  const float limit = h.x2549 ? 0.2f : 0.0f;
  h.fansPending = 0;
  for (Fan& f : h.fan) collect_fan(f, w, limit);
}

void collect_clear(WallHunter& h, World& w) {
  if (!h.x2549) {
    h.clear = 1;
    if (h.clearPending) {
      w.result(h.clearHandle[0]);
      w.result(h.clearHandle[1]);
      h.clearPending = 0;
    }
    return;
  }
  if (!h.clearPending) {
    h.clear = 0;
    return;
  }
  const HitList* a = w.result(h.clearHandle[0]);
  const HitList* b = w.result(h.clearHandle[1]);
  h.clear = !a && !b;
  h.clearPending = 0;
}

void collect_side(WallHunter& h, World& w) {
  if (!h.sidePending) return;
  h.sidePending = 0;
  h.sideDone = 1;
  collect_fan_ray(h.side, w);
  for (int i = 0; i < 4; i++) {
    collect_fan_ray(h.sideA[i], w);
    collect_fan_ray(h.sideB[i], w);
  }
}

bool side_ok(const WallHunter& h, const Vec3& q) {
  if (h.x2549 || !h.sideDone) return true;
  const FanRay& s = h.side;
  sf dx = sf(s.end.x) - s.start.x, dy = sf(s.end.y) - s.start.y, dz = sf(s.end.z) - s.start.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf y = inv * dy, z = inv * dz, x = inv * dx;
    const sf r = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    dx = r * x, dy = r * y, dz = r * z;
  }
  sf tx = -dx, tz = dz;
  const sf m2 = fmax_sse(fmax_sse(fabs_bits(tx), sf(0.0f)), fabs_bits(dz));
  if (m2 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m2;
    const sf a = inv * tx, b = inv * dz;
    const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
    tz = r * b, tx = r * a;
  }
  const sf qz = sf(q.z) - s.start.z, qx = sf(q.x) - s.start.x;
  sf ux = qx, uz = qz;
  const sf m3 = fmax_sse(fmax_sse(fabs_bits(qz), sf(0.0f)), fabs_bits(qx));
  if (m3 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m3;
    const sf a = inv * qz, b = inv * qx;
    const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
    ux = r * b, uz = r * a;
  }
  if (dx * ux + dz * uz > sf(0.85f)) return true;
  const FanRay* g = tz * qx + tx * qz > sf(0.0f) ? h.sideA : h.sideB;
  for (int i = 0; i < 4; i++) {
    const FanRay& r = g[i];
    const sf x48 = std::bit_cast<float>(r.x48);
    if (!(sf(s.dist) >= x48)) return true;
    if (!(sf(8.0f) >= sf(r.dist))) return false;
    if ((dx * r.flat.x + dy * r.flat.y) + dz * r.flat.z > sf(0.5f) && !(x48 >= sf(5.0f))) return false;
  }
  return true;
}

bool attach_test(WallHunter& h, World& w, AttachHit& out, const Vec3& dir, const Vec3& vel, float range, bool force) {
  collect_fans(h, w);
  collect_clear(h, w);
  collect_side(h, w);
  if (h.x2549 && !h.clear) return false;
  const sf lift = h.x2549 ? 0.0f : 1.01f;
  const Vec3 a = h.useOverride ? h.posOverride : w.actorPosition();
  const sf px = a.x, py = lift + a.y, pz = a.z;
  if (sf(range) < sf(0.0f)) range = 2.0f;

  const sf mv = fmax_sse(fabs_bits(sf(vel.x)), fabs_bits(sf(vel.z)));
  const sf iv = sf(1.0f) / mv;
  const sf vz = sf(vel.z) * iv, vx = sf(vel.x) * iv;
  const sf len = sqrt_ss(vx * vx + vz * vz) * mv;
  const sf speed = sf(0.0f) < mv ? len : sf(0.0f);
  const Vec3 flatVel = {vel.x, 0.0f, vel.z};
  const Vec3& src = speed >= sf(0.001f) ? flatVel : dir;
  Vec3 F = src;
  {
    const sf x = src.x, y = src.y, z = src.z;
    const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
    if (m > sf(0.0f)) {
      const sf inv = sf(1.0f) / m;
      const sf zs = z * inv, ys = y * inv, xs = x * inv;
      const sf r = sf(1.0f) / sqrt_ss((xs * xs + ys * ys) + zs * zs);
      F = {float(r * xs), float(r * ys), float(r * zs)};
    }
  }
  const sf t = fmin_sse(fmax_sse((speed - sf(8.0f)) * sf(0.125f), sf(0.0f)), sf(1.0f));
  const sf wDir = sf(1.0f) - t * sf(0.8f);
  const sf wVel = t * sf(1.8f) + sf(0.2f);

  sf best = -1e30f;
  const Fan* chosen = nullptr;
  for (const Fan& f : h.fan) {
    if (!f.okA || !(sf(range) >= sf(f.dist))) continue;
    Vec3 D = {f.dir.x, 0.0f, f.dir.z};
    const sf m = fmax_sse(fabs_bits(sf(f.dir.x)), fmax_sse(fabs_bits(sf(f.dir.z)), sf(0.0f)));
    if (m > sf(0.0f)) {
      const sf inv = sf(1.0f) / m;
      const sf z = inv * f.dir.z, x = sf(f.dir.x) * inv;
      const sf r = sf(1.0f) / sqrt_ss(z * z + x * x);
      D = {float(x * r), 0.0f, float(r * z)};
    }
    const sf a1 = AngleBetween(D, F), a2 = AngleBetween(D, dir);
    const sf s1 = sf(1.0f) - fmin_sse(fmax_sse(a1 * kAngleScale, sf(0.0f)), sf(1.0f));
    const sf s2 = sf(1.0f) - fmin_sse(fmax_sse(a2 * kAngleScale, sf(0.0f)), sf(1.0f));
    const sf score = (s2 * wDir + s1 * wVel) / (wVel + wDir);
    if (!(score >= best)) continue;
    if (!side_ok(h, f.point)) continue;
    const sf nx = f.normal.x, ny = f.normal.y, nz = f.normal.z;
    if ((-nx * F.x + -ny * F.y) + -nz * F.z > sf(0.78f)) {
      const sf dz = pz - f.point.z, dy = py - f.point.y, dx = px - f.point.x;
      sf ta = -nx, tb = nz;
      const sf m2 = fmax_sse(fabs_bits(nz), fmax_sse(fabs_bits(-nx), sf(0.0f)));
      if (m2 > sf(0.0f)) {
        const sf inv = sf(1.0f) / m2;
        const sf a = inv * -nx, b = nz * inv;
        const sf r = sf(1.0f) / sqrt_ss(a * a + b * b);
        ta = a * r, tb = b * r;
      }
      const sf lateral = fabs_bits(dx * tb + dz * ta);
      const sf depth = fabs_bits((dx * nx + dy * ny) + dz * nz);
      const sf c = fmin_sse(fmax_sse((depth - sf(1.0f)) * sf(0.333333343f), sf(0.0f)), sf(1.0f));
      if (lateral > c * sf(1.3f) + sf(0.7f)) continue;
    }
    chosen = &f;
    best = score;
  }
  if (!chosen) return false;
  if (!force && (F.y * dir.y + F.x * dir.x) + F.z * dir.z > sf(0.9f) && !h.x2549 && !h.x254b &&
      sf(h.fan[6].minDist) > sf(chosen->minDist) + sf(4.0f))
    return false;

  const sf cx = chosen->dir.x, cy = chosen->dir.y, cz = chosen->dir.z;
  const Vec3 from = {float(px - cx * sf(0.2f)), float(py - cy * sf(0.2f)), float(pz - cz * sf(0.2f))};
  const Vec3 to = {float(cx * sf(5.0f) + px), float(cy * sf(5.0f) + py), float(cz * sf(5.0f) + pz)};
  const Filter flt = {0xf, 0, 1, h.exclude};
  HitList* r = w.sweepNow(from, to, 0.25f, flt);
  out.point = r ? r->hits[0].pos : Vec3{};
  out.entity = r ? hit_entity(w, r->hits[0]) : 0;
  if (!r) return false;
  out.normal = chosen->normal;
  return true;
}

}  // namespace msm2::wallprobe
