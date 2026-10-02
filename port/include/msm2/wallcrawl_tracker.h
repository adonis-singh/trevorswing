// WallCrawlTracker (ComponentClassInfo 0xb1f4bb0, 0x60 bytes): how long the move stick has held one direction
// during a crawl. Added by the crawl base OnEnter (0x13dc9e0), removed when the crawl ends (0x13dbd60); the HTM
// update vf12 0x1102720 runs its frame every frame. Move OnEnter clears the pause bit, Move OnExit sets it and
// zeroes the time (not toward the Corner), Corner OnEnter / OnExit set / clear it.
#pragma once

#include <cstdint>

namespace msm2::wallcrawl {

struct CrawlTracker {
  float ang;      // +0x48 stick angle (StickWorldDirection)
  float mag;      // +0x4c stick magnitude
  float held;     // +0x50 seconds within 10 deg of ref at magnitude >= 0.25
  float ref;      // +0x54 angle when held started
  uint8_t flags;  // +0x58 bit 1: paused
};

// vf0 0xf5cf40.
void TrackerReset(CrawlTracker& t);
// 0xf5cff0(t, dt) after its StickWorldDirection (realign, window 0.02, dead zone 0, the actor's up, kMoveX/kMoveY,
// snap) wrote t.mag and t.ang.
void TrackerFrame(CrawlTracker& t, float dt);

}  // namespace msm2::wallcrawl
