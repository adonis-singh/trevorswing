// HeroStateParkourPivotToDismountJump (ClassInfo 0xb247bb0, processor vtable 0x5457f70, 0x118 bytes) and its driver
// HeroStateParkourPivotToDismountJumpLocal (0xb247cb0, vtable 0x5458040, 0x198 bytes): the turn on the spot before a
// ledge drop, requested by TransitionJumpDownFromLedge (state_jump_down.h) with a PivotDismountRequest. The clip's root
// motion moves the hero (HeroSimpleMotionUpdate/Action); when it ends the driver runs TransitionJumpDownFromLedge
// again with `force` set.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_jump_dismount.h"
#include "msm2/state_jump_down.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// The processor after its HeroState record (+0x100).
struct PivotDismountProcTail {
  Vec3 dir;        // +0x100 request +0x24
  float pivot;     // +0x10c request +0x30 (graph variable 0x995ee29c)
  uint32_t anim;   // +0x110 request +0x38
  uint8_t entity;  // +0x114 the requested clip has an entity
  uint8_t pad115[3];
};
static_assert(sizeof(PivotDismountProcTail) == 0x118 - 0x100);

struct PivotDismountProcCalls {
  virtual void StateOnEnter() = 0;                 // State_OnEnter 0x3673ab0(this, request)
  virtual void MoverFlagsOn() = 0;                 // [cache+0xf8] +0x154 |= 1, +0x77c |= 0xa0, not null-checked
  virtual bool HasMover() = 0;                     // [cache+0xf8] != null
  virtual void MoverFlagsOff() = 0;                // [cache+0xf8] +0x154 &= ~1, +0x77c &= ~0xa0
  virtual const GraphStateEntity* Entity() = 0;    // 0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70)), null without
  virtual double FrameDt() = 0;                 // frame dt, .data f64 0xc10e6e8
  virtual void SetVar(uint32_t hash, float v) = 0;  // 0x28cebc0([cache+0x50], hash, v)
  virtual uint32_t RequestClip(uint32_t anim) = 0;  // AnimGraph_Request 0x28c7080([cache+0x50], &h, anim, -1, 0, 0)
  virtual bool HasEntity(uint32_t handle) = 0;     // 0x28b6720(0xba9da60, handle) != null
  virtual void SetRate(float r) = 0;               // 0x28ce590([cache+0x50], r, 0)
  virtual void SetProcFlags() = 0;                 // HeroState_SetProcFlags 0x119e120(this, 1)
  virtual void Cache1f0Enter() = 0;                // 0xfbadc0([cache+0x1f0]), not null-checked
  virtual void BaseOnExit() = 0;                   // StateProcessorBase OnExit 0x3674a80
  virtual bool HasCache1f0() = 0;                  // [cache+0x1f0] != null
  virtual void Cache1f0Exit() = 0;                 // 0xfbad50([cache+0x1f0])
};
// OnEnter vf11 0x12f63a0.
void PivotDismountProcOnEnter(PivotDismountProcTail& t, const PivotDismountRequest& r, PivotDismountProcCalls& c);
// OnExit vf13 0x12f6520.
void PivotDismountProcOnExit(PivotDismountProcCalls& c);
// One processor of the processor batch 0x12f65c0 (flags +0x25 bit 0 set, bit 1 clear; also 0x12f66e0 for one
// processor): the layer 0 rate back to 1 every frame, after the frame's graph advance. OnEnter's GraphStateRate is 0
// when the state before it is mid-clip (a landing, BeamIdle's loop), so the pivot clip holds its first pose for the
// entry frame only (corners_turns 4577: SetRate 0 at OnEnter, the batch's 1 after the advance).
void PivotDismountProcUpdate(PivotDismountProcCalls& c);

// The driver after its StateDriver record (+0x140).
struct PivotDismountTail {
  Mat4 start;      // +0x140 actor transform at OnEnter (identity 0xa019980 without one)
  Vec3 dir;        // +0x180 request +0x24
  float animEnd;   // +0x18c -1 from OnEnter: the clip counts as done from this time
  float dist;      // +0x190 request +0x34
  uint8_t run;     // +0x194 request +0x3c
  uint8_t mount;   // +0x195 request +0x3e
  uint8_t pad196[2];
};
static_assert(sizeof(PivotDismountTail) == 0x198 - 0x140 && offsetof(PivotDismountTail, dir) == 0x40);

struct PivotDismountDriverCalls {
  virtual void BaseOnEnter() = 0;                  // StateDriverBase OnEnter 0x3678b70(this, request)
  virtual const Mat4& ActorTransform() = 0;        // [[drv+0x10]] (0xa019980 when null)
  virtual void Motion() = 0;                       // drv +0xf0/+0xf8 = classes HeroSimpleMotionUpdate/Action (0x3505f00)
  virtual void Cache108Modes() = 0;                // [cache+0x108] +0x80 = 1, +0x84 = 2, not null-checked
  virtual void CacheD8Flags() = 0;                 // [cache+0xd8] +0x744 |= 0x45
  virtual void FreeRunEnter() = 0;                 // 0x10a3140([cache+0x240])
};
// OnEnter vf11 0x12f6730.
void PivotDismountOnEnter(PivotDismountTail& t, const PivotDismountRequest& r, PivotDismountDriverCalls& c);

struct PivotDismountMotionCalls {
  virtual float EventTime(uint32_t event) = 0;  // 0x3256ed0([drv+0x10], event, 0): the clip's event time, < 0 without
  virtual Vec3 PlatformDelta() = 0;             // 0x35136a0([cache+0xf8], &out): the mover platform's move this frame
  virtual Vec3 ActorPosition() = 0;             // Driver_ActorPosition 0x29ba760
  virtual Vec3 GraphRootPos() = 0;              // [cache+0x50] +0x5c4: the layer 0 clip's root position
  virtual bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], ...)
  // StateDriver_SendMessageA 0x3678bf0 of message type drv +0xf8 ('HeroSimpleMotionAction'): 0xcb86ef8f disp,
  // 0xb37847ee facing, 0x7a248ff0 turned.
  virtual void Send(const Vec3& disp, const Vec3& facing, bool turned) = 0;
};
// The driver batch 0x12f69a0's step 0x12f6b30 (its dt argument is unused): the clip end from event 0x3bff28c9 on the
// first frame, the start transform carried by the platform, and the move that puts the hero at the clip's root
// position in the start frame, facing dir.
void PivotDismountMotion(PivotDismountTail& t, PivotDismountMotionCalls& c);

struct PivotDismountCheckCalls {
  virtual bool ClipPlaying() = 0;                  // [cache+0x50] +0xa0 bit 0 set and +0xa8 bit 0 clear
  virtual float AnimTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual bool TmVf47() = 0;                       // [drv+0x110] vf +0x178
  virtual bool TmVf223() = 0;                      // vf +0x6f8(0x85a6f299, 0)
  virtual bool TmVf224() = 0;                      // vf +0x700(0, 0, 0)
  virtual bool JumpDown(const JumpDownParams& p) = 0;  // vf +0x320 TransitionJumpDownFromLedge 0x1113f00
};
// CheckTransitions vf12 0x12f6830.
bool PivotDismountCheck(const PivotDismountTail& t, PivotDismountCheckCalls& c);

}  // namespace msm2::state
