// HeroTransitionManager TransitionJump 0x1105420 (TM vf28, +0xe0): the jump button in the air. It picks a dodge type
// from HeroDodgeManager ([HeroPointerCache+0x168]) and, by the type's class, requests HeroStateJumpDodge (0xb2464b0,
// class hash 0xc5043bf2), HeroStateAirDodge (0xb2429f0, 0xd92af381) after the traversal dodge vf33 0x1106930 declines,
// or hands over to TransitionSplineDodge vf29 0x1105fe0 (+0xe8).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state.h"
#include "msm2/state_ground_jump.h"
#include "msm2/state_roll.h"

namespace msm2::state {

// HeroDodgeManager entry 0x10862e0(mgr, type): a HeroDodgeJumpBase (names from its reflection).
struct DodgeEntry {
  void* vtable;              // vf1 (+0x08): the class name hash
  uint8_t isEnabled;         // +0x08 zero: no dodge
  uint8_t pad09[3];
  float animStartTime;       // +0x0c
  float invulnerableTime;    // +0x10 (reflected "InvulnerabeTime")
  float knockbackImmuneTime;  // +0x14
  uint8_t noInputGoesBackward;  // +0x18 the default direction is -facing
  uint8_t waitForDodgeRecovery; // +0x19: landing holds until its recovery time
  uint8_t pad1a[6];
  uint8_t jumpConfigHeader[0x20];  // +0x20 HeroJumpMotionData field-presence words
  float jumpHeight;          // +0x40 JumpConfig +0x20
  float timeToPeak, timeToFall;  // +0x44 JumpConfig (HeroJumpMotionData +0x20) +0x24, +0x28
  float buttonThrustAccel, buttonThrustAccelGrav, buttonThrustTimeMax;
  float velocityAccelAccelMin, velocityAccelAccelMax;  // +0x58 JumpConfig +0x38, +0x3c
  float velocityAccelTimeMin, velocityAccelTimeMax;    // +0x60 JumpConfig +0x40, +0x44
  float brakingAcceleration, facingToInputTimeMin, facingToInputTimeMax;
  uint8_t pad74[4];
  uint8_t dragProfileName[0x10];  // +0x78 pointer, length, name hash
  float noInputTime;             // +0x88
  uint8_t pad8c[4];
  void* jumpConfigAllocator;     // +0x90
  float maxFallGravity;      // +0x98 >= 0: the request's jump gravity is at most |this|
  float forceEarlyTransitionStateTime;  // +0x9c
  uint8_t faceDodgeDirection;  // +0xa0
  uint8_t alignMotionJointWithTravelDirection;  // +0xa1
  uint8_t pada2[6];
  void* allocator;           // +0xa8 DDL vf9
};
static_assert(offsetof(DodgeEntry, invulnerableTime) == 0x10 && offsetof(DodgeEntry, noInputGoesBackward) == 0x18 && offsetof(DodgeEntry, timeToPeak) == 0x44 &&
              offsetof(DodgeEntry, maxFallGravity) == 0x98 && offsetof(DodgeEntry, faceDodgeDirection) == 0xa0 &&
              sizeof(DodgeEntry) == 0xb0);

// HeroDodgeJump (class hash 0xc5043bf2, 0x100 bytes).
struct DodgeJumpEntry : DodgeEntry {
  uint8_t allowSpeedModificationUsingStick;  // +0xb0
  uint8_t padb1[3];
  float translationTime;          // +0xb4 > 0: the duration
  float baseTranslationDistance;  // +0xb8 max(this, caller's minimum) / duration is the request's +0x5c
  float neutralStickSpeedPct;     // +0xbc
  float forwardStickSpeedPct;     // +0xc0
  float backwardStickSpeedPct;    // +0xc4
  float minForwardStickSpeed;     // +0xc8
  float timeForMaxStickInput;     // +0xcc
  float maxStickInputAtMinTime;   // +0xd0 (reflected "MaxStickInpuAtMinTime")
  float minAnimRate, maxAnimRate;  // +0xd4, +0xd8
  uint8_t restoreFacingOnLand;    // +0xdc
  uint8_t requireJumpAnimToFinish;  // +0xdd
  uint8_t useNorthSouthAnimFilterOnly;  // +0xde
  uint8_t paddf;
  uint8_t jumpAnimName[0x10];     // +0xe0
  uint8_t landAnimName[0x10];     // +0xf0
};
static_assert(sizeof(DodgeJumpEntry) == 0x100);

// HeroDodgeAir (class hash 0xd92af381, 0xd8 bytes).
struct DodgeAirEntry : DodgeEntry {
  uint8_t animName[0x10];  // +0xb0
  float introDuration;     // +0xc0
  float initialSpeed;      // +0xc4 the request's +0x5c
  float dragStartTime;     // +0xc8
  float startingDrag;      // +0xcc
  float endingDrag;        // +0xd0
  uint8_t padd4[4];
};
static_assert(sizeof(DodgeAirEntry) == 0xd8);

// 0xf3c9d0: the HeroDodgeManager dodge type of a jump type, 0 for none. HeroStateJump vf39 0x12de120 is this of
// the processor's +0x43c.
uint32_t DodgeTypeOfJump(uint32_t jumpType);

// The JumpDodge (0x12e10f0, type id global 0xb24652c) and AirDodge (0x12beaa0, global 0xb242a6c, +0x9a |= 1) requests:
// JumpData_Ctor 0x12dec80, size 0xa5.
struct JumpDodgeRequest {
  uint8_t jump[0x9c];  // FallData +0x00..+0x9b
  // +0x9c JumpDodge: u32 the JumpOffTarget state's +0x174, u32 +0xa0 the entity's id bits ((u16 +8 & 0x7ff) << 20 |
  // (u32 +0xc & 0xfffff)); AirDodge: the entity handle 0x34d2b10.
  uint8_t handle[8];
  uint8_t flags;  // +0xa4
};
static_assert(offsetof(JumpDodgeRequest, flags) == 0xa4 && sizeof(JumpDodgeRequest) == 0xa5);

// Fields of the hero's other objects 0x1105420 reads directly.
struct TransitionJumpWorld {
  uint8_t managerFlags;  // HeroDodgeManager +0x1d96: bit 6 (0x1087f60) takes the plain press; bit 7 clear with
  float managerF1cf4;    // +0x1cf4 > 0 (0x10882a0) refuses AirDodge without a target
  Vec3 moverPos;         // MoverStandard +0x2d4
  Vec3 moverPlatform;    // +0x304
  Vec3 moverPrev;        // +0x3c4
  float moverDt;         // +0x44c
  float moverF6e0;       // +0x6e0 AirDodge without a target needs >= 0.5 while falling
  float charge;          // HeroTraversalTracker +0x2fc
  float stickMin;        // global 0x99c181c
  uint8_t assist;        // global byte 0x99e7a04
  uint32_t frameTime;    // global 0xc10e708 (bits)
  uint32_t jumpDodgeTypeId;  // global 0xb24652c
  uint32_t airDodgeTypeId;   // global 0xb242a6c
  bool hasTracker;           // [HeroPointerCache+0x250] non-null
  uint32_t trackerJumpTypeId;  // global 0xb22e03c
};

struct SplineDodgeEnv : SwingJumpFillEnv {
  virtual int32_t DodgeType(uint8_t kind, const SwingJumpData* data, float stick, bool bit10) = 0;  // 0x1087060
  virtual bool TrackerTarget() = 0;                            // 0xf310a0(tracker)
  virtual int32_t TrackerMode() = 0;                           // 0xf30360(tracker): +0x100
  virtual bool RequestTrackerJump(const TrackerJumpRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb249ee0, &r)
};

// TM vf29 0x1105fe0(tm, kind, flags, data, entity, minTime): dodge type 0x2b (0x1087060 without bit 10), flag bit 9
// clear and a tracker target outside mode 2 request HeroState 0xb249ee0 with the type 0x2b SwingJumpData.
bool TransitionSplineDodge(const TransitionManager& tm, uint8_t kind, uint32_t flags, const SwingJumpData* data,
                           const TransitionJumpWorld& w, SplineDodgeEnv& env);

struct TransitionJumpEnv : SplineDodgeEnv {
  virtual bool PressedAlt(uint32_t button, float window) = 0;  // 0x10569d0([tm+0x60], button, window, 0.35, 0, 0)
  virtual bool Held(uint32_t button) = 0;                      // 0x1056430([tm+0x60], button, 0.1, -1, 0, 0)
  virtual bool ActionDown(uint32_t action) = 0;                // 0x1056910([tm+0x60], action, 1)
  virtual bool Pressed(uint32_t button, float window) = 0;     // 0x1056720([tm+0x60], button, window, 0, 0)
  virtual bool InputQueued() = 0;                              // 0x11382a0(tm)
  virtual const DodgeEntry& Entry(int32_t type) = 0;           // 0x10862e0
  virtual Vec3 DirectionHint() = 0;                            // 0x1087220(mgr, &out)
  virtual uint64_t VolumeHandle() = 0;                         // 0xfae210([HeroPointerCache+0x1e8], &h, &zero)
  virtual const void* Resolve(uint64_t handle) = 0;            // 0x28a8970(&h)
  virtual Vec3 EntityPos(const void* entity) = 0;              // 0x378800(entity)
  virtual int32_t TargetKind(const void* entity, const Vec3& dir) = 0;  // 0x10863e0(mgr, entity, &dir)
  virtual Vec3 DodgeDirection(const Vec3& dir) = 0;            // 0x1085810(mgr, &out, &dir)
  virtual uint32_t EntryClass(const DodgeEntry& e) = 0;        // e vf1
  // 0xf30350(tracker) -> path with +0x5f == 4: 0x29e7250(path, &p, 0x378800(actor), &t, 0, 8), 0x429df0(path, &out, t).
  virtual bool LedgeTangent(Vec3& tangent) = 0;
  virtual bool AssistMode() = 0;                               // 0x1138d30(tm)
  // 0x29bd7b0(&[0x3674340([tm+0x50])+0x1c]) when its class is HeroStateJumpOffTarget 0xb2472b0: its +0x174.
  virtual bool JumpOffTarget(uint32_t& f174) = 0;
  virtual Vec3 MoverVelocity() = 0;                            // [HeroPointerCache+0xf8] vf+0x80(&v, 1)
  virtual bool AirDodgeBlocked() = 0;                          // tm vf244 0x11319b0(0, &zero)
  virtual bool TraversalDodge(const void* entity) = 0;         // tm vf33 0x1106930
  virtual uint64_t EntityHandle(const void* entity) = 0;       // 0x34d2b10(&out, entity)
  virtual bool Request(uint32_t cls, const JumpDodgeRequest& r) = 0;  // [tm+0x50] vf+0x50(cls, &r)
  virtual bool InputHeld() = 0;                                // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                                  // 0x1056b90([tm+0x60], 0x5f911068, 0, 0, 0)
};

// 0x1105420(tm, window, dir, kind, flags, data, entity, minTime, type); type -1: the dodge manager picks it. Writes
// tm +0xb64 only.
bool TransitionJump(TransitionManager& tm, float window, const Vec3* dir, uint8_t kind, uint32_t flags,
                    const SwingJumpData* data, const void* entity, float minTime, int32_t type,
                    const TransitionJumpWorld& w, TransitionJumpEnv& env);

// HeroTransitionManager vf43 0x1108580 (TM +0x158): HeroStateJumpDodge away from a wall, requested by
// HeroStateDodgeToWall (type 0x21) and the wall crawl's grasp (0x23, request +0xa4 bit 6). The jump press and the
// wall normal's slope are skipped with `force`.
struct JumpDodgeOffWallEnv : SwingJumpFillEnv {
  virtual bool Pressed(float window) = 0;                    // 0x1056720([tm+0x60], 0xd69724b0, window, 0, 0)
  virtual const DodgeJumpEntry* DataOf(uint32_t type) = 0;   // 0x1086810([[tm+0x658]+0x168], 0x21)
  virtual bool Request(const JumpDodgeRequest& r) = 0;       // [tm+0x50] vf+0x50(0xb2464b0, &r)
  virtual bool InputHeld() = 0;                              // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                                // 0x1056b90([tm+0x60], 0xd69724b0, 0.0, 0, 0)
};
// 0x1108580(tm, &normal, type, window, force). typeId: global 0xb24652c.
bool TransitionJumpDodgeOffWall(const TransitionManager& tm, const Vec3& normal, uint32_t type, float window,
                                bool force, uint32_t typeId, JumpDodgeOffWallEnv& env);

// HeroTransitionManager vf25 0x11048d0 (TM +0xc8, "Roll"): the dodge button from the ground states, JumpLand and
// HeroStateDodgeToWall. After the parry slot (vf24) and the press (flag bit 0 forces it; flag bit 8 needs the stick),
// the combat slots vf244 / vf34 and the counter-dodge volume target 0xfaede0, it asks HeroDodgeManager 0x1087060 for
// the type: a target's jump-over (type 0x20, vf30), the spline dodge (0x2b, vf29) or, for the air types 0x24..0x26,
// TM vf28 TransitionJump (then no roll). Then (unless TM +0xb8c) it stamps TM +0xb64, takes the second volume target
// 0xfaf1c0, the spline dodge again, TM vf27 0x1105280 (the dodge button's wall), and with TM +0x7c0 bit 11 clear the
// roll (from 0x1104c85): the roll type 0x10865b0 (state_roll.h RollType, stick TM +0x760 or 0 below the stick
// minimum), its HeroDodgeGround entry 0x1086f00, the direction (the call's, else the manager's hint 0x1087220, else
// +-facing by NoInputGoesBackward; toward a type 2/3 target away from it, a type 0x16 target's side; the stick
// unless flag bit 1) through 0x1085810, and the HeroStateRoll request (0x12fb200, 0x12fbb50) to [tm+0x50] vf+0x50
// (0xb248220); the dodge button is consumed unless [tm+0x50] +0xe38. 0x1086c10's HeroDodgeConfig is read and unused.
struct TransitionRollEnv : RollTypeEnv {
  virtual bool Parry() = 0;                                      // TM vf24 +0xc0
  virtual bool Pressed(float window) = 0;                        // 0x1056720([tm+0x60], 0x5f911068, window, 0, 0)
  virtual bool InputQueued() = 0;                                // 0x11382a0(tm)
  virtual bool Tm7a0() = 0;                                      // TM vf244 +0x7a0(0, &zero)
  virtual bool Tm110() = 0;                                      // TM vf34 +0x110
  virtual uint64_t VolumeTarget(bool stick) = 0;                 // 0xfaede0([cache+0x1e8], &h, &zero, stick)
  virtual uint64_t VolumeTarget2(bool stick) = 0;                // 0xfaf1c0([cache+0x1e8], &h, &zero, stick)
  virtual const void* Resolve(uint64_t handle) = 0;              // 0x28a8970(&h)
  virtual int32_t DodgeType(float stick) = 0;                    // 0x1087060([cache+0x168], 0, 0, stick, 0)
  virtual bool JumpOver(const void* target, bool over, uint32_t flags) = 0;  // TM vf30 +0xf0(target, over, flags)
  virtual bool SplineDodge() = 0;                                // TM vf29 +0xe8(0, 0, 0, 0, -1.0)
  // TM vf28 +0xe0 TransitionJump(window, dir, 0, flags, 0, 0, -1.0, -1).
  virtual bool TransitionJump(float window, const Vec3* dir, uint32_t flags) = 0;
  virtual bool DodgeToWall(uint32_t flags) = 0;                  // TM vf27 +0xd8 0x1105280(flags)
  virtual const DodgeGroundEntry& GroundEntry(int32_t type) = 0;  // 0x1086f00([cache+0x168], type)
  virtual Vec3 DirectionHint() = 0;                              // 0x1087220([cache+0x168], &out)
  virtual Vec3 DodgeDirection(const Vec3& dir) = 0;              // 0x1085810([cache+0x168], &out, &dir)
  // 0x12fbb50's platform 0x28a8970([cache+0x100] +0x88): with one 0x3535ac0(&out, &dir, platform), else dir.
  virtual Vec3 PlatformDir(const Vec3& dir) = 0;
  virtual bool Request(const RollRequest& r) = 0;                // [tm+0x50] vf+0x50(0xb248220, &r)
  virtual bool InputHeld() = 0;                                  // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                                    // 0x1056b90([tm+0x60], 0x5f911068, 0.0, 0, 0)
};
struct TransitionRollWorld {
  uint32_t frameTime;  // global 0xc10e708 (bits)
  float stickMin;      // global 0x99c181c
  uint32_t typeId;     // global 0xb22e03c: the request's +0x00
};
// 0x11048d0(tm, window, dir, flags).
bool TransitionRoll(TransitionManager& tm, float window, const Vec3* dir, uint32_t flags, const TransitionRollWorld& w,
                    TransitionRollEnv& env);

}  // namespace msm2::state
