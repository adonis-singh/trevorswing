// Wall run steering 0x14233c0 with the lane direction 0x1423c00 and the volume angle limit 0x1429b30.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

Vec3 neg(const Vec3& v) { return {-v.x, -v.y, -v.z}; }

}  // namespace

Vec3 Lane(const Vec3& n, float angle, uint8_t sel, WallRunWorld& w) {
  const WallRunAngleConfig& a = w.LaneAngleConfig(sel);
  Mat4 cam = w.LaneCamera();
  Vec3 f = {cam.r[2].x, cam.r[2].y, cam.r[2].z};
  if (fabs_bits(sf(f.y)) > sf(0.98f)) {
    Vec3 u = {cam.r[1].x, cam.r[1].y, cam.r[1].z};
    f = sf(f.y) >= sf(0.0f) ? neg(u) : u;
  }
  // Camera forward, horizontal and normalized.
  Vec3 c;
  {
    sf x = f.x, z = f.z;
    sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
    if (m > sf(0.0f)) {
      sf inv = sf(1.0f) / m;
      sf ys = inv * sf(0.0f), zs = z * inv, xs = x * inv;
      sf k = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
      c = {float(k * xs), float(k * ys), float(k * zs)};
    } else {
      c = {f.x, 0.0f, f.z};
    }
  }
  sf deg = sf(angle) * sf(57.295776f);
  // Horizontal wall tangent p = (-n.z, 0, n.x) normalized, q = -p.
  sf pa = n.x, pb = -sf(n.z);
  {
    sf m = fmax_sse(fmax_sse(fabs_bits(pa), sf(0.0f)), fabs_bits(pb));
    if (m > sf(0.0f)) {
      sf inv = sf(1.0f) / m;
      pa = inv * pa;
      pb = pb * inv;
      sf k = sf(1.0f) / sqrt_ss(pa * pa + pb * pb);
      pb = pb * k;
      pa = pa * k;
    }
  }
  Vec3 p = {float(pb), 0.0f, float(pa)}, q = {float(-pb), -0.0f, float(-pa)};
  sf t = sf(a.max_down_pitch) * sf(0.011111111f);
  Vec3 p_down = SlerpDir(p, {0.0f, -1.0f, 0.0f}, float(t));
  Vec3 q_down = SlerpDir(q, {0.0f, -1.0f, 0.0f}, float(t));
  sf dcp = (sf(c.y) * sf(p.y) + sf(c.x) * sf(p.x)) + sf(c.z) * sf(p.z);
  sf dcn = (sf(c.x) * sf(n.x) + sf(c.y) * sf(n.y)) + sf(c.z) * sf(n.z);
  bool side = dcp > sf(0.0f);
  sf g = deg;
  if (dcn > sf(0.7f)) {
    sf sg = deg < sf(0.0f) ? sf(-1.0f) : sf(0.0f);
    sg = sf(0.0f) < deg ? sf(1.0f) : sg;
    g = (fabs_bits(deg) - sf(180.0f)) * sg;
    c = neg(c);
  }
  // Camera-based direction.
  Vec3 dcam = {0.0f, 0.0f, 1.0f};
  {
    sf e = fabs_bits(g);
    bool pos = g >= sf(0.0f);
    if (!(e >= sf(15.0f))) {
      dcam = {0.0f, 1.0f, 0.0f};
    } else if (!(e >= sf(80.0f))) {
      sf u = Sat((e - sf(15.0f)) * sf(0.015384615f));
      sf cs = Cos(float(u * sf(3.1415927f)));
      dcam = SlerpDir({0.0f, 1.0f, 0.0f}, pos ? p : q, float((sf(1.0f) - cs) * sf(0.5f)));
    } else if (!(e >= sf(100.0f))) {
      dcam = pos ? p : q;
    } else {
      sf u = Sat((e - sf(100.0f)) * sf(0.028571429f));
      dcam = SlerpDir(pos ? p : q, pos ? p_down : q_down, float(u));
    }
  }
  LaneMarkup mk = w.Markup();
  sf lw = 1.0f;
  if (mk.record) lw = Sat(sf(mk.angle) * sf(0.011111111f));
  if (mk.record && !(lw >= sf(0.9999f))) {
    Vec3 r = w.ActorForward();
    side = (sf(r.y) * sf(p.y) + sf(r.x) * sf(p.x)) + sf(r.z) * sf(p.z) > sf(0.0f);
  }
  const Vec3& base = side ? p : q;
  const Vec3& down = side ? p_down : q_down;
  const Vec3& back = side ? q : p;
  sf h = side ? -deg : deg;
  // Stick-based direction.
  Vec3 dstick;
  {
    sf e = fabs_bits(h);
    if (!(e >= sf(10.0f))) {
      dstick = base;
    } else if (h > sf(0.0f)) {
      if (!(h >= sf(65.0f)))
        dstick = SlerpDir(base, {0.0f, 1.0f, 0.0f},
                          float(fmin_sse(fmax_sse(Sat((e - sf(10.0f)) * sf(0.018181818f)), sf(0.0f)), lw)));
      else if (h > sf(65.0f) && !(h >= sf(150.0f)))
        dstick = SlerpDir(base, {0.0f, 1.0f, 0.0f}, float(lw));
      else
        dstick = back;
    } else if (h >= sf(0.0f) || e >= sf(165.0f)) {
      dstick = back;
    } else {
      sf u = Sat((e - sf(10.0f)) * sf(0.018181818f));
      sf k = t > sf(0.01f) ? u * Sat(lw / t) : u * sf(1.0f);
      dstick = SlerpDir(base, down, float(k));
    }
  }
  if (mk.markup && !(lw >= sf(0.9999f))) return dstick;
  sf v = Sat(sf(AngleBetween(neg(n), c)) * sf(3.8197186f) - sf(2.6666667f));
  sf cs = Cos(float(v * sf(3.1415927f)));
  Vec3 b = SlerpDir(dcam, dstick, float((sf(1.0f) - cs) * sf(0.5f)));
  sf dd = (sf(dstick.y) * sf(dcam.y) + sf(dstick.x) * sf(dcam.x)) + sf(dstick.z) * sf(dcam.z);
  if (!(dd >= sf(-0.8f))) return v >= sf(0.5f) ? dstick : dcam;
  return b;
}

void VolAngle(WallRunMove& d, WallRunWorld& w) {
  const WallRunSteeringAssistant& c = w.SteeringAssistant();
  sf a = c.f36c, b = c.f370;
  sf up = d.vel_dir.y;
  if (!(up >= sf(0.71f))) {
    sf t = up >= sf(0.0f) ? Sat((a - sf(2.25f)) * sf(0.8f)) : Sat((b - sf(0.5f)) * sf(1.3333334f));
    XZ h = NormXZ_MaxZ0X(d.vel_dir.x, d.vel_dir.z);
    d.vel_dir = Norm(SlerpDir(d.vel_dir, {float(h.x), 0.0f, float(h.z)}, float(sf(1.0f) - t)));
  }
  if (!(sf(0.0001f) >= sf(d.timer238))) return;
  if (!w.HasVolume() || !w.VolumeLimitsAngle()) return;
  sf ang = w.VolumeAngle();
  if (!(ang < sf(0.0f) || ang > sf(0.0f))) return;
  ang = w.VolumeAngle();
  if (!(sf(AngleBetween({0.0f, 1.0f, 0.0f}, d.vel_dir)) >= ang)) return;
  sf s = sf(d.normal.z) * sf(d.vel_dir.x) - sf(d.vel_dir.z) * sf(d.normal.x);
  sf sg = sf(0.0f) <= s ? sf(1.0f) : sf(-1.0f);
  d.vel_dir = RotateAxisAngle({0.0f, 1.0f, 0.0f}, d.normal, float(-(sg * ang)));
}

void Steer(WallRunMove& d, const WallRunProbe& probe, float dt, WallRunWorld& w) {
  if (sf(0.01f) > sf(d.stick_mag) || sf(-0.88f) > sf(d.stick_dir.y) || d.f42c) {
    d.stick_dir = d.vel_dir;
    return;
  }
  bool reset = !(sf(0.0001f) >= sf(d.timer238)) || !(sf(0.0001f) >= sf(d.reverse_time));
  if (!reset && (d.anim.value == 1 || d.anim.value == 4)) reset = !(sf(w.TimeInPhase()) >= sf(d.anim_range2));
  if (reset) {
    d.stick_dir = d.vel_dir;
    d.steer_time = 0.0f;
    return;
  }
  d.steer_time = float(sf(dt) + sf(d.steer_time));
  Vec3 lane = Lane(d.normal, d.stick_angle, d.cfg_sel0, w);
  const WallRunAngleConfig& a = w.AngleConfig(d.cfg_sel0);
  sf s = Ramp(d.steer_time, a.steer_ramp_lo, a.steer_ramp_hi);
  if (s > sf(0.0001f)) {
    sf k = 1.0f;
    if (probe.f1164) {
      sf r = Ramp(probe.f1160, 3.0f, 8.0f);
      sf l = Ramp(lane.y, 0.5f, 0.85f);
      k = ((sf(1.0f) - r) * l) * sf(4.0f) + sf(1.0f);
    }
    sf u = Ramp(d.speed, a.turn_speed_lo, a.turn_speed_hi);
    sf rate = (((sf(a.turn_rate_hi) - sf(a.turn_rate_lo)) * u + sf(a.turn_rate_lo)) * k) * sf(0.017453292f);
    sf c2 = ((sf(a.turn_c2_hi) - sf(a.turn_c2_lo)) * u + sf(a.turn_c2_lo)) * (sf(2.0f) / k);
    sf c1 = ((sf(a.turn_c1_hi) - sf(a.turn_c1_lo)) * u + sf(a.turn_c1_lo)) * k;
    Vec3 out = RotToward(d.vel_dir, lane, &d.speed_angle, float(c1), float(c2), float(rate), float(s * sf(dt)));
    sf dot = (sf(lane.y) * sf(d.vel_dir.y) + sf(lane.x) * sf(d.vel_dir.x)) + sf(lane.z) * sf(d.vel_dir.z);
    if (dot >= sf(-0.8f) || sf(out.y) >= sf(d.vel_dir.y))
      d.vel_dir = out;
    else
      d.steer_blocked = 1;
    if (sf(0.0f) > sf(d.vel_dir.y) && sf(NegElev(d.vel_dir)) * sf(57.295776f) > sf(a.max_down_pitch))
      d.vel_dir = FromYawNegPitch(Atan2(d.vel_dir.x, d.vel_dir.z), float(sf(a.max_down_pitch) * sf(0.017453292f)), 1.0f);
  }
  VolAngle(d, w);
}

}  // namespace msm2::wallrun
