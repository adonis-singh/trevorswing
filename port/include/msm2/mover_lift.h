// MoverManager's offset channels (+0xd18..+0xdb3; the hero's is HeroMoverManager, the hero cache +0xf0): each moves
// its current offset toward a target at a rate per second and the manager update 0x350daf0 (batch A of ClassInfo
// 0xc22b210, the hero's from 0x10bbd60) writes it into the MoverStandard with its world flag; the update also
// blends the body capsule's radius. The setters are what the states call "lift feet". RE notes: docs/re/mover.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/mover.h"

namespace msm2::mover {

struct Lift {  // 0x20
  Vec3 cur;
  Vec3 target;
  float rate;  // per second; 0 after a snap
  uint8_t world;
  uint8_t b1;  // stored by the setters, read by none of the ported code
  uint8_t pad[2];
};
static_assert(sizeof(Lift) == 0x20);

struct MoverLifts {
  Vec3 capsuleTarget;      // +0xd18
  Vec3 capsule;            // +0xd24 -> MoverStandard capsule.offset
  float capsuleRate;       // +0xd30
  uint8_t capsuleWorld;    // +0xd34 -> capsule.worldOffset
  uint8_t capsuleB1;       // +0xd35
  uint8_t capsuleCeiling;  // +0xd36 the update keeps the capsule's top under MoverStandard recordC
  uint8_t pad;
  Lift probe;              // +0xd38 -> MoverStandard offset +0x8c, worldOffset +0xb8
  Lift lift3;              // +0xd58 -> MoverStandard +0xbc, +0xdc
  Lift lift4;              // +0xd78 -> MoverStandard +0xe0, +0x100
  float radiusTarget;      // +0xd98
  float radiusFrom;        // +0xd9c
  float radius;            // +0xda0 radiusFrom + (radiusTarget - radiusFrom) * radiusT
  float radiusRate;        // +0xda4 radiusT toward 1 per second
  float radiusScale;       // +0xda8 capsule.radius = radius * radiusScale
  float radiusT;           // +0xdac
  uint32_t pushSpeed;      // +0xdb0 -> capsule.pushSpeed (copied as bits)
};
static_assert(sizeof(MoverLifts) == 0x9c);

// MoverBodySize (0x20; built by 0x39361d0 / 0x3936970).
struct BodySize {
  uint8_t pad[8];
  float bottom;     // +0x8 capsule lowHeight
  float top;        // +0xc capsule highHeight (times the call's scale)
  float radius;     // +0x10 capsule radius
  float upOffset;   // +0x14 probe upOffset +0xa8; +0xcc at least 2
  float length;     // +0x18 probe length +0xac, +0xd0
  float radiusCap;  // +0x1c probe radii +0xa4 / +0xc8 = min(radius / 2, cap)
};
static_assert(sizeof(BodySize) == 0x20);

// The manager's +0xdb4..+0xdef: the request filters the body size writes and the last body size.
struct MoverBody {
  uint32_t capsuleFilter;  // +0xdb4 -> capsule.filter (constructor 2; 0x350d2c0)
  uint32_t probeFilter;    // +0xdb8 -> +0xb0 (7)
  uint32_t filterF8;       // +0xdbc -> +0xf8 (2; 0x350d150)
  uint8_t padDc0[0x10];
  BodySize body;           // +0xdd0
};
static_assert(sizeof(MoverBody) == 0x3c);
static_assert(offsetof(MoverStandard, offsetBC) == 0xbc && offsetof(MoverStandard, worldBC) == 0xdc &&
              offsetof(MoverStandard, offsetE0) == 0xe0 && offsetof(MoverStandard, halfRadius) == 0xec &&
              offsetof(MoverStandard, negHigh) == 0xf4 && offsetof(MoverStandard, worldE0) == 0x100 &&
              offsetof(MoverStandard, radiusC8) == 0xc8 && offsetof(MoverStandard, filterD4) == 0xd4 &&
              offsetof(MoverStandard, filterF8) == 0xf8);

// 0x350d190(manager, &v, world, rate, b1, ceiling): the capsule channel's target; a rate below 1e-4 (or NaN) snaps
// the offset to it and writes the capsule now. The rate is kept when neither v nor world changed. 0x350c8e0(rate)
// is this with v = 0 and the current flags.
void SetCapsuleLift(MoverLifts& l, MoverStandard& m, const Vec3& v, uint8_t world, float rate, uint8_t b1,
                    uint8_t ceiling);
// 0x350d2f0 (probe), 0x350d4b0 (lift3), 0x350d030 (lift4) (manager, &v, world, rate, b1): as SetCapsuleLift with
// the snap at a rate up to 1e-4; `offset`/`flag` are the channel's MoverStandard fields. 0x350cab0 / 0x350cbb0 /
// 0x350c7e0 (rate) are these with v = 0 and the current flags.
void SetLift(Lift& c, Vec3& offset, uint8_t& flag, const Vec3& v, uint8_t world, float rate, uint8_t b1);

// 0x899210(manager, radius, time): a time up to 1e-4 (or NaN) snaps the radius (target, from and current; rate 1000,
// t 1); otherwise a new target or rate restarts the blend from the current radius at 1 / time per second.
void SetRadius(MoverLifts& l, float radius, float time);

// The manager constructor 0x350a950's lift block: every channel zero in actor space, SetRadius(0.4, 0), scale 1.
MoverLifts InitialLifts();

// 0x350b270 (manager vf16, the hero's MoverBodySize calls) without the deferral (r9b 0): the size stored at +0xdd0
// scaled by the actor's y / z scales (0x350c760; 1 without an actor), the radius blended to it over 0.25 s
// (0x899210), and the mover's capsule heights and radius, 5 rounds, filters and probe sizes written.
void SetBodySize(MoverLifts& l, MoverBody& b, MoverStandard& m, const BodySize& size, float scale,
                 const Vec3* actorScale);

// The wall states' feet: 0x350d190(m, &v, 1, 0, 1, 0), 0x350d2f0(m, &v, 1, 0, 1), 0x350d030(m, &v, 1, 0, 1), the
// capsule, probe and +0xe0 offsets snapped to v in world space.
void WallFeet(MoverLifts& l, MoverStandard& m, const Vec3& v);

// The hero manager batch 0x10bbd60's joint lift, while HeroAnimMovePillTracksJoint (0x10bad20) has set the joint
// hash +0xf40: with the joint's position in actor space (row 3 of 0x2b15dc0 / 0x2b15fe0) within 0.2 of the ground
// plane, the probe and then the capsule lift go to its x, z (actor space, rate 2, b1 1, no ceiling).
void JointLift(MoverLifts& l, MoverStandard& m, const Vec3& joint);

// The actor transform the ceiling clamp reads (the manager's +0x10 actor: rows +0x00..+0x3f, scales +0x70..+0x78);
// null: the identity.
struct LiftActor {
  Mat4 m;
  Vec3 scale;
};

// 0x350daf0 from 0x350db80 to before vf40: capsule radius and push speed, then the four channels stepped toward
// their targets (0x3114020 at rate * dt) and written into the mover, the capsule clamped under recordC first when
// capsuleCeiling and recordC is valid. The deferred body size request before it (+0xe14) is not here.
void UpdateLifts(MoverLifts& l, MoverStandard& m, const LiftActor* actor, float dt);

}  // namespace msm2::mover
