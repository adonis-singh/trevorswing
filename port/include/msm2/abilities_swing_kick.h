// Swing kick: HeroStateMeleeTweakSync (0x5c8, vtable 0x544b390), the motion-warped melee state the kick plays in
// (docs/re/abilities/swing-kick.md).
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/math.h"

namespace msm2::swingkick {

struct TweakSync {
  uint8_t pad0[0x13c];
  uint32_t object;      // +0x13c target object handle (0x28a8970 resolves it)
  uint32_t move;        // +0x140 melee move handle (0xfbe2c0 resolves it)
  Vec3 heading;         // +0x144 target modes 1/2 move along it
  uint8_t pad150[0x3d4 - 0x150];
  Vec3 probePos;        // +0x3d4 trajectory probe (state at +0x188) hit position
  uint8_t pad3e0[0x42c - 0x3e0];
  uint8_t probeHit;     // +0x42c
  uint8_t pad42d[0x454 - 0x42d];
  uint8_t f454;         // +0x454 bit 5 cleared when the warp ends
  uint8_t f455;         // +0x455 bit 7: AlignFrame runs once (flags bit 1)
  uint8_t pad456[0x458 - 0x456];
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
static_assert(offsetof(TweakSync, locator) == 0x554 &&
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

// The WebLineEventManager's far end points (manager +0xc8): a mask of the points set and 11 points.
struct WebLinePoints {
  uint64_t mask;      // +0xc8
  Vec3 points[11];    // +0xd0
};
static_assert(offsetof(WebLinePoints, points) == 8);

// 0x10330e0(mgr, &p, i): point i (mask bit i); i == -1 or i >= 11: every point, mask 0x7ff. Other negative i throw.
void SetWebLinePoint(WebLinePoints& m, const Vec3& p, int32_t i);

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
  virtual void BaseBegin() = 0;                         // HeroStateMeleeBase::vf27 0x1247e20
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
  // The WebLineEventManager 0x29bd7b0([[this+0xf0]+0x178]+100): its points (+0xc8), null when the handle is empty.
  virtual WebLinePoints* WebLineManager() = 0;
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

}  // namespace msm2::swingkick
