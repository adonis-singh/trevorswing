// Swing kick: HeroStateMeleeTweakSync (0x5c8, vtable 0x544b390), the motion-warped melee state the kick plays in
// (docs/re/abilities/swing-kick.md).
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::swingkick {

struct TweakSync {
  uint8_t pad0[0x50c];
  Vec3 target;          // +0x50c warp target (vf27: the enemy's position, or hero + heading * +0x5b8)
  Vec3 dir;             // +0x518
  Vec3 start;           // +0x524 hero position at OnEnter
  uint8_t pad530[0x30];
  uint8_t phase;        // +0x560 0 windup, 1 warp, 2-4 recovery
  uint8_t prevPhase;    // +0x561
  uint8_t timeFlags;    // +0x562
  uint8_t pad563;
  float phaseTime;      // +0x564
  uint32_t timeSource;  // +0x568
  int32_t f56c;         // +0x56c
  int32_t hunter;       // +0x570 1: the MeleeSwingPointHunter follows the target
  int32_t mode;         // +0x574 target mode: 0 target object, 1/2 hero + heading
  float endTime;        // +0x578 anim time the warp ends
  float startTime;      // +0x57c anim time the warp starts
  Vec3 vel;             // +0x580 integrator velocity (x, z horizontal; y vertical)
  float accel;          // +0x58c horizontal speed change per second
  float gravity;        // +0x590 vertical velocity change per second
  int32_t f594;         // +0x594
  float f598;           // +0x598
  float f59c;           // +0x59c
  float f5a0;           // +0x5a0
  float targetSpeed;    // +0x5a4 horizontal speed the integrator moves toward
  float rate0;          // +0x5a8 playback rate at the warp start
  float rate1;          // +0x5ac playback rate at the warp end
  float rateTime;       // +0x5b0
  float dist;           // +0x5b4 distance to the target at the warp setup
  float scale;          // +0x5b8 heading distance in modes 1/2
  uint8_t pad5bc[8];
  uint8_t flags;        // +0x5c4
  uint8_t flags2;       // +0x5c5
  uint8_t pad5c6[2];
};
static_assert(offsetof(TweakSync, target) == 0x50c && offsetof(TweakSync, phase) == 0x560 &&
              offsetof(TweakSync, hunter) == 0x570 && offsetof(TweakSync, vel) == 0x580 &&
              offsetof(TweakSync, targetSpeed) == 0x5a4 && offsetof(TweakSync, scale) == 0x5b8 &&
              offsetof(TweakSync, flags) == 0x5c4 && sizeof(TweakSync) == 0x5c8);

// 0x125aa10: moves the horizontal speed of vel toward targetSpeed at accel, adds gravity * dt to vel.y, and
// returns the frame displacement (old + new velocity) / 2 * dt.
Vec3 Integrate(TweakSync& s, float dt);

}  // namespace msm2::swingkick
