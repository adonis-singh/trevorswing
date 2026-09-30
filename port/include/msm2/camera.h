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
};

// 0xf75120: FOV channel (m.fov, m.fov_vel).
void SwingCam_Fov(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf76160: X offset (m.x). Wingsuit branch not ported (aborts).
void SwingCam_XOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w);
// 0xf76630: Y offset (m.y_raw, m.y) and dive Y blend (m.dive_y).
void SwingCam_YOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
void SwingCam_ZOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);

}  // namespace msm2::camera
