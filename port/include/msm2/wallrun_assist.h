// Hero::WallRunSteeringAssistant (component 0xb1f4dc0, msm2::WallRunSteeringAssistant in msm2/wallrun_layout.h): while
// the hero is in a wall state it sweeps straight up from the hero and from six points on each side along the wall,
// and turns the hits into the pull the wall run reads (0xf656a0: f364, dir, f35c, f360; VolAngle: f36c, f370). It
// also keeps the side-step candidates of the sphere database 0x99e9e78 near the hero. RE: docs/re/wallrun.md.
// Registration 0x109460: phase 0 batch 0xf64e80 (collect), phase 3 batch 0xf64f10 (issue); 8 bytes per phase in the
// ClassInfo, the unschedule masks are the phase bits (1, 8), so phase 0 runs before phase 3 in a frame and collects
// what phase 3 issued the frame before.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

// A sphere database 0x99e9e78 entry: the payload's entity (+0x10 -> word +8, dword +0xc) and its box ([+0x10] ->
// a shape whose +0x5f is 2: rows +0x00 / +0x20, centre +0x30, half sizes +0x50 / +0x54 / +0x58).
struct AssistBox {
  uint16_t entityIndex;   // payload [+0x10] +8
  uint32_t entitySerial;  // payload [+0x10] +0xc
  Vec4 row0;              // +0x00
  Vec4 row2;              // +0x20
  Vec4 centre;            // +0x30
  float half[3];          // +0x50, +0x54, +0x58
};

struct AssistCalls {
  virtual ~AssistCalls() = default;
  // HeroMacroState [actor component 0xb1f1e20] vf+0x60(4): the hero is in a wall state.
  virtual bool WallState() = 0;
  // 0x29ba130(this, mask) / 0x29ba9f0(this, mask): the component leaves / joins a phase batch (1: phase 0, 8: phase
  // 3).
  virtual void Unschedule(uint16_t mask) = 0;
  virtual void Schedule(uint16_t mask) = 0;
  // The actor's HeroStateWallRunMoveLocal (component 0xb25eed0): its +0x24c (vel_dir) and +0x35c (normal); false
  // when the actor has none.
  virtual bool MoveState(Vec3* velDir, Vec3* normal) = 0;
  // The actor's matrix [actor+0], null without one (0xf66080 then copies the identity 0xa019980).
  virtual const Mat4* ActorMatrix() = 0;
  // Driver_ActorPosition 0x29ba760.
  virtual Vec3 ActorPosition() = 0;
  // 0x3159a10(0x99e9e78, {centre, radius}, out, 0x40): the entries whose sphere meets this one, in storage order.
  virtual int Boxes(const Vec3& centre, float radius, const AssistBox** out) = 0;
  // HeroTransitionManager (component 0xb223ca0) present and 0x1138980(tm).
  virtual bool TmAssistLocked() = 0;
  // MoverStandard (component 0xc22b320) +0x6e0 and 0x35139b0 (+0x278 ? +0x444 : 1e30).
  virtual float MoverHeight() = 0;
  virtual float MoverHeightB() = 0;
  // HeroMoverManager (component 0xb221c40): the capsule lift +0xd24 and the radius target +0xd98.
  virtual Vec3 ManagerCapsuleLift() = 0;
  virtual float ManagerRadius() = 0;
  // Coll_IssueSweep 0x2c00900 of a sphere `radius` from `from` to `to`, request type 3 without the hero's actor
  // (0x2bcdee0 / 0x2be4170 / 0x2bd6cd0 / 0x2bd6bc0, flag bit 0 cleared), collision type 2: the result handle.
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  // Coll_GetResult 0x2beea10 of a handle: false without a hit, else its position (0x2bf1a40(r, 0)) and normal
  // (0x2bf1960(r, 0)).
  virtual bool SweepResult(uint32_t handle, Vec3* pos, Vec3* normal) = 0;
};

// vf0 0xf64d70: the component's reset (no candidates, sweeps cleared, f36c / f370 1e30, active, identity matrix,
// normal / flat normal (0, 0, 1), dir (1, 0, 0), vel_dir (0, 1, 0)); `issued` is left as it is.
void AssistInit(WallRunSteeringAssistant& a);
// 0xf65ad0, HeroMacroState vf10 0xf1b350 when it sets bit 4 anew: active, scheduled for phases 0 and 3.
void AssistWake(WallRunSteeringAssistant& a, AssistCalls& c);
// Phase 0 batch 0xf64e80 for one enabled component: f36c := 1e30, the collect 0xf65b80, then out of phase 0 when
// not active.
void AssistCollect(WallRunSteeringAssistant& a, AssistCalls& c);
// Phase 3 batch 0xf64f10 for one enabled component: f370 := 1e30, active := WallState(); inactive: out of phase 3
// and no candidates; active: the state copy 0xf66080, the candidates 0xf65150 and the sweeps 0xf65770.
void AssistIssue(WallRunSteeringAssistant& a, AssistCalls& c);

// The parts, for the oracle and the recorded test.
void AssistCopyState(WallRunSteeringAssistant& a, AssistCalls& c);   // 0xf66080
void AssistCandidates(WallRunSteeringAssistant& a, AssistCalls& c);  // 0xf65150
void AssistIssueSweeps(WallRunSteeringAssistant& a, AssistCalls& c);  // 0xf65770
void AssistCollectSweeps(WallRunSteeringAssistant& a, AssistCalls& c);  // 0xf65b80
// 0xf65b80 after its result reads: the pull from the sweep records (f35c, f360, f364, f36c).
void AssistPull(WallRunSteeringAssistant& a);

}  // namespace msm2::wallrun
