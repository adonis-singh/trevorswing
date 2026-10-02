// The jump-family states' camera callback: HeroStateJumpLocal vf43 0x12ec730 -> vf44 0x12ec760 (shared by the
// 19 HeroStateJumpLocal / HeroStateFallLocal classes). The driver's vf10 0x12e7c20 registers it for
// StateUpdateCameraCallbackEvent, which HeroCameraManager::Update 0x10665a0 dispatches (0x29ba890) before the
// camera target update 0x1064220. It moves point A of the target's mode 3 (set by JumpOnEnter) along with the
// hero: from the camera target position, the hero's horizontal and vertical moves sprung, its height kept under
// the predicted ceiling and above the mover's clamp plane. docs/re/swing-camera.md 5d.
#pragma once
#include <cstdint>

#include "msm2/landing_predictor.h"
#include "msm2/mover.h"
#include "msm2/state_fall_enter.h"

namespace msm2::state {

// [actor+0], the actor's transform block (0x378800 returns +0x30).
struct ActorBounds {
  Mat4 m;
  Vec3 center;  // +0x40 bounding sphere centre in the actor's frame
};
static_assert(offsetof(ActorBounds, center) == 0x40);

// The camera's view frustum: component 0xbae3190 of the camera entity (cm vf 0x58 -> 0x28a8970), its +0x50
// object, +0x2e0: (normal, d) per plane, inside where p.n + d > 0.
struct ViewPlanes {
  Vec4 p[6];
};

struct JumpCameraEnv {
  virtual Mat4 CameraTarget() = 0;           // HeroCameraManager vf36 0x1059a40(cm, &m, 0): CameraTargetManual matrix
  virtual Vec3 CameraTargetOffset() = 0;     // 0x105cee0(cm): +0x130, turned by that matrix with +0x149
  virtual float CameraHeight() = 0;          // cm +0x3e4: FollowController +0x3c, the blended block's height
  virtual void CameraAt(const Vec3& p) = 0;  // 0x1061090(cm, 0, &p, 0x19)
  virtual Vec3 Position() = 0;               // 0x378800(actor)
  virtual const ActorBounds* Bounds() = 0;   // [actor+0], may be null
  virtual const ViewPlanes* View() = 0;      // null without the camera entity or its view
  virtual Vec3& Carry() = 0;                 // 0xb247100 (JumpEnterGlobals::carry)
};

// 0x2c6e280(view, &p, r): the sphere at p with radius r is inside all six planes.
bool ViewPlanes_Contain(const ViewPlanes& v, const Vec3& p, float r);

// vf44 0x12ec760(driver, dt). land: the processor's landing predictor (processor +0x108); m: [cache+0xf8].
void JumpCamera_Update(FallDriver& s, const predict::TrajectoryResult& land, const mover::MoverStandard& m, float dt,
                       JumpCameraEnv& env);
// vf43 0x12ec730: vf44, then +0x372 = 0, +0x39d = 0.
void JumpCamera_Callback(FallDriver& s, const predict::TrajectoryResult& land, const mover::MoverStandard& m, float dt,
                         JumpCameraEnv& env);

}  // namespace msm2::state
