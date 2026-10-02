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
// 0x33341a0(b, time): hold, with hold_offset decaying to 0 over `time` (rate -1 for time < 0, 1e30 under 1 ms). The
// offset is first retaken in the frame of the camera actor's transform component 0xbae3190; the host's camera actor
// has none, so it is kept.
void CameraTargetBlender_Hold(CameraTargetBlender& b, float time);
// 0x33336a0: hold and hold_offset_decay off.
void CameraTargetBlender_HoldRelease(CameraTargetBlender& b);

// ---- The hero camera's target: HeroCameraManager 0x1064220 (Update 0x10665a0) writes the CameraTargetManual
// (ClassInfo 0xae71c80, handle cm+0x1bc) that the blender and the mover read. docs/re/swing-camera.md 5d.

// The target point source, cm+0x80: point A by mode, blended from point B over `duration` (0x1063c60). Points by
// mode (0x105d2e0), with M the hero actor matrix: 0 the mover's smoothTarget moved onto M's up axis through M's
// position; 1 M's position; 2 the animation value cm+0x384 in M; 3 the point; 4 the point moved along M's up to
// the smoothTarget; 5 the point.
struct CameraTargetSource {
  int32_t mode;          // +0x00 mode of point A
  int32_t release;       // +0x04 3 / 4: mode 0 once the mover's contact time is >= 0 (0x1064e60)
  Vec3 out;              // +0x08 the target point
  Vec3 a;                // +0x14 point A (modes 3-5; 0x1061090 writes it)
  int32_t mode_b;        // +0x20 mode of point B; 5 (B = the last output) after a mode change
  int32_t b_kind;        // +0x24 1, or 2: the held B - A along the target's up only
  int32_t b_kind_req;    // +0x28 b_kind of the next mode change when restart is set (0 none)
  Vec3 b;                // +0x2c point B
  Vec3 b_off;            // +0x38 B - A, held while the blend runs with flags2 bit 2
  float time;            // +0x44 blend time left
  float duration;        // +0x48 blend duration
  float duration_req;    // +0x4c duration of the next blend, -1 none
  // +0x50: bit 0 A and B ride the mover's surface (modes 3 / 4); bits 1 / 2 A's heightC / heightGround clamps
  // (modes 3 / 4), 3 / 4 B's; 5 / 6 A / B without the heightC clamp (mode 1); 7 A without the heightGround clamp.
  uint8_t flags;
  uint8_t flags2;        // +0x51 bit 0 B without the heightGround clamp (mode 1); 1 restart; 2 hold B - A
  uint8_t pad52[2];
};
static_assert(sizeof(CameraTargetSource) == 0x54 && offsetof(CameraTargetSource, b_off) == 0x38);

// HeroCameraManager +0x80..+0x18c.
struct HeroCameraTarget {
  CameraTargetSource src;   // +0x80
  CameraTargetSource prev;  // +0xd4 src at the end of the last update
  uint8_t pad128[8];
  Vec3 off;                 // +0x130 offset of the target point, eased toward off_to (rate -5)
  Vec3 off_to;              // +0x13c
  uint8_t off_platform;     // +0x148 off / off_to turn with the surface (without off_local)
  uint8_t off_local;        // +0x149 off is in the actor's frame
  uint8_t pad14a[2];
  Vec3 vel_ovr;             // +0x14c target velocity with vel_ovr_on
  uint8_t vel_ovr_on;       // +0x158
  uint8_t pad159[3];
  Vec3 push;                // +0x15c added to the surface velocity times dt for one update
  Vec3 from;                // +0x168 the point the target leaves (rides the camera's surface)
  float w;                  // +0x174 from -> src.out
  float delay;              // +0x178 time before w moves
  float w_vmax, w_acc, w_dec;  // +0x17c..+0x184 ProfileStep of w toward 1
  float w_vel;              // +0x188
};
static_assert(sizeof(HeroCameraTarget) == 0x10c && offsetof(HeroCameraTarget, off) == 0xb0 &&
              offsetof(HeroCameraTarget, from) == 0xe8);

// HeroCameraManager +0x2f0: the yaw the surface turned the target by, sprung back to 0.
struct HeroCameraTargetYaw {
  float yaw;     // +0x2f0
  float vel;     // +0x2f4
  uint8_t on;    // +0x2f8
};

// The fields of the CameraTargetManual that 0x1064220 writes.
struct CameraTargetManual {
  uint8_t hdr[0x48];
  uint32_t f48[2];           // +0x48 [[cm+0x68]+0x50]
  uint8_t pad50[0x28];
  Mat4 mat;                  // +0x78 vf 0x58; row 3 (+0xa8) is vf 0x50
  Vec3 surface_vel;          // +0xb8 vf 0x98: the velocity of the surface the hero is on
  Quat turn;                 // +0xc4 vf 0xa0
  Vec3 vel;                  // +0xd4 vf 0x68: velocity relative to the surface
  uint8_t pade0[0xc];
  Vec3 up;                   // +0xec vf 0x60: the actor's up
  uint32_t surface;          // +0xf8 the surface's id (0x3513610), vf 0xa8 resolves it
};
static_assert(sizeof(CameraTargetManual) == 0xfc && offsetof(CameraTargetManual, mat) == 0x78 &&
              offsetof(CameraTargetManual, vel) == 0xd4 && offsetof(CameraTargetManual, up) == 0xec);

// Engine reads of the target update.
struct CameraTargetInputs {
  Mat4 actor;                // [[cm+0x10]], identity when null
  // The hero's mover [[cm+0x78]+0xf8] (MoverStandard).
  Vec3 smooth_target;        // +0x6a0
  float height_ground;       // +0x440
  float height_c;            // +0x448
  bool valid_b;              // +0x460
  float point_b_y;           // +0x398
  float contact_time;        // +0x6dc
  bool contact;              // +0x1a8
  Vec3 contact16c;           // +0x16c
  Quat surface_turn;         // +0x72c (0x3513a20)
  Quat surface_rot;          // 0x35137d0: the surface's rotation, identity without one
  Vec3 surface_vel;          // 0x35136a0
  uint32_t surface;          // 0x3513610
  bool lift;                 // [[cm+0x78]+0xa8] exists and its vf 0x60(0x800) is false
  // HeroCameraManager.
  Vec3 anim;                 // +0x384 animation value 0x6fa4c3e9 (mode 2)
  float cam_height;          // +0x3e4 FollowController blend.v[1]
  Vec3 last_pos;             // +0x1f0 the target position batch 0x105a760 copied after the last update
  Vec3 surface_vel_ovr;      // +0x12e4 with surface_vel_ovr_on (+0x1301)
  Quat turn_ovr;             // +0x12f0 with turn_ovr_on (+0x1300)
  bool turn_ovr_on, surface_vel_ovr_on, no_yaw, no_turn;  // +0x1300, +0x1301, +0x1304, +0x1306 (identity turn)
  uint32_t f48[2];           // [[cm+0x68]+0x50]
};

struct CameraTargetWorld {
  virtual Vec3 riderPoint(const Vec3& p) = 0;          // 0x3533c10(0x35139d0(mover), p)
  virtual Vec3 cameraSurfacePoint(const Vec3& p) = 0;  // 0x3533c10([[cm+0x78]+0x100], p), p without it
  virtual bool joint(Mat4& m) = 0;                     // handle cm+0x12b0 resolves: m = 0x35c35a0(it, m)
  virtual void blenderSnap() = 0;                      // 0x3334000(blender of cm+0x1a8's actor, 0)
};

// 0x105d2e0: the point of `mode` (p for modes 3-5). clamp_c / clamp_ground: the heightC / heightGround clamps of
// modes 3 / 4; skip_c / skip_ground: their absence in mode 1.
Vec3 CameraTarget_Point(int mode, const Vec3& p, bool clamp_c, bool clamp_ground, bool skip_c, bool skip_ground,
                        const CameraTargetInputs& in);
// 0x1063c60: A and B, the blend and src.out. `up` is the target matrix row 1 before this update (vf 0x120).
void CameraTargetSource_Update(CameraTargetSource& s, const Vec3& up, float dt, const CameraTargetInputs& in,
                               CameraTargetWorld& w);
// 0x1064e60: a mode change (or restart) starts a blend from the last output; release to mode 0.
void CameraTargetSource_Begin(HeroCameraTarget& t, const CameraTargetInputs& in);
// 0x1064220.
void HeroCameraTarget_Update(HeroCameraTarget& t, HeroCameraTargetYaw& y, CameraTargetManual& c, float dt,
                             const CameraTargetInputs& in, CameraTargetWorld& w);
// 0x1061090(cm, slot, &p, flags): only slot 0 and a finite p. A = p; flags bit 0 clears the surface ride, bits 3 / 4
// set A's clamps; without bit 1 the source updates with dt 0; bit 2 puts the target on p with zero velocity; bit 5
// snaps the blender.
void HeroCameraTarget_At(HeroCameraTarget& t, CameraTargetManual& c, int slot, const Vec3& p, uint32_t flags,
                         const CameraTargetInputs& in, CameraTargetWorld& w);
// 0x105cee0(cm, &out): the target offset, turned by m (vf36's matrix) with off_local.
Vec3 HeroCameraTarget_Offset(const HeroCameraTarget& t, const Mat4& m);

}  // namespace msm2::camera
