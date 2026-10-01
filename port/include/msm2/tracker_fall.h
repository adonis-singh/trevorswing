// HeroTraversalTracker fall speed update 0xf34660 (called by the tracker update 0xf2f120(tracker, dt)
// every frame): the fall gravity (+0x158, read by 0xf2fce0) and the terminal fall speed (+0x154, read
// by 0xf2fd50 into the air drivers), which grows toward StandardFallTerminalVelocityMax while the hero
// falls at the current terminal speed.
#pragma once
#include <cstdint>

namespace msm2::tracker {

// HeroTraversalConfig +0x68..+0x77.
struct FallSpeedConfig {
  float gravity;      // +0x68 StandardFallGravity
  float terminal;     // +0x6c StandardFallTerminalVelocity
  float terminalMax;  // +0x70 StandardFallTerminalVelocityMax
  float accel;        // +0x74 StandardFallTermVelAccel
};
static_assert(sizeof(FallSpeedConfig) == 0x10);

constexpr float kFallUnset = 1e30f;  // +0x1a0 / +0x1a8 when no override

// The HeroTraversalTracker fields 0xf34660 reads and writes.
struct FallSpeed {
  float gravityOverride = 0;           // +0x148 > 1e-4: replaces the gravity
  float terminalOverride = 0;          // +0x14c > 1e-4: replaces the terminal speed, no growth
  float slowRate = 0;                  // +0x150 > 1e-4: rate back down to the terminal speed (30 otherwise)
  float terminal = 0;                  // +0x154
  float gravity = 0;                   // +0x158
  float gravityOverride2 = kFallUnset;   // +0x1a0
  float terminalOverride2 = kFallUnset;  // +0x1a8 replaces the terminal speed, no growth
  float slowRate2 = 0;                 // +0x1ac rate down with +0x1a8 (> 1e-4)
  uint8_t flags = 0;                   // +0x76d bit 0: falling faster snaps the terminal speed up; bit 2 set
                                       // when a gravity override is active
};

// 0xf34660(tracker, dt). vy: MoverStandard vf16 0x350f0e0 GetVelocity(excludePlatform = 0) y.
void FallSpeedUpdate(FallSpeed& t, const FallSpeedConfig& c, float vy, float dt);

}  // namespace msm2::tracker
