// Wall following 0x1425510 and the direction blend 0x3113950.
#include <cmath>

#include "msm2/wallrun.h"
#include "tse/simd.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

const WallRunProbeRecord& Rec(const WallRunProbe& p, int i) { return p.rec[i > 23 ? 23 : (i > 0 ? i : 0)]; }

sf WrapPi(sf a) { return a - sf(std::floor(float(a * sf(F(0x3e22f983)) + sf(0.5f)))) * sf(F(0x40c90fdb)); }

}  // namespace

Vec3 BlendDir(const Vec3& from, const Vec3& to, float c, float dt) {
  sf ang = AngleBetween(from, to);
  Vec3 out = to;
  if (ang > sf(0.0001f)) {
    Vec3 axis = Norm({float(sf(to.z) * sf(from.y) - sf(to.y) * sf(from.z)),
                      float(sf(to.x) * sf(from.z) - sf(to.z) * sf(from.x)),
                      float(sf(to.y) * sf(from.x) - sf(to.x) * sf(from.y))});
    sf t = WrapPi(WrapPi(ang) * (sf(1.0f) - sf(crt_expf(float(sf(c) * sf(dt))))));
    out = Rotate(from, AxisAngle(axis, float(t)));
  }
  return Norm(out);
}

void Follow(WallRunMove& d, const WallRunProbe& p, const WallRunConfig& c, float dt, WallRunWorld& w) {
  if (!(sf(w.TimeInState()) >= sf(0.0001f))) return;
  if (!p.valid || !(p.flags & 0x80)) {
    d.dist_check = 1;
    d.f22a = 0;
    d.w3bc = {0.0f, 0.0f, 0.0f};
    return;
  }
  d.dist_check = 0;
  sf off = c.fb0;
  sf dist = (((sf(d.point.y) - sf(p.point.y)) * sf(d.normal.y) + (sf(d.point.x) - sf(p.point.x)) * sf(d.normal.x)) +
             (sf(d.point.z) - sf(p.point.z)) * sf(d.normal.z)) -
            off;
  if (fabs_bits(sf(p.normal.y)) >= sf(0.7f) ||
      !((sf(d.normal.y) * sf(p.normal.y) + sf(d.normal.x) * sf(p.normal.x)) + sf(d.normal.z) * sf(p.normal.z) >=
        sf(0.7f))) {
    d.dist_check = 1;
  } else if (dist > sf(c.pull_start)) {
    d.f42c = 1;
    if (dist > sf(c.lost_dist)) d.dist_check = 1;
    sf th = -sf(c.lost_dist) - off;
    for (int i = 0; i < 6; ++i) {
      const WallRunProbeRecord& r = Rec(p, i);
      if (!r.hit || !(r.flags & 0x80) || th > sf(r.dist)) d.dist_check = 1;
    }
  } else if (d.f42c && !(dist >= sf(c.pull_stop))) {
    d.f42c = 0;
    d.pull_speed = 0.0f;
    d.f428 = 0.0f;
  }

  // Pull back to the wall: f428 = time to cover dist with (acc/2) t^2 + v t.
  if (d.f42c) {
    sf s = Ramp(d.speed, c.pull_speed_lo, c.pull_speed_hi);
    sf acc = (sf(c.pull_accel_hi) - sf(c.pull_accel_lo)) * s + sf(c.pull_accel_lo);
    sf t = dt;
    if (!(sf(0.03f) >= sf(d.nostick_time)) || d.released) t = t + t;
    sf base = (sf(c.pull_rate_hi) - sf(c.pull_rate_lo)) * s + sf(c.pull_rate_lo);
    sf v = fmax_sse(base, sf(d.pull_speed)) + t * acc;
    sf a = acc * sf(0.5f);
    d.pull_speed = float(v);
    sf nd = -dist;
    sf r0 = 0.0f, r1 = 0.0f;
    bool none = false;
    // ucomiss without a parity check: NaN compares equal to 0.
    if (!(a < sf(0.0f) || a > sf(0.0f))) {
      if (!(v < sf(0.0f) || v > sf(0.0f))) {
        none = true;
      } else {
        r0 = (sf(-1.0f) / v) * nd;
        r1 = r0;
      }
    } else {
      sf disc = v * v - (a * sf(4.0f)) * nd;
      if (!(disc >= sf(0.0f))) {
        none = true;
      } else if (disc == sf(0.0f)) {
        r0 = (v * sf(-0.5f)) / a;
        r1 = r0;
      } else {
        sf q = sqrt_ss(fmax_sse(disc, sf(0.0f)));
        sf h = !(v >= sf(0.0f)) ? (v - q) * sf(-0.5f) : v * sf(-0.5f) - q * sf(0.5f);
        r1 = h / a;
        r0 = nd / h;
      }
    }
    if (none) d.f428 = F(0x7f7fffff);
    else if (r1 >= sf(0.0f) || r0 >= sf(0.0f)) d.f428 = float(fmax_sse(fmax_sse(r0, r1), sf(0.0f)));
    else d.f428 = 0.0f;
  }
  if (d.dist_check) {
    d.f22a = 0;
    d.w3bc = {0.0f, 0.0f, 0.0f};
    return;
  }

  const Vec3 pp = p.point, pn = p.normal;
  Vec3 hn = Norm({pn.x, 0.0f, pn.z});
  Vec3 pos = w.Position();
  sf cur = (((sf(pos.y) - sf(d.disp.y)) - sf(pp.y)) * sf(hn.y) + ((sf(pos.x) - sf(d.disp.x)) - sf(pp.x)) * sf(hn.x)) +
           ((sf(pos.z) - sf(d.disp.z)) - sf(pp.z)) * sf(hn.z);
  sf range = p.range;
  sf step = F(0x3ea8f5c3);
  sf s2 = Ramp(d.speed, 10.0f, 20.0f);
  int n = simd::cvttss_si32(simd::set_ss(float((s2 + s2) + sf(3.0f))));

  // Target normal: the last two local normals in world space, the followed normal and the probe normal.
  sf sx = sf(d.l380.x) + sf(d.l38c.x), sy = sf(d.l380.y) + sf(d.l38c.y), sz = sf(d.l38c.z) + sf(d.l380.z);
  const Mat4& m = d.to_world;
  Vec3 tn = Norm({float((((sy * sf(m.r[1].x) + sx * sf(m.r[0].x)) + sz * sf(m.r[2].x)) + sf(d.w374.x)) + sf(pn.x)),
                  float((((sx * sf(m.r[0].y) + sy * sf(m.r[1].y)) + sz * sf(m.r[2].y)) + sf(d.w374.y)) + sf(pn.y)),
                  float((((sx * sf(m.r[0].z) + sy * sf(m.r[1].z)) + sz * sf(m.r[2].z)) + sf(d.w374.z)) + sf(pn.z))});
  sf ang = AngleBetween({0.0f, 1.0f, 0.0f}, tn);
  sf slope = sf(tn.y) > sf(0.0001f) ? sf(0.5f) / sf(crt_tanf(float(ang))) : sf(0.0f);
  off = off - fmin_sse(off * sf(0.75f), slope);

  // Probe samples along the wall: weighted normal (halving weights) and distance (max of the first n-1, the
  // rest averaged with halving weights).
  sf ax = pn.x, ay = pn.y, az = pn.z;
  sf wm = 0.5f, wt = 0.5f, sum = 0.0f, wsum = 1.0f;
  if (n > 0) {
    sf prev = 0.0f;
    for (int i = 0;;) {
      int k = i + 1;
      if (sf(float(k)) * step > range) break;
      const WallRunProbeRecord& r = Rec(p, i);
      if (!r.hit || !(r.flags & 0x80)) break;
      sf e = cur + sf(r.dist);
      if (!(e >= sf(-1.0f))) break;
      if (fabs_bits(e - prev) > sf(0.5f)) break;
      sf rx = r.normal.x, ry = r.normal.y, rz = r.normal.z;
      prev = e;
      if (!((rx * sf(pn.x) + ry * sf(pn.y)) + rz * sf(pn.z) >= sf(0.5f))) break;
      if (!((rx * sf(pn.x) + ry * sf(pn.y)) + rz * sf(pn.z) >= sf(0.7f))) break;
      ax = ax + rx * wm;
      ay = ay + ry * wm;
      az = rz * wm + az;
      wm = wm * sf(0.5f);
      if (i < n - 1) {
        sum = fmax_sse(e, sum);
      } else {
        sum = sum + e * wt;
        wsum = wt + wsum;
        wt = wt * sf(0.5f);
      }
      i = k;
      if (!(k < n)) break;
    }
  }
  Vec3 dir = Norm_MaxYZX({float(ax), float(ay), float(az)});

  // Wall distance: spring toward off + the sample average, or the pull at pull_speed.
  sf avg = sum / wsum;
  bool near = off > cur;
  sf sc = Sat((sf(d.speed) - sf(30.0f)) * sf(F(0x3d888889))) * sf(F(0x3eb33334)) + sf(1.0f);
  sf c1a = (near ? sf(-8.0f) : sf(-6.0f)) * sc;
  sf c1b = (near ? sf(-24.0f) : sf(-16.0f)) * sc;
  sf c2 = (near ? sf(-10.0f) : sf(-8.0f)) / sc;
  sf u = Sat((fabs_bits(off - cur) - sf(0.25f)) * sf(F(0x401c18f9)));
  sf lo = off;
  sf res;
  if (!d.f42c) {
    sf rate = (u * sf(22.0f) + sf(8.0f)) * sc;
    lo = off + avg;
    res = SpringStep(float(cur), float(lo), &d.dist_vel, float((c1b - c1a) * u + c1a), float(c2), float(rate), dt);
  } else {
    res = cur - fmin_sse(sf(dt) * sf(d.pull_speed), cur - off);
  }
  if (sf(tn.y) > sf(0.0001f) && res > lo) res = fmax_sse(res - (sf(dt) * sf(d.speed)) / sf(crt_tanf(float(ang))), lo);

  d.l38c = d.l380;
  d.l380 = d.l368;
  d.l3a4 = d.l398;
  d.l398 = d.l_normal;

  // Turn the followed normal toward dir by at most (45..180 deg/s)*dt.
  sf deg = sf(AngleBetween(pn, dir)) * sf(57.295776f);
  sf lim = (Sat((deg - sf(10.0f)) * sf(F(0x3d888889))) * sf(135.0f) + sf(45.0f)) * sf(dt);
  if (deg >= lim) {
    Vec3 q = SlerpDir(pn, dir, 0.5f);
    const Vec3 v = d.w374;
    Vec3 axis = Norm({float(sf(v.y) * sf(q.z) - sf(v.z) * sf(q.y)), float(sf(v.z) * sf(q.x) - sf(q.z) * sf(v.x)),
                      float(sf(q.y) * sf(v.x) - sf(v.y) * sf(q.x))});
    sf a2 = sf(AngleBetween(v, q)) * sf(57.295776f);
    d.w374 = Rotate(v, AxisAngle(axis, float(fmin_sse(a2, lim) * sf(F(0x3c8efa35)))));
  } else {
    d.w374 = dir;
  }
  d.normal = Norm({d.w374.x, 0.0f, d.w374.z});
  d.w344 = pp;
  d.point = {float(res * sf(d.normal.x) + sf(pp.x)), float(res * sf(d.normal.y) + sf(pp.y)),
             float(res * sf(d.normal.z) + sf(pp.z))};
  d.w3d4 = d.point;
  d.w3ec = d.normal;
  d.f21c = p.f11ec;
  d.dist_check = 0;

  // Velocity direction: blend toward its projection on the wall plane.
  const Vec3 v = d.vel_dir, nn = d.normal;
  sf dp = (sf(nn.y) * sf(v.y) + sf(nn.x) * sf(v.x)) + sf(nn.z) * sf(v.z);
  Vec3 t = Norm({float(sf(v.x) - dp * sf(nn.x)), float(sf(v.y) - sf(nn.y) * dp), float(sf(v.z) - sf(nn.z) * dp)});
  d.vel_dir = BlendDir(v, t, -8.0f, dt);
  w.WallInfo(d.normal, d.vel_dir, dir);

  d.f22a = p.f11fd && p.f11fe;
  if (d.f300) {
    bool ok = true;
    for (int i = 0; i < 24; ++i) {
      const WallRunProbeRecord& r = Rec(p, i);
      if (!r.hit || !(r.flags & 0x80) || sf(-5.0f) > sf(r.dist)) ok = false;
    }
    if (ok) d.f2fc = 0.0f;
  }
  d.w3bc = {0.0f, 0.0f, 0.0f};
}

}  // namespace msm2::wallrun
