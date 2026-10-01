// Wall run per-frame motion 0x1428000.
#include "msm2/wallrun.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

float Countdown(float t, sf g) { return (sf(t) > g || !(g >= sf(0.0f))) ? float(sf(t) - g) : 0.0f; }

// ucomiss without a parity check: NaN compares equal.
bool EqZero(sf x) { return !(x < sf(0.0f) || x > sf(0.0f)); }

}  // namespace

void Motion(WallRunMove& d, const WallRunProbe& probe, const WallRunMover& m, const SpeedConfigs& c, float dt,
            WallRunWorld& w) {
  ToWorld(d);
  d.time = float(sf(float(w.GameDt())) + sf(d.time));
  d.timer220 = Countdown(d.timer220, float(w.GameDt()));
  d.timer224 = Countdown(d.timer224, float(w.GameDt()));
  d.timer238 = Countdown(d.timer238, float(w.GameDt()));
  Input(d, dt, w);
  Anim(d, w);
  const Mat4 M = ActorOrIdentity(w);
  float spd = Speed(d, c, dt);
  Follow(d, probe, *c.run, dt, w);

  if (d.side_active) {
    sf t = fmax_sse(sf(d.side_time) - sf(dt), sf(0.0f));
    d.side_time = float(t);
    d.side_active = t > sf(0.0001f);
    if (!d.side_active) w.MoverClearFlag();
  } else if (!(sf(0.8f) > sf(d.vel_dir.y))) {
    SideRecord rec;
    if (w.ReadSideRecord(&rec) && !(fabs_bits(fabs_bits(sf(rec.f8)) - sf(rec.f4)) > sf(0.5f)) &&
        sf(4.0f) >= sf(rec.fc)) {
      Vec3 ax = w.SideAxis();
      sf amount = (sf(rec.f4) + sf(F(0x3f19999a))) - fabs_bits(sf(rec.f8));
      SideStep(d, sf(0.0f) <= sf(rec.f8) ? ax : -ax, float(amount), rec.fc, w);
    }
  }
  ExitChecks(d, m, w, dt, spd);
  if (d.exit) return;

  // While side-stepping, vel_dir loses its component against the step direction.
  if (d.side_active) {
    const Vec3 v = d.vel_dir, s = d.side_dir;
    sf dp = (sf(v.x) * sf(s.x) + sf(s.y) * sf(v.y)) + sf(s.z) * sf(v.z);
    if (!(dp >= sf(0.0f)))
      d.vel_dir = Norm({float(sf(v.x) - dp * sf(s.x)), float(sf(v.y) - dp * sf(s.y)), float(sf(v.z) - dp * sf(s.z))});
  }
  sf vx = sf(d.speed) * sf(d.vel_dir.x), vy = sf(d.speed) * sf(d.vel_dir.y), vz = sf(d.speed) * sf(d.vel_dir.z);
  float up = 0.0f;
  if (w.HasVolume() && w.VolumeUpSpeed(&up)) {
    // The volume sets the velocity along the actor's up row.
    sf rx = M.r[1].x, ry = M.r[1].y, rz = M.r[1].z;
    sf q = (rx * rx + ry * ry) + rz * rz;
    sf s = sf(F(0x26901d7d)) < fabs_bits(q) ? ((vy * ry + vx * rx) + vz * rz) / q : sf(0.0f);
    vx = (vx - s * rx) + rx * sf(up);
    vy = (vy - s * ry) + ry * sf(up);
    vz = (vz - s * rz) + rz * sf(up);
  }
  Vec3 vel = {float(vx * sf(dt)), float(vy * sf(dt)), float(vz * sf(dt))};
  Vec3 facing = {0.0f, 0.0f, 1.0f};
  uint8_t turned = 0;
  Facing(d, &vel, &facing, &turned, dt, w);
  sf px = vel.x, py = vel.y, pz = vel.z;
  if (d.side_active) {
    sf k = d.side_speed;
    px = (k * sf(d.side_dir.x)) * sf(dt) + px;
    py = (k * sf(d.side_dir.y)) * sf(dt) + py;
    pz = (k * sf(d.side_dir.z)) * sf(dt) + pz;
  } else if (d.pull_valid) {
    sf k = d.pull_rate;
    px = (k * sf(d.pull_dir.x)) * sf(dt) + px;
    py = (k * sf(d.pull_dir.y)) * sf(dt) + py;
    pz = (k * sf(d.pull_dir.z)) * sf(dt) + pz;
  }

  // Displacement toward the wall: its part along this frame's motion (unless against vel_dir) is used up by the
  // motion, the rest decays toward 0.
  const Vec3 D = d.disp;
  sf q = (py * py + px * px) + pz * pz;
  sf s = sf(F(0x26901d7d)) < fabs_bits(q) ? ((px * sf(D.x) + py * sf(D.y)) + pz * sf(D.z)) / q : sf(0.0f);
  Vec3 proj = {float(s * px), float(s * py), float(s * pz)};
  if ((sf(proj.y) * sf(d.vel_dir.y) + sf(proj.x) * sf(d.vel_dir.x)) + sf(proj.z) * sf(d.vel_dir.z) > sf(0.0f))
    proj = {0.0f, 0.0f, 0.0f};
  Vec3 e = {float(sf(D.x) - sf(proj.x)), float(sf(D.y) - sf(proj.y)), float(sf(D.z) - sf(proj.z))};
  sf lp = Len({float(px), float(py), float(pz)}), lj = Len(proj);
  sf tx = 0.0f, ty = 0.0f, tz = 0.0f, ox = 0.0f, oy = 0.0f, oz = 0.0f;
  if (!(lp >= lj)) {
    tx = sf(proj.x) + px;
    ty = sf(proj.y) + py;
    tz = sf(proj.z) + pz;
  } else {
    sf g = lp - lj;
    sf f = g / sqrt_ss(q);
    bool tiny = q < sf(F(0x26901d7d));
    ox = tiny ? g : f * px;
    oy = tiny ? sf(0.0f) : f * py;
    oz = tiny ? sf(0.0f) : f * pz;
  }
  sf u = Sat((Len_MaxYZX(e) - sf(0.25f)) * sf(F(0x3f124925)));
  Vec3 r = MoveTowardsV(e, {0.0f, 0.0f, 0.0f}, float(u * sf(7.0f) + sf(3.0f)), dt);
  d.disp = {float(tx + sf(r.x)), float(ty + sf(r.y)), float(sf(r.z) + tz)};

  // Frame displacement: from the actor to the wall point (only the change along the normal of the old
  // displacement), plus the motion and the new displacement.
  const Vec3 T = {M.r[3].x, M.r[3].y, M.r[3].z}, n = d.normal, p = d.point;
  sf dx = sf(T.x) - sf(p.x), dy = sf(T.y) - sf(p.y), dz = sf(T.z) - sf(p.z);
  sf a = (sf(n.y) * dy + sf(n.x) * dx) + sf(n.z) * dz;
  sf b = (sf(n.x) * sf(D.x) + sf(n.y) * sf(D.y)) + sf(n.z) * sf(D.z);
  Vec3 out = {float(((((dx - sf(n.x) * a) - (sf(D.x) - sf(n.x) * b)) + sf(p.x)) + ox + sf(d.disp.x)) - sf(T.x)),
              float(((((dy - sf(n.y) * a) - (sf(D.y) - sf(n.y) * b)) + sf(p.y)) + oy + sf(d.disp.y)) - sf(T.y)),
              float(((((dz - sf(n.z) * a) - (sf(D.z) - sf(n.z) * b)) + sf(p.z)) + oz + sf(d.disp.z)) - sf(T.z))};

  if (!d.side_active) Steer(d, probe, dt, w);
  AssistantPull(d, w);
  sf cl = Clearance(c.run->fb0, c.run->fb4, m.f78, &probe.clearance);
  if (sf(d.clear_smooth) < sf(1e30f) || sf(d.clear_smooth) > sf(1e30f)) cl = MoveTowards(d.clear_smooth, float(cl), 10.0f, dt);
  d.clear_smooth = float(cl);
  sf gx = cl * sf(d.w3ec.x), gy = cl * sf(d.w3ec.y), gz = cl * sf(d.w3ec.z);
  sf f = 1.0f;
  if (!(EqZero(d.vel.x) && EqZero(d.vel.y) && EqZero(d.vel.z)))
    f = fmin_sse(fmax_sse(sf(w.TimeInState()) * sf(5.0f), sf(0.0f)), sf(1.0f));
  w.MoverFeet({float((gx - sf(d.vel.x)) * f + sf(d.vel.x)), float((gy - sf(d.vel.y)) * f + sf(d.vel.y)),
               float((gz - sf(d.vel.z)) * f + sf(d.vel.z))});
  if (!(sf(0.5f) >= sf(d.vel_dir.y))) {
    sf k = F(0x3e99999a);
    w.CameraPush({float(k * sf(d.w3ec.x)), float(k * sf(d.w3ec.y)), float(k * sf(d.w3ec.z))});
  }
  w.SendMotion({out, d.f21c, d.normal, d.vel_dir, d.side_left, d.anim_hash, d.f1f6, d.f1f0, turned != 0, facing});
  d.run_dist = float(sf(Len(out)) + sf(d.run_dist));
  d.f214 = 0;
  if (d.f300) {
    sf t = sf(d.f2fc) - sf(dt);
    d.f2fc = float(t);
    if (!(t >= sf(0.0001f))) {
      w.CameraClearE64();
      d.f300 = 0;
    }
  }
  ToLocal(d);
}

}  // namespace msm2::wallrun
