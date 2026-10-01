// Camera2::CameraTargetBlender (ClassInfo 0xc1fe940, 0x130 bytes): the lagged target position the follow
// camera's mover pivots on (0x3333780 returns +0x48). Settings 0x3333540 (FollowCameraUserConfig
// TargetTrackingData), per-frame update 0x33343f0 (tracking step 0x3334c70) from the batch 0x3333460.
// docs/re/swing-camera.md "CameraTargetBlender".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/camera_config.h"
#include "msm2/math.h"

namespace msm2::camera {

struct CameraTargetBlender {
  uint8_t hdr[0x10];
  uint64_t actor;                       // +0x10 owner actor ([[+0x10]] = its matrix)
  uint8_t h18[0x30];
  Vec3 pos;                             // +0x48 target position
  Vec3 delta;                           // +0x54 tracking move of the last update
  Vec3 to_target;                       // +0x60 target minus pos after the last tracking step
  float up_vel;                         // +0x6c SpringStep velocity, up axis
  float up_gain, up_damp;               // +0x70 ExpDecay toward +0x78 / +0x7c
  float up_gain_tgt, up_damp_tgt;       // +0x78
  float up_gain_cfg, up_damp_cfg;       // +0x80 TrackUpGain / TrackUpDamp
  float left_vel;                       // +0x88 SpringStep velocity, lateral axis
  float left_gain, left_damp;           // +0x8c TrackLeftGain / TrackLeftDamp
  float left_gain_cfg, left_damp_cfg;   // +0x94
  float fwd_vel;                        // +0x9c SpringStep velocity, forward axis
  float fwd_gain, fwd_damp;             // +0xa0 ExpDecay toward +0xa8 / +0xac
  float fwd_gain_tgt, fwd_damp_tgt;     // +0xa8
  float fwd_gain_cfg, fwd_damp_cfg;     // +0xb0 TrackForwardGain / TrackForwardDamp
  float back_gain, back_damp;           // +0xb8 TrackBackGain / TrackBackDamp (target moving backwards)
  float lead_from, lead_to, lead;       // +0xc0 lead = lerp(from, to, lead_t), subtracted from the forward lag
  float lead_t, lead_rate;              // +0xcc lead_t += dt*lead_rate up to 1
  float ovr_fwd_gain, ovr_fwd_damp;     // +0xd4 overrides, 1e30 = none
  float ovr_left_gain, ovr_left_damp;   // +0xdc
  uint8_t sz_left_on, pe5[3];           // +0xe4 SafeZoneLeftEnabled
  float sz_left_min, sz_left_max;       // +0xe8 SafeZoneLeftAngleMin / Max (radians)
  uint8_t sz_fwd_on, pf1[3];            // +0xf0 SafeZoneForwardEnabled
  float sz_fwd_min, sz_fwd_max;         // +0xf4 SafeZoneForwardDistMin / Max
  uint8_t sz_left_pos, sz_left_neg;     // +0xfc lateral safe zone at its edge (or off), on the + / - side
  uint8_t sz_fwd_near, sz_fwd_far;      // +0xfe forward safe zone below min (or off) / above max
  float fall_time;                      // +0x100 time the target has been moving down faster than 5 m/s
  float fall_delay;                     // +0x104
  uint8_t fall_on, p109[3];             // +0x108
  float catchup;                        // +0x10c weight toward the target, decays over catchup_time
  float catchup_hold;                   // +0x110
  float catchup_time;                   // +0x114
  Vec3 hold_offset;                     // +0x118 offset in the target's frame while holding
  float hold_offset_rate;               // +0x124 MoveTowards rate of hold_offset to 0
  uint8_t hold;                         // +0x128
  uint8_t hold_offset_decay;            // +0x129
  uint8_t snap;                         // +0x12a
  uint8_t snap_vel;                     // +0x12b on a snap: velocities from the position change
  uint8_t signed_axes;                  // +0x12c axes along up / actor right / forward instead of the lag directions
  uint8_t reset_on_cross;               // +0x12d zero a velocity whose sign matches the lag's
  uint8_t vel_sign;                     // +0x12e give the velocities the lag's signs
  uint8_t p12f;
};
static_assert(sizeof(CameraTargetBlender) == 0x130);
static_assert(offsetof(CameraTargetBlender, pos) == 0x48 && offsetof(CameraTargetBlender, fwd_vel) == 0x9c);
static_assert(offsetof(CameraTargetBlender, lead_from) == 0xc0 && offsetof(CameraTargetBlender, sz_left_on) == 0xe4);
static_assert(offsetof(CameraTargetBlender, fall_time) == 0x100 && offsetof(CameraTargetBlender, hold) == 0x128);

// Engine reads of one update 0x33343f0.
struct CameraTargetGame {
  float dt;            // State_Dt 0x29ba820 of the component
  bool hold_req;       // r9b: !0x3361940(...), forces the holding path
  bool debug;          // global 0x14c1fe930, forces the holding path
  bool has_target;     // the Camera component's CameraTarget (0x2983930) exists
  Mat4 actor;          // [[blender+0x10]] (identity 0x14a019980 when null)
  Vec3 pos;            // CameraTarget vf 0x50 (holding path)
  Mat4 mat;            // CameraTarget vf 0x58 (rows 0..2 holding, all rows tracking)
  Vec3 up;             // CameraTarget vf 0x60
  Vec3 offset;         // CameraTarget vf 0x98 (tracking)
  Vec3 vel;            // CameraTarget vf 0x68 (tracking)
};

// 0x3333540(blender, d, snap).
void CameraTargetBlender_Apply(CameraTargetBlender& b, const CameraTargetTrackData& d, bool snap);
// 0x33343f0: returns pos.
Vec3 CameraTargetBlender_Update(CameraTargetBlender& b, const CameraTargetGame& g);

// Setters called by hero code. snap also sets the current value (otherwise it eases toward the target).
// 0x3333e10: up gain / damp targets (Swing UpdateMotion 0x133b2b0, 0x133ae60).
void CameraTargetBlender_SetUp(CameraTargetBlender& b, float gain, float damp, bool snap);
// 0x3333e30: up targets back to the config values.
void CameraTargetBlender_ResetUp(CameraTargetBlender& b, bool snap);
// 0x3333d50: forward targets back to the config values.
void CameraTargetBlender_ResetForward(CameraTargetBlender& b, bool snap);
// 0x3333e60: forward and left gain / damp overrides (1e30 = none).
void CameraTargetBlender_SetOverrides(CameraTargetBlender& b, float gain, float damp);
// 0x3333e90: left gain / damp override.
void CameraTargetBlender_SetLeftOverride(CameraTargetBlender& b, float gain, float damp);
// 0x3333f10: lead from its current value to max(to, 0) over `time` seconds (at once below 0.001); 0x3333eb0 is
// this with to = 12.
void CameraTargetBlender_Lead(CameraTargetBlender& b, float to, float time);
// 0x3333f70: the next tracking step zeroes an axis velocity whose sign matches its lag.
void CameraTargetBlender_ResetOnCross(CameraTargetBlender& b);
// 0x3333fc0.
void CameraTargetBlender_SetPos(CameraTargetBlender& b, const Vec3& p);
// 0x3333fd0: per-axis signed springs (the tracking step's signed path).
void CameraTargetBlender_SetSignedAxes(CameraTargetBlender& b, bool on);
// 0x3333fe0: full catch-up, held for `hold` seconds, then fading out over `time`.
void CameraTargetBlender_Catchup(CameraTargetBlender& b, float hold, float time);
// 0x3334000: the next update puts the position on the target; with vel, the axis velocities from that jump.
void CameraTargetBlender_Snap(CameraTargetBlender& b, bool vel);

}  // namespace msm2::camera
