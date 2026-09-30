// MSM2 traversal camera port (docs/re/swing-camera.md). Functions keep the original's names and argument
// order; results of engine queries the originals make (component lookups, hero state, clocks) come in
// through SwingCamWorld, filled by the host (the GTA plugin, or a test from a recording).
#pragma once
#include "msm2/camera_config.h"
#include "msm2/camera_layout.h"
#include "msm2/math.h"

namespace msm2::camera {

// Engine query results read by the SwingCam module during one update.
struct SwingCamWorld {
  // HeroStateSwingLocal component of the hero, when it exists (looked up by 0xf76160 / 0xf75c60).
  bool has_swing = false;
  float swing_turn_rate = 0;  // HeroStateSwingLocal +0x634, deg/s, signed
  // HeroCameraManager 0x105e120: the follow camera is the active camera (no override camera).
  bool follow_active = true;
  // Pitch clamp 0xf739a0 against camera pitch-limit volumes, replayed: null when no volume applies.
  struct PitchClamp {
    float out, w, pitch;  // result pitch, m+0x2e4, m+0x2e8
  };
  const PitchClamp* pclamp = nullptr;
  // 0xf73510: the slipstream target context (asset cfg+0x384, lookup 0x3093c20) exists and is current.
  bool slipstream_active = false;
  // Clocks for StateValue change times (0x3676910): game clocks (f64 at img+0xc10e6e0, img+0xc10e6f8) and
  // the actor's local clock (0x28a5340: (clock - a+0x98) * a+0x90 + a+0xa0) for values bound to an actor.
  double clock = 0, clock_6f8 = 0, actor_clock = 0;
};

// SwingCam::Update result block (m+0x30 points to it): position offset, FOV, three direction vectors.
struct SwingCamBlock {
  Vec3 offset;  // +0x00
  float fov;    // +0x0c
  Vec3 v10, v1c, v28;
};
static_assert(sizeof(SwingCamBlock) == 0x34);

// 0xf75120: FOV channel (m.fov, m.fov_vel).
void SwingCam_Fov(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf76160: X offset (m.x). Wingsuit branch not ported (aborts).
void SwingCam_XOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w);
// 0xf76630: Y offset (m.y_raw, m.y) and dive Y blend (m.dive_y).
void SwingCam_YOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf76cf0: Z offset (m.z), Z bump (m.bump; easing 0x3114970 not ported, aborts) and swing tweak (m.tweak*).
void SwingCam_ZOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf75470: pitch (m.pitch, degrees) toward m.pitch_target. Wingsuit branch uses 0x3114970 (aborts).
void SwingCam_Pitch(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, bool snap,
                    const SwingCamWorld& w);
// 0xf75c60: roll target (m.roll, degrees) and its spring triple (m.roll_gain/damp/speed). Wingsuit
// glide branch not ported (aborts).
void SwingCam_Roll(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w);
// 0xf77810: base offset (m.base toward m.base_to, sub-state StateValue m.sub) and the Z override timer.
// The airborne sub-state (0xf78a50, 0xf785d0, 0xf77ad0) is not ported (aborts).
void SwingCam_BaseOffset(SwingCam& m, const HeroSwingCameraConfig& cfg, float dt, const SwingCamWorld& w);
// 0xf73510: blend of the result block toward the slipstream camera context (m.slip_w). No-op unless the
// context is active; the active body is not ported (aborts).
void SwingCam_Blend(SwingCam& m, SwingCamBlock& blk, const HeroSwingCameraConfig& cfg, float dt, const SwingCamWorld& w);

}  // namespace msm2::camera
