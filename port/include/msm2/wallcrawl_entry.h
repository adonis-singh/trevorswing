// MSM2 wall crawl entry: HeroTransitionManager TransitionWallCrawlEnter 0x1122ad0 (HTM slot +0x500), the air
// entry 0x112bed0 (slot +0x658, air CheckTransitions step 19) that finds the wall with the WallHunter and calls
// it, and the ground wall engage 0x112b6c0 (slot +0x640, from Idle, Run and JumpLand): a wall run (0x112b700) or
// a crawl (0x112baf0) toward the wall the stick points at. RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_entry.h"

namespace msm2::wallcrawl {

// HeroTransitionManager velocity history: 60 samples at +0xb0 (stride 0x18), newest at index +0x650.
struct VelSample {
  Vec3 dir;     // +0x00
  float speed;  // +0x0c
  double time;  // +0x10
};

// HeroTransitionManager fields and globals the entry reads.
struct CrawlEntryInput {
  uint32_t f7c0, f7c8;    // +0x7c0 bit 30 with +0x7c8 bit 9: locked (no entry); bit 30 alone: 30 degree limit;
                          // +0x7c0 bit 22 blocks the ground wall run
  float f7d4;             // +0x7d4
  float f7f8;             // +0x7f8
  uint8_t f7ff;           // +0x7ff, bit 5 skips the perch buttons, bit 6 crawls in place from the ground
  uint8_t f802;           // +0x802, bit 4 blocks the air entry; bit 7 with option 0x59 allows the ground wall run
  Vec3 f700;              // +0x700, picks the sign of the cylinder tangent
  Vec3 pos;               // +0x710
  Vec3 f76c;              // +0x76c
  Vec3 f784, f7a8;        // +0x784, +0x7a8: the ground wall run's attach test direction and velocity
  float fa8c;             // +0xa8c
  float faa4;             // +0xaa4 time the ground crawl has had its wall (0x113cf10 while +0xaa8)
  float faf0;             // +0xaf0
  const VelSample* hist;  // +0xb0, 60 samples
  int32_t head;           // +0x650
  double now;             // f64 .data 0xc10e6f8
};

// HeroTraversalConfig 0x107dd60([cache+0x80]) +0x1c0..+0x1d4.
struct CrawlAirConfig {
  float maxDist;   // +0x1c0 horizontal distance to the wall point
  float maxAngle;  // +0x1c4 degrees between +0x76c and the wall, and the history limit
  float histTime;  // +0x1c8 seconds of history checked
  float minAf0;    // +0x1cc
  float maxVy;     // +0x1d0
  float minVy;     // +0x1d4
};

// The same config, +0x1a8..+0x1bc: the ground wall engage.
struct CrawlGroundConfig {
  float runMaxDist;   // +0x1a8 wall run: horizontal distance to the wall point
  float runMaxAngle;  // +0x1ac degrees between +0x784 and the wall, and the history limit
  float runHistTime;  // +0x1b0 seconds of history checked
  float maxDist;      // +0x1b4 crawl: hunter radius and horizontal distance to the wall point
  float maxAngle;     // +0x1b8 degrees between the stick, the way to the wall and the wall
  float holdTime;     // +0x1bc seconds the wall has to hold (TM +0xaa4) without the sprint button
};

// HeroStateWallCrawlEnter request (0xb25a3d0, constructor 0x13e14b0, fill 0x13e22e0).
struct CrawlEnterRequest {
  Vec3 point;          // +0x24 in entity space (0x35361d0)
  Vec3 normal;         // +0x30 in entity space (0x3535ac0); the cylinder direction when on a cylinder
  uint32_t entity;     // +0x3c handle
  bool cylinder;       // +0x44 handle (0x34d2ea0) of the hunter's cylinder entity
  Vec3 up;             // +0x4c argument; the signed cylinder tangent when on a cylinder
  float f58;           // +0x58 argument (constructor -1)
  uint32_t u5c;        // +0x5c argument
  uint8_t type;        // +0x60 by the current state, see TransitionEnter
  uint8_t jump, zip;   // +0x61, +0x62 from Perch: buttons 0xd69724b0 / 0x5f911068 pressed (and consumed)
  uint8_t perch;       // +0x64 from Perch
  Vec3 perchVel;       // +0x68 actor row 2 (unscaled) * [cache+0x310] vf+0x50
};

// Engine calls of the entry. hunter = [cache+0x288], mover = [cache+0xf8], buttons = [tm+0x60].
struct CrawlEntryCalls {
  virtual const CrawlAirConfig& AirConfig() = 0;
  virtual const CrawlGroundConfig& GroundConfig() = 0;
  // 0xf5fd80(hunter, &point, &normal, &entity, 1, radius): the crawl surface the hunter's shape test found (radius
  // 2.0 in the air, config +0x1b4 on the ground).
  virtual bool HunterSurface(float radius, Vec3* point, Vec3* normal, uint32_t* entity) = 0;
  virtual void SetAf4() = 0;                                        // tm byte +0xaf4 = 1
  virtual void SetAa8() = 0;                                        // tm byte +0xaa8 = 1
  // tm vf+0x660(0) 0x112c1d0: the transitions onto the hunter's crawl cylinder (0xf5f120, then vf+0x550 / +0x540).
  virtual bool CrawlCylinder() = 0;
  virtual Vec3 ActorPosition() = 0;                                 // 0x29ba760(tm)
  virtual bool Option59() = 0;                                      // 0x3603cd0(0xb6c9270, &0x59) == 1
  // kWallRun 0x74465ea1 on the input object [[tm+0x48]+0x50]: 0x29e1050 finds the binding, 0x29decf0 reads it held.
  virtual bool WallRunHeld() = 0;
  // WallHunter::ImmediateWallRunAttachTest 0xf60490(hunter, &point, &normal, &handle, &dir, &vel, 3.0, 0).
  virtual bool AttachTest(const Vec3& dir, const Vec3& vel, Vec3* point, Vec3* normal, uint32_t* handle) = 0;
  virtual bool RequestWallRun(const wallrun::WallRunEntryRequest& q) = 0;  // RequestTransition(0xb25edc0, &q)
  virtual Vec3 Mover2f8() = 0;  // MoverStandard vf17 0x350f180: the published surface normal +0x2f8
  virtual bool NoCrawlVolume(const Vec3& point, const Vec3& normal) = 0;  // 0x146ad80(&point, &normal)
  virtual bool HasState() = 0;                                      // 0x36743a0([tm+0x50], 0) != null
  virtual bool StateIsA(uint32_t classInfo) = 0;                    // 0x29ba530(state vf+0x48(), classInfo)
  virtual bool Tm538() = 0;                                         // tm vf+0x538(0, 0)
  virtual bool Tm530() = 0;                                         // tm vf+0x530(-1.0, 0, 0, 0, 0, 0)
  virtual bool HasPerchObj() = 0;                                   // [cache+0x310] != null
  // [[tm+0x10]]: row 2 (+0x20) and +0x78; false without a transform.
  virtual bool ActorRow2(Vec3* r2, float* s78) = 0;
  virtual float PerchObjSpeed() = 0;                                // [cache+0x310] vf+0x50()
  virtual bool Pressed(uint32_t hash, float window) = 0;            // 0x1056720(buttons, hash, window, 0, 0)
  virtual void Consume(uint32_t hash) = 0;                          // 0x1056b90(buttons, hash, 0.0, 0, 0)
  virtual float MoverF6dc() = 0;                                    // mover f32 +0x6dc
  virtual Vec3 EntityPoint(uint32_t entity, const Vec3& p) = 0;     // 0x35361d0(&out, &p, 0x28a8970(&entity))
  virtual Vec3 EntityDir(uint32_t entity, const Vec3& d) = 0;       // 0x3535ac0(&out, &d, 0x28a8970(&entity))
  // Hunter +0x23e4 (0xf5f120) resolves to an entity whose shape [ent] has type +0x5f == 4: closest point
  // 0x29e7250(shape, &p, &point, &t, 0, 8) (t from 0) and tangent 0x429df0(shape, &tangent, t).
  virtual bool Cylinder(const Vec3& point, Vec3* closest, Vec3* tangent) = 0;
  virtual bool RequestEnter(const CrawlEnterRequest& q) = 0;        // [tm+0x50] vf+0x50(0xb25a3d0, &q)
};

// 0x1138ab0(tm, &dir, maxDeg, maxAge, slowOk): no sample younger than maxAge points more than maxDeg away
// from dir; slow samples (speed < 0.05) fail unless slowOk.
bool HistoryWithin(const CrawlEntryInput& in, const Vec3& dir, float maxDeg, float maxAge, bool slowOk);

// 0x1122ad0(tm, &point, &normal, entity, &up, u5c, f58, 0, 0).
bool TransitionEnter(const CrawlEntryInput& in, const Vec3& point, const Vec3& normal, uint32_t entity,
                     const Vec3& up, uint32_t u5c, float f58, CrawlEntryCalls& c);

// 0x112bed0(tm, &vel).
bool AirEntry(const CrawlEntryInput& in, const Vec3& vel, CrawlEntryCalls& c);

// 0x112b700 (tm vf201): HeroStateWallRunMove from the ground.
bool GroundWallRun(const CrawlEntryInput& in, CrawlEntryCalls& c);

// 0x112baf0 (tm vf202): the crawl from the ground.
bool GroundCrawl(const CrawlEntryInput& in, CrawlEntryCalls& c);

// 0x112b6c0 (tm +0x640): GroundWallRun, else GroundCrawl.
bool GroundEngage(const CrawlEntryInput& in, CrawlEntryCalls& c);

}  // namespace msm2::wallcrawl
