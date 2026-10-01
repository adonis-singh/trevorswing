// HeroTransitionManager vf88 0x1111680 TransitionJump, with 0x1136720 (jump-off data blend), 0x1136d10 (jump
// direction) and 0xf3b8b0 (platform carry) inlined.
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/wallrun_jump.h"

namespace msm2::wallrun {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }
constexpr sf k0 = 0.0f, k1 = 1.0f;

Vec3 V(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }

// vucomiss + jne chain: equal or unordered.
bool UEq(sf a, sf b) { return !(a < b) && !(a > b); }

sf Lerp(sf lo, sf hi, sf t) { return (hi - lo) * t + lo; }

}  // namespace

Vec3 WallJumpDirection(const WallJumpConfig& cfg, const Vec3& vel_dir, const Vec3& n, const Vec3& stick,
                       const Vec3& cam) {
  const sf vx = vel_dir.x, vz = vel_dir.z;
  const sf d = sf(vz) * n.z + sf(vx) * n.x;
  sf sx = vx - d * n.x, sy = -(d * n.y), sz = vz - d * n.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(sz), fabs_bits(sy)), fabs_bits(sx));
  if (m > k0) {
    const sf i = k1 / m;
    const sf y = sy * i, z = sz * i, x = sx * i;
    const sf k = k1 / sqrt_ss((y * y + x * x) + z * z);
    sx = k * x, sy = k * y, sz = k * z;
  }
  const Vec3 side = V(sx, sy, sz);

  sf hx = cam.x, hz = cam.z;
  const sf m2 = fmax_sse(fmax_sse(fabs_bits(hz), k0), fabs_bits(hx));
  if (m2 > k0) {
    const sf i = k1 / m2;
    const sf x = i * hx, z = i * hz;
    const sf k = k1 / sqrt_ss(z * z + x * x);
    hx = k * x, hz = k * z;
  }
  const Vec3 h = V(hx, k0, hz);

  Vec3 p = stick;
  const bool zero = (UEq(sx, k0) && UEq(sy, k0) && UEq(sz, k0)) || (UEq(hx, k0) && UEq(hz, k0));
  if (!zero) {
    const sf ang = sf(AngleBetween(side, h)) * F(0x42652ee0);
    if (ang > F(0x3c23d70a)) {
      const sf c = (k0 * n.y + hx * n.x) + hz * n.z;
      if (!(c >= k0)) {
        const sf w = fmin_sse(fmax_sse((ang - F(0x41400000)) * F(0x3d638e39), k0), k1);
        const sf ax = k0 * sz - hz * sy, ay = hz * sx - hx * sz, az = hx * sy - k0 * sx;
        Vec3 axis = V(ax, ay, az);
        const sf ma = fmax_sse(fmax_sse(fabs_bits(az), fabs_bits(ay)), fabs_bits(ax));
        if (ma > k0) {
          const sf i = k1 / ma;
          const sf y = i * ay, z = i * az, x = i * ax;
          const sf k = k1 / sqrt_ss((y * y + x * x) + z * z);
          axis = V(k * x, k * y, k * z);
        }
        p = Rotate(stick, AxisAngle(axis, float(((k1 - w) * ang) * F(0x3c8efa35))));
      }
    }
  }

  const Mat3 b = BasisFromDir(side, {0.0f, 1.0f, 0.0f});
  const sf px = p.x, py = p.y, pz = p.z;
  const sf d0 = (py * b.r[0].y + px * b.r[0].x) + pz * b.r[0].z;
  const sf d2 = (py * b.r[2].y + px * b.r[2].x) + pz * b.r[2].z;
  const sf at = Atan2(float(d0), float(d2));
  const bool neg = !(sz * n.x - sx * n.z >= k0);
  const sf a = at * (neg ? F(0xc2652ee0) : F(0x42652ee0));
  sf r = cfg.turn_lo;
  if (!(a >= cfg.turn_cap)) r = Lerp(cfg.turn_lo, cfg.turn_max, Ramp(float(a), cfg.turn_lo, cfg.turn_hi));
  const sf deg = neg ? -r : r;
  return Rotate(side, AxisAngle({0.0f, 1.0f, 0.0f}, float(deg * F(0x3c8efa35))));
}

bool TransitionJump(const WallJumpTm& tm, const Vec3& vel_dir, const Vec3& normal, bool force, bool keep,
                    uint32_t type_id, WallJumpCalls& c) {
  if (tm.f7c0 >> 5 & 1) return false;
  if (!c.Pressed() && !force) return false;
  if (tm.f7ff & 0x20 && !force) return false;
  if (!(F(0x3f000000) >= vel_dir.y) && !force) {
    const sf dot = (sf(tm.stick.y) * normal.y + sf(tm.stick.x) * normal.x) + sf(tm.stick.z) * normal.z;
    if (!(dot >= F(0xbf000000))) return false;
    if (F(0x3ca3d70a) > tm.f7d4) return false;
  }
  const WallJumpConfig& cfg = c.Config();
  const Vec3 v = c.MoverVelocity();
  const sf vx = v.x, vy = v.y, vz = v.z;
  sf speed;
  {
    const sf m = fmax_sse(fabs_bits(vx), fmax_sse(fabs_bits(vz), fabs_bits(vy)));
    const sf i = k1 / m;
    const sf z = i * vz, y = i * vy, x = i * vx;
    const sf len = sqrt_ss((x * x + y * y) + z * z) * m;
    speed = k0 < m ? len : k0;
  }

  state::FallData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = type_id;
  d.size = 0x9c;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.f92 = 0x3e;
  d.trk97 = 0xff;
  d.f74 = 1.0f;
  d.type = 0x14;  // 0x12df2d0
  d.f30 = 0x25270fc4;

  sf wx = vx, wy = vy, wz = vz;
  const sf grav = c.HeroGravity();
  sf gravity;
  if (keep) {
    const sf t = Ramp(float(wy), cfg.vy_lo, cfg.vy_hi);
    const sf k = t * (sf(cfg.time_hi) - cfg.time_lo) + cfg.time_lo;
    gravity = fmax_sse(wy / k, sf(cfg.min_gravity));
    const sf m = fmax_sse(fabs_bits(wx), fabs_bits(wz));
    const sf i = k1 / m;
    const sf x = wx * i, z = wz * i;
    const sf hl = k0 < m ? sqrt_ss(z * z + x * x) * m : k0;
    const sf push = fmin_sse(hl * cfg.push_k, sf(cfg.push_max));
    wx = wx + push * normal.x, wy = wy + push * normal.y, wz = wz + push * normal.z;
  } else {
    // 0x1136720: the three rows blended by vel_dir.y.
    const sf y = vel_dir.y;
    const float *lo, *hi;
    sf t;
    if (!(y >= F(0x3f3504f3))) {
      lo = cfg.rows[0], hi = cfg.rows[1];
      t = Sat(y * F(0x3fb504f3));
    } else {
      lo = cfg.rows[1], hi = cfg.rows[2];
      t = Sat((y - F(0x3f3504f3)) * F(0x405a8279));
    }
    sf T[9];
    for (int j = 0; j < 9; ++j) T[j] = Lerp(lo[j], hi[j], t);

    const sf a = Ramp(float(speed), float(T[0]), float(T[1]));
    sf boost = (T[3] - T[2]) * (k1 - a) + T[2];
    const sf room = fmax_sse(T[4] - speed, k0);
    if (force) boost = boost * F(0x3e800000);
    speed = speed + fmin_sse(room, boost);
    const sf sum = (vx * vx + vy * vy) + vz * vz;
    const sf kk = speed / sqrt_ss(sum);
    const bool small = sum < F(0x26901d7d);
    wx = small ? speed : vx * kk;
    wz = small ? k0 : vz * kk;
    const sf b = Ramp(float(speed), float(T[0]), float(T[1]));
    wy = (small ? k0 : vy * kk) + Lerp(T[5], T[6], b);
    gravity = wy / Lerp(T[7], T[8], b);

    const Vec3 dir = WallJumpDirection(cfg, vel_dir, normal, tm.stick79c, tm.cam);
    Vec3 dd = tm.stick;
    if (F(0x3d4ccccd) > tm.f7d4) dd = F(0x3f733333) > vel_dir.y ? Norm({vel_dir.x, 0.0f, vel_dir.z}) : tm.f700;
    const sf e = sf(NegElev(vel_dir)) * F(0xc2652ee0);
    const sf s = Ramp(float(e), cfg.elev_lo, cfg.elev_hi);
    const Vec3 u = Norm(SlerpDir(dir, dd, float(s)));
    const sf ux = u.x, uy = u.y, uz = u.z;

    const sf yy = wy - wy;
    const sf m = fmax_sse(fmax_sse(fabs_bits(wz), fabs_bits(yy)), fabs_bits(wx));
    const sf i = k1 / m;
    const sf z = i * wz, y2 = i * yy, x = i * wx;
    const sf hlen = k0 < m ? sqrt_ss((x * x + y2 * y2) + z * z) * m : k0;
    const sf q = (ux * ux + uy * uy) + uz * uz;
    const sf k2 = hlen / sqrt_ss(q);
    const sf cc = fmax_sse((uy * normal.y + ux * normal.x) + uz * normal.z, k0);
    const sf sc = sf(Ramp(float(cc), F(0x3eae147b), 1.0f)) * (sf(cfg.into_k) - k1) + k1;
    const sf up = cfg.up_k;
    const bool small2 = q < F(0x26901d7d);
    wx = (small2 ? hlen : ux * k2) * sc + (ux * up) * s;
    wy = ((small2 ? k0 : uy * k2) * sc + wy) + (uy * up) * s;
    wz = (small2 ? k0 : uz * k2) * sc + (uz * up) * s;
  }

  const sf tis = c.TimeInState();
  bool fast = false;
  if (speed > F(0x41800000) && (!force || tis > F(0x3eb33333))) fast = !(tm.f7d0 >> 8 & 1);
  uint32_t anim = fast ? 0x0b978139u : 0xf9aa9ac0u;
  if (!(F(0x3f59999a) >= vel_dir.y)) anim = 0x7a76da3b;

  Vec3 hd = V(wx, k0, wz);
  {
    const sf m = fmax_sse(fmax_sse(k0, fabs_bits(wz)), fabs_bits(wx));
    if (m > k0) {
      const sf i = k1 / m;
      const sf x = i * wx, y = i * k0, z = i * wz;
      const sf k = k1 / sqrt_ss((y * y + x * x) + z * z);
      hd = V(k * x, k * y, k * z);
    }
  }
  sf hs;
  {
    const sf m = fmax_sse(fabs_bits(wz), fabs_bits(wx));
    const sf i = k1 / m;
    const sf x = wx * i, z = wz * i;
    hs = k0 < m ? sqrt_ss(z * z + x * x) * m : k0;
  }
  Vec3 carry{0.0f, 0.0f, 0.0f};
  Vec3 pv;
  if (c.PlatformVelocity(&pv)) {
    const sf dot = (sf(pv.y) * hd.y + sf(pv.x) * hd.x) + sf(pv.z) * hd.z;
    hs = fmax_sse(dot + hs, hs * F(0x3e800000));
    const sf dot2 = (sf(pv.x) * hd.x + sf(pv.y) * hd.y) + sf(pv.z) * hd.z;
    carry = V(sf(pv.x) - dot2 * hd.x, sf(pv.y) - dot2 * hd.y, sf(pv.z) - dot2 * hd.z);
  }
  d.dir = abilities::JumpDataDirection(V(wx, wy, wz), {0.0f, 1.0f, 0.0f});
  d.vy = float(wy);
  d.hspeed = float(hs);
  d.gravity = float(gravity);
  d.jumpGravity = float(grav);
  d.anim = anim;
  d.f40 = carry;
  if (!c.RequestJump(d)) return false;
  if (!c.InputHeld()) c.Consume();
  c.ClearB48();
  return true;
}

}  // namespace msm2::wallrun
