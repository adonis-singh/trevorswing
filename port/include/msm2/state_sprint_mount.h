// MSM2 HeroStateSprintMount (ClassInfo 0xb24a1f0, vtable 0x5459d58, 0x310) and HeroStateSprintMountToVault
// (0xb24a4e0, vtable 0x545a100, 0x318): the free-run mount onto a ledge, requested by the mount 0x1113130
// (msm2/state_mount.h). Both derive from HeroStateScaledAnimToLedge (msm2/state_scaled_ledge.h) and play up to
// four clips: an optional lead-in (+0x2e0), an optional turn (+0x2e4), the mount clip (+0x120, the ScaledAnimToLedge
// motion) and an exit clip (+0x2e8) picked near the end of the mount clip from the transition that follows.
// RE notes: docs/re/abilities/free-run.md ("The states").
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/state_scaled_ledge.h"

namespace msm2::state {

#pragma pack(push, 1)
// Transition data: SprintMount 0x8c (0x131a140), ToVault 0xa0 (0x131dbb0).
struct SprintMountData {
  ScaledLedgeData d;      // +0x00
  Vec3 next;              // +0x6c the next target's point, or 0
  uint32_t leadAnim;      // +0x78 with animSet
  uint32_t exitAnim;      // +0x7c with animSet
  uint32_t turnAnim;      // +0x80 with animSet
  uint8_t markup;         // +0x84
  uint8_t animSet;        // +0x85 the clips come from the data, not from the chooser vf26
  uint8_t timed;          // +0x86 rate from the current clip's remaining time
  uint8_t f87, f88;       // +0x87 / +0x88
  uint8_t f89;            // +0x89
  uint8_t f8a;            // +0x8a
  uint8_t f8b;            // +0x8b
  uint32_t vaultA;        // +0x8c ToVault
  uint32_t vaultB;        // +0x90
  int32_t variant;        // +0x94 graph variable 0x6db5aa73 index, -1 without
  float f98;              // +0x98
  uint8_t f9c;            // +0x9c
  uint8_t pad9d[3];
};
static_assert(sizeof(SprintMountData) == 0xa0 && offsetof(SprintMountData, next) == 0x6c &&
              offsetof(SprintMountData, markup) == 0x84 && offsetof(SprintMountData, variant) == 0x94);
#pragma pack(pop)

struct SprintMountProc {
  ScaledLedgeProc s;      // +0x000
  float leadEnd;          // +0x2d8 lead-in clip end: the first 0xf7b9026f event 0.07 past the layer time
  float maxAngle;         // +0x2dc min(1e30, chooser +0x14)
  uint32_t leadAnim;      // +0x2e0
  uint32_t turnAnim;      // +0x2e4
  uint32_t exitAnim;      // +0x2e8
  float turn;             // +0x2ec graph variable 0x995ee29c while the turn clip plays
  uint8_t lead;           // +0x2f0 the lead-in clip plays
  uint8_t turning;        // +0x2f1 the turn clip plays
  uint8_t exitAlign;      // +0x2f2 the exit's first move also closes the gap to the target basis
  uint8_t setRate;        // +0x2f3 the clip rate +0x2cc goes to the current clip on the next update
  uint8_t chainExit;      // +0x2f4 without an exit clip, pick 0xe4f6b042 / 0x1ef98d21 when no next target
  uint8_t chainSide;      // +0x2f5
  uint8_t pad2f6[2];
  uint32_t ignore[5];     // +0x2f8 collision ids the camera sweep added to the actor's ignore list
  uint32_t pad30c;
  uint32_t vaultA;        // +0x310 ToVault: the clip vf26 returns
  uint32_t vaultB;        // +0x314
};
static_assert(sizeof(SprintMountProc) == 0x318 && offsetof(SprintMountProc, leadEnd) == 0x2d8 &&
              offsetof(SprintMountProc, lead) == 0x2f0 && offsetof(SprintMountProc, ignore) == 0x2f8 &&
              offsetof(SprintMountProc, vaultA) == 0x310);

// Chooser vf26 input and output (stack structs of 0x1318650 / 0x131a550).
struct SprintMountPick {
  uint32_t prev;          // +0x00 hash of the clip playing at entry
  float dist;             // +0x04 xz distance to the target
  float height;           // +0x08 target y - actor y
  float phase;            // +0x0c that clip's position
  float ground;           // +0x10 actor height above the ground under the target (10 without a hit)
  float align;            // +0x14 xz direction to the next target . the ledge direction
  float nextDist;         // +0x18 xz distance from the target to the next target, -1 without
  float nextHeight;       // +0x1c
  uint8_t forward;        // +0x20 that clip plays forward
  uint8_t f21, f22, f23;  // request +0x87 / +0x88 / +0x89
};
struct SprintMountClips {
  uint32_t lead;          // +0x00
  uint32_t turnAnim;      // +0x04
  uint32_t anim;          // +0x08
  uint32_t exit;          // +0x0c
  float turn;             // +0x10
  float maxAngle;         // +0x14
  uint8_t chainExit;      // +0x18
  uint8_t chainSide;      // +0x19
  uint8_t flags2;         // +0x1a the lead-in clip starts with ProcFlags2(0, 0, 0)
};

// An anim graph clip instance (EntityRegistry_Lookup 0x28b6720 of a graph handle), the fields the states use.
struct AnimClip {
  uint32_t hash;          // +0x000
  uint32_t pad04;
  uint32_t flags;         // +0x008 bit 0: rate +0x404 is set
  uint8_t pad0c[0x3c4];
  float f3d0;             // +0x3d0 negative: not started
  float from, to, blend;  // +0x3d4 / +0x3d8 / +0x3dc
  uint8_t pad3e0[0x14];
  float phase;            // +0x3f4
  uint8_t pad3f8[8];
  float duration;         // +0x400
  float rate;             // +0x404
};
static_assert(sizeof(AnimClip) == 0x408 && offsetof(AnimClip, f3d0) == 0x3d0 && offsetof(AnimClip, phase) == 0x3f4 &&
              offsetof(AnimClip, rate) == 0x404);

// The transition the driver has pending (0x3677680 on [cache+0xb8]+0x50, under 0x3678470).
struct SprintMountPending {
  enum Kind { kNone, kSprintMount, kB2462b0, kB247bb0 } kind;
  const SprintMountData* mount;  // kSprintMount
  uint32_t anim2c;        // kB2462b0: data +0x2c
  uint8_t b3d;            // kB247bb0: data +0x3d
  uint32_t anim38;        // kB247bb0: data +0x38
};

// cache = [proc+0xf0]: graph +0x50, low state +0x78, camera options +0xa8, state machine +0xb8, mover +0xf8,
// HeroCameraManager +0x108, traversal +0x1f0, free-run hunter +0x240.
struct SprintMountWorld {
  // The ScaledAnimToLedge port on this processor.
  virtual void BaseOnEnter(const ScaledLedgeData& d) = 0;  // 0x121bc90 with kSprintMountClass
  virtual void ClipSetup() = 0;                            // 0x121c520
  virtual Mat4 TargetBasis() = 0;                          // 0x121cd20
  virtual Mat4 TargetWorld() = 0;                          // 0x121cc80
  virtual void BaseUpdate(float dt) = 0;                   // 0x121d320
  virtual void BaseOnExit() = 0;                           // 0x121c130

  virtual Mat4 ActorMatrix() = 0;         // [actor], identity 0xa019980 when null
  virtual Mat4 ActorWorld() = 0;          // 0x3967b0(actor): world matrix without scale
  virtual Vec3 ActorPosition() = 0;       // 0x29ba760
  virtual float MoverF6dc() = 0;          // [cache+0xf8] +0x6dc
  virtual bool Low() = 0;                 // [cache+0x78] && 0x1069280 in {0, 1}
  virtual bool CameraOption(uint32_t bit) = 0;  // [cache+0xa8] && its vf+0x60(bit)
  virtual double FrameTime() = 0;         // .data 0xc10e6e8

  virtual AnimClip* CurrentClip() = 0;    // Handle_Get(graph+0x70) 0x28d2480, then the lookup
  virtual AnimClip* Request(uint32_t anim) = 0;  // AnimGraph_Request(graph, anim, 0, -1, 0), then the lookup
  virtual void GraphReset() = 0;          // 0x28cb150(graph, 0)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0
  virtual void Warp(const AnimClip* clip) = 0;  // 0x32d1340(proc+0x1fc, actor, clip, 0, 0)
  virtual void Rate(float rate) = 0;      // 0x28ce590(graph, rate, 0)
  virtual float LayerTime() = 0;          // 0x28cc750(graph, 0)
  virtual float LayerDuration() = 0;      // 0x28cc330(graph, 0)
  virtual uint32_t EventTimes(uint32_t hash, float* t, uint32_t max) = 0;  // 0x3256a00(actor, hash, t, max, 0)
  virtual float TimeInPhase() = 0;        // State_TimeInPhase(proc, 0)
  virtual void ProcFlags(int f) = 0;      // HeroState_SetProcFlags 0x119e120
  virtual void ProcFlags2(bool a, bool b, bool c) = 0;  // 0x119e8f0
  virtual void Move(const Vec3& step, const Vec3& dir, bool a) = 0;  // MoverStandard_Move([cache+0xf8], .., a, 0)
  // Anim graph root record +0x538: this frame's root rotation +0x53c and translation +0x54c.
  virtual launch::RootDelta GraphRoot() = 0;
  virtual launch::RootDelta ClipRoot(const AnimClip* clip, float t0, float t1) = 0;  // 0x28d79e0: out +4 / +0x14

  // Ground under the target: query 0x2bcdee0(3) on the actor, 0x2c00720; false without a hit.
  virtual bool GroundRay(const Vec3& from, const Vec3& to, Vec3* hit) = 0;
  // The HeroCameraManager's target entity (cm +0x1a8, 0x28a8970) and its component 0xae73660.
  virtual bool CameraTarget() = 0;
  virtual void CameraTargetBlend(float v) = 0;  // component +0x364
  virtual Vec3 CameraTargetOffset() = 0;        // component +0x300
  virtual void CameraCollision(bool on) = 0;    // 0x105f890(cm, on)
  // 0x28ce180(graph, &h, anim, 0) and the lookup; 0x28cc150(graph, h) releases h.
  virtual const AnimClip* ClipFor(uint32_t anim, uint32_t* h) = 0;
  virtual void ClipDone(uint32_t h) = 0;
  // 0x28da300(clip, out, actor (null unless its +0x5f is 0), t, bone, 0x2af4760()).
  virtual Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) = 0;
  // Camera sweep: query 0x2bcdee0(0xb) on the actor, 0x2c00950(.., radius); false without a result. Then
  // SweepCount 0x2bf18b0 and SweepHit 0x2bf1720(i): false for a null hit, else the hit's collision id.
  virtual bool CameraSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual int32_t SweepCount() = 0;
  virtual bool SweepHit(uint32_t i, uint32_t* id) = 0;
  virtual bool CollisionObject() = 0;           // 0x2be4170(actor) != null
  virtual bool Ignored(uint32_t id) = 0;        // 0x2bd7240(obj, id)
  virtual void Ignore(uint32_t id) = 0;         // 0x2bd6dd0(obj, id)
  virtual void Unignore(uint32_t id) = 0;       // 0x2bd7490(obj, id)
  virtual uint32_t LedgeEntity() = 0;           // 0x34d2e50(ledge +0x34)
  virtual bool EntityExists(uint32_t id) = 0;   // 0x28a8970
  // The ledge entity's LedgePath component (0xb1f8b70) and 0xf9bf10; false without.
  virtual bool LedgeCollisionId(uint32_t entity, uint32_t* id) = 0;
  virtual void TraversalEnter() = 0;            // 0xfbadc0([cache+0x1f0])
  virtual void TraversalExit() = 0;             // 0xfbad50([cache+0x1f0]) when present
  virtual uint32_t SelfId() = 0;                // 0x29ba730
  // 0x2a3eea0(0xbb51c20, hash, id, targeted ? &id : null, targeted, 0, 0, 0, first, 0, 0, 0, 0).
  virtual void Event(uint32_t hash, uint32_t id, bool targeted, bool first) = 0;
  // ToVault: 0x28daca0(current clip, 0x6db5aa73, 1) when there is one, then
  // 0x28ce990(graph, 0x6db5aa73, [[0xa885c28]+0x20][i]).
  virtual void VaultVariant(int32_t i) = 0;

  virtual bool NextTarget() = 0;                // 0x10a0920([cache+0x240], 1, 1) != null
  // The SprintMountLocal component (0xb24a2e0) and [cache+0xb8]; kNone without them or without a pending
  // transition (component vf+0x60).
  virtual SprintMountPending Pending() = 0;
  virtual Vec3 LedgePoint(const ScaledLedgeData& d) = 0;  // 0xfa5480, 0xfaa0a0(handle, t, flag, offset): +4
};

// vtable 0x5459d58 vf26 0x13198c0; ToVault's 0x131daf0 returns its +0x310 as the anim.
void SprintMountChoose(SprintMountProc& p, bool vault, const SprintMountPick& in, SprintMountClips* out,
                       SprintMountWorld& w);
// 0x131a320: side and turn clip from the angle between the actor's forward and the xz direction to the target.
void SprintMountTurn(SprintMountProc& p, uint32_t anim, bool flag, uint8_t* side, uint32_t* turnAnim, float* turn,
                     SprintMountWorld& w);
void SprintMountOnEnter(SprintMountProc& p, bool vault, const SprintMountData& d, SprintMountWorld& w);  // 0x1318650 / 0x131da30
void SprintMountUpdate(SprintMountProc& p, bool vault, float dt, SprintMountWorld& w);  // 0x131a550
void SprintMountOnExit(SprintMountProc& p, SprintMountWorld& w);                        // 0x1319690

}  // namespace msm2::state
