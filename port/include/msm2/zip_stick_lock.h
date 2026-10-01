// HeroInputWorldLockToAngle (ClassInfo .data 0xb2620d0, 0x60 bytes, parent Component): holds the stick's world
// direction to a fixed direction while the stick stays within 10 degrees of the angle it had when the lock was set.
// Set by the web zip's OnExit 0x1394af0 after a re-aim of more than 135 degrees (weight 1, kept), refreshed by the
// swing's input 0x1333910 (weight 500, removal scheduled); read by 0x145e9d0 in the swing, the air motion 0x12eb300
// and the attach input 0xf41830. Notes: docs/re/webzip.md "Stick lock".
#pragma once
#include "msm2/math.h"
#include "msm2/stick.h"

namespace msm2::zip {

struct StickLock {
  Vec3 dir;      // +0x48
  float angle;   // +0x54 stick angle when set
  float weight;  // +0x58 read while > 0; the batch update takes dt * time scale off it
};

// 0x145f1f0's StickWorldDirection 0x144e060 (its world direction is not used).
constexpr stick::Args kStickLockArgs{true, 0.02f, 0.0f, nullptr, stick::kMoveX, stick::kMoveY, false, true, 0};

// 0x145f1f0(actor, &dir, weight, remove) on the found or created component; mag and angle from kStickLockArgs
// (0 when the actor has no input component). `remove` (the swing's) schedules 0x29ba570 through 0x29b9ef0 with
// delay 0; that is the caller's.
void StickLockSet(StickLock& l, const Vec3& dir, float weight, float mag, float angle);
// 0x145e9d0(actor, &dir) with the component present.
bool StickLockRead(const StickLock& l, Vec3& dir);
// Batch update 0x145c210 on a live instance (+0x25 bit 0 set, bit 1 clear): dt is the batch dt times the time
// scale +0x18; mag and angle from 0x144db50 (0x348a6b0 on the input device, kMoveX / kMoveY; 0 without one).
// False: the component removes itself (0x29ba570(c, 0)).
bool StickLockUpdate(StickLock& l, float dt, float mag, float angle);

}  // namespace msm2::zip
