// SwingCam module sub-updates (HeroCameraManager +0xc98). Ported from the disassembly of
// Spider-Man2.exe v1.131.0.0; docs/re/swing-camera.md section 3.
#include <immintrin.h>

#include <cstdlib>

#include "msm2/camera.h"

namespace msm2::camera {
namespace {

inline float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
inline float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
constexpr float kDeg2Rad = 0.017453292f;  // 0x3c8efa35

// vpcmpeqd(flag, 0) + vblendvps: `flag ? a : b` on a byte flag.
inline float sel(uint8_t flag, float a, float b) { return flag ? a : b; }

// Inline (x, z) robust length with the vmaxss(|x|, |z|) order used in 0xf75120 / 0xf76160.
inline float len_xz(float x, float z) {
  float m = fmax_sse(fabs_bits(x), fabs_bits(z));
  float s = 1.0f / m;
  float a = x * s, b = z * s;
  float r = sqrt_ss(b * b + a * a) * m;
  return 0.0f < m ? r : 0.0f;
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
    std::abort();  // wingsuit X offset (HeroStateWingsuitGlideLocal queries) not ported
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

}  // namespace msm2::camera
