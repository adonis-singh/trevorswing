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

}  // namespace msm2::shot
