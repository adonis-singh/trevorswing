// MSM2 0x28c7f70(graph, &disp, &facing, &speedRatio, &req): the hero graph's warp request, the facing request
// 0x28c8f30's sibling that also moves. It returns this frame's displacement toward req.pos and the facing toward
// req.dir. HeroStateWallRunRangedEntry's jump to its launch point calls it, and so do about 20 other states.
// - Outside the clip-time window [t0, t1): the graph's frame root step (+0x538, translation scaled by the actor's
//   scale) through the actor's rotation, the forward rotated by its rotation; *speedRatio = 1; returns whether the
//   clip's remaining root motion turns.
// - Inside: the error to the target (less the clip's root motion after t1 when afterWindow) split along the
//   actor's up. Each part moves by the frame's share of the clip's remaining root motion in that part, scaled
//   to the error (rate * dt without remaining motion), at most maxSpeed * dt. *speedRatio = |remaining| /
//   |error| when the error is over 0.1 m. The facing turns as in RequestFacing with this request's forward,
//   window, flags and maxTurn.
#pragma once

#include "msm2/anim_facing.h"
#include "msm2/launch.h"

namespace msm2::anim {

// 0x28c7f70's request (0x4c bytes). from / forward are unset at 1e30 in x: the actor's position / forward.
struct WarpRequest {
  Vec3 pos;           // +0x00
  Vec3 dir;           // +0x0c
  Vec3 from;          // +0x18
  Vec3 forward;       // +0x24
  float hRate;        // +0x30
  float vRate;        // +0x34
  float maxSpeed;     // +0x38
  float maxTurn;      // +0x3c
  float t0;           // +0x40
  float t1;           // +0x44
  uint8_t flip;       // +0x48 RequestFacing's f18
  uint8_t keepDir;    // +0x49 f19
  uint8_t afterWindow;  // +0x4a f1a
  uint8_t scaled;     // +0x4b
};
static_assert(sizeof(WarpRequest) == 0x4c);

struct WarpWorld : FacingWorld {
  // [[graph+0x10]] +0x70 (.rdata 0x837c650 (1, 1, 1) without a transform); read when req.scaled.
  virtual Vec3 ActorScale() = 0;
  // 0x28cbe50(graph, layer 0 handle, out, t0, t1): out +4 rotation, +0x14 translation in the clip's root frame at
  // t0 (as graph +0x538); identity without the clip.
  virtual launch::RootDelta ClipMotion(float t0, float t1) = 0;
  virtual launch::RootDelta MotionToEnd() = 0;  // 0x28ccbe0(graph, out, 1)
  virtual launch::RootDelta FrameMotion() = 0;  // graph +0x538: rotation +0x53c, translation +0x54c
  virtual Quat ClipPose() = 0;                  // graph +0x5b4: layer 0's root rotation from the clip start
};

// The remaining root motion is 0x28cbf10 / 0x28ccbe0 as in RequestFacing. When t1 is before the clip's previous time
// 0x28cbf10 leaves it unwritten and the engine reads stack. Outside the window (the clip past t1) only the return
// value depends on it: the port returns false, as on every such recorded call (dev/air_dodge, HeroStateDodgeToWall's
// motion: 12 frames, HeroState_Move turn 0). Inside the window (a wrap or a restart) the port throws.
bool RequestWarp(const WarpRequest& r, Vec3* disp, Vec3* facing, float* speedRatio, WarpWorld& w);

}  // namespace msm2::anim
