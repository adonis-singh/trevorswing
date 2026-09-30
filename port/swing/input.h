// Swing input and configuration update 0x1333910. Notes: docs/re/swing-physics.md.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// Stick, camera and settings queries of 0x1333910.
struct SwingInputWorld {
  // HeroCameraManager vf16 (+0x80) 0x1059030: camera transform (read again by 0xf30200 when the tracker
  // overrides the stick).
  virtual Mat4 CameraMatrix() = 0;
  // 0x144e060(out, actor, &mag, &angle, 1, 0.08, *(f32*)0x1499c1828, 0, 0x4453c00, 0x73420c96, 0, 1, 0).
  virtual Vec3 StickWorldDirection(float* mag, float* angle) = 0;
  // 0x1457950(out, &stick, &cam_xf, max_angle).
  virtual Vec3 StickTurn(const Vec3& stick, const Mat4& cam_xf, float max_angle) = 0;
  // 0x29bd7b0(&handle) -> object; when there is one, *stick = *0x145d140(object, out, stick).
  virtual void StickObject(uint32_t handle, Vec3* stick) = 0;
  // 0x145e9d0(actor, stick) -> al.
  virtual bool StickOverride(Vec3* stick) = 0;
  // 0x145f1f0(actor, stick, limit, flag).
  virtual void StickClamp(Vec3* stick, float limit, bool flag) = 0;
  // 0x3603c70 GetGameSetting(0x14b6c9270, &id) -> xmm0.
  virtual float GameSetting(uint32_t id) = 0;
};

// 0x1333910 UpdateInputAndConfig(this, dt): camera and actor transforms, world stick direction and strength,
// input strength filter, tuning pointers and assist-dependent weights.
void Swing_UpdateInputAndConfig(SwingDriver& d, SwingEnv& e, SwingInputWorld& w, float dt);

}  // namespace msm2
