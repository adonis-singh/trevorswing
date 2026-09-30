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
};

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

}  // namespace msm2::camera
