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
  uint8_t pad140[4];
  Vec3 heading;         // +0x144 target modes 1/2 move along it
  uint8_t pad150[0x3d4 - 0x150];
  Vec3 probePos;        // +0x3d4 trajectory probe (state at +0x188) hit position
  uint8_t pad3e0[0x42c - 0x3e0];
  uint8_t probeHit;     // +0x42c
  uint8_t pad42d[0x45c - 0x42d];
  launch::MotionWarp warp;  // +0x45c phase 1 motion warp toward target
  uint32_t sweeps[4];   // +0x4fc collision avoidance sweeps issued last frame
  Vec3 target;          // +0x50c warp target (vf27: the enemy's position, or hero + heading * +0x5b8)
  Vec3 dir;             // +0x518
  Vec3 start;           // +0x524 hero position at OnEnter
  uint8_t pad530[0x53c - 0x530];
  Vec3 offset;          // +0x53c approach offset: XZ length back along dir, y down
  Vec3 approach;        // +0x548 phase 0 approach point (start - dir * |offset.xz| - offset.y)
  uint8_t pad554[0x560 - 0x554];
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
  uint8_t pad5bc[8];
  uint8_t flags;        // +0x5c4
  uint8_t flags2;       // +0x5c5
  uint8_t pad5c6[2];
};
static_assert(offsetof(TweakSync, object) == 0x13c && offsetof(TweakSync, offset) == 0x53c && offsetof(TweakSync, approach) == 0x548 &&
              offsetof(TweakSync, heading) == 0x144 && offsetof(TweakSync, probePos) == 0x3d4 &&
              offsetof(TweakSync, probeHit) == 0x42c && offsetof(TweakSync, warp) == 0x45c &&
              offsetof(TweakSync, sweeps) == 0x4fc &&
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

}  // namespace msm2::swingkick
