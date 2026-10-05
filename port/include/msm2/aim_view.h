// HeroAimManagerLocal's camera view collision ("RequestCameraViewColl", HeroViewCollData): five records at +0x90
// (stride 0x40). Each frame the batch 0x104cae0 (ClassInfo +0x28) requests a ray and a 0.06 m sweep along the camera's
// forward turned about its right axis by the record's pitch (0x1049bd0 with the ray ends of 0x10487f0), and the batch
// 0x104da90 (ClassInfo +0x10) turns the finished queries into the record's aim point (0x104a090). 0x1048750(m, mode)
// reads record `mode`'s point (+0x14): AimAngleGeneratorLocal's source 0x40 takes record 0's while the aim type
// (+0x68) is 1 or 2 and 0x10481a0 finds no aim target.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::aim {

struct ViewColl {
  uint32_t ray;      // +0x00 Coll_IssueRay 0x2c006d0's handle (u16 id 0xffff: none)
  uint32_t sweep;    // +0x04 Coll_IssueSweep 0x2c00900's handle
  Vec3 origin;       // +0x08 the camera's position at the request
  Vec3 point;        // +0x14 the aim point
  Vec3 normal;       // +0x20
  uint32_t entity;   // +0x2c the hit entity's id bits ((u16 +8 & 0x7ff) << 20 | (u32 +0xc & 0xfffff)), 0 without
  float distance;    // +0x30 |point - origin|
  float pitch;       // +0x34 radians about the camera's right axis (record 1: 0x104cae0 sets it each frame)
  int32_t material;  // +0x38 0x2bf18c0 of the hit, -1 without one
  uint16_t flags;    // +0x3c CollResult_HitFlags 0x2bf1880 of the hit, 0 without one
  uint8_t hit;       // +0x3e
  uint8_t pad3f;
};
static_assert(sizeof(ViewColl) == 0x40 && offsetof(ViewColl, point) == 0x14 && offsetof(ViewColl, pitch) == 0x34 &&
              offsetof(ViewColl, hit) == 0x3e);

// 0x10455e0's words for each record: no queries (0xffff), zeros, distance 1e6, material -1.
void ViewCollActivate(ViewColl& r);

// The query range of 0x10487f0 / 0x104a090: the weapon's [[w+0x48]+0x158] (0x185a9a0) when there is a weapon and the
// game mode .data 0xb223c48 is not a 0xb235ee0, else 256; clamped to [1, 1000].
float ViewRange(bool weapon, bool modeIsA, float weaponRange);

// 0x10487f0 after its lookups: the camera ray's ends. camera: [cache+0x108] vf+0x80. body: the weapon's vf+0x290
// transform when +0x6cc bit 5, else its actor's; without a weapon the lock-on target's (+0xca74) or the hero's
// (.data 0xa019980 without a transform). The ray starts where the camera's line (+-100 m along the turned forward, both
// ends projected along the body's up) passes the body, 0.35 m short of it (never behind the camera), and is `range`
// long.
void ViewRay(const Mat4& camera, const Mat4& body, float pitch, float range, Vec3* start, Vec3* end);

struct ViewQueries {
  virtual uint32_t Ray(const Vec3& start, const Vec3& end) = 0;                  // Coll_IssueRay 0x2c006d0
  virtual uint32_t Sweep(const Vec3& start, const Vec3& end, float radius) = 0;  // Coll_IssueSweep 0x2c00900
};
// 0x1049bd0 RequestCameraViewColl with the ray ends of ViewRay: origin = the camera's position, the ray and the 0.06 m
// sweep issued (their collision filters are the callers').
void ViewCollRequest(ViewColl& r, const Mat4& camera, const Vec3& start, const Vec3& end, ViewQueries& q);

// A finished query's first result (Coll_GetResult 0x2beea10, then CollResult_* at index 0).
struct ViewHit {
  Vec3 pos;                 // CollResult_HitPosition 0x2bf1a40
  Vec3 normal;              // 0x2bf1960
  uint16_t flags;           // CollResult_HitFlags 0x2bf1880
  int32_t material;         // 0x2bf18c0
  bool entity;              // 0x2bf1720: the hit has an entity
  uint16_t entity8;         // its u16 +8
  uint32_t entityC;         // its u32 +0xc
};
// 0x104a090. done: 0x2beead0 (the ray handle's query finished); ray / sweep: their results, null without one.
void ViewCollResult(ViewColl& r, const Mat4& camera, float range, bool done, const ViewHit* ray, const ViewHit* sweep);

// 0x1048750(m, &out, mode): record mode's point (modes outside 0..4: record 0's). records: the manager's +0x90.
Vec3 ViewPoint(const ViewColl (&records)[5], int32_t mode);

}  // namespace msm2::aim
