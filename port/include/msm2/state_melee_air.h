// HeroStateMeleeAirLocal (driver, vtable 0x5449158, ClassInfo 0xb23aea0, 0x488 bytes): the air melee move a WAM attack
// pick starts with TM +0x168 0x1108c30 (HeroStateType WAMHeroStateType_Air 0xa8b625e1), a HeroStateJumpLocal with its
// own vf39 / vf40 / vf46 / vf48 / vf56 / vf57 / vf58 motion overrides. With targets (the WAM move's list +0x60 / +0x68) the processor
// holds a SyncedAnimManagerGame (+0x498) and the motion is the manager's.
// docs/re/abilities/swing-kick.md "The air melee state".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_fall.h"
#include "msm2/state_fall_enter.h"
#include "msm2/transition_window.h"

namespace msm2::state {

// 0x1465a30's record (0x24 bytes): a speed along dir that changes by accel per second, at most dist away, as 0x1466b20
// integrates it.
struct MeleeAirMotion {
  Vec3 dir;     // +0x00 0x55a600 of the input vector
  float speed;  // +0x0c its length (0 when the record is empty)
  float accel;  // +0x10 -|in +0x14|, lowered so the travel stays within dist (0 when empty)
  float dist;   // +0x14 |in +0x10|
  Vec3 disp;    // +0x18 this frame's travel (0x1466b20)
};
static_assert(sizeof(MeleeAirMotion) == 0x24 && offsetof(MeleeAirMotion, disp) == 0x18);

// 0x1465a30's input.
struct MeleeAirMotionIn {
  Vec3 v;        // +0x00
  float time;    // +0x0c
  float dist;    // +0x10
  float accel;   // +0x14
  float maxEnd;  // +0x18 speed at the end, < 0: none
};

// The driver after its HeroStateJumpLocal record (+0x3a0).
struct MeleeAirTail {
  int32_t targets[2];        // +0x3a0 the move's targets (at most 2)
  int32_t targetCount;       // +0x3a8
  uint32_t target;           // +0x3ac targets[0]
  uint8_t targetSpace[0x28];  // +0x3b0 0xafae80 / 0xafa600 on the target
  uint32_t subLocation;      // +0x3d8 request +0xa4
  uint32_t move;             // +0x3dc request +0x9c: the WAM move handle
  TransitionWindow window;   // +0x3e0 0x1456490 over the move's clip (vf39)
  MeleeAirMotion vert;       // +0x410 vertical speed record (vf39 0x1459e40)
  MeleeAirMotion horiz;      // +0x434 horizontal speed record (vf39 0x1459c50)
  Vec3 heading;              // +0x458 request +0xa8 or the actor's row 2 (vf57's facing)
  Vec3 targetTravel;         // +0x464 travel toward the target so far
  float vyOffset;            // +0x470 vertical speed vf56 adds to vy (1e30 until the first vf56)
  float clipEnd;             // +0x474 the clip's 0x737a70ab (else 0x5c8c0ec0) range, >= 0
  float f478;                // +0x478 window start[3] (or the clip's 0x34d4f71d)
  float controlTime;         // +0x47c no air control before this time in phase (vf46)
  uint8_t flags;             // +0x480 bit 0 kick target reached, 2 target motion, 3, 4 keep momentum, 5 records set
  uint8_t pad481[7];
};
static_assert(sizeof(MeleeAirTail) == 0x488 - 0x3a0 && offsetof(MeleeAirTail, move) == 0x3dc - 0x3a0 &&
              offsetof(MeleeAirTail, window) == 0x3e0 - 0x3a0 && offsetof(MeleeAirTail, vert) == 0x410 - 0x3a0 &&
              offsetof(MeleeAirTail, horiz) == 0x434 - 0x3a0 && offsetof(MeleeAirTail, heading) == 0x458 - 0x3a0 &&
              offsetof(MeleeAirTail, vyOffset) == 0x470 - 0x3a0 && offsetof(MeleeAirTail, flags) == 0x480 - 0x3a0);

// The move's WAMHeroStateType_Air ([[move+0x90]+0x258], 0x70 bytes; defaults vf11 0x1961430).
struct MeleeAirStateType {
  uint8_t pad0[0x28];
  float maxSnapXZ;              // +0x28 MaxAirSnapDistanceXZ (7)
  float maxSnapY;               // +0x2c MaxAirSnapDistanceY (3.5)
  uint8_t rateScaleToSpeed;     // +0x30 RateScaleToMatchIncomingSpeed
  uint8_t isJumpToAir;          // +0x31 IsJumpToAir
  uint8_t keepMomentum;         // +0x32 KeepMomentumWithNoTarget (true)
  uint8_t pad33;
  float maxInitialSpeed;        // +0x34 MaxInitialSpeedWithNoTarget (-1)
  float maxResidualSpeed;       // +0x38 MaxResidualSpeedAtImpact (-1)
  float maxResidualDistance;    // +0x3c MaxResidualDistanceAtImpact (-1)
  uint8_t f40, f41;             // +0x40, +0x41
  uint8_t pad42[0x70 - 0x42];
};
static_assert(sizeof(MeleeAirStateType) == 0x70 && offsetof(MeleeAirStateType, keepMomentum) == 0x32 &&
              offsetof(MeleeAirStateType, maxResidualDistance) == 0x3c);

// 0x1465a30(rec, in).
void MeleeAirMotionInit(MeleeAirMotion& r, const MeleeAirMotionIn& in);
// 0x1466b20(rec, dt): speed += accel * dt (not below 0), disp = the trapezoid travel along dir.
void MeleeAirMotionStep(MeleeAirMotion& r, float dt);
// 0x1459c50(rec, actor, &v, time, dist, maxEnd): the horizontal record of v's xz, accel -8 (time 0.35, dist 2 when
// they are negative).
void MeleeAirHorizontalInit(MeleeAirMotion& r, const Vec3& v, float time, float dist, float maxEnd);
// 0x1459e40(rec, actor, &v, time, lift, maxEnd): the vertical record of v.y, accel -10; dist 1 rising, else
// RangeMap(|v.y|, 3, 10, 0.5, 2.5) at most the height above the ground (MoverStandard +0x6e0) less lift (1.5 when
// negative).
void MeleeAirVerticalInit(MeleeAirMotion& r, const Vec3& v, float time, float lift, float maxEnd, float height);
// 0x1466550(x, a, b, c, d): c + (d - c) * clamp((x - a) / (b - a), 0, 1); |b - a| <= 0.0001: 0, 0.5 at x == a, 1.
float RangeMap(float x, float a, float b, float c, float d);

// What vf39 0x1244e60 obtains beyond JumpLocal_LoadEntityConfig.
struct MeleeAirVf39Calls {
  virtual void LoadEntityConfig() = 0;           // HeroStateJumpLocal_LoadEntityConfig 0x12eac20
  virtual float ClipRange(uint32_t key) = 0;     // EntityConfig_Float 0x3256e90 over the layer-0 clip (0 to 1e30)
  virtual void FillWindow(TransitionWindow& w) = 0;  // 0x1456490(actor, &w, clip, &cfg)
  virtual int32_t VerticalMode() = 0;            // [cache+0x228] +0x7c
  virtual void PickerWindow(const TransitionWindow& w) = 0;  // 0xfcabf0([cache+0x208], &w, 0)
  virtual float TimeTo(float t) = 0;             // 0x3b68e0(actor, -1.0, t): seconds of clip until time t
  virtual const MeleeAirStateType* StateType() = 0;  // 0xfbe2c0(+0x3dc) then 0x1246220: null without an Air type
  virtual float Height() = 0;                    // MoverStandard (actor component 0xc22b320) +0x6e0
};
// vf39 0x1244e60(drv): on the first call (+0x360 clear) the base config load, then the clip's ranges, the window,
// the speed records from the request velocity +0x180 (cleared) and the air control start.
void MeleeAirVf39(AirMotionDriver& d, MeleeAirTail& t, uint8_t cfgLoaded, float& f268, float& f294,
                  MeleeAirVf39Calls& c);

// vf40 0x12451a0(drv, dt): with the records set (+0x480 bit 5) +0x18c = the horizontal speed along its dir, then both
// records step; else the base vf40 (HeroStateJumpLocal_DecayExtraVel 0x12eb0e0).
bool MeleeAirVf40(AirMotionDriver& d, MeleeAirTail& t, float dt);

// vf46 0x1245220(drv): air control once the time in phase reaches +0x47c and the base's air time / +0x284 gate.
bool MeleeAirVf46(const AirMotionDriver& d, const MeleeAirTail& t, float timeInPhase, float airTime,
                  float controlTime);

// 0x12462d0(drv, &out, &disp, dt): the frame's travel pushed toward where the TargetSpaceChecker wants the hero. It is `disp` unless the move
// (0xfbe2c0(+0x3dc)) has action +0x1f2 clear, the manager is there with the hero not yet aligned (0x36a1040), the target (+0x3ac) resolves and
// the hero has a TargetSpaceChecker (component 0xae97840). With the checker's entry of the target (0xb582f0(c, target, -1): +0x10 under 1.5,
// |+0x18| under 0.1, direction +0x14 / +0x1c), the manager's mode +0xbb8 2 and its 0x36a0f10 false: the hero's sync locator (0x36a0c00)
// turned to face against the entry's direction, from the target, less the hero's place and `disp`, flat; at most 2.5 m/s of it is added.
// Then 0xb59070(c, target, 2, -1).
// The manager is the processor's SyncedAnimManagerGame (0x29bd7b0(processor +0x498); the handle of no MeleeAir processor is not asked: null).
struct MeleeAirManagerCalls {
  virtual bool Manager() = 0;           // the manager is there
  virtual bool MoveSpaced() = 0;        // 0xfbe2c0(+0x3dc) non-null with [move+0x90] +0x1f2 clear
  virtual bool Aligned() = 0;           // 0x36a1040(manager, *0x29ba730(drv))
  virtual bool Target(Vec3* pos) = 0;   // 0x28a8970(+0x3ac) non-null; *pos = 0x378800(it)
  virtual bool Checker() = 0;           // the hero's TargetSpaceChecker
  virtual const uint8_t* SpaceEntry() = 0;  // 0xb582f0(checker, +0x3ac, -1)
  virtual bool ManagerF10() = 0;        // 0x36a0f10(manager, hero): the hero participant's instance time inside its record's +0x48 .. +0x54
  virtual int32_t ManagerMode() = 0;    // manager +0xbb8
  virtual Vec3 Locator() = 0;           // 0x36a0c00(manager, &m, hero, 0): the translation row
  virtual Vec3 HeroPosition() = 0;      // 0x29ba760(drv)
  // 0x28a8970(+0x3ac) non-null; *pos = 0x378800(it), then 0x2afa310(+0x3b0, pos): the target's location (+0x3b0) when it has one.
  virtual bool TargetLocation(Vec3* pos) = 0;
  virtual void SpaceMark() = 0;         // 0xb59070(checker, +0x3ac, 2, -1)
  // 0x369f210(manager, hero, &disp, &face, 0), face going in as the actor's row 2: the hero's travel; *face when asked.
  virtual Vec3 ManagerMotion(Vec3* face) = 0;
  virtual float ManagerRate() = 0;      // 0x36a0970(manager, hero, 0)
  // 0x369e370(manager, hero) with +0x341 bit 4: *t = its +0x4c; false without the record or the bit.
  virtual bool ParticipantTime(float* t) = 0;
  virtual float LayerTime() = 0;        // 0x28cc750([cache+0x50], 0)
  virtual float TimeBetween(float from, float to) = 0;  // 0x3b68e0(actor, from, to)
  virtual const MeleeAirStateType* SnapType() = 0;      // 0xfbe2c0(+0x3dc) then 0x1246220: null without a move or an Air type
};
Vec3 MeleeAirSpace(const Vec3& disp, float dt, MeleeAirManagerCalls& c);

// What vf56 0x1245250 obtains beside the manager.
struct MeleeAirVf56Calls {
  virtual bool Paused() = 0;                     // 0x342a180(actor): component 0xc219b00 +0x60 > 0
  // HeroStateJumpLocal_AirDisplacement 0x12ed990(drv, &out, &dir, mag, disp, spd, cp, dt).
  virtual Vec3 Base(const Vec3& dir, float mag) = 0;
  virtual bool ProcessorStop() = 0;              // the MeleeAir processor's +0x4e4 bit 6
  virtual bool VerticalOffset(float* dy) = 0;    // 0x1053150([cache+0x228], &dy)
  // 0xafa230(CeilingCushioner (actor component 0xae90720), &out, dt, &disp); false without the component.
  virtual bool Cushion(float dt, Vec3* disp) = 0;
};
// vf56 0x1245250(drv, &out, &dir, mag, disp, spd, cp, dt): the frame's travel. Paused: zero. Else the two speed records' travel plus
// - +0x480 bit 2 (a synced damage application) with a manager: the manager's motion, scaled toward its rate (0x36a0970) over the 0.134 s after
//   the hero participant's +0x4c (0.266 s before it: 1), through MeleeAirSpace;
// - +0x480 bits 0 and 3 clear, a manager, the hero not aligned: the manager's motion kept within MaxAirSnapDistanceXZ / Y of the move's
//   start (the travel so far +0x464; reaching a limit clears bit 3), through MeleeAirSpace;
// - +0x480 bit 0 without bit 3, a manager: the manager's motion as it is;
// - else the base displacement (zero and no gravity with the processor's stop bit), [cache+0x228]'s vertical offset and the cushioner.
// Without bit 2 and with one target that resolves the travel toward it stops 0.25 m short (all of it when nearer).
Vec3 MeleeAirVf56(AirMotionDriver& d, MeleeAirTail& t, float mag, float dt, MeleeAirVf56Calls& c, MeleeAirManagerCalls& m);

// vf57 0x1245be0: the facing. Paused: the actor's row 2; with a manager its motion's facing (0x369f210 with row 2 going in); else the
// heading +0x458.
Vec3 MeleeAirVf57(const MeleeAirTail& t, bool paused, const Vec3& row2, MeleeAirManagerCalls& m);

// 0x1246ca0(drv, force): the heading +0x458, the facing +0x144 and the stick direction +0x150 become the flat direction from the hero to
// the target's location (unnormalized when it is zero). Run by OnEnter (force) and after every HeroStateJumpLocal_Update (0x1246c80 /
// the batch 0x1246190, no force). Without force it acts while +0x480 bit 3 is clear and, with a manager, the hero is not aligned
// (0x36a1040); without a manager, until the time in phase passes +0x474. Nothing without a target that resolves.
void MeleeAirFaceTarget(AirMotionDriver& d, MeleeAirTail& t, bool force, float timeInPhase, MeleeAirManagerCalls& m);

// 0x1246980(drv, target): the move's hit arrived. The driver's two subscriptions (0x29b9ef0 in OnEnter) call it: 0x12468c0 on a
// damage answer (message 0xc26b838) whose custom data 0xf74cf9d6 is this move (+0x3dc), with the message's +0x1e0; 0x1246890 on an
// attack answer (message 0xba86f28) whose +0x13c is this move and whose kind +0x138 is not 3 or 4, with its +0x2c. (0x12468c0 then
// calls 0xfdc360 on the target for an action named 0xabd9f777 with custom data 0x74356337 = 2: not ported.)
// The first time (+0x480 bit 0 clear): [cache+0x228]'s 0x10533b0, the clip's HeroAirAssistTimeScaleStartEvent time (when >= 0: the
// slow motion channel 2, 0x10b9400) and bit 0. Then, for the move's own target (or any target when it has none) that resolves: unless
// the action's +0x451 is set the extra velocity +0x180 and both speed records are cleared; a Bot target is locked (0xf272a0).
struct MeleeAirHitCalls {
  virtual void VerticalHit(uint32_t move, uint32_t target, uint32_t f1c) = 0;  // 0x10533b0([cache+0x228], move, target, drv +0x1c, 0)
  virtual float ClipValue(uint32_t key) = 0;      // 0x3256ed0(actor, key, 0)
  virtual void SlowMotion(float t) = 0;           // 0x10b9400([cache+0x178], 2, t)
  virtual uint64_t Resolve(uint32_t handle) = 0;  // 0x28a8970(&handle)
  virtual bool MoveKeepsSpeed() = 0;              // 0xfbe2c0(+0x3dc) non-null with [move+0x90] +0x451 set
  // The actor's Bot component (0xad6ec60), when it has one: 0xf272a0([cache+0x1a8], actor, 0x10000, -1.0, -1.0, 4).
  virtual void LockBot(uint64_t actor) = 0;
};
void MeleeAirOnHit(AirMotionDriver& d, MeleeAirTail& t, uint32_t f1c, uint32_t target, MeleeAirHitCalls& c);

// vf48 0x1245d30(drv, _, &out): *out = 1 with a manager, untouched without.
inline void MeleeAirVf48(MeleeAirManagerCalls& m, uint8_t* out) {
  if (m.Manager()) *out = 1;
}

// vf41 0x12eb300 of a HeroStateMeleeAirLocal: `d` is the start of a 0x488-byte driver, its MeleeAirTail at +0x3a0.
// Overrides: vf40, vf46, vf48, vf56, vf57, vf58 0x1245f20 (false).
struct MeleeAirMotionCalls : MeleeAirManagerCalls {
  virtual float TimeInPhase() = 0;               // State_TimeInPhase 0x3673d20(drv, 0)
  virtual bool Paused() = 0;                     // as MeleeAirVf56Calls
  virtual bool ProcessorStop() = 0;
  virtual bool VerticalOffset(float* dy) = 0;
  virtual bool Cushion(float dt, Vec3* disp) = 0;
};
void AirMotionMeleeAir(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       MeleeAirMotionCalls& calls);

// HeroStateMeleeAir transition data: 0x1243f30 on JumpData_Ctor 0x12dec80 (type id global 0xb23ae1c, size 0xbb).
struct MeleeAirData {
  uint8_t jump[0x9c];     // FallData +0x00..+0x9b
  uint32_t move;          // +0x9c the query's move handle
  uint32_t fa0;           // +0xa0 query +0x80
  uint32_t subLocation;   // +0xa4 the target's sub-location (0 without a target)
  Vec3 dir;               // +0xa8 the move's direction
  uint8_t targetHit;      // +0xb4 0xfb55c0(target) (0 without)
  uint8_t rateScale;      // +0xb5 HeroStateType +0x30: velocity cleared
  uint8_t fb6;            // +0xb6
  uint8_t stance[4];      // +0xb7 0xfb9650([cache+0x1f0]), unaligned
  uint8_t padbb[5];
};
static_assert(sizeof(MeleeAirData) == 0xc0 && offsetof(MeleeAirData, move) == 0x9c &&
              offsetof(MeleeAirData, dir) == 0xa8 && offsetof(MeleeAirData, stance) == 0xb7);

// The WAM move (0xfbe2c0 of the query's handle) as 0x1108c30 reads it.
struct MeleeAirMove {
  Vec3 dir;       // +0x14 (filled from the stick or the facing when zero)
  uint32_t fd0;   // +0xd0 bit 10: blocked by TM +0x7c4 bit 22; bit 15: TM +0x7c8 bit 2 gates instead of +0x7c0 bit 3
  uint8_t f1b8;   // +0x1b8 bit 1: no gate
};

// The HeroTransitionManager words 0x1108c30 reads.
struct MeleeAirTm {
  uint32_t f7c0, f7c4, f7c8;
  Vec3 facing;     // +0x700
  Vec3 stick;      // +0x760
  float stickMag;  // +0x7d4
};

struct MeleeAirRequestCalls {
  virtual bool Busy() = 0;                 // 0xf1f570([cache+0x2d8]) non-null
  virtual uint32_t Stance() = 0;           // 0xfb9650([cache+0x1f0])
  virtual const float* KeepConfig() = 0;   // 0x107ddc0([cache+0x80]) +0x780: gravity, jump gravity, fall speed cap
  virtual bool Request(const MeleeAirData& d) = 0;  // [tm+0x50] vf+0x50(0xb23ada0, &d)
};

// HTM +0x168 0x1108c30 for a move whose HeroStateType is WAMHeroStateType_Air and that has no target (query +0x14 < 1),
// through TransitionMelee (msm2/melee_transition.h) with the move, HeroStateType and TM words given. query: the
// 0x90-byte attack buffer; frame: 0xc10e708 (-> TM +0xb60); f128: [cache+0x1f0] +0x128. The GTA host's ComboAir1
// windup uses it; TransitionMelee is the whole function.
bool MeleeAirRequest(MeleeAirMove& m, const MeleeAirStateType& hst, const uint32_t* query, const MeleeAirTm& tm,
                     const AirMotionMover& mover, uint32_t frame, uint32_t typeId, uint32_t* tmB60, uint32_t* f128,
                     MeleeAirRequestCalls& c);

// HeroStateMeleeAirLocal OnEnter 0x12444a0 before its HeroStateJumpLocal_OnEnter: the move, its targets (at most two of the move's
// +0x60, count +0x68) and sub-location, the heading (data +0xa8 unless zero, else the actor's row 2), the flags (bits 6, 7 kept; bit 4
// KeepMomentumWithNoTarget without a first target), 1e30 times, the window, and the cleared records; with one target its location
// (+0x3b0), else no sub-location. hst: the move's WAMHeroStateType_Air or null; row2: the actor transform's row 2 (.data 0xa019980 +0x20
// without one).
struct MeleeAirEnterPreCalls {
  // 0x28a8970(&target): when it resolves, 0x2afa600(space, its transform, subLocation, "") with a sub-location, else
  // 0x2afae80(space, its transform, identity 0xa019980, 0).
  virtual void TargetSpace(uint8_t* space, uint32_t target, uint32_t subLocation) = 0;
};
void MeleeAirEnterPre(MeleeAirTail& t, const MeleeAirData& d, const MeleeAirStateType* hst, const Vec3& row2, const int32_t* targets,
                      int32_t targetCount, MeleeAirEnterPreCalls& c);
// Its tail after HeroStateJumpLocal_OnEnter: bit 2 when the move's damage application (+0x138 with move +0x1b8 bit 2,
// else [move+0x90]+0x268; its +0x28) is a WAMDamageApplicationType_Synced (0x65f62a4b) and data +0xb6 is clear.
void MeleeAirEnterPost(MeleeAirTail& t, bool syncedDamage, const MeleeAirData& d);

}  // namespace msm2::state
