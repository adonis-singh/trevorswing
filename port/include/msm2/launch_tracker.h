// HeroTraversalTracker calls of the point launch OnExit 0x13a6ba0 after a launch (docs/re/pointlaunch.md
// section 4): 0xf32450(trk, stick, power), the launch's fall momentum.
#pragma once
#include <cstdint>

#include "msm2/tracker.h"

namespace msm2::launch {

// 0xf32450: when tracker +0x354 < 1e-4, the HeroSwingConfig tables +0xe10 / +0xe40 (low power) and +0xe70 / +0xea0
// (high power) blended by stick, then by power (both clamped to [0, 1]); FallMomentum 0xf2d8d0 with three of the
// results, +0x354 = the fourth. swingConfig: GetHeroSwingConfig 0x107dd00 ([[trk+0x48]+0x80]), 0x10a0 bytes.
void TrackerLaunchMomentum(tracker::Tracker& t, tracker::TrackerHost& h, const tracker::MomentumConfig& c,
                           const uint8_t* swingConfig, float stick, float power);

}  // namespace msm2::launch
