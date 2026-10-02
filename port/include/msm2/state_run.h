// HeroStateRun / HeroStateRunLocal: walk, run and sprint on the ground (docs/re/abilities/ground-locomotion.md).
// Processor 0xb248790 (0x188), driver RunLocal 0xb2488c0 (0x358).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// SpeedIndex (+0x188, message member 8011f4c8).
enum RunGait : int32_t { kGaitWalk = 0x17, kGaitRun = 0x18, kGaitSprint = 0x19 };

struct RunDriver {
  uint8_t base[0x144];
  uint8_t phase;          // +0x144 phase timer (0x3676890 on it): the phase id; 2 start, 3 stop, 5, 6, 9 platform
  uint8_t phaseTimer[0xb];
  uint32_t flags150;      // +0x150
  uint8_t f154;           // +0x154
  uint8_t pad155[3];
  Vec3 dir;               // +0x158 desired direction (vf32)
  uint8_t pad164[0xc];
  float stick;            // +0x170 stick magnitude
  float startFade;        // +0x174 the start's speed fades out from 0.03 to 0.10
  uint8_t pad178[8];
  float walkTime;         // +0x180 time at walk after a faster gait (0.25 before walk is taken)
  float slowTime;         // +0x184 time a slower gait was asked for in a start or stop
  int32_t gait;           // +0x188 RunGait, -1 before the first frame
  uint8_t pad18c[0x10];
  int32_t direction;      // +0x19c message member Direction (bcb74ebf); 0xd and 0xe keep the start's side
  float accel;           // +0x1a0 vf22's acceleration over the speed ramp
  uint8_t pad1a4[4];
  uint8_t gaitHold;       // +0x1a8 the gait does not change
  uint8_t gaitHeld;       // +0x1a9 a change was held this frame
  uint8_t pad1aa[0x1a];
  Vec3 stopDir;           // +0x1c4 the stop's root motion direction
  Vec3 startStick;        // +0x1d0 the stick direction the start began with
  Vec3 startDir;          // +0x1dc the start's facing request direction
  int32_t f1e8;           // +0x1e8 message member c9a08f92
  int32_t f1ec;           // +0x1ec f1e8 as last sent in the Update message
  uint8_t pad1f0[0xc];
  float startRootEnd;     // +0x1fc the start moves by root motion until this graph time
  float startTurnEnd;     // +0x200 the start turns toward the stick until this graph time
  float f204;             // +0x204
  float phase5Hold;       // +0x208 in phase 5 the gait holds until this time in phase
  uint8_t pad20c[0xc];
  uint8_t slowStop;       // +0x218
  uint8_t quickStart;     // +0x219 a faster gait came within 0.15 s of the phase start
  uint8_t f21a;           // +0x21a
  uint8_t pad21b[0xd];
  float gaitHoldTime;     // +0x228 the gait holds while above 0.0001
  uint8_t pad22c[0x10];
  int32_t inputMode;      // +0x23c 1, 4, 5 analog stick; 3 with +0x240 run; 2
  uint8_t runHeld;        // +0x240
  uint8_t sprint;         // +0x241
  uint8_t pad242[0x2a];
  float f26c;             // +0x26c above 0.0001 the acceleration is 300 x the ramp (at least 0.05)
  uint8_t pad270[4];
  float cameraAngle;      // +0x274 stick angle in the camera-facing basis
  uint8_t pad278[0x18];
  float forcedTime;       // +0x290 OnEnter data +0x33: the forced gait holds while above 0
  int32_t forcedGait;     // +0x294 data +0x37
  float forcedSprint;     // +0x298 data +0x3b: the sprint speed fraction while forced
  uint8_t pad29c[0x10];
  uint8_t rootRec[0x78];  // +0x2ac last copy of the graph's root motion record (+0x5b0); +0x14 the root position
  int32_t turnMode;       // +0x324 0 the stick, 1 turn to the actor's forward, 2 the same scaled by the steering config
  float turnTime;         // +0x328
  uint8_t pad32c[0x1c];
  float platformTime;     // +0x348 time with the mover's +0x45c at 1
  uint8_t f34c;           // +0x34c 1 the speed jumps to the target, 8 the start/stop drives the motion
  uint8_t f34d;           // +0x34d 2 the stop's direction, 8 no motion while +0x45c is 1
  uint8_t pad34e[0xa];
};
static_assert(offsetof(RunDriver, flags150) == 0x150 && offsetof(RunDriver, stick) == 0x170 &&
              offsetof(RunDriver, gait) == 0x188 && offsetof(RunDriver, direction) == 0x19c &&
              offsetof(RunDriver, gaitHold) == 0x1a8 && offsetof(RunDriver, stopDir) == 0x1c4 &&
              offsetof(RunDriver, startDir) == 0x1dc && offsetof(RunDriver, f1ec) == 0x1ec &&
              offsetof(RunDriver, startTurnEnd) == 0x200 && offsetof(RunDriver, cameraAngle) == 0x274 &&
              offsetof(RunDriver, phase5Hold) == 0x208 && offsetof(RunDriver, slowStop) == 0x218 &&
              offsetof(RunDriver, gaitHoldTime) == 0x228 && offsetof(RunDriver, inputMode) == 0x23c &&
              offsetof(RunDriver, sprint) == 0x241 && offsetof(RunDriver, forcedTime) == 0x290 &&
              offsetof(RunDriver, accel) == 0x1a0 && offsetof(RunDriver, startRootEnd) == 0x1fc &&
              offsetof(RunDriver, f21a) == 0x21a && offsetof(RunDriver, f26c) == 0x26c &&
              offsetof(RunDriver, rootRec) == 0x2ac && offsetof(RunDriver, turnMode) == 0x324 &&
              offsetof(RunDriver, platformTime) == 0x348 && offsetof(RunDriver, f34d) == 0x34d &&
              sizeof(RunDriver) == 0x358);

// The frame's speed table (phase A input block, filled by vf40 / vf41 / vf20).
struct RunSpeeds {
  float walkMin, walkMax;      // +0x00
  float runMin, runMax;        // +0x08
  float sprintMin, sprintMax;  // +0x10
  float walkStick;             // +0x18 stick magnitude where run starts
};

struct RunSpeedEnv {
  virtual float TimeInPhase() = 0;     // State_TimeInPhase 0x3673d20(driver, 0)
  virtual float PhaseTimerAge() = 0;   // 0x3676890(driver +0x144)
};

// 0x1307780(driver, dt, speeds): picks the gait (+0x188) and returns the target speed. stickMin: global 0x99c1820.
float RunSpeed(RunDriver& d, float dt, const RunSpeeds& s, float stickMin, RunSpeedEnv& env);

// The actor's forward: [actor] row 2 (+0x20) over +0x78 (0 when not > 0), (0, 0, 1) without a transform.
Vec3 ActorForward(const float* xf);

struct RunFacingIn {
  const float* actorXf;  // [actor], null without one
  Vec3 moverUp;          // MoverStandard +0x2f8
  Vec3 moverForward;     // MoverStandard +0x680
  bool cache1c0;         // HeroPointerCache +0x1c0 non-null
};

struct RunFacingEnv {
  // 0x144d8a0(actor, &dir): HeroCameraManager's direction while HeroMacroState is in a camera-facing mode.
  virtual bool CameraFacing(Vec3* dir) = 0;
  virtual float GraphTime() = 0;                   // 0x28cc750([cache+0x50], 0)
  virtual void ClearMoverF69c() = 0;               // MoverStandard +0x69c = 0
  virtual bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], ...)
};

// RunLocal vf23 0x1303ab0(driver, &out, stick dir, stick magnitude): the facing.
Vec3 RunFacing(RunDriver& d, const Vec3& dir, float mag, const RunFacingIn& in, RunFacingEnv& env);

// Speed config of a gait on [cache+0x80]: 0x107c810 run, 0x107cfb0 walk, 0x107ccb0 sprint.
struct RunSpeedCfg {
  uint8_t pad[0x20];
  float accelStart, accelEnd;  // +0x20 acceleration across the ramp
  float rampStart, rampEnd;    // +0x28 TimeInState range of the ramp
  float minSpeed;              // +0x30
  float decel;                 // +0x34
};
// Steering config on [cache+0x80]: 0x107c820 run, 0x107cfe0 walk, 0x107ccc0 sprint.
struct RunSteerCfg {
  uint8_t pad[0x2c];
  float turnBlend;             // +0x2c turn mode 2's slerp fraction
};

struct RunMotionIn {
  const float* actorXf;    // [actor], null without one
  int8_t moverMode;        // MoverStandard +0x45c
  const uint8_t* graphRoot;  // [cache+0x50] +0x5b0, the graph's root motion record (0x78 bytes)
  float graphSide;         // [cache+0x50] +0x54c phase 9 moves this far along the actor's side per frame
};

struct RunMotionEnv {
  virtual float GraphTime() = 0;                     // 0x28cc750([cache+0x50], 0)
  virtual Vec3 MoverVelocity() = 0;                  // [cache+0xf8] vf+0x80(excludePlatform = 1)
  virtual float TimeInState() = 0;                   // State_TimeInState 0x3673d70(driver)
  virtual const RunSpeedCfg& SpeedCfg(int32_t gait) = 0;
  virtual const RunSteerCfg& SteerCfg(int32_t gait, bool sprint) = 0;  // walk's, then sprint's when sprinting
  virtual Mat4 ActorXform() = 0;                     // 0x3967b0([driver+0x10])
};

// RunLocal vf22 0x13030c0(driver, &out, &dir, -, -, speed, target, dt): this frame's motion (Action member Motion).
Vec3 RunMotion(RunDriver& d, const Vec3& dir, float speed, float target, float dt, const RunMotionIn& in,
               RunMotionEnv& env);

}  // namespace msm2::state
