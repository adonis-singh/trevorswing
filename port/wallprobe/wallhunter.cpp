#include "msm2/wallhunter.h"

#include <bit>
#include <cstring>

#include "../math/sse.h"

namespace msm2::wallprobe {

namespace {
void no_request(FanRay& r) {
  r.handle = kNoProbe;
  r.entity = 0;
}
const sf kAngleScale = msm2::detail::F(0x3ef47645);  // 1.5 / pi
const sf kDeg = msm2::detail::F(0x3c8efa35);

Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

Filter fan_filter(const WallHunter& h) { return {3, 0x280, 1, h.exclude}; }

// (a + s * b) normalized the 0xf61e90 way; s = +-1.
Vec3 norm_sum(const Vec3& a, const Vec3& b, bool minus) {
  sf x = minus ? sf(a.x) - b.x : sf(a.x) + b.x;
  sf y = minus ? sf(a.y) - b.y : sf(a.y) + b.y;
  sf z = minus ? sf(a.z) - b.z : sf(a.z) + b.z;
  const sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    z = inv * z, y = inv * y, x = inv * x;
    const sf r = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
    z = r * z, y = r * y, x = r * x;
  }
  return {float(x), float(y), float(z)};
}

// 0xf61a20: crawl fan 0 (raised) into the wall below, and the clear test while the actor is not upright.
void issue_crawl_fan(WallHunter& h, World& w, const HunterPose& pose) {
  const Vec3 pos = row(h.frame, 3), up = row(h.frame, 1);
  Vec3 o = {float(sf(pos.x) + up.x), float((sf(pos.y) + up.y) + sf(0.5f)), float(sf(pos.z) + up.z)};
  Vec3 d = {-up.x, -up.y, -up.z};
  if (h.state10000) {
    const Vec3 f = row(h.frame, 2);
    o = {float(sf(f.x) + pos.x), float(sf(f.y) + pos.y), float(sf(f.z) + pos.z)};
    d = {-f.x, -f.y, -f.z};
  }
  if (pose.hasCrawl) {
    const Vec3 a = row(pose.crawl, 1), b = row(pose.crawl, 3);
    o = {float(sf(a.x) + b.x), float(sf(a.y) + b.y), float(sf(a.z) + b.z)};
    d = {-a.x, -a.y, -a.z};
  }
  const Filter flt = fan_filter(h);
  issue_fan(h.fan[0], w, d, o, flt, true, false);
  if (!(fabs_bits(sf(up.y)) >= sf(0.8f))) {
    sf a = -sf(up.x), b = up.z;
    const sf m = fmax_sse(fabs_bits(sf(up.z)), fmax_sse(fabs_bits(a), sf(0.0f)));
    if (m > sf(0.0f)) {
      const sf inv = sf(1.0f) / m;
      a = a * inv, b = inv * b;
      const sf r = sf(1.0f) / sqrt_ss(b * b + a * a);
      a = a * r, b = b * r;
    }
    const sf cz = sf(up.z) * sf(0.6f) + pos.z, cy = sf(up.y) * sf(0.6f) + pos.y, cx = sf(up.x) * sf(0.6f) + pos.x;
    const Vec3 f1 = {float(cx + b * sf(0.25f)), float(cy + sf(0.0f)), float(a * sf(0.25f) + cz)};
    const Vec3 t1 = {f1.x, float(sf(f1.y) + sf(1.25f)), f1.z};
    const Vec3 f2 = {float(cx - b * sf(0.25f)), float(cy - sf(0.0f)), float(cz - a * sf(0.25f))};
    const Vec3 t2 = {f2.x, float(sf(f2.y) + sf(1.25f)), f2.z};
    h.clearHandle[0] = w.sweep(f1, t1, 0.25f, flt);
    h.clearHandle[1] = w.sweep(f2, t2, 0.25f, flt);
    h.clearPending = 1;
    h.clear = 0;
  }
}

bool shape_exists(const WallHunter& h, World& w) { return h.shape >> 24 && w.shapeLive(h.shape); }

// 0x144eba0(a, (0, 1, 0))
bool off_vertical(const Vec3& a) {
  const sf d = (sf(a.y) * sf(1.0f) + sf(a.x) * sf(0.0f)) + sf(a.z) * sf(0.0f);
  const sf limit = sf(0.0f) <= d ? sf(0.75f) : sf(0.85f);
  return limit > fabs_bits(d);
}

// 0x3127690: zero at the smallest |component| k, then out[k+1] = v[k+2], out[k+2] = -v[k+1] (indices mod 3).
Vec3 perpendicular(const Vec3& v) {
  const float a[3] = {v.x, v.y, v.z};
  const sf ax = fabs_bits(sf(v.x)), ay = fabs_bits(sf(v.y)), az = fabs_bits(sf(v.z));
  int k;
  if (ax > ay)
    k = az >= ay ? 1 : 2;
  else
    k = az >= ax ? 0 : 2;
  float o[3];
  o[k] = 0.0f;
  o[(k + 1) % 3] = a[(k + 2) % 3];
  o[(k + 2) % 3] = float(-sf(a[(k + 1) % 3]));
  return {o[0], o[1], o[2]};
}
}  // namespace

void issue_shape(WallHunter& h, World& w) {
  h.shapeIssued = 1;
  if (!h.shapeOn || !shape_exists(h, w) || !off_vertical(h.crawlNormal)) return;
  const Filter flt = {3, 0x200, 1, 0};
  const Vec3& n = h.crawlNormal;
  sf ux = -sf(n.z), uz = n.x;
  const sf m = fmax_sse(fabs_bits(ux), fmax_sse(fabs_bits(sf(n.x)), sf(0.0f)));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf a = inv * n.x, b = ux * inv;
    const sf r = sf(1.0f) / sqrt_ss(b * b + a * a);
    uz = a * r, ux = b * r;
  }
  const sf c75 = 0.75f, rad = h.shapeRadius;
  const Vec3 s = {float((rad * n.x + h.crawlPoint.x) - ux * c75), float(rad * n.y + h.crawlPoint.y),
                  float((rad * n.z + h.crawlPoint.z) - uz * c75)};
  const Mat3 b = BasisFromDirY(n, perpendicular(n));
  Mat4 xf;
  for (int i = 0; i < 3; i++) xf.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
  xf.r[3] = {s.x, s.y, s.z, 1.0f};
  const sf step = (c75 * sf(2.0f)) * sf(0.25f);
  const sf stepZ = uz * step, stepX = ux * step;
  const sf side = c75 - sf(0.02f);
  for (int k = 0; k < 5; k++) {
    Vec4& p = xf.r[3];
    h.castPoint[k] = {p.x, p.y, p.z};
    h.shapeCast[k] = w.shapeCast(h.shape, xf, flt);
    for (int j = 0; j < 2; j++) {
      const sf r = h.shapeRadius, nx = n.x, ny = n.y, nz = n.z;
      const sf bx = sf(p.x) - nx * r, by = sf(p.y) - ny * r, bz = sf(p.z) - nz * r;
      const sf ox = j ? bx + ux * side : bx - ux * side, oz = j ? bz + uz * side : bz - uz * side;
      const sf sx = ox + nx * sf(0.25f), sy = by + ny * sf(0.25f), sz = oz + nz * sf(0.25f);
      FanRay& ray = h.shapeRay[2 * k + j];
      ray.hit = 0;
      ray.start = {float(sx), float(sy), float(sz)};
      ray.end = {float(sx - nx * sf(0.5f)), float(sy - ny * sf(0.5f)), float(sz - nz * sf(0.5f))};
      ray.handle = w.ray(ray.start, ray.end, flt, 0);
    }
    p = {float(sf(p.x) + stepX), float(sf(0.0f) + sf(p.y)), float(sf(p.z) + stepZ), 1.0f};
  }
}

void collect_fans(WallHunter& h, World& w) {
  if (!h.fansPending) return;
  const float limit = h.crawl ? 0.2f : 0.0f;
  h.fansPending = 0;
  for (Fan& f : h.fan) collect_fan(f, w, limit);
}

void collect_clear(WallHunter& h, World& w) {
  if (!h.crawl) {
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

void collect_shape(WallHunter& h, World& w) {
  if (!h.shapeIssued) return;
  h.shapeHits = 0;
  h.shapeIssued = 0;
  for (FanRay& r : h.shapeRay) collect_fan_ray(r, w);
  const sf nx = h.crawlNormal.x, ny = h.crawlNormal.y, nz = h.crawlNormal.z;
  const auto facing = [&](const FanRay& r) {
    return r.hit && r.flag9 && (ny * r.flat.y + nx * r.flat.x) + nz * r.flat.z > sf(0.8f);
  };
  bool pair[5];
  for (int k = 0; k < 5; k++) pair[k] = facing(h.shapeRay[2 * k]) && facing(h.shapeRay[2 * k + 1]);
  for (int k = 0; k < 5; k++) {
    if (w.live(h.shapeCast[k]) && !w.result(h.shapeCast[k]) && pair[k]) h.shapeHit[h.shapeHits++] = h.castPoint[k];
    h.shapeCast[k] = kNoProbe;
  }
}

bool side_ok(const WallHunter& h, const Vec3& q) {
  if (h.crawl || !h.sideDone) return true;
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
    if (!(sf(s.dist) >= sf(r.along))) return true;
    if (!(sf(8.0f) >= sf(r.dist))) return false;
    if ((dx * r.flat.x + dy * r.flat.y) + dz * r.flat.z > sf(0.5f) && !(sf(r.along) >= sf(5.0f))) return false;
  }
  return true;
}

void update_inputs(WallHunter& h, World& w, const HunterInput& in) {
  h.platform = in.platform;
  h.frame = h.useOverride ? h.frameOverride : in.actor;
  h.anim = in.hasAnim ? in.anim : h.frame;
  const Vec3& o = h.wantedOverride;
  const auto nonzero = [](float x) { return x < 0.0f || x > 0.0f; };
  if (h.useDir)
    h.wanted = h.dirOverride;
  else if (nonzero(o.x) || nonzero(o.y) || nonzero(o.z))
    h.wanted = o;
  else
    h.wanted = in.stickMag >= 0.0001f ? in.stick : row(h.frame, 2);
  h.vel = in.vel;
  h.vel1 = in.vel1;

  const sf x = h.vel1.x, z = h.vel1.z;
  const sf ax = fabs_bits(x), az = fabs_bits(z);
  const sf m = fmax_sse(az, ax);
  const sf inv = sf(1.0f) / m;
  const sf zs = z * inv, xs = x * inv;
  const sf len = sqrt_ss(zs * zs + xs * xs) * m;
  const sf speed = sf(0.0f) < m ? len : sf(0.0f);
  if (!(speed >= sf(0.001f))) {
    h.velDir = h.wanted;
  } else {
    sf vx = x, vz = z;
    const sf m2 = fmax_sse(fmax_sse(az, sf(0.0f)), ax);
    if (m2 > sf(0.0f)) {
      const sf i2 = sf(1.0f) / m2;
      const sf z2 = i2 * z, x2 = i2 * x;
      const sf r = sf(1.0f) / sqrt_ss(z2 * z2 + x2 * x2);
      vx = r * x2, vz = r * z2;
    }
    h.velDir = {float(vx), 0.0f, float(vz)};
  }
  h.tracker104 = in.tracker104;
  h.tracker110 = in.tracker110;

  // 0xf61050
  h.crawl = in.state4000;
  h.state10000 = in.state10000;
  h.state4 = in.state4;
  h.state40000 = in.state40000;
  h.fallReact = h.state4 && in.fallReact;
  if (in.ventTransitionWall || in.zipToVent) h.crawl = 0;
  if (!h.crawl) h.crawl = in.wallCrawlEnter;
  h.on = 1;

  h.x24d0 = in.x24d0;
  h.x24d1 = in.x24d1;
  const bool standing = in.moveMode == 0;
  const bool far = h.fan7Standing && standing;
  h.fan7.range = far ? 15.0f : 0.0f;
  h.fan7On = (h.fan7Standing || !standing) && in.groundValid && (far ? 15.0f : 4.0f) >= in.groundHeight &&
             (in.groundFlags & 0x280);
  h.sideOn = in.tracker76f >> 5 & 1;
  AttachHit c{h.crawlPoint, h.crawlNormal, h.crawlEntity};
  h.shapeOn = crawl_surface_test(h, w, c, row(in.actor, 1), in.moveMode, false, 2.0f);
  h.crawlPoint = c.point, h.crawlNormal = c.normal, h.crawlEntity = c.entity;
}

void collect_frame(WallHunter& h, World& w, const HunterInput& in) {
  if (!shape_exists(h, w) && in.hasShapeConfig) {
    h.shapeRadius = in.shapeConfig;
    h.shape = w.createShape({0.75f, float(sf(0.8f) - sf(in.shapeConfig)), 0.75f});
  }
  collect_fans(h, w);
  collect_clear(h, w);
  if (h.fan7Pending) {
    h.fan7Pending = 0;
    h.fan7Done = 1;
    collect_fan(h.fan7, w, 0.0f);
  } else {
    h.fan7Done = 0;
  }
  collect_side(h, w);
  collect_shape(h, w);
  if (h.useDir) {
    const Vec3 fwd = row(in.actor, 2), up = {0.0f, 1.0f, 0.0f};
    h.dirOverride = Rotate(fwd, AxisAngle(up, float(sf(h.dirAngle) * kDeg)));
    const Vec3 d = Rotate(fwd, AxisAngle(up, float(sf(h.dir2Angle) * kDeg)));
    const sf s = h.dir2Scale;
    h.dir2 = {float(s * d.x), float(s * d.y), float(s * d.z)};
  }
  update_inputs(h, w, in);
  nearest_crawl_cylinder(h, w);
}

void nearest_crawl_cylinder(WallHunter& h, World& w) {
  h.nearCylinder = 0;
  Vec3 p = row(h.frame, 3);
  sf ux = h.frame.r[1].x, uy = h.frame.r[1].y, uz = h.frame.r[1].z;
  if (h.state40000) {
    p.y = float(sf(p.y) + sf(2.0f));
    ux = -0.0f, uy = -1.0f, uz = -0.0f;
  }
  std::vector<CrawlCylinder> cyl;
  w.crawlCylinders(p, cyl);
  const auto or_zero = [](sf m, sf len) { return sf(0.0f) < m ? len : sf(0.0f); };
  sf best = msm2::detail::F(0x7149f2ca);  // 1e30
  for (const CrawlCylinder& c : cyl) {
    const Vec3& t = c.dir;
    const Vec3* R = c.rows.r;
    const sf Dx = (sf(t.x) * R[0].x + sf(t.y) * R[1].x) + sf(t.z) * R[2].x;
    const sf Dy = (sf(t.y) * R[1].y + sf(t.x) * R[0].y) + sf(t.z) * R[2].y;
    const sf Dz = (sf(t.y) * R[1].z + sf(t.x) * R[0].z) + sf(t.z) * R[2].z;
    const sf dx = sf(p.x) - c.closest.x, dy = sf(p.y) - c.closest.y, dz = sf(p.z) - c.closest.z;
    const sf k = (Dy * dy + Dx * dx) + Dz * dz;
    const sf kx = k * Dx, ky = k * Dy, kz = k * Dz;
    const sf qx = dx - kx, qy = dy - ky, qz = dz - kz;

    const sf md = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
    const sf xs = dx / md, ys = dy / md, zs = dz / md;
    const sf s = sqrt_ss((ys * ys + xs * xs) + zs * zs);
    const sf dist = or_zero(md, s * md);
    const sf mq = fmax_sse(fmax_sse(fabs_bits(qz), fabs_bits(qy)), fabs_bits(qx));
    const sf iq = sf(1.0f) / mq;
    const sf qx1 = iq * qx, qy1 = iq * qy, qz1 = iq * qz;
    const sf lenQ = or_zero(mq, sqrt_ss((qy1 * qy1 + qx1 * qx1) + qz1 * qz1) * mq);
    const sf mk = fmax_sse(fmax_sse(fabs_bits(ky), fabs_bits(kz)), fabs_bits(kx));
    const sf ik = sf(1.0f) / mk;
    const sf kx1 = kx * ik, ky1 = ky * ik, kz1 = ik * kz;
    const sf lenK = or_zero(mk, sqrt_ss((ky1 * ky1 + kx1 * kx1) + kz1 * kz1) * mk);

    sf vx = dx, vy = dy, vz = dz;
    if (md > sf(0.0f)) {
      const sf r = sf(1.0f) / s;
      vx = r * xs, vy = r * ys, vz = r * zs;
    }
    const sf up = (uy * vy + ux * vx) + uz * vz;
    bool near, facing = true;
    if (c.flags & 0x40) {
      near = sf(c.radius) > lenQ;
      facing = (c.flags & 2 ? -up : up) > sf(0.5f);
    } else {
      const sf a = (uy * qy + ux * qx) + uz * qz;
      const sf ax = ux * a, ay = uy * a, az = uz * a;
      const sf wx = qx - ax, wy = qy - ay, wz = qz - az;
      const sf mw = fmax_sse(fmax_sse(fabs_bits(wz), fabs_bits(wy)), fabs_bits(wx));
      const sf iw = sf(1.0f) / mw;
      const sf wx1 = iw * wx, wy1 = iw * wy, wz1 = iw * wz;
      const sf lenW = or_zero(mw, sqrt_ss((wy1 * wy1 + wx1 * wx1) + wz1 * wz1) * mw);
      const sf ma = fmax_sse(fmax_sse(fabs_bits(ay), fabs_bits(az)), fabs_bits(ax));
      const sf ia = sf(1.0f) / ma;
      const sf ax1 = ax * ia, ay1 = ay * ia, az1 = az * ia;
      const sf lenA = or_zero(ma, sqrt_ss((ay1 * ay1 + ax1 * ax1) + az1 * az1) * ma);
      near = !(lenW >= sf(c.radius)) && !(lenA >= sf(0.3f));
    }
    if (near && !(lenK >= sf(0.2f)) && facing && !(dist >= best)) {
      best = dist;
      h.nearCylinder = c.key;
    }
  }
}

void issue_fans(WallHunter& h, World& w, const HunterPose& pose) {
  h.fansPending = 1;
  if (h.crawl) {
    issue_crawl_fan(h, w, pose);
    return;
  }
  const Vec3 pos = row(h.frame, 3);
  const Filter flt = fan_filter(h);
  if (h.state4 && !h.fallReact) {
    const Vec3& t = h.tracker104;
    const Vec3 o = {float(sf(t.x) + pos.x), float(sf(t.y) + pos.y), float(sf(t.z) + pos.z)};
    issue_fan(h.fan[0], w, {-t.x, -t.y, -t.z}, o, flt, false, false);
    return;
  }
  const Vec3 fwd = row(h.frame, 2), right = row(h.frame, 0);
  const Vec3 sum = norm_sum(fwd, right, false), diff = norm_sum(fwd, right, true);
  const Vec3 o = w.platformPoint(h.platform, pos);
  const bool single = pose.narrow;
  issue_fan(h.fan[0], w, fwd, o, flt, false, single);
  issue_fan(h.fan[1], w, right, o, flt, false, single);
  issue_fan(h.fan[2], w, {-right.x, -right.y, -right.z}, o, flt, false, single);
  issue_fan(h.fan[3], w, sum, o, flt, false, single);
  issue_fan(h.fan[4], w, diff, o, flt, false, single);
  issue_fan(h.fan[5], w, h.wanted, o, flt, false, single);
  issue_fan(h.fan[6], w, h.velDir, o, flt, false, single);
}

void issue_side(WallHunter& h, World& w) {
  h.sideDone = 0;
  const sf vz = h.vel.z, vx = h.vel.x;
  const sf az = fabs_bits(vz), ax = fabs_bits(vx);
  const sf m = fmax_sse(ax, az);
  const sf zs = vz / m, xs = vx / m;
  const sf len = sqrt_ss(xs * xs + zs * zs) * m;
  const sf speed = sf(0.0f) < m ? len : sf(0.0f);
  if (!h.sideOn || !(speed >= sf(2.0f))) return;

  sf dx = vx, dz = vz;
  const sf m2 = fmax_sse(ax, fmax_sse(az, sf(0.0f)));
  if (m2 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m2;
    const sf z = inv * vz, x = inv * vx;
    const sf r = sf(1.0f) / sqrt_ss(x * x + z * z);
    dz = r * z, dx = r * x;
  }
  sf px = dz, pz = -dx;
  const sf m3 = fmax_sse(fabs_bits(dz), fmax_sse(fabs_bits(pz), sf(0.0f)));
  if (m3 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m3;
    const sf a = inv * pz, b = inv * dz;
    const sf r = sf(1.0f) / sqrt_ss(b * b + a * a);
    pz = r * a, px = r * b;
  }
  const Vec3 pos = row(h.frame, 3);
  const sf ox = pos.x, oz = pos.z, oy = sf(pos.y) + sf(1.25f), dy = 0.0f;
  const Filter flt = {3, 0, 1, h.exclude};
  const sf eight = 8.0f;
  h.side.hit = 0;
  h.side.start = {pos.x, float(oy), pos.z};
  h.side.end = {float(dx * eight + ox), float(dy * eight + oy), float(dz * eight + oz)};
  h.side.handle = w.ray(h.side.start, h.side.end, flt, 0);
  const sf sz8 = pz * eight, sx8 = px * eight;
  for (uint32_t i = 1; i <= 4; i++) {
    const sf d = sf(float(i)) + sf(float(i));
    FanRay& a = h.sideA[i - 1];
    FanRay& b = h.sideB[i - 1];
    a.along = float(d);
    b.along = float(d);
    const sf sz = oz + dz * d, y = oy + dy * d, sx = dx * d + ox;
    a.hit = 0;
    a.start = {float(sx), float(y), float(sz)};
    a.end = {float(sx8 + sx), float(y), float(sz8 + sz)};
    a.handle = w.ray(a.start, a.end, flt, 0);
    b.hit = 0;
    b.start = a.start;
    b.end = {float(sx - sx8), float(y), float(sz - sz8)};
    b.handle = w.ray(b.start, b.end, flt, 0);
  }
  h.sidePending = 1;
}

void issue_frame(WallHunter& h, World& w, const HunterPose& pose) {
  if (!h.on) {
    h.sideDone = 0;
    return;
  }
  issue_fans(h, w, pose);
  if (!h.crawl && (!h.state4 || h.fallReact))
    issue_side(h, w);
  else
    h.sideDone = 0;
  h.shapeHits = 0;
  if (!h.crawl) issue_shape(h, w);
  if (h.fan7On) {
    h.fan7Pending = 1;
    const Vec3 o = w.platformPoint(h.platform, row(h.frame, 3));
    issue_fan(h.fan7, w, row(h.frame, 1), o, fan_filter(h), false, false);
  }
}

bool attach_test(WallHunter& h, World& w, AttachHit& out, const Vec3& dir, const Vec3& vel, float range, bool force) {
  collect_fans(h, w);
  collect_clear(h, w);
  collect_side(h, w);
  if (h.crawl && !h.clear) return false;
  const sf lift = h.crawl ? 0.0f : 1.01f;
  const Vec3 a = h.useOverride ? row(h.frameOverride, 3) : w.actorPosition();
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
  if (!force && (F.y * dir.y + F.x * dir.x) + F.z * dir.z > sf(0.9f) && !h.crawl && !h.state4 &&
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

void init_hunter(WallHunter& h) {
  for (Fan& f : h.fan) {
    for (FanRay& r : f.ray) no_request(r);
    f.entity = 0;
  }
  for (FanRay& r : h.fan7.ray) no_request(r);
  h.fan7.entity = 0;
  no_request(h.side);
  for (FanRay& r : h.sideA) no_request(r);
  for (FanRay& r : h.sideB) no_request(r);
  for (FanRay& r : h.shapeRay) no_request(r);
  for (uint32_t& c : h.shapeCast) c = kNoProbe;
  h.clearHandle[0] = h.clearHandle[1] = kNoProbe;
  h.platform = h.exclude = h.shape = 0;
  h.nearCylinder = 0;
  h.crawlEntity = 0;
}

void activate_hunter(WallHunter& h) {
  h.fansPending = 0;
  h.sidePending = h.sideDone = 0;
  h.fan7Pending = h.fan7Done = 0;
  h.sideOn = h.x24d0 = h.x24d1 = 0;
  h.shapeOn = 0;
  h.fallReact = h.fan7Standing = 0;
  std::memset(h.fan, 0, sizeof h.fan);
  std::memset(&h.fan7, 0, sizeof h.fan7);
  std::memset(&h.side, 0, sizeof h.side);
  std::memset(h.sideA, 0, sizeof h.sideA);
  std::memset(h.sideB, 0, sizeof h.sideB);
  std::memset(h.shapeRay, 0, offsetof(WallHunter, clearHandle) - offsetof(WallHunter, shapeRay));
  h.clearHandle[0] = h.clearHandle[1] = 0;
  h.clearPending = h.clear = 0;
  h.useOverride = 0;
  h.useDir = h.crawl = 0;
  for (Fan& f : h.fan) f.sweepsOnly = 1;
  h.dir2Angle = h.dir2Scale = h.dirAngle = 0.0f;
  h.shape = 0;
  h.shapeRadius = 0.0f;
  h.dirOverride = {0.0f, 0.0f, 1.0f};
  h.dir2 = {0.0f, 0.0f, 1.0f};
  h.wantedOverride = {0.0f, 0.0f, 0.0f};
  h.nearCylinder = 0;
}

bool hunter_dir(const WallHunter& h, Vec3& out) {
  if (!h.useDir) return false;
  out = h.dirOverride;
  return true;
}

bool hunter_dir2(const WallHunter& h, Vec3& out) {
  if (!h.useDir) return false;
  out = h.dir2;
  return true;
}

float hunter_clearance(const WallHunter& h, const Vec3& dir) {
  float best = -1e30f, out = 1e30f;
  for (const Fan& f : h.fan) {
    const sf d = (sf(dir.y) * f.dir.y + sf(dir.x) * f.dir.x) + sf(dir.z) * f.dir.z;
    if (float(d) > best) best = float(d), out = f.minDist;
  }
  return out;
}

bool crawl_attach_test(const WallHunter& h, World& w, Vec3& point, uint32_t& entity, const Vec3& origin,
                       const Vec3& dir, float range) {
  const sf ox = origin.x, oy = origin.y, oz = origin.z, dx = dir.x, dy = dir.y, dz = dir.z;
  const Vec3 from = {float(ox - dx * sf(0.2f)), float(oy - dy * sf(0.2f)), float(oz - dz * sf(0.2f))};
  const Vec3 to = {float(sf(range) * dx + ox), float(sf(range) * dy + oy), float(sf(range) * dz + oz)};
  HitList* r = w.sweepNow(from, to, 0.25f, {3, 0x200, 1, h.exclude});
  if (!r || !(r->hits[0].flags & 0x200)) return false;
  entity = w.entityKey(r->hits[0].entity);
  point = r->hits[0].pos;
  return true;
}

namespace {
// Distance of q from the line through c along u (0 when on it).
sf off_axis(const Vec3& q, const detail::V3s& c, const detail::V3s& u) {
  const sf dx = sf(q.x) - c.x, dy = sf(q.y) - c.y, dz = sf(q.z) - c.z;
  const sf t = (dx * u.x + dy * u.y) + dz * u.z;
  const sf px = dx - u.x * t, py = dy - u.y * t, pz = dz - u.z * t;
  const sf m = fmax_sse(fmax_sse(fabs_bits(pz), fabs_bits(py)), fabs_bits(px));
  const sf inv = sf(1.0f) / m;
  const sf x = px * inv, y = py * inv, z = pz * inv;
  return sf(0.0f) < m ? sqrt_ss((y * y + x * x) + z * z) * m : sf(0.0f);
}
}  // namespace

bool fan7_crawl_test(const WallHunter& h, World& w, AttachHit& out, float range, uint8_t moveMode) {
  if (!h.fan7Done || (!h.fan7Standing && moveMode == 0) || !h.fan7.okB || !(sf(range) > sf(h.fan7.dist)))
    return false;
  const Vec3 p = h.useOverride ? row(h.frameOverride, 3) : w.actorPosition();
  const Vec3 o = {p.x, float(sf(p.y) + sf(1.0f)), p.z};
  const float reach = float(fmax_sse(sf(range) + sf(0.25f), sf(5.0f)));
  if (!crawl_attach_test(h, w, out.point, out.entity, o, h.fan7.dir, reach)) return false;
  out.normal = h.fan7.normal2;
  return true;
}

bool crawl_surface_test(WallHunter& h, World& w, AttachHit& out, const Vec3& actorUp, uint8_t moveMode,
                        bool needShape, float range) {
  collect_fans(h, w);
  collect_clear(h, w);
  if (h.fan7Pending) {
    h.fan7Pending = 0;
    h.fan7Done = 1;
    collect_fan(h.fan7, w, 0.0f);
  } else {
    h.fan7Done = 0;
  }
  collect_side(h, w);
  collect_shape(h, w);
  if (needShape && !h.shapeHits) return false;
  const detail::V3s u = detail::S(h.useOverride ? row(h.frameOverride, 1) : actorUp);
  const Vec3 p = h.useOverride ? row(h.frameOverride, 3) : w.actorPosition();
  const detail::V3s c = {u.x + p.x, u.y + p.y, u.z + p.z};
  const Vec3 origin = detail::V3(c.x, c.y, c.z);
  const auto near = [&](const Vec3& q) { return !(off_axis(q, c, u) >= sf(range)); };
  const auto attach = [&](const Fan& f) {
    if (!crawl_attach_test(h, w, out.point, out.entity, origin, f.dir, 5.0f) || !near(out.point)) return false;
    out.normal = f.normal2;
    return true;
  };
  const Fan& wanted = h.fan[5];
  bool found = false;
  if (wanted.okB && near(wanted.point)) found = attach(wanted) || fan7_crawl_test(h, w, out, 2.0f, moveMode);
  for (int i = 0; i < 7 && !found; i++) {
    const Fan& f = h.fan[i];
    if (i == 5) continue;
    const sf dot = (sf(f.dir.y) * wanted.dir.y + sf(f.dir.x) * wanted.dir.x) + sf(wanted.dir.z) * f.dir.z;
    if (dot >= sf(0.1f) && f.okB && near(f.point)) found = attach(f);
  }
  if (!found && !fan7_crawl_test(h, w, out, 2.0f, moveMode)) return false;
  return near(out.point);
}

bool validate_crawl_point(const WallHunter& h, World& w, const Vec3& pos, const Vec3& off) {
  const sf bx = sf(pos.x) + off.x, by = sf(pos.y) + off.y, bz = sf(pos.z) + off.z;
  const sf ex = sf(off.x) + off.x, ey = sf(off.y) + off.y, ez = sf(off.z) + off.z;
  const sf ys[3] = {by, by + sf(0.47f), by - sf(0.47f)};
  for (const sf y : ys) {
    const Vec3 from = {float(bx), float(y), float(bz)};
    const Vec3 to = {float(bx - ex), float(y - ey), float(bz - ez)};
    HitList* r = w.sweepNow(from, to, 0.2f, {1, 0, 1, h.exclude});
    if (!r || !(r->hits[0].flags & 0x200)) return false;
  }
  return true;
}

}  // namespace msm2::wallprobe
