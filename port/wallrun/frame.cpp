// Wall frame conversions 0x1426cc0 / 0x1426590, the small helpers 0x14237c0, 0x1414020, 0x1413b90 and the batch
// 0x1423230.
// Every product and sum is in the original's instruction order (operand order decides which NaN survives).
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

struct Rows {
  sf ax, ay, az, bx, by, bz, cx, cy, cz;
  explicit Rows(const Mat4& m)
      : ax(m.r[0].x), ay(m.r[0].y), az(m.r[0].z), bx(m.r[1].x), by(m.r[1].y), bz(m.r[1].z), cx(m.r[2].x),
        cy(m.r[2].y), cz(m.r[2].z) {}
};

Vec3 V(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }

}  // namespace

void ToWorld(WallRunMove& d) {
  const Rows m(d.to_world);
  const sf tx = d.to_world.r[3].x, ty = d.to_world.r[3].y, tz = d.to_world.r[3].z;
  {
    sf x = d.l_vel.x, y = d.l_vel.y, z = d.l_vel.z;
    d.vel = V((y * m.bx + x * m.ax) + z * m.cx, (x * m.ay + y * m.by) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l_point.x, y = d.l_point.y, z = d.l_point.z;
    d.point = V((y * m.bx + m.ax * x) + (z * m.cx + tx), (z * m.cy + x * m.ay) + (y * m.by + ty),
                (x * m.az + z * m.cz) + (y * m.bz + tz));
  }
  {
    sf x = d.l338.x, y = d.l338.y, z = d.l338.z;
    d.w344 = V((x * m.ax + y * m.bx) + (z * m.cx + tx), (x * m.ay + z * m.cy) + (y * m.by + ty),
               (x * m.az + z * m.cz) + (y * m.bz + tz));
  }
  {
    sf x = d.l_normal.x, y = d.l_normal.y, z = d.l_normal.z;
    d.normal = V((x * m.ax + y * m.bx) + z * m.cx, (x * m.ay + y * m.by) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l368.x, y = d.l368.y, z = d.l368.z;
    d.w374 = V((x * m.ax + y * m.bx) + z * m.cx, (y * m.by + x * m.ay) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l3b0.x, y = d.l3b0.y, z = d.l3b0.z;
    d.w3bc = V((x * m.ax + y * m.bx) + z * m.cx, (y * m.by + x * m.ay) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l3c8.x, y = d.l3c8.y, z = d.l3c8.z;
    d.w3d4 = V((x * m.ax + y * m.bx) + (z * m.cx + tx), (z * m.cy + x * m.ay) + (y * m.by + ty),
               (x * m.az + z * m.cz) + (y * m.bz + tz));
  }
  {
    sf x = d.l3e0.x, y = d.l3e0.y, z = d.l3e0.z;
    d.w3ec = V((x * m.ax + y * m.bx) + z * m.cx, (y * m.by + x * m.ay) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l_vel_dir.x, y = d.l_vel_dir.y, z = d.l_vel_dir.z;
    d.vel_dir = V((x * m.ax + y * m.bx) + z * m.cx, (y * m.by + x * m.ay) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    XZ n = NormXZ_MaxZ0X(d.normal.x, d.normal.z);
    d.normal = {float(n.x), 0.0f, float(n.z)};
  }
  {
    sf x = d.l298.x, y = d.l298.y, z = d.l298.z;
    d.w2a4 = V((y * m.bx + x * m.ax) + z * m.cx, (y * m.by + x * m.ay) + z * m.cy, (x * m.az + y * m.bz) + z * m.cz);
  }
  {
    sf x = d.l_disp.x, y = d.l_disp.y, z = d.l_disp.z;
    d.disp = V((y * m.bx + x * m.ax) + z * m.cx, (x * m.ay + y * m.by) + z * m.cy, (y * m.bz + x * m.az) + z * m.cz);
  }
  {
    sf x = d.l280.x, y = d.l280.y, z = d.l280.z;
    d.w274 = V((y * m.bx + x * m.ax) + z * m.cx, (x * m.ay + y * m.by) + z * m.cy, (y * m.bz + x * m.az) + z * m.cz);
  }
}

void ToLocal(WallRunMove& d) {
  const Rows q(d.to_local);
  const sf tx = d.to_world.r[3].x, ty = d.to_world.r[3].y, tz = d.to_world.r[3].z;
  auto dir = [&](const Vec3& v) {
    sf x = v.x, y = v.y, z = v.z;
    return V((x * q.ax + y * q.bx) + z * q.cx, (x * q.ay + y * q.by) + z * q.cy, (x * q.az + y * q.bz) + z * q.cz);
  };
  auto dir_yx = [&](const Vec3& v) {
    sf x = v.x, y = v.y, z = v.z;
    return V((x * q.ax + y * q.bx) + z * q.cx, (y * q.by + x * q.ay) + z * q.cy, (x * q.az + y * q.bz) + z * q.cz);
  };
  {
    sf x = d.vel.x, y = d.vel.y, z = d.vel.z;
    d.l_vel = V((y * q.bx + x * q.ax) + z * q.cx, (x * q.ay + y * q.by) + z * q.cy, (x * q.az + y * q.bz) + z * q.cz);
  }
  {
    sf dy = sf(d.point.y) - ty, dx = sf(d.point.x) - tx, dz = sf(d.point.z) - tz;
    d.l_point = V((dy * q.bx + dx * q.ax) + dz * q.cx, (dx * q.ay + dy * q.by) + dz * q.cy,
                  (dx * q.az + dy * q.bz) + dz * q.cz);
  }
  {
    sf dx = sf(d.w344.x) - tx, dy = sf(d.w344.y) - ty, dz = sf(d.w344.z) - tz;
    d.l338 = V((dy * q.bx + q.ax * dx) + dz * q.cx, (dx * q.ay + dy * q.by) + dz * q.cy,
               (dy * q.bz + dx * q.az) + dz * q.cz);
  }
  {
    sf x = d.normal.x, y = d.normal.y, z = d.normal.z;
    d.l_normal = V((y * q.bx + x * q.ax) + z * q.cx, (x * q.ay + y * q.by) + z * q.cy, (x * q.az + y * q.bz) + z * q.cz);
  }
  d.l368 = dir(d.w374);
  d.l3b0 = dir(d.w3bc);
  {
    sf dy = sf(d.w3d4.y) - ty, dx = sf(d.w3d4.x) - tx, dz = sf(d.w3d4.z) - tz;
    d.l3c8 = V((dx * q.ax + dy * q.bx) + dz * q.cx, (dx * q.ay + dy * q.by) + dz * q.cy,
               (dx * q.az + dy * q.bz) + dz * q.cz);
  }
  d.l3e0 = dir_yx(d.w3ec);
  d.l_vel_dir = dir_yx(d.vel_dir);
  d.l298 = dir_yx(d.w2a4);
  d.l_disp = dir_yx(d.disp);
  d.l280 = dir_yx(d.w274);
}

void Lerp14(float* out, const float* a, const float* b, float t) {
  for (int i = 2; i < 16; ++i) out[i] = float((sf(b[i]) - sf(a[i])) * sf(t) + sf(a[i]));
}

float Clearance(float cfg_b0, float cfg_b4, float mover_78, const float* w_1c84) {
  if (w_1c84) return *w_1c84;
  return float(fmax_sse(sf(cfg_b4) - (sf(cfg_b0) - sf(mover_78)), sf(0.0f)));
}

Vec3 TurnAway(const Vec3& a, const Vec3& b) {
  sf nz = -sf(b.z);
  sf dot = sf(b.x) * sf(a.z) + nz * sf(a.x);
  Vec3 side = dot >= sf(0.0f) ? Vec3{float(nz), 0.0f, b.x} : Vec3{float(-nz), 0.0f, float(-sf(b.x))};
  Mat3 m = BasisFromDir({0.0f, 1.0f, 0.0f}, b);
  sf ax = a.x, ay = a.y, az = a.z;
  sf s0 = (ay * sf(m.r[0].y) + ax * sf(m.r[0].x)) + az * sf(m.r[0].z);
  sf s2 = (ay * sf(m.r[2].y) + ax * sf(m.r[2].x)) + az * sf(m.r[2].z);
  sf deg = fabs_bits(sf(Atan2(float(s0), float(s2))) * sf(57.295776f));
  sf t = fmin_sse(fmax_sse(deg * sf(0.011111111f), sf(0.0f)), sf(1.0f));
  return SlerpDir(-b, side, float(t));
}

void Batch(WallRunMove& d, WallRunWorld& w) {
  if ((d.batch_flags & 2) || !(d.batch_flags & 1)) return;
  WallFrame(d, w);
  ToWorld(d);
  if (!(sf(w.TimeInState()) > sf(0.005f))) return;
  const double now = w.Now();
  const float since = d.msg_time == -1.0f ? 1e6f : float(now - double(d.msg_time));
  if (!(sf(since) > sf(w.RefreshPeriod()))) return;
  w.SendRefresh(sf(100.0f) < sf(since) ? 0.05f : since, d.f21c);
  d.msg_time = float(now);
}

}  // namespace msm2::wallrun
