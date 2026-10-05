// HeroMoverManager's position history: a ring of 60 frames at +0xd00 (inline storage +0xd0, constructor
// 0x350a950), pushed by 0x350e240 from the manager update 0x350abc0, read by the average-velocity queries
// vf29 0x350bb20 / vf23 0x350b700 / vf27 0x350b910 / vf26 0x350bac0. RE notes: docs/re/mover.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::mover {

struct HistoryEntry {  // 0x34
  Vec3 Position;       // 0x00 Driver_ActorPosition
  Vec3 Direction;      // 0x0c Normalize(Delta)
  Vec3 Delta;          // 0x18 MoverStandard +0x2d4 - +0x3c4 (0 when +0x2b8 is clear)
  Vec3 DeltaOffPlatform;  // 0x24 Delta - MoverStandard +0x304
  float Dt;            // 0x30
};
static_assert(sizeof(HistoryEntry) == 0x34);

struct History {
  static constexpr int kCapacity = 60;  // +0xd08
  HistoryEntry Entries[kCapacity];
  int32_t Head = -1;  // +0xd0c, the newest entry
  int32_t Last = -1;  // +0xd10, the highest index written
};

// 0x350e240 without its +0xd14 update (max of vf27(10 s, horizontal)). moving: MoverStandard +0x2b8 (a move was
// queued); displacement, contact, platform: MoverStandard actorDelta +0x2d4, pub178 +0x3c4, velocity +0x304.
void Push(History& h, const Vec3& actor, bool moving, const Vec3& displacement, const Vec3& contact,
          const Vec3& platform, float dt);
// vf29 0x350bb20(this, &out, window, offPlatform), returned by vf22 0x350b810: the summed delta over the summed dt
// of the newest entries up to and including the one that brings the dt above `window` seconds; 0 at or below
// 1e-4 s.
Vec3 AverageVelocity(const History& h, float window, bool offPlatform);
// vf26 0x350bac0(this, unused float, window, offPlatform): the length of AverageVelocity (vf26 converts its u8
// argument to the float window; its float argument is not read).
float AverageSpeed(const History& h, uint8_t window, bool offPlatform);
// vf27 0x350b910(this, &dir, window, offPlatform, 0) with vf23 0x350b700: the length of AverageVelocity, and in dir its
// Normalize (0x38a3d0); a velocity of 0 (NaN components count as 0) gives the actor's forward (its transform object +0x20) divided by its
// z scale (+0x78; times 0 when the scale is not above 0), or (0, 0, 1) without the object (actor null). vf27's
// flattening branch (its last argument set: the velocity without its part along the mover's up) is not ported.
float AverageDirection(const History& h, float window, bool offPlatform, const Vec3* forward, float scaleZ,
                       Vec3* dir);

}  // namespace msm2::mover
