// Swing kick: HeroStateMeleeTweakSync (0x5c8, vtable 0x544b390), the motion-warped melee state the kick plays in
// (docs/re/abilities/swing-kick.md).
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"
#include "msm2/melee_transition.h"
#include "msm2/transition_window.h"

namespace msm2::swingkick {

// HeroStateMeleeBase target location (0x28 bytes at +0x160): 0x2afae80 (sub-location 0) or 0x2afa600 fill it,
// 0x2afa310 reads its world position.
struct TargetLocation {
  uint32_t handle;    // +0x00 the target entity's handle (entity +0x64)
  Quat rot;           // +0x04 the local frame's rotation (MatrixToQuat 0x3123850)
  Vec3 pos;           // +0x14 the local frame's translation
  uint32_t joint;     // +0x20 0 here (0x2afa600: the joint)
  uint16_t jointIdx;  // +0x24 0xffff here
  uint8_t flags;      // +0x26 bit 0 entity set, 1 joint, 2 local frame
  uint8_t pad27;
};
static_assert(sizeof(TargetLocation) == 0x28 && offsetof(TargetLocation, pos) == 0x14 &&
              offsetof(TargetLocation, flags) == 0x26);

struct TweakSync {
  uint8_t pad0[0x1c];
  uint32_t self;        // +0x1c the state's handle (0xfc2650, 0x10536a0, 0x1053560)
  uint8_t pad20[0xe8 - 0x20];
  uint8_t stateFlags;   // +0xe8 bit 2 set by State_OnEnter 0x3673ab0
  uint8_t enterKind;    // +0xe9 TransitionData +0x21
  uint8_t padea[0x100 - 0xea];
  state::TransitionWindow window;  // +0x100 0x1456490 over the kick clip (base vf26)
  int32_t targets[2];   // +0x130 the move's targets (at most 2)
  int32_t targetCount;  // +0x138
  uint32_t object;      // +0x13c target object handle (0x28a8970 resolves it): targets[0], 0 without
  uint32_t move;        // +0x140 melee move handle (0xfbe2c0 resolves it)
  Vec3 heading;         // +0x144 target modes 1/2 move along it
  uint32_t animClass;   // +0x150 the move anim's +0x14: the hero graph class requested (base vf25)
  uint32_t f154;        // +0x154 MeleeData +0x33; bit 0: anim rate 0 before the request
  uint32_t subLocation; // +0x158 MeleeData +0x37 (0 without a target)
  uint32_t stance;      // +0x15c MeleeData +0x3b
  TargetLocation location;  // +0x160
  uint8_t probe[0x24c]; // +0x188 trajectory probe state (0x1456130 resets it)
  Vec3 probePos;        // +0x3d4 trajectory probe hit position
  uint8_t probe258[0x2a4 - 0x258];
  uint8_t probeHit;     // +0x42c
  uint8_t pad42d[3];
  float window430;      // +0x430 the clip's 0x5c8c0ec0 range (else 0x949cd751)
  float window434;      // +0x434 window start[2]
  float window438;      // +0x438 the clip's 0x581166e2 range (else +0x430): vf28 hold time
  float window43c;      // +0x43c window start[1]
  float window440;      // +0x440 window start[3] (TweakSync vf26: -1)
  float window444;      // +0x444 the clip's 0x85074850 range (TweakSync vf26: -1)
  float window448;      // +0x448 with +0x455 bit 4: +0x430, else window start[3]
  float rateCap;        // +0x44c the HeroStateType's +0x30: 0x28ce660 when > 0
  float f450;           // +0x450 -1: the anim request's blend
  uint8_t f454;         // +0x454 bit 0, 1 (mover vertical speed), 2 (kind 5), 3, 4 (vf28 hold), 5 (warp end / mover
                        // flags), 7 (vf23 ran)
  uint8_t f455;         // +0x455 bit 0 synced target, 4, 5, 7: AlignFrame runs once (flags bit 1)
  uint8_t f456;         // +0x456 bit 0 the clip's 0x6552220d range >= 0, bit 1 the melee start's flag 4
  uint8_t pad457;
  uint32_t rootComp;    // +0x458 root component handle (0x29bd7b0), released on exit

  launch::MotionWarp warp;  // +0x45c phase 1 motion warp toward target
  uint32_t sweeps[4];   // +0x4fc collision avoidance sweeps issued last frame
  Vec3 target;          // +0x50c warp target (vf27: the enemy's position, or hero + heading * +0x5b8)
  Vec3 dir;             // +0x518
  Vec3 start;           // +0x524 hero position at OnEnter
  Vec3 webPoint;        // +0x530 the web line's far end (WebPoint 0x125af80)
  Vec3 offset;          // +0x53c approach offset: XZ length back along dir, y down
  Vec3 approach;        // +0x548 phase 0 approach point (start - dir * |offset.xz| - offset.y)
  Vec3 locator;         // +0x554 kick locator position (0x36a0c00), kept while the locator is invalid
  uint8_t phase;        // +0x560 0 windup, 1 warp, 2-4 recovery
  uint8_t prevPhase;    // +0x561
  uint8_t timeFlags;    // +0x562
  uint8_t pad563;
  float phaseTime;      // +0x564
  uint32_t timeSource;  // +0x568
  int32_t f56c;         // +0x56c
  int32_t hunter;       // +0x570 1: the MeleeSwingPointHunter follows the target
  int32_t mode;         // +0x574 target mode: 0 target object, 1/2 hero + heading
  float endTime;        // +0x578 anim time the warp ends
  float startTime;      // +0x57c anim time the warp starts
  Vec3 vel;             // +0x580 integrator velocity (x, z horizontal; y vertical)
  float accel;          // +0x58c horizontal speed change per second
  float gravity;        // +0x590 vertical velocity change per second
  int32_t f594;         // +0x594
  float f598;           // +0x598
  float f59c;           // +0x59c
  float f5a0;           // +0x5a0
  float targetSpeed;    // +0x5a4 horizontal speed the integrator moves toward
  float rate0;          // +0x5a8 playback rate at the warp start
  float rate1;          // +0x5ac playback rate at the warp end
  float rateTime;       // +0x5b0
  float dist;           // +0x5b4 distance to the target at the warp setup
  float scale;          // +0x5b8 heading distance in modes 1/2
  uint8_t pad5bc[4];
  uint32_t exitId;      // +0x5c0 passed to [cache+0xa8] vf11 on exit
  uint8_t flags;        // +0x5c4
  uint8_t flags2;       // +0x5c5
  uint8_t pad5c6[2];
};
static_assert(offsetof(TweakSync, locator) == 0x554 && offsetof(TweakSync, self) == 0x1c &&
              offsetof(TweakSync, stateFlags) == 0xe8 && offsetof(TweakSync, window) == 0x100 &&
              offsetof(TweakSync, targets) == 0x130 && offsetof(TweakSync, animClass) == 0x150 &&
              offsetof(TweakSync, location) == 0x160 && offsetof(TweakSync, probe) == 0x188 &&
              offsetof(TweakSync, window430) == 0x430 && offsetof(TweakSync, rateCap) == 0x44c &&
              offsetof(TweakSync, object) == 0x13c && offsetof(TweakSync, move) == 0x140 &&
              offsetof(TweakSync, f454) == 0x454 && offsetof(TweakSync, f455) == 0x455 &&
              offsetof(TweakSync, rootComp) == 0x458 && offsetof(TweakSync, exitId) == 0x5c0 && offsetof(TweakSync, offset) == 0x53c && offsetof(TweakSync, approach) == 0x548 &&
              offsetof(TweakSync, heading) == 0x144 && offsetof(TweakSync, probePos) == 0x3d4 &&
              offsetof(TweakSync, probeHit) == 0x42c && offsetof(TweakSync, warp) == 0x45c &&
              offsetof(TweakSync, sweeps) == 0x4fc && offsetof(TweakSync, webPoint) == 0x530 &&
              offsetof(TweakSync, target) == 0x50c && offsetof(TweakSync, phase) == 0x560 &&
              offsetof(TweakSync, hunter) == 0x570 && offsetof(TweakSync, vel) == 0x580 &&
              offsetof(TweakSync, targetSpeed) == 0x5a4 && offsetof(TweakSync, scale) == 0x5b8 &&
              offsetof(TweakSync, flags) == 0x5c4 && sizeof(TweakSync) == 0x5c8);

// 0x125aa10: moves the horizontal speed of vel toward targetSpeed at accel, adds gravity * dt to vel.y, and
// returns the frame displacement (old + new velocity) / 2 * dt.
Vec3 Integrate(TweakSync& s, float dt);

// MoverStandard ([cache+0xf8]) fields the collision avoidance and phases 2-4 read.
struct MoverMotion {
  Vec3 move;    // +0x2bc
  float dt;     // +0x450, <= 0: no velocity
  Vec3 normal;  // +0x2ec, the velocity's component along it is removed
  float f6dc;   // +0x6dc, < 0 keeps the phase 2-4 ceiling and vertical adjustments with f56c == 2
};

// 0x28c8f30 request (phase 0 turn toward dir).
struct TurnRequest {
  Vec3 dir;          // +0x00 the target object's locator forward, else heading
  float f0c;         // +0x0c 100000
  float f10;         // +0x10 0
  float time;        // +0x14 startTime
  uint8_t ahead;     // +0x18 dir . hero forward > 0
  uint8_t f19, f1a;  // 1, 1
};

// Distance band of the move's WAMHeroStateType_TweakSync asset ([move +0x90] +0x258; relative array +0xa8,
// count +0xb0). The warp setup takes the band containing the target distance, else the last one below it, else
// the first one above it.
struct RateBand {
  uint8_t pad0[0x28];
  float minDist, maxDist;  // +0x28
  float minTime, maxTime;  // +0x30 warp duration at minDist..maxDist
  float maxRate;           // +0x38
  uint8_t fixedRate;       // +0x3c 0: maxRate is also capped by the rate that plays the warp in its duration
  uint8_t pad3d[3];
};
static_assert(sizeof(RateBand) == 0x40 && offsetof(RateBand, minDist) == 0x28);

struct Engine {
  virtual float AnimTime() = 0;                         // 0x28cc750(anim, 0)
  virtual void SetAnimRate(float rate) = 0;             // 0x28ce590(anim, rate, 0)
  virtual float PhaseElapsed() = 0;                     // 0x3676890(+0x560)
  virtual void RootMotion(Vec3* disp, Vec3* dir) = 0;   // 0x369f210(0x29bd7b0(+0x458), *0x29ba730, disp, dir, 0)
  virtual Vec3 HeroPos() = 0;                           // [[this+0x10]] +0x30 (Driver_ActorPosition)
  virtual bool WarpSample(const launch::MotionWarp& w, launch::WarpSample* s, float t) = 0;  // 0x32d16f0
  virtual MoverMotion Mover() = 0;
  virtual bool SweepHit(uint32_t handle, Vec3* pos) = 0;  // Coll_GetResult, CollResult_HitPosition(r, 0)
  // Coll_IssueSweep(radius, type 2), ignoring the hero and the target object 0x28a8970(+0x13c).
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual Vec3 AnimRootDelta(float t0, float t1) = 0;   // 0x28cbd60(anim, out, t0, t1) out +0x14
  virtual Vec3 RootPoseT() = 0;                         // 0x425ee0(anim, out) out +0x14 (anim +0x54c)
  virtual Mat4 RootLocator() = 0;                       // 0x36a0c80(0x29bd7b0(+0x458), out, *0x29ba730)
  // 0x1455380(actor, +0x188, from, vel, 0, 1e30, 0.3, 0, 0, 0x11): the trajectory probe; fills probePos/probeHit.
  virtual void Trajectory(TweakSync& s, const Vec3& from, const Vec3& vel) = 0;
  virtual bool MoverTarget(Vec3* p) = 0;                // MoverStandard +0x24c set: +0x1b4
  virtual bool HasTargetObject() = 0;                   // 0x28a8970(+0x13c) != 0
  virtual Vec3 HeroForward() = 0;                       // [[this+0x10]] row 2 (+0x20)
  virtual bool AnimTurn(const TurnRequest& r, Vec3* dir) = 0;  // 0x28c8f30(anim, dir, &r)
  virtual float AnimRate() = 0;                         // 0x28cc700(anim, 0), 1 without the anim
  virtual Vec3 TargetObjectPos() = 0;                   // 0x378800(0x28a8970(+0x13c))
  // The hero's AnimRateWindowController (ClassInfo 0xad68900) exists and its +0x158 is set; Hold sets it.
  virtual bool RateWindowHeld() = 0;
  virtual void HoldRateWindow() = 0;
  virtual bool VerticalOffset(float* dy) = 0;           // 0x1053150([cache+0x228], dy), *dy = 0 first
  // The hero's CeilingCushioner (ClassInfo 0xae90720) exists: *out = 0xafa230(cushioner, out, dt, disp).
  virtual bool CeilingCushion(float dt, const Vec3& disp, Vec3* out) = 0;
  // Kick frame.
  // 0x36a0d30(root, *0x29ba730) valid: *pos = 0x36a0c00(root, out, *0x29ba730, 0) +0x30.
  virtual bool KickLocator(Vec3* pos) = 0;
  // The hero's TargetSpaceChecker (ClassInfo 0xae97840) has an entry for the target (0xb58280(checker, +0x13c, -1)).
  virtual bool TargetSpaceEntry() = 0;
  virtual bool TargetSpace(float reach, float minDot, Vec3* dir) = 0;  // 0xb580b0(checker, dir, entry, reach, minDot)
  // Warp setup.
  virtual void SetRootFrame(const Mat4& m) = 0;         // 0x29bd7b0(+0x458) +0xc08 = m
  virtual void InitWarp(launch::MotionWarp& w) = 0;     // 0x32d1340(+0x45c, actor, anim entity, 0, 0)
  virtual bool MoveFlag11() = 0;                        // move +0xd0 bit 11: no bands in target mode 2
  virtual const RateBand* RateBands(uint32_t* count) = 0;
  virtual bool RateLocked() = 0;                        // byte 0xb216100 != 0: rates stay 1
  virtual Vec3 MoverVelocity() = 0;                     // MoverStandard vf16(out, 1)
  virtual void ReleaseRateWindow() = 0;                 // AnimRateWindowController +0x158 = 0
  virtual void DeliverDamage() = 0;                     // 0x10b7ff0([cache+0x178]), flags bit 5
  virtual void SetPhase(TweakSync& s, uint8_t phase) = 0;  // 0x3676910(+0x560, phase)
  // Begin.
  // HeroStateMeleeBase::vf27 0x1247e20 (MeleeBaseBegin) callees.
  // The melee manager's move start 0x10b87a0([cache+0x178], move, flags): true when it started the attack.
  virtual bool MeleeStart(uint32_t move, uint32_t flags) = 0;
  virtual void DodgeStart(uint32_t target, const Vec3& heading) = 0;  // HeroDodgeManager_Start 0x1088d40(.., 0xd, .., 1)
  // 0x2afa310(&location, &out): the location's world position (MSM2 reads its output without the return value).
  virtual Vec3 LocationPos(const TargetLocation& l) = 0;
  virtual void SetTargetDistance(float d) = 0;          // [cache+0x1f0] +0x108
  virtual void CombatTarget() = 0;                      // 0xf272a0([cache+0x1a8], target actor, 0x10000, -1, -1, 4)
  virtual uint32_t AnimTag(uint32_t name) = 0;          // 0x28f3ac0(anim +0x158, name)
  virtual float WindupDamp() = 0;                       // f32 .data 0x99e8044 (0.2 in the image)
  // The hero's MeleeSwingPointHunter (ClassInfo 0xb1f40b0): 0xf3d8f0(hunter, handle, -1, -1) /
  // 0xf3d860(hunter, &point, -1, -1).
  virtual void HuntTarget(uint32_t handle) = 0;
  virtual void HuntPoint(const Vec3& p) = 0;
  // vf30 transitions. The melee component is [cache+0xf0], the root component 0x29bd7b0(+0x458).
  virtual void MeleeEnd() = 0;                          // 0x10ba7e0, 0x10ba8e0 on the melee component
  virtual void MeleeFlagEnd() = 0;                      // 0x10ba890(melee component) when it exists
  virtual void StateExit() = 0;                         // this->vf36 (vtable +0x120)
  virtual Vec3 MeleeVelocity(float t) = 0;              // melee component vf22(out, t, 1)
  virtual void ClearMoverFlags(uint32_t keep) = 0;      // MoverStandard +0x77c &= keep
  virtual void SetMoverVyLimit(float vy) = 0;           // MoverStandard +0x718
  // Root component: +0xbbc = 0 (clearBbc), +0xba4 == 3 -> 0, +0xba8 == 5 -> 0.
  virtual void ResetRootState(bool clearBbc) = 0;
  virtual void VerticalRelease() = 0;                   // 0x1053560([cache+0x228], [this+0x1c], 0)
  // Anim graph request 0xfbb0a0([cache+0x1f0], hash), 0x369ce70(root, 0x3b8958d4, hash, 0), root +0xc8c |= 2,
  // then 0xaf80f0 on 0x29bd7b0([cache+0x178]+0x60). Air (0x17ea5606) adds the 0.2 s anchor blend 0x369d610;
  // land (0x28320e0e) clears root +0xbbc first.
  virtual void AirClip() = 0;
  virtual void LandClip() = 0;
  // vf13 exit.
  virtual void BaseExit() = 0;                          // HeroStateMeleeBase::vf13 0x12474f0
  virtual void ExitAnim() = 0;                          // anim [cache+0x50]: rate 1 (0x28ce590), 0x28cb150(anim, 0)
  virtual void ReleaseCushion() = 0;                    // 0xafa4a0: CeilingCushioner 0x29ba570(c, 0)
  virtual void ExitChannel(uint32_t a, uint32_t b) = 0; // 0xab2650([cache+0x2e8], a, b)
  virtual void AttackEnd() = 0;                         // 0x10b6c30([cache+0x178]): channel 4 off, +0x140 bit 5
  virtual void HuntReset() = 0;                         // MeleeSwingPointHunter 0xf3d7a0
  virtual void ExitNotify(uint32_t id) = 0;             // [cache+0xa8] vf11(id)
  virtual void ClearTargetingFlag() = 0;                // [cache+0x258] +0x1503e = 0
  virtual void VerticalReset() = 0;                     // 0x10537b0([cache+0x228])
  virtual void ReleaseRootComp(uint32_t handle) = 0;    // 0x29bd730(&handle): releases it, the handle becomes 0
  // WebPoint 0x125af80.
  // The WebLineEventManager 0x29bd7b0([[this+0xf0]+0x178]+100) is non-null.
  virtual bool WebLineManager() = 0;
  virtual void WebLineSetPoint(const Vec3& p, int32_t slot) = 0;  // 0x10330e0(manager, &p, slot)
  virtual Mat4 RootJoint() = 0;  // 0x36a0c00(0x29bd7b0(+0x458), out, *0x29ba730(this), 0)
  // The hero's MeleeSwingPointHunter (0x29bd860 / 0x29bea20 class 0xb1f40b0) has result 0 (0xf3d9b0(hunter, 0)):
  // *p = 0xf3d960(hunter, 0).
  virtual bool HuntResult(Vec3* p) = 0;
};

// 0x32d2100: the warp's position for p at clip time t (p when the sample fails).
Vec3 WarpPos(const launch::MotionWarp& w, const Vec3& p, float t, float dt, Engine& e);

// 0x125a3a0 UpdateCollisionAvoidance(dt, disp): climbs over what last frame's four sweeps hit ahead (out.y +=
// clamp(rise / time to reach, 3, 8) * dt), then sweeps four rows 0.4 apart along disp's XZ direction.
Vec3 CollisionAvoidance(TweakSync& s, float dt, const Vec3& disp, Engine& e);

// 0x1259840, before the phase 0/1 motion: target by mode. 0: the root locator's position. 1 (phase 0 only): the
// trajectory probe from the hero along heading at the root motion's remaining XZ distance over the time to
// endTime, its hit if any, else the mover target. 2: hero + heading * (remaining + current root XZ distance) *
// scale, y + both root heights.
void UpdateTarget(TweakSync& s, Engine& e);

// 0x125b7c0, vf30 phase 0: approach point 0x125a920, Integrate, then with f594 == 1 a move toward the approach
// point (rate f59c += f598 * dt up to f5a0), with f594 == 0 the root pose translation in the hero-at-dir frame;
// flag = the anim turn toward the target object's forward (else heading); CollisionAvoidance with flags bit 6.
void Phase0(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e);

// 0x125b330, vf30 phase 1: playback rate from rate0 to rate1 over rateTime, root motion, and until endTime the
// warp toward target; with flags bit 3 the motion against dir is faded out by the warp's start..end progress;
// plus Integrate, plus CollisionAvoidance with flags bit 6.
void Phase1(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e);

// 0x125bb60, vf30 phases 2-4: playback rate toward 1 at 8/s (1 with flags bit 4) unless the rate window holds,
// root motion with XZ times scale; with flags2 bit 2 the motion toward the target object stops 0.5 m short of it;
// with f56c == 2 and mover f6dc >= 0 the rate is set to 1, otherwise without a target object the vertical offset
// and the ceiling cushion; the rate window holds once the rate is 1; CollisionAvoidance with flags bit 6.
void Phase2(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e);

// 0x1257bf0: the kick frame, looking along -forward from pos (locator = the kick locator's position when valid).
// With a target object: forward = the XZ direction to it (the hero's forward when degenerate), with flags2 bit 0
// minus the TargetSpaceChecker's free direction (reach |locator.xz| within 0.7, else 1 within 0.42, else 0.8
// anywhere) if it finds one; pos = the target object. Without: forward = heading, pos = target + heading-frame
// (0, locator.y, |locator.xz|).
Mat4 KickFrame(TweakSync& s, Engine& e);

// 0x1259d80(this, flip): once per kick (f455 bit 7 with flags bit 1), start = the kick frame's position and, with
// flip, dir = minus its forward row; without flip the frame is rebuilt from -dir and its up row. The frame goes
// to the root component.
void AlignFrame(TweakSync& s, bool flip, Engine& e);

// 0x1258660, phase 0 at startTime: AlignFrame(flip), UpdateTarget, the motion warp over [startTime, endTime]
// (AxisMin 10000, KeepSign 0), dist = |target - hero|; with a band (and not RateLocked) rate0/rate1/rateTime
// so the warp plays in the band's duration, starting at least at the speed ratio of the mover's velocity
// along dir to the clip's start speed scaled by dist / clip travel; with flags2 bit 1 vel = the mover's
// horizontal velocity, decelerated to 0 over the warp; then the rate window is released, flags bit 5 delivers
// the damage, and phase 1 starts.
void WarpSetup(TweakSync& s, Engine& e);

// 0x1258e10, the windup start (startTime > 0): AlignFrame(flip), approach point, UpdateTarget, vel = the mover
// velocity; with move bit 11 targetSpeed = 0.75 * its XZ speed, f594 = 0 with the velocity damped when the anim
// tag 0x7e41973b is 0xbe49abbe (else f594 = mode != 2), approach rate f59c 2 (less the speed toward the approach
// point), f598 15, f5a0 10; vel.y = 0, accel = |speed - targetSpeed| / startTime; phase 0.
void WindupSetup(TweakSync& s, Engine& e);

// HeroStateMeleeBase::vf27 0x1247e20: the melee manager's move start (flags: +0x456 bit 1 doubled), with +0x454 bit 2
// the dodge start toward the heading, with bit 3 the target distance (0 without a target) into the WAM user, and
// with a target the combat target 0xf272a0.
void MeleeBaseBegin(TweakSync& s, Engine& e);

// vf27 0x1257030, the kick start: the melee base start, target by mode (0: root locator; 1/2: hero + heading at
// the root's remaining XZ distance times scale, y + the root's remaining height), WarpSetup when startTime <= 0
// else WindupSetup, and with hunter == 1 the hunter aims at the target object or at start.
void Begin(TweakSync& s, Engine& e);

// 0x12593b0, the warp end with f56c == 2: melee end, state exit, mover flags and flags bit 6 cleared, the mover's
// vertical speed limited to |root vertical speed over the last 0.066 s|, root state reset, phase 2.
void EndWarp(TweakSync& s, Engine& e);
// 0x1259180, the warp end with f56c == 4: in the air (mover f6dc < 0) the vertical speed limit from the next
// 0.033 s of root motion, the air clip and phase 4; otherwise f56c = 2 and EndWarp.
void EndWarpAir(TweakSync& s, Engine& e);

// vf30 0x1257310, per frame: phase 0 runs WarpSetup once AnimTime reaches startTime; phase 1 sets flags bit 2 once
// AnimTime reaches endTime and on the next frame ends the warp (EndWarp, EndWarpAir, or the plain melee end into
// phase 3); then the phase's motion (0/1 with UpdateTarget, 2-4 Phase2; phase 4 on the ground first plays the
// land clip and returns to phase 2).
void Step(TweakSync& s, Vec3* disp, Vec3* dir, bool* flag, float dt, Engine& e);

// vf13 0x1256430, leaving the state: the engine-side releases in order, flags bit 0 with the melee flag end, and
// the root component handle cleared.
void Exit(TweakSync& s, Engine& e);

// 0x125af80, every frame from the TweakSync batches 0x12579a0 / 0x125a8e0, with the WebLineEventManager present:
// hunter 0 (no hunter): webPoint = target + the XZ direction from the hero to it (heading when degenerate) at the root
// joint's XZ length, set as every manager point when there is no target object. Hunter 1: the hunter's result
// (hunter 2, hunter reset), else webPoint = start + (0, 50, 0) with the hunter aimed at start when there is no target
// object; set as every manager point.
void WebPoint(TweakSync& s, Engine& e);

// ---- the kick's start from its move: the state's reset vf10 0x1256200 and OnEnter vf11 0x1256340 ----------------

// The move's anim (move +0x98).
struct MoveAnim {
  uint32_t animClass;   // +0x14 the hero graph class (state +0x150)
  uint32_t f24;         // +0x24 the root component descriptor's anim
};
// The move's WAM action def (move +0x90).
struct MoveAction {
  uint32_t f34;         // +0x34 0x16ed1a0's argument on the root component
  float approachTime;   // +0x198 > 0: vf24 compares the target distance and the mover's prediction
  uint8_t synced;       // +0x1f2
};
// The action's HeroStateType ([move+0x90] +0x258) when it IsA 0x86a46881 (HeroStateMeleeBase's config).
struct MeleeStateType {
  uint8_t f28;          // +0x28 +0x454 bit 5
  uint8_t f29;          // +0x29 +0x454 bit 1
  uint8_t f2a;          // +0x2a +0x454 bit 4
  uint8_t pad2b[2];
  uint8_t f2d;          // +0x2d +0x454 bit 0
  uint8_t f2e;          // +0x2e +0x455 bit 5
  uint8_t pad2f;
  float rateCap;        // +0x30 +0x44c
  int32_t lockMode;     // +0x34 vf23's target lock mode
};
// The HeroStateType when it IsA WAMHeroStateType_TweakSync 0x9643ec51 (bands: Engine::RateBands).
struct TweakSyncType {
  float distance;       // +0xa0 > 0: mode 2 travels this far (scale = distance / the clip's root XZ length)
  uint8_t airEnd;       // +0xa4 f56c 2 -> 4 (the warp ends into the air clip)
};

// The root component (class 0xb87e080) vf25's tail 0x1259530 adds: the descriptor fields it sets.
struct RootCompDesc {
  uint32_t animClass;   // +0x08 move anim +0x14
  uint32_t f2c;         // +0x2c 1
  uint8_t hasTarget;    // +0x30
  uint32_t f20, f24;    // +0x20 3, +0x24 5
  uint32_t f48;         // +0x48 1 for a synced action, else 3
  uint32_t target;      // 0x369cf80's target handle (+0x13c)
  uint32_t anim;        // its anim (move anim +0x24)
  uint32_t subLocation; // its sub-location (+0x158)
};

// .data words OnEnter reads.
struct EnterGlobals {
  float moverF5c8[3];   // 0x99e8000 / 0x99e8004 / 0x99e8008 (deg; Mover_SetF5c8 gets it in radians)
  float predictTime;    // 0x99e8038 vf24's mover prediction time
  float predictReach;   // 0x99e803c above it the windup keeps its tag
  float predictClose;   // 0x99e8040 at most it: tag 0xbe49abbe
  Mat4 localFrame;      // 0xa019980: the target location's local frame (0x2afae80)
};

struct EnterEngine : Engine {
  // vf10.
  virtual void InitProcessor() = 0;                     // HeroState_InitProcessor 0x119deb0
  // [[this+0x10]]: the hero entity, false without; its row 2 (+0x20) and scale (+0x78).
  virtual bool HeroEntity(Vec3* row2, float* scale) = 0;
  virtual uint32_t ClockId() = 0;                       // *0x29ba730(this)
  virtual Vec3 ActorPosition() = 0;                     // 0x378800([this+0x10])
  // vf11.
  virtual const state::WamMove& Move() = 0;             // 0xfbe2c0(+0x140)
  virtual const MoveAnim& Anim() = 0;                   // move +0x98
  virtual const MoveAction& Action() = 0;               // move +0x90
  virtual const MeleeStateType* StateType() = 0;        // null when the HeroStateType is not 0x86a46881
  virtual const TweakSyncType* TweakType() = 0;         // null when it is not 0x9643ec51
  // *0x28a8970(+0x13c), the target's entity: false without; *id its handle (+0x64).
  virtual bool TargetEntity(uint32_t* id) = 0;
  virtual void LocationJoint(TargetLocation& l, uint32_t sub) = 0;  // 0x2afa600(&l, entity, sub, .., ..)
  // 0x29b9ef0(this, {handler, 0, 0, [type], 0, flags}): an anim event handler of the state.
  virtual void AddEventHandler(uint32_t handler, uint32_t type, uint32_t flags) = 0;
  virtual void CushionerEnsure() = 0;                   // 0xafa480([this+0x10])
  // vf21.
  virtual bool PrevStateIs() = 0;  // 0x3674330(+0x48, 0) non-null and ClassInfo_IsA(it, 0xb23f8f0)
  virtual uint32_t TargetKey() = 0;  // the target actor's (+0x8 & 0x7ff) << 20 | (+0xc & 0xfffff)
  virtual void TargetNotify(uint32_t key, uint32_t code, uint32_t clockId) = 0;  // 0xbe0df0
  virtual void TargetMeleeStart(uint32_t self, uint32_t move) = 0;  // 0xfc2650(target actor, &{self, move})
  virtual void ArmDodgeToWall() = 0;    // [cache+0x258] +0x14ec0..+0x14ee4 defaults, +0x1503e = 1
  virtual void VerticalAcquire(uint32_t move, uint32_t self) = 0;  // 0x10536a0([cache+0x228], move, self)
  virtual void EnterNotify(uint32_t id) = 0;            // [cache+0xa8] vf10(id)
  // vf22.
  virtual void MoverSetF5c8(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50
  virtual void SetMoverFlags(uint32_t bits) = 0;        // MoverStandard +0x77c |= bits
  virtual void MeleeConfig() = 0;  // 0x10bb290([cache+0xf0], 0x107c610([cache+0x80], 4))
  virtual void MeleeActive() = 0;  // [cache+0xf0] +0xf30 = 1
  // vf23.
  virtual void TargetLock(uint32_t target, bool synced) = 0;  // 0x351fa10 / 0x351f9a0(actor, 0x28a8970(&target))
  virtual void ActorFlags(uint32_t bits) = 0;           // 0x35206b0(actor, bits)
  virtual void ActorRange(float v) = 0;                 // 0x3520520(actor, v)
  // vf24.
  virtual void AnimEnter() = 0;  // anim +0x74 = (+0x74 & ~0x100) | 4, then 0x28cb150(anim, 0)
  virtual void UserRequest(uint32_t hash) = 0;          // 0xfbb0a0([cache+0x1f0], hash)
  // 0xfbb590([cache+0x1f0], 0x28a8970(+0x13c), &heading, move, noStance): `target` is the handle +0x13c, the
  // engine resolves it to the actor (none: the tags of an attack without a target).
  virtual void UserTarget(uint32_t target, const Vec3& heading, uint32_t move, bool noStance) = 0;
  virtual float MeleePredict(float t, Vec3* p) = 0;     // the melee component [cache+0xf0] vf27(&p, t, 1, 0)
  virtual void SetAnimTag(uint32_t name, uint32_t v) = 0;  // 0x28ce990(anim, name, v)
  virtual void SetAnimFloat(uint32_t name, float v) = 0;   // 0x28cebc0(anim, name, v)
  // vf25.
  // AnimGraph_Request 0x28c7080(anim, &res, class, 0, f450, 0): res; res <= 0 is reported (0x3c6900).
  virtual int32_t AnimRequest(uint32_t cls, float f450) = 0;
  virtual void AnimRequestFailed(int32_t res) = 0;      // 0x3c6900 "Failed to play hero melee driver %s, error '%s'"
  virtual void AnimRateCap(float v) = 0;                // 0x28ce660(anim, v, 0)
  virtual Vec3 ClipRootTotal() = 0;                     // 0x28cbcf0(anim, &out): out +0x14 (x, y, z)
  virtual void RootCompRemove() = 0;  // the hero's component 0xb87e080 exists: 0x29ba570(it, 0)
  virtual uint32_t RootCompAdd(const RootCompDesc& d) = 0;  // 0x28a42c0(actor, 0xb87e080, &desc): its +0x1c
  virtual void RootCompAction(uint32_t v) = 0;          // 0x16ed1a0(comp, v)
  virtual void UserRootComp() = 0;                      // 0xfb9900([cache+0x1f0], comp, 0, 0)
  virtual void RootCompClock(uint32_t clockId) = 0;     // 0x369cc80(comp, clockId)
  // vf29: Handle_Get(anim +0x70), EntityRegistry_Lookup 0xba9da60, EntityConfig_Begin 0x3256630(cfg, actor, clip,
  // 0, 1e30): the clip's config ConfigFloat reads.
  virtual void ConfigBegin() = 0;
  // vf26.
  // 0x1456490(actor, &w, clip, &cfg) with the clip of Handle_Get(anim +0x70), EntityRegistry_Lookup 0xba9da60
  // (state::TransitionWindowFill over the clip's events).
  virtual void FillWindow(state::TransitionWindow& w) = 0;
  virtual float ConfigFloat(uint32_t key) = 0;          // EntityConfig_Float 0x3256e90 of vf29's config
  virtual void RootCompWindow(float* start, float* end) = 0;  // root component +0x94 / +0x98
  // The clip (as FillWindow) exists: *p = 0x28da300(clip, &out, entity, t, 0xbc899af4, 0x2af4760()) +0x30.
  virtual bool ClipOffset(float t, Vec3* p) = 0;
  // vf28.
  virtual void TargetHold(float t) = 0;  // 0x1248fc0(actor, target actor, t, &+0x160)
};

// 0x1456130(probe, 1): the trajectory probe at +0x188 reset (all of it).
void ProbeReset(TweakSync& s);

// vf10 0x1256200, before each OnEnter: the base reset 0x1247060 (InitProcessor, window 1e30, heading = the entity's
// row 2 / scale, base fields, probe reset), then the clock source, probe reset, dir / web point / offset zero, start
// = target = the actor position, rates 1, scale 1, flags, locator (0, 0, 0.5), hunter and mode 0, f56c 2.
void Reset(TweakSync& s, EnterEngine& e);

// 0x2afae80(&l, entity, M, 0): the location on the target entity with the local frame M.
void LocationInit(TargetLocation& l, bool entity, uint32_t id, const Mat4& m);

// vf11 0x1256340: HeroStateMeleeBase::vf11 0x1247170 (State_OnEnter; move, f154, sub-location, stance from d; the
// move's targets; the heading from d +0x23 above 0.01, else the entity's row 2; the target location; vf21 0x12565b0;
// five event handlers), the CeilingCushioner, two event handlers, then vf29 0x1248060: vf22 0x1256940, vf23
// 0x12569d0, vf24 0x1256a20, vf25 0x1256dc0, vf26 0x1256f30, vf27 Begin, vf28 0x1247ff0.
void Enter(TweakSync& s, const state::MeleeData& d, const EnterGlobals& g, EnterEngine& e);

// The hero's TargetSpaceChecker (ClassInfo 0xae97840) entry of a target (0x150 bytes at checker +0x48 + i 0x150).
struct TargetSpaceSlot {
  uint32_t handle;      // +0x00 the target's handle
  uint8_t pad04[0x14 - 0x04];
  float step;           // +0x14 the angle between directions (rad)
  Vec3 base;            // +0x18 direction 0 (direction i: base turned about Y by i * step)
  uint8_t pad24[0x26 - 0x24];
  uint8_t flags;        // +0x26 bit 0 used
  uint8_t pad27[0xf8 - 0x27];
  float free[21];       // +0xf8 the free distance along each direction
  uint8_t valid;        // +0x14c
  uint8_t pad14d[0x150 - 0x14d];
};
static_assert(sizeof(TargetSpaceSlot) == 0x150 && offsetof(TargetSpaceSlot, free) == 0xf8 &&
              offsetof(TargetSpaceSlot, valid) == 0x14c);

// 0xb58280(checker, handle, -1): the used slot of the handle (the first of 16), null when that slot is not valid.
const TargetSpaceSlot* TargetSpaceFind(const TargetSpaceSlot (&slots)[16], uint32_t handle);

// 0xb580b0(checker, &dir, slot, reach, minDot) with the slot's target resolved (0x28a8970) at tpos: of the 21
// directions with a free distance above reach whose XZ dot with the direction from the target to the hero is at
// least minDot, the one with the largest dot.
bool TargetSpaceQuery(const TargetSpaceSlot& slot, bool resolved, const Vec3& hero, const Vec3& tpos, float reach,
                      float minDot, Vec3* dir);

}  // namespace msm2::swingkick
