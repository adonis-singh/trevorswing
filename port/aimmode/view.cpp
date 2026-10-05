// HeroAimManagerLocal's camera view collision (msm2/aim_view.h).
#include "msm2/aim_view.h"

#include "msm2/anim.h"

namespace msm2::aim {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
Vec3 V3(sf x, sf y, sf z) { return {x.v, y.v, z.v}; }

// The camera's forward (row 2) turned about its right axis (row 0) by pitch: QuatFromAxisAngle 0x31235c0, then
// RotateVector 0x31297d0.
Vec3 ViewDir(const Mat4& camera, float pitch) {
  const Vec3 right{camera.r[0].x, camera.r[0].y, camera.r[0].z}, fwd{camera.r[2].x, camera.r[2].y, camera.r[2].z};
  return Rotate(fwd, AxisAngle(right, pitch));
}

}  // namespace

void ViewCollActivate(ViewColl& r) {
  r.ray = r.sweep = 0xffff;
  r.origin = r.point = r.normal = {0.0f, 0.0f, 0.0f};
  r.entity = 0;
  r.distance = FloatFromBits(0x49742400);  // 1e6
  r.pitch = 0.0f;
  r.material = -1;
  r.flags = 0;
  r.hit = 0;
}

float ViewRange(bool weapon, bool modeIsA, float weaponRange) {
  const sf r = weapon && !modeIsA ? sf(weaponRange) : F(0x43800000);  // .rdata 0x53bdb8c, 256
  return float(fmin_sse(fmax_sse(r, sf(1.0f)), F(0x447a0000)));          // .rdata 0x52fa530, 1000
}

void ViewRay(const Mat4& camera, const Mat4& body, float pitch, float range, Vec3* start, Vec3* end) {
  const Vec3 d = ViewDir(camera, pitch);
  const sf hundred = F(0x42c80000);  // .rdata 0x52f82c8
  const sf ky = hundred * d.y, kx = hundred * d.x, kz = hundred * d.z;
  const sf cx = camera.r[3].x, cy = camera.r[3].y, cz = camera.r[3].z;
  const sf by = ky + cy, ay = cy - ky, az = cz - kz, bz = kz + cz, ax = cx - kx, bx = kx + cx;
  // Both ends projected along the body's up (row 1).
  const sf ux = body.r[1].x, uy = body.r[1].y, uz = body.r[1].z;
  const sf da = (uy * ay + ux * ax) + uz * az;
  const Vec3 a2 = V3(ax - ux * da, ay - uy * da, az - uz * da);
  const sf db = (uy * by + ux * bx) + uz * bz;
  const Vec3 b2 = V3(bx - ux * db, by - uy * db, bz - uz * db);
  Vec3 closest;
  const sf t = anim::ClosestOnSegment(&closest, a2, b2, {body.r[3].x, body.r[3].y, body.r[3].z});
  // The unprojected line's point at t, measured along the turned forward from the camera.
  const sf py = (by - ay) * t + ay, px = (bx - ax) * t + ax, pz = (bz - az) * t + az;
  const sf s = ((py - cy) * d.y + (px - cx) * d.x) + (pz - cz) * d.z;
  const sf k = fmax_sse(s - F(0x3eb33333), sf(0.0f));  // .rdata 0x531efac, 0.35
  const Vec3 a = V3(sf(d.x) * k + cx, sf(d.y) * k + cy, sf(d.z) * k + cz);
  *start = a;
  *end = V3(sf(d.x) * range + a.x, sf(d.y) * range + a.y, sf(d.z) * range + a.z);
}

void ViewCollRequest(ViewColl& r, const Mat4& camera, const Vec3& start, const Vec3& end, ViewQueries& q) {
  r.origin = {camera.r[3].x, camera.r[3].y, camera.r[3].z};
  r.ray = q.Ray(start, end);
  r.sweep = q.Sweep(start, end, FloatFromBits(0x3d75c28f));  // .rdata 0x536716c, 0.06
}

void ViewCollResult(ViewColl& r, const Mat4& camera, float range, bool done, const ViewHit* ray, const ViewHit* sweep) {
  const Vec3 d = ViewDir(camera, r.pitch);
  const sf cx = camera.r[3].x, cy = camera.r[3].y, cz = camera.r[3].z;
  const ViewHit* chosen = nullptr;
  bool hit = false;
  if (done) {
    const bool rayEntity = ray && ray->entity, sweepEntity = sweep && sweep->entity;
    // The ray's result, unless only the sweep hit an entity.
    chosen = !rayEntity && sweepEntity ? sweep : ray;
    r.entity = chosen && chosen->entity
                   ? (uint32_t(chosen->entity8 & 0x7ff) << 20) | (chosen->entityC & 0xfffff)
                   : 0;
  }
  if (chosen) {
    const Vec3 h = chosen->pos;
    const Vec3 e = ViewDir(camera, r.pitch);
    const sf len2 = (sf(e.x) * e.x + sf(e.y) * e.y) + sf(e.z) * e.z;
    const sf dot = ((sf(h.y) - cy) * e.y + (sf(h.x) - cx) * e.x) + (sf(h.z) - cz) * e.z;
    const sf q = dot / len2;
    const sf t = F(0x26901d7d) < fabs_bits(len2) ? q : sf(0.0f);  // .rdata 0x52f8500, 1e-15
    r.point = V3(sf(e.x) * t + cx, sf(e.y) * t + cy, sf(e.z) * t + cz);
    r.normal = chosen->normal;
    r.flags = chosen->flags;
    r.material = chosen->material;
    hit = true;
  } else {
    const sf k = range;
    r.point = V3(k * d.x + cx, k * d.y + cy, k * d.z + cz);
    const sf m1 = -1.0f;
    r.normal = V3(m1 * d.x, m1 * d.y, m1 * d.z);
    r.material = -1;
    r.flags = 0;
  }
  r.hit = hit;
  const sf vy = sf(r.point.y) - r.origin.y, vx = sf(r.point.x) - r.origin.x, vz = sf(r.point.z) - r.origin.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
  const sf inv = sf(1.0f) / m;
  const sf y = inv * vy, z = inv * vz, x = inv * vx;
  const sf len = sqrt_ss((y * y + x * x) + z * z) * m;
  r.distance = float(sf(0.0f) < m ? len : sf(0.0f));
}

Vec3 ViewPoint(const ViewColl (&records)[5], int32_t mode) {
  return records[mode >= 0 && mode <= 4 ? mode : 0].point;
}

}  // namespace msm2::aim
