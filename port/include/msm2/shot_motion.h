// The motion of a web shot (ShotMotionWebShooter < HomingShotMotion < VariableSpeedShotMotion < BasicShotMotion <
// ShotMotionBase, 0x300+ bytes): the object layout the ported functions use and the per-frame collision step. Recon:
// docs/re/web-shooter.md, take notes in docs/log/claude-webshooter.md. All RVAs are image-relative.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::shot {

// What BasicShotMotion::IssueCollision(float) 0x361a0a0 (vtable slot 46, +0x170) reads and writes of the motion object.
#pragma pack(push, 1)
struct CollisionMotion {
  uint8_t pad0[0x160];
  uint32_t hitSweepImpact;   // +0x160 handle of the sweep with the impact radius (0xffff: none)
  uint32_t hitMain;          // +0x164 handle of the main ray / sweep
  uint8_t pad1[0x178 - 0x168];
  uint8_t useExtra;          // +0x178 also test the segment ahead of the shot (the "extra" pair +0x180 / +0x184)
  uint8_t pad2[0x180 - 0x179];
  uint32_t extraMain;        // +0x180 handle of the extra ray / sweep
  uint32_t extraImpact;      // +0x184 handle of the extra sweep with the impact radius
  uint8_t pad3[0x18c - 0x188];
  float radius;              // +0x18c collision radius (below 1e-4: rays)
  float radiusImpact;        // +0x190 environment radius (CollRadiusImpact); a second sweep when radius < it
  uint8_t pad4[0x19c - 0x194];
  Vec3 velocity;             // +0x19c
  uint8_t pad5[0x1cc - 0x1a8];
  Vec3 end;                  // +0x1cc the segment's end (vf40's answer)
  uint8_t pad6[0x228 - 0x1d8];
  float extraScale;          // +0x228
  uint8_t pad7[0x234 - 0x22c];
  uint8_t flags;             // +0x234 bit 0: query even when the shot is not moving
  uint8_t flags2;            // +0x235 bit 0: this frame's queries are issued
};
#pragma pack(pop)
static_assert(offsetof(CollisionMotion, hitMain) == 0x164 && offsetof(CollisionMotion, useExtra) == 0x178 &&
              offsetof(CollisionMotion, radius) == 0x18c && offsetof(CollisionMotion, velocity) == 0x19c &&
              offsetof(CollisionMotion, end) == 0x1cc && offsetof(CollisionMotion, extraScale) == 0x228 &&
              offsetof(CollisionMotion, flags2) == 0x235 && sizeof(CollisionMotion) == 0x236);

// The shot object the motion belongs to (the handle at motion +0x4c, resolved by 0x29bd7b0): the fields read here.
#pragma pack(push, 1)
struct ShotLook {
  uint8_t pad0[0xd4];
  Vec3 position;  // +0xd4
  uint8_t pad1[0xc];
  Vec3 aim;       // +0xec
};
#pragma pack(pop)
static_assert(offsetof(ShotLook, position) == 0xd4 && offsetof(ShotLook, aim) == 0xec);

// Every MSM2 call of IssueCollision, in the order it makes them (one virtual per call).
struct CollisionEnv {
  virtual ~CollisionEnv() = default;
  // 0x29bd7b0(motion + 0x4c): the shot of the motion (never null in MSM2: the original does not test it).
  virtual const ShotLook& Shot() = 0;
  virtual Vec3 Travel() = 0;                         // motion vf45 (+0x168) 0x361a060: the shot's travel vector
  virtual void RequestInit() = 0;                    // 0x2bcdf60(&request): the query request on the stack
  virtual uint64_t ShotOwner() = 0;                  // shot vf25 (+0xc8)
  virtual void RequestFilter(uint64_t owner) = 0;    // motion vf28 (+0xe0) 0x3628920(request, owner): layers, exclusions
  virtual Vec3 PredictEnd(const Vec3& from, float dt) = 0;  // motion vf40 (+0x140): the end of this frame's segment
  virtual void Vf56(Vec3* from, Vec3* end) = 0;      // motion vf56 (+0x1c0); a no-op in ShotMotionWebShooter (0x4e4590)
  virtual void Vf57(Vec3* point) = 0;                // motion vf57 (+0x1c8); a no-op in ShotMotionWebShooter (0x4e45a0)
  virtual uint32_t IssueRay(const Vec3& from, const Vec3& to) = 0;                    // Coll_IssueRay 0x2c006d0(kind 2)
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;  // Coll_IssueSweep 0x2c00900(kind 2)
  virtual void RequestCommit() = 0;                  // 0x2bd6ef0(request): the exclusion table entry
  virtual void ExclusionRelease() = 0;               // 0x2bd7510(request)
  virtual void RequestRelease() = 0;                 // 0x2bd6b90(request)
  // 0x362a770(motion, &out, length, shot, 1): the offset the extra segment is moved by.
  virtual Vec3 ExtraOffset(float length) = 0;
};

// BasicShotMotion::IssueCollision 0x361a0a0 (called per motion by the batch 0x361c210 with dt * the motion's time scale).
void IssueCollision(CollisionMotion& m, float dt, CollisionEnv& env);

// What HomingShotMotion vf53 0x3624b50 (the per-frame step of ShotMotionWebShooter, xmm1 = dt) reads and writes of the motion object; the
// field names follow HomingShotMotionPrius (docs/log/claude-webshooter.md) where the use fits.
#pragma pack(push, 1)
struct HomingMotion {
  uint8_t pad0[0x13c];
  float flightTime;       // +0x13c ramp input of the time scale (LinearStep(f13c, f36c, f370))
  uint8_t pad1[0x152 - 0x140];
  uint8_t f152;           // +0x152 with no homing target: take the order stamp of the +0x50 object
  uint8_t pad2[0x19c - 0x153];
  Vec3 velocity;          // +0x19c the shot's velocity (steered here)
  uint8_t pad3[0x1fc - 0x1a8];
  Vec3 initialTarget;     // +0x1fc the aim point of the first step
  uint8_t pad4[0x328 - 0x208];
  uint64_t targetHandle[2];  // +0x328 the homing target's handle (cleared when homing breaks off)
  Vec3 localOffset;       // +0x338 the aim point in the target's frame
  Vec3 targetPoint;       // +0x344 this frame's world aim point (written)
  uint8_t pad5[0x358 - 0x350];
  float breakoffAngle;    // +0x358 (raised toward 360 as the ramp closes)
  uint8_t pad6[0x368 - 0x35c];
  float speedScale;       // +0x368 HomingSpeedScaleFactor
  float timeStart;        // +0x36c HomingSpeedScaleTimeStart
  float timeFull;         // +0x370 HomingSpeedScaleTimeFull
  float distStart;        // +0x374 HomingSpeedScaleDistStart
  float distFull;         // +0x378 HomingSpeedScaleDistFull
  float turnRate;         // +0x37c degrees per second (raised toward 110 as the ramp closes)
  uint8_t pad7[0x394 - 0x380];
  float offCameraLimit;   // +0x394 seconds off camera before the breakoff (negative: never)
  float offCameraTime;    // +0x398 seconds off camera so far (-1: on camera)
  uint8_t pad8[0x3c2 - 0x39c];
  uint8_t scaleRange;     // +0x3c2 ScaleHomingRange
  uint8_t mustHit;        // +0x3c3 MustHitTarget
  uint8_t initial;        // +0x3c4 the first step: aim at +0x1fc
  uint8_t snapped;        // +0x3c5 homing broke off or snapped: aim straight at the target
  uint8_t pad9;
  uint8_t counterGravity; // +0x3c7 CounterGravity
  uint8_t cubic;          // +0x3c8 UseHomingCubicMotion
  uint8_t autoHit;        // +0x3c9 set when the shot snaps onto the target
  uint8_t brokenOff;      // +0x3ca homing broke off (angle, off-camera time)
};
#pragma pack(pop)
static_assert(offsetof(HomingMotion, velocity) == 0x19c && offsetof(HomingMotion, targetHandle) == 0x328 &&
              offsetof(HomingMotion, targetPoint) == 0x344 && offsetof(HomingMotion, offCameraLimit) == 0x394 &&
              offsetof(HomingMotion, brokenOff) == 0x3ca && sizeof(HomingMotion) == 0x3cb);

// Every MSM2 call of the step, in the order it makes them. Handles are opaque (0 = none); the objects behind them are
// MSM2's (actor 0x28a8970, shot 0x29bd7b0).
struct HomingEnv {
  virtual ~HomingEnv() = default;
  virtual uint64_t LookupTarget() = 0;                    // 0x28a8970(motion + 0x328): the homing target actor
  virtual uint16_t ActorOrder(uint64_t actor) = 0;        // [actor + 0x18]
  virtual uint16_t SelfOrder() = 0;                       // [[motion + 0x10] + 0x18]
  virtual uint32_t ActorStamp(uint64_t actor) = 0;        // [actor + 0x14]
  virtual void SetSelfStamp(uint32_t stamp) = 0;          // 0x28a6300([motion + 0x10], &stamp)
  virtual const Mat4* ActorMatrix(uint64_t actor) = 0;    // [actor]: the world matrix, null selects the identity 0xa019980
  virtual void AdjustTarget(Vec3* point, uint64_t actor) = 0;  // motion vf62 (+0x1f0)(point, actor)
  virtual uint64_t CameraComponent(uint64_t actor) = 0;   // the actor's component of class 0xc2211e0 (0x29bd860 / 0x29bea20)
  virtual uint64_t CameraFrustum(uint64_t comp) = 0;      // table 0xa1967f0[(i8)[[comp + 0x48] + 0x25]]; 0 when [comp + 0x48] is null
  virtual bool InFrustum(uint64_t frustum) = 0;           // 0x39c130([motion + 0x10]) bounds, then 0x2c6e280(frustum, bounds, bounds[+0xc])
  virtual uint64_t LookupShot() = 0;                      // 0x29bd7b0(motion + 0x4c)
  virtual Vec3 ShotPosition(uint64_t shot) = 0;           // 0x362aa10(motion, &out, shot)
  virtual Vec3 Travel() = 0;                              // motion vf45 (+0x168)
  // The no-target path (the target actor is gone).
  virtual void SelfRelease() = 0;                         // 0x28a4a50([motion + 0x10])
  virtual uint64_t LookupOwner() = 0;                     // 0x29bd7b0(motion + 0x50)
  virtual uint32_t OwnerStamp(uint64_t owner) = 0;        // *0x29ba730(owner, &tmp)
  virtual uint32_t SelfStamp() = 0;                       // [[motion + 0x10] + 0x14]
};

// HomingShotMotion::vf53 0x3624b50(motion, dt).
void HomingStep(HomingMotion& m, float dt, HomingEnv& env);

// ShotMotionWebShooter vf60 0x1666be0: refreshes the aim point's offset in the homing target's frame each flight frame.
#pragma pack(push, 1)
struct AimOffsetMotion {
  uint8_t pad0[0x328];
  uint64_t targetHandle[2];  // +0x328 the homing target's handle
  Vec3 offset;               // +0x338 the aim point in the target's frame (written)
  uint8_t pad1[0x350 - 0x344];
  uint32_t joint;            // +0x350 the target's joint index (0: none)
  uint8_t pad2[0x3d4 - 0x354];
  uint32_t pointHash;        // +0x3d4 the target's named aim point
  uint8_t pad3[0x3dc - 0x3d8];
  float pointYOffset;        // +0x3dc
  uint8_t flags;             // +0x3e0 bit 1: lift the point by +0x3dc when the actor's component 0xc24ffc0 has the same id
};
#pragma pack(pop)
static_assert(offsetof(AimOffsetMotion, offset) == 0x338 && offsetof(AimOffsetMotion, joint) == 0x350 && offsetof(AimOffsetMotion, pointHash) == 0x3d4 &&
              offsetof(AimOffsetMotion, flags) == 0x3e0 && sizeof(AimOffsetMotion) == 0x3e1);

struct AimOffsetEnv {
  virtual ~AimOffsetEnv() = default;
  virtual uint64_t LookupTarget() = 0;                   // 0x28a8970(motion + 0x328)
  virtual uint64_t ActorObject(uint64_t actor) = 0;      // [actor]: the animated object / world matrix, 0 when none
  virtual uint8_t ObjectFlag5f(uint64_t obj) = 0;        // [obj + 0x5f]
  virtual bool IsSkinned(uint64_t obj) = 0;              // 0x2b16f20
  virtual Vec3 JointSkinned(uint64_t obj, uint32_t joint) = 0;  // 0x2b15dc0(obj, &matrix, joint): the matrix's translation row
  virtual bool IsRigid(uint64_t obj) = 0;                // 0x2b16f60
  virtual Vec3 JointRigid(uint64_t obj, uint32_t joint) = 0;    // Anim_JointMatrix 0x2b15fe0(obj, &matrix, joint): its translation row
  virtual Vec3 ActorPoint(uint64_t actor, uint32_t hash) = 0;   // 0x36b0b70(&out, actor, hash)
  virtual uint64_t PointComponent(uint64_t actor) = 0;   // the actor's component of class 0xc24ffc0 (0x29bd860 / 0x29bea20)
  virtual uint32_t ComponentId(uint64_t comp, uint32_t arg) = 0;  // 0x36a8830(comp, arg)
  virtual const Mat4* ActorMatrix(uint64_t actor) = 0;   // [actor] as a matrix: null selects the identity 0xa019980
};

// ShotMotionWebShooter::vf60 0x1666be0(motion).
void UpdateAimOffset(AimOffsetMotion& m, AimOffsetEnv& env);

}  // namespace msm2::shot
