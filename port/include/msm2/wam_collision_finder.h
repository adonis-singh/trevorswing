// WAMCollisionFinder (ClassInfo 0xb216340, 0xde0 bytes; the HeroWAMTargetPicker's +0x50 component): what stands behind a
// melee target, searched with sphere sweeps one frame and read the next. The attack picker asks for a target's record
// (0xfbec00, port/wam/picker.cpp TargetRecord); the query of a move whose HeroStateType is WAMHeroStateType_IntoCollision
// copies the record's +0xa0 .. +0x107 (0xfc7740), and HeroStateMeleeIntoCollision plays the move against that place.
//
// A record (8 of 0x1b0 bytes at +0x50):
//   +0x00 target handle, +0x04 passes asked (bit 0 BehindTarget, bit 1 ClearSpaceAroundTarget), +0x08 passes issued,
//   +0x0c passes read; +0x10 the 20 sweep handles of BehindTarget (5 directions x 4); +0x60 the 5 directions; +0x9c the
//   range; +0xa0 the result (below); +0x108 .. +0x197 ClearSpaceAroundTarget's (not ported); +0x198 the asker's
//   direction, +0x1a4 range, +0x1a8 angle, +0x1ac which of them are given (bits 0, 1, 2) and bit 3 (no angle limits).
// The result (+0xa0, 0x68 bytes = query +0x18): +0xa0 the location type (0 none, 1 a wall: the sweeps at 1 m and 1.5 m
// both hit, 2 a drop: only the sweep back from beyond hits, 3 a low obstacle: only the sweep at 1 m hits, at least
// 0.8 m above the target's position), +0xa4 the handle of the object the target stands on, +0xa8 the hit body's, +0xac
// that object's transform when read, +0xec / +0xf8 the hit position and its flat normal in that transform, +0x104 the
// hit's material (9 without).
// The finder: +0x10 the hero actor, +0x25 component flags, +0xdd0 / +0xdd4 / +0xdd8 HeroMeleeConfig's
// MaxWallCollisionRange / MaxWallCollisionAngle / MaxWallAngleFromAttackDirection (+0x6dc / +0x6e0 / +0x6e4).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wam {

constexpr size_t kFinderSize = 0xde0, kFinderRecords = 0x50, kFinderRecord = 0x1b0;
constexpr uint32_t kFinderRecordCount = 8;
constexpr uint32_t kClassMover = 0xc22b320, kClassBodyShape = 0xc1e93c0;

struct CollisionFinderEngine {
  virtual ~CollisionFinderEngine() = default;
  virtual uint64_t Actor(uint32_t handle) = 0;                // 0x28a8970(&record): the target, 0 when gone
  virtual uint64_t HeroActor() = 0;                           // [finder +0x10]
  virtual Vec3 HeroPosition() = 0;                            // Driver_ActorPosition 0x29ba760(finder)
  virtual const uint8_t* ActorTransform(uint64_t actor) = 0;  // [actor]: +0x20 its forward row, +0x78 its scale; null without
  virtual Vec3 ActorPosition(uint64_t actor) = 0;             // 0x378800
  // The actor's 0xc22b320 component (0x29bd860 / 0x29bea20): +0x6dc and the up vector +0x1cc are read; null without.
  virtual const uint8_t* Mover(uint64_t actor) = 0;
  // The actor's 0xc1e93c0 component's [+0x48] +0x70 (added to the range); false without either.
  virtual bool BodyRadius(uint64_t actor, float* radius) = 0;
  // 0x35135e0(mover): what the actor stands on: {+0 its Mat4* (null: identity), +8 / +0xc its handle words}; null without.
  virtual const uint8_t* MoverGround(const uint8_t* mover) = 0;
  // The pass's CollRequest: 0x2bcdee0(req, 1), mask (0xffff read as 0) | 0x80, 0x2bd6cd0(req, 0x2be4170(actor)),
  // 0x2bd6bc0(req, actor), flags bit 0 off; released by 0x2bd6b90.
  virtual uint64_t Request(uint64_t actor) = 0;
  virtual void ReleaseRequest(uint64_t request) = 0;
  // *Coll_IssueSweep 0x2c00900([0x9f57530], &out, request, &from, &to, radius, 2, name)
  virtual uint32_t IssueSweep(uint64_t request, const Vec3& from, const Vec3& to, float radius) = 0;
  // Coll_GetResult 0x2beea10(&handle): the job's result, 0 without. It takes the result: the handle is 0xffff (none) after it
  // (dev/intocollision-1: all 20 handles of a record after every read).
  virtual uint64_t CollResult(uint8_t* handle) = 0;
  virtual uint16_t CollHitCount(uint64_t result) = 0;         // result +0xa
  virtual float CollHitFraction(uint64_t result) = 0;         // 0x2bf1a80(result, 0)
  virtual Vec3 CollHitPosition(uint64_t result) = 0;          // 0x2bf1a40(result, 0)
  virtual Vec3 CollHitNormal(uint64_t result) = 0;            // 0x2bf1960(result, 0)
  virtual const uint8_t* CollHitBody(uint64_t result) = 0;    // 0x2bf1720(result, 0): +8 / +0xc its handle words; null without
  virtual uint32_t CollHitMaterial(uint64_t result) = 0;      // 0x2bf1920(result, 0)
  virtual const uint8_t* MeleeConfig() = 0;                   // 0x10b7370([cache +0x178]); null without
  // ClearSpaceAroundTarget's two halves (0xfc0410 issue, 0xfbf8a0 read): not ported.
  virtual void ClearSpaceIssue(uint8_t* record) = 0;
  virtual void ClearSpaceRead(uint8_t* record) = 0;
};

// 0xfbfc60 UpdateAsync_BehindTarget(finder, record): the range and the five directions of the record, its 20 sweeps.
void BehindTargetIssue(const uint8_t* finder, uint8_t* record, CollisionFinderEngine& e);
// 0xfbed60(finder, record): the best of the five directions' hits into the record's result.
void BehindTargetRead(const uint8_t* finder, uint8_t* record, CollisionFinderEngine& e);
// 0xfbeac0(finder): the frame's read (the hero's early update 0xf07e30, after the TM's input): the config's three
// values, then every record: freed when nothing was asked or issued, else its result reset and its issued passes read.
void CollisionFinderRead(uint8_t* finder, CollisionFinderEngine& e);
// The batch update 0xfbe400 for one finder: the config's values, then every record with a live target issues the
// passes asked.
void CollisionFinderIssue(uint8_t* finder, CollisionFinderEngine& e);

}  // namespace msm2::wam
