// HeroTransitionManager TransitionWallRunInnerCorner 0x1128a70 (HTM slot +0x5e0, vf188), called by the wall run's
// CheckTransitions 0x1422150: at an inner corner (the wall probe's lane fan B found a runnable wall ahead) the wall run
// re-enters HeroStateWallRunMove on that wall. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstdint>

#include "msm2/camera_layout.h"
#include "msm2/math.h"

namespace msm2::wallrun {

// HeroTransitionManager fields it reads.
struct InnerCornerInput {
  Vec3 pos;           // +0x710 hero position
  Vec3 f76c;          // +0x76c
  Vec3 lastNormal;    // +0xab4 the last inner corner's wall normal
  double until;       // +0xac0 until then a wall within 0.85 of lastNormal is refused
};

// The HeroStateWallRunMove request (ctor 0x14204d0, 0x14140a0(&q, &point, &normal, handle), 0x14206e0(&q, &up)),
// then +0x5c anim, +0x60 the WallRun_Angle value, +0x68 = 1.
struct InnerCornerRequest {
  Vec3 point, normal;
  uint32_t handle;
  Vec3 up;
  uint32_t anim;
  float angle;
};

struct InnerCornerCalls {
  virtual ~InnerCornerCalls() = default;
  // 0xf508f0([cache+0x290], &point, &normal, &handle): the probe's collect-all 0xf4fd90, then fan B (the lane fan):
  // false unless its okA (+0x196c); its point +0x1938, normal +0x1944, entity +0x1924.
  virtual bool LaneFan(Vec3* point, Vec3* normal, uint32_t* handle) = 0;
  virtual double Now() = 0;  // f64 .data 0xc10e6e0
  // The ray query (request type 3 without the hero's actor, flag bit 0 cleared: 0x2bcdee0 / 0x2be4170 / 0x2bd6cd0 /
  // 0x2bd6bc0, released by 0x2bd6b90) and its casts 0x2c00720([0x9f57530], &q, &from, &to, name): false without a
  // hit, else CollResult_HitPosition 0x2bf1a40(result, 0) when `pos` is given.
  virtual void RayBegin() = 0;
  virtual bool Ray(const Vec3& from, const Vec3& to, Vec3* pos) = 0;
  virtual void RayEnd() = 0;
  // 0x28d2a10([cache+0x50]+0x70, &v, 0x4c4ff823 WallRun_Angle, 1) with v = 0 before the call: v.
  virtual float WallRunAngle() = 0;
  // 0xf74430([cache+0x108]+0xc98): the swing camera's base and air blends restart (SwingCam +0x130 = +0x124,
  // +0x168 = +0x180, +0x148 = 0 (8 bytes), +0x19c = 0).
  virtual void CameraCornerReset() = 0;
  // HeroTransitionManager +0xab4 = normal, f64 +0xac0 = until.
  virtual void SetLast(const Vec3& normal, double until) = 0;
  // [tm+0x50] vf+0x50(0xb25edc0 HeroStateWallRunMove, &q).
  virtual bool Request(const InnerCornerRequest& q) = 0;
};

// 0x1128a70(tm, &normal, &vel_dir, run_dist): the wall run's normal, direction of travel and run distance.
bool TransitionWallRunInnerCorner(const InnerCornerInput& in, const Vec3& normal, const Vec3& velDir, float runDist,
                                  InnerCornerCalls& c);

// 0xf74430(swing camera): the base and air direction blends start again from where they are.
void SwingCamCornerReset(camera::SwingCam& m);

}  // namespace msm2::wallrun
