// HeroStateDodgeToWall (processor, ClassInfo 0xb244c70, vtable 0x5454ab0, 0x158 bytes) and HeroStateDodgeToWallLocal
// (driver, ClassInfo 0xb244d70, vtable 0x5454b70, 0x160 bytes): the hero dodges onto a probed wall and holds there.
// Requested by TM +0xd0 TransitionDodgeToWall 0x11050c0 (dodge_to_wall.h; request +0x50 = 1) and TM +0xd8 0x1105280
// (the dodge button's probes, block +0x14b60). Both derive from HeroStateBase / HeroStateBaseLocal: the motion is
// the processor's component batches, not a driver motion vf.
//   processor: OnEnter vf11 0x12cf4b0 (local frame 0x12cfd10, rate 0x12d0080), OnExit vf13 0x12cfa80, batch
//              ClassInfo +0x00 0x12cfbf0 -> motion 0x12d0700 (its dt unused), batch +0x28 0x12cfb80 -> the wall
//              point carried by its entity 0x12d02a0.
//   driver:    OnEnter vf11 0x12d0ce0, CheckTransitions vf12 0x12d0ed0, OnExit vf13 0x12d0e20, batch ClassInfo +0x00
//              0x12d1190 -> 0x12d1290 (the hold clock and the wall normal).
// The clip 0xe3458129 plays with its root motion warped onto pos + 0.3 normal; once it ends (or the driver's
// 0x3bff28c9 event time passes) the driver's clock starts, and after HeroDodgeConfig.DodgeOnWallData.MaxTimeOnWall
// (+0x1140) the hero falls off at 3 m/s along the normal. RE notes: docs/re/abilities/dodge-to-wall.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/anim_warp.h"
#include "msm2/dodge_to_wall.h"
#include "msm2/math.h"

namespace msm2::state {

// The processor after its HeroState record (+0x100).
struct DodgeToWallProc {
  uint32_t line;      // +0x100 the web line's handle (WebLine), released by OnExit (0x29bd730)
  uint32_t entity;    // +0x104 the wall's entity id (request +0x3c's, else +0x44)
  Vec3 pos;           // +0x108 the wall point, world
  Vec3 normal;        // +0x114 its normal, world
  Vec3 localPos;      // +0x120 pos in the entity's frame (pos without an entity)
  Vec3 localNormal;   // +0x12c
  Vec3 target;        // +0x138 pos + 0.3 normal: where the warp puts the hero
  int32_t joint;      // +0x144 request +0x4c: the entity's bone carrying the wall, -1 its transform
  float t0;           // +0x148 max(actor value 0x3425fd39, 0): the warp window's start in the clip
  float t1;           // +0x14c actor value 0xa2db0e32, the clip's duration when negative
  float speed;        // +0x150 the mover's speed toward the target at OnEnter
  uint8_t flags;      // +0x154 bit 0 the clip ended, 1 rate set, 2 request +0x50, 3 warp (bit 2 or speed > 4), 4 near
  uint8_t pad155[3];
};
static_assert(sizeof(DodgeToWallProc) == 0x158 - 0x100 && offsetof(DodgeToWallProc, target) == 0x38 &&
              offsetof(DodgeToWallProc, flags) == 0x54);

// The driver after its StateDriver record (+0x140).
struct DodgeToWallDriver {
  uint32_t entity;    // +0x140 as the processor's
  Vec3 normal;        // +0x144 request +0x30, then the processor's normal flattened (0x12d1290)
  double start;       // +0x150 the actor clock when the hold started, -1 before
  float holdEvent;    // +0x158 actor value 0x3bff28c9 (1e30 until read)
  uint8_t holdRead;   // +0x15c
  uint8_t pad15d[3];
};
static_assert(sizeof(DodgeToWallDriver) == 0x160 - 0x140 && offsetof(DodgeToWallDriver, start) == 0x10);

// The wall entity (0x28a8970(&id)): its record holds the transform object, null for none (then the identity
// 0xa019980). The object is live when it is not destroyed (+0x5f 0) and has a skeleton (+0x80); the bones are
// object +0xd8 [joint], used when 0x2afca60(+0x80, joint) finds the joint.
struct DodgeToWallEntityCalls {
  virtual bool EntityFound(uint32_t id) = 0;            // 0x28a8970(&id) != null
  virtual const Mat4* EntityXform() = 0;                // *record (null: none)
  virtual bool EntityLive() = 0;                        // *record != null, +0x5f == 0, +0x80 != null
  virtual bool EntityJoint(int32_t joint) = 0;          // 0x2afca60(object +0x80, joint) != null
  virtual Mat4 EntityBone(int32_t joint) = 0;           // object +0xd8 + joint * 0x40
};

struct DodgeToWallProcCalls : DodgeToWallEntityCalls {
  virtual void StateOnEnter() = 0;                      // State_OnEnter 0x3673ab0(this, request)
  virtual bool HandleLive(uint64_t handle) = 0;         // EntityHandle_Resolve 0x34d2d20(&request +0x3c) != null
  virtual uint32_t HandleId(uint64_t handle) = 0;       // *0x34d2e50(&request +0x3c, &tmp)
  virtual void MacroSet(uint32_t m) = 0;                // [cache+0xa8] vf+0x50(m), not null-checked
  virtual Vec3 ActorPosition() = 0;                     // Driver_ActorPosition 0x29ba760
  // 0x119ed90(this, &dir, frontDiagonals 0, backDiagonals 1, cos 0.707, null): the kDirection tag.
  virtual void DirectionTag(const Vec3& dir) = 0;
  virtual void Stance(uint32_t stance) = 0;             // 0xfbb0a0([cache+0x1f0], request +0x48), not null-checked
  virtual void RequestClip(uint32_t clip) = 0;          // AnimGraph_Request 0x28c7080([cache+0x50], &h, clip, 0, -1, 0)
  virtual float ActorValue(uint32_t hash) = 0;          // 0x3256ed0([this+0x10], hash, 0)
  virtual float ClipDuration() = 0;                     // 0x28cc330([cache+0x50], 0)
  // [cache+0xf0] vf+0xd8(&out, 0.2, 1, 0): the HeroMoverManager's velocity, as a direction (out) and a length.
  virtual float MoverVelocity(Vec3* dir) = 0;
  virtual launch::RootDelta RootDelta(float t0, float t1) = 0;  // 0x28cbd60([cache+0x50], &out, t0, t1)
  virtual void SetClipTime(float t) = 0;                // 0x28ce660([cache+0x50], t, 0)
  virtual void MoverFlagsSet() = 0;                     // 0x119e1c0(actor): mover +0x77c |= 0xa0
  virtual void MoverLimits(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50([cache+0xf8], a, b, c)
  virtual void DodgeClearCooldown() = 0;                // 0x108a5a0([cache+0x168]): manager +0x1cf4 = 0, not null-checked
  // HeroDodgeManager_Start 0x1088d40([cache+0x168], type, 0, &dir, 1).
  virtual void DodgeStart(uint32_t type, const Vec3& dir) = 0;
  virtual void BodySize() = 0;                          // 0x10bb290([cache+0xf0], 0x107c610([cache+0x80], 8))
  // The web line to the wall: 0x1032080(&params), 0x28a42c0(actor, WebLineEventManager 0xb21e980, &params) and
  // 0x10330e0(line, &pos, -1); returns its handle +0x1c.
  virtual uint32_t WebLine(const Vec3& pos) = 0;
  virtual float LayerTime() = 0;                        // 0x28cc750([cache+0x50], 0)
  virtual void RemainingRoot() = 0;                     // 0x28cbf10([cache+0x50], &out, -1): unused
  virtual void SetRate(float rate) = 0;                 // 0x28ce590([cache+0x50], rate, 0)
  // OnExit
  virtual void BaseOnExit() = 0;                        // StateProcessorBase OnExit 0x3674a80
  virtual bool HasMacro() = 0;                          // [cache+0xa8] != null
  virtual void MacroClear(uint32_t m) = 0;              // [cache+0xa8] vf+0x58(m)
  virtual bool HasDodgeManager() = 0;                   // [cache+0x168] != null
  virtual void DodgeContinue() = 0;                     // HeroDodgeManager_Continue 0x1089220
  virtual bool HasTargetTracker() = 0;                  // [cache+0x140] != null
  virtual void TargetTrackerClear() = 0;                // 0xf2b220([cache+0x140])
  virtual void BodySizeClear() = 0;                     // 0x10ba890([cache+0xf0])
  virtual void MoverFlagsClear() = 0;                   // 0x119e210(actor): mover +0x77c &= ~0xa0
  // The actor transform object's z bias u16 +0x9c (the object as 0x13daca0 takes it: null when destroyed, +0x5f):
  // 0x13daca0 sets it to -0.005 * 16384 (-81) near the wall; OnExit writes 0 and calls 0x2cf6400(object, -1) when
  // it is not 0.
  virtual uint16_t ZBias() = 0;
  virtual void ZBiasClear() = 0;
  virtual void Near() = 0;                              // 0x13daca0([this+0x10])
  virtual void Release(uint32_t line) = 0;              // 0x29bd730(&+0x100): the handle zeroed, the line destroyed
  // motion
  virtual Mat4 ActorXform() = 0;                        // [[this+0x10]] (0xa019980 without one)
  // 0x28c7f70([cache+0x50], &disp, &facing, null, &request) (anim_warp.h RequestWarp).
  virtual bool Warp(const anim::WarpRequest& r, Vec3* disp, Vec3* facing) = 0;
  virtual bool ClipPlaying() = 0;                       // [cache+0x50] +0xa0 bit 0 set and +0xa8 bit 0 clear
  // HeroState_Move 0x119e880(this, &disp, &facing, turn).
  virtual void Move(const Vec3& disp, const Vec3& facing, bool turn) = 0;
  // HeroMoverManager_LiftFeet 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual void Push(const Vec3& v) = 0;                 // 0xf2b370([cache+0x140], &v), not null-checked
};

// OnEnter vf11 0x12cf4b0.
void DodgeToWallProcOnEnter(DodgeToWallProc& p, const DodgeToWallData& r, DodgeToWallProcCalls& c);
// OnExit vf13 0x12cfa80.
void DodgeToWallProcOnExit(DodgeToWallProc& p, DodgeToWallProcCalls& c);
// 0x12d02a0 (batch ClassInfo +0x28 0x12cfb80): the world point and normal from the entity's frame, and the target.
void DodgeToWallProcFollow(DodgeToWallProc& p, DodgeToWallProcCalls& c);
// 0x12d0700 (batch ClassInfo +0x00 0x12cfbf0): the warped step toward the target, facing the wall.
void DodgeToWallProcMotion(DodgeToWallProc& p, DodgeToWallProcCalls& c);

struct DodgeToWallDriverCalls {
  virtual void BaseOnEnter() = 0;                       // StateDriverBase OnEnter 0x3678b70(this, request)
  virtual bool HandleLive(uint64_t handle) = 0;         // EntityHandle_Resolve 0x34d2d20(&request +0x3c) != null
  virtual uint32_t HandleId(uint64_t handle) = 0;       // *0x34d2e50(&request +0x3c, &tmp)
  virtual void TmMinTime(float t) = 0;                  // 0x113a470([this+0x110], .data 0x99e7ab4 = 0.4): TM +0x9c
  virtual void CameraModes() = 0;                       // [cache+0x108] +0x80 = 1, +0x84 = 2, not null-checked
  virtual void CameraReset() = 0;                       // 0x9d87f0(0x9d89b0([this+0x10])), HeroCameraManager +0x1ac's
  virtual void LookAway(const Vec3& v) = 0;             // 0x10391f0([cache+0x110], &v), not null-checked
  virtual void CollisionScale(float s) = 0;             // 0x3520520([this+0x10], s): CVCCollData +0x1bc, CVCMoveData +0x9c
  // OnExit
  virtual void BaseOnExit() = 0;                        // HeroStateBaseLocal OnExit 0x119f330
  virtual void CollisionScaleReset() = 0;               // 0x351fd90([this+0x10])
  virtual bool HasCache288() = 0;                       // [cache+0x288] != null
  virtual void Cache288Exit() = 0;                      // 0xf5dfe0([cache+0x288])
  virtual bool HasCache138() = 0;                       // [cache+0x138] != null
  virtual void Cache138Normal(const Vec3& n) = 0;       // [cache+0x138] +0xa1e4 (12 bytes)
  virtual bool HasCache1e8() = 0;                       // [cache+0x1e8] != null
  virtual void Cache1e8Exit() = 0;                      // 0xfb6360([cache+0x1e8])
  virtual bool HasDodgeManager() = 0;                   // [cache+0x168] != null
  virtual void DodgeWallNormalClear() = 0;              // 0x1085cb0([cache+0x168]): manager +0x1d3c..+0x1d47 = 0
  virtual bool HasCache110() = 0;                       // [cache+0x110] != null
  virtual void Cache110Exit() = 0;                      // 0x10391c0([cache+0x110])
  // batch
  virtual float ActorValue(uint32_t hash) = 0;          // 0x3256ed0([this+0x10], hash, 0)
  virtual uint8_t ProcFlags() = 0;                      // 0x3674340([this+0x48]) +0x154
  virtual float TimeInPhase() = 0;                      // State_TimeInPhase 0x3673d20(this, 0)
  virtual double Clock() = 0;                           // 0x29ba810(this)
  // The actor's HeroStateDodgeToWall component (0x29bd860 / 0x29bea20 with 0xb244c70) +0x114.
  virtual Vec3 ProcNormal() = 0;
  virtual Vec3 ActorForward() = 0;                      // [[this+0x10]] row 2 (0xa019980 without one)
  virtual void Cache288Normal(const Vec3& v) = 0;       // 0xf640c0([cache+0x288], &v), not null-checked
  virtual void Cache1e8Normal(const Vec3& n) = 0;       // 0xfb7110([cache+0x1e8], &n), not null-checked
  virtual void DodgeWallNormal(const Vec3& n) = 0;      // 0x108a800([cache+0x168], &n): manager +0x1d3c, not null-checked
  // CheckTransitions (TM = [this+0x110])
  virtual bool LedgeGrab() = 0;                         // TM vf+0x2b0(0, 0) TransitionLedgeGrab 0x1110150
  virtual bool WallRun() = 0;                           // TM vf+0x5c8(0x80, 0, 0, 0.0) 0x1127070
  virtual bool Tm1c0() = 0;                             // TM vf+0x1c0() 0x110aa60
  virtual bool Parry() = 0;                             // TM vf+0xf8(0) 0x11064e0
  virtual bool Tm1f8() = 0;                             // TM vf+0x1f8() 0x110af30
  virtual bool Melee(float window) = 0;                 // TM vf+0x170(0.2) 0x1108b50
  virtual bool Tm260() = 0;                             // TM vf+0x260(0, 1) 0x110c8a0
  virtual float MoverHeight() = 0;                      // [cache+0xf8] +0x6e0
  virtual bool Tm688(uint32_t mode) = 0;                // TM vf+0x688(mode, 0, 0) 0x112d0b0
  virtual bool Roll() = 0;                              // TM vf+0xc8(0.0, 0, 0x82) 0x11048d0
  virtual bool WallJump(const Vec3& normal) = 0;        // TM vf+0x158(&normal, 0x21, 0.2, 0) 0x1108580
  // 0x1086c10([cache+0x168]) (= 0x107db10([[+0x48]+0x80]), the HeroDodgeConfig) +0x1140:
  // DodgeOnWallData.MaxTimeOnWall.
  virtual float MaxTimeOnWall() = 0;
  virtual bool EntityFound(uint32_t id) = 0;            // 0x28a8970(&id) != null
  virtual bool Fall(const Vec3& vel) = 0;               // TM vf+0xb0(&vel, 1, null) TransitionFall 0x1103dc0
};

// 0xfb9650([cache+0x1f0]): the hero's combat location, the value the graph tag kCombatLocation 0x3b8958d4 takes
// (0xfbb0a0 sets it). HeroStateDodgeToWall's request carries it (TransitionDodgeToWall's Stance()).
struct CombatLocationCalls {
  virtual bool Macro(uint32_t mask) = 0;       // [cache+0xa8] vf+0x60(mask)
  virtual const uint8_t* BeamIdle() = 0;       // the actor's HeroStateBeamIdle component (0xb237840), null without
  virtual bool WallGrasp() = 0;                // the actor's HeroStateWallGrasp component (0xb24be40) != null
  virtual float MoverF6dc() = 0;               // [cache+0xf8] +0x6dc
};
uint32_t CombatLocation(CombatLocationCalls& c);

// OnEnter vf11 0x12d0ce0.
void DodgeToWallOnEnter(DodgeToWallDriver& d, const DodgeToWallData& r, DodgeToWallDriverCalls& c);
// OnExit vf13 0x12d0e20.
void DodgeToWallOnExit(DodgeToWallDriverCalls& c);
// 0x12d1290 (batch ClassInfo +0x00 0x12d1190, its dt unused): the hold clock and the flattened wall normal.
void DodgeToWallUpdate(DodgeToWallDriver& d, DodgeToWallDriverCalls& c);
// CheckTransitions vf12 0x12d0ed0.
bool DodgeToWallCheck(const DodgeToWallDriver& d, DodgeToWallDriverCalls& c);

}  // namespace msm2::state
