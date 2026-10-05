// HeroStateMeleeAirLocal (driver, vtable 0x5449158, ClassInfo 0xb23aea0, 0x488 bytes): the air melee move a WAM attack
// pick starts with TM +0x168 0x1108c30 (HeroStateType WAMHeroStateType_Air 0xa8b625e1), a HeroStateJumpLocal with its
// own vf39 / vf40 / vf46 / vf48 / vf56 / vf57 / vf58 motion overrides. Only the no-target move is ported (the WAM move's
// target list +0x60 / +0x68 empty: driver +0x3a8 = 0, processor +0x498 handle null); a target throws in the host.
// docs/re/abilities/swing-kick.md "The air melee state".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_fall.h"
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

// What vf56 0x1245250 obtains (no target: processor +0x498 null).
struct MeleeAirVf56Calls {
  virtual bool Paused() = 0;                     // 0x342a180(actor): component 0xc219b00 +0x60 > 0
  // HeroStateJumpLocal_AirDisplacement 0x12ed990(drv, &out, &dir, mag, disp, spd, cp, dt).
  virtual Vec3 Base(const Vec3& dir, float mag) = 0;
  virtual bool ProcessorStop() = 0;              // the MeleeAir processor's +0x4e4 bit 6
  virtual bool VerticalOffset(float* dy) = 0;    // 0x1053150([cache+0x228], &dy)
  // 0xafa230(CeilingCushioner (actor component 0xae90720), &out, dt, &disp); false without the component.
  virtual bool Cushion(float dt, Vec3* disp) = 0;
};
Vec3 MeleeAirVf56(AirMotionDriver& d, MeleeAirTail& t, float mag, float dt, MeleeAirVf56Calls& c);

// vf57 0x1245be0 without a target: the heading +0x458 (the actor's row 2 while paused).
Vec3 MeleeAirVf57(const MeleeAirTail& t, bool paused, const Vec3& row2);

// vf41 0x12eb300 of a HeroStateMeleeAirLocal: `d` is the start of a 0x488-byte driver, its MeleeAirTail at +0x3a0.
// Overrides: vf40, vf46, vf48 0x1245d30 (no target: nothing), vf56, vf57, vf58 0x1245f20 (false).
struct MeleeAirMotionCalls : MeleeAirVf56Calls {
  virtual float TimeInPhase() = 0;  // State_TimeInPhase 0x3673d20(drv, 0)
};
void AirMotionMeleeAir(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       MeleeAirMotionCalls& calls);

}  // namespace msm2::state
