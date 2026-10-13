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

}  // namespace msm2::botstate
