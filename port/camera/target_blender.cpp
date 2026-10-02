// Camera2::CameraTargetBlender: settings 0x3333540, update 0x33343f0, tracking step 0x3334c70.
#include <cmath>

#include "camutil.h"
#include "msm2/camera_target.h"

namespace msm2::camera {
using detail::F;
using detail::sqrt_ss;

namespace {

float mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
float ab(float a) { return std::fabs(a); }            // vandps 0x7fffffff

// 0x3114bd0(t, a, b): Hermite blend with tangents Sin((1-a)*pi/4) and Sin((1-b)*pi/4).
float Hermite(float t, float a, float b) {
  const float one = F(0x3f800000), q = F(0x3f490fdb);
  float t2 = t * t, t3 = t2 * t;
  float s0 = Sin((one - a) * q), s1 = Sin((one - b) * q);
  return s1 * (t3 - t2) + (((t3 - (t2 + t2)) + t) * s0 + (t2 * F(0x40400000) - (t3 + t3)));
}

// 0x3334c70(b, dt, target).
void Track(CameraTargetBlender& b, const CameraTargetGame& g) {
  const float dt = g.dt, zero = 0.0f, one = F(0x3f800000), neg1 = F(0xbf800000), tiny = F(0x26901d7d);
  b.pos.x = g.offset.x + b.pos.x;
  b.pos.y = g.offset.y + b.pos.y;
  b.pos.z = g.offset.z + b.pos.z;
  const Vec4& tp = g.mat.r[3];
  float dx = tp.x - b.pos.x, dz = tp.z - b.pos.z, dy = tp.y - b.pos.y;
  const Vec3 u = Norm(g.up);

  // Actor forward without its up component (the target's forward when nearly parallel), and right = up x fwd.
  const Vec4& af = g.actor.r[2];
  float fdot = af.x * u.x + af.y * u.y + af.z * u.z;
  Vec3 fw{af.x - u.x * fdot, af.y - fdot * u.y, af.z - fdot * u.z};
  if (ab(fdot) > F(0x3f7fbe77)) fw = {g.mat.r[2].x, g.mat.r[2].y, g.mat.r[2].z};
  fw = Norm(fw);
  const Vec3 lf = Norm(Vec3{fw.z * u.y - fw.y * u.z, fw.x * u.z - fw.z * u.x, fw.y * u.x - fw.x * u.y});

  // Actor -> target offset without its up component: direction and length.
  const Vec4& ap = g.actor.r[3];
  float hx = tp.x - ap.x, hy = tp.y - ap.y, hz = tp.z - ap.z;
  float hd = hy * u.y + hx * u.x + hz * u.z;
  hx = hx - hd * u.x;
  hz = hz - hd * u.z;
  hy = hy - hd * u.y;
  float hax = ab(hx), hayz = mx(ab(hz), ab(hy)), hm = mx(hax, hayz);
  float qy = hy / hm, qz = hz / hm, qx = hx / hm;
  float hs = sqrt_ss(qy * qy + qx * qx + qz * qz), hlen = hs * hm;
  Vec3 hdir;
  if (!((zero < hm ? hlen : zero) >= F(0x38d1b717))) {
    hdir = {g.mat.r[2].x, g.mat.r[2].y, g.mat.r[2].z};
    hlen = zero;
  } else if (mx(hax, hayz) > zero) {
    float k = one / hs;
    hdir = {k * qx, k * qy, k * qz};
  } else {
    hdir = {hx, hy, hz};
    hlen = zero;
  }
  float fhd = hdir.y * fw.y + fw.x * hdir.x + hdir.z * fw.z;

  b.sz_left_pos = b.sz_left_neg = b.sz_fwd_near = b.sz_fwd_far = 0;
  float d13 = dx, d14 = dy, d15 = dz;
  if (!b.sz_left_on || !(hlen > zero)) {
    b.sz_left_pos = b.sz_left_neg = 1;
  } else {
    float ang = AngleBetween(fw, hdir);
    const Vec4& ar = g.actor.r[0];
    float rr = ar.x * ar.x + ar.y * ar.y + ar.z * ar.z;
    float rd = ar.x * dx + dy * ar.y + dz * ar.z;
    float k = tiny < ab(rr) ? rd / rr : zero;
    float ppx = ar.x * k, ppz = ar.z * k, ppy = ar.y * k;
    float plen = Len(Vec3{ppx, ppy, ppz});
    d13 = dx - ppx;
    d14 = dy - ppy;
    d15 = dz - ppz;
    float excess = plen - crt_tanf(b.sz_left_min) * hlen;
    float rp = ar.y * ppy + ar.x * ppx + ar.z * ppz;
    float sgn = zero <= rp ? one : neg1;
    if (excess > zero) {
      float lo = b.sz_left_min, range = b.sz_left_max - lo, w;
      if (ab(range) > F(0x38d1b717))
        w = mn(mx((ang - lo) / range, zero), one);
      else if (!(ang >= lo))
        w = zero;
      else
        w = lo < ang ? one : F(0x3f000000);
      float h = Hermite(w, one, one);
      bool full = h == one;
      b.sz_left_pos = full && sgn > zero;
      b.sz_left_neg = full && sgn < zero;
      float c = sgn * excess * h;
      d13 = d13 + ar.x * c;
      d15 = d15 + ar.z * c;
      d14 = d14 + ar.y * c;
    }
  }

  if (!b.sz_fwd_on) {
    b.sz_fwd_near = b.sz_fwd_far = 1;
  } else {
    float ff = fw.y * fw.y + fw.x * fw.x + fw.z * fw.z;
    float fd = fw.x * d13 + d14 * fw.y + d15 * fw.z;
    float q = tiny < ab(ff) ? fd / ff : zero;
    d13 = d13 - q * fw.x;
    d14 = d14 - q * fw.y;
    d15 = d15 - q * fw.z;
    float sd = zero <= fhd ? hlen : -hlen;
    if (sd > b.sz_fwd_max) {
      float c = sd - b.sz_fwd_max;
      d13 = fw.x * c + d13;
      d15 = fw.z * c + d15;
      d14 = fw.y * c + d14;
      b.sz_fwd_far = 1;
    } else if (!(sd >= b.sz_fwd_min)) {
      float c = sd - b.sz_fwd_min;
      d13 = fw.x * c + d13;
      d15 = fw.z * c + d15;
      d14 = fw.y * c + d14;
      b.sz_fwd_near = 1;
    }
  }

  // The lag split into up (dv), forward (df) and the rest (dl).
  float uu = u.y * u.y + u.x * u.x + u.z * u.z;
  float ud = u.x * d13 + d14 * u.y + d15 * u.z;
  float v = tiny < ab(uu) ? ud / uu : zero;
  float dvx = v * u.x, dvy = v * u.y, dvz = v * u.z;
  float ff2 = fw.y * fw.y + fw.x * fw.x + fw.z * fw.z;
  float fd2 = fw.x * d13 + d14 * fw.y + d15 * fw.z;
  float w2 = tiny < ab(ff2) ? fd2 / ff2 : zero;
  float dfx = w2 * fw.x, dfy = w2 * fw.y, dfz = w2 * fw.z;
  float dlx = (d13 - dvx) - dfx, dly = (d14 - dvy) - dfy, dlz = (d15 - dvz) - dfz;

  // How much the target moves backwards (horizontal velocity against the forward axis).
  const Vec3& tv = g.vel;
  Vec3 vd;
  if (!(tv.x * tv.x + tv.z * tv.z >= F(0x3a83126f))) {
    vd = fw;
  } else {
    float m = mx(mx(ab(tv.z), zero), ab(tv.x));
    if (m > zero) {
      float s = one / m, sy = s * zero, sx = tv.x * s, sz = tv.z * s;
      float k = one / sqrt_ss(sy * sy + sx * sx + sz * sz);
      vd = {k * sx, k * sy, k * sz};
    } else {
      vd = {tv.x, zero, tv.z};
    }
  }
  float vf = vd.y * fw.y + vd.x * fw.x + vd.z * fw.z;
  float back = vf > zero ? zero : ab(vf);

  float lenV = Len(Vec3{dvx, dvy, dvz});
  float lenL = float(Len_MaxYZX(Vec3{dlx, dly, dlz}));
  float lenF = float(Len_MaxYZX(Vec3{dfx, dfy, dfz}));
  float a2 = (b.back_damp - b.fwd_damp) * back + b.fwd_damp;
  float a1 = (b.back_gain - b.fwd_gain) * back + b.fwd_gain;
  const float none = F(0x7149f2ca);
  float fg = b.ovr_fwd_gain == none ? a1 : b.ovr_fwd_gain;
  float fdm = b.ovr_fwd_damp == none ? a2 : b.ovr_fwd_damp;
  float lg = b.ovr_left_gain == none ? b.left_gain : b.ovr_left_gain;
  float ld = b.ovr_left_damp == none ? b.left_damp : b.ovr_left_damp;

  float mvs, mls, mfs, vrest;
  if (b.signed_axes) {
    float sv = u.x * dvx + dvy * u.y + dvz * u.z;
    float sl = d13 * lf.x + d14 * lf.y + d15 * lf.z;
    float sfw = d13 * fw.x + d14 * fw.y + d15 * fw.z;
    if (b.vel_sign) {
      b.up_vel = zero <= sv ? ab(b.up_vel) : -ab(b.up_vel);
      b.left_vel = zero <= sl ? ab(b.left_vel) : -ab(b.left_vel);
      b.fwd_vel = zero <= sfw ? ab(b.fwd_vel) : -ab(b.fwd_vel);
    }
    auto sg = [&](float x) { return zero <= x ? one : neg1; };
    if (b.reset_on_cross && sg(b.up_vel) == sg(sv)) b.up_vel = zero;
    float r1 = SpringStep(sv, zero, &b.up_vel, b.up_gain, b.up_damp, neg1, dt);
    mvs = sv - r1;
    vrest = ab(r1);
    if (b.reset_on_cross && sg(b.left_vel) == sg(sl)) b.left_vel = zero;
    float r2 = SpringStep(sl, zero, &b.left_vel, lg, ld, neg1, dt);
    mls = sl - r2;
    if (b.reset_on_cross && sg(b.fwd_vel) == sg(sfw)) b.fwd_vel = zero;
    float r3 = SpringStep(sfw, zero, &b.fwd_vel, fg, fdm, neg1, dt);
    mfs = sfw - r3;
  } else {
    float rV = SpringStep(zero, lenV, &b.up_vel, b.up_gain, b.up_damp, neg1, dt);
    float rL = SpringStep(zero, lenL, &b.left_vel, lg, ld, neg1, dt);
    float rF = SpringStep(zero, lenF, &b.fwd_vel, fg, fdm, neg1, dt);
    vrest = lenV - rV;
    if (b.catchup > F(0x38d1b717)) {
      float c = b.catchup;
      rV = rV + c * vrest;
      float tl = (lenL - rL) * c, tf = (lenF - rF) * c;
      rF = rF + tf;
      rL = rL + tl;
      vrest = lenV - rV;
      if (dt >= F(0x38d1b717)) {
        b.up_vel = rV / dt;
        b.left_vel = rL / dt;
        b.fwd_vel = rF / dt;
      } else {
        b.up_vel = b.left_vel = b.fwd_vel = zero;
      }
    }
    float lead = fw.y * b.to_target.y + fw.x * b.to_target.x + fw.z * b.to_target.z + dt * b.lead;
    float fmove = mx(lenF - lead, rF);
    float idt = F(0x2edbe6ff) < ab(dt) ? one / dt : zero;
    b.fwd_vel = idt * fmove;
    mvs = rV;
    mls = rL;
    mfs = fmove;
  }

  // Falling target: the up lag catches up with the target's vertical motion after fall_delay.
  float uv = u.y * tv.y + u.x * tv.x + u.z * tv.z;
  if (b.fall_on && !(uv >= F(0xc0a00000))) {
    b.fall_time = dt + b.fall_time;
    if (b.fall_time > b.fall_delay) mvs = mvs + ab(mn(ab(ud - uv * dt), vrest) - vrest);
  } else {
    b.fall_time = zero;
  }

  float mvx, mvy, mvz, mlx, mly, mlz, mfx, mfy, mfz;
  if (b.signed_axes) {
    float k = mvs / sqrt_ss(uu);
    float ll = lf.x * lf.x + lf.y * lf.y + lf.z * lf.z;
    float fq = fw.y * fw.y + fw.x * fw.x + fw.z * fw.z;
    float kl = mls / sqrt_ss(ll), kf = mfs / sqrt_ss(fq);
    bool a = uu < tiny, l = ll < tiny, f = fq < tiny;
    mvx = a ? mvs : u.x * k;
    mvy = a ? zero : u.y * k;
    mvz = a ? zero : u.z * k;
    mlx = l ? mls : kl * lf.x;
    mly = l ? zero : kl * lf.y;
    mlz = l ? zero : kl * lf.z;
    mfx = f ? mfs : kf * fw.x;
    mfy = f ? zero : kf * fw.y;
    mfz = f ? zero : fw.z * kf;
  } else {
    float vq = dvx * dvx + dvy * dvy + dvz * dvz;
    float k = mvs / sqrt_ss(vq);
    float lq = dlx * dlx + dly * dly + dlz * dlz;
    float fq = dfx * dfx + dfy * dfy + dfz * dfz;
    float kl = mls / sqrt_ss(lq), kf = mfs / sqrt_ss(fq);
    bool a = vq < tiny, l = lq < tiny, f = fq < tiny;
    mvx = a ? mvs : dvx * k;
    mvy = a ? zero : dvy * k;
    mvz = a ? zero : dvz * k;
    mlx = l ? mls : kl * dlx;
    mly = l ? zero : kl * dly;
    mlz = l ? zero : kl * dlz;
    mfx = f ? mfs : kf * dfx;
    mfy = f ? zero : kf * dfy;
    mfz = f ? zero : kf * dfz;
  }
  float px = ((mvx + b.pos.x) + mlx) + mfx;
  float py = ((mvy + b.pos.y) + mly) + mfy;
  float pz = ((mvz + b.pos.z) + mlz) + mfz;
  b.pos = {px, py, pz};
  b.to_target = {tp.x - px, tp.y - py, tp.z - pz};
  b.delta = {(mvx + mlx) + mfx, (mvy + mly) + mfy, (mvz + mlz) + mfz};
}

}  // namespace

void CameraTargetBlender_Apply(CameraTargetBlender& b, const CameraTargetTrackData& d, bool snap) {
  b.back_gain = d.TrackBackGain;
  b.back_damp = d.TrackBackDamp;
  b.left_gain = d.TrackLeftGain;
  b.left_damp = d.TrackLeftDamp;
  b.sz_fwd_min = d.SafeZoneForwardDistMin;
  b.sz_fwd_max = d.SafeZoneForwardDistMax;
  b.sz_fwd_on = d.SafeZoneForwardEnabled != 0;
  b.sz_left_min = d.SafeZoneLeftAngleMin;
  b.sz_left_max = d.SafeZoneLeftAngleMax;
  b.sz_left_on = d.SafeZoneLeftEnabled != 0;
  b.left_gain_cfg = d.TrackLeftGain;
  b.left_damp_cfg = d.TrackLeftDamp;
  b.up_gain_cfg = d.TrackUpGain;
  b.up_damp_cfg = d.TrackUpDamp;
  b.fwd_gain_cfg = d.TrackForwardGain;
  b.fwd_damp_cfg = d.TrackForwardDamp;
  b.fwd_damp_tgt = d.TrackForwardDamp;
  b.up_gain_tgt = d.TrackUpGain;
  b.up_damp_tgt = d.TrackUpDamp;
  b.fwd_gain_tgt = d.TrackForwardGain;
  if (snap) {
    b.up_gain = d.TrackUpGain;
    b.up_damp = d.TrackUpDamp;
    b.fwd_gain = d.TrackForwardGain;
    b.fwd_damp = d.TrackForwardDamp;
  }
}

Vec3 CameraTargetBlender_Update(CameraTargetBlender& b, const CameraTargetGame& g) {
  const float dt = g.dt, zero = 0.0f, one = F(0x3f800000), eps = F(0x38d1b717);
  b.delta = {zero, zero, zero};
  if (!g.has_target) return b.pos;
  if (!g.hold_req && !b.snap && !b.hold && !g.debug) {
    b.up_damp = ExpDecay(b.up_damp, b.up_damp_tgt, F(0xc0800000), dt);
    b.up_gain = ExpDecay(b.up_gain, b.up_gain_tgt, F(0xc0800000), dt);
    b.fwd_damp = ExpDecay(b.fwd_damp, b.fwd_damp_tgt, F(0xc0200000), dt);
    b.fwd_gain = ExpDecay(b.fwd_gain, b.fwd_gain_tgt, F(0xc0200000), dt);
    Track(b, g);
    b.reset_on_cross = b.vel_sign = 0;
  } else {
    Vec3 p = g.pos;
    if (b.hold) {
      const Mat4& M = g.mat;
      const Vec3& o = b.hold_offset;
      p.x = o.y * M.r[1].x + o.x * M.r[0].x + o.z * M.r[2].x + p.x;
      p.y = o.y * M.r[1].y + o.x * M.r[0].y + o.z * M.r[2].y + p.y;
      p.z = o.y * M.r[1].z + o.x * M.r[0].z + o.z * M.r[2].z + p.z;
    }
    if (b.snap_vel) {
      float dx = p.x - b.pos.x, dy = p.y - b.pos.y, dz = p.z - b.pos.z;
      const Vec3& vv = g.up;
      const Vec4& a = g.actor.r[2];
      float dot = a.x * vv.x + a.y * vv.y + a.z * vv.z;
      Vec3 f = Norm(Vec3{a.x - vv.x * dot, a.y - vv.y * dot, a.z - vv.z * dot});
      Vec3 c = Norm(Vec3{vv.y * f.z - vv.z * f.y, vv.z * f.x - vv.x * f.z, vv.x * f.y - f.x * vv.y});
      if (dt > eps) {
        float idt = one / dt;
        b.up_vel = (vv.x * dx + dy * vv.y + vv.z * dz) * idt;
        b.left_vel = (c.y * dy + c.x * dx + c.z * dz) * idt;
        b.fwd_vel = (f.y * dy + f.x * dx + f.z * dz) * idt;
        if (!b.signed_axes) {
          b.up_vel = ab(b.up_vel);
          b.left_vel = ab(b.left_vel);
          b.fwd_vel = ab(b.fwd_vel);
        }
      }
    }
    b.pos = p;
    b.to_target = {zero, zero, zero};
    b.snap = b.snap_vel = 0;
    b.hold = 0;
  }
  b.catchup_hold = mx(b.catchup_hold - dt, zero);
  if (b.catchup_hold < eps) b.catchup = b.catchup_time < eps ? zero : mx(b.catchup - dt / b.catchup_time, zero);
  if (b.hold_offset_decay) {
    b.hold = 1;
    if (b.hold_offset_rate > eps) b.hold_offset = MoveTowardsV(b.hold_offset, Vec3{zero, zero, zero}, b.hold_offset_rate, dt);
  }
  b.lead_t = mn(dt * b.lead_rate + b.lead_t, one);
  b.lead = (b.lead_to - b.lead_from) * b.lead_t + b.lead_from;
  return b.pos;
}

void CameraTargetBlender_SetUp(CameraTargetBlender& b, float gain, float damp, bool snap) {
  b.up_gain_tgt = gain;
  b.up_damp_tgt = damp;
  if (snap) {
    b.up_gain = gain;
    b.up_damp = damp;
  }
}

void CameraTargetBlender_ResetUp(CameraTargetBlender& b, bool snap) {
  CameraTargetBlender_SetUp(b, b.up_gain_cfg, b.up_damp_cfg, snap);
}

void CameraTargetBlender_ResetForward(CameraTargetBlender& b, bool snap) {
  b.fwd_gain_tgt = b.fwd_gain_cfg;
  b.fwd_damp_tgt = b.fwd_damp_cfg;
  if (snap) {
    b.fwd_gain = b.fwd_gain_cfg;
    b.fwd_damp = b.fwd_damp_cfg;
  }
}

void CameraTargetBlender_SetOverrides(CameraTargetBlender& b, float gain, float damp) {
  b.ovr_fwd_gain = gain;
  b.ovr_fwd_damp = damp;
  b.ovr_left_gain = gain;
  b.ovr_left_damp = damp;
}

void CameraTargetBlender_SetLeftOverride(CameraTargetBlender& b, float gain, float damp) {
  b.ovr_left_gain = gain;
  b.ovr_left_damp = damp;
}

void CameraTargetBlender_Lead(CameraTargetBlender& b, float to, float time) {
  const float one = F(0x3f800000);
  b.lead_to = mx(to, 0.0f);
  b.lead_from = b.lead;
  if (!(time >= F(0x3a83126f))) {
    b.lead = to;
    b.lead_t = one;
    b.lead_rate = one;
  } else {
    b.lead_t = 0.0f;
    b.lead_rate = one / time;
  }
}

void CameraTargetBlender_ResetOnCross(CameraTargetBlender& b) { b.reset_on_cross = 1; }

void CameraTargetBlender_SetPos(CameraTargetBlender& b, const Vec3& p) { b.pos = p; }

void CameraTargetBlender_SetSignedAxes(CameraTargetBlender& b, bool on) { b.signed_axes = on; }

void CameraTargetBlender_Catchup(CameraTargetBlender& b, float hold, float time) {
  b.catchup_hold = hold;
  b.catchup_time = time;
  b.catchup = F(0x3f800000);
}

void CameraTargetBlender_Snap(CameraTargetBlender& b, bool vel) {
  b.snap = 1;
  b.snap_vel = vel;
}

void CameraTargetBlender_Hold(CameraTargetBlender& b, float time) {
  b.hold = 1;
  b.hold_offset_decay = 1;
  const float zero = 0.0f;
  if (!(time >= zero)) {
    b.hold_offset_rate = F(0xbf800000);
    return;
  }
  if (!(time >= F(0x3a83126f))) {
    b.hold_offset_rate = F(0x7149f2ca);
    return;
  }
  const Vec3& o = b.hold_offset;
  const float m = fmax_sse(fmax_sse(fabs_bits(o.z), fabs_bits(o.y)), fabs_bits(o.x));
  const float k = F(0x3f800000) / m;
  const float x = o.x * k, y = o.y * k, z = o.z * k;
  const float len = zero < m ? sqrt_ss((y * y + x * x) + z * z) * m : zero;
  b.hold_offset_rate = len / time;
}

void CameraTargetBlender_HoldRelease(CameraTargetBlender& b) {
  b.hold = 0;
  b.hold_offset_decay = 0;
}

}  // namespace msm2::camera
