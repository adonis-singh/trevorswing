// ZipTo point driver camera, vf20 0x13a9650 and vf21..vf27 0x13a7290.. (msm2/launch_camera.h), and the processor's
// vf+0xa8 0x139b110. Operation order follows their disassembly.
#include "msm2/launch_camera.h"

namespace msm2::launch {
namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }
const sf k0 = 0.0f, k1 = 1.0f;
const sf k1e30 = F(0x7149f2ca);
const sf kEps = F(0x26901d7d);    // 1e-15
const sf kDeg = F(0x42652ee0);    // 57.2957764

Vec3 V(sf x, sf y, sf z) { return {float(x), float(y), float(z)}; }
Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

// p minus the TargetWorld translation (+0x20c) turned by TargetInv (+0x21c rows): x = (qy*I10 + I00*qx) + qz*I20,
// y and z = (qy*I1j + qx*I0j) + qz*I2j (vf20 point, vf22 point and offset).
Vec3 LocalA(const ZipToPointLaunchLocal& d, sf qx, sf qy, sf qz) {
  const Vec4* I = d.TargetInv.r;
  return V((qy * I[1].x + sf(I[0].x) * qx) + qz * I[2].x, (qy * I[1].y + qx * I[0].y) + qz * I[2].y,
           (qy * I[1].z + qx * I[0].z) + qz * I[2].z);
}
Vec3 LocalA(const ZipToPointLaunchLocal& d, const Vec3& p) {
  const Vec4& t = d.TargetWorld.r[3];
  return LocalA(d, sf(p.x) - t.x, sf(p.y) - t.y, sf(p.z) - t.z);
}

}  // namespace

float TimeToFinish(const ZipToPointLaunch& p, float tt, QueryEngine& e) {
  sf r;
  if (p.Phase != p.PhasePlanted && p.Phase != p.PhaseWindow) {
    sf left = k0;
    const sf window = p.PhaseWindow ? sf(p.WindowMinT) : k0;
    if (p.PhasePlanted) {
      const sf k = fmin_sse(fmax_sse((sf(tt) - 0.25f) * F(0x401c18f9), k0), k1);
      left = p.PlantedTime;
      if (!p.F509) {
        const sf a = fmin_sse(sf(p.PlantMinT), left) + p.WindowMinT;
        left = (left - a) * k + a;
      }
    }
    r = left + window;
  } else {
    const sf tip = e.TimeInPhase();
    const sf plant = p.PhasePlanted ? fmin_sse(sf(p.PlantMinT), sf(p.PlantedTime)) : k0;
    const sf end = p.Phase == p.PhaseWindow ? plant + p.WindowMinT : sf(p.PlantedTime);
    r = fmax_sse(end - tip, k0);
  }
  return float(r + tt);
}

int32_t LaunchCamera_Mode(const ZipToPointLaunchLocal& d, bool landed) {
  if (d.Flags3a7 & 0x40) return 1;
  if (!landed) {
    if (d.Flags3a9 & 6) return 6;
    if (d.Flags3a9 & 0x40) return 3;
    if (d.Flags3a9 & 0x20) return 2;
    if ((d.Flags3a9 & 0x18) || (d.Flags3a5 & 0x20)) return -1;
    return 8;
  }
  if (d.F371 >= 2) return -1;
  if (!(d.Flags3a5 & 0x20)) return 8;
  return (d.Flags3a6 & 6) ? 6 : 8;
}

void LaunchCamera_Pivot(ZipToPointLaunchLocal& d, LaunchCameraManager& cm) {
  if (!(d.Flags3a8 & 2)) return;
  const Mat4 m = cm.CameraTarget();
  const Vec3 v = cm.PivotOffset();
  const Vec4* r = m.r;
  cm.PivotPoint(V(((sf(r[0].x) * v.x + sf(r[1].x) * v.y) + sf(r[2].x) * v.z) + r[3].x,
                 ((sf(r[0].y) * v.x + sf(r[1].y) * v.y) + sf(r[2].y) * v.z) + r[3].y,
                 ((sf(r[0].z) * v.x + sf(r[1].z) * v.y) + sf(r[2].z) * v.z) + r[3].z));
  d.Flags3a8 |= 4;
}

void LaunchCamera_Release(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm) {
  if (!(d.Flags3a8 & 2) || q.Flying()) return;
  cm.PivotRelease();
  d.Flags3a8 &= 0xf9;
}

void LaunchCamera_Enter(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm) {
  if (d.F371 == 0 && !(d.Flags3aa & 4) && q.TargetMover()) d.F371 = 1;
  if (d.F371 < 2) {
    d.CamPoint = Pos(cm.CameraTarget());
    const Vec3 a = q.ActorPosition();
    const sf ox = sf(d.CamPoint.x) - a.x, oy = sf(d.CamPoint.y) - a.y, oz = sf(d.CamPoint.z) - a.z;
    d.CamOffset = V(ox, oy, oz);
    cm.TargetMode(3, 2);
    cm.TargetAt(d.CamPoint, 0);
    if (d.Flags3aa & 4) {
      d.CamPoint = LocalA(d, d.CamPoint);
      const Vec4* I = d.TargetInv.r;
      d.CamOffset = V((oy * I[1].x + ox * I[0].x) + oz * I[2].x, (ox * I[0].y + oy * I[1].y) + oz * I[2].y,
                      (ox * I[0].z + oy * I[1].z) + oz * I[2].z);
    }
    const int32_t mode = LaunchCamera_Mode(d, false);
    if (mode != -1) {
      cm.ForceMode(mode);
      d.F36c = mode;
    }
    cm.TargetFlagsA0();
  } else if (d.F371 == 2) {
    cm.TargetMode(1, 2);
  }
  d.Flags3a8 = uint8_t((d.Flags3a8 & 0xfe) | ((d.Flags3a9 & 6) ? 1 : 0));
  if (d.Flags3a9 & 6) cm.Mode6Freeze(true);
  if (d.Flags3a9 & 0x60) cm.Mode2BLocal(q.MoverSurfaceNormal());
  if (d.Flags3a9 & 0x60) d.Flags3a8 |= 2;
  LaunchCamera_Pivot(d, cm);
  if (d.F372 == 0 && cm.CameraMatrix().r[2].y > F(0x3f4ccccd)) d.F372 = 2;
}

void LaunchCamera_Follow(ZipToPointLaunchLocal& d, float dt_, LaunchCameraQueries& q, LaunchCameraManager& cm) {
  const sf dt = dt_;
  const bool launching = q.Window0();
  const bool flying = q.Flying();
  const sf T = q.TimeToTarget();
  sf T2 = q.TimeToFinish();
  if (!flying) q.HeroLocal12c(F(0x41f00000));
  const Mat4& W = d.TargetWorld;
  sf px = d.CamPoint.x, py = d.CamPoint.y, pz = d.CamPoint.z;
  sf ox = d.CamOffset.x, oy = d.CamOffset.y, oz = d.CamOffset.z;
  if (d.Flags3aa & 4) {
    const sf x = px, y = py, z = pz;
    px = (x * W.r[0].x + y * W.r[1].x) + (z * W.r[2].x + W.r[3].x);
    py = (sf(W.r[2].y) * z + sf(W.r[0].y) * x) + (sf(W.r[1].y) * y + W.r[3].y);
    pz = (z * W.r[2].z + sf(W.r[0].z) * x) + (y * W.r[1].z + W.r[3].z);
    const sf a = ox, b = oy, c = oz;
    ox = (a * W.r[0].x + b * W.r[1].x) + c * W.r[2].x;
    oy = (a * W.r[0].y + b * W.r[1].y) + c * W.r[2].y;
    oz = (a * W.r[0].z + b * W.r[1].z) + c * W.r[2].z;
  }

  if (flying) {
    Vec3 p;
    if (!(d.Flags3a9 & 0x40)) {
      p = q.ActorPosition();
      cm.TargetAt(p, 1);
    } else {
      p = Pos(cm.CameraTarget());
    }
    if (d.Flags3aa & 4) {
      const sf qx = sf(p.x) - W.r[3].x, qy = sf(p.y) - W.r[3].y, qz = sf(p.z) - W.r[3].z;
      const Vec4* I = d.TargetInv.r;
      d.CamPoint = V((qy * I[1].x + qx * I[0].x) + qz * I[2].x, (qy * I[1].y + qx * I[0].y) + qz * I[2].y,
                     (qy * I[1].z + qx * I[0].z) + qz * I[2].z);
    } else {
      d.CamPoint = p;
    }
    return;
  }

  if (!launching) {
    const Vec3 v = q.MoverVelocity();
    d.CamVel[1] = d.CamVel[0];
    d.CamVel[0] = v;
    const sf l0 = Len(d.CamVel[1]), l1 = Len(d.CamVel[0]);
    const sf L = fmin_sse(fmax_sse(l1, l0), sf(F(0x41b00000)));
    const Vec3& s = l0 >= l1 ? d.CamVel[1] : d.CamVel[0];
    const sf x = s.x, y = s.y, z = s.z;
    const sf q = (x * x + y * y) + z * z;
    const sf k = L / sqrt_ss(q);
    const bool tiny = q < kEps;
    cm.SwingCamVelocity(V(tiny ? L : k * x, tiny ? k0 : k * y, tiny ? k0 : k * z));
  }

  const Mat4 H = q.Hero();
  const Vec3 tgt = Pos(q.ProcTarget());
  const sf dz = sf(tgt.z) - pz, dx = sf(tgt.x) - px, dy = sf(tgt.y) - py;
  const sf hx = H.r[3].x, hy = H.r[3].y, hz = H.r[3].z;
  if (d.F371 == 0) {
    if (T > sf(F(0x38d1b717))) {
      const sf D = T2 - T;
      const sf r = crt_powf(Ramp(float(T), F(0x3d4ccccd), F(0x3f333333)), F(0x3f59999a));
      T2 = (((fmin_sse(D, sf(F(0x3cf5c28f))) - D) * r) + D) + T;
    }
    const sf eps = (d.Flags3a6 & 0x10) ? sf(F(0x3a83126f)) : sf(F(0x3dcccccd));
    sf k = 0.5f;
    if (T2 >= sf(F(0x3a83126f))) k = Sat(dt / (T2 + eps));
    px = px + k * dx;
    pz = k * dz + pz;

    const sf Hz = sf(tgt.z) - hz, Hy = sf(tgt.y) - hy, Hx = sf(tgt.x) - hx;
    const sf m = fmax_sse(fabs_bits(Hx), fmax_sse(fabs_bits(Hy), fabs_bits(Hz)));
    const sf nz = Hz / m, ny = Hy / m, nx = Hx / m;
    const sf s = sqrt_ss((nx * nx + ny * ny) + nz * nz);
    const sf dist = k0 < m ? s * m : k0;
    sf w;
    if (dist > k1) {
      const sf inv = k1 / s;
      const Vec3 dir = V(inv * nx, inv * ny, inv * nz);
      const sf elev = fabs_bits(sf(Atan2(dir.y, float(LenXZ_MaxXZ_SumXZ(dir.x, dir.z)))) * F(0xc2652ee0));
      const sf g1 = k1 - Ramp(float(elev), 20.0f, 55.0f);
      const sf w1 = sqrt_ss(g1) * g1;
      const sf view = sf(AngleBetween(dir, cm.CameraRotation().r[2])) * kDeg;
      const sf g2 = k1 - Ramp(float(view), 25.0f, 75.0f);
      const sf old = d.CamWeight;
      w = fmin_sse(old, fmin_sse(g2, w1));
      if (old < k1e30 || old > k1e30) w = MoveTowards(float(old), float(w), 2.0f, float(dt));
    } else {
      const sf old = d.CamWeight;
      w = old == k1e30 ? k1 : old;
    }
    d.CamWeight = float(w);

    const sf ez = pz - hz, ex = px - hx, ey = py - hy;
    const sf limit = w * 3.75f + 0.5f;
    const sf mm = fmax_sse(fabs_bits(ex), fmax_sse(fabs_bits(ez), k0));
    const sf si = k1 / mm;
    const sf zs = si * ez, xs = si * ex;
    const sf flat = k0 < mm ? sqrt_ss(xs * xs + zs * zs) * mm : k0;
    const sf L = fmin_sse(flat, limit);
    const sf q = ex * ex + ez * ez;
    const sf k2 = L / sqrt_ss(q);
    const bool tiny = q < kEps;
    pz = (tiny ? k0 : k2 * ez) + hz;
    py = ey + hy;
    px = (tiny ? L : k2 * ex) + hx;
  } else {
    const sf f = T >= sf(F(0x38d1b717)) ? Sat(dt / T) : k1;
    const sf g = k1 - f;
    const Vec3 a = q.ActorPosition();
    pz = g * oz + a.z;
    py = g * oy + a.y;
    px = g * ox + a.x;
  }

  const sf mt = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  const sf st = k1 / mt;
  const sf tz = st * dz, ty = st * dy, tx = st * dx;
  const sf toTarget = k0 < mt ? sqrt_ss((tx * tx + ty * ty) + tz * tz) * mt : k0;
  Vec3 hit;
  const bool got = q.FloorHit(d.F1c0, &hit);
  d.F1c0 = 0xffff;
  sf y;
  if (got) {
    const bool keep = !(d.Flags3a6 & 0x10) && hy >= sf(hit.y);
    d.Flags3a6 = uint8_t((d.Flags3a6 & 0xef) | (keep ? 0 : 0x10));
    y = fmax_sse(sf(hit.y), hy);
  } else if (!(toTarget >= k1)) {
    const sf r = Ramp(float(toTarget), 0.0f, 1.0f);
    y = fmax_sse((py - hy) * r + hy, hy);
  } else {
    y = hy;
  }
  py = y;
  const Vec3 a = q.ActorPosition();
  const sf cz = pz - a.z, cy = py - a.y, cx = px - a.x;
  const Vec3 P = V(px, py, pz);
  cm.TargetAt(P, 1);
  if (toTarget > k1 && (d.Flags3a6 & 8))
    d.F1c0 = q.FloorSweep(V(px, py + F(0x3eb33333), pz), V(px, py - 10.0f, pz));
  if (d.Flags3aa & 4) {
    d.CamPoint = LocalA(d, P);
    d.CamOffset = LocalA(d, cx, cy, cz);
  } else {
    d.CamPoint = P;
    d.CamOffset = V(cx, cy, cz);
  }
}

void LaunchCamera_Reaim(ZipToPointLaunchLocal& d, LaunchCameraQueries& q, LaunchCameraManager& cm) {
  if (!d.F372) return;
  sf T = q.TimeToTarget();
  const Mat4 tgt = q.ProcTarget();
  const Mat4 cam = cm.CameraMatrix();
  const Vec3 fwd{cam.r[2].x, cam.r[2].y, cam.r[2].z};
  const sf down = sf(NegElev(fwd)) * kDeg;
  const bool one = d.F372 == 1;
  const sf c0 = one ? 30.0f : 45.0f;
  const sf c1 = one ? 0.5f : F(0x3f28f5c3);
  const sf c2 = one ? 120.0f : 240.0f;
  const sf c3 = one ? 60.0f : 135.0f;
  const sf c4 = one ? 70.0f : 135.0f;
  Vec3 dir;
  if (!one) {
    if (down > sf(5.0f) && down < sf(45.0f)) {
      d.F372 = 0;
      return;
    }
    T = fmax_sse(T, sf(F(0x3e4ccccd)));
    const XZ f = NormXZ_MaxZ0X(fwd.x, fwd.z);
    const float ang = sf(45.0f) < down ? F(0x3f490fdb) : F(0x3db2b8c2);
    const Quat q = AxisAngle({cam.r[0].x, cam.r[0].y, cam.r[0].z}, ang);
    dir = Rotate({float(f.x), 0.0f, float(f.z)}, q);
  } else {
    T = fmax_sse(T - F(0x3dcccccd), sf(F(0x3e4ccccd)));
    dir = {tgt.r[2].x, tgt.r[2].y, tgt.r[2].z};
  }
  const sf turn = sf(AngleBetween(fwd, dir)) * kDeg / c0;
  const sf rate = c1 / T;
  camera::CameraSettleDesc s{};
  s.dir = dir;
  s.acc = float(fmax_sse(turn * c2 * rate, sf(5.0f)));
  s.dec = float(fmax_sse(turn * c3 * rate, sf(5.0f)));
  s.vmax = float(fmax_sse(turn * c4 * rate, sf(5.0f)));
  s.tolerance = 0.5f;
  s.yaw_off_max = 0.0f;
  s.pitch_off_max = 0.0f;
  s.off_rate = 0.0f;
  s.min_active = -1.0f;
  s.delay = -1.0f;
  s.timer = -1.0f;
  s.flags = one ? 10 : 12;
  s.mode = 0;
  d.F1bc = cm.Settle(s);
  d.Flags3a7 = uint8_t((d.Flags3a7 & 0xfe) | (one ? 1 : 0));
  d.F372 = 0;
}

void LaunchCamera_Update(ZipToPointLaunchLocal& d, float dt, LaunchCameraQueries& q, LaunchCameraManager& cm) {
  const bool flying = q.Flying();
  const sf T = q.TimeToTarget();
  if ((d.Flags3a8 & 1) && !flying && (d.Flags3a6 & 4)) {
    const Vec3 t = Pos(q.ProcTarget());
    const Vec3 a = q.ActorPosition();
    const XZ n = NormXZ_MaxZ0X(sf(t.x) - a.x, sf(t.z) - a.z);
    cm.ModeReselect();
    cm.Mode6Freeze(false);
    cm.Mode6Dir({float(n.x), 0.0f, float(n.z)});
    d.Flags3a8 &= 0xfe;
  }
  const int32_t mode = LaunchCamera_Mode(d, !flying);
  if (mode != d.F36c) {
    cm.ForceMode(mode);
    d.F36c = mode;
  }
  if (d.F372 && !flying && !(T >= sf(0.75f))) LaunchCamera_Reaim(d, q, cm);
  if (d.F371 <= 1) LaunchCamera_Follow(d, dt, q, cm);
  LaunchCamera_Release(d, q, cm);
  if ((d.Flags3a8 & 2) && q.TimeInState() > F(0x3dcccccd)) cm.BlenderSnap();
}

}  // namespace msm2::launch
