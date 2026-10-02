// MSM2 0x28c8f30(graph, &facing, &req): the hero graph's facing request. The wall crawl's forced facing, the wall
// run, the point launch, the swing and the swing kick call it. It turns the actor's forward (row 2) toward
// req.dir projected off the actor's up (row 1), clamped to dt * req.max_rate:
// - outside the request's clip-time window [f10, f14): the forward rotated by the graph's frame root rotation
//   (+0x53c); returns whether the clip's remaining root motion turns at all;
// - when the remaining root motion turns: that turn, scaled so the whole of it would reach req.dir, about the
//   frame root rotation's axis in world space; returns true;
// - otherwise (unless f19) a turn about up by the angle to req.dir times the clip's remaining-progress ratio;
//   returns false.
// "Remaining root motion" is 0x28ccbe0 when graph +0x48 bit 1 is set and f14 reaches the clip's end, else
// 0x28cbf10: the layer 0 clip's root motion from its previous time to f14. With f1a and f14 before the clip's end
// the target is first rotated back by the clip's root rotation after f14.
#pragma once

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/wallrun.h"

namespace msm2::anim {

// The layer 0 clip instance (Handle_Get 0x28d2480(graph+0x70) -> EntityRegistry_Lookup 0x28b6720).
struct ClipClock {
  float prevPhase;  // +0x3f0
  float phase;      // +0x3f4
  float duration;   // +0x400
};

struct FacingWorld {
  virtual Mat4 ActorMatrix() = 0;     // 0x3967b0([graph+0x10]): the actor's world matrix, rows divided by the scale
  virtual Mat4 ActorTransform() = 0;  // [[graph+0x10]]: the actor's transform as stored (.data 0xa019980 identity without)
  virtual float Dt() = 0;             // State_Dt 0x29ba820(graph)
  virtual const ClipClock* Clip() = 0;  // null without a layer 0 clip
  virtual bool RootHold() = 0;          // graph +0x48 bit 1
  // 0x28cbe50(graph, layer 0 handle, out, t0, t1): the clip's root rotation from time t0 to t1 (out +4); identity
  // without the clip.
  virtual Quat ClipRoot(float t0, float t1) = 0;
  virtual Quat RootToEnd() = 0;  // 0x28ccbe0(graph, out, 1): out +4
  virtual Quat FrameRoot() = 0;  // graph +0x53c
};

// When f14 is before the clip's previous time, 0x28cbf10 returns without filling its output and the engine reads
// unwritten stack as the remaining root motion. Outside the window (the usual case: the clip time is past f14)
// only the return value depends on it, and the port returns false; inside it (the phase went back, a wrap or a
// restart) the port takes no turn from it.
bool RequestFacing(const wallrun::FacingRequest& r, Vec3* facing, FacingWorld& w);

// 0x28ccbe0(graph, out, frame): layer 0's root motion from now to its clip's end, the rigid matrix product
// clip * InverseRigid(pose) decomposed; clip is the +0x628 cache of 0x28cbe50 over [0, 1e6], pose the +0x5b0
// record (root motion from the clip's start to now), both identity without a clip. With frame, this frame's root
// step (+0x53c, +0x54c) is added on: t + step.t, QuatMul(q, step.q).
launch::RootDelta RootToEnd(const launch::RootDelta& clip, const launch::RootDelta& pose,
                            const launch::RootDelta* step);

}  // namespace msm2::anim
