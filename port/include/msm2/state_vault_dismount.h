// MSM2 HeroStateVaultDismount: the drop down the far side of a low wall, which SprintMountToVault's
// CheckTransitions 0x131dd40 requests when its clip ends. The processor (HeroStateVaultDismount 0xb24ba40, 0x138,
// vtable 0x545b478) plays the request's clip with its horizontal root motion and sweeps ahead and down for the
// ground; the vertical motion is scaled so the hero reaches the ground hit when the clip's release event plays.
// The driver (HeroStateVaultDismountLocal 0xb24bb50, 0x180, vtable 0x545b580) keeps the camera on the hero's
// bone 0x6fa4c3e9 and leaves at the clip's exit events for JumpLandIdle, JumpLand, run, strafe or idle.
// RE notes: docs/re/abilities/sprint-mount.md (VaultDismount).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_sprint_mount.h"

namespace msm2::state {

#pragma pack(push, 1)
// Transition data, 0x3c (ctor 0x133d560 over HeroStateTransitionData 0x119e0f0; typeId global 0xb24babc).
struct VaultDismountData {
  uint8_t head[0x24];
  Vec3 dir;              // +0x24 the camera's facing when bits bit 1
  uint32_t anim;         // +0x30
  float radius;          // +0x34 ground sweep radius; negative: 0.2 (ctor -1)
  uint8_t bits;          // +0x38 bit 0: MoverFlags b0 while the clip plays; bit 1: the camera faces dir
  uint8_t pad39[3];
};
static_assert(sizeof(VaultDismountData) == 0x3c && offsetof(VaultDismountData, anim) == 0x30);
#pragma pack(pop)

struct VaultDismountProc {
  uint8_t base[0x100];   // HeroStateBase
  uint32_t graph;        // +0x100 handle of the anim graph [cache+0x50] (its +0x1c)
  uint32_t wallSweep;    // +0x104 collision query handles, 0xffff without
  uint32_t groundSweep;  // +0x108
  uint32_t anim;         // +0x10c
  Vec3 land;             // +0x110 the entry position, then the ground hit
  Vec3 rest;             // +0x11c root motion from this frame to the release event
  float radius;          // +0x128
  float exitT;           // +0x12c clip event 0x3bff28c9, 1e30 without
  float releaseT;        // +0x130 clip event 0xaf644be4, else exitT
  uint8_t flags;         // +0x134 bit 0 landing height sent, bit 1 released, bit 2 sweeping
  uint8_t pad135[3];
};
static_assert(sizeof(VaultDismountProc) == 0x138 && offsetof(VaultDismountProc, land) == 0x110 &&
              offsetof(VaultDismountProc, flags) == 0x134);

// The processor's callees; cache = [proc+0xf0], graph = [cache+0x50], actor = [proc+0x10].
struct VaultDismountWorld {
  virtual void BaseOnEnter() = 0;          // State_OnEnter 0x3673ab0
  virtual void BaseOnExit() = 0;           // 0x3674a80
  virtual Vec3 ActorPosition() = 0;        // 0x29ba760
  virtual Mat4 ActorMatrix() = 0;          // [actor], identity 0xa019980 when null
  virtual void SetProcFlags() = 0;         // HeroState_SetProcFlags 0x119e120(proc, 1)
  virtual uint32_t GraphHandle() = 0;      // graph +0x1c
  virtual void Request(uint32_t anim) = 0; // AnimGraph_Request(graph, &out, anim, 0, -1.0, 0)
  // 0x28ce180(graph, &h, anim, 0) and the lookup; 0x28cc150(graph, h) releases h.
  virtual const AnimClip* ClipFor(uint32_t anim, uint32_t* h) = 0;
  virtual void ClipDone(uint32_t h) = 0;
  virtual float Range(const AnimClip* c, uint32_t hash) = 0;  // EntityConfig_Range 0x3257000(actor, c, hash)
  virtual void MoverFlags(bool b0, bool b7, bool b5) = 0;     // 0x119e8f0
  virtual void FallMode() = 0;             // Tracker_SetFallMode 0xf329f0([cache+0x250], 3, 0, 0)
  virtual bool Traversal() = 0;            // [cache+0x1f0] != null
  virtual void TraversalEnter() = 0;       // 0xfbad30([cache+0x1f0])
  virtual void TraversalExit() = 0;        // 0xfbad50([cache+0x1f0])
  virtual void Message(uint32_t hash) = 0; // 0x2a3eea0(0xbb51c20, hash, actor handle 0x29ba730, ...)

  // The graph by handle (0x29bd7b0(proc+0x100)).
  virtual Vec3 RootStep() = 0;             // graph +0x54c: layer 0's root translation this frame
  virtual const AnimClip* CurrentClip() = 0;  // Handle_Get(graph+0x70) 0x28d2480, then the lookup
  virtual Vec3 RootDelta(float t0, float t1) = 0;  // 0x28cbd60(graph, &out, t0, t1): out +0x14
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0
  virtual bool SweepReady(uint32_t h) = 0;    // 0x2beead0(&h): a live handle whose query is done
  // Coll_GetResult 0x2beea10(handle): the result, 0 without a hit; consumes the handle (*handle = 0xffff).
  virtual uint64_t SweepResult(uint32_t* handle) = 0;
  virtual Vec3 HitPosition(uint64_t result) = 0;  // CollResult_HitPosition 0x2bf1a40(result, 0)
  // Query 0x2bcdee0(3) ignoring the actor, Coll_IssueSweep([0x9f57530], .., radius, 2, "UpdateCollision").
  virtual uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) = 0;
  virtual void Move(const Vec3& step, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(proc, &step, &facing, 0)
};

void VaultDismountOnEnter(VaultDismountProc& p, const VaultDismountData& d, VaultDismountWorld& w);  // vf11 0x133cf90
void VaultDismountOnExit(VaultDismountWorld& w);                                                    // vf13 0x133d230
// One processor of batch 0x133d320 (flags +0x25 bit 1 clear, bit 0 set; dt already scaled by +0x18):
// UpdateCollision 0x133d710, then the move.
void VaultDismountUpdate(VaultDismountProc& p, VaultDismountWorld& w);

struct VaultDismountDriver {
  uint8_t base[0x140];   // HeroStateBaseLocal
  uint32_t facing;       // +0x140 camera facing modifier handle
  Vec3 camDir;           // +0x144 camera direction at entry
  Vec3 dir;              // +0x150 request dir
  Vec3 camTarget;        // +0x15c
  float exitT;           // +0x168 clip event 0x3bff28c9, 1e30 without
  float idleT;           // +0x16c clip event 0x372bbe14, 1e30 without
  uint32_t clipExit;     // +0x170 HeroParkourTransitionEvent +0x144 (MoveOutroAnim)
  uint32_t clipIdle;     // +0x174 event +0x154 (IdleOutroAnim)
  uint8_t moveExit;      // +0x178 the clip has event 0xaf644be4 and the transition event is not a jump land
  uint8_t camFacing;     // +0x179 request bits bit 1
  uint8_t pad17a[6];
};
static_assert(sizeof(VaultDismountDriver) == 0x180 && offsetof(VaultDismountDriver, camTarget) == 0x15c &&
              offsetof(VaultDismountDriver, moveExit) == 0x178);

// The driver's callees; cache = [drv+0x128], camera manager cm = [cache+0x108], TM = [drv+0x110].
struct VaultDismountDriverWorld {
  virtual void BaseOnEnter() = 0;          // StateDriverBase vf11 0x3678b70
  virtual void BaseOnExit() = 0;           // HeroStateBaseLocal_OnExit 0x119f330
  virtual const VaultDismountProc& Processor() = 0;  // 0x119f3f0
  virtual float TimeInState() = 0;         // State_TimeInState 0x3673d70(driver)
  virtual Mat4 ActorMatrix() = 0;          // [actor], identity 0xa019980 when null
  virtual void RegisterCamera() = 0;       // 0x29b9ef0(drv, {camera batch 0x133e700, .., 0x10101})

  virtual bool Graph() = 0;                // [cache+0x50] != null
  virtual const AnimClip* CurrentClip() = 0;
  virtual const AnimClip* ClipFor(uint32_t anim, uint32_t* h) = 0;
  virtual void ClipDone(uint32_t h) = 0;
  virtual float Range(const AnimClip* c, uint32_t hash) = 0;  // 0x3257000(actor, c, hash)
  // The clip's HeroParkourTransitionEvent config (0x3256dd0(actor, c, 0x91a6e23c)); false without one. The event
  // is parsed (0x309fe10, 0x30a38f0) when the config's first word has bit 0, else default.
  virtual bool ClipEvent(const AnimClip* c, SprintMountEvent* e) = 0;
  // 0x28da300(clip, out, actor (null unless its +0x5f is 0), t, bone, 0x2af4760()).
  virtual Mat4 SampleBone(const AnimClip* c, float t, uint32_t bone) = 0;
  virtual float LayerTime() = 0;           // 0x28cc750(graph, 0)
  virtual bool LayerDone() = 0;            // !(graph +0xa0 & 1) || (graph +0xa8 & 1)

  virtual Vec3 CameraTarget() = 0;         // cm vf+0x120(&buf, 0) +0x30
  virtual void CameraMode() = 0;           // cm +0x80 = 3, +0x84 = 2
  virtual Vec3 CameraDirection() = 0;      // cm vf+0x78(&buf) +0x18
  virtual void CameraTargetAt(const Vec3& p, bool blend) = 0;  // 0x1061090(cm, 0, &p, blend)
  virtual uint32_t CameraHandle() = 0;     // cm +0x220, 0 without cm
  virtual void CameraRelease() = 0;        // 0x105c380(cm, 0, 0)
  // 0x29bd7b0(handle) is a FollowModifierTargetFacing (0xae74670): 0x9ad7c0(it, dir), true; else false.
  virtual bool FacingUpdate(uint32_t handle, const Vec3& dir) = 0;
  // 0x105fce0(cm, &h, 0, {dir, 360, 720, 0.5, .., -1, "HeroStateVaultDismountLocal"})
  virtual uint32_t FacingCreate(const Vec3& dir) = 0;

  virtual uint8_t MoverF716() = 0;         // [cache+0xf8] +0x716
  virtual bool Strafe() = 0;               // [cache+0x128] != null and its +0x68 != 0
  virtual uint32_t LookHash() = 0;         // 0x1097d70([cache+0x2c8])

  // TM calls ([driver+0x110]).
  virtual void Tm113a470(float t) = 0;     // TM +0x9c = max(0.2, t)
  virtual bool TmStick() = 0;              // 0x1138380(tm, 0): TM +0x7d4 above 0.02 and 0x144ec00
  // (type, 0, 0, 0, anim, anim, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Tm70(uint8_t type, uint32_t anim) = 0;
  virtual bool Tm6f0(bool strafe) = 0;     // (0x1134ec0 data, +0x10 = strafe)
  // (0, 0, 0, anim != 0, anim or -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Tm68(uint32_t anim) = 0;
  virtual bool TmB0() = 0;                 // (&(0, 0, 0), 1, 0)
  // RequestTransition JumpLandIdle 0xb250bc0, data 0x1365e90 with +0x40 -5, +0x44 1, +0x48 anim, +0x4c byte 1,
  // +0x33 f33.
  virtual bool RequestLandIdle(uint32_t anim, uint8_t f33) = 0;
  // RequestTransition JumpLand 0xb246af0, data 0x12e5f60 with +0x46 |= 0x40, +0x48 anim, +0x4c 1, +0x50 -5,
  // +0x58 byte 1, +0x45 f45.
  virtual bool RequestLand(uint32_t anim, uint8_t f45) = 0;
};

void VaultDismountDriverOnEnter(VaultDismountDriver& d, const VaultDismountData& r,
                                VaultDismountDriverWorld& w);                      // vf11 0x133de80
bool VaultDismountCheckTransitions(const VaultDismountDriver& d, VaultDismountDriverWorld& w);  // vf12 0x133e050
void VaultDismountDriverOnExit(const VaultDismountDriver& d, VaultDismountDriverWorld& w);     // vf13 0x133dfe0
void VaultDismountDriverUpdate(VaultDismountDriverWorld& w);                       // batch 0x133e410
void VaultDismountCamera(VaultDismountDriver& d, float dt, VaultDismountDriverWorld& w);  // batch 0x133e700

}  // namespace msm2::state
