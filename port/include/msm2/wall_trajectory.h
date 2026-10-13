// The bot's WallHitTrajectoryCheck component (vtable 0x5335dc0, 0x748 bytes: the "collision finder" BehaviorBotReactGraph 0x4b2810 asks through the handle at its
// +0x64): the query 0x62c030 with the two wall stick tests 0x62bcb0 / 0x62ba30, the feature writer 0x62b210 and the helpers 0x62c820 / 0x62de60. From the disassembly;
// the component's bytes are read and written in place, every callee outside the component is a TrajectoryEnv virtual.
//
// The component's fields used here. Five result blocks of 0x4c bytes: A +0x48, B +0x94, C +0xe0, D +0x12c, E +0x178; up to 16 probe records of the same layout from
// +0x1c4, their count +0x6c4. A block / record: +0x04 the probe's start, +0x10 its end, +0x1c the hit point, +0x28 the hit normal, +0x34 u8 valid, +0x38 the hit's
// fraction, +0x3c a distance, +0x40 the hit entity's handle (8 bytes), +0x48 u16. +0x6a8 a velocity (x, y, z) and +0x6b4; +0x6bc a distance floor; +0x6c8 u8 results
// are in; +0x6c9 u8 the time test is on; +0x6cc and +0x6d0 .. +0x6e0 the time test's values; +0x6e8 / +0x6f4 the probes' heights at fractions 1 / 0; +0x6fc the ground's
// height under the bot; +0x700 u8, +0x701 u8 webbed kind, +0x704 / +0x708 the two chest heights of the query; the feature +0x70c: +0 the point, +0xc the normal,
// +0x18 the velocity, +0x24 the entity, +0x2c the +0x6b4 word, +0x30 u16, +0x34 the kind.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::botstate {

struct TrajectoryEnv {
  virtual ~TrajectoryEnv() = default;
  virtual float Dt() = 0;                                               // State_Dt 0x29ba820(component)
  virtual uint64_t Actor(const uint8_t* handle) = 0;                    // 0x28a8970(block + 0x40): the hit entity's actor, 0 without
  virtual const uint8_t* Component(uint64_t actor, uint32_t classInfo) = 0;  // 0x29bd860 / 0x29bea20: 0xbe27550 (+0x3d6 u16) or 0xad98650 (+0x4c u8), null without
  virtual bool PointRefused(const uint8_t* point) = 0;                  // 0x6191d0(block + 0x1c)
  virtual float Asin(float v) = 0;                                      // the CRT import behind the thunk 0x506fcb3
  // The query's own look at the bot (0x62c030's head), in its order: the mover component's (0xc22b320) +0x6e0, the height above the ground; the actor object's y
  // (+0x34; without an object the static default -1048576); element +0x14 of Anim_JointMatrix(object, 0x33e832a0) x object (0x2b15fe0, 0x31151c0).
  virtual float MoverHeight() = 0;
  virtual float ActorY() = 0;
  virtual float SideJointUpY() = 0;
};

// 0x62c820(component, block, stopPast, extra): the ground's height where the block's probe is at its hit (plus `extra` along it): the hit height (or the end height
// without a hit) of the probe record that starts farthest from that point, among those starting beyond it; +0x6fc without one.
float TrajectoryGroundUnder(const uint8_t* c, const uint8_t* block, bool stopPast, float extra);
// 0x62de60(component, fraction, floor, span): without +0x6c9, or with span <= 0, true; else max(dt, floor) / span >= fraction.
bool TrajectoryInTime(const uint8_t* c, float fraction, float floor, float span, TrajectoryEnv& env);
// 0x62b210(component, block, kind, limit): the feature +0x70c from the block; its normal's pitch limited to asin(limit) when limit > 0, else flattened and normalised.
void TrajectoryWriteFeature(uint8_t* c, const uint8_t* block, uint32_t kind, float limit, TrajectoryEnv& env);
// 0x62bcb0 (the low wall stick, kind 5) and 0x62ba30 (the high one, kind 6): true when the feature was written; *inTime the time test's answer.
bool TrajectoryLowStick(uint8_t* c, bool* inTime, TrajectoryEnv& env);
bool TrajectoryHighStick(uint8_t* c, bool* inTime, TrajectoryEnv& env);
// 0x62c030(component, mask, webbedKind, minHighChest, minLowChest): the feature (component + 0x70c) for the first kind of `mask` that passes, null without one or
// when its time test fails: 0x80 kind 7 (block E, a surface facing down), 0x20 kind 5, 0x40 kind 6, 0x10 kind 4, 0x08 kind 3, 0x06 kinds 1 / 2 (block C), 0x01 kind 0.
const uint8_t* TrajectoryQuery(uint8_t* c, uint32_t mask, bool webbedKind, float minHighChest, float minLowChest, TrajectoryEnv& env);

// ---- the probes: the seeds, the issue and the results
// More fields: +0x684 u8 seeded, +0x688 the trajectory's displacement, +0x694 its velocity, +0x6a0 its gravity word; +0x6a4 u8 probes are out, +0x6a5 u8 block E's
// probe is among them; +0x6b8 the mover's radius word, +0x6c0 the ground probes' spacing, +0x6e4 the trajectory's end (the side joint plus the displacement), +0x6f0
// the side joint's position. A block's or record's first u32 is its collision query handle.
struct TrajectoryProbeEnv {
  virtual ~TrajectoryProbeEnv() = default;
  virtual void ActorRows(Vec4 rows[4]) = 0;      // the owner's object matrix (right, up, forward, position), or the default 0xa019980 without an object
  // The owner's mover component 0xc22b320: +0x4c a probe origin offset (world when +0x89 is set, else in the actor's frame), +0x78 its radius word, +0xa4 the
  // ground probes' radius (at least 0.1), +0x716 u8 and +0x61c the gravity of a distance seed.
  virtual const uint8_t* Mover() = 0;
  virtual Vec3 SideJoint() = 0;                  // the position row of Anim_JointMatrix(object, 0x33e832a0) x object
  virtual Vec3 ActorPosition() = 0;              // Driver_ActorPosition 0x29ba760(component)
  virtual void QueryBegin() = 0;                 // the query description: 0x2bcdee0(desc, 1), its group word | 0x80, 0x2bd6cd0(desc, 0x2be4170(owner)), 0x2bd6bc0(desc, owner), flag bit 0 off
  virtual void GroundQueryBegin() = 0;           // 0x2bce260(desc, 6, 0)
  virtual void QueryEnd() = 0;                   // 0x2bd6b90(desc)
  virtual uint32_t Sweep(const uint8_t* start, const uint8_t* end, float radius) = 0;  // Coll_IssueSweep 0x2c00900(.., start, end, radius, mode 2): the query's handle
  virtual float LookAhead() = 0;                 // the f32 global 0x991f9c8 (0.066)
  virtual void DefaultSeed() = 0;                // 0x62d5d0(component): the seed from the bot's own motion (TrajectoryDefaultSeed)
  // The results: Coll_GetResult 0x2beea10(block), 0 without a hit; of a result 0x2bf1a80 (the fraction), 0x2bf1720 (the entity's record or null: +8 u16 and +0xc
  // u32 make its handle), 0x2bf1960 (the normal), 0x2bf1a40 (the position), 0x2bf18c0 and 0x2bf1920.
  virtual uint64_t Result(const uint8_t* block) = 0;
  virtual float Fraction(uint64_t result) = 0;
  virtual const uint8_t* Entity(uint64_t result) = 0;
  virtual Vec3 Normal(uint64_t result) = 0;
  virtual Vec3 Position(uint64_t result) = 0;
  virtual uint32_t Word18c0(uint64_t result) = 0;
  virtual uint32_t Word1920(uint64_t result) = 0;
};

// 0x62d500(component, displacement, velocity, gravity): the seed; an earlier seed's displacement stays when it is not shorter.
void TrajectorySeed(uint8_t* c, const Vec3& displacement, const Vec3& velocity, float gravity);
// 0x62d420(component, displacement): a seed by distance: the velocity is the displacement over the look-ahead +0x6cc, the time test goes off.
void TrajectorySeedDistance(uint8_t* c, const Vec3& displacement, TrajectoryProbeEnv& env);
// 0x62d880(component, velocity, gravity): a seed by velocity: the displacement of the look-ahead time under gravity, the time test goes on.
void TrajectorySeedVelocity(uint8_t* c, const Vec3& velocity, float gravity);
// 0x62d5d0(component): the seed 0x62d9a0 makes when nothing seeded the frame, from the bot's own motion: the mover's velocity (its vf16) under the mover's gravity
// (+0x61c when +0x716); in the state of class 0x3f5600() (0x3675a90 on the bot's state component 0xc247f40) that state's velocity (0x8333d0) and the negative of its
// 0x833130; in the state of class 0x3f5ba0() its 0x848400 and minus the size of its 0x8483f0; in the state of class 0x3f68c0() no gravity. The displacement is
// the look-ahead's (+0x6cc) under that gravity, the longer of it and an earlier seed's stays; the velocity and the gravity are the new ones, the time test goes on.
// The two state classes are named after the functions beside their getters (BotStateFlung's enter 0x8341b0, BotStateKnockUp's 0x8484f0): not checked by RTTI.
struct DefaultSeedEnv {
  virtual ~DefaultSeedEnv() = default;
  virtual Vec3 MoverVelocity() = 0;                        // the mover's vf16 (+0x80)(&out, 1)
  virtual bool FlungState(Vec3* velocity, float* gravity) = 0;    // false without the state
  virtual bool KnockUpState(Vec3* velocity, float* gravity) = 0;
  virtual bool ThirdState() = 0;
};
void TrajectoryDefaultSeed(uint8_t* c, const uint8_t* mover, DefaultSeedEnv& env);
// 0x62cb00 WallHitTrajectoryCheck::IssueCollision(displacement, velocity, gravity): the five blocks' sphere sweeps from the bot towards the side joint's place after
// the displacement (A at the mover radius + 0.2 over the feet, B at 1.0 with radius 0.25, C at the radius + 1.1, D 0.4 higher and a radius farther, E from the bot's
// own position when the displacement points up) and 3 to 16 down sweeps of 5 m along it from C's height (the ground records).
void TrajectoryIssue(uint8_t* c, const Vec3& displacement, const Vec3& velocity, float gravity, TrajectoryProbeEnv& env);
// 0x62d9a0(component): the behavior's per-frame call: the look-ahead values, the default seed when nothing seeded, the issue of a seed, the seed spent.
void TrajectoryUpdate(uint8_t* c, TrajectoryProbeEnv& env);
// 0x62dbc0(component) (the component's batch update; 0x62da30 per block): the probes' results into the blocks and records once they are out.
void TrajectoryReadResults(uint8_t* c, TrajectoryProbeEnv& env);

}  // namespace msm2::botstate
