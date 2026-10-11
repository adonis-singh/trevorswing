// BotStateWallStuck (OnEnter vf2 0x896610, update vf10 0x897b80, OnExit vf5 0x3bc780 shared by every bot state): a webbed bot pinned to a wall. Recon: docs/re/web-shooter.md "Round six" / "Round seven".
// The state object's bytes as MSM2 lays them out (0x1e0 recorded); RVAs are image-relative. Each function below is one MSM2 function, ported with an exe oracle (tests/botstate).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::botstate {

// The float constants the state's code reads from the image (RVA in the table; the oracle compares each with the image).
inline constexpr uint32_t kBitsQuarter = 0x3e800000, kBitsFarLimit = 0x7149f2ca, kBitsRateLimit = 0x47c35000, kBitsWarpDoneThreshold = 0x3d4ccccd, kBitsEpsilon = 0x38d1b717, kBitsCastRadius = 0x3eb33333,
                         kBitsHoldFloor = 0x3d072b02, kBitsDotGate = 0x3f34fdf4, kBitsSpeedFar = 0x41880000, kBitsSpeedNear = 0x40a00000, kBitsPivotScale = 0x3fa00000, kBitsArmScale = 0x3e99999a, kBitsArmReach = 0xc0a00000, kBitsArmUp = 0x3f000000, kBitsArmRadius = 0x3dcccccd;
inline constexpr uint32_t kImageConstants[][2] = {{0x52f8510, kBitsQuarter},   {0x52f96c0, kBitsFarLimit},  {0x534d6a0, kBitsRateLimit}, {0x52f9954, kBitsWarpDoneThreshold}, {0x52f7dd4, kBitsEpsilon},
                                                  {0x531efac, kBitsCastRadius}, {0x535ccb4, kBitsHoldFloor}, {0x5311d7c, kBitsDotGate},   {0x536796c, kBitsSpeedFar},          {0x52f9be8, kBitsSpeedNear},
                                                  {0x5326b10, kBitsPivotScale}, {0x52f7dec, kBitsArmScale}, {0x52f9bf4, kBitsArmReach}, {0x52f7df0, kBitsArmUp}, {0x52f7de8, kBitsArmRadius}};

struct WallStuck {
  alignas(16) uint8_t b[0x1e0];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kActor = 0x18,           // the bot's actor (ptr)
    kFlags = 0xf0,           // u8: the request's flags (bit 0: end path, bit 1: the peel-off posts the event, bit 2: custom damage cause, bit 3: web blanket template)
    kPhase = 0xf4,           // i8: 0 stuck, 1 peeled off (set by 0x897670)
    kTarget = 0x9c,          // u64 entity handle of the target the request names, +0xa4 its 32-bit form
    kTarget32 = 0xa4,
    kDamager = 0xa8,         // u32 request +0x30
    kDamageHash = 0xac,      // u32 request +0x34 (0xda8cf860 StatusWebbedImpact)
    kWallPoint = 0xb0,       // vec3 request +0x38, in the target joint's space (world when the joint is -1)
    kNormal = 0xbc,          // vec3 request +0x44 (the wall normal)
    kUp = 0xc8,              // vec3 request +0x50 (the wall's second axis)
    kJoint = 0xd4,           // i16 request +0x5c (-1: none)
    kKind = 0xdc,            // u32 request +0x64: 5 / 6 / 7 / 8 / 9
    kProbe = 0xe4,           // f32 request +0x6c: 1.5
    kLoopClip = 0x1c4,       // u32 anim class of the loop (0: none)
    kIntroClip = 0x1c0,      // u32 anim class of the intro (0: none)
    kPartialClip = 0x1c8,    // u32 anim class of the end clip (0: none)
    kDirectionTag = 0x1bc,   // u32 the bot's graph tag 0x4548da6 (kDirection*), read in OnEnter
    kMatrix = 0x154,         // Mat4 the target joint's world matrix
    kWorldPoint = 0x194,     // vec3 the wall point in world space
    kWorldNormal = 0x1a0,    // vec3 the normal in world space, unit
    kWorldUp = 0x1ac,        // vec3 the second axis in world space, unit
    kOwnerId = 0x10,         // u32 passed to the mover notifications
    kOwner = 0x40,           // ptr the state machine's owner (its +0xe8 / +0x180 / +0x1e0 members are read)
    kHandle60 = 0x60,        // u32 the graph's handle (0x28d2480), set when there is no intro clip
    kStateBits = 0xf6,       // u8: bits 1 and 2 cleared and bit 3 set in OnEnter
    kOwnHandle = 0xfc,       // u32 the bot's own handle
    kMoverPosition = 0x148,  // vec3 the mover's position at OnEnter
    kJointRecord = 0x1cc,    // u32 the target joint's record value (0x2afca60 +8)
    kSecondJoint = 0xd8,     // i32 request +0x60 (-1: none)
    kComponent100 = 0x100,   // u32 handles of the bot's components read by the held update
    kComponent104 = 0x104,
    kComponent108 = 0x108,
    kWarpTime = 0x10c,       // f32 the placement's warp parameters (request-independent: set in OnEnter)
    kWarpHold = 0x110,       // f32 the warp time after which the body is placed exactly (and the peel-off may post)
    kPatched = 0x115,        // u8 the web patch was created (set by the late update)
    kFirstContact = 0x114,   // u8 the contact event has been posted
    kPushHandle = 0x116,     // u32 collision query handle of UpdatePushOffTest
    kProbeA = 0x11a,         // u32 collision query handle of the probe against the wall normal
    kProbeB = 0x11e,         // u32 collision query handle of the probe against the wall's up axis
    kHitActors = 0x124,      // u32[8] the actors the push-off query first reported
    kHitCount = 0x144,       // u8
    kHitCollected = 0x145,   // u8
    kEnded = 0x1b8,          // u8 the bot left the wall (vf7 then reports the state as finished)
    kDistance = 0x1d0,       // f32 the distance of the bot's pivot to its target
    kWarpRate = 0x1d4,       // f32
    kOffset = 0x1d8,         // f32 the body's offset from the wall along the normal (0.165 default)
    kPeelRequested = 0x1dc,  // u8 React_Webbed_Partial was requested
  };
};
static_assert(sizeof(WallStuck) == 0x1e0);

// The 0x4c-byte block the placement hands to the animation graph's warp request 0x28c7f70 (built on the stack at rbp-0x70 of 0x898750).
struct WarpArgs {
  Vec3 target;       // the wall point plus offset * normal
  Vec3 direction;    // the first of Directions()
  Vec3 pivot;        // the body's pivot: scale * object row 1 + object row 3
  float far[3];      // 1e30
  float rate[2];     // state +0x1d4 twice
  float limit[2];    // 100000
  float time, hold;  // state +0x10c, +0x110
  uint32_t flags;    // 0x01010000
};
static_assert(sizeof(WarpArgs) == 0x4c);

// The arguments of the bus post 0x2a3eea0 (rcx 0xbb51c20, edx hash, r8d handle, r9 -> payload, then the stack block) as the three posting sites pass them.
struct BusPost {
  uint32_t hash, handle, payload;
  bool hasPayload = true;  // r9 points at `payload`, or is null
  uint32_t one = 1;
  uint8_t b28 = 0;
  uint64_t q30 = 0;
  uint32_t d38 = 0;
  uint8_t b40 = 0;
  float f48 = 0.0f, f50 = 0.0f;
  uint64_t q58 = 0, q60 = 0;
};

// The entity lookups of the target the state is pinned to (used by the joint matrix and by every update).
struct WallTargetEnv {
  virtual ~WallTargetEnv() = default;
  virtual const uint8_t* ResolveEntity(const uint64_t* handle) = 0;   // EntityHandle_Resolve 0x34d2d20
  virtual const uint8_t* ResolveActor32(const uint32_t* handle) = 0;  // 0x28a8970
};

// The 24-byte callback record OnEnter hands to the mover's notification calls (0x367ac10 / 0x367ab10 / 0x367af10): a callback address (image RVA), zero, zero.
struct NotifyBlock {
  uint64_t callbackRva;
  uint64_t zero = 0;
  uint32_t zero2 = 0;
};

// Everything else the wall-stuck state asks of the rest of the game, one virtual per callee (RVA in the comment). The test answers them for the original and for the port alike.
struct WallEnv : WallTargetEnv {
  virtual void* AnimGraph() = 0;                                      // 0x32e9030 (this): the bot's animation graph
  virtual void AnimGraphRequest(void* graph, uint32_t clip, uint32_t zero, float blend, uint64_t zero2) = 0;  // 0x28c7080
  virtual void AnimGraphBlend(void* graph, float value, uint32_t zero) = 0;                                   // 0x28ce590
  virtual void WarpQuery(void* graph, Vec3* outPosition, Vec3* outDirection, uint64_t zero, const WarpArgs& args) = 0;  // 0x28c7f70
  virtual float WarpTime(void* graph, uint32_t zero) = 0;                                                     // 0x28cc750
  virtual bool WarpDone(void* graph, float threshold, uint32_t zero) = 0;                                     // 0x28cb900
  virtual void MoveBody(const Vec3* position, const Vec3* direction, const Vec3* up, float dt) = 0;           // vtable slot 20 = 0x32e8710 (this)
  virtual bool ReleaseClip(uint32_t clip, uint32_t zero, float time) = 0;                                      // vtable slot 26 = 0x32e8b20 (this)
  virtual void* Mover() = 0;                                                                                   // 0x36751d0 (this)
  virtual const uint32_t* HandleOf(const void* holder, void* buffer) = 0;                                      // 0x29ba730
  virtual uint8_t* PostBus(const BusPost& post) = 0;                                                           // 0x2a3eea0
  virtual void* EventBuilder() = 0;                                                                            // 0x32e9040 (this)
  virtual void FillContactEvent(void* builder, uint8_t* event, const Vec3* normal, const Vec3* point, const Vec3* up, uint32_t kind) = 0;  // 0x3f3ed0
  virtual void SetTracked(uint8_t* variable, uint8_t value) = 0;                                               // 0x3676910
  virtual const uint8_t* Component(const uint32_t* handle) = 0;                                                // 0x29bd7b0
  virtual const uint8_t* CollResult(const uint8_t* handle) = 0;                                                // 0x2beea10 (rcx -> the u32 query handle)
  virtual bool CollValid(const uint8_t* handle) = 0;                                                           // 0x2beead0
  virtual const Vec3* CollHitPosition(const uint8_t* result, uint32_t index) = 0;                              // 0x2bf1a40
  virtual const uint32_t* CollHitId(const uint8_t* result, uint32_t index) = 0;                                // 0x2bf1a00
  virtual int32_t CollHitCount(const uint8_t* result) = 0;                                                     // 0x2bf18b0
  virtual const uint8_t* CollHitActor(const uint8_t* result, uint32_t index) = 0;                              // 0x2bf1720
  virtual const uint8_t* ComponentByTable(const uint8_t* table, uint64_t classRva) = 0;                        // 0x29bd860 (actor + 0x80)
  virtual const uint8_t* ComponentByList(const uint8_t* list, uint64_t classRva) = 0;                          // 0x29bea20 (actor + 0x58)
  virtual void FilterInit(uint8_t* filter, uint32_t value) = 0;                                                // 0x2bcdee0
  virtual uint64_t FilterGroupOf(const uint8_t* actor) = 0;                                                    // 0x2be4170
  virtual void FilterAddGroup(uint8_t* filter, uint64_t group) = 0;                                            // 0x2bd6cd0
  virtual void FilterIgnoreActor(uint8_t* filter, const uint8_t* actor) = 0;                                   // 0x2bd6bc0
  virtual void FilterSetMode(uint8_t* filter, uint32_t mode) = 0;                                              // 0x2bce250
  virtual void FilterIgnoreHandle(uint8_t* filter, uint32_t handle) = 0;                                       // 0x2bd6dd0
  virtual void FilterRelease(uint8_t* filter) = 0;                                                             // 0x2bd6b90
  virtual const uint8_t* CastRay(uint8_t* out, const uint8_t* filter, const Vec3* from, float radius, uint8_t mode, const char* source) = 0;   // 0x2c00680 (world 0x9f57530)
  virtual const Mat4* AnimJointMatrix(const uint8_t* object, uint8_t* buffer, uint32_t jointHash) = 0;         // Anim_JointMatrix 0x2b15fe0
  virtual const uint8_t* CastSweep(uint8_t* out, const uint8_t* filter, const Vec3* from, const Vec3* to, float radius, uint8_t mode, const char* source) = 0;  // 0x2c00900
};

// 0x8970c0: the target joint's world matrix into +0x154 (the object's own matrix without a joint; the static identity 0xa019980 without an object); nothing without an actor.
void UpdateJointMatrix(WallStuck& s, WallTargetEnv& env);
// 0x8971c0: the wall point and the two normals through that matrix into +0x194, +0x1a0 (unit), +0x1ac (unit).
void TransformPlane(WallStuck& s);
// 0x8960f0: the two directions the placement uses (out1, out2) from the world normals by the direction tag and the kind.
void Directions(const WallStuck& s, Vec3& out1, Vec3& out2);

// vtable slot 7 (0x896270): true while the state does nothing this frame (it has ended, the target is gone or not alive).
bool Inactive(const WallStuck& s, WallEnv& env);
// 0x897670: the peel-off: releases the loop clip, posts the bus event 0x33b7c4b7 and sets the phase (+0xf4) to 1.
void PeelOff(WallStuck& s, WallEnv& env);
// 0x898750 (phase 0): puts the body at its place on the wall by an animation-graph warp (WarpArgs) and moves it; the first contact posts 0x8197b7f2.
void Placement(WallStuck& s, WallEnv& env, float dt);
// 0x898100: the cast from the pivot to the target that tests whether something blocks the body's way to the wall (handle +0x116).
void UpdatePushOffTest(WallStuck& s, WallEnv& env, const Vec3& from, const Vec3& to);
// 0x898430 (phase 1: after the peel-off): the same placement without the warp; tests the target's components and the push-off cast.
void Peeled(WallStuck& s, WallEnv& env, float dt);
// vtable slot 10 (0x897b80): one frame.
void Update(WallStuck& s, WallEnv& env, float dt);

// What the late update (vf12 0x897d60) asks besides WallEnv: the web patch it creates once the body is near the target.
struct WallPatchEnv : WallEnv {
  virtual uint8_t* CreateWebPatch(uint32_t ownHandle, uint32_t damager, const float* sphere, const Vec3* normal, uint32_t targetHandle, uint32_t jointRecord, uint32_t secondJoint, uint8_t zero) = 0;  // 0x16cd010
  virtual void AttachObject(const uint8_t* object, bool second, uint32_t zero) = 0;                          // 0xa980d0
  virtual void Vf29bd730(uint32_t* value) = 0;                                                                // 0x29bd730
  virtual void LeaveState(WallStuck* state) = 0;                                                              // 0x3675020 (this, this)
};

// 0x8962d0 (IssueArmChecks): two sweeps from the body's side joint into the wall (the probes the update reads back as +0x11a / +0x11e); nothing once the end clip was requested.
void IssueArmChecks(WallStuck& s, WallEnv& env);
// vtable slot 12 (0x897d60): the plane, the arm probes, the web patch when the body is within the probe length of its target (second joint set), and the state's exit.
void LateUpdate(WallStuck& s, WallPatchEnv& env);

// What OnEnter (0x896610) and the start of the warp (0x897740) ask besides WallEnv.
struct WallEnterEnv : WallPatchEnv {
  virtual void BaseOnEnter(const uint8_t* request) = 0;                                      // BotStateBase::OnEnter 0x32e8060 (this)
  virtual const uint8_t* JointRecord(const uint8_t* skeleton, int32_t joint) = 0;            // 0x2afca60
  virtual const void* ComponentVf48(const uint8_t* component) = 0;                           // the component's vtable slot 9 (+0x48)
  virtual bool IsA(const void* classInfo, uint64_t classRva) = 0;                            // ClassInfo_IsA 0x29ba530
  virtual uint32_t HitReactQuery(const uint8_t* component) = 0;                              // 0x69acb0
  virtual void HitReactSet(const uint8_t* component, uint32_t value, uint8_t flag) = 0;      // 0x69cb80
  virtual void HitReactDirection(const uint8_t* component, const Vec3* direction, uint32_t zero) = 0;  // 0x69cfd0
  virtual void GraphSetTag(void* graph, uint32_t tag, uint32_t value) = 0;                   // 0x28ce990
  virtual uint32_t GraphTag(const uint8_t* graphTags, uint32_t tag) = 0;                     // 0x28f3ac0 (graph + 0x158)
  virtual const uint32_t* GraphClipKey(void* graph, void* buffer, uint32_t clip, uint8_t one) = 0;  // 0x28ce180
  virtual const uint8_t* RegistryLookup(uint64_t registryRva, uint32_t hash) = 0;           // EntityRegistry_Lookup 0x28b6720
  virtual const uint8_t* ConfigFind(const uint8_t* actor, const uint8_t* entry, uint32_t hash) = 0;  // EntityConfig_FindWingsuit 0x3256dd0
  virtual float OffsetEvent(const uint8_t* data) = 0;  // the AnimWallStuckOffsetEvent: built (0x20de720), filled from the config data (0x309fe10, 0x30a38f0) when present, its offset field read, destroyed (0x20ed360, 0x20df990)
  virtual const Vec3* MoverPosition(uint8_t* mover, Vec3* buffer, uint8_t one) = 0;          // the mover's vtable slot 16 (+0x80)
  virtual uint8_t* AllocEvent(uint64_t queueRva, const uint32_t* handle) = 0;                // 0x34097e0 (queue 0xa053210)
  virtual void EventSetField(uint8_t* event, uint32_t hash, const uint8_t* data, uint32_t size) = 0;  // 0x3425e70
  virtual void EventCustomCause(uint8_t* event) = 0;                                         // 0xbe0b30
  virtual void EventAddOriginalCause(uint8_t* event, uint32_t damageHash) = 0;               // the CustomDamageOriginalDamageCause entry: built (0x18ecba0), added (0x3425ec0), destroyed (0x18ecbf0)
  virtual const Vec3* BodyAnchor() = 0;                                                      // 0x404400 (this)
  virtual void NotifyOwnerSlot(const uint8_t* slot, uint32_t zero) = 0;                      // 0x36a9270
  virtual const uint8_t* OwnerSlotQuery(const uint8_t* slot, uint32_t zero) = 0;             // 0x3747230
  virtual uint64_t ReadGlobal(uint64_t rva) = 0;                                             // a pointer-sized global of the image (not a call)
  virtual void NotifyMoverA(void* mover, uint64_t global, const NotifyBlock& block, uint32_t ownerId) = 0;  // 0x367ac10
  virtual void NotifyMoverB(void* mover, uint64_t global, const NotifyBlock& block, uint32_t ownerId) = 0;  // 0x367ab10
  virtual void NotifyMoverC(void* mover, uint64_t global, const NotifyBlock& block, const uint32_t* handle, uint32_t ownerId) = 0;  // 0x367af10
  virtual void Vf3387bd0(uint64_t holder, uint32_t value) = 0;                               // 0x3387bd0
  virtual float ConfigFloat(const uint8_t* actor, uint32_t hash, uint32_t zero) = 0;         // 0x3256ed0
  virtual void HandleGet(void* holder, uint32_t* out) = 0;                                   // 0x28d2480
  virtual void BaseOnLeave(uint64_t a, uint64_t b) = 0;                                      // BotStateBase::vf4 0x32e8190 (this, a, b)
  virtual const void* PositionSource(const uint8_t* body) = 0;                               // 0x35139d0
  virtual const Vec3* PositionOf(const void* source, Vec3* buffer, const Vec3* anchor, Vec3* position) = 0;  // 0x3533ae0
};

// 0x897740 (OnEnter with request flag bit 0 set): the warp's start: plays the intro clip, takes the warp time and the speed (the distance to the target over a speed of 5 or 17, or the mover's speed), blends the graph and sets the phase to 0.
void StartWarp(WallStuck& s, WallEnterEnv& env);
// vtable slot 4 (0x897640): the base's leave, then the owner's slot is told (flag 1; OnEnter told it with 0). The state's OnExit (slot 5) is the shared 0x3bc780, which does nothing.
void OnLeave(WallStuck& s, WallEnterEnv& env, uint64_t a, uint64_t b);
// vtable slot 11 (0x898090): refreshes the stored mover position (+0x148) from the body's position source.
void RefreshPosition(WallStuck& s, WallEnterEnv& env);
// vtable slot 2 (0x896610): `request` is the 0x7c-byte request (0x4bd5f0's argument).
void OnEnter(WallStuck& s, WallEnterEnv& env, const uint8_t* request);

}  // namespace msm2::botstate
