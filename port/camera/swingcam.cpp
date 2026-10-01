// SwingCam module sub-updates (HeroCameraManager +0xc98). Ported from the disassembly of
// Spider-Man2.exe v1.131.0.0; docs/re/swing-camera.md section 3.
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/camera.h"

namespace msm2::camera {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
// vxorps with -0.0.
inline float neg_bits(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
constexpr float kDeg2Rad = 0.017453292f;  // 0x3c8efa35

// vpcmpeqd(flag, 0) + vblendvps: `flag ? a : b` on a byte flag.
inline float sel(uint8_t flag, float a, float b) { return flag ? a : b; }

// ucomiss + jne: ordered and not equal.
inline bool ne(float a, float b) { return a < b || a > b; }

// Inline (x, z) robust length with the vmaxss(|x|, |z|) order used in 0xf75120 / 0xf76160.
inline float len_xz(float x, float z) {
  float m = fmax_sse(fabs_bits(x), fabs_bits(z));
  float s = 1.0f / m;
  float a = x * s, b = z * s;
  float r = sqrt_ss(b * b + a * a) * m;
  return 0.0f < m ? r : 0.0f;
}

// Inline ramp with a degenerate-range case: Sat((x - lo) / (hi - lo)), or 0 / 0.5 / 1 when hi ~= lo.
float ramp_eps(float x, float lo, float hi) {
  float r = hi - lo;
  if (fabs_bits(r) > F(0x38d1b717)) return Sat((x - lo) / r);
  if (!(x >= lo)) return 0.0f;
  return lo < x ? 1.0f : 0.5f;
}

}  // namespace

// ---- 0xf75120 FOV -----------------------------------------------------------------------------------
void SwingCam_Fov(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg) {
  if (!active) return;
  const SwingCameraFOVData* F_ = &cfg.FOVData;
  if (m.wingsuit && cfg.WingsuitData.CustomizeFOVData) F_ = &cfg.WingsuitData.WingsuitFOVData;
  float cur = m.fov;
  float base = F_->FOVBase;
  if (!(cur >= 0.0f)) {
    m.fov = base;
    cur = base;
  }
  float target, out;
  if (m.dive) {
    target = base + cfg.DiveData.FOVBoost;
    out = SpringStep(cur, target, &m.fov_vel, F_->BlendUpGain, F_->BlendUpDamp, cfg.DiveData.FOVSpeed, dt);
  } else {
    if (m.swing_start && m.from_dive) {
      m.fov_dive_scale = 3.0f;
      m.fov_dive_t0 = F(0x3ecccccd);  // 0.4
      m.fov_dive_len = 1.0f;
      m.fov_dive_time = 0.0f;
    }
    uint32_t flags = m.ovr_flags;
    float boost;
    if (flags & 4) {
      boost = m.fov_boost_ovr;
    } else {
      float t = Ramp(len_xz(m.vel.x, m.vel.z), F_->FOVBoostSpeedMin, F_->FOVBoostSpeedMax);
      boost = t * (F_->FOVBoostMax - F_->FOVBoostMin) + F_->FOVBoostMin;
    }
    target = boost + base;
    float gain, damp, speed;
    if (target > cur) {
      gain = F_->BlendUpGain, damp = F_->BlendUpDamp, speed = F_->BlendUpSpeed;
    } else {
      gain = F_->BlendDownGain, damp = F_->BlendDownDamp, speed = F_->BlendDownSpeed;
    }
    float s = 1.0f;
    if (m.was_active && target > cur) {
      float sc = m.fov_dive_scale;
      if (sc != 1e30f) {
        m.fov_dive_time = dt + m.fov_dive_time;
        float t = Ramp(m.fov_dive_time, m.fov_dive_t0, m.fov_dive_t0 + m.fov_dive_len);
        float u = 1.0f - t;
        s = (sc - 1.0f) * u + 1.0f;
        m.fov_dive_scale = u < F(0x38d1b717) ? 1e30f : sc;
      }
    } else {
      m.fov_dive_scale = 1e30f;
    }
    gain = gain * s;
    speed = speed * s;
    if (flags & 8) {
      gain = m.fov_gain_ovr, damp = m.fov_damp_ovr, speed = m.fov_speed_ovr;
    }
    out = SpringStep(cur, target, &m.fov_vel, gain, damp, speed, dt);
  }
  m.fov = m.was_active ? out : target;
}

// ---- 0xf76160 X offset ------------------------------------------------------------------------------
void SwingCam_XOffset(SwingCam& m, float dt, bool, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w) {
  float target, gain, damp, speed;
  if (m.swinging) {
    const SwingCameraXOffsetData& X = m.wingsuit ? cfg.WingsuitData.XOffsetData : cfg.XOffsetData;
    float sp = Sat((len_xz(m.swing_vel.x, m.swing_vel.z) - 6.0f) * 0.25f);
    float turn = w.has_swing ? w.swing_turn_rate : 0.0f;
    float f = Ramp(fabs_bits(turn), X.TurnSpeedMin, X.TurnSpeedMax) * X.XOffsetMax;
    float sgn = (0.0f <= turn) ? f : -f;
    target = sgn * sp + X.XOffsetBase;
    gain = X.Gain, damp = X.Damp, speed = X.Speed;
  } else if (!m.wingsuit) {
    target = 0.0f;
    gain = cfg.XOffsetData.Gain, damp = cfg.XOffsetData.Damp, speed = cfg.XOffsetData.Speed;
  } else {
    const SwingCameraXOffsetData& X = cfg.WingsuitData.XOffsetData;
    float turn = 0.0f, sp;
    if (w.has_glide) {
      turn = w.glide_turn;
      sp = len_xz(w.glide_vel.x, w.glide_vel.z);
    } else {
      sp = len_xz(m.vel.x, m.vel.z);
    }
    const float k = Sat((sp - F(0x41200000)) * F(0x3dcccccd));
    const float f = Ramp(fabs_bits(turn), X.TurnSpeedMin, X.TurnSpeedMax) * X.XOffsetMax;
    float v = ((0.0f <= turn) ? f : -f) * k;
    float s = 1.0f;
    if (w.has_glide && !(w.glide_774 >= F(0x3f19999a)) && (w.glide_state == 1 || w.glide_state == 2)) {
      const float l = Ramp(w.glide_774, F(0x3e800000), F(0x3f19999a));
      const float e = w.glide_state == 1 ? F(0xbf266666) : F(0x3f266666);
      v = (v - e) * l + e;
      s = F(0x40a00000) - l * F(0x40800000);
    }
    target = v + X.XOffsetBase;
    gain = s * X.Gain, damp = X.Damp / s, speed = s * X.Speed;
  }
  float out = SpringStep(m.x, target, &m.x_vel, gain, damp, speed, dt);
  m.x = sel(m.was_active, out, target);
}

// ---- 0xf76630 Y offset ------------------------------------------------------------------------------
static float half_cos_pi(float t) { return (1.0f - Cos(t * F(0x40490fdb))) * 0.5f; }  // 0xf2f3b0

void SwingCam_YOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg) {
  if (!active) return;
  const SwingCameraYOffsetData& Y = cfg.YOffsetData;
  if (m.swing_start) {
    m.y_first_half = 1;
    m.y_rising = 0.0f < m.vel.y;
  }
  uint8_t rising = m.y_rising;
  if (rising) {
    float c = crt_cosf(m.swing_angle * kDeg2Rad);
    m.y_start = m.y_raw;
    m.y_cos_start = c;
    m.swing_time = 0.0f;
    if (-2.0f > m.vel.y) {
      m.y_rising = 0;
      rising = 0;
    }
  }
  float target, gain, damp, speed;
  float dts = dt;
  if (m.swinging) {
    float s4 = Sat((Len(m.vel) - 4.0f) * 0.25f);
    float a_raw = m.swing_angle_raw, a = m.swing_angle;
    float trough = Y.YOffsetTrough;
    float c = Sat(fabs_bits(90.0f - a) * 0.05f);
    float tr = (1.0f - c) * (1.0f - s4) * (0.5f - trough) + trough;
    float a360 = a_raw < 0.0f ? a_raw + 360.0f : a_raw;
    if (!(a_raw >= 90.0f) && m.y_first_half) {
      if (rising) {
        if (0.0f >= m.jump_hold_time) {
          gain = Y.UpSwingGain, damp = Y.UpSwingDamp, speed = Y.UpSwingSpeed;
          target = m.y_raw;
        } else {
          gain = cfg.SwingJumpData.BlendGain, damp = cfg.SwingJumpData.BlendDamp, speed = cfg.SwingJumpData.BlendSpeed;
          target = m.jump_hold_y;
        }
      } else {
        float t = Ramp(crt_cosf(a * kDeg2Rad), 0.0f, 1.0f);
        gain = Y.DownSwingGain, damp = Y.DownSwingDamp, speed = Y.DownSwingSpeed;
        m.jump_hold_time = -1.0f;
        target = t * (Y.YOffsetStart - tr) + tr;
      }
    } else if (m.from_dive && a360 > 145.0f) {
      float b = (Y.YOffsetPeak - tr) * F(0x3f51b3f3) + tr;  // 0.819152 = cos(35 deg)
      float t = Ramp(a360, 145.0f, 225.0f);
      gain = Y.UpSwingGain, damp = Y.UpSwingDamp, speed = Y.UpSwingSpeed;
      m.y_first_half = 0;
      target = t * (0.8f - b) + b;
    } else {
      float c2 = fabs_bits(crt_cosf(a * kDeg2Rad));
      gain = Y.UpSwingGain, damp = Y.UpSwingDamp, speed = Y.UpSwingSpeed;
      m.y_rising = 0;
      m.y_first_half = 0;
      target = c2 * (Y.YOffsetPeak - tr) + tr;
    }
    dts = dt * (Sat((m.swing_time - F(0x3e4ccccd)) * F(0x40555555)) * F(0x3f59999a) + F(0x3e19999a));
  } else if (m.ws_ramp >= 1.0f) {
    if (0.0f >= m.jump_hold_time) {
      gain = Y.UpSwingGain, damp = Y.UpSwingDamp, speed = Y.UpSwingSpeed;
      target = m.wingsuit ? cfg.WingsuitData.WingsuitFollowHeight : cfg.StandardFollowHeight;
    } else {
      gain = cfg.SwingJumpData.BlendGain, damp = cfg.SwingJumpData.BlendDamp, speed = cfg.SwingJumpData.BlendSpeed;
      target = m.jump_hold_y;
    }
  } else {
    float r = fmin_sse(dt * F(0x3eb08d3d) + m.ws_ramp, 1.0f);  // dt / 2.9
    m.ws_ramp = r;
    m.jump_hold_time = 0.0f;
    if (r >= F(0x3e9ee583)) {  // 0.3103448 = 0.9 / 2.9
      float g = half_cos_pi(Ramp(r, F(0x3e9ee583), 1.0f));
      float lo = m.ws_ramp_amp * -0.7f;
      target = (cfg.WingsuitData.WingsuitFollowHeight - lo) * g + lo;
      gain = -1.5f, damp = -30.0f, speed = 2.0f;
    } else {
      float g = half_cos_pi(Ramp(r, 0.0f, F(0x3e8469ee)));  // 0.258621 = 0.75 / 2.9
      target = m.ws_ramp_amp * -0.7f * g;
      gain = -2.0f, damp = -20.0f, speed = 3.0f;
    }
  }
  float out = SpringStep(m.y_raw, target, &m.y_vel, gain, damp, speed, dts);
  m.y_raw = sel(m.was_active, out, target);

  const SwingCameraDiveData& D = cfg.DiveData;
  float fovT = Sat((m.fov_out - 80.0f) * F(0x3d088889));
  float k = sel(m.dive, 1.3f, 0.7f);
  float base = (1.3f - k) * fovT + k;
  float dtgt = m.dive ? Ramp(m.dive_time, D.TimeMin, D.TimeMax) : 0.0f;
  float rate = m.dive ? D.YOffsetInSpeed : D.YOffsetOutSpeed;
  float dy = MoveTowards(m.dive_y, dtgt, rate, dts);
  m.dive_y = sel(m.was_active, dy, dtgt);
  float ydive = (D.YOffsetMax - base) * m.dive_y + base;
  float wgt = crt_powf(Sat(NegElev(Vec3{m.cam_mat.r[2].x, m.cam_mat.r[2].y, m.cam_mat.r[2].z}) * F(0x3f3758b3) - 0.125f),
                       F(0x3f666666));
  m.y = wgt * (ydive - m.y_raw) + m.y_raw;
}

// ---- 0xf76cf0 Z offset ------------------------------------------------------------------------------
void SwingCam_ZOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg) {
  if (!active) return;
  uint32_t flags = m.ovr_flags;
  bool ws = m.wingsuit;
  const SwingCameraZOffsetData& Z = ws ? cfg.WingsuitData.ZOffsetData : cfg.ZOffsetData;
  const SwingCameraDiveData& D = cfg.DiveData;
  float tgt;
  if (m.dive) {
    float t = Ramp(m.dive_time, D.TimeMin, D.TimeMax);
    tgt = t * (D.ZOffsetMax - D.ZOffsetMin) + D.ZOffsetMin;
  } else {
    float sp;
    if (ws) {
      float ax = fabs_bits(m.vel.x), ay = fabs_bits(m.vel.y), az = fabs_bits(m.vel.z);
      float mx = fmax_sse(fmax_sse(az, ay), ax);
      float s = 1.0f / mx;
      float a = s * m.vel.x, b = s * m.vel.y, c = s * m.vel.z;
      float r = sqrt_ss(b * b + a * a + c * c) * mx;
      sp = 0.0f < mx ? r : 0.0f;
    } else {
      sp = len_xz(m.vel.x, m.vel.z);
    }
    float t = Ramp(sp, Z.ZOffsetSpeedMin, Z.ZOffsetSpeedMax);
    tgt = crt_powf(t, Z.ZOffsetSpeedBias) * Z.ZOffsetBonusMax;
    if (ws) tgt = tgt + cfg.WingsuitData.BaseZOffsetTweak;
  }
  if (flags & 1) tgt = m.z_ovr;
  float cur = m.z;
  float gain, damp, speed;
  if (tgt > cur) {
    gain = Z.BlendOutGain, damp = Z.BlendOutDamp, speed = Z.BlendOutSpeed;
  } else {
    gain = Z.BlendInGain, damp = Z.BlendInDamp, speed = Z.BlendInSpeed;
  }
  if (m.dive) {
    gain = D.ZOffsetGain, damp = D.ZOffsetDamp;
    speed = tgt > cur ? D.ZOffsetSpeedOut : D.ZOffsetSpeedIn;
  }
  if (flags & 2) gain = m.z_gain_ovr, damp = m.z_damp_ovr, speed = m.z_speed_ovr;

  // Speed along the camera's horizontal forward.
  float vx = m.vel.x, vz = m.vel.z;
  float avz = fabs_bits(vz), avx = fabs_bits(vx);
  float hm = fmax_sse(avz, avx);
  float hs;
  {
    float s = 1.0f / hm;
    float a = vx * s, b = vz * s;
    float r = sqrt_ss(b * b + a * a) * hm;
    hs = 0.0f < hm ? r : 0.0f;
  }
  float w_fwd = 1.0f, w_side = 0.0f;
  if (hs > 12.0f && (m.swinging || m.jumping)) {
    float fz = m.cam_mat.r[2].z, fx = m.cam_mat.r[2].x;
    float fm = fmax_sse(fmax_sse(fabs_bits(fz), 0.0f), fabs_bits(fx));
    if (fm > 0.0f) {
      float s = 1.0f / fm;
      float a = s * fz, b = s * fx;
      float inv = 1.0f / sqrt_ss(a * a + b * b);
      fx = inv * b;
      fz = inv * a;
    }
    float nx = vx, nz = vz;
    float vm = fmax_sse(fmax_sse(avz, 0.0f), avx);
    if (vm > 0.0f) {
      float s = 1.0f / vm;
      float a = s * vz, b = s * vx;
      float inv = 1.0f / sqrt_ss(a * a + b * b);
      nx = inv * b;
      nz = inv * a;
    }
    float dot = nz * fz + nx * fx;
    float back = Sat((dot - -0.8f) * 1.25f);
    float fast = Sat((hs - 12.0f) * F(0x3d924925));  // 1/14
    w_side = (1.0f - back) * fast;
    w_fwd = Sat((dot - -0.7f) * F(0x3f8e38e4));  // 1/0.9
  }
  float tz = tgt + w_side * 0.3f;
  float out = SpringStep(cur, tz, &m.z_vel, gain, damp, speed, dt);
  m.z = sel(m.was_active, out, tz);

  if (m.bump_t >= 1.0f) {
    m.bump = 0.0f;
  } else {
    float r = fmin_sse(dt * 0.25f + m.bump_t, 1.0f);
    m.bump_t = r;
    float x4 = r * 4.0f;
    float e = 1.0f;
    if (!(x4 >= 0.5f)) {
      e = Ease(Ramp(x4, 0.0f, 0.5f), 0.0f, 1.0f);
    } else if (x4 > 1.0f) {
      e = Ease(1.0f - Ramp(x4, 1.0f, 4.0f), 1.0f, 1.0f);
    }
    m.bump = e * -0.75f;
  }

  const SwingCameraSwingTweakData& T = cfg.SwingTweakData;
  float rate = T.OffsetOffSpeed, twt = 0.0f;
  if (m.swinging) {
    if (!m.from_dive) {
      twt = Ramp(tz, T.OffsetBaseMin, T.OffsetBaseMax) * w_fwd;
      rate = T.OffsetOnSpeed;
    } else if (!(0.35f >= m.swing_time)) {
      float a = m.swing_angle_raw;
      float a360 = a < 0.0f ? a + 360.0f : a;
      float t = Ramp(a360, 145.0f, 225.0f);
      twt = -t;
      if (F(0x38d1b717) < t) rate = 6.0f;
    }
  }
  float tw = m.was_active ? m.tweak : 0.0f;
  m.tweak = tw;
  tw = MoveTowards(tw, twt, rate, dt);
  m.tweak = tw;
  m.tweak_z = tw * T.OffsetZMax;
  m.tweak_fov = tw * T.FOVMax;
}

// ---- 0xf75470 Pitch ---------------------------------------------------------------------------------
namespace {
constexpr uint32_t kRad2DegBits = 0x42652ee0;  // 57.29578

float pitch_clamp(SwingCam& m, float p, const SwingCamWorld& w) {
  if (!w.pclamp) {
    m.pclamp_w = 0.0f;
    m.pclamp_pitch = 0.0f;
    return p;
  }
  m.pclamp_w = w.pclamp->w;
  m.pclamp_pitch = w.pclamp->pitch;
  return w.pclamp->out;
}
}  // namespace

void SwingCam_Pitch(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, bool snap,
                    const SwingCamWorld& w) {
  if (!active) return;
  const float r2d = F(kRad2DegBits);
  const SwingCameraPitchData& P = cfg.PitchData;
  const SwingCameraDiveData& D = cfg.DiveData;
  float gain = P.SettlePitchGain, damp = P.SettlePitchDamp, speed = P.SettlePitchSpeed;
  bool reset = !(w.follow_active && m.was_active);
  if (reset) {
    m.pitch = NegElev(Vec3{m.cam_mat.r[2].x, m.cam_mat.r[2].y, m.cam_mat.r[2].z}) * r2d;
    m.pitch_vel = 0.0f;
  }
  if (m.dive && (m.dive_time >= D.PitchTargetTimeDelay || m.dive_req)) {
    float v = m.dive_pitch;
    if (!(v < 1e30f || v > 1e30f)) {
      float t = Ramp(m.dive_time, D.PitchTargetTimeMin, D.PitchTargetTimeMax);
      float c = Cos(t * F(0x40490fdb));
      float lo = D.PitchTargetMin, hi = D.PitchTargetMax;
      v = fmin_sse(fmax_sse((hi - lo) * (1.0f - c) * 0.5f + lo, m.pitch_target), hi);
    }
    m.pitch_target = v;
    m.pitch = v;
  } else if (m.swinging) {
    float el = NegElev(m.swing_dir) * r2d;
    float sw = Sat((len_xz(m.swing_vel.x, m.swing_vel.z) - 6.0f) * 0.25f);
    float tgt;
    if (m.from_dive && !m.mode3) {
      float a = m.swing_angle_raw;
      float a360 = a < 0.0f ? a + 360.0f : a;
      bool fixed_triple = true;
      if (a360 > 135.0f && !(a360 >= 320.0f)) {
        float up = P.PostDivePitchUpMax;
        tgt = Ramp(a360, 135.0f, 220.0f) * (up + 10.0f) - up;
      } else if (!(a360 > 135.0f) && !m.mode2) {
        float dn = P.PostDivePitchDownMax;
        float p = crt_powf(1.0f - Ramp(el, P.PostDiveAngleMin, P.PostDiveAngleMax), P.PostDiveAngleBias);
        tgt = dn - p * (dn + P.PostDivePitchUpMax);
        gain = P.PostDivePitchGain, damp = P.PostDivePitchDamp, speed = P.PostDivePitchSpeed;
        fixed_triple = false;
      } else if (!(a360 > 135.0f) && a360 >= P.PostDivePitchDownMax) {
        float dn = P.PostDivePitchDownMax;
        float p = crt_powf(1.0f - Ramp(el, P.PostDiveAngleMin, P.PostDiveAngleMax), P.PostDiveAngleBias);
        tgt = p * (-P.PostDivePitchUpMax - dn) + dn;
      } else {
        float dn = P.PostDivePitchDownMax;
        tgt = Ramp(a, -40.0f, dn) * (dn - 10.0f) + 10.0f;
      }
      if (fixed_triple) gain = -3.0f, damp = -30.0f, speed = 45.0f;
      m.pitch_target = tgt * 1.0f;
    } else if (el > 0.0f && !m.mode3) {
      tgt = crt_powf(Ramp(el, P.DownAngleMin, P.DownAngleMax), P.DownAngleBias) * P.DownPitchMax;
      gain = P.DownPitchGain, damp = P.DownPitchDamp, speed = P.DownPitchSpeed;
      m.pitch_target = tgt * sw;
    } else {
      float t = ramp_eps(fabs_bits(el), P.UpAngleMin, P.UpAngleMax);
      tgt = -(crt_powf(t, P.UpAngleBias) * P.UpPitchMax);
      gain = P.UpPitchGain, damp = P.UpPitchDamp, speed = P.UpPitchSpeed;
      m.pitch_target = tgt * sw;
    }
  } else if (m.wingsuit) {
    m.ws_pitch_time = (reset ? 0.0f : dt) + m.ws_pitch_time;
    float e = NegElev(m.vel) * r2d;
    m.pitch_target = e;
    float tgt;
    if (e >= 0.0f) {
      tgt = Ease(Ramp(e, 0.0f, 70.0f), 0.66f, 0.0f) * 62.0f + 8.0f;
    } else {
      tgt = Ease(Ramp(e, -70.0f, 0.0f), 0.0f, 0.66f) * 78.0f - 70.0f;
    }
    m.pitch_target = tgt;
    float g0 = m.ws_boost ? -0.5f : gain;
    float d0 = m.ws_boost ? -30.0f : damp;
    float s0 = m.ws_boost ? 5.0f : speed;
    float t = Ramp(m.ws_pitch_time, 0.25f, 1.25f);
    gain = g0 - (g0 + 2.0f) * t;
    damp = d0 - (d0 + 30.0f) * t;
    speed = s0 + (35.0f - s0) * t;
  } else {
    float def = P.AirbornDefaultPitch;
    if (m.jumping) {
      float t = Ramp(m.jump_time, 1.0f, 5.0f);
      float e = 0.0f;
      if (ne(m.vel.x, 0.0f) || ne(m.vel.y, 0.0f) || ne(m.vel.z, 0.0f)) e = NegElev(m.vel) * r2d;
      float v = Ramp(e, def, P.AirbornMaxVelPitch) * (P.AirbornMaxPitch - def) + def;
      if (v > def) v = MoveTowards(m.pitch_target, v, t * 20.0f, dt);
      m.pitch_target = v;
    } else {
      m.pitch_target = def;
    }
  }
  m.pitch_target = pitch_clamp(m, m.pitch_target, w);
  float out = SpringStep(m.pitch, m.pitch_target, &m.pitch_vel, gain, damp, speed, dt);
  m.pitch = snap ? m.pitch_target : out;
}

// ---- 0xf75c60 Roll ----------------------------------------------------------------------------------
void SwingCam_Roll(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w) {
  const SwingCameraRollData& R = m.wingsuit ? cfg.WingsuitData.RollData : cfg.RollData;
  if (!active || (!m.swinging && !m.wingsuit)) {
    m.roll = 0.0f;
    m.roll_f2c4 = 0.0f;
    m.roll_gain = R.SettleRollGain;
    m.roll_damp = R.SettleRollDamp;
    m.roll_speed = R.SettleRollSpeed;
    return;
  }
  if (!m.swinging) {
    const float f = MoveTowards(m.roll_f2c4, w.has_glide ? w.glide_turn : 0.0f, R.TurnSpeedAccel, dt);
    m.roll_f2c4 = f;
    const float t = ramp_eps(fabs_bits(f), R.TurnSpeedMin, R.TurnSpeedMax);
    m.roll = ((0.0f <= f) ? R.RollMax : -R.RollMax) * t;
    if (w.has_glide && !(w.glide_774 >= F(0x3f4ccccd)) && (w.glide_state == 1 || w.glide_state == 2)) {
      const float r = 1.0f - Ramp(w.glide_774, F(0x3e99999a), F(0x3f4ccccd));
      if (r > t) m.roll = (w.glide_state == 1 ? R.RollMax : -R.RollMax) * r;
    }
    m.roll_gain = R.ActiveRollGain;
    m.roll_damp = R.ActiveRollDamp;
    m.roll_speed = R.ActiveRollSpeed;
    return;
  }
  float turn = w.has_swing ? w.swing_turn_rate : 0.0f;
  float f = MoveTowards(m.roll_f2c4, turn, R.TurnSpeedAccel, dt);
  m.roll_f2c4 = f;
  float e0 = m.swing_e0;
  float sf = 0.0f <= f ? 1.0f : -1.0f;
  float se = 0.0f <= e0 ? 1.0f : -1.0f;
  float tt = ramp_eps(fabs_bits(f), R.TurnSpeedMin, R.TurnSpeedMax);
  float at = ramp_eps(fabs_bits(90.0f - m.swing_angle), R.SwingAngleMin, R.SwingAngleMax);
  float scale = sf != se ? 1.0f : R.CounterPlaneScale;
  float k = (1.0f - at) * scale * tt;
  m.roll = fmin_sse(fabs_bits(e0), R.RollMax) * sf * k;
  m.roll_gain = R.ActiveRollGain;
  m.roll_damp = R.ActiveRollDamp;
  m.roll_speed = R.ActiveRollSpeed;
}
// ---- 0xf73510 Blend toward the slipstream camera context --------------------------------------------
void SwingCam_Blend(SwingCam&, CamBlock&, const HeroSwingCameraConfig& cfg, float, const SwingCamWorld& w) {
  uint64_t ctx_id;
  std::memcpy(&ctx_id, cfg.WingsuitData.SlipstreamData.TargetContext + 0xc, 8);
  if (ctx_id == 0 || !w.slipstream_active) return;
  std::fprintf(stderr, "SwingCam_Blend: active slipstream context (0xf73510 body) not ported\n");
  std::abort();
}

// ---- 0xf77810 BaseOffset ----------------------------------------------------------------------------
double ActorTime(const ActorClock& a, double clock) { return (clock - a.start) * (double)a.rate + a.base; }

// Clock of the StateValue m.sub, selected by its flags (0x3676910, 0x3676890, 0x3676990).
static float StateValue_Clock(const SwingCam& m, const SwingCamWorld& w) {
  uint8_t fl = m.sub_flags;
  if (fl & 2) {
    std::fprintf(stderr, "StateValue: clock source 0x34588b0 not ported\n");
    std::abort();
  }
  if (fl & 4) return (float)w.clock_6f8;
  if ((fl & 8) && w.actor_live) return (float)ActorTime(w.actor, w.clock);
  return (float)w.clock;
}

// 0x3676910: StateValue set (value, previous value, change flag, clock at the change).
static void StateValue_Set(SwingCam& m, uint8_t v, const SwingCamWorld& w) {
  float t = StateValue_Clock(m, w);
  if (m.sub != v) m.sub_prev = m.sub;
  m.sub_flags = m.sub_flags | 1;
  m.sub_time = t;
  m.sub = v;
}

// 0x3676890: time since the last change.
static float StateValue_Elapsed(const SwingCam& m, const SwingCamWorld& w) {
  return fmax_sse(StateValue_Clock(m, w) - m.sub_time, 0.0f);
}

// 0x3676990 (sv, x): change time = clock - x.
static void StateValue_Restart(SwingCam& m, float x, const SwingCamWorld& w) {
  m.sub_time = fmax_sse(StateValue_Clock(m, w) - x, 0.0f);
}

// ---- airborne sub-state -----------------------------------------------------------------------------
const float kPi = F(0x40490fdb);

// vpand/vpcmpeqd against the infinity exponent: some component is Inf or NaN.
inline bool nonfinite(const Vec3& v) {
  auto e = [](float f) { return (__builtin_bit_cast(uint32_t, f) & 0x7f800000u) == 0x7f800000u; };
  return e(v.x) || e(v.y) || e(v.z);
}

// 0xf2f3b0: (1 - Cos(t*pi)) * 0.5.
inline float EaseCos(float t) { return (1.0f - Cos(t * kPi)) * 0.5f; }

// Camera forward (row 2); near vertical (|y| > 0.98) row 1, negated when looking up.
inline Vec3 CamForward(const Mat4& cam) {
  Vec3 f{cam.r[2].x, cam.r[2].y, cam.r[2].z};
  if (fabs_bits(f.y) > F(0x3f7ae148)) {
    Vec3 u{cam.r[1].x, cam.r[1].y, cam.r[1].z};
    f = f.y > 0.0f ? Vec3{neg_bits(u.x), neg_bits(u.y), neg_bits(u.z)} : u;
  }
  return f;
}

void SwingCam_AirDirs(SwingCam& m, bool changed, float dt, const SwingCamWorld& w) {
  if (!m.air) return;
  bool snap = changed || !m.was_active;
  const Vec3& src = snap ? w.air_104 : w.air_11c;
  if (!nonfinite(src)) m.air_target = src;
  if (!nonfinite(w.air_110)) m.air_up = w.air_110;
  if (w.air_hit) {
    float d = w.air_dist >= 0.0f ? fmax_sse(w.air_dist, 2.0f) : -1.0f;
    m.air_up = Vec3{0.0f, 1.0f, 0.0f};
    m.air_dist = d;
    m.air_dist_out = -1.0f;
    if (d > 0.0f) {
      m.air_dist_out = d;
    } else if (m.air_dist_ovr > 0.0f) {
      m.air_dist_out = m.air_dist_ovr;
    }
  } else {
    m.air_dist = -1.0f;
    m.air_dist_out = -1.0f;
    if (m.air_dist_ovr > 0.0f) m.air_dist_out = m.air_dist_ovr;
  }
  if (F(0x38d1b717) > m.air_t) {
    m.air_to = m.air_target;
    m.air_ang_vel = 0.0f;
    if (m.sub == 1) StateValue_Restart(m, 0.0f, w);
  }
  m.air_rate = 10.0f;
  float t = MoveTowards(m.air_t, 1.0f, 10.0f, dt);
  if (!snap) {
    m.air_t = t;
    if (m.sub == 1 && !m.f44) {
      m.air_to = Rotate(m.air_to, w.air_q);
      m.air_from = Rotate(m.air_from, w.air_q);
      m.air_to = RotToward(m.air_to, m.air_target, &m.air_ang_vel, -2.0f, -30.0f, F(0x3f490fdb), dt);
      m.air_dir = SlerpDir(m.air_from, m.air_to, EaseCos(m.air_t));
      return;
    }
  }
  m.air_from = m.air_target;
  m.air_to = m.air_target;
  m.air_dir = m.air_target;
  m.air_ang_vel = 0.0f;
  m.air_t = 1.0f;
}

void SwingCam_AirTarget(SwingCam& m, const Mat4& cam, bool changed, float dt, const SwingCamWorld& w) {
  const float zero = 0.0f, one = 1.0f;
  Vec3 cf = CamForward(cam);
  Vec3 fwd{cf.x, zero, cf.z};
  float mx = fmax_sse(fmax_sse(fabs_bits(zero), fabs_bits(cf.z)), fabs_bits(cf.x));
  if (mx > zero) {
    float inv = one / mx;
    float z = inv * cf.z, x = inv * cf.x, y = inv * zero;
    float r = one / sqrt_ss((y * y + x * x) + z * z);
    fwd = Vec3{r * x, r * y, r * z};
  }
  float rx = cam.r[0].x, rz = cam.r[0].z;
  float m1 = fmax_sse(fmax_sse(fabs_bits(rz), zero), fabs_bits(rx));
  if (m1 > zero) {
    float inv = one / m1;
    float a = rz * inv, b = rx * inv;
    float r = one / sqrt_ss(a * a + b * b);
    rx = r * b;
    rz = r * a;
  }
  bool neg = !(fwd.z * m.air_dir.x - fwd.x * m.air_dir.z >= zero);
  float deg = AngleBetween(fwd, m.air_dir) * F(0x42652ee0);
  float side = fmin_sse(fmax_sse(((rx * m.air_dir.x + rz * m.air_dir.z) + one) * 0.5f, zero), one);
  float s;
  if (deg >= 90.0f) {
    float t = fmax_sse((deg - 90.0f) * F(0x3c6a0ea1), zero);
    if (neg) {
      s = (one - Cos(fmin_sse(t, one) * kPi)) * F(0x3d99999a);
    } else {
      s = one - (one - Cos(crt_powf(fmin_sse(t, one), F(0x3f666666)) * kPi)) * F(0x3ed9999a);
    }
  } else {
    float k = neg ? F(0xbbb60b61) : F(0x3bb60b61);
    s = EaseCos(fmin_sse(fmax_sse(k * deg - -0.5f, zero), one));
  }
  float up = fmax_sse(m.air_up.y, zero);
  m.air_side_t = changed ? up : MoveTowards(m.air_side_t, up, 2.0f, dt);
  float wgt = EaseCos(m.air_side_t) * (s - side) + side;
  float cy = cam.r[2].y;
  float t = fmin_sse(fmax_sse(fabs_bits(cy), zero), one);
  m.base_to = Slerp(w.air_cfg[0], cy >= zero ? w.air_cfg[2] : w.air_cfg[1], t);
  float x = m.base_to.x, n = neg_bits(x);
  m.base_to.x = (x - n) * wgt + n;
}

void SwingCam_WallRunAim(SwingCam& m, bool changed, const Mat4& cam, float dt, const SwingCamWorld& w,
                         SwingCamAimOut& out) {
  const float zero = 0.0f, one = 1.0f;
  const float k45 = F(0x3cb60b61);  // 1/45
  m.h_aim = w.aim_h;
  float h = F(0x7149f2ca);
  if (!w.aim_88 && m.sub == 1 && StateValue_Elapsed(m, w) > dt * F(0x3f8ccccd)) h = w.aim_f50;
  m.aim_height = h;
  float b0 = fmin_sse(fmax_sse((fmax_sse(h - m.actor_mat.r[3].y, zero) - 4.0f) * 0.125f, zero), one);
  if (!m.aim_height_on || m.f44) b0 = one;

  float ax = m.air_dir.x, nz = neg_bits(m.air_dir.z);
  float mm = fmax_sse(fmax_sse(fabs_bits(ax), zero), fabs_bits(nz));
  Vec3 axis{nz, zero, ax};
  if (mm > zero) {
    float inv = one / mm;
    float zs = nz * inv, xs = inv * ax;
    float r = one / sqrt_ss(xs * xs + zs * zs);
    axis = Vec3{r * zs, zero, r * xs};
  }
  bool side = axis.x * m.air_up.x + axis.z * m.air_up.z > zero;
  float e = NegElev(m.air_up) * F(0xc2652ee0);
  float dist = m.air_dist_out < zero ? 20.0f : m.air_dist_out;
  float ang1, ang2;
  if (e > 45.0f) {
    float t = fmin_sse(fmax_sse((e - 45.0f) * k45, zero), one);
    ang2 = t * 30.0f - 30.0f;
    ang1 = (dist - 15.0f) * t + 15.0f;
  } else {
    float t = fmin_sse(fmax_sse(e * k45, zero), one);
    ang1 = t * 15.0f;
    ang2 = -5.0f - t * 25.0f;
  }
  const Vec3 yax{zero, one, zero};
  Quat q1 = AxisAngle(axis, ang1 * kDeg2Rad);
  Quat q2 = AxisAngle(yax, (side ? ang2 : neg_bits(ang2)) * kDeg2Rad);
  Vec3 v = Rotate(Rotate(m.air_up, q1), q2);
  Vec3 flat{v.x, zero, v.z};
  float mf = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(zero)), fabs_bits(v.x));
  if (mf > zero) {
    float inv = one / mf;
    float y = inv * zero, z = v.z * inv, x = v.x * inv;
    float r = one / sqrt_ss((y * y + x * x) + z * z);
    flat = Vec3{r * x, r * y, r * z};
  }
  Vec3 d1 = SlerpDir(flat, v, b0);
  Vec3 u = Rotate(yax, AxisAngle(axis, dist * kDeg2Rad));
  Vec3 back{neg_bits(m.air_dir.x), neg_bits(m.air_dir.y), neg_bits(m.air_dir.z)};
  Vec3 u2 = SlerpDir(Rotate(back, AxisAngle(axis, F(0x3db2b8c2))), u, b0);
  float et = fmin_sse(fmax_sse((e - 30.0f) * k45, zero), one);
  if (changed) m.aim_elev_t = et;
  float rate = m.aim_elev_t < et ? F(0xbf19999a) : F(0xbfa66666);
  if (m.aim_ovr && !(m.aim_rate_ovr == F(0x7149f2ca))) rate = m.aim_rate_ovr;
  m.aim_elev_t = ExpDecay(m.aim_elev_t, et, rate, dt);
  Vec3 dir = SlerpDir(d1, u2, m.aim_elev_t);

  if (!m.wallrun_cam) {
    if (!(0.5f >= m.air_up.y)) {
      m.wallrun_cam = 1;
    } else {
      Vec3 f = CamForward(cam);
      float d = Atan2(m.air_up.x, m.air_up.z) - Atan2(f.x, f.z);
      float fl = _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(d * F(0x3e22f983) + 0.5f), _MM_FROUND_TO_NEG_INF));
      m.wallrun_cam = fabs_bits(d - fl * F(0x40c90fdb)) * F(0x42652ee0) > 45.0f;
      if (!m.wallrun_cam) return;
    }
  }
  float t = fmin_sse(fmax_sse((StateValue_Elapsed(m, w) - 0.25f) * F(0x401c18f9), zero), one);
  float wt = m.f44 ? zero : t;
  float a = ((770.0f - b0 * 770.0f) * et - 670.0f) * wt + 800.0f;
  float b = ((330.0f - b0 * 330.0f) * et - 270.0f) * wt + 300.0f;
  float c = ((840.0f - b0 * 840.0f) * et - 340.0f) * wt + 400.0f;
  if (m.aim_ovr) a = m.aim_abc_ovr.x, b = m.aim_abc_ovr.y, c = m.aim_abc_ovr.z;
  if (m.aim_off) return;
  out.op = w.aim_live ? SwingCamAimOut::Update : SwingCamAimOut::Create;
  out.dir = dir;
  out.a = a, out.b = b, out.c = c;
  if (!w.aim_live) {
    out.weight = wt;
    out.p30 = F(0x3f333333) < m.air_up.y ? 0.5f : -1.0f;
  }
}

void SwingCam_BaseOffset(SwingCam& m, const HeroSwingCameraConfig& cfg, float dt, const SwingCamWorld& w,
                         SwingCamAimOut& out) {
  uint8_t sub = m.air ? 1 : (m.wingsuit ? 2 : 0);
  bool changed = false;
  if ((int)sub != (int)(int8_t)m.sub) {
    m.base_from = m.base;
    m.base_w = (int8_t)m.sub == -1 ? 1.0f : 0.0f;
    m.base_w_vel = 0.0f;
    StateValue_Set(m, sub, w);
    if (sub == 1) {
      m.base_gain = F(0xbf99999a), m.base_damp = -10.0f, m.base_speed = 2.25f;
    } else {
      m.base_gain = F(0xbf333333), m.base_damp = -16.0f, m.base_speed = 1.0f;
    }
    changed = true;
  }
  SwingCam_AirDirs(m, changed, dt, w);
  // 0xf77400
  Vec3 old_to = m.base_to;
  if ((m.sub & 0xfd) == 0) {
    m.base_to = Vec3{0.0f, 0.0f, cfg.StandardFollowDistance};
  } else if (m.sub == 1) {
    SwingCam_AirTarget(m, m.cam_mat, changed, dt, w);
  }
  Vec3 d = changed ? Vec3{0.0f, 0.0f, 0.0f}
                   : Vec3{m.base_to.x - old_to.x, m.base_to.y - old_to.y, m.base_to.z - old_to.z};
  Vec3 old = m.base;
  float wt = SpringStep(m.base_w, 1.0f, &m.base_w_vel, m.base_gain, m.base_damp, m.base_speed, dt);
  m.base_w = wt;
  Vec3 f = m.base_from, t = m.base_to;
  m.base = Vec3{(t.x - f.x) * wt + f.x, (t.y - f.y) * wt + f.y, (t.z - f.z) * wt + f.z};
  float dx = (m.base.x - old.x) - wt * d.x;
  float dy = (m.base.y - old.y) - wt * d.y;
  float dz = (m.base.z - old.z) - wt * d.z;
  float s = 0.0f <= dx ? 1.0f : -1.0f;
  if (s != (0.0f <= m.x ? 1.0f : -1.0f)) m.x = fmin_sse(fabs_bits(m.x), fabs_bits(dx)) * s + m.x;
  s = 0.0f <= dy ? 1.0f : -1.0f;
  if (s != (0.0f <= m.y_raw ? 1.0f : -1.0f)) m.y_raw = fmin_sse(fabs_bits(m.y_raw), fabs_bits(dy)) * s + m.y_raw;
  m.z = dz + m.z;

  if (m.sub == 1 && !m.wallrun_idle) {
    SwingCam_WallRunAim(m, changed, m.cam_mat, dt, w, out);
  } else {
    if (m.h_120) {  // 0xf73890
      out.release = true;
      out.release_handle = m.h_120;
    }
    m.h_120 = 0;
    out.wallrun_release = m.wallrun_idle && m.wallrun_cam;
    m.wallrun_cam = 0;
  }

  uint32_t fl = m.ovr_flags;
  if (!(fl & 0x10)) return;
  if (m.swinging) {
    fl &= ~0x12u;
    m.ovr_flags = fl;
    if (m.zo_state) return;
    m.ovr_flags = fl & ~1u;
    return;
  }
  if (m.zo_state == 0) {
    float tm = dt + m.zo_timer;
    m.zo_timer = tm;
    if (!(tm >= m.zo_delay)) return;
    m.z_gain_ovr = m.zo_gain;
    m.z_damp_ovr = m.zo_damp;
    fl = (fl | 0x12) & ~1u;
    m.ovr_flags = fl;
    m.z_speed_ovr = m.zo_speed;
    m.zo_state = 1;
  } else if (m.zo_state != 1) {
    return;
  }
  if (!(fabs_bits(m.z) >= F(0x3a83126f))) m.ovr_flags = fl & ~0x12u;
}

void SwingCam_Update(SwingCam& m, float dt, bool active, bool snap, const HeroSwingCameraConfig& cfg, CamBlock& blk,
                     const SwingCamUpdateGame& g, const SwingCamWorld& w, SwingCamUpdateOut& out) {
  if (!m.was_active && !active) return;
  const float zero = 0.0f, one = 1.0f;

  float st = g.swing ? dt + m.swing_state_time : zero;
  bool swinging = st > F(0x3e4ccccd);
  uint8_t was = m.swinging;
  m.swing_state_time = st;
  m.swing_start = swinging && !was;
  m.swinging = swinging;
  m.from_dive = was ? m.from_dive : (swinging && m.dive);

  if (g.jump || (!swinging && st > F(0x38d1b717))) {
    m.jumping = 1;
    m.jump_time = dt + m.jump_time;
  } else {
    m.jumping = 0;
    m.jump_time = zero;
  }
  uint8_t dive_prev = m.dive;
  m.dive_prev = dive_prev;

  if (g.fall_dive || m.dive_req || (g.swing && !swinging && dive_prev)) {
    m.dive_time = dt + m.dive_time;
    m.dive = 1;
  } else {
    m.dive = 0;
    m.dive_time = zero;
  }
  m.air = (g.hero_flags >> 2) & 1;
  m.swing_time = swinging ? fmax_sse(m.swing_time, zero) + dt : fmin_sse(m.swing_time, zero) - dt;
  m.jump_hold_time = m.jump_hold_time - dt;
  m.vel = g.vel;
  m.active_time = (m.was_active && active) ? dt + m.active_time : zero;
  m.dive_pitch = m.dive ? m.dive_pitch : F(0x7149f2ca);

  uint8_t ws_old = m.wingsuit;
  if (m.wingsuit_req || ((g.hero_flags >> 28) & 1)) {
    m.wingsuit_time = dt + m.wingsuit_time;
    m.wingsuit = 1;
  } else {
    m.wingsuit = 0;
    m.wingsuit_time = zero;
  }
  if (g.wsglide) {
    m.ws_flag = g.ws_flag;
    m.ws_29c = __builtin_bit_cast(uint32_t, g.ws_29c);
  } else {
    m.ws_flag = 0;
    m.ws_29c = 0;
  }
  if (m.wingsuit && !ws_old) {
    uint8_t dp = m.dive_prev;
    m.bump_t = sel(dp, zero, one);
    m.ws_ramp = zero;
    float x = Ramp(m.vel.y, sel(dp, F(0xc1f00000), F(0xc2200000)), sel(dp, F(0xc1200000), F(0xc1a00000)));
    float amp = one - x;
    if (!dp) amp = amp * F(0x3f4ccccd);
    m.ws_pitch_time = zero;
    m.ws_ramp_amp = amp;
  }
  if (g.corner) {
    m.air = 0;
    m.jumping = 1;
  }
  m.wallrun_idle = g.wallrun_idle;
  if (m.swinging) {
    m.swing_vel = g.swing_vel;
    m.swing_dir = g.swing_dir;
    m.mode1 = g.mode1;
    m.mode3 = g.mode3;
    m.mode2 = g.mode2;
    m.swing_e0 = g.swing_e0;
    m.swing_angle_raw = g.swing_angle_raw;
    m.swing_angle = fmin_sse(fmax_sse(m.swing_angle_raw, zero), F(0x43340000));
  }
  if (m.vel_ovr_on) m.vel = m.vel_ovr;
  m.actor_mat = g.actor_mat;
  m.cam_mat = g.cam_mat;

  SwingCam_BaseOffset(m, cfg, dt, w, out.aim);
  // The 0x105f7f0 of a wall run release sets the Follower's input time before 0x105e120 and 0x105d280 read it.
  SwingCamWorld wr = w;
  float cam_q_now = g.cam_q;
  if (out.aim.wallrun_release) {
    if (w.follower) wr.follow_active = false;
    cam_q_now = zero;
  }
  blk.v[1] = cfg.StandardPivotHeight;
  blk.v[2] = zero;
  blk.v[3] = zero;
  for (int k = 0; k < 3; k++) {
    blk.v[4 + 3 * k] = m.base.x;
    blk.v[5 + 3 * k] = m.base.y;
    blk.v[6 + 3 * k] = m.base.z;
  }
  SwingCam_Fov(m, dt, active, cfg);
  SwingCam_XOffset(m, dt, active, cfg, wr);
  SwingCam_YOffset(m, dt, active, cfg);
  SwingCam_ZOffset(m, dt, active, cfg);
  SwingCam_Pitch(m, dt, active, cfg, snap, wr);
  SwingCam_Roll(m, dt, active, cfg, wr);

  float fo = m.was_active ? m.fov_out : m.fov;
  m.fov_out = fo;
  blk.v[0] = fo + m.tweak_fov;
  float nz = -(m.tweak_z + m.z);
  for (int k = 0; k < 3; k++) {
    blk.v[4 + 3 * k] = m.x + blk.v[4 + 3 * k];
    blk.v[5 + 3 * k] = m.y + blk.v[5 + 3 * k];
    blk.v[6 + 3 * k] = nz + blk.v[6 + 3 * k];
  }
  SwingCam_Blend(m, blk, cfg, dt, wr);

  if (g.h120) {
    m.pitch = m.pitch_target;
    m.pitch_vel = zero;
  }
  if (active) {
    out.dive_start = !m.dive_prev && m.dive;
    float cam_q = out.dive_start ? g.cam_q_dive : cam_q_now;
    float p;
    if (!(cam_q >= F(0x38d1b717))) {
      p = m.pitch_target;
      m.pitch = p;
      m.pitch_vel = zero;
    } else {
      p = m.pitch;
    }
    float r2;
    if (m.dive) {
      if (!m.dive_prev) {
        float e = NegElev(Vec3{m.cam_mat.r[2].x, m.cam_mat.r[2].y, m.cam_mat.r[2].z}) * F(0x42652ee0);
        p = m.pitch;
        m.f2e0 = fmax_sse(p - e, zero);
      }
      float a = fmin_sse(fmax_sse((m.dive_time - F(0x3ea8f5c3)) * F(0x4041f07c), zero), one);
      float b = fmin_sse(fmax_sse(m.f2e0 * F(0x3ca3d70a), F(0x3ea8f5c3)), one);
      float c = b * F(0xc0700000);
      m.resp0 = c - (c + F(0x40600000)) * a;
      float d = F(0xc1f00000) / b;
      m.resp1 = d - (d + F(0x42200000)) * a;
      float e = b * F(0x42f00000);
      r2 = (F(0x42b40000) - e) * a + e;
    } else if (m.from_dive && !m.mode3) {
      r2 = F(0x42f00000);
      m.resp0 = F(0xc0e00000);
      m.resp1 = F(0xc1f00000);
    } else {
      float u = fmin_sse(fmax_sse(fmin_sse(cam_q, m.active_time) * F(0x3f000000), zero), one);
      m.resp0 = F(0xbe99999a) - u * F(0x40b66666);
      m.resp1 = u * F(0x41200000) - F(0x428c0000);
      r2 = u * F(0x42aa0000) + F(0x40a00000);
    }
    m.resp2 = r2;
    out.pitch_set = true;
    out.pitch = p;
  } else if (m.was_active) {
    out.deactivate = true;
    m.pitch = m.pitch_target;
    m.h_120 = 0;
  }
  m.was_active = active;
  out.roll_set = true;
  out.roll[0] = m.roll;
  out.roll[1] = m.roll_gain;
  out.roll[2] = m.roll_damp;
  out.roll[3] = m.roll_speed;
  m.fov_out = m.fov;
}

}  // namespace msm2::camera
