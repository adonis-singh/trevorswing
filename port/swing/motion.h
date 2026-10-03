// HeroStateSwingLocal::UpdateMotion 0x133b2b0: one swing tick. Notes: docs/re/swing-physics.md.
#pragma once
#include "facing.h"
#include "input.h"
#include "msm2/swing.h"

namespace msm2 {

// HeroStateSwingAction message fields (0x3093b20 field lookup + 0x3505730 write, posted by 0x3678bf0).
struct SwingAction {
  Vec3 disp;            // 0xcb86ef8f
  Vec3 facing;          // 0xb37847ee
  Vec3 vel;             // 0x44d96bd9, driver +0x598
  Vec3 dir;             // 0x25f068d0, driver +0x5bc
  float yaw_rate;       // 0x5becae87, driver +0x634
  uint8_t facing_flag;  // 0x7a248ff0
};

// Engine services UpdateMotion uses besides those of Physics, UpdateInputAndConfig and Facing.
struct SwingMotionWorld : SwingWorld, SwingInputWorld, SwingFacingWorld {
  // Mover vf16 350f0e0: collider reads flag0, entry blend flag1. Default runs the native numeric body.
  virtual Vec3 MoverVelocity(const MoverStandard& mover, bool excludePlatform);
  // 0x2cf66b0 Transform::SetMatrix(actor transform, &m, transform+0x70).
  virtual void SetActorMatrix(const Mat4& m) = 0;
  // 0x1007ee0(&actor position): volume object stored at +0x3c8.
  virtual uint64_t VolumeObject(const Vec3& pos) = 0;
  // 0x1468b90(actor, &+0x71c, &+0x720).
  virtual void GravityVolumes(float* f71c, float* f720) = 0;
  // Asynchronous collision tests read by SwingCollider_Update 0x14684c0.
  virtual attach::CollisionQueries& Collisions() = 0;
  // 0x1060cd0(HeroCameraManager, yaw, weight).
  virtual void CameraSwingTurn(float yaw, float weight) = 0;
  // Camera component of HeroPointerCache+0x108 handle +0x1a8 (0x28a8970, 0x29bd860 / 0x29bea20); false when
  // there is none. 0x33339b0 -> (t0, t1), 0x33339a0 -> (c0, c1).
  virtual bool CameraBlendRange(float* t0, float* t1, float* c0, float* c1) = 0;
  // 0x3333e10(component, a, b, 1).
  virtual void SetCameraBlendRange(float a, float b) = 0;
  // 0x113a4e0([driver+0x110], on).
  virtual void SetSteepUpswing(bool on) = 0;
  // HeroCharacter (HeroPointerCache+0x50) byte at off (+0xa0, +0xa8).
  virtual uint8_t CharacterByte(uint32_t off) = 0;
  // Time of a state value with time source flags 2, 4 or 8 (0x3676910).
  virtual float StateClock(const SwingStateValue& sv) = 0;
  // 0x3678bf0(driver, message).
  virtual void PostAction(const SwingAction& a) = 0;
  // 0x2a3eea0(0xbb51c20, hash, actor id 0x29ba730, ...) from 0x133c7e0.
  virtual void PostPitch(uint32_t hash) = 0;
};

struct SwingMotionEnv : SwingEnv {
  double now;       // g_now 0xc10e6e0 (state value time source)
  bool g279a63;     // byte 0xc279a63: set disables the steep upswing flag
};

// 0x133b2b0 UpdateMotion(this, dt). e.world must be w.
void Swing_UpdateMotion(SwingDriver& d, SwingMotionEnv& e, SwingMotionWorld& w, float dt);

}  // namespace msm2
