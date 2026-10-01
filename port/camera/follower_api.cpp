// FollowModifierFollower methods called through the HeroCameraManager wrappers (0x1060cd0, 0x1060870,
// 0x105c440, 0x105d280, 0x105e120, 0x105f7f0, 0x10611f0, 0x1061260, 0x1061950), which resolve the Follower
// component of the camera (cm+0x1a8; 0x1060870 also cm+0x1ac) and do nothing without one.
#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {

using detail::F;

namespace {
constexpr uint32_t kNone = 0x7149f2ca;  // 1e30
}

void FollowModifierFollower_SetPitch(FollowModFollower& f, float pitch, uint32_t owner) {
  f.pitch_override = pitch;
  f.override_owner = owner;
}

void FollowModifierFollower_SetResponse(FollowModFollower& f, float speed, float accel, float decel, uint32_t owner) {
  if (owner != 0 && f.override_owner != owner) return;
  f.speed_override = speed;
  f.accel_override = accel;
  f.decel_override = decel;
}

void FollowModifierFollower_ClearOverride(FollowModFollower& f, uint32_t owner) {
  if (owner != 0 && f.override_owner != owner) return;
  float none = F(kNone);
  f.pitch_override = none;
  f.speed_override = none;
  f.accel_override = none;
  f.decel_override = none;
  f.override_owner = 0;
}

void FollowModifierFollower_SetInputTime(FollowModFollower& f, double time) { f.input_time = static_cast<float>(time); }

void FollowModifierFollower_ClearInputTime(FollowModFollower& f) { f.input_time = 0.0f; }

void FollowModifierFollower_SetRoll(FollowModFollower& f, float src, float gain) {
  f.roll_src = src;
  f.roll_gain = gain;
}

void FollowModifierFollower_Enable(FollowModFollower& f, uint32_t kind, bool on, bool reset, double time) {
  if (reset) {
    f.tf.yaw_acc = 0.0f;
    f.tf.pitch_acc = 0.0f;
    f.input_time = static_cast<float>(time);
  }
  uint8_t set = on ? 0 : 1;
  if (on ? !f.enabled : f.enabled) {
    if (kind == 0) f.off0 = set;
    else if (kind == 1) f.off1 = static_cast<uint8_t>(on ? f.off1 - 1 : f.off1 + 1);
    else if (kind == 2) f.off2 = set;
    else if (kind == 3) f.off3 = set;
  }
  f.enabled = f.off0 == 0 && f.off1 == 0 && f.off2 == 0 && f.off3 == 0;
}

float FollowModifierFollower_SinceInput(const FollowModFollower& f, double time) {
  float zero = 0.0f;
  float t = fmax_sse(static_cast<float>(time) - f.input_time, zero);
  return fmax_sse(t - f.post_input_delay, zero);
}

bool FollowModifierFollower_Idle(const FollowModFollower& f, double time) {
  return FollowModifierFollower_SinceInput(f, time) >= F(0x38d1b717);
}

void FollowModifierFollower_ApplySettings(FollowModFollower& f, const VelocityFollowerData& s) {
  const float d2r = F(0x3c8efa35);
  f.angle_min = s.AngleDeltaMin;
  f.angle_mid = s.AngleDeltaMid;
  f.angle_max = s.AngleDeltaMax;
  f.follow_time = s.AngleDeltaRampTime;
  f.speed_tab[0] = s.TurnAccelMin;
  f.speed_tab[1] = s.TurnAccelMid;
  f.speed_tab[2] = s.TurnAccelMax;
  f.rate_tab[0] = s.TurnAccelAccelMin;
  f.rate_tab[1] = s.TurnAccelAccelMid;
  f.rate_tab[2] = s.TurnAccelAccelMax;
  f.accel_tab[0] = s.TurnDecelMin;
  f.accel_tab[1] = s.TurnDecelMid;
  f.accel_tab[2] = s.TurnDecelMax;
  f.decel_tab[0] = s.TurnSpeedMaxMin;
  f.decel_tab[1] = s.TurnSpeedMaxMid;
  f.decel_tab[2] = s.TurnSpeedMaxMax;
  f.default_pitch = s.DefaultPitch;
  f.speed_trigger = s.SpeedTrigger;
  f.lookahead_linear = s.LookAheadTimeLinear;
  f.lookahead_angular = s.LookAheadTimeAngular;
  f.lookahead_blend = s.MaxAngularBlend;
  f.post_input_delay = s.PostInputDelay;
  f.post_input_ramp = s.PostInputRamp;
  f.tf.yaw_vmax = s.TurnSpeedMaxMin;
  f.tf.yaw_acc = s.TurnAccelMin;
  f.tf.yaw_dec = s.TurnDecelMin;
  f.min_reverse_angle = s.DeadBackAngle;
  f.min_yaw_diff = s.MinYawDiffTolerance;
  f.pitch_window_up = s.MinPitchUpDiffTolerance;
  f.pitch_window_down = s.MinPitchDownDiffTolerance;
  f.max_turn_speed = s.MinSpeedTolerance;
  f.max_yaw_diff = d2r * s.MaxYawDiff;
  f.pitch_lo = d2r * s.MinPitch;
  f.pitch_hi = d2r * s.MaxPitch;
}

const FollowCameraUserConfig* CameraSettings_Select(const CameraSettingsSet& s, const CameraSettingsState& st) {
  if (st.comp) return s.comp;
  if (st.wingsuit) return s.wingsuit;
  if (st.mode == 8) return st.swing_state ? s.swing : s.airborne;
  if (st.mode == 2) return s.mode2;
  if (st.ground_flag && s.ground_flag) return s.ground_flag;
  if (st.ground_alt && s.ground_alt) return s.ground_alt;
  return s.ground;
}

const CameraStickConfig* MoverConfig_Select(const MoverConfigSet& s, const MoverConfigState& st) {
  if (st.f128) {
    if (st.flag) return s.f128_flag;
    return st.comp ? s.f128_comp : s.f128;
  }
  if (st.mode == 8) return s.swing;
  if (st.f1303) return s.f1303;
  if (st.alt) return s.alt;
  return s.base;
}

}  // namespace msm2::camera
