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
    kLoopClip = 0x1c4,       // u32 anim class of the loop
    kIntroClip = 0x1c0,      // u32 anim class of the intro (0: none)
    kPartialClip = 0x1c8,    // u32 anim class of the end clip (0: none)
    kDirectionTag = 0x1bc,   // u32 the bot's graph tag 0x4548da6 (kDirection*), read in OnEnter
    kMatrix = 0x154,         // Mat4 the target joint's world matrix
    kWorldPoint = 0x194,     // vec3 the wall point in world space
    kWorldNormal = 0x1a0,    // vec3 the normal in world space, unit
    kWorldUp = 0x1ac,        // vec3 the second axis in world space, unit
  };
};
static_assert(sizeof(WallStuck) == 0x1e0);

struct WallEnv {
  virtual ~WallEnv() = default;
  virtual const uint8_t* ResolveEntity(const uint64_t* handle) = 0;  // EntityHandle_Resolve 0x34d2d20
  virtual const uint8_t* ResolveActor32(const uint32_t* handle) = 0;  // 0x28a8970
};

// 0x8970c0: the target joint's world matrix into +0x154 (the object's own matrix without a joint; the static identity 0xa019980 without an object); nothing without an actor.
void UpdateJointMatrix(WallStuck& s, WallEnv& env);
// 0x8971c0: the wall point and the two normals through that matrix into +0x194, +0x1a0 (unit), +0x1ac (unit).
void TransformPlane(WallStuck& s);
// 0x8960f0: the two directions the placement uses (out1, out2) from the world normals by the direction tag and the kind.
void Directions(const WallStuck& s, Vec3& out1, Vec3& out2);

}  // namespace msm2::botstate
