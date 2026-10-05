// MSM2 hero mover: MoverStandard and its ground processor MoveProcessorGroundStandard (0x150 bytes, ClassInfo
// 0xc22c670, vtable 0x534b310). Every frame the processor's vf10 0x3529830 issues a sphere sweep along the mover's
// -up, a ray on the same segment and eight side rays; vf11 0x352a330 reads last frame's results into the mover's
// ground record, from which MoverStandard vf18 0x350ec00 picks the movement mode. RE notes: docs/re/mover.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::surface {
struct Rider;
}

namespace msm2::wallcorner {
struct Record;
}

namespace msm2::mover {

// MoveProcessorGroundStandard. The request at +0x128 is engine data, only touched through MoverWorld.
struct GroundProc {
  uint8_t pad0[0x50];
  Vec3 base;            // +0x50 probe base (the mover position)
  Vec3 start;           // +0x5c last probe start
  uint8_t pad68[4];
  float hitOffset;      // +0x6c ground point = hit + up * this
  uint32_t sweep[2];    // +0x70 issued sweep handles, by slot set
  uint32_t ray[2];      // +0x78 issued down ray handles
  uint32_t side[2][8];  // +0x80 issued side ray handles
  uint64_t result[10];  // +0xc0 results of the frame: sweep, ray, 8 side rays
  Vec3 altBase;         // +0x110 base used when +0x124
  uint32_t material;    // +0x11c ground material with mover flag 0x8000000
  uint8_t f120;         // +0x120
  uint8_t f121;         // +0x121 0x35357e0(actor) != 0 at the issue
  uint8_t f122;         // +0x122 slot set toggle of 0x352b550
  uint8_t f123;         // +0x123 run 0x352b550 after the async issue
  uint8_t useAlt;       // +0x124 base = altBase, no lift to the actor
  uint8_t pad125[3];
  uint8_t req[0x20];    // +0x128 collision request; +0x13c bit 0 cleared at the issue
  int32_t path;         // +0x148 path entity id, -1 none (mover flag 0x10000000)
  uint32_t pathMaterial;  // +0x14c
};
static_assert(sizeof(GroundProc) == 0x150);

// MoverStandard +0x1ac: the ground under the mover (0x350a890 clears it). 4-byte aligned in the mover.
#pragma pack(push, 4)
struct GroundRecord {
  uint32_t value;       // +0x00 0x2bf1a00; low 24 bits a platform id when byte 3 is set
  uint32_t entity;      // +0x04 entity id from 0x2bf1720
  Vec3 point;           // +0x08 hit + up * proc +0x6c (MoverStandard +0x1b4)
  Vec3 hit;             // +0x14
  Vec3 normal;          // +0x20
  Vec3 sides[8];        // +0x2c unit normals of the side rays
  uint32_t material;    // +0x8c 0x2bf1920
  uint64_t part;        // +0x90 0x2bf1900
  uint32_t flags;       // +0x98 hit flags
  uint32_t f9c;         // +0x9c 0x2bf18c0
  uint8_t found;        // +0xa0 (MoverStandard +0x24c)
  uint8_t sweepValid;   // +0xa1
  uint8_t hasSides;     // +0xa2
  uint8_t padA3;
};
#pragma pack(pop)
static_assert(sizeof(GroundRecord) == 0xa4);

// MoverStandard +0x250 and +0x27c: two more surfaces with the ground record's leading fields.
struct SurfaceRecord {
  uint32_t value;       // +0x00
  uint32_t entity;      // +0x04
  Vec3 point;           // +0x08
  Vec3 normal;          // +0x14
  uint32_t material;    // +0x20
};
static_assert(sizeof(SurfaceRecord) == 0x24);

// The body processor's capsule, MoverStandard +0x4c. The hero's: ends 0.86 and 1.3 along up, radius 0.4, 5 rounds.
struct Capsule {
  Vec3 offset;          // +0x4c added to the position, actor space unless worldOffset
  Vec3 localLow;        // +0x58 the ends in actor space with localEnds (0x3526300 / 0x3526400)
  Vec3 localHigh;       // +0x64
  float lowHeight;      // +0x70 else the ends along up
  float highHeight;     // +0x74
  float radius;         // +0x78
  float pushSpeed;      // +0x7c
  uint32_t filter;      // +0x80 request filter (0x2bcdee0)
  uint32_t filter2;     // +0x84 request filter (0x2bce040)
  uint8_t rounds;       // +0x88 depenetration rounds and slide steps
  uint8_t worldOffset;  // +0x89
  uint8_t localEnds;    // +0x8a
  uint8_t pad8b;
};
static_assert(sizeof(Capsule) == 0x40);

// MoverStandard (0x780 bytes, vtable 0x83cb718), the fields the ground processor uses.
struct MoverStandard {
  uint8_t pad0[0x18];
  float timeScale;      // +0x18 the mover's dt is the frame's times this (0x29ba820)
  uint8_t pad1c[0x30];
  Capsule capsule;      // +0x4c
  Vec3 offset;          // +0x8c probe offset, actor space unless worldOffset
  Vec3 actorOffset;     // +0x98 second offset, actor space, when actorOffsetOn
  float radius;         // +0xa4 sweep radius
  float upOffset;       // +0xa8 second offset along up otherwise
  float length;         // +0xac probe length
  uint32_t filter;      // +0xb0 request filter (0x2bce260)
  uint32_t filter2;     // +0xb4 request filter (0x2bce040)
  uint8_t worldOffset;  // +0xb8
  uint8_t actorOffsetOn;  // +0xb9
  uint8_t padBA[2];
  Vec3 offsetBC;        // +0xbc MoverManager lift channel 3 (0x350daf0)
  float radiusC8;       // +0xc8 the body size 0x350b270 writes these four
  float upOffsetCC;     // +0xcc
  float lengthD0;       // +0xd0
  uint32_t filterD4;    // +0xd4
  uint8_t padD8[4];
  uint8_t worldBC;      // +0xdc
  uint8_t padDD[3];
  Vec3 offsetE0;        // +0xe0 MoverManager lift channel 4 (0x350daf0)
  float halfRadius;     // +0xec max(capsule radius / 2, 0) (0x350daf0)
  uint8_t padF0[4];
  float negHigh;        // +0xf4 -capsule.highHeight (0x350daf0)
  uint32_t filterF8;    // +0xf8 (0x350b270, 0x350d150)
  uint8_t padFC[4];
  uint8_t worldE0;      // +0x100
  uint8_t pad101[3];
  Vec3 up;              // +0x104
  Vec3 position;        // +0x110
  Vec3 queued;          // +0x11c queued position: the states' moves, gravity (vf22) and rider motion (vf27) add to
                        // it; with +0x154 flag 4 the ground record takes it as its point
  Vec3 groundOffset;    // +0x128 added to the ground point (vf17)
  Vec3 groundLift;      // +0x134 its up part is added to the ground point (vf17)
  Vec3 snapDelta;       // +0x140 published as the actor delta with flag 0x20000000 when within 0.002 of it
  float settleCap;      // +0x14c
  uint8_t active;       // +0x150
  uint8_t pad151[3];
  // +0x154: 4 fixed ground, 0x8000 no ray, 0x10000 long probe, 0x20000 side rays, 0x80000 snap on steep hits,
  // 0x200000 offset added to the hit, 0x8000000 proc material, 0x10000000 path lookup, 0x20000000 snap delta.
  uint32_t flags;
  // The body processor's contact (0x3523060): hit value, entity, position, normal, the summed slide push, flags,
  // the s16 at hit +0x38, material.
  uint32_t contactValue;    // +0x158
  uint32_t contactEntity;   // +0x15c
  Vec3 contact160;          // +0x160
  Vec3 contact16c;          // +0x16c
  Vec3 contact178;          // +0x178
  uint32_t contactFlags;    // +0x184
  int32_t contact188;       // +0x188
  uint32_t contactMaterial;  // +0x18c
  Vec3 bodyLow;         // +0x190 the body capsule's ends at the target (0x3526510)
  Vec3 bodyHigh;        // +0x19c
  uint8_t f1a8;         // +0x1a8 the body touched something (vf11)
  uint8_t pad1a9[3];
  GroundRecord ground;  // +0x1ac
  SurfaceRecord recordB;  // +0x250
  uint8_t pad274[4];
  uint8_t validB;       // +0x278
  uint8_t pad279[3];
  SurfaceRecord recordC;  // +0x27c
  uint32_t f2a0;        // +0x2a0
  uint32_t f2a4;        // +0x2a4
  uint8_t validC;       // +0x2a8
  uint8_t pad2a9[3];
  Vec3 target;          // +0x2ac move target
  uint8_t moveQueued;   // +0x2b8 the job's +0x150, cleared by vf14 and by vf25 with +0x77c bit 31
  uint8_t pad2b9[3];
  Vec3 move;            // +0x2bc move over moveTime
  // Frame record, written by publish 0x3513d10 except targetDelta and moveTime.
  Vec3 frameMove;       // +0x2c8 target - position
  Vec3 actorDelta;      // +0x2d4 actor position - position
  Vec3 moveNormal;      // +0x2e0 surface normal at the submit (vf25)
  Vec3 publishedUp;     // +0x2ec
  Vec3 pubSurfaceNormal;  // +0x2f8
  Vec3 velocity;        // +0x304
  Vec3 pubSides[8];     // +0x310
  Vec3 pubNormal;       // +0x370
  Vec3 pubPoint;        // +0x37c
  Vec3 pubNormalB;      // +0x388
  Vec3 pubPointB;       // +0x394
  Vec3 pubNormalC;      // +0x3a0
  Vec3 pubPointC;       // +0x3ac
  Vec3 targetDelta;     // +0x3b8 target - (ground offset + lift + fixed ground), apply move
  Vec3 pub178;          // +0x3c4
  Vec3 standNormal;     // +0x3d0 ground normal and point of the last standing frame
  Vec3 standPoint;      // +0x3dc
  Vec3 pub160;          // +0x3e8
  Vec3 pub16c;          // +0x3f4
  uint32_t pubEntity[4];    // +0x400 ground, recordB, recordC, contact
  uint32_t pubValue[4];     // +0x410
  uint32_t pubMaterial[4];  // +0x420
  uint64_t pubPart;     // +0x430
  float facingTurned;   // +0x438 the actor's turn toward the facing this frame (0x3511d80, 0x3514690)
  float pubVyLimit;     // +0x43c
  float heightGround;   // +0x440 actor above the ground point along up, 9999999 without ground
  float heightB;        // +0x444 actor y above recordB's point, 9999999 without it
  float heightC;        // +0x448 |recordC's point - target| along up, 9999999 without it
  float pubMoveTime;    // +0x44c
  float moveTime;       // +0x450
  uint32_t frameId;     // +0x454
  uint32_t pubFlags;    // +0x458
  int8_t pubMode;       // +0x45c
  uint8_t pub1a8;       // +0x45d
  uint8_t pubHasSides;  // +0x45e
  uint8_t pubFound;     // +0x45f
  uint8_t pubValidB;    // +0x460
  uint8_t pubValidC;    // +0x461
  uint8_t pubSteep;     // +0x462 ground normal . refUp below slopeCos
  uint8_t pad463;
  uint8_t saved[0x164];  // +0x464 copy of +0x158..+0x2bc from the previous frame
  Vec3 facingRates;     // +0x5c8 spring constants c1, c2 and max rate of the facing turn (0x3511d80; 0x3514e50)
  float stepA;          // +0x5d4 highest ground counted as standing
  float leaveHeight;    // +0x5d8
  float stepB;          // +0x5dc lowest ground counted as standing
  float maxSlope;       // +0x5e0 radians
  float f5e4;
  float turnC1;         // +0x5e8 spring constants of the reference up's turn (vf24)
  float turnC2;         // +0x5ec
  float turnMaxRate;    // +0x5f0
  Vec3 down;            // +0x5f4 -up of the last 0x3509be0
  Vec3 surfaceNormal;   // +0x600
  Vec3 refUp;           // +0x60c reference up
  float turnVel;        // +0x618 angular speed of the reference up's turn
  float gravity;        // +0x61c vertical acceleration of the mover's own fall (vf22)
  float vyMin;          // +0x620 lowest vertical speed of that fall
  // What the reference up turns toward (vf24): 0 and 1 the surface normal, carried along by the rider's turn (1
  // always, 0 when the surface allows it), 2 itself, 3 world up, 4 no turn.
  uint32_t upMode;      // +0x624
  // What the actor's up axis turns toward: 2 the reference up, 3 world up, 4 no turn, else the surface normal.
  uint32_t actorMode;   // +0x628
  uint8_t pad62c[8];
  uint32_t constraint;  // +0x634 handle of a component that adjusts the placed actor position (vf10), 0 for the hero
  uint8_t pad638[0x44];
  uint8_t bodyOff;      // +0x67c with +0x77c bit 29: no capsule morph (0x3513c10)
  uint8_t pad67d[3];
  Vec3 facing;          // +0x680 wanted actor forward (0x3514d60)
  Vec3 facingAxis;      // +0x68c and +0x698: the facing turn's side choice (0x3511d80)
  float facingAxisMin;
  float facingSpeed;    // +0x69c angular speed of the facing turn
  Vec3 smoothTarget;    // +0x6a0 target with its height above the ground eased out
  Vec3 smoothPrev;      // +0x6ac
  Vec3 smoothDelta;     // +0x6b8
  Vec3 normals[2];      // +0x6c4 ground normals of the last two frames
  float contactTime;    // +0x6dc > 0 time on the ground, < 0 time off it
  float heightAbove;    // +0x6e0
  float unstandableTime;  // +0x6e4
  float slopeScale;     // +0x6e8 length ratio of the standing move bent onto the ground (0x3511140), else 1
  float slopeCached;    // +0x6ec maxSlope the cosine was taken of
  float slopeCos;       // +0x6f0
  float settleRate;     // +0x6f4 rate the height above the ground eases out at
  float speedLo;        // +0x6f8 settleRate ramps over the speed off the fixed ground in [speedLo, speedHi]
  float speedHi;        // +0x6fc
  float rateLo;         // +0x700
  float rateHi;         // +0x704
  float rateTop;        // +0x708
  float heights[2];     // +0x70c heights of the target above the ground of the last two frames
  int8_t heightIndex;   // +0x714
  int8_t normalIndex;   // +0x715
  int8_t mode;          // +0x716 0 standing, 1 unstandable contact, 2 airborne
  int8_t skipMaterial;  // +0x717 ground material that is never standing, -1 none
  float vyLimit;        // +0x718
  Quat turn;            // +0x71c the reference up's turn this frame
  Quat yawTurn;         // +0x72c its part about world up
  float f73c;           // +0x73c 0x3511840 runs when nonzero; 0 for the hero
  uint32_t rider;       // +0x740 MovingSurfaceRider handle
  uint8_t riding;       // +0x744 the rider's Update result (vf25)
  uint8_t f745;
  uint8_t pad746;
  uint8_t pubKeep;      // +0x747 bits 0..3: the teleport keeps +0x45f, +0x460, +0x45d, +0x461
  uint8_t pad748[0x2c];
  uint32_t follower;    // +0x774 handle of a component told the placed position (vf11), 0 for the hero
  uint8_t pad778[4];
  // +0x77c: 0xc0 no rollback and no easing, 0x2000 vertical speed check, 0x20000 ease only down to the ground,
  // 0x40000 airborne ease onto the ground point, 0x80000 settle speed at least 10, 0x400000 no standing,
  // 0x4000000 no easing this frame (cleared), 0x10000000 ease up from below the ground.
  uint32_t flags2;
};
static_assert(sizeof(MoverStandard) == 0x780 && offsetof(MoverStandard, ground) == 0x1ac &&
              offsetof(MoverStandard, target) == 0x2ac && offsetof(MoverStandard, moveTime) == 0x450 &&
              offsetof(MoverStandard, maxSlope) == 0x5e0 && offsetof(MoverStandard, contactTime) == 0x6dc &&
              offsetof(MoverStandard, mode) == 0x716 && offsetof(MoverStandard, flags2) == 0x77c &&
              offsetof(MoverStandard, saved) == 0x464 && offsetof(MoverStandard, smoothTarget) == 0x6a0 &&
              offsetof(MoverStandard, f745) == 0x745 && offsetof(MoverStandard, settleCap) == 0x14c &&
              offsetof(MoverStandard, contactMaterial) == 0x18c && offsetof(MoverStandard, recordC) == 0x27c &&
              offsetof(MoverStandard, pubSides) == 0x310 && offsetof(MoverStandard, pubPart) == 0x430 &&
              offsetof(MoverStandard, pubSteep) == 0x462 && offsetof(MoverStandard, turnC1) == 0x5e8 &&
              offsetof(MoverStandard, turnVel) == 0x618 && offsetof(MoverStandard, actorMode) == 0x628 &&
              offsetof(MoverStandard, constraint) == 0x634 && offsetof(MoverStandard, turn) == 0x71c &&
              offsetof(MoverStandard, yawTurn) == 0x72c && offsetof(MoverStandard, timeScale) == 0x18 &&
              offsetof(MoverStandard, capsule) == 0x4c &&
              offsetof(MoverStandard, offset) == 0x8c && offsetof(MoverStandard, bodyOff) == 0x67c &&
              offsetof(MoverStandard, facingTurned) == 0x438 && offsetof(MoverStandard, facingRates) == 0x5c8 &&
              offsetof(MoverStandard, down) == 0x5f4 && offsetof(MoverStandard, facing) == 0x680 &&
              offsetof(MoverStandard, facingSpeed) == 0x69c && offsetof(MoverStandard, pubKeep) == 0x747);

struct MoverWorld {
  virtual Mat4 ActorXform() = 0;         // 0x3967b0(proc +0x10)
  virtual MoverStandard* Mover() = 0;    // 0x3522da0(proc); null without a mover
  virtual bool ActorFlag() = 0;          // 0x35357e0(actor) != 0
  // 0x2bce260(req, filter, 1), 0x2bd72c0(req), 0x2bd6cd0(req, 0x3522d10(proc)), 0x2bd6bc0(req, actor).
  virtual void RequestSetup(uint8_t* req, uint32_t filter) = 0;
  // 0x2bce040(req, filter2, 1), proc vf14 (+0x70)(req).
  virtual void RequestFinish(uint8_t* req, uint32_t filter2) = 0;
  virtual bool Paused() = 0;  // .data 0xc10e6f0
  // Immediate queries 0x2c00950 (sphere sweep) / 0x2c00720 (ray) on [0x9f57530].
  virtual uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint64_t Ray(const Vec3& from, const Vec3& to) = 0;
  virtual void Filter(uint64_t result) = 0;  // proc vf12 (+0x60)
  // Coll_IssueSweep 0x2c00900 / Coll_IssueRay 0x2c006d0: handles of results read next frame.
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint32_t IssueRay(const Vec3& from, const Vec3& to) = 0;
  // 0x352b550(proc, req, &start, &end, &side, &mover +0x4c, set): the other slot set's probes.
  virtual void IssueSet(const Vec3& start, const Vec3& end, const Vec3& side, bool set) = 0;

  virtual bool Ready(uint32_t handle) = 0;         // 0x2beead0(&handle)
  virtual uint64_t Result(uint32_t& handle) = 0;   // Coll_GetResult 0x2beea10: 0 without a hit; handle = 0xffff
  // Hits of a result (0x2bf18b0 count; by index: 0x2bf1880 flags, 0x2bf1a40 position, 0x2bf1960 normal,
  // 0x2bf1920 material, 0x2bf18c0, 0x2bf1a00 value; 0x2bf1900(result, &out, 0)).
  virtual int HitCount(uint64_t r) = 0;
  virtual uint32_t HitFlags(uint64_t r, int i) = 0;
  virtual Vec3 HitPos(uint64_t r, int i) = 0;
  virtual Vec3 HitNormal(uint64_t r, int i) = 0;
  virtual int32_t HitMaterial(uint64_t r, int i) = 0;
  virtual uint32_t Hit9c(uint64_t r, int i) = 0;
  virtual uint32_t HitValue(uint64_t r, int i) = 0;
  virtual uint64_t HitPart(uint64_t r) = 0;
  // 0x2bf1720(r, i): entity; ((+0x8 & 0x7ff) << 20) | (+0xc & 0xfffff), 0 without one.
  virtual uint32_t HitEntity(uint64_t r, int i) = 0;
  virtual void SetHitPos(uint64_t r, int i, const Vec3& p) = 0;     // 0x2bf1f90
  virtual void SetHitNormal(uint64_t r, int i, const Vec3& n) = 0;  // 0x2bf1f60
  virtual void SetHitFlags(uint64_t r, int i, uint32_t f) = 0;      // 0x2bf1f40
  // 0x29bd7b0(proc +0x68) != 0, then component +0x24c = [[0x9fb1b20] +0x20][index].
  virtual bool MaterialComponent() = 0;
  virtual void SetMaterialEntry(int index) = 0;
  // [actor]: row 1 at +0x10 and scale at +0x74; false without the object.
  virtual bool ActorBody(Vec3* row1, float* scale) = 0;
  // Path entity 0x2ade4c0(id): its type (+3) and +0x34; false without one. 0x2ade0a0 releases it.
  virtual bool PathEntity(int16_t id, uint8_t* type, uint32_t* value) = 0;
  virtual void PathRelease() = 0;
  // Platform 0x2cf5d60(&value, value & 0xffffff), then 0x2ade2a0(platform, part, &point, &normal) and the kind
  // 0x2adf3c0 of what it found (its id at +0, +0x30). False without a platform or a find.
  virtual bool Platform(uint32_t id) = 0;
  virtual bool PlatformFind(uint64_t part, const Vec3& point, const Vec3& normal, uint8_t* kind, int16_t* id,
                            uint32_t* value) = 0;

  // Material mask of a request 0x2bcdee0(req, filter) after the mover's +0x760 processor (0x29bd7b0) vf14
  // (+0x70)(req), when there is one: the u16 at req +0x6. 0x2bd6b90 destroys the request.
  virtual uint16_t GroundMask(uint32_t filter) = 0;
  virtual float Dt() = 0;  // 0x29ba820(mover)
  // Messages 0x2a3eea0(0xbb51c20, hash, *0x29ba730(mover, &h), &h, 1, 0, 0, 0, 0, 0.0f, 0.0f, 0, 0) with the actor
  // transform (0x3967b0) set on them by 0x2ffd8d0(msg +0x48, xf, 1): leaving the ground 0xcba7688f; landing
  // 0x16df9b41, which also gets the ground material at +0x138 and 0x200 in +0x8 and +0x18.
  virtual void LeftGround() = 0;
  virtual void Landed(uint32_t material) = 0;
  virtual Vec3 ActorPosition() = 0;  // 0x378800(mover +0x10)
  virtual Vec3 Velocity() = 0;       // 0x3534250 of the +0x740 component (0x29bd7b0); zero without one
  virtual uint32_t FrameId() = 0;    // .data 0xc10e6f4
  // The +0x740 component (0x29bd7b0) and its surface (0x29bd7b0 of component +0x8c), when the surface's byte +0x21b
  // is set or `any`: the component's turn this frame 0x35342e0 = QuatMul(+0x70, +0x54). False otherwise.
  virtual bool RiderTurn(bool any, Quat* q) = 0;
  // 0x2cf6900([[mover +0x10]], rows): the actor entity's rotation (rows scaled by its +0x70 scale), when it exists.
  virtual void SetActorRotation(const Mat3& r) = 0;
  // vf25's rider step: the +0x740 rider (0x29bd7b0) updated (0x3534930) with the last job's contact (point +0x110,
  // ground entity +0x1b0 when +0x24d, grounded +0x5e4 < +0x6dc, near +0x460 && +0x444 < 0, part +0x248); false
  // without a rider, without +0x24d and an attach, or when Update is false.
  virtual bool RiderStep() = 0;
  virtual const surface::Rider* Rider() = 0;  // 0x29bd7b0(&mover +0x740), null without one
};

// MoveProcessorBodyStandard (ClassInfo 0xc22bf80), the fields its vf10 / vf16 / vf11 / vf13 use.
struct BodyProc {
  uint8_t pad0[0x50];
  uint32_t castHandle;  // +0x50 async capsule cast (vf16)
  uint8_t pad54[4];
  uint64_t castResult;  // +0x58 sync capsule cast (vf16)
  Vec3 move;            // +0x60 target - start
  Vec3 start;           // +0x6c
  Vec3 target;          // +0x78
  Vec3 offset;          // +0x84 the capsule offset (mover +0x4c)
  uint32_t steps;       // +0x90 slide steps this frame
  uint8_t pending;      // +0x94 a move to collect (vf13)
  uint8_t worldOffset;  // +0x95 mover +0x89
  uint8_t hasOffset;    // +0x96 offset nonzero
  uint8_t pad97;
  uint32_t reuseHandle;  // +0x98 an async cast vf16 takes over when its low end ran from near reuseFrom to near
  Vec3 reuseFrom;        // +0x9c reuseTo (0.15 radius)
  Vec3 reuseTo;          // +0xa8
  uint8_t reuse;         // +0xb4
  uint8_t padb5[0xb];
  int32_t reused;        // +0xc0 casts taken over
  Vec3 delta;            // +0xc4 position change by the capsule morph
};
static_assert(offsetof(BodyProc, move) == 0x60 && offsetof(BodyProc, steps) == 0x90 &&
              offsetof(BodyProc, reuseHandle) == 0x98 && offsetof(BodyProc, reused) == 0xc0 &&
              offsetof(BodyProc, delta) == 0xc4 && sizeof(BodyProc) == 0xd0);

// MoveProcessorBodyWallCrawl (vtable 0x5484968): the standard body whose slide takes the closest hit (vf15 0x15311a0,
// no sort: vf12 0x1531240) of a capsule cast with a crawl shape when there is one; vf10 0x1530b40, vf11 0x1530b70,
// vf14 0x1531170, vf16 0x1530cd0.
struct BodyCrawl : BodyProc {
  // Capsule shapes {low, high, radius, offset along the actor's forward}, picked by 0x15315b0: +0x170 bit 2
  // shapes[4], bit 1 shapes[3], else 0x14541f0(actor) shapes[0], else up across world up (0x144eba0) shapes[1],
  // else shapes[2].
  float shapes[5][4];       // +0xd0
  float from[4];            // +0x120 the shape the blend starts at
  float blend[4];           // +0x130 0x15314d0: from + (picked - from) * (1 - clamp(2 timer)), with timer != 0
  uint32_t crawlHandle[2];  // +0x140 async crawl casts: the picked shape, the blended one
  uint64_t crawlResult[2];  // +0x148 sync crawl casts
  uint64_t cache;           // +0x158 HeroPointerCache (its +0x298 WallCornerHunter)
  float timer;              // +0x160 while above 0 the slide takes the blended cast
  float savedHigh;          // +0x164 the capsule's highHeight, lowHeight and radius at the async issue
  float savedLow;           // +0x168
  float savedRadius;        // +0x16c
  uint32_t crawlFlags;      // +0x170 bit 0 the pull toward corners (vf10), bits 1 and 2 the shape
  uint8_t pad174[4];
};
static_assert(sizeof(BodyCrawl) == 0x178);

// The body processor's +0xb8 component: the capsule of the last frame, written by vf13.
struct BodyHistory {
  uint8_t pad0[0x48];
  Vec3 last;            // +0x48 the start after the last slide step (vf11)
  Vec3 prev;            // +0x54 the one before
  Vec3 up;              // +0x60
  Vec3 offset;          // +0x6c
  Vec3 high;            // +0x78 0x3526400 end, relative to the position
  Vec3 low;             // +0x84 0x3526300 end
  float radius;         // +0x90
  uint8_t worldOffset;  // +0x94
  uint8_t pad95[3];
  uint8_t frozen;       // +0x98 no capsule morph
};
static_assert(offsetof(BodyHistory, last) == 0x48 && offsetof(BodyHistory, up) == 0x60 &&
              offsetof(BodyHistory, frozen) == 0x98);

struct BodyWorld {
  virtual Mat4 ActorXform() = 0;         // 0x3967b0(proc +0x10)
  virtual MoverStandard* Mover() = 0;    // 0x3522da0(proc)
  virtual BodyHistory* History() = 0;    // 0x29bd7b0(proc +0xb8)
  virtual bool MoverIsStandard() = 0;    // ClassInfo_IsA(mover vf9, MoverStandard 0xc22b320)
  // 0x2bcdee0(req, filter), 0x2bd6cd0(req, 0x3522d10(proc)), 0x2bd6bc0(req, actor), req +0x14 &= ~1,
  // 0x2bce040(req, filter2, 1); then proc vf14 (+0x70)(req), empty for the standard body (0x152ebc0).
  virtual void BodyRequest(uint32_t filter, uint32_t filter2) = 0;
  virtual void BodyRequestEnd() = 0;     // 0x2bd6b90(req)
  // The crawl's vf14 0x1531170: the request's u16 +6 (0xffff taken as 0) | 0x200, then 0x2bce250(req, 0x40).
  virtual void CrawlMask() = 0;
  // The crawl's own request around the standard one: 0x2bcdee0(req, filter), 0x2bd6cd0(req, 0x2be4170(actor)),
  // 0x2bd6bc0(req, actor), req +0x14 &= ~1; ended by BodyRequestEnd.
  virtual void CrawlRequest(uint32_t filter) = 0;
  // Capsule cast 0x2c008f0 and its async form 0x2c00890 (a handle) on [0x9f57530], profiling label 0x5484a10
  // ("MoveProcessorBodyWallCrawl::Submit..."); the filter is the request's (CrawlMask).
  virtual uint64_t CrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) = 0;
  virtual uint32_t IssueCrawlCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) = 0;
  virtual bool ActorQuery() = 0;  // 0x14541f0(actor)
  // The WallCornerHunter [[proc +0x158] +0x298]: record i (0xf58b20) and its +0x2350 angle limit in degrees.
  virtual const wallcorner::Record& CornerRecord(int i) = 0;
  virtual float CornerMaxAngle() = 0;
  virtual float FrameDt() = 0;  // the double at .data 0xc10e6e8
  // Sphere overlap 0x2c006c0 and capsule cast 0x2c00830(a, b, radius, move) on [0x9f57530]; 0 without a hit.
  virtual uint64_t Overlap(const Vec3& p, float radius) = 0;
  virtual uint64_t CapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) = 0;
  // Hits of a result (0x2bf18b0 count; by index 0x2bf1a80 fraction, 0x2bf1a40 position, 0x2bf1960 normal, 0x2bf1880
  // flags, 0x2bf1a00 value, 0x2bf18c0 the s16 at +0x38, 0x2bf1920 material, 0x2bf1720 entity id, 0 without one).
  virtual int HitCount(uint64_t r) = 0;
  virtual float HitFraction(uint64_t r, int i) = 0;
  virtual Vec3 HitPos(uint64_t r, int i) = 0;
  virtual Vec3 HitNormal(uint64_t r, int i) = 0;
  virtual uint32_t HitFlags(uint64_t r, int i) = 0;
  virtual uint32_t HitValue(uint64_t r, int i) = 0;
  virtual int32_t Hit38(uint64_t r, int i) = 0;
  virtual int32_t HitMaterial(uint64_t r, int i) = 0;
  virtual uint32_t HitEntity(uint64_t r, int i) = 0;
  virtual void MoveClosestFirst(uint64_t r) = 0;  // proc vf12 0x3522ba0 -> 0x2bf1b90: lowest fraction to index 0
  // 0x3523060 with a hit entity: the entity's 0xc225640 component velocity at the point (component flag 0x80) and its
  // 0xbae9a10 component pushed (0x2a0aad0) by the mover's velocity (mover vf16).
  virtual void PushEntity(uint64_t r, int i) = 0;
  // [actor]: forward row +0x20 and scale +0x78; false without the object.
  virtual bool ActorForward(Vec3* row, float* scale) = 0;
  virtual bool Paused() = 0;                   // .data 0xc10e6f0
  // Immediate ray 0x2c00720, sphere sweep 0x2c00950; async capsule cast 0x2c007d0 and sphere sweep 0x2c00900
  // (handles).
  virtual uint64_t Ray(const Vec3& from, const Vec3& to) = 0;
  virtual uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint32_t IssueCapsuleCast(const Vec3& a, const Vec3& b, float radius, const Vec3& move) = 0;
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual bool Ready(uint32_t handle) = 0;     // 0x2beead0(&handle)
  virtual bool Valid(uint32_t handle) = 0;     // 0x2beeac0(&handle)
  virtual uint64_t Result(uint32_t& handle) = 0;  // Coll_GetResult 0x2beea10; handle = 0xffff
  // 0x2bff6f0([0x9f57530], &handle): the async cast's result, 0 without hits; handle = 0xffff.
  virtual uint64_t AsyncResult(uint32_t& handle) = 0;
  // The mover's +0x770 CVCResolver (0x29bd7b0) and its vf10 0x351e160(start, target, info): true when another
  // character pushes the capsule (0x351f140). info: the capsule, the published surface normal (+0x2f8), the capsule
  // offset (zero with +0x77c 0x10000, else rotated by the actor unless +0x89), +0x154 & 0xe0 == 0.
  virtual bool Resolver() = 0;
  virtual bool Resolve(const Vec3& start, const Vec3& target, const Vec3& normal, const Vec3& offset, bool free) = 0;
};

// MoveProcessorBodyStandard vf10 0x35235b0: start = position, target = queued position, the capsule offset; the
// capsule morph 0x3526940 when +0x154 & 0x2000003 == 0x2000000 without bit 26 and without 0x3513c10; bit 26
// cleared; then vf16. The morph: last frame's capsule (history) at the current position is turned into this
// frame's: when its shape changed, both new ends are pushed out of overlaps (up to `rounds`) and the push moves the
// old capsule; when the up changed, its centre sphere is pushed out and its ends turned onto the new up; then a
// capsule cast carries it to the new ends. The position (start and mover +0x110) becomes its low end less the low
// end's offset.
void BodyBegin(BodyProc& b, bool async, BodyWorld& w);
// vf16 0x3524b30(proc, mover +0x4c, mover +0x4c, async): the cast of the capsule from start to target. Nothing with
// +0x154 bit 20 and target == start. With +0x154 & 3 == 0 the target is first bent: with bit 18, a move over 1e-4
// that does not run onto the published side hit of its octant (bit 17 and +0x45e; the octant comes from the angle to
// the actor's forward) loses its part into a steeper face (maxSlope) a ray at the target +-0.35 up finds; with the
// ground and record C published (+0x45f, +0x461) the rise between their planes caps the move. Then a cast from the
// start ends along low end target - start (the actor's forward * 0.001 when shorter than 0.01): the async cast of
// last frame when both low ends are within 0.15 radius of it, else a capsule cast (sync into +0x58, async into
// +0x50), or a sphere sweep of the low end with +0x154 bit 9.
void BodyIssue(BodyProc& b, bool async, BodyWorld& w);
// vf11 0x3523740(proc, dt): one slide step on the cast (the async result when ready, else +0x58). Without a hit (or
// with +0x154 & 3, or bit 22 and a hit facing against up) the move is done. Otherwise the capsule advances to the
// contact less a skin (0.003, 0.002 with +0x154 & 0xe0), or, already touching, is pushed out by the skin; the rest
// of the move slides along the hit normal (a move over 0.05 at more than 0.4 to up, or bit 4) or its horizontal
// part (over 0.05); a slide back against the move stops; +0x7c * dt pushes away from the hit across up. The contact
// goes to mover +0x158 (0x3523060). After `rounds` steps, when stopped, or when the CVCResolver has a push, the
// move ends at the new start; else the next cast is issued (vf16, sync) and it returns true. The capsule ends at the
// target go to mover +0x190 (0x3526510).
bool BodySlide(BodyProc& b, float dt, BodyWorld& w);
// vf13 0x3524970(proc, dt): with a move pending, slide steps while vf11 says so (counted in +0x90); the target and
// the contact point move by the ground offset unless +0x154 bit 8 (0x3522fa0); the capsule is saved in the history.
void BodyCollect(BodyProc& b, float dt, BodyWorld& w);
// A new body processor: MoveProcessorBodyStandard vf0 0x35234d0 (start = the actor position, both cast handles 0xffff,
// the rest 0) creates its history, whose vf0 0x3523400 sets last = prev = the actor position, up (0, 1, 0),
// no ends, radius 0 and frozen, so the first frame has no capsule morph.
void BodyInit(BodyProc& b, BodyWorld& w);
// vf13's last step: the capsule (up, the body's offset, both ends, radius, worldOffset) saved in the history, frozen
// cleared.
void BodySave(const BodyProc& b, BodyWorld& w);
// 0x3526510: the capsule ends at the mover's target into mover +0x190 / +0x19c (both the low end with +0x154 bit 9).
void BodyTargetEnds(const BodyProc& b, BodyWorld& w);

// The crawl's vf10 0x1530b40: with +0x170 bit 0, +0x154 & 3 == 0 and a queued move over 0.001 on an axis, the queued
// position is pulled back from each valid corner record (0x15317d0) on the far side (not sameSide) whose angle is
// over the hunter's limit, so that it stays within 0.75 * 0.9 / cos(22.5 deg) of the corner point; then the
// standard vf10 with the crawl's vf16.
void BodyBegin(BodyCrawl& b, bool async, BodyWorld& w);
// The crawl's vf16 0x1530cd0: the capsule saved (async) or restored from +0x164; in its own request (CrawlRequest,
// CrawlMask) a crawl cast of the picked shape (0x15315b0) and, while it differs, of the blended one (0x15314d0),
// placed at the low end plus offset * the actor's forward and run along target - start; then the standard vf16.
void BodyIssue(BodyCrawl& b, bool async, BodyWorld& w);
// The crawl's vf11 0x1530b70: the crawl cast (the blended one while the timer runs; none clears the timer) with a
// hit replaces the standard cast, and the capsule's ends move out by its radius as it takes the shape's; the
// standard vf11 slides on the closest hit, then the capsule is restored from +0x164.
bool BodySlide(BodyCrawl& b, float dt, BodyWorld& w);
void BodyCollect(BodyCrawl& b, float dt, BodyWorld& w);

// vf10 0x3529830(proc, async).
void GroundIssue(GroundProc& p, bool async, MoverWorld& w);
// vf13 0x35296e0: with a move queued (mover +0x150), the probe base becomes the target less the ground offset and
// the up part of the lift, and the probes are issued (vf10, async).
void GroundAim(GroundProc& p, MoverWorld& w);
// vf11 0x352a330 with vf16 0x3528cf0 (record fill) and vf17 0x3528f10 (ground point adjust).
void GroundCollect(GroundProc& p, MoverWorld& w);
// 0x350a890: the ground record emptied (material and +0x9c -1).
void RecordClear(GroundRecord& rec);

// MoverStandard vf18 0x350ec00: 0 standing, 1 unstandable contact, 2 airborne.
int MovementMode(MoverStandard& m, MoverWorld& w);
// MoverStandard vf26 0x350ff60: mode, contact time, height above the ground and the eased target.
void GroundState(MoverStandard& m, MoverWorld& w);
// MoverStandard 0x3515440 (apply move, after vf26): the actor position of the frame. The smoothed target when
// vf19 0x350f070 (not airborne, no +0x77c 0xc0); else the ground point when +0x77c bit 17 and the target is below it
// along refUp, or bit 28 and the frame crossed it along up; else the target.
Vec3 Placement(const MoverStandard& m);
// MoverStandard vf24 0x350f4c0 (apply move, after the placement): the reference up turns toward its goal (upMode)
// on an angle spring, snapping within 2 deg/s * dt, and the turn goes to +0x71c (+0x72c its yaw); then the actor's
// up axis is set to its goal (actorMode), keeping its forward. Nothing with +0x77c 0x1000.
void Orient(MoverStandard& m, MoverWorld& w);

// MoverStandard vf25 0x350fb60 (MoveSubmit, before the job), with a move queued (+0x150; aborts without): target =
// position with +0x77c bit 24, the rider step, up +0x104 = refUp unless +0x77c bit 2 (cleared), published up, move
// time, +0x2e0 / +0x2f8 = surface normal, move = queued - position, vf22 (with +0x77c 0x30: vyLimit = 0; without,
// off the ground the vertical speed falls by +0x61c to +0x620 and the queued position moves by its mean times dt
// along the surface normal, or in mode 1 down the slope at least 5 m/s unless +0x77c bit 21), then 0x3511140: while
// standing, the move bent onto the averaged ground normals (+0x77c bit 20) and the
// queued position lifted along up by 35 % of the move's rise off the published ground plane, at most 0.15 (+0x14c).
// Not here: 0x3511840 (aborts when it would run: +0x73c nonzero) and the +0x770 CVCResolver (MSM2 characters).
void Submit(MoverStandard& m, MoverWorld& w);
// MoverBase vf14 0x3509060 (MoveSubmit's update 0x3515f60, after vf25 and vf27, before the body processor's vf10):
// the contact record +0x158 (0x350a820: +0x188 and the material -1, the rest and +0x1a8 0), the ground record
// (0x350a890), recordC (0x350a860: material and +0x2a4 -1, +0x2a0 and validC 0) and +0x2b8 cleared.
void ClearRecords(MoverStandard& m);
// MoverStandard vf27 0x3510e30 (after vf25): ground offset and lift cleared, +0x154 bit 8 cleared; when riding
// (+0x744) without +0x77c bit 9: the rider's follow displacement is added to the queued position and becomes the
// lift (with +0x77c bit 10 instead: +0x154 bit 8 set), and its rest displacement becomes the ground offset.
void RiderMotion(MoverStandard& m, MoverWorld& w);
// MoverStandard vf23 0x350f490: vyLimit = 0 unless off the ground (contact time < 0) without +0x77c bits 0x30.
void EndMove(MoverStandard& m);
// 0x3513d10: the frame record the states, hunters and camera read.
void Publish(MoverStandard& m, MoverWorld& w);

// The states' calls into the mover.
// 0x3509be0(mover + 0x5f4, &up): +0x5f4 = -up, surface normal and refUp = up.
void SetUp(MoverStandard& m, const Vec3& up);
// 0x3514d60: facing +0x680 = Normalize(f), unless f is not finite or within 0.001 of zero in every component.
void SetFacing(MoverStandard& m, const Vec3& f);
// 0x3509a00: queued position = p (the position when p is not finite), +0x150 = p is finite.
void QueueMove(MoverStandard& m, const Vec3& p);
// 0x3511d80(m, force), unless +0x77c bit 1, or bit 11 without force: the actor's forward turned to the facing within
// the plane of its up axis (refUp when the two are within 0.999), at once with +0x77c bit 0 or within 0.005 rad
// (+0x69c and +0x438 = 0); otherwise by the spring 0x3113380 on the signed angle (at most 3.11) with +0x5c8 scaled by
// min(+0x18, 1), +0x69c its speed and +0x438 the turn. The rider's turn (+0x744) aborts: no hosted state reaches it.
void FacingTurn(MoverStandard& m, bool force, MoverWorld& w);
// MoverStandard_Move 0x35145b0(m, &disp, &facing, turn, snap), unless +0x77c bit 31: turn sets +0x77c bit 0, the
// facing, position = actor position, snap: +0x140 = disp with +0x154 0x20000000, the facing turn, and the queued
// position actor + disp.
void Move(MoverStandard& m, const Vec3& disp, const Vec3& facing, bool turn, bool snap, MoverWorld& w);
// 0x35137d0: the rider's platform turn this frame, its yaw (0x3534300) unless upMode is 0 or 1 and RiderTurn gives
// the whole turn; identity without a rider.
Quat RiderRotation(const MoverStandard& m, MoverWorld& w);
// 0x35144f0(m, &facing, turn), unless +0x77c bit 31: turn sets +0x77c bit 0, the facing, position = actor position,
// the facing turn and the actor position queued (Move without a displacement).
void Face(MoverStandard& m, const Vec3& facing, bool turn, MoverWorld& w);
// 0x3514aa0(m): Face on the mover's own facing (+0x680) without the turn bit.
void Hold(MoverStandard& m, MoverWorld& w);
// 0x3514690(m, &disp, &rot), unless +0x77c bit 31: the actor's rotation = rot's rows normalized (times the rider's
// turn 0x35137d0 when riding without +0x77c 0x200), +0x77c bit 1, +0x438 the angle from the old facing to rot's
// forward and +0x69c that over dt (0 within 1e-4 s), facing = rot's forward, position = actor position, queued
// position actor + disp.
void MovePose(MoverStandard& m, const Vec3& disp, const Mat3& rot, MoverWorld& w);
// 0x35130e0(m, &to, &actor, t): nothing queued, position, queued position, target and eased target at to's position,
// the target delta and +0x3c4 cleared, frame move and actor delta to - actor positions (0 when t < 1e-4), +0x44c t (dt
// when t < 1e-4), the published found bytes cleared unless +0x747 keeps them, not riding, +0x6ac to's position and
// +0x6b8 0, facing to's forward, +0x745 = 1. Returns the new actor matrix: to with its rows normalized (0x4dfa40).
Mat4 Teleport(MoverStandard& m, const Mat4& to, const Mat4& actor, float t, float dt);

// 0x145a970(&out, actor, &r, ceiling): the dodges' floor clamp of a displacement r (TraversalDodge vf60 0x13888e0,
// AirDodge vf60 0x12bf730). The floor is the published ground point's y (+0x45f) and, with `ceiling`, recordB's y
// (+0x460) less min(ceilMargin (.data 0x99e81d0), 1). An actor at or above the floor whose move would end below it
// stops on it (+0x77c bit 7 off, bit 28 on); otherwise bit 28 goes off and bit 7 on above the floor, or off with a
// downward move held at 0 below it (on with an upward one).
Vec3 FloorClamp(MoverStandard& m, float actorY, const Vec3& r, bool ceiling, float ceilMargin);

}  // namespace msm2::mover
