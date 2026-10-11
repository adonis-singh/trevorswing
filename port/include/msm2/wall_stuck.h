// BotStateWallStuck (OnEnter vf2 0x896610, update vf10 0x897b80, OnExit vf5 0x3bc780 shared by every bot state): a webbed bot pinned to a wall. Recon: docs/re/web-shooter.md "Round six" / "Round seven".
// The state object's bytes as MSM2 lays them out (0x1e0 recorded); RVAs are image-relative. Each function below is one MSM2 function, ported with an exe oracle (tests/botstate).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::botstate {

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
    kSecondJoint = 0xd8,     // i32 request +0x60 (-1: none)
    kComponent100 = 0x100,   // u32 handles of the bot's components read by the held update
    kComponent104 = 0x104,
    kComponent108 = 0x108,
    kWarpTime = 0x10c,       // f32 the placement's warp parameters (request-independent: set in OnEnter)
    kWarpHold = 0x110,       // f32 the warp time after which the body is placed exactly (and the peel-off may post)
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

// Everything else the wall-stuck state asks of the rest of the game, one virtual per callee (RVA in the comment). The test answers them for the original and for the port alike.
struct WallEnv : WallTargetEnv {
  virtual void* AnimGraph() = 0;                                      // 0x32e9030 (this): the bot's animation graph
  virtual void AnimGraphRequest(void* graph, uint32_t clip, uint32_t zero, float blend, uint64_t zero2) = 0;  // 0x28c7080
  virtual void AnimGraphBlend(void* graph, float value, uint32_t zero) = 0;                                   // 0x28ce590
  virtual void WarpQuery(void* graph, Vec3* outPosition, Vec3* outDirection, uint64_t zero, const WarpArgs& args) = 0;  // 0x28c7f70
  virtual float WarpTime(void* graph, uint32_t zero) = 0;                                                     // 0x28cc750
  virtual bool WarpDone(void* graph, float threshold, uint32_t zero) = 0;                                     // 0x28cb900
  virtual void MoveBody(const Vec3* position, const Vec3* direction, const Vec3* up, float dt) = 0;           // vtable slot 20 = 0x32e8710 (this)
  virtual void ReleaseClip(uint32_t clip, uint32_t zero, float time) = 0;                                      // vtable slot 26 = 0x32e8b20 (this)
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

}  // namespace msm2::botstate
