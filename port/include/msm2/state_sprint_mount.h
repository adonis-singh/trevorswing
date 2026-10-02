// MSM2 HeroStateSprintMount (ClassInfo 0xb24a1f0, vtable 0x5459d58, 0x310) and HeroStateSprintMountToVault
// (0xb24a4e0, vtable 0x545a100, 0x318): the free-run mount onto a ledge, requested by the mount 0x1113130
// (msm2/state_mount.h). Both derive from HeroStateScaledAnimToLedge (msm2/state_scaled_ledge.h) and play up to
// four clips: an optional lead-in (+0x2e0), an optional turn (+0x2e4), the mount clip (+0x120, the ScaledAnimToLedge
// motion) and an exit clip (+0x2e8) picked near the end of the mount clip from the transition that follows.
// RE notes: docs/re/abilities/sprint-mount.md.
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
  uint8_t pad3e0[0x10];
  float prevPhase;        // +0x3f0 phase at the start of the frame
  float phase;            // +0x3f4
  uint8_t pad3f8[8];
  float duration;         // +0x400
  float rate;             // +0x404
};
static_assert(sizeof(AnimClip) == 0x408 && offsetof(AnimClip, f3d0) == 0x3d0 && offsetof(AnimClip, phase) == 0x3f4 &&
              offsetof(AnimClip, rate) == 0x404);

// The transition the driver has pending (0x3677680 on [cache+0xb8]+0x50, in peek mode).
struct SprintMountPending {
  enum Kind { kNone, kSprintMount, kB2462b0, kB247bb0 } kind;
  bool peeked;            // peek mode was set: EndPeek follows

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
  // With the SprintMountLocal component (0xb24a2e0) and [cache+0xb8]: peek mode on (0x3678470(ssm =
  // [cache+0xb8]+0x50, 1), SSM +0xe38), the component's vf+0x60 and, when it returns true, 0x3677680(ssm).
  // kNone without a pending transition; not peeked without the component or [cache+0xb8].
  virtual SprintMountPending Pending() = 0;
  virtual void EndPeek() = 0;                   // 0x3678470(ssm, 0)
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

// HeroStateSprintMountLocal (driver 0xb24a2e0, vtable 0x5459ed8, 0x2a8) and HeroStateSprintMountToVaultLocal
// (vtable 0x545a200, 0x2b8). Batch A 0x131cbe0 runs the update below; batch B 0x131cc50 is the ScaledAnimToLedge
// one (0x12193c0, ScaledLedgeDriverUpdateB).
struct SprintMountDriver {
  uint8_t base[0x190];    // ScaledLedgeDriver (msm2/state_scaled_ledge.h) without the Jump driver's +0x190
  uint32_t sweep[13];     // +0x190 dismount probes: [0] forward 10 m along dir, [1..12] down every 0.375 m
  float dropHeight[12];   // +0x1c4 down probe hit y - target y, 1e30 without a hit
  float dropAt[12];       // +0x1f4 (i+1)*0.375
  Vec3 dir;               // +0x224 target forward, turned toward the stick by up to maxAngle
  float wallDist;         // +0x230 forward probe hit along dir, 10 without
  float dropDist;         // +0x234 distance of the first drop, -1 without
  uint8_t drop;           // +0x238 the ground drops by more than 0.45 before the wall
  uint8_t deepDrop;       // +0x239 by more than 1.75
  uint8_t probes;         // +0x23a probes issued, read on the next update or CheckTransitions
  uint8_t pad23b;
  uint32_t facing;        // +0x23c camera facing modifier handle (0x105fce0)
  Vec3 camDir;            // +0x240 camera direction at entry, flattened against the mover's up with camFacing
  float exitAt;           // +0x24c event 0x3bff28c9 time (1e30 until read, 1000 without)
  float chainAt;          // +0x250 event 0x372bbe14 time
  float leadLen;          // +0x254 clip lengths for the camera blend (vf19)
  float turnLen;          // +0x258
  float mountLen;         // +0x25c over the processor rate
  float exitLen;          // +0x260
  Vec3 camTarget;         // +0x264
  Vec3 stick;             // +0x270 StickWorldDirection 0x144e060
  float stickMag;         // +0x27c
  float sinceA;           // +0x280 time since button 0xd69724b0 was last held (1000 at entry)
  float sinceB;           // +0x284 button 0x8eed688b
  uint8_t sprint;         // +0x288 kSprint above its threshold
  uint8_t pathKind;       // +0x289 the ledge path's kind (+0x87) is not 0, 3 or 6
  uint8_t phaseEnd;       // +0x28a TimeInPhase > processor tEnd - 0.01
  uint8_t vault;          // +0x28b request +0x8a (ToVault: 1): no exit transitions, camera at the bone
  uint8_t exited;         // +0x28c CheckTransitions took a TM transition; OnExit runs TM 0x11396a0(2)
  uint8_t f28d;           // +0x28d request +0x89: the 0.2 / 0.33 jump window
  uint8_t pad28e[2];
  // The current clip's HeroParkourTransitionEvent config (0x3256dd0(actor, clip, 0x91a6e23c)).
  uint32_t eventClip;     // +0x290
  uint32_t clipExit;      // +0x294 exit clip for 0x144d0b0 and the JumpLand request
  uint32_t clipIdle;      // +0x298 TM +0x68 clip (0x144d1b0 without)
  uint32_t clipPath;      // +0x29c TM +0x6d8 clip (0x144d010 without)
  uint8_t land;           // +0x2a0 land as the four landing clips do
  uint8_t noFall;         // +0x2a1
  uint8_t camFacing;      // +0x2a2 request +0x8b
  uint8_t pad2a3[5];
  uint32_t vaultAnim;     // +0x2a8 ToVault: request +0x90
  float vaultF;           // +0x2ac request +0x98
  uint8_t vaultFlag;      // +0x2b0 bit 0: request +0x9c bit 0
  uint8_t pad2b1[7];
};
static_assert(sizeof(SprintMountDriver) == 0x2b8 && offsetof(SprintMountDriver, dir) == 0x224 &&
              offsetof(SprintMountDriver, facing) == 0x23c && offsetof(SprintMountDriver, camTarget) == 0x264 &&
              offsetof(SprintMountDriver, sprint) == 0x288 && offsetof(SprintMountDriver, eventClip) == 0x290 &&
              offsetof(SprintMountDriver, vaultAnim) == 0x2a8);

// The mover fields CheckTransitions reads ([cache+0xf8]).
struct SprintMountMover {
  Vec3 pos;               // +0x2d4
  Vec3 normal;            // +0x2e0 ground normal
  Vec3 up;                // +0x2ec
  Vec3 offset;            // +0x304
  Vec3 prev;              // +0x3c4
  float dt;               // +0x44c
  uint8_t f716;           // +0x716
};

struct SprintMountEvent {
  uint32_t clipExit, clipIdle, clipPath;  // event +0x144 / +0x154 / +0x164
  uint8_t land, noFall;                   // event +0x169 / +0x16a != 0
};

// cache = [driver+0x128]: graph +0x50, [+0x60] (vf10 / vf11 (0x3b, 2)), look +0xe8, mover +0xf8,
// HeroCameraManager +0x108, free-run hunter +0x240, tracker +0x250; input = [driver+0x130]+0x50; TM = [driver+0x110].
struct SprintMountDriverWorld {
  // The ScaledAnimToLedge driver (msm2/state_scaled_ledge.h) and the processor.
  virtual void BaseOnEnter(const ScaledLedgeData& r) = 0;  // 0x121f490 ScaledLedgeDriverOnEnter
  virtual void BaseUpdateA(float dt) = 0;                  // 0x1219370
  virtual void LandRead() = 0;                             // 0x1220ba0 ScaledLedgeLandRead
  virtual void LandProbe() = 0;                            // 0x1220840 ScaledLedgeLandProbe
  virtual void CameraBlend() = 0;                          // vf20 0x1220520 ScaledLedgeCameraBlend
  virtual void BaseOnExit() = 0;                           // 0x121f740 ScaledLedgeDriverOnExit
  virtual const SprintMountProc& Processor() = 0;          // 0x119f3f0
  virtual Mat4 TargetBasis() = 0;                          // 0x121cd20 on the processor

  virtual Mat4 ActorMatrix() = 0;         // [actor], identity 0xa019980 when null
  virtual Vec3 ActorRoot() = 0;           // 0x378800(actor)
  virtual float ActorEvent(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
  virtual float ActorDt() = 0;            // 0x28a5370(actor)
  virtual float TimeInPhase() = 0;        // State_TimeInPhase 0x3673d20(driver, 0)
  virtual float TimeInState() = 0;        // State_TimeInState 0x3673d70(driver)
  // The current clip's transition event config; false without one. The event is parsed (0x309fe10, 0x30a38f0)
  // when the config's first word has bit 0.
  virtual bool ClipEvent(SprintMountEvent* e) = 0;

  virtual bool Graph() = 0;               // [cache+0x50] != null
  virtual const AnimClip* CurrentClip() = 0;  // Handle_Get(graph+0x70) 0x28d2480, then the lookup
  // 0x28ce180(graph, &h, anim, 0) and the lookup; 0x28cc150(graph, h) releases h.
  virtual const AnimClip* ClipFor(uint32_t anim, uint32_t* h) = 0;
  virtual void ClipDone(uint32_t h) = 0;
  // 0x28da300(clip, out, actor (null unless its +0x5f is 0), t, bone, 0x2af4760()).
  virtual Mat4 SampleBone(const AnimClip* clip, float t, uint32_t bone) = 0;
  virtual float LayerTime() = 0;          // 0x28cc750(graph, 0)
  virtual float LayerDuration() = 0;      // 0x28cc330(graph, 0)
  virtual bool LayerDone() = 0;           // !(graph +0xa0 & 1) || (graph +0xa8 & 1)
  virtual float GraphVarGet(uint32_t hash) = 0;       // 0x28d2a10(graph+0x70, &v (0), hash, 1)
  virtual void GraphVar(uint32_t hash, float v) = 0;  // 0x28cebc0

  // input 0x29e1050(input, hash), then 0x29deee0(input, button, {0, window, 0, 0.2, 0.2}); false without.
  virtual bool Button(uint32_t hash, float window) = 0;
  virtual bool SprintAnalog() = 0;        // Input_AnalogAbove 0x29df9b0(input, kSprint 0x83646ce7, 0)
  // StickWorldDirection 0x144e060(actor, mag, 0, 1, 0, 0, 0, 0x4453c00, 0x73420c96, 0, 1, 0).
  virtual Vec3 Stick(float* mag) = 0;

  // Query 0x2bcdee0(3) on the actor, Coll_IssueSweep([0x9f57530], .., radius, 2, "IssueDismountCollision").
  virtual uint32_t DismountSweep(float radius, const Vec3& from, const Vec3& to) = 0;
  // Coll_GetResult 0x2beea10(handle): the result, 0 without a hit; consumes the handle (*handle = 0xffff).
  virtual uint64_t SweepResult(uint32_t* handle) = 0;
  virtual Vec3 HitPosition(uint64_t result) = 0;  // CollResult_HitPosition 0x2bf1a40(result, 0)

  virtual bool LedgeEntity() = 0;         // EntityHandle_Resolve 0x34d2d20(ledge +0x34) != null
  // After LedgeEntity(): its LedgePath component 0xb1f8b70; +0x87, 0 without the component.
  virtual uint8_t PathKind() = 0;
  virtual bool PathComponent() = 0;
  virtual bool PathBit16() = 0;           // component +0x78 bit 16
  virtual bool MarkupTarget() = 0;        // the entity's component 0xb1f0c00 and 0xf0f150(it, 0) != null

  virtual bool Tracker() = 0;             // [cache+0x250] != null
  virtual void TrackerReset() = 0;        // 0xf2edb0(tracker)
  virtual void TrackerTarget() = 0;       // 0xf32bb0(tracker, ledge entity id)
  // The tracker's target 0xf2fde0 and its component 0xb1f0c00: +0x131, -1 without either.
  virtual int TrackerMarkup() = 0;

  virtual void HunterReset() = 0;         // [cache+0x240]: 0x10a3130
  virtual void Cache60(bool on) = 0;      // [cache+0x60]: vf10(0x3b, 2, 0) / vf11(0x3b, 2)
  virtual bool Look() = 0;                // [cache+0xe8] != null
  virtual void LookAt(const Vec3& dir) = 0;  // +0x490 = dir, +0x49c = 1
  virtual void LookOff() = 0;             // +0x49c = 0
  virtual bool Mover() = 0;               // [cache+0xf8] != null
  virtual Vec3 MoverUp() = 0;             // mover vf17
  virtual SprintMountMover MoverState() = 0;

  virtual Vec3 CameraDirection() = 0;     // [cache+0x108] vf15(buf) +0x18
  virtual uint32_t CameraHandle() = 0;    // cm +0x220, 0 without cm
  virtual void CameraRelease() = 0;       // 0x105c380(cm, 0, 0)
  virtual void CameraTargetAt(const Vec3& p) = 0;  // 0x1061090(cm, 0, &p, 1)
  // 0x29bd7b0(handle) is a FollowModifierTargetFacing (0xae74670): 0x9ad7c0(it, dir), true; else false.
  virtual bool FacingUpdate(uint32_t handle, const Vec3& dir) = 0;
  virtual uint32_t FacingCreate(const Vec3& dir) = 0;  // 0x105fce0(cm, &h, 0, {dir, 360, 720, 0.5, .., -1})

  virtual bool GroundBelow(float* h) = 0;  // 0xf0bf60(actor, h, .., 2, 0.5)
  virtual bool F0c150() = 0;               // 0xf0c150(7, 5, actor)

  // TM calls ([driver+0x110]).
  virtual void Tm1139b70() = 0;
  virtual bool TmA98() = 0;               // TM_A98Positive 0x1135fb0
  virtual void Tm113a470(float t) = 0;
  virtual void Tm11396a0(float t) = 0;
  virtual bool TmE38() = 0;               // [TM+0x50] +0xe38
  virtual bool Tm7c4() = 0;               // TM +0x7c4 bit 0
  virtual bool Tm178() = 0;
  virtual bool Tm2a8(uint8_t a, uint32_t b, const Vec3& dir, const SwingJumpData* jd) = 0;  // (.., 0.2)
  virtual bool Tm3e0(uint32_t mask) = 0;  // (mask, 0, 0)
  virtual bool Tm6d8(float t, uint32_t anim) = 0;  // (ledge entity, t, anim, 0x10, 0)
  virtual bool Tm6f0() = 0;               // (0x1134ec0 data, +0 = 1)
  // (0, 0, 0, anim != 0, anim, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Tm68(uint32_t anim) = 0;
  virtual bool Tm358(uint32_t clip) = 0;  // (the tracker markup component or null, clip)
  virtual bool Tm348(uint8_t a, bool b) = 0;  // (0, a, b, 1, ledge entity, 0)
  virtual bool Tm350() = 0;               // (ledge entity, ledge)
  virtual bool Tm310(const Vec3& dir) = 0;  // (1, 1, 1, &dir)
  virtual bool Tm6e8() = 0;               // (1, 0, 0, 0, 0)
  // (type, 0, 1, anim != 0, anim, anim, 0x6c5e4010, 0.01, 0, 0, 0.0)
  virtual bool Tm70(uint32_t type, uint32_t anim) = 0;
  virtual bool TmB0(const Vec3& v, bool a) = 0;  // (&v, a, 0)
  // ({0, dir, 0, dist, 0, b19, b1a})
  virtual bool Tm320(const Vec3& dir, float dist, bool b19, bool b1a) = 0;
  // RequestTransition JumpLand 0xb246af0, data 0x12e5f60 with +0x46 |= 0x40, +0x48 anim, +0x4c var, +0x50 speed,
  // +0x58 = 8.
  virtual bool RequestJumpLand(uint32_t anim, float var, float speed) = 0;
  // RequestTransition 0xb24ba40, data 0x133d560 with +0x30 anim, +0x34 f, +0x38 bits 0..1 = bits, and +0x24 = *dir
  // when dir is set.
  virtual bool RequestVault(uint32_t anim, float f, uint8_t bits, const Vec3* dir) = 0;
};

void SprintMountDriverOnEnter(SprintMountDriver& d, bool vault, const SprintMountData& r,
                              SprintMountDriverWorld& w);  // 0x131b150 / ToVault 0x131dce0
// Batch A 0x131cbe0 for one driver: 0x131d2a0 (base update 0x1220dd0, event config, exit times, input 0x131d5e0,
// dismount probe read 0x131d0a0) and IssueDismountCollision 0x131cdb0.
void SprintMountDriverUpdate(SprintMountDriver& d, float dt, SprintMountDriverWorld& w);
bool SprintMountCheckTransitions(SprintMountDriver& d, SprintMountDriverWorld& w);         // 0x131b6a0
bool SprintMountToVaultCheckTransitions(SprintMountDriver& d, SprintMountDriverWorld& w);  // 0x131dd40
void SprintMountDriverOnExit(SprintMountDriver& d, SprintMountDriverWorld& w);             // 0x131b5c0
void SprintMountCameraMotion(SprintMountDriver& d, float dt, SprintMountDriverWorld& w);    // vf19 0x131c500

}  // namespace msm2::state
