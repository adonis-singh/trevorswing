// Wall run activation vf10 0x1420fe0, OnEnter 0x14211e0 with the base OnEnter 0x1414180, the wall frame 0x14142d0
// and the head-on check 0x14245e0.
#include <cstring>

#include "msm2/wallrun.h"
#include "msm2/wallrun_base.h"

namespace msm2::wallrun {

namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

bool Finite(float v) { return (__builtin_bit_cast(uint32_t, v) & 0x7f800000u) != 0x7f800000u; }

template <class T>
void Put(WallRunMove& d, uint32_t at, T v) {
  std::memcpy(reinterpret_cast<uint8_t*>(&d) + at, &v, sizeof v);
}

}  // namespace

void Activate(WallRunMove& d, uint32_t handle, uint32_t& mover_flags, WallRunWorld& w) {
  // The stores of 0x1420fe0 and its base 0x119f2a0 in their order and widths; several span two fields.
  d.state_flags |= 2;
  d.driver_f100 = 0;
  Put<uint8_t>(d, 0x138, 0);
  Put<uint32_t>(d, 0x41c, 0);
  Put<uint8_t>(d, 0x42c, 0);
  Put<uint64_t>(d, 0x424, 0);
  Put<uint64_t>(d, 0x40c, 0);
  Put<uint16_t>(d, 0x22c, 0);
  Put<uint8_t>(d, 0x2f2, 0);
  Put<uint64_t>(d, 0x230, 0);
  Put<uint8_t>(d, 0x294, 0);
  Put<uint64_t>(d, 0x220, 0);
  Put<uint64_t>(d, 0x238, 0);
  Put<uint32_t>(d, 0x1f0, 0);
  Put<uint32_t>(d, 0x210, 0);
  Put<uint32_t>(d, 0x2f4, 0);
  Put<uint16_t>(d, 0x2f8, 0);
  Put<uint16_t>(d, 0x1f5, 0);
  Put<uint64_t>(d, 0x1e4, 0);
  Put<uint8_t>(d, 0x1f4, 0);
  Put<uint64_t>(d, 0x288, 0);
  Put<uint64_t>(d, 0x3b0, 0);
  Put<uint64_t>(d, 0x3b8, 0);
  Put<uint64_t>(d, 0x3c0, 0);
  Put<uint64_t>(d, 0x304, 0);
  Put<uint64_t>(d, 0x30c, 0);
  Put<uint64_t>(d, 0x314, 0);
  Put<uint64_t>(d, 0x278, 0);
  Put<uint64_t>(d, 0x280, 0);
  Put<uint32_t>(d, 0x228, 0x10000);
  Put<uint8_t>(d, 0x420, 0);
  Put<uint64_t>(d, 0x270, 0x3f333333);
  Put<uint32_t>(d, 0x31c, 0x7149f2ca);
  Put<uint32_t>(d, 0x290, 0x42c80000);
  Put<uint32_t>(d, 0x1ec, 0xffffffff);
  Put<uint8_t>(d, 0x214, 1);
  Put<uint32_t>(d, 0x1fc, 0x7149f2ca);
  Put<uint32_t>(d, 0x200, 0xbf800000);
  Put<uint32_t>(d, 0x208, 0x3e800000);
  Put<uint32_t>(d, 0x20c, 0xbf800000);
  d.anim.flags = uint8_t((d.anim.flags & 0xf9) | 8);
  d.anim.handle = handle;
  SetStateValue(d.anim, 0, w);
  Put<uint64_t>(d, 0x43c, 0);
  Put<uint8_t>(d, 0x444, 0);
  Put<uint64_t>(d, 0x430, 0);
  Put<uint32_t>(d, 0x438, 0);
  Put<uint64_t>(d, 0x448, 0);
  Put<uint64_t>(d, 0x450, 0);
  Put<uint8_t>(d, 0x458, 0);
  d.mover_f18 = (mover_flags >> 18) & 1;
  mover_flags &= ~0x40000u;
}

void WallFrameOf(const Mat4* x, const Vec3& s, Mat4* to_world, Mat4* to_local) {
  Mat4 m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  if (x) {
    auto inv = [](float v) { return sf(v) > sf(0.0f) ? float(sf(1.0f) / sf(v)) : 0.0f; };
    const float k[3] = {inv(s.x), inv(s.y), inv(s.z)};
    for (int i = 0; i < 3; ++i)
      m.r[i] = {float(sf(k[i]) * sf(x->r[i].x)), float(sf(k[i]) * sf(x->r[i].y)), float(sf(k[i]) * sf(x->r[i].z)),
                x->r[i].w};
    m.r[3] = x->r[3];
  }
  *to_world = m;
  *to_local = Inverse(m);
}

void WallFrame(WallRunMove& d, WallRunWorld& w) {
  Mat4 x;
  Vec3 s;
  const bool ok = w.WallTransform(d.wall_handle, &x, &s);
  WallFrameOf(ok ? &x : nullptr, s, &d.to_world, &d.to_local);
}

bool HeadOn(const WallRunMove& d) {
  if (!(sf(0.8f) >= sf(d.vel_dir.y))) return false;
  sf x = d.w2a4.x, y = d.w2a4.y, z = d.w2a4.z;
  if (!d.f2f0) {
    sf m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
    sf s = sf(1.0f) / m;
    sf xs = x * s, ys = y * s, zs = z * s;
    sf l = sf(0.0f) < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : sf(0.0f);
    if (!(l >= sf(12.0f))) return false;
  }
  XZ f = NormXZ_MaxZ0X(d.enter_cam.r[2].x, d.enter_cam.r[2].z);
  // l398 and l3a4 (the wall normal of the last two frames) in world space, x and z only.
  const Vec4* W = d.to_world.r;
  const Vec3 a = d.l398, b = d.l3a4;
  sf ax = (sf(a.x) * sf(W[0].x) + sf(a.y) * sf(W[1].x)) + sf(a.z) * sf(W[2].x);
  sf az = (sf(W[0].z) * sf(a.x) + sf(W[1].z) * sf(a.y)) + sf(W[2].z) * sf(a.z);
  sf bx = (sf(b.x) * sf(W[0].x) + sf(b.y) * sf(W[1].x)) + sf(b.z) * sf(W[2].x);
  sf bz = (sf(b.x) * sf(W[0].z) + sf(b.y) * sf(W[1].z)) + sf(b.z) * sf(W[2].z);
  sf nx = d.normal.x, nz = d.normal.z;
  sf c1 = f.x * nx + f.z * nz, c2 = ax * f.x + az * f.z, c3 = f.x * bx + f.z * bz;
  if (fmin_sse(fmin_sse(c1, c2), c3) > sf(-0.5f)) return false;
  if (!(LenXZ_MaxZX(x, z) >= sf(0.1f))) return false;
  XZ v = NormXZ_MaxZ0X(x, z);
  sf e1 = v.z * nz + v.x * nx, e2 = az * v.z + ax * v.x, e3 = v.z * bz + v.x * bx;
  return !(fmin_sse(fmin_sse(e1, e2), e3) > sf(-0.5f));
}

void OnEnter(WallRunMove& d, const WallRunEnterRequest& q, WallRunWorld& w) {
  BaseOnEnter(d, q.f21, q.wall_ref, q.point, q.normal, w, [&] {
    WallFrame(d, w);
    ToWorld(d);
  });

  const Vec4* R = d.to_local.r;
  Vec3 mv;
  if (w.ManagerVelocity(&mv)) {
    d.vel = mv;
    sf x = mv.x, y = mv.y, z = mv.z;
    d.l_vel = {float((y * sf(R[1].x) + x * sf(R[0].x)) + z * sf(R[2].x)),
               float((x * sf(R[0].y) + y * sf(R[1].y)) + z * sf(R[2].y)),
               float((x * sf(R[0].z) + y * sf(R[1].z)) + z * sf(R[2].z))};
  }
  d.l_point = q.point;
  d.l338 = q.point;
  d.l368 = q.normal;
  d.l_vel_dir = q.vel_dir;
  d.time = q.time;
  d.cfg_sel1 = q.cfg_sel1 != 0;
  d.f2f0 = q.f2f0 != 0;
  d.f2f2 = q.f2f2 != 0;
  d.cfg_sel0 = w.AssistSelector();
  d.timer238 = q.timer238;
  d.f23c = q.timer238;
  d.reverse_time = q.reverse ? 2.0f : 0.0f;
  d.reverse = d.action_latch = sf(d.reverse_time) > sf(0.0001f);
  ToWorld(d);
  d.anim_start = q.anim_start != 0;
  d.anim_keep_clip = q.anim_keep_clip != 0;
  d.anim_override = q.anim_override;
  d.f1f8 = q.f1f8;
  const SpeedConfigs c = w.Configs(d.cfg_sel0, d.cfg_sel1);
  const WallRunConfig& cfg = *c.run;
  d.w2a4 = w.MoverVelocity();
  {
    sf x = d.w2a4.x, y = d.w2a4.y, z = d.w2a4.z;
    d.l298 = {float((x * sf(R[0].x) + y * sf(R[1].x)) + z * sf(R[2].x)),
              float((x * sf(R[0].y) + y * sf(R[1].y)) + z * sf(R[2].y)),
              float((x * sf(R[0].z) + y * sf(R[1].z)) + z * sf(R[2].z))};
  }

  // Entry speed from the mover velocity (optionally without its part along w374).
  sf vx = d.w2a4.x, vy = d.w2a4.y, vz = d.w2a4.z;
  if (q.flatten) {
    sf nx = d.w374.x, ny = d.w374.y, nz = d.w374.z;
    sf dp = (nx * vx + ny * vy) + nz * vz;
    vz = vz - dp * nz;
    vy = vy - dp * ny;
    vx = vx - dp * nx;
  }
  const Vec3 vd = d.vel_dir;
  sf sp = fmax_sse((vy * sf(vd.y) + vx * sf(vd.x)) + vz * sf(vd.z), sf(0.0f));
  if (sf(q.speed) > sf(0.0f)) {
    sp = q.speed;
  } else if (!(sf(0.5f) >= sf(vd.y))) {
    // Running up: the upward speed, plus the speed into the wall blended toward the full horizontal speed.
    sf a = fabs_bits(fmax_sse(vy, sf(0.0f)));
    sf h = fabs_bits(vz * sf(d.w374.z) + vx * sf(d.w374.x)) * sf(cfg.enter_into_scale);
    sf m = fmax_sse(fmax_sse(fabs_bits(vz), sf(0.0f)), fabs_bits(vx));
    sf s = sf(1.0f) / m;
    sf zs = s * vz, xs = s * vx;
    sf l = sf(0.0f) < m ? m * sqrt_ss(xs * xs + zs * zs) : sf(0.0f);
    sp = ((l - h) * sf(cfg.enter_side_blend) + h) + a;
  } else {
    sf ax = fabs_bits(vx);
    sf m = fmax_sse(ax, fabs_bits(vz));
    sf s = sf(1.0f) / m;
    sf zs = s * vz, xs = s * vx;
    sf l = sf(0.0f) < m ? sqrt_ss(xs * xs + zs * zs) * m : sf(0.0f);
    if (l > sf(0.1f)) {
      // The horizontal velocity keeps a fraction of its part along w374 that ramps with its angle to vel_dir.
      sf yz = vy - vy;
      sf m2 = fmax_sse(ax, fmax_sse(fabs_bits(vz), fabs_bits(yz)));
      Vec3 u = {float(vx), float(yz), float(vz)};
      if (m2 > sf(0.0f)) {
        sf s2 = sf(1.0f) / m2;
        sf a3 = s2 * vz, a4 = s2 * yz, a5 = s2 * vx;
        sf k = sf(1.0f) / sqrt_ss((a5 * a5 + a4 * a4) + a3 * a3);
        u = {float(k * a5), float(k * a4), float(k * a3)};
      }
      sf nx = d.w374.x, ny = d.w374.y, nz = d.w374.z;
      sf dp = (nx * vx + ny * yz) + nz * vz;
      sf a7 = nz * dp, a8 = ny * dp, a9 = vx - nx * dp;
      sf ang = sf(AngleBetween(d.vel_dir, u)) * sf(F(0x42652ee0));
      sf t = Ramp(float(ang), cfg.enter_angle_lo, cfg.enter_angle_hi);
      sf k = (sf(cfg.enter_keep_hi) - sf(cfg.enter_keep_lo)) * t + sf(cfg.enter_keep_lo);
      sf rz = (vz - a7) + k * a7;
      sf ry = (yz - a8) + k * a8;
      sf rx = (vx - a9) * k + a9;
      sf m3 = fmax_sse(fabs_bits(rx), fmax_sse(fabs_bits(rz), fabs_bits(ry)));
      sf s3 = sf(1.0f) / m3;
      sf zs3 = s3 * rz, ys3 = s3 * ry, xs3 = s3 * rx;
      sp = sf(0.0f) < m3 ? sqrt_ss((xs3 * xs3 + ys3 * ys3) + zs3 * zs3) * m3 : sf(0.0f);
    }
  }
  d.speed = float(fmax_sse(sf(q.min_speed), sp));

  {
    sf f = w.WallInfoF128();
    sf x = d.w2a4.x, y = d.w2a4.y, z = d.w2a4.z;
    sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
    sf s = sf(1.0f) / m;
    sf zs = s * z, ys = s * y, xs = s * x;
    sf lv = sf(0.0f) < m ? sqrt_ss((xs * xs + ys * ys) + zs * zs) * m : sf(0.0f);
    if (!(f >= sf(0.05f)) && (lv > sf(12.0f) || d.f2f0)) w.ImpactSound();
  }

  {
    sf x = d.w374.x, z = d.w374.z;
    sf m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), sf(0.0f)));
    if (m > sf(0.0f)) {
      sf s = sf(1.0f) / m;
      sf zs = s * z, xs = s * x;
      sf k = sf(1.0f) / sqrt_ss(xs * xs + zs * zs);
      z = k * zs;
      x = k * xs;
    }
    d.normal = {float(x), 0.0f, float(z)};
  }
  Vec3 src = d.normal;
  if (!(Finite(d.normal.x) && Finite(d.normal.z))) {
    const Vec4& r2 = ActorOrIdentity(w).r[2];
    src = {r2.x, r2.y, r2.z};
  }
  {
    sf x = src.x, y = src.y, z = src.z;
    d.l_normal = {float((x * sf(R[0].x) + y * sf(R[1].x)) + z * sf(R[2].x)),
                  float((x * sf(R[0].y) + y * sf(R[1].y)) + z * sf(R[2].y)),
                  float((y * sf(R[1].z) + x * sf(R[0].z)) + z * sf(R[2].z))};
  }
  d.w3ec = d.normal;
  d.l3e0 = d.l_normal;
  d.l398 = d.l_normal;
  d.l3a4 = d.l_normal;
  d.l380 = d.l368;
  d.l38c = d.l368;

  Input(d, 0.0f, w);
  const WallRunSpeedSetup S = SpeedSetup(d, c);
  sf sp2 = d.speed;
  sf tgt = fmin_sse(fmax_sse(sp2, sf(S.settle_min)), sf(S.settle_max));
  d.speed_target = float(tgt);
  sf gap = sf(S.f2c) - sf(S.total_max);
  sf t;
  if (fabs_bits(gap) > sf(0.0001f))
    t = Sat((sp2 - sf(S.total_max)) / gap);
  else if (!(sp2 >= sf(S.total_max)))
    t = 0.0f;
  else
    t = sf(S.total_max) < sp2 ? sf(1.0f) : sf(0.5f);
  d.settle_ramp = float((sf(S.f3c) - sf(S.f38)) * t + sf(S.f38));
  d.settle_hold = tgt < sp2 ? float((sf(S.f34) - sf(S.f30)) * t + sf(S.f30)) : 0.0f;
  d.settle_time = 0.0f;

  // The wall point moves along the normal toward the actor, by at least 0.33 fb0 and at most fb0.
  {
    const Vec3 P = w.Position(), p = d.point;
    sf dz = sf(P.z) - sf(p.z), dy = sf(P.y) - sf(p.y), dx = sf(P.x) - sf(p.x);
    sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
    sf qn = (nx * nx + ny * ny) + nz * nz;
    sf num = ((dx * nx) + (ny * dy)) + (nz * dz);
    sf s = sf(F(0x26901d7d)) < fabs_bits(qn) ? num / qn : sf(0.0f);
    sf ex = nx * s, ey = ny * s, ez = nz * s;
    sf dist = (ex * nx + ny * ey) + nz * ez;
    sf b0 = cfg.fb0;
    sf cl = fmin_sse(fmax_sse(b0 * sf(0.33f), dist), b0);
    d.point = {float(nx * cl + sf(p.x)), float(ny * cl + sf(p.y)), float(nz * cl + sf(p.z))};
    const Vec4& T = d.to_world.r[3];
    sf lz = sf(d.point.z) - sf(T.z), ly = sf(d.point.y) - sf(T.y), lx = sf(d.point.x) - sf(T.x);
    d.l_point = {float((ly * sf(R[1].x) + lx * sf(R[0].x)) + lz * sf(R[2].x)),
                 float((lx * sf(R[0].y) + ly * sf(R[1].y)) + lz * sf(R[2].y)),
                 float((ly * sf(R[1].z) + lx * sf(R[0].z)) + lz * sf(R[2].z))};
    d.l3c8 = d.l_point;
    d.w3d4 = d.point;
  }
  // Horizontal displacement from the point to the actor, without its part against the normal.
  {
    const Vec3 P = w.Position();
    sf dz = sf(P.z) - sf(d.point.z), dx = sf(P.x) - sf(d.point.x);
    d.disp = {float(dx), 0.0f, float(dz)};
    d.l_disp = {float(dz * sf(R[2].x) + dx * sf(R[0].x)), float(dz * sf(R[2].y) + dx * sf(R[0].y)),
                float(dz * sf(R[2].z) + dx * sf(R[0].z))};
    d.speed_angle = 0.0f;
    d.f418 = 0.0f;
    d.dist_vel = 0.0f;
    sf nx = d.normal.x, ny = d.normal.y, nz = d.normal.z;
    sf ey = d.disp.y, ez = d.disp.z;
    sf dp = (dx * nx + ny * ey) + nz * ez;
    if (!(dp >= sf(0.0f))) {
      sf zz = ez - dp * nz, yy = ey - dp * ny, xx = dx - dp * nx;
      d.disp = {float(xx), float(yy), float(zz)};
      d.l_disp = {float((yy * sf(R[1].x) + sf(R[0].x) * xx) + zz * sf(R[2].x)),
                  float((xx * sf(R[0].y) + yy * sf(R[1].y)) + zz * sf(R[2].y)),
                  float((xx * sf(R[0].z) + yy * sf(R[1].z)) + zz * sf(R[2].z))};
    }
  }
  w.ProbeSetWall(d.point, d.normal, d.disp);
  d.f21c = 0;
  w.Cache2d8Mode();
  d.enter_cam = w.CameraEnter(d.vel_dir);
  if (HeadOn(d)) {
    d.f2fc = F(0x3f19999a);
    d.f300 = 1;
    w.CameraSetE64();
  }
  if (sf(0.2f) > sf(w.EnterWallInfo(d.normal, d.vel_dir))) {
    d.timer220 = 0.75f;
    d.timer224 = 0.2f;
  }
  w.AbilityLock();
}

}  // namespace msm2::wallrun
