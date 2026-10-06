// Traversal state machine around swinging: swing start (TransitionSwing), swing exit priorities
// (HeroStateSwingLocal::CheckTransitions), release (ComputeRelease -> TransitionSwingJump).
// Structs use the in-memory layout of MSM2 v1.131.0.0 so recorded dumps load directly; only the fields the
// port reads or writes are named. RVAs and meanings: docs/re/swing-state-machine.md, docs/re/swing-release.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2 {
struct SwingAutoBreakParams;  // msm2/swing_layout.h
}

namespace msm2::state {

// ---- engine objects ---------------------------------------------------------------------------------

// Actor clock fields (Component+0x10 -> actor). 0x28a5340: t = (gameTime - base) * scale + offset.
struct ActorClock {  // actor+0x90
  float scale;       // +0x90
  uint8_t pad94[4];
  double base;       // +0x98
  double offset;     // +0xa0
};
static_assert(sizeof(ActorClock) == 0x18);

// 0x28a5340 ActorTime(actor).
double ActorTime(const ActorClock& c, double gameTime);
// 0x3673d70 State::TimeInState: (float)(ActorTime - state+0xe0).
float TimeInState(const ActorClock& c, double gameTime, double enterTime);

// MoverStandard (cache+0xf8), fields read by vf16 0x350f0e0 GetVelocity and the swing landing check.
struct MoverStandard {
  uint8_t pad0[0x1b8];
  float groundY;  // +0x1b8 the swing landing check requires groundY > hero y - 0.2
  uint8_t pad1bc[0x2d4 - 0x1bc];
  Vec3 pos;       // +0x2d4
  Vec3 normal;    // +0x2e0 ground normal
  Vec3 up;        // +0x2ec
  uint8_t pad2f8[0x304 - 0x2f8];
  Vec3 platDisp;  // +0x304 platform displacement this frame
  uint8_t pad310[0x3c4 - 0x310];
  Vec3 prevPos;   // +0x3c4
  uint8_t pad3d0[0x440 - 0x3d0];
  float groundDist;  // +0x440 height above the ground (TransitionSwing height gate uses |groundDist|)
  uint8_t pad444[0x44c - 0x444];
  float dt;       // +0x44c
  uint8_t pad450[0x6dc - 0x450];
  float landProbe;  // +0x6dc the swing landing check requires > 0.01
};
static_assert(offsetof(MoverStandard, groundY) == 0x1b8 && offsetof(MoverStandard, platDisp) == 0x304 &&
              offsetof(MoverStandard, prevPos) == 0x3c4 && offsetof(MoverStandard, dt) == 0x44c &&
              offsetof(MoverStandard, landProbe) == 0x6dc && sizeof(MoverStandard) == 0x6e0);

// 0x350f0e0 MoverStandard::GetVelocity(excludePlatform).
Vec3 MoverVelocity(const MoverStandard& m, bool excludePlatform);

// 0x1137960(mover +0x2bc, &v, 0, 1): MoverVelocity without the platform, less its component along the ground normal.
Vec3 MoverPlanarVelocity(const MoverStandard& m);
// 0x1137ac0(mover +0x2bc, &v, 0, 1): MoverVelocity without the platform along the mover's up (+0x2ec), v.up / up.up
// (0 when |up.up| <= 1e-15).
Vec3 MoverUpVelocity(const MoverStandard& m);

// TransitionData_InitBase 0x3674cd0 into the first 0x23 bytes (+0x1d..+0x20 left as they are).
inline void TransitionDataInitBase(uint8_t* b) {
  for (int i = 0; i < 0x1d; i++) b[i] = 0;
  b[4] = 0x23;
  b[0x21] = b[0x22] = 0;
}

// ---- config ------------------------------------------------------------------------------------------

// SwingReleaseParamSet (reflection, 0x30).
struct SwingReleaseParamSet {
  uint8_t hdr[8];
  float ExitAngle, FullAngleWidth;        // +0x08
  float SwingSpeedMin, SwingSpeedMax;     // +0x10
  float JumpBoostMin, JumpBoostMax, JumpBoostCap;  // +0x18
  float VertFloorRelease, VertFloorJump;  // +0x24
  uint8_t pad2c[4];
};
static_assert(sizeof(SwingReleaseParamSet) == 0x30 && offsetof(SwingReleaseParamSet, VertFloorJump) == 0x28);

// SwingReleaseGravityPoint (reflection, 0x28).
struct SwingReleaseGravityPoint {
  uint8_t hdr[8];
  float ExitAngle, SpeedSlow, SpeedFast;             // +0x08
  float ReleaseGravitySlow, ReleaseGravityFast;      // +0x14
  float JumpGravitySlow, JumpGravityFast;            // +0x1c
  uint8_t pad24[4];
};
static_assert(sizeof(SwingReleaseGravityPoint) == 0x28 && offsetof(SwingReleaseGravityPoint, JumpGravityFast) == 0x20);

// HeroTraversalTracker +0x578 SwingReleaseParameters (0x180).
struct SwingReleaseParameters {
  uint8_t hdr[0x10];
  float ReleaseBoostXZ, ReleaseBoostAltMin, JumpBoostXZ;  // trk+0x588
  float JumpBoostPitchLowMin, JumpBoostPitchLowMax;       // trk+0x594
  float JumpBoostPitchHighMin, JumpBoostPitchHighMax;     // trk+0x59c
  uint8_t pad2c[0x38 - 0x2c];
  SwingReleaseParamSet ParamsFall, ParamsLow, ParamsMid, ParamsHigh;  // trk+0x5b0, 0x5e0, 0x610, 0x640
  uint8_t padf8[0x100 - 0xf8];
  SwingReleaseGravityPoint LowData, MidData, HighData;  // trk+0x678, 0x6a0, 0x6c8
  float JumpLockoutTime;                                // trk+0x6f0
  uint8_t pad17c[4];
};
static_assert(sizeof(SwingReleaseParameters) == 0x180 && offsetof(SwingReleaseParameters, ParamsFall) == 0x38 &&
              offsetof(SwingReleaseParameters, LowData) == 0x100 &&
              offsetof(SwingReleaseParameters, JumpLockoutTime) == 0x178);
inline constexpr uint32_t kTrackerReleaseParams = 0x578;  // offset in HeroTraversalTracker

// SwingJumpRedirectZone (reflection, 0x20).
struct SwingJumpRedirectZone {
  uint8_t hdr[8];
  float LineAngleStart, LineAngleEnd;  // +0x08
  float ExitAngleStart, ExitAngleEnd;  // +0x10
  float ExitBias;                      // +0x18
  uint8_t pad1c[4];
};
static_assert(sizeof(SwingJumpRedirectZone) == 0x20);

// HeroSwingConfig (0x107dd00 GetHeroSwingConfig), fields read by ComputeRelease.
struct HeroSwingConfig {
  uint8_t pad0[0x128];
  float ReleaseAngleLowStart, ReleaseAngleLowFinal;  // +0x128
  float ReleaseAngleHighStart, ReleaseAngleHighFinal;  // +0x130
  float JumpFromFallHorzDamp, JumpFromFallHorzMin;   // +0x138
  uint8_t pad140[0xbb0 - 0x140];
  float RedirectSpeedSlow, RedirectSpeedFast, RedirectSpeedBias;  // +0xbb0
  uint8_t padbbc[4];
  int64_t RedirectZonesSlow;  // +0xbc0 array reference (0x3098730: absolute, or self-relative when negative)
  uint32_t RedirectZonesSlowCount;
  uint8_t padbcc[4];
  int64_t RedirectZonesFast;  // +0xbd0
  uint32_t RedirectZonesFastCount;
  uint8_t padbdc[4];
};
static_assert(offsetof(HeroSwingConfig, JumpFromFallHorzMin) == 0x13c && offsetof(HeroSwingConfig, RedirectZonesSlow) == 0xbc0 &&
              offsetof(HeroSwingConfig, RedirectZonesFastCount) == 0xbd8 && sizeof(HeroSwingConfig) == 0xbe0);

// ---- HeroStateSwingLocal (driver, 0x730) ------------------------------------------------------------

struct SwingLocal {
  uint8_t pad0[0xe0];
  double enterTime;  // +0xe0 State: actor time at OnEnter
  uint8_t stateFlags;  // +0xe8 State: bit 2 set by State::OnEnter 0x3673ab0
  uint8_t stateE9;     // +0xe9 State: TransitionData +0x21
  uint8_t padea[0xf0 - 0xea];
  uint64_t msgUpdate;  // +0xf0 message type 'HeroStateSwingUpdate' (0x3505f00)
  uint64_t msgAction;  // +0xf8 message type 'HeroStateSwingAction'
  uint8_t driverF100;  // +0x100 StateDriverBase::OnEnter: TransitionData +0x21
  uint8_t pad101[0x108 - 0x101];
  float messageTime; // +0x108 StateDriver: game time of the last update message (-1 = none)
  uint8_t pad10c[0x3b8 - 0x10c];
  uint64_t autobreak;    // +0x3b8 SwingAutoBreakParams* (trk+0x548)
  float floorClearance;  // +0x3c0
  uint8_t pad3c4[0x3c8 - 0x3c4];
  uint64_t f3c8;     // +0x3c8 volume containing the hero (0x1007ee0), 0 = none
  float apexCap;     // +0x3d0 world height the release apex may not exceed (1e30 = none)
  uint8_t pad3d4[0x404 - 0x3d4];
  Vec3 f404;         // +0x404 Swing_ArcAngles second input
  uint8_t pad410[0x454 - 0x410];
  Vec3 stickDir;     // +0x454 world stick direction
  float stickMag;    // +0x460 stick magnitude
  float stickAngle;  // +0x464 stick angle (rad)
  float inputFilter;    // +0x468
  float inputStrength;  // +0x46c signed input strength (< 0 pull back)
  float inputHold;      // +0x470
  float assistScale;    // +0x474 game setting 0x5b
  float f478;           // +0x478 trk+0x400
  uint8_t pad47c[0x480 - 0x47c];
  float engageStart;    // +0x480 engage blend ramp start (s)
  float engageEnd;      // +0x484 engage blend ramp end (s)
  float engage;         // +0x488 engage blend 0..1
  uint32_t attachHandle;  // +0x48c handle of the object the line is attached to (0 = world)
  float attachM[16];      // +0x490 attach object transform rows (x, y, z, translation), 0x1339720
  float attachT[9];       // +0x4d0 its 3x3 transpose
  float attachSpeed;  // +0x4f4 speed of the attach point
  Vec3 localP;       // +0x4f8 attach point in the attach object's space (TransitionData +0x2c)
  Vec3 localA;       // +0x504 attach point in the attach object's space (Swing_ArcAngles input)
  Vec3 f510;         // +0x510 attachM * localP
  Vec3 worldB;       // +0x51c attachM * localB, written by Update
  Vec3 localB;       // +0x528
  Vec3 pivot;        // +0x534 locked pivot for pole swing
  uint8_t f540;      // +0x540 upswing reached
  uint8_t pad541[0x544 - 0x541];
  float releaseMinTime;  // +0x544 time in state before a release is taken
  float boostTarget;     // +0x548 SwingMotionSpeedParams.SpeedBoostTarget
  float boostAccel;      // +0x54c SpeedBoostAccel
  float boostAccelCur;   // +0x550
  float boostAccelRate;  // +0x554 SpeedBoostAccelAccel
  uint8_t boostActive;   // +0x558
  uint8_t pad559[0x55c - 0x559];
  Vec3 f55c;         // +0x55c rotated by the platform yaw in Update
  float f568;        // +0x568 wall-proximity turn scale
  Vec3 floorPoint;   // +0x56c
  uint8_t floorValid;  // +0x578
  uint8_t pad579[0x57c - 0x579];
  float f57c;        // +0x57c
  float floorHeight;   // +0x580
  float floorSink;     // +0x584
  float floorLiftVel;  // +0x588
  float floorPush;     // +0x58c
  float lineLen;       // +0x590 |attachM * localP - position| at OnEnter
  float floorDown;     // +0x594
  Vec3 vel;          // +0x598 swing velocity
  Vec3 f5a4;         // +0x5a4 rotated by the platform yaw
  float f5b0;        // +0x5b0 OnEnter: velocity x
  float landVy;      // +0x5b4 vertical speed blended into the landing prediction
  float f5b8;        // +0x5b8 OnEnter: velocity z
  Vec3 arcDir;       // +0x5bc arc-tangent direction
  Vec3 f5c8;         // +0x5c8 rotated by the platform yaw
  Vec3 f5d4;         // +0x5d4 rotated by the platform yaw
  float f5e0, f5e4;  // +0x5e0 tangent-steer angular velocity, timer
  float f5e8, f5ec;  // +0x5e8 turn angular velocity, turn ramp
  float f5f0, f5f4;  // +0x5f0
  float f5f8;        // +0x5f8 entry blend of mover velocity
  float f5fc, f600;  // +0x5fc pivot shift weight, pivot timer
  float releaseHorzBonus;  // +0x604 added to 1 in the release XZ boost limit
  float f608;              // +0x608 3 * horizontal speed cap
  float releaseBlendOut;   // +0x60c
  float releaseBlendIn;    // +0x610
  float enterDt;           // +0x614 driver dt at OnEnter (0x29ba820)
  float releaseAngle;      // +0x618 degrees, positive = moving up
  uint8_t releaseAuto;     // +0x61c the release was a jump (CheckTransitions r12)
  uint8_t releaseHigh;     // +0x61d set when the release used ParamsHigh
  uint8_t releaseAlt;      // +0x61e picks SwingJump flags 0x2200 instead of 0x2000
  uint8_t tmBit8;          // +0x61f TM +0x7d0 bit 8 at OnEnter
  uint8_t lineCut;         // +0x620 the line was cut (forces release)
  uint8_t pad621[3];
  float releaseGravity;    // +0x624
  Vec3 releaseVel;         // +0x628
  float f634, f638;        // +0x634 facing offset input, camera turn factor
  float f63c, f640;        // +0x63c arc rate, previous rate
  uint8_t pad644[0x648 - 0x644];
  float f648;              // +0x648
  float f64c, f650, f654, f658;  // +0x64c arc, previous arc, tilt, first tilt
  Vec3 f65c;               // +0x65c pole swing: horizontal velocity direction
  Vec3 f668;               // +0x668
  uint8_t f674;            // +0x674 TransitionData flag 0x200 (port-swing: pole swing active)
  uint8_t f675;            // +0x675 loop completed
  uint8_t pad676[2];
  Vec3 f678;               // +0x678 rotated by the platform yaw
  float f684;              // +0x684 stick reference angle
  float f688;              // +0x688 stick-change metric (degrees)
  float f68c, f690, f694;  // +0x68c steer enable ramp, flick amount, delay
  int32_t mode;            // +0x698 0 downswing, 1 upswing, 2 loop, 3 past apex
  float f69c, f6a0;        // +0x69c mode-3 timer, pull-back damping
  uint8_t facingMode;      // +0x6a4 StateValue: 2..3: straight-down release, 3: no wall run, 4: flag in SwingJump data
  uint8_t pad6a5[0x6b0 - 0x6a5];
  uint8_t f6b0;            // +0x6b0 StateValue
  uint8_t pad6b1[0x6bc - 0x6b1];
  float f6bc;              // +0x6bc
  Mat4 enterXform;         // +0x6c0 actor transform at OnEnter
  uint32_t f700, f704, f708;  // +0x700
  uint32_t f70c;           // +0x70c component (ClassInfo 0xb2621c0) +0x1c
  float windowEnd;         // +0x710 arc angle that ends the buffered-jump window
  float windowTime;        // +0x714 time left in the buffered-jump window
  uint8_t heldRelease;     // +0x718 buffered jump: release without the trigger (see CheckTransitions)
  uint8_t forceAfter;      // +0x719 jump event within 0.05 s, or the buffered jump became due
  uint8_t pad71a[0x71c - 0x71a];
  float apexBonus;         // +0x71c extra apex height (no cap), scaled by Ramp(angle, 0, 30)
  float f720;              // +0x720 upswing gravity scale
  uint8_t f724;            // +0x724 cleared by Update
  uint8_t f725[4];         // +0x725 first sub-step flag, impact event sent, ...
  uint8_t f729;            // +0x729
  uint8_t f72a;            // +0x72a hero far below ground under A
  uint8_t highBonus;       // +0x72b with releaseHigh: +6 on the jump boost; wingsuit arg 0x14
  uint8_t f72c;            // +0x72c TransitionData flag 0x100
  uint8_t forceExit;       // +0x72d
  int8_t releaseDelay;     // +0x72e frames a trigger release is held back
  uint8_t f72f;            // +0x72f
};
static_assert(sizeof(SwingLocal) == 0x730 && offsetof(SwingLocal, apexCap) == 0x3d0 &&
              offsetof(SwingLocal, stickMag) == 0x460 && offsetof(SwingLocal, attachHandle) == 0x48c &&
              offsetof(SwingLocal, attachSpeed) == 0x4f4 && offsetof(SwingLocal, releaseMinTime) == 0x544 &&
              offsetof(SwingLocal, vel) == 0x598 && offsetof(SwingLocal, landVy) == 0x5b4 &&
              offsetof(SwingLocal, arcDir) == 0x5bc && offsetof(SwingLocal, releaseHorzBonus) == 0x604 &&
              offsetof(SwingLocal, releaseBlendOut) == 0x60c && offsetof(SwingLocal, releaseAngle) == 0x618 &&
              offsetof(SwingLocal, releaseAuto) == 0x61c && offsetof(SwingLocal, releaseHigh) == 0x61d &&
              offsetof(SwingLocal, lineCut) == 0x620 && offsetof(SwingLocal, releaseGravity) == 0x624 &&
              offsetof(SwingLocal, releaseVel) == 0x628 && offsetof(SwingLocal, mode) == 0x698 &&
              offsetof(SwingLocal, facingMode) == 0x6a4 && offsetof(SwingLocal, heldRelease) == 0x718 &&
              offsetof(SwingLocal, apexBonus) == 0x71c && offsetof(SwingLocal, highBonus) == 0x72b &&
              offsetof(SwingLocal, f404) == 0x404 && offsetof(SwingLocal, attachM) == 0x490 &&
              offsetof(SwingLocal, attachT) == 0x4d0 && offsetof(SwingLocal, localA) == 0x504 &&
              offsetof(SwingLocal, worldB) == 0x51c && offsetof(SwingLocal, localB) == 0x528 &&
              offsetof(SwingLocal, f55c) == 0x55c && offsetof(SwingLocal, f5a4) == 0x5a4 &&
              offsetof(SwingLocal, f5c8) == 0x5c8 && offsetof(SwingLocal, f5d4) == 0x5d4 &&
              offsetof(SwingLocal, f678) == 0x678 && offsetof(SwingLocal, windowEnd) == 0x710 &&
              offsetof(SwingLocal, f724) == 0x724 && offsetof(SwingLocal, messageTime) == 0x108 &&
              offsetof(SwingLocal, forceExit) == 0x72d && offsetof(SwingLocal, releaseDelay) == 0x72e);
static_assert(offsetof(SwingLocal, stateFlags) == 0xe8 && offsetof(SwingLocal, msgUpdate) == 0xf0 &&
              offsetof(SwingLocal, driverF100) == 0x100 && offsetof(SwingLocal, floorClearance) == 0x3c0 &&
              offsetof(SwingLocal, f3c8) == 0x3c8 && offsetof(SwingLocal, stickDir) == 0x454 &&
              offsetof(SwingLocal, stickAngle) == 0x464 && offsetof(SwingLocal, f478) == 0x478 &&
              offsetof(SwingLocal, engageStart) == 0x480 && offsetof(SwingLocal, localP) == 0x4f8 &&
              offsetof(SwingLocal, f510) == 0x510 && offsetof(SwingLocal, pivot) == 0x534 &&
              offsetof(SwingLocal, f540) == 0x540 && offsetof(SwingLocal, boostTarget) == 0x548 &&
              offsetof(SwingLocal, boostActive) == 0x558 && offsetof(SwingLocal, f568) == 0x568 &&
              offsetof(SwingLocal, floorPoint) == 0x56c && offsetof(SwingLocal, floorValid) == 0x578 &&
              offsetof(SwingLocal, f57c) == 0x57c && offsetof(SwingLocal, lineLen) == 0x590 &&
              offsetof(SwingLocal, f5b0) == 0x5b0 && offsetof(SwingLocal, f5b8) == 0x5b8 &&
              offsetof(SwingLocal, f5e0) == 0x5e0 && offsetof(SwingLocal, f5f8) == 0x5f8 &&
              offsetof(SwingLocal, f608) == 0x608 && offsetof(SwingLocal, enterDt) == 0x614 &&
              offsetof(SwingLocal, tmBit8) == 0x61f && offsetof(SwingLocal, f634) == 0x634 &&
              offsetof(SwingLocal, f648) == 0x648 && offsetof(SwingLocal, f65c) == 0x65c &&
              offsetof(SwingLocal, f668) == 0x668 && offsetof(SwingLocal, f674) == 0x674 &&
              offsetof(SwingLocal, f684) == 0x684 && offsetof(SwingLocal, f69c) == 0x69c &&
              offsetof(SwingLocal, f6b0) == 0x6b0 && offsetof(SwingLocal, f6bc) == 0x6bc &&
              offsetof(SwingLocal, enterXform) == 0x6c0 && offsetof(SwingLocal, f700) == 0x700 &&
              offsetof(SwingLocal, f70c) == 0x70c && offsetof(SwingLocal, f720) == 0x720 &&
              offsetof(SwingLocal, f725) == 0x725 && offsetof(SwingLocal, f729) == 0x729 &&
              offsetof(SwingLocal, f72c) == 0x72c && offsetof(SwingLocal, f72f) == 0x72f);

// HeroTransitionManager (vtable 0x542ebe0, 0xbc0 bytes): fields read or written by the swing transitions.
struct TransitionManager {
  uint8_t pad0[0x84];
  uint8_t f84;       // +0x84 bit 2: TM +0x298 refuses AimModeIdle
  uint8_t pad85[0xa0 - 0x85];
  double stateTime;  // +0xa0 actor time of the last state change (TransitionSwing: p.minAge)
  uint8_t pada8[0x6f0 - 0xa8];
  Vec3 up;           // +0x6f0 hero up axis
  uint8_t pad6fc[4];
  Vec3 facing;       // +0x700 TransitionSwingJump: direction used when the release velocity is ~0
  uint8_t pad70c[4];
  Vec3 pos;          // +0x710 hero position
  uint8_t pad71c[0x720 - 0x71c];
  Mat4 cam;          // +0x720 camera matrix (TransitionGroundJump's stick cone)
  Vec3 stick;        // +0x760 stick direction in the world
  Vec3 f76c;         // +0x76c TransitionSplineDodge request +0x24
  Vec3 camDir;       // +0x778 TransitionSwing: reference direction for the upward-speed limit
  uint8_t pad784[0x790 - 0x784];
  Vec3 dodgeInput;   // +0x790 TransitionTraversalDodge: the dodge's input direction, against the camera forward
  Vec3 swingDirScale;  // +0x79c TransitionSwing dive request: direction = horizontal speed * this
  Vec3 heroVel;      // +0x7a8 hero velocity (TransitionSwing uses it when the request has no direction)
  uint8_t pad7b4[0x7c0 - 0x7b4];
  int32_t f7c0;      // +0x7c0 negative: no transitions (swing exit forced, swing start refused); TransitionGroundJump
                     //        bits 5 and 6
  uint32_t f7c4;     // +0x7c4 bit 14 clear: charge input enabled
  uint8_t pad7c8[0x7d0 - 0x7c8];
  uint32_t f7d0;     // +0x7d0 TransitionSwingJump flag bits 12, 13, 19
  float f7d4;        // +0x7d4 TransitionSwing: > 0.1 enables the upward-speed limit
  uint8_t pad7d8[0x7e8 - 0x7d8];
  float f7e8;        // +0x7e8 TransitionJumpDownFromLedge: negative with +0x7ff bit 0 keeps the first anim
  uint8_t pad7ec[0x7ff - 0x7ec];
  uint8_t f7ff;      // +0x7ff bit 2: TransitionSwingJump blend 0.1 instead of 0.25
  uint8_t f800;      // +0x800 bit 0: 0x1138820; bit 1: TM +0x298 refuses AimModeIdle
  uint8_t f801;      // +0x801 bit 4: TM +0x298 refuses AimModeIdle
  uint8_t f802;      // +0x802 bit 5: 0x1138d20 (swing held in assist mode); bit 6: free-run launch from the ground
  uint8_t f803;      // +0x803 bit 0: swing start blocked
  uint8_t pad804[0x844 - 0x804];
  uint8_t f844, f845;  // +0x844 with +0x845: TransitionGroundJump forces type 1; +0x845 alone counts as a press
  uint8_t pad846[0xa8c - 0x846];
  uint32_t fa8c;     // +0xa8c zeroed by TransitionGroundJump flag 2
  uint8_t pada90[0xa98 - 0xa90];
  float fa98;        // +0xa98 raised to 0.1 by the jump-down dismount
  uint8_t pada9c[0xad8 - 0xa9c];
  double fad8;       // +0xad8 now + 2 after a free-run launch from the ground (vf102)
  uint8_t padae0[0xae7 - 0xae0];
  uint8_t fae7;      // +0xae7 TransitionGroundJump flag 0x8000: limit the stick to 45 degrees of the camera
  uint8_t pade8[0xb20 - 0xae8];
  double failTime;   // +0xb20 TransitionSwing: time of the last swing-fail event (stores now - previous)
  uint8_t padb28[0xb48 - 0xb28];
  uint64_t fb48;     // +0xb48 cleared by TransitionSwingJump
  uint8_t padb50[0xb58 - 0xb50];
  float hunterDelay;  // +0xb58 0.001 after a swing start, >= 2 after a failed one
  uint8_t padb5c[0xb64 - 0xb5c];
  uint32_t jumpTime;  // +0xb64 frame value 0xc10e708 (bits) when TransitionJump passed its gate
  uint8_t padb68[0xb78 - 0xb68];
  float hunterHitTime;   // +0xb78 frame value 0xc10e708 when the hunter had a point
  float swingPressTime;  // +0xb7c frame value 0xc10e708 when the hold passed
  uint8_t padb80[0xb98 - 0xb80];
  float holdTime;    // +0xb98 swing trigger hold time
  uint8_t swingFailed;  // +0xb9c
  uint8_t padb9d[3];
  double retryTime;  // +0xba0 now + 0.35 after a failed start
  uint8_t padba8[0xbc0 - 0xba8];
};
static_assert(offsetof(TransitionManager, f84) == 0x84 && offsetof(TransitionManager, f801) == 0x801 &&
              offsetof(TransitionManager, stateTime) == 0xa0 && offsetof(TransitionManager, facing) == 0x700 &&
              offsetof(TransitionManager, up) == 0x6f0 && offsetof(TransitionManager, pos) == 0x710 &&
              offsetof(TransitionManager, f7e8) == 0x7e8 && offsetof(TransitionManager, fa98) == 0xa98 &&
              offsetof(TransitionManager, fad8) == 0xad8 &&
              offsetof(TransitionManager, cam) == 0x720 && offsetof(TransitionManager, stick) == 0x760 &&
              offsetof(TransitionManager, f7c4) == 0x7c4 && offsetof(TransitionManager, f844) == 0x844 &&
              offsetof(TransitionManager, fa8c) == 0xa8c && offsetof(TransitionManager, fae7) == 0xae7 &&
              offsetof(TransitionManager, camDir) == 0x778 && offsetof(TransitionManager, swingDirScale) == 0x79c &&
              offsetof(TransitionManager, heroVel) == 0x7a8 && offsetof(TransitionManager, f7c0) == 0x7c0 &&
              offsetof(TransitionManager, f7d0) == 0x7d0 && offsetof(TransitionManager, f7d4) == 0x7d4 &&
              offsetof(TransitionManager, f7ff) == 0x7ff && offsetof(TransitionManager, f802) == 0x802 &&
              offsetof(TransitionManager, f803) == 0x803 && offsetof(TransitionManager, failTime) == 0xb20 &&
              offsetof(TransitionManager, fb48) == 0xb48 && offsetof(TransitionManager, hunterDelay) == 0xb58 &&
              offsetof(TransitionManager, hunterHitTime) == 0xb78 && offsetof(TransitionManager, holdTime) == 0xb98 &&
              offsetof(TransitionManager, swingFailed) == 0xb9c && offsetof(TransitionManager, retryTime) == 0xba0 &&
              sizeof(TransitionManager) == 0xbc0);

// Frame clock globals at image 0xc10e6e0.
struct FrameClock {
  double now;         // 0xc10e6e0
  double frameDt;     // 0xc10e6e8
  uint8_t pad10[0x10];
  double inputDt;     // 0xc10e700 dt of the input hold timers
  float frameValue;   // 0xc10e708
  uint8_t pad2c[4];
};
static_assert(offsetof(FrameClock, inputDt) == 0x20 && offsetof(FrameClock, frameValue) == 0x28 && sizeof(FrameClock) == 0x30);

// 0x307ec20: xorshift128 over the four words at image 0xc149df8.
uint32_t Xorshift128(uint32_t s[4]);

// ---- ComputeRelease 0x1338830 -----------------------------------------------------------------------

// Values ComputeRelease obtains through other objects.
struct ReleaseWorld {
  Vec3 moverVel;          // MoverStandard::GetVelocity(excludePlatform = true)
  float timeInState;      // State::TimeInState(this)
  Vec3 position;          // actor transform translation (0x29ba760)
  float heroGravity;      // 0xf2fcf0: HeroTraversalTracker component +0x158 (22 without the component)
  const float* jumpBoostPerk;  // SwingJumpBoostPerk data +8 (0x1596290), nullptr without the perk
  bool redirectEnabled;   // global byte 0x99e81e8
  const SwingJumpRedirectZone* zonesSlow;  // HeroSwingConfig RedirectZonesSlow resolved (count in config)
  const SwingJumpRedirectZone* zonesFast;
};

struct Release {
  Vec3 vel;
  float gravity;      // release gravity (-> TransitionSwingJump data +0x18)
  float jumpGravity;  // hero gravity (-> data +0x1c)
};

// 0x1337be0: exit angle for a line angle from the first zone containing it; the angle itself if none.
float EvalRedirect(float lineAngle, const SwingJumpRedirectZone* zones, uint32_t count);

// 0x1338830. autoRelease: CheckTransitions arc == 1; lineBroken; requested: arc == 2. Writes
// releaseAngle, releaseHigh, releaseBlendOut, releaseBlendIn of `s`.
Release ComputeRelease(SwingLocal& s, const HeroSwingConfig& tun, const SwingReleaseParameters& trk,
                       const ReleaseWorld& w, bool autoRelease, bool lineBroken, bool requested);

// ---- HeroStateSwingLocal::CheckTransitions 0x1330070 ------------------------------------------------

// Fields the swing driver writes into the TransitionSwingJump data (constructor 0xf3b840).
// TransitionSwingJump parameters; constructor 0xf3b840 defaults (1e30 = unset). The swing driver sets
// anim, gravity, jumpGravity and facingMode4.
struct SwingJumpData {
  uint32_t anim = 0;                // +0x00 release animation (0x1338120, or 0xaa782917 for the straight-down release)
  uint32_t f04 = 0;                 // +0x04
  uint32_t hash08 = 0xeef2044b;     // +0x08
  uint32_t f0c = 0x3e;              // +0x0c
  float f10 = 1e30f, f14 = 1e30f;   // +0x10
  float gravity = 1e30f;            // +0x18
  float jumpGravity = 1e30f;        // +0x1c
  float f20 = -1.0f;                // +0x20
  float blend = -1.0f;              // +0x24 < 0: 0.1/0.25 for types 0x12/0x3b, else 0
  uint32_t f28 = 0;                 // +0x28
  float f2c = -1.0f;                // +0x2c
  float f30 = 1e30f;                // +0x30
  float f34 = -1.0f;                // +0x34
  uint32_t f38 = 0;                 // +0x38
  uint8_t flag400 = 0;              // +0x3c
  uint8_t facingMode4 = 0;          // +0x3d
  uint8_t f3e = 0;                  // +0x3e
  uint8_t pad3f = 0;                // +0x3f not initialised by the game
  uint64_t f40 = 0, f48 = 0, f50 = 0;  // +0x40
};
static_assert(offsetof(SwingJumpData, gravity) == 0x18 && offsetof(SwingJumpData, blend) == 0x24 &&
              offsetof(SwingJumpData, f30) == 0x30 && offsetof(SwingJumpData, flag400) == 0x3c &&
              offsetof(SwingJumpData, f40) == 0x40 && sizeof(SwingJumpData) == 0x58);

// HeroState_RequestTransition 0x119fac0 targets used by the swing driver (ClassInfo addresses).
enum class LandState : uint32_t { JumpLandIdle = 0xb250bc0, JumpLand = 0xb246af0 };
// Fields written into the landing request data (constructor 0x1365e90 for JumpLandIdle, 0x12e5f60 for JumpLand).
struct LandIdleData {
  float vy;          // +0x40 driver vel.y
  float f44;         // +0x44 30.0
  uint32_t hash;     // +0x48 0x1fc77309
  uint32_t flags;    // +0x4c 0x1010011
  uint16_t f50;      // +0x50 0x100
  uint8_t f33;       // +0x33 0x1138820(tm) + 1
};
struct LandData {
  float f4c, f50, f54;  // +0x4c 40, +0x50 -40, +0x54 40
  uint8_t f58;          // +0x58 0x11
  uint8_t f45;          // +0x45 1
};

// Everything CheckTransitions obtains from other systems. Transitions return true when the target state
// accepted (the driver then returns 1). Comments: the MSM2 call and its arguments.
struct SwingExitEnv {
  // 0x29e1050 + 0x29de7d0: analog value of input hash 0xcd07a28 on [HeroPointerCache+0xa0]+0x50;
  // false when the input object or binding is absent.
  virtual bool SwingTrigger(float* value) = 0;
  virtual bool AssistMode() = 0;               // 0x1138d30: game setting 0x59 == 1
  virtual bool HandleAlive(uint32_t h) = 0;    // 0x28a8970(&h) != null
  virtual bool ColliderLine() = 0;             // 0x1468470(SwingCollider driver+0x140)
  virtual const msm2::SwingAutoBreakParams& AutoBreak() = 0;  // [driver+0x3b8]
  virtual float VolumeHeight() = 0;            // 0x1007ff0(driver+0x3c8): height limit of the hero's volume
  virtual bool WallHit(uint8_t hit[0x40]) = 0;  // 0x1466b70(SwingCollider, hit)
  virtual uint64_t DashTarget() = 0;           // 0x28a8970(0x1048510(cache+0x128 obj, &tmp, 0x16, 0)) or 0
  virtual bool DashButton() = 0;               // 0x1056910(cache+0x68, 0x775e96e1, 1)
  virtual bool LandingEnabled() = 0;           // 0xf30f70(trk)
  virtual float LandingLead() = 0;             // 0x12effa0: global float at image 0xb24710c
  virtual void LandingPredict(float t, float vy) = 0;  // 0xf2f010(trk, t, vy)
  virtual bool LandingIdle(float t, float vy) = 0;     // 0xf37b80(trk, t, vy)
  virtual bool RequestLandIdle(const LandIdleData& d) = 0;  // 0x119fac0(driver, JumpLandIdle, data)
  virtual bool RequestLand(const LandData& d) = 0;          // 0x119fac0(driver, JumpLand, data)
  // HeroStateSwing processor (component lookup 0x29bd860/0x29bea20 with ClassInfo 0xb24b740) bytes +0x2e1, +0x2e2.
  virtual void ProcessorFlags(uint8_t* f2e1, uint8_t* f2e2) = 0;
  virtual ReleaseWorld ReleaseInputs() = 0;    // what ComputeRelease reads (called before each ComputeRelease)
  virtual const HeroSwingConfig& SwingConfig() = 0;              // 0x107dd00
  virtual const SwingReleaseParameters& ReleaseParams() = 0;     // trk+0x578
  // Release event of 0x1338120: 0x2a3eea0(0x14bb51c20, hash, actor handle 0x29ba730(driver), 0, 0, 0, 0, 0, 1,
  // 0.0f, 0.0f, 0, 0), then event +0x138 = f138, +0x13c = f13c, +0x08 and +0x18 |= 0x600.
  virtual void ReleaseEvent(uint32_t hash, uint8_t f138, uint32_t f13c) = 0;
  // Same with the event from 0x13311d0(driver, 0.0f, 0.0f) and f138 = f13c = 0.
  virtual void DefaultReleaseEvent() = 0;
  virtual float ProcessorF2dc() = 0;           // 0x119f3f0(driver)+0x2dc
  // 0x28b6720(0x14ba9da60, 0x28d2480([cache+0x50]+0x70)): first dword of the entity entry, null without one.
  virtual const uint32_t* AnimOverrideKey() = 0;
  virtual uint32_t Random() = 0;               // 0x307ec20
  virtual float HeroGravity() = 0;             // 0xf2fcf0(actor)
  virtual float ProcessorF210() = 0;           // 0x119f3f0(driver)+0x210
  virtual float TimeInState() = 0;             // 0x3673d70(driver)
  virtual Vec3 Position() = 0;                 // 0x29ba760(driver): actor transform translation
  virtual const MoverStandard& Mover() = 0;    // HeroPointerCache+0xf8

  // HeroTransitionManager slots, in the order the driver tries them.
  virtual bool WallRun() = 0;                  // +0x5c8 (0x100, 0, 0, 0.0f)
  virtual bool WallVault() = 0;                // +0x4a0 (1, 1, 0)
  virtual bool LedgeCrest(bool arg) = 0;       // +0x408
  virtual bool WallGrasp(const Vec3* vel, const uint8_t hit[0x40]) = 0;  // +0x670
  virtual bool AirDash(uint64_t target) = 0;   // +0x120
  virtual bool Pickup() = 0;                   // +0x758 (1)
  virtual bool ZipToGround() = 0;              // +0x458 (0)
  virtual bool Tm438() = 0;                    // +0x438 (0)
  virtual bool Tm448() = 0;                    // +0x448 (0)
  virtual bool WebZip() = 0;                   // +0x3d8 (0)
  virtual bool WebZipEarly() = 0;              // +0x3e0 (0, 0, 0)
  virtual bool Swim() = 0;                     // +0x700 (0x7855324c, 0, 0)
  virtual bool SwingJump(const Vec3* vel, const SwingJumpData& d, uint32_t flags) = 0;  // +0x3c0 (vel, data, 0xff, flags)
  virtual bool ChaseZip(const Vec3* vel, float gravity) = 0;  // +0x258
  virtual bool WebYank() = 0;                  // +0x270
  virtual bool WebLineFire() = 0;              // +0x260 (0, 1)
  virtual bool WingsuitGlide(uint32_t arg) = 0;  // +0x468 (arg, 0, 0, 0)
  virtual bool SwingCorner() = 0;              // +0x3c8 (1, 0)
  virtual bool Tm1c0() = 0;                    // +0x1c0
  virtual bool Tm1f8() = 0;                    // +0x1f8
  virtual bool PointLaunch(uint32_t id) = 0;   // +0x400 (0, id)
  virtual bool Tm450() = 0;                    // +0x450 (0, 0, 0)
  virtual bool Tm490() = 0;                    // +0x490 (0, 0, 0, 1, 0, 0)
  virtual bool Jump() = 0;                     // +0xe0 (0.2f, 0, 0, 0, 0, 0, -1.0f, -1)
};

// 0x1330070. Returns true when a transition was taken.
bool SwingCheckTransitions(SwingLocal& s, const TransitionManager& tm, SwingExitEnv& env);

// 0x1339930, called by CheckTransitions every frame: 0 keep swinging, 1 jump release (speed above
// ToJumpSpeed), 2 release. Sets apexCap (1e30, or the volume height - 2.5 when it runs ComputeRelease to
// test the release apex on an upswing).
int SwingAutoRelease(SwingLocal& s, SwingExitEnv& env);

// 0x1338120(driver, autoRelease, lineBroken (not read), &vel, gravity): release animation id from the arc
// angle; posts the release event. Overrides +0x700 / +0x704 apply when AnimOverrideKey matches +0x708.
uint32_t SwingChooseReleaseAnim(const SwingLocal& s, bool autoRelease, const Vec3& vel, float gravity,
                                SwingExitEnv& env);

// ---- HeroTransitionManager::TransitionSwing 0x1119d70 -----------------------------------------------

// Swing request passed by the caller (JumpLocal CheckTransitions: driver +0x2b4 block or default 0x14b247110).
struct SwingRequest {  // 0x38
  uint32_t w[8];       // +0x00 copied into the swing data +0x44..+0x60 (order 2, 3, 0, 1, 4, 5, 6, 7)
  float minAge;        // +0x20 assist mode: refuse while time since the last state change < minAge
  Vec3 dir;            // +0x24 used instead of the TM velocity when hasDir
  uint8_t hasDir;      // +0x30
  uint8_t f31;         // +0x31 data flag 0x20
  uint8_t dive;        // +0x32 data flag 0x40; dive speed limit and dive direction
  uint8_t f33;         // +0x33 data flag 0x80
  uint8_t autoStart;   // +0x34 start without the 0.05 s hold
  uint8_t f35;         // +0x35 data flag 0x400
  uint8_t pad36[2];
};
static_assert(sizeof(SwingRequest) == 0x38 && offsetof(SwingRequest, dir) == 0x24 && offsetof(SwingRequest, f35) == 0x35);

// HeroStateSwing transition data (constructor 0x13296d0) bytes +0x44..+0x84 written by TransitionSwing.
// +0x24..+0x43 (attach target in entity space) come from 0x132c1a0.
struct SwingStartData {  // data+0x44
  uint32_t req[8];       // +0x44 SwingRequest words 2, 3, 0, 1, 4, 5, 6, 7 (0 without a request)
  float f64;             // +0x64 0.2
  uint32_t f68;          // +0x68 0
  Vec3 dir;              // +0x6c request direction, or the dive direction (flag 0x200)
  uint32_t f78;          // +0x78 0
  uint16_t flags;        // +0x7c
  uint8_t trk7e, trk7f;  // +0x7e 0xf2fcd0(trk), +0x7f 0xf2fcb0(trk)
  uint8_t trk80;         // +0x80 0xf2fcc0(trk)
  uint8_t pad81[3];
};
static_assert(sizeof(SwingStartData) == 0x40 && offsetof(SwingStartData, dir) == 0x28 &&
              offsetof(SwingStartData, flags) == 0x38);

struct SwingStartEnv {
  // 0xf47550(SwingPointHunter, &point, &normal, extra, &handle): the hunter has an attach point.
  virtual bool HunterPoint(uint32_t* handle) = 0;
  virtual bool SwingTrigger(float* value) = 0;  // as SwingExitEnv::SwingTrigger
  virtual bool AssistSetting() = 0;             // 0x3603cd0(settings, 0x59) == 1
  virtual bool SwingPress(float* value) = 0;    // 0x29de5d0(input, binding 0xcd07a28, 0); false when unbound
  virtual bool DiveAssist() = 0;                // 0xf30f70(trk)
  virtual float Setting5b() = 0;                // 0x3603c70(settings, 0x5b)
  virtual float MoverF440() = 0;                // HeroPointerCache+0xf8 -> +0x440
  virtual uint32_t HunterF68() = 0;             // [HeroPointerCache+0x128]+0x68: nonzero blocks the start
  virtual bool HunterFbc9() = 0;                // SwingPointHunter+0xfbc9
  virtual void SwingFailEvent() = 0;            // 0x2a3eea0(0x14bb51c20, 0xb08864a1, actor handle, ...)
  virtual bool AssistMode() = 0;                // 0x1138d30(tm)
  virtual bool DivePerk() = 0;                  // g 0xb223c43, or component ClassInfo 0xb6b7810 on the actor
  virtual uint8_t TrackerFcd0() = 0;            // 0xf2fcd0(trk)
  virtual uint8_t TrackerFcb0() = 0;            // 0xf2fcb0(trk)
  virtual uint8_t TrackerFcc0() = 0;            // 0xf2fcc0(trk)
  virtual bool TrackerF310d0() = 0;             // 0xf310d0(trk, 0)
  // 0x13296d0 + 0x132c1a0(data, 0x28a8970(&handle), &point, &normal) then HeroCharacter vf +0x50
  // RequestState(ClassInfo HeroStateSwing 0xb24b740, data).
  virtual bool RequestSwing(uint32_t handle, const SwingStartData& d) = 0;
  virtual void CommitHistory() = 0;             // 0xf4a070(hunter)
};

// 0x1119d70. p may be null. Returns true when the swing state was requested.
bool TransitionSwing(TransitionManager& tm, const FrameClock& clk, const SwingRequest* p, SwingStartEnv& env);

// ---- HeroTransitionManager::TransitionSwingJump 0x111a4b0 --------------------------------------------

// Fields TransitionSwingJump writes into the HeroStateSwingJump request data (0xa4 bytes, constructor
// 0x1387960 on the jump data base 0x12dec80). Offsets are into that data.
struct SwingJumpRequest {
  uint32_t anim;        // +0x2c SwingJumpData.anim, 0x2d8ca290 when 0
  uint32_t hash30;      // +0x30 0x25270fc4
  Vec3 dir;             // +0x34 horizontal release direction projected off the mover plane normal (0x12ded50)
  float vy;             // +0x58 release velocity y
  float hspeed;         // +0x5c release horizontal speed
  float gravity;        // +0x60
  float jumpGravity;    // +0x64
  float f74;            // +0x74 tm +0x7d4
  float blend;          // +0x78
  float f7c;            // +0x7c SwingJumpData +0x20
  float f80;            // +0x80 SwingJumpData +0x2c
  float f84;            // +0x84 SwingJumpData +0x30
  uint8_t type;         // +0x91 (0x12df2d0)
  uint16_t flags;       // +0x94
  uint8_t trk97;        // +0x97 0xf2fcd0(tracker)
  uint8_t fa0;          // +0xa0 tm +0x7d0 bits 19 -> 1, 13 -> 2, 12 -> 4
};

struct SwingJumpEnv {
  virtual uint8_t TrackerFcd0() = 0;   // 0xf2fcd0(tracker)
  virtual void TrackerF32fc0(uint8_t v) = 0;  // 0xf32fc0(tracker, v): tracker +0x139 = v
  virtual bool RequestSwingJump(const SwingJumpRequest& r) = 0;  // [tm+0x50] vf+0x50 (HeroStateSwingJump 0xb2544a0)
  virtual bool HeroE38() = 0;          // byte [[tm+0x50]+0xe38]
  virtual void JumpEvent() = 0;        // 0x1056b90([tm+0x60], 0xd69724b0, 0, 0, 0) when HeroE38 is 0
};

// 0x111a4b0(tm, vel, d, type, flags). type 0xff means 0x11. planeN is the mover +0x60c normal.
bool TransitionSwingJump(TransitionManager& tm, const Vec3& vel, const SwingJumpData& d, uint8_t type, uint32_t flags,
                         const Vec3& planeN, SwingJumpEnv& env);

// ---- HeroStateSwingLocal::Update 0x133bf70 ------------------------------------------------------------

// HeroSwingConfig +0xba8 list element (0x18 bytes): a buffered jump opens between arc angles lo and hi and
// stays open for `time` seconds or until the arc angle reaches hi.
struct SwingJumpWindow {
  uint8_t hdr[8];
  float lo, hi, time;
  uint32_t pad;
};
static_assert(sizeof(SwingJumpWindow) == 0x18 && offsetof(SwingJumpWindow, lo) == 8);

struct SwingUpdateEnv {
  virtual bool JumpEvent() = 0;  // 0x1056720([cache+0x68], 0xd69724b0, 0.05, 0, 0): jump pressed in the last 0.05 s
  // port-swing Swing_ArcAngles 0x132a410(worldA, f404, arcDir, ...): the arc angle output (6th argument).
  virtual float ArcAngle(const Vec3& worldA, const Vec3& f404, const Vec3& arcDir) = 0;
  virtual uint32_t WindowCount() = 0;                 // HeroSwingConfig +0xbe8
  virtual const SwingJumpWindow& Window(uint32_t i) = 0;  // 0x1f945f0(HeroSwingConfig +0xba8, i)
  virtual void ColliderUpdate(float dt) = 0;          // 0x14686c0(drv+0x140, dt)
  virtual void AttachTransform() = 0;                 // 0x1339720(drv): attachM, attachT from the attach object
  virtual Quat PlatformYaw() = 0;                     // 0x3534300(0x35139d0(mover)): yaw of the platform
  virtual void SendUpdate() = 0;                      // HeroStateSwingUpdate message (0x3678e20)
  virtual float TimeInState() = 0;                    // 0x3673d70(drv)
};

// now = game time 0xc10e6e0.
void SwingUpdate(SwingLocal& s, double now, float dt, SwingUpdateEnv& env);

}  // namespace msm2::state
