// HeroStateRun / HeroStateRunLocal: walk, run and sprint on the ground (docs/re/abilities/ground-locomotion.md).
// Processor 0xb248790 (0x188), driver RunLocal 0xb2488c0 (0x358).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/mover.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// SpeedIndex (+0x188, message member 8011f4c8).
enum RunGait : int32_t { kGaitWalk = 0x17, kGaitRun = 0x18, kGaitSprint = 0x19 };

struct RunDriver {
  uint8_t base[0xf0];
  const void* updateType; // +0xf0 message type HeroStateRunUpdate (0x3505f00)
  const void* actionType; // +0xf8 message type HeroStateRunAction
  uint8_t base100[0x40];
  uint32_t driftHandle;   // +0x140 component 0xb1f2010's +0x1c (0x28a42c0); Drift resolves it, OnExit releases it
  uint8_t phase;          // +0x144 phase timer (0x3676890 on it): the phase id; 2 start, 3 stop, 5, 6, 9 platform
  uint8_t prevPhase;      // +0x145 the phase before the last change
  uint8_t phaseFlags;     // +0x146 1 set once; 2, 4, 8 pick the clock (0x3676910)
  uint8_t pad147;
  float phaseStart;       // +0x148 clock at the last SetPhase
  uint8_t phaseClock[4];  // +0x14c the entity clock's handle (flag 8)
  uint32_t flags150;      // +0x150
  uint8_t f154;           // +0x154
  uint8_t phaseAtStep;    // +0x155 the phase when vf110 last began
  uint8_t pad156[2];
  Vec3 dir;               // +0x158 desired direction (vf32)
  Vec3 prevDir;           // +0x164 dir of the last frame with the stick at 0.01 or more
  float stick;            // +0x170 stick magnitude
  float startFade;        // +0x174 the start's speed fades out from 0.03 to 0.10
  float prevStick;        // +0x178 stick of the last frame
  uint8_t f17c;           // +0x17c message member cb342342 (with sprinting in the stop)
  uint8_t prevF17c;       // +0x17d
  uint8_t pad17e[2];
  float walkTime;         // +0x180 time at walk after a faster gait (0.25 before walk is taken)
  float slowTime;         // +0x184 time a slower gait was asked for in a start or stop
  int32_t gait;           // +0x188 RunGait, -1 before the first frame
  int32_t prevGait;       // +0x18c gait at the end of the last frame
  int32_t f190;           // +0x190 vf 0x148: graph enum 0x6341694 as a gait index
  int32_t prevF190;       // +0x194
  int32_t startGaitIndex; // +0x198 the gait index (graph enum 0x6341694) when the start began
  int32_t direction;      // +0x19c message member Direction (bcb74ebf); 0xd and 0xe keep the start's side
  float accel;           // +0x1a0 vf22's acceleration over the speed ramp
  float f1a4;             // +0x1a4 [0]
  uint8_t gaitHold;       // +0x1a8 the gait does not change
  uint8_t gaitHeld;       // +0x1a9 a change was held this frame
  uint8_t rawStick;       // +0x1aa the actor has component 0xb1f8110: dir is the unsmoothed stick
  uint8_t pad1ab;
  Vec3 startSide;         // +0x1ac the actor's rows when the start / turn began; identity without one
  Vec3 startUp;           // +0x1b8
  Vec3 stopDir;           // +0x1c4 the actor's forward then: the stop's root motion direction
  Vec3 startStick;        // +0x1d0 the stick direction the start began with
  Vec3 startDir;          // +0x1dc the start's facing request direction
  int32_t f1e8;           // +0x1e8 message member c9a08f92
  int32_t f1ec;           // +0x1ec f1e8 as last sent in the Update message
  int32_t f1f0;           // +0x1f0 [-1]
  uint8_t f1f4;           // +0x1f4 message member AnimRateScale (c6d5613e)
  uint8_t pad1f5[3];
  float phaseEventTime;   // +0x1f8 next 0x3bff28c9 event time after the phase time (the last one without +0x34d bit 2)
  float startRootEnd;     // +0x1fc the start moves by root motion until this graph time
  float startTurnEnd;     // +0x200 the start turns toward the stick until this graph time
  float f204;            // +0x204 the start / stop allows idle from this phase time (AllowIdleTransition event)
  float phase5Hold;       // +0x208 in phase 5 the gait holds until this time in phase
  float f20c;             // +0x20c reset with the event times; the stop ends at this graph time with 0x115c720
  int32_t allowIdleValue; // +0x210 the AllowIdleTransition event's +0x144
  float f214;             // +0x214 the stop ends once time in state passes this, when positive
  uint8_t slowStop;       // +0x218
  uint8_t quickStart;     // +0x219 a faster gait came within 0.15 s of the phase start
  uint8_t f21a;           // +0x21a
  uint8_t pad21b;
  float f21c;             // +0x21c event 0xdaa19778's time
  float f220;             // +0x220 0.75 x Sat((time in state - 0.1) / 0.9); 0 for Mary Jane
  uint8_t startDone;      // +0x224 the start's phase time passed +0x204
  uint8_t pad225[3];
  float reverseTime;      // +0x228 time the stick has pointed back against the run; the gait holds while above 0.0001
  float stickHeldTime;    // +0x22c time with the stick at 0.7 or more
  Vec3 reverseDir;        // +0x230 the stick direction while reversed
  int32_t inputMode;      // +0x23c 1, 4, 5 analog stick; 3 with +0x240 run; 2
  uint8_t runHeld;        // +0x240
  uint8_t sprint;         // +0x241
  uint8_t sprintArmed;    // +0x242
  uint8_t f243;           // +0x243 with the sprint, stops go to phase 4 / 7 (not 1)
  float sprintCooldown;   // +0x244 0.5 after the sprint changes; it can change again below 0.0001
  float sprintHold;       // +0x248 0.2 when the sprint starts; it stays on while above 0.0001
  Vec3 momentum;          // +0x24c sprint momentum along the motion, length 0..1
  float straightBlend;    // +0x258 0 turned .. 1 facing the mover's wanted forward: blends the run / sprint speeds
  float straightRate;     // +0x25c the blend's rate toward 1, 0.25 .. 0.38 per second, growing 6 per second
  Vec3 wallNormal;        // +0x260 the wall the motion slides along, flattened off the mover's up
  float wallTime;         // +0x26c 0.15 when the motion pushes into a wall, counts down by the frame time; above
                          // 0.0001 the acceleration is 300 x the ramp (at least 0.05)
  uint8_t prevWallContact;  // +0x270 the mover's contact flag of the last frame
  uint8_t wallSide;       // +0x271 the contact is on the actor's +x side
  uint8_t pad272[2];
  float cameraAngle;      // +0x274 stick angle in the camera-facing basis
  float backTime;         // +0x278 time with the stick behind the run below 0.8 magnitude
  float twist;            // +0x27c message member Twist (31b78a49)
  Vec3 forcedDir;         // +0x280 the stick direction while +0x28c runs
  float timer28c;         // +0x28c counts down by dt
  float forcedTime;       // +0x290 OnEnter data +0x33: the forced gait holds while above 0, counts down by dt
  int32_t forcedGait;     // +0x294 data +0x37
  float forcedSprint;     // +0x298 data +0x3b: the sprint speed fraction while forced
  float liftFeet;         // +0x29c moves toward 0.15 while sprinting, else 0, at 2 per second
  uint32_t startClip;     // +0x2a0 the start's clip
  uint32_t turnClip;      // +0x2a4 the turn-around's clip, also the start's with +0x34d bit 1
  uint32_t clip2a8;       // +0x2a8 OnEnter data +0x27 [0xccf0abb4]
  uint8_t rootRec[0x78];  // +0x2ac last copy of the graph's root motion record (+0x5b0); +0x14 the root position
  int32_t turnMode;       // +0x324 0 the stick, 1 turn to the actor's forward, 2 the same scaled by the steering config
  float turnTime;         // +0x328
  Vec3 avoidPush;         // +0x32c velocity pushing the hero around avoid points, blended at 4 per second
  Vec3 idleDir;           // +0x338 with +0x34f bit 1 the idle transition's facing direction
  float f344;             // +0x344 [0]
  float platformTime;     // +0x348 time with the mover's pubMode at 1
  uint8_t f34c;           // +0x34c 1 the speed jumps to the target, 8 the start/stop drives the motion
  uint8_t f34d;           // +0x34d 2 the stop's direction, 8 no motion while the mover's pubMode is 1
  uint8_t f34e;           // +0x34e
  uint8_t f34f;           // +0x34f 1 the [cache+0x1a0] effect is on, 4 message member 955047ae (vf 0x198), 8 the
                          // AllowIdleTransition event's flag
  float lookUntil;        // +0x350 phase B refreshes the look while the clock is before this (always when negative)
  uint8_t pad354[4];
};
static_assert(offsetof(RunDriver, flags150) == 0x150 && offsetof(RunDriver, stick) == 0x170 &&
              offsetof(RunDriver, gait) == 0x188 && offsetof(RunDriver, direction) == 0x19c &&
              offsetof(RunDriver, gaitHold) == 0x1a8 && offsetof(RunDriver, stopDir) == 0x1c4 &&
              offsetof(RunDriver, startDir) == 0x1dc && offsetof(RunDriver, f1ec) == 0x1ec &&
              offsetof(RunDriver, startTurnEnd) == 0x200 && offsetof(RunDriver, cameraAngle) == 0x274 &&
              offsetof(RunDriver, phase5Hold) == 0x208 && offsetof(RunDriver, slowStop) == 0x218 &&
              offsetof(RunDriver, reverseTime) == 0x228 && offsetof(RunDriver, inputMode) == 0x23c &&
              offsetof(RunDriver, sprint) == 0x241 && offsetof(RunDriver, forcedTime) == 0x290 &&
              offsetof(RunDriver, accel) == 0x1a0 && offsetof(RunDriver, startRootEnd) == 0x1fc &&
              offsetof(RunDriver, f21a) == 0x21a && offsetof(RunDriver, wallTime) == 0x26c &&
              offsetof(RunDriver, rootRec) == 0x2ac && offsetof(RunDriver, turnMode) == 0x324 &&
              offsetof(RunDriver, platformTime) == 0x348 && offsetof(RunDriver, f34d) == 0x34d &&
              offsetof(RunDriver, f17c) == 0x17c && offsetof(RunDriver, prevF190) == 0x194 &&
              offsetof(RunDriver, f1f4) == 0x1f4 && offsetof(RunDriver, startDone) == 0x224 &&
              offsetof(RunDriver, momentum) == 0x24c && offsetof(RunDriver, twist) == 0x27c &&
              offsetof(RunDriver, timer28c) == 0x28c && offsetof(RunDriver, liftFeet) == 0x29c &&
              offsetof(RunDriver, f34f) == 0x34f && offsetof(RunDriver, prevDir) == 0x164 &&
              offsetof(RunDriver, prevStick) == 0x178 && offsetof(RunDriver, prevF17c) == 0x17d &&
              offsetof(RunDriver, rawStick) == 0x1aa && offsetof(RunDriver, reverseDir) == 0x230 &&
              offsetof(RunDriver, sprintArmed) == 0x242 && offsetof(RunDriver, sprintHold) == 0x248 &&
              offsetof(RunDriver, backTime) == 0x278 && offsetof(RunDriver, forcedDir) == 0x280 &&
              offsetof(RunDriver, avoidPush) == 0x32c && offsetof(RunDriver, wallNormal) == 0x260 &&
              offsetof(RunDriver, wallSide) == 0x271 && offsetof(RunDriver, straightBlend) == 0x258 &&
              offsetof(RunDriver, phaseEventTime) == 0x1f8 && offsetof(RunDriver, allowIdleValue) == 0x210 &&
              offsetof(RunDriver, f21c) == 0x21c && offsetof(RunDriver, phaseStart) == 0x148 &&
              offsetof(RunDriver, f214) == 0x214 && offsetof(RunDriver, startSide) == 0x1ac &&
              offsetof(RunDriver, turnClip) == 0x2a4 && offsetof(RunDriver, startGaitIndex) == 0x198 &&
              offsetof(RunDriver, idleDir) == 0x338 && offsetof(RunDriver, lookUntil) == 0x350 &&
              sizeof(RunDriver) == 0x358);

// The frame's speed table (phase A input block, filled by vf40 / vf41 / vf20).
struct RunSpeeds {
  float walkMin, walkMax;      // +0x00
  float runMin, runMax;        // +0x08
  float sprintMin, sprintMax;  // +0x10
  float walkStick;             // +0x18 stick magnitude where run starts
};

struct RunStateEnv {
  virtual Vec3 MoverVelocity() = 0;                  // [cache+0xf8] vf+0x80(excludePlatform = 1)
  virtual float TimeInState() = 0;                   // State_TimeInState 0x3673d70(driver)
  virtual float TimeInPhase() = 0;                   // State_TimeInPhase 0x3673d20(driver, 0)
  virtual Mat4 ActorXform() = 0;                     // 0x3967b0([driver+0x10])
  virtual float PhaseTimerAge() = 0;                 // 0x3676890(driver +0x144)
};

// AllowIdleTransitionEvent (ctor 0x20dd3e0, reset vf 0x50 0x20f3ba0): +0x144 0 and +0x148 1 unless the payload
// (0x30a38f0) sets them.
struct RunIdleEvent {
  int32_t value;  // +0x144, payload field DriverName 0x7a8704f5
  uint8_t flag;   // +0x148, payload field 0xb095e675
};
// Event 0x372bbe14 of the graph's clip 0x28b6720(0xba9da60, Handle_Get([cache+0x50] +0x70)); both false without one.
struct RunIdleEvents {
  bool track;          // 0x32577b0 over the clip (0, +0x400 x +0x3f4)
  RunIdleEvent trackEv;
  bool cfg;            // 0x3256dd0([driver+0x10], clip, 0x372bbe14)
  float cfgTime;       // its +8
  RunIdleEvent cfgEv;
};

struct RunPhaseEventsEnv : virtual RunStateEnv {
  virtual uint32_t EventTimes(uint32_t hash, float* out, uint32_t max) = 0;  // 0x3256a00([driver+0x10], ..., 0)
  virtual float EventTime(uint32_t hash) = 0;                                // 0x3256ed0([driver+0x10], hash, 0)
  virtual RunIdleEvents AllowIdleEvents() = 0;
};

struct RunPhaseEnv : virtual RunStateEnv {
  virtual float PhaseClock() = 0;                    // 0x3676910's clock, picked by +0x146
  virtual float GraphTime() = 0;                     // 0x28cc750([cache+0x50], 0)
  virtual bool GraphNearEnd() = 0;                   // 0x28cb900(graph, 0.05, 0)
  virtual bool LayerLooping() = 0;                    // 0x28cb8c0(graph, 0): the layer's current instance +0x4 bit 2
  virtual bool GraphRunning() = 0;                   // graph +0xa0 bit 0 set and +0xa8 bit 0 clear
  virtual bool AvoidHoldsGait() = 0;                 // [cache+0x2c0] +0x174 bit 1
  virtual bool HasCombat() = 0;                      // 0x115c720([cache+0xd8])
  virtual int32_t CrowdMode() = 0;                   // global 0xb2488a4
  virtual void ClearMoverFacingSpeed() = 0;          // [cache+0xf8] +0x69c = 0
  virtual bool ClipAvailable(uint32_t hash) = 0;     // 0x32580f0([driver+0x10], hash, 1)
  virtual int32_t GaitIndex() = 0;                    // 0x30bcfd0([0x9e9ba70], 0x28cc260([cache+0x50], 0x6341694))
  virtual int32_t CurrentClipId() = 0;                // [0x28b6720(0xba9da60, Handle_Get([cache+0x50] +0x70))]
  // The clip by hash: 0x28b6720(0xba9da60, 0x28ce180(graph, hash)), false without one; ClipRelease 0x28cc150 ends it
  // either way.
  virtual bool ClipAcquire(uint32_t hash) = 0;
  virtual void ClipVar(uint32_t var, int32_t index) = 0;  // 0x28f3b50(clip vars, var, [[0x9e9ba70] +0x20][index])
  virtual void ClipEnum(uint32_t var, int32_t value) = 0;  // 0x28dafe0(clip, value, var)
  virtual bool ClipReady() = 0;                       // 0x28d7b40(clip, 0) != 0
  virtual void ClipRelease() = 0;
};

// 0x3676910(driver +0x144, phase).
void SetPhase(RunDriver& d, uint8_t phase, RunPhaseEnv& env);
// Driver vf 0x190 0x13062d0: the stop has ended. [cache+0x50] is never null here.
bool RunStopEnded(RunDriver& d, RunPhaseEnv& env);
// 0x1308390: the run <-> walk gait index switch (+0x190 / +0x194 1 and 2) starts its clip in phase 6.
bool RunGaitSwitch(RunDriver& d, RunPhaseEnv& env);
// Driver vf 0x160 0x1305850 (vf 0x158 is 1 for Run): the walk <-> run gait switch starts its clip in phase 5, unless
// the avoid list holds the gait.
bool RunWalkRunSwitch(RunDriver& d, RunPhaseEnv& env);
// 0x1308250: phase 4 with clip 0xafd5ec47 when it is ready, else phase 7.
void RunStopClip(RunDriver& d, RunPhaseEnv& env);
// 0x13084c0: the turn-around clip +0x2a4 starts (direction 9 / 10 / 11 by the reversal +0x230 against the actor);
// false, with the start cleared, when it is not ready. +0x34c bit 6 blocks it (and sets bit 7).
bool RunTurnStart(RunDriver& d, RunPhaseEnv& env);
// Driver vf 0x170 0x1305c20: the start (phase 2) toward +0x158, direction 4 / 5 / 8 / 10 / 11; phase 4 or 1 when
// its clip is not ready.
void RunStart(RunDriver& d, RunPhaseEnv& env);
// Driver vf 0x110 0x1304ca0: the phase machine. 0 idle, 1 run, 2 start, 3 turn-around, 4 sprint stop, 5 / 6 gait
// switch, 7 stop, 8 / 9 crowd clips (CrowdMode 1 / 2 after 3 s of phase 1).
void RunPhaseStep(RunDriver& d, RunPhaseEnv& env);

// The Update message 0x1307c20 sends (StateDriver 0x3678e20), members by crc32 key.
struct RunUpdate {
  const Vec3* startDir;  // 0x3536d00's direction: +0x1dc while +0x1e8 is set, else null
  float yaw;             // 3cb31d7d the actor's heading plus the look yaw, wrapped to [-pi, pi)
  float pitch;           // 3ecc7218 the actor's pitch plus the look pitch, wrapped
  uint8_t gait;          // 8011f4c8
  bool hasF1e8;          // c9a08f92 is sent only when +0x1e8 changed since the last Update or with +0x154
  int32_t f1e8;
  int32_t direction;     // bcb74ebf
};

// [driver+0x110] (HeroTransitionManager) requests return true when the transition is taken.
struct RunTransitionEnv : virtual RunStateEnv {
  virtual bool FreeRunLaunch() = 0;                  // vf+0x330 0x1114d00(0): the free-run launch off the ground
  virtual bool TmTimePassed() = 0;                   // 0x1135fd0(tm): clock 0xc10e6e0 >= [tm+0xa80] (doubles)
  virtual bool WallRun() = 0;                        // vf+0x5c8 TransitionWallRun 0x1127070(8, 0, 0, 0.0)
  virtual bool Strafe() = 0;                         // vf+0x6e8 0x112e790(1, 0xc4a88e8a, 0, 0, 0): HeroStateStrafe
  // vf+0x6f0 0x112e950(data from 0x1134ec0 with +0 1, +4 0xc4a88e8a, +0x10 alerted): HeroStateStrafeStand
  virtual bool StrafeStand(bool alerted) = 0;
  virtual bool AimPreFire(uint32_t anim) = 0;        // vf+0x2a0 0x110f4e0(anim): HeroStateAimModePreFire
  virtual bool Tm113b4e0() = 0;                      // 0x113b4e0(tm, 1)
  virtual bool PathBlockedStop() = 0;                // vf+0x88 0x1103a90(1, 0): Idle with anim 0xcfaf971b
  // vf+0x68 TransitionIdle 0x1103080(0, 0, 0, flag, anim, dir, blend, 0, 0, 0, 0, 0.0, 0)
  virtual bool TransitionIdle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) = 0;
  virtual bool Alerted() = 0;                        // [cache+0x128] non-null with +0x68 != 0
  virtual bool CombatStance() = 0;                   // [cache+0x2a8] non-null with +0x50 == 2
  virtual Vec3 MoverFacing() = 0;                    // [cache+0xf8] +0x680
  virtual float LookYaw() = 0;                       // [cache+0x118] vf+0x58
  virtual float LookPitch() = 0;                     // [cache+0x118] vf+0x50
  virtual void LookRefresh(bool bit7) = 0;           // [cache+0x118]: +0x1b4 bit 7 = bit7, then 0xf68eb0(it, 0)
  virtual void SendUpdate(const RunUpdate& u) = 0;
};

// 0x1307c20: the Update message, sent by phase B and when Run hands over.
void RunSendUpdate(RunDriver& d, RunTransitionEnv& env);
// Driver vf 0xe0 0x1304730 (CheckTransitions): Run's exits (strafe, aim, idle, wall run); true when one is taken.
bool RunCheckTransitions(RunDriver& d, RunTransitionEnv& env);

// HeroTransitionManager ([driver+0x110], vtable 0x542ebe0) requests of driver vf 0xd8 (vf27) 0x1304320, each true
// when the transition is taken.
struct RunGroundEnv : virtual RunStateEnv {
  virtual bool TmBusy() = 0;                        // 0x113b030(tm)
  virtual bool Death() = 0;                         // +0x6f8 0x112eb90(0x85a6f299, 0)
  virtual bool Swim() = 0;                          // +0x700 0x112ede0(0, 0, 0)
  virtual bool Drag() = 0;                          // +0x490 0x11210b0(1, 0, 0, 1, 0, 0)
  virtual Vec3 FallVelocity() = 0;                  // 0x1137960(mover +0x2bc, &v, 0, 1): the horizontal mover velocity
  // +0xb0 TransitionFall 0x1103dc0(&vel, force, &request): the 0x1134e30 default request with +0x98 bit 3 = sprint.
  virtual bool Fall(const Vec3& vel, bool force, bool sprint) = 0;
  virtual bool CombatStance() = 0;                  // [cache+0x2a8] non-null with +0x50 == 2
  virtual bool Captured(bool allowIdle, uint32_t anim, float blend) = 0;  // +0x3b0 0x1119ae0
  virtual bool Run() = 0;                           // +0x78 0x11035c0
  virtual bool ProximityPickup() = 0;               // +0x728 0x112fb30
  virtual bool Tm113b8b0(uint32_t anim) = 0;        // 0x113b8b0(tm, anim)
  virtual bool PlaceCarryable() = 0;                // +0x740 0x1130920
  virtual bool PerchEnter() = 0;                    // +0x6b0 0x112d740
  virtual bool Tm1c0() = 0;                         // +0x1c0 0x110aa60
  virtual bool Parry() = 0;                         // +0xf8 0x11064e0(0)
  virtual bool Tm1f8() = 0;                         // +0x1f8 0x110af30
  virtual bool BotStruggle() = 0;                   // +0x4b0 0x1121890
  virtual bool Tm170(float t) = 0;                  // +0x170 0x1108b50(t)
  virtual bool Tm688() = 0;                         // +0x688 0x112d0b0(0, 0, 0)
  virtual bool WebYank() = 0;                       // +0x270 0x110dd50
  virtual bool WebZip(uint32_t mode) = 0;           // +0x3e0 0x111b670(mode, 0, 0)
  virtual bool WebLineFire() = 0;                   // +0x260 0x110c8a0(0, 1)
  virtual bool RunJump() = 0;                       // driver vf45 0x1305920 (port/state/ground_jump.cpp)
  virtual bool Roll(float t) = 0;                   // +0xc8 0x11048d0(t, 0, 0)
  virtual bool Tm98() = 0;                          // +0x98 0x1103c90
  virtual bool Tm720() = 0;                         // +0x720 0x112f8f0
  virtual bool BeamMove() = 0;                      // +0x6b8 0x112d910(1)
  virtual bool GroundWallEngage() = 0;              // +0x640 0x112b6c0
  virtual bool YankCollectible() = 0;               // +0x250 0x110c770
  virtual float GraphTime() = 0;                    // 0x28cc750([cache+0x50], 0)
};

// Driver vf 0xd8 0x1304320: the ground exits Run shares with 3 other classes (death, swim, drag, fall, the
// requests in between, while +0x28c is 0 the ones that need a free hero); true when one is taken.
bool RunGroundTransitions(const RunDriver& d, RunGroundEnv& env);
bool RunPastStopEnd(const RunDriver& d, RunGroundEnv& env);  // vf37 0x13054f0

struct RunTransitionsEnv : RunGroundEnv, virtual RunTransitionEnv {
  virtual bool Ready() = 0;                         // 0x115e000([cache+0xd8])
};
// Driver vf12 0x1302b90: when Ready, vf 0xd8 then vf 0xe0 (RunCheckTransitions).
bool RunTransitions(RunDriver& d, RunTransitionsEnv& env);

struct RunPhaseBIn {
  double clock;            // global 0xc10e6e0
  float updateInterval;    // global 0x99e8170: the Update is resent after this long without a message
};

struct RunPhaseBEnv : virtual RunTransitionEnv {
  virtual void SendLook(float yaw, float pitch) = 0;  // StateDriver_SendMessageA 0x3678bf0: 3cb31d7d, 3ecc7218
  virtual void GraphUpdate() = 0;                     // [cache+0x50]: +0x48 |= 2, 0x28ce350(graph, 1), +0x48 &= ~2
  virtual float EventTime(uint32_t hash) = 0;         // 0x3256ed0([driver+0x10], hash, 0)
  virtual void SetCombatMode(uint8_t mode) = 0;       // 0x115ca20([cache+0xd8], mode): +0x888
  virtual void SetTurning(bool on) = 0;               // [cache+0x128] +0xc9a6
  virtual float TimeSinceMessage() = 0;               // StateDriver_TimeSinceMessage 0x3678de0(driver)
};

// RunLocal phase B 0x130a1d0: vf 0x108 0x1304ba0 (the look message, the graph update), vf 0x118 0x13053c0 (+0x20c from
// event 0x12e34fa1 via vf 0x138 0x1305560, combat mode 3, the turning flag), then the Update when due.
void RunPhaseB(RunDriver& d, const RunPhaseBIn& in, RunPhaseBEnv& env);

// Driver vf 0x140 0x13055c0 with its tail 0x1307f40: the start / stop event times, read once per phase.
void RunPhaseEvents(RunDriver& d, RunPhaseEventsEnv& env);
// 0x1307f40: the current clip's AllowIdleTransitionEvent, also called by JumpLand's vf40 every frame.
void RunAllowIdleTransitions(RunDriver& d, RunPhaseEventsEnv& env);

// 0x1307780(driver, dt, speeds): picks the gait (+0x188) and returns the target speed. stickMin: global 0x99c1820.
float RunSpeed(RunDriver& d, float dt, const RunSpeeds& s, float stickMin, RunStateEnv& env);

// The actor's forward: [actor] row 2 (+0x20) over +0x78 (0 when not > 0), (0, 0, 1) without a transform.
Vec3 ActorForward(const float* xf);

struct RunFacingIn {
  const float* actorXf;  // [actor], null without one
  bool cache1c0;         // HeroPointerCache +0x1c0 non-null
};

struct RunFacingEnv {
  // 0x144d8a0(actor, &dir): HeroCameraManager's direction while HeroMacroState is in a camera-facing mode.
  virtual bool CameraFacing(Vec3* dir) = 0;
  virtual float GraphTime() = 0;                   // 0x28cc750([cache+0x50], 0)
  virtual bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], ...)
};

// RunLocal vf23 0x1303ab0(driver, &out, stick dir, stick magnitude): the facing. m: [cache+0xf8].
Vec3 RunFacing(RunDriver& d, const Vec3& dir, float mag, mover::MoverStandard& m, const RunFacingIn& in,
               RunFacingEnv& env);

// Speed config of a gait on [cache+0x80]: 0x107c810 run, 0x107cfb0 walk, 0x107ccb0 sprint = SharedHeroConfig
// Motion.AccelItemList[1] / [0] / [2] (AccelData; +0x38 the TurnType).
struct RunSpeedCfg {
  uint8_t pad[0x20];
  float accelMin, accelMax;    // +0x20 acceleration across the ramp
  float rampStart, rampEnd;    // +0x28 TimeInState range of the ramp (C++ defaults 0.1, 0.7; not in the asset)
  float absoluteSpeedMin;      // +0x30
  float decel;                 // +0x34
};
// Steering config on [cache+0x80]: 0x107c820 run, 0x107cfe0 walk, 0x107ccc0 sprint = SharedHeroConfig
// Motion.TurnItemList[1] / [0] / [2] (TurnData; Peter's UniqueMotion lists are not used in the suit).
struct RunSteerCfg {
  uint8_t pad[0x20];
  float turnGain, turnDamp;    // +0x20 the mover's facing spring (processor vf22)
  float turnSpeedMax;          // +0x28 its max turn rate, degrees per second
  float inputFaceBlend;        // +0x2c turn mode 2's slerp fraction
  float leanInGain, leanInDamp;    // +0x30 the lean angle's spring while it shrinks (processor vf20)
  float leanOutGain, leanOutDamp;  // +0x38 while it grows
  float leanAngleMin, leanAngleMax;  // +0x40 the lean angle mapped to 0..1
};

struct RunMotionIn {
  const float* actorXf;    // [actor], null without one
  const uint8_t* graphRoot;  // [cache+0x50] +0x5b0, the graph's root motion record (0x78 bytes)
  float graphSide;         // [cache+0x50] +0x54c phase 9 moves this far along the actor's side per frame
};


struct RunMotionEnv : virtual RunStateEnv {
  virtual void MotionClipLookup() = 0;               // 0x13031ed: Handle_Get(graph+70), then28b6720; result unused
  virtual float GraphTime() = 0;                     // 0x28cc750([cache+0x50], 0)
  virtual const RunSpeedCfg& SpeedCfg(int32_t gait) = 0;
  // 0x107c820, then 0x107cfe0 for walk, then 0x107ccc0 when sprinting; the last one counts.
  virtual const RunSteerCfg& SteerCfg(int32_t gait, bool sprint) = 0;
};

// Driver vf 0x98 0x1302e50 (vf20 0x1302df0 passes 0x107ca30([cache+0x80]), the table for the speed index): the
// frame's speed table, run / sprint blended by how straight the actor faces the mover's wanted forward.
struct RunSpeedTable {
  uint8_t pad[0x20];
  float walkStick;         // +0x20
  float walkMin, walkMax;  // +0x24
  float runMin;            // +0x2c
  float runMax[2];         // +0x30 turned, straight
  float sprintMin[2];      // +0x38
  float sprintMax[2];      // +0x40
};
static_assert(offsetof(RunSpeedTable, sprintMax) == 0x40);

struct RunInputEnv : virtual RunStateEnv {
  virtual const RunSpeedTable& SpeedTable() = 0;     // 0x1452450(actor), else 0x10bac20([cache+0xf0]), else 0x107ca30
  virtual bool WalkStickFull() = 0;                  // 0x10badb0([cache+0xf0]): walkStick 1.01
  virtual float TrackerSprintBonus() = 0;            // [cache+0x250] +0x32c
  virtual float RunSpeedCut() = 0;                   // 0x10a7a00([cache+0x98])
};

void RunInput(RunDriver& d, RunSpeeds& out, float dt, const mover::MoverStandard& m, RunInputEnv& env);

// 0x1309840: the stick direction and magnitude, reversal and back-stick holds, input mode, sprint latch.
struct RunStickIn {
  const float* actorXf;    // [actor], null without one
  float stickMin;          // global 0x99c1820
  float walkBand;          // global 0x99e8174: a stick this far below walkStick is lifted to it
  double frameDt;          // global 0xc10e6e8
};

struct RunStickEnv : virtual RunStateEnv {
  virtual bool HasRawStickComponent() = 0;           // FindComponent(actor, 0xb1f8110) non-null
  virtual Vec3 StickDir(float smoothTime) = 0;       // driver vf 0x120(&out, smoothTime)
  virtual float StickMagnitude() = 0;                // 0x1136cb0([driver+0x110])
  virtual bool HalfStickZone() = 0;                  // FindComponent(actor, 0xb1eff90)+0x50 handle, 0x29e1050, 0x29de910
  virtual void StickModify(Vec3* dir, float* stick) = 0;  // 0xf31670(actor, dir, stick, 0, 0.7, 0, 0)
  virtual int32_t InputMode() = 0;                   // 0x10bac40([cache+0xf0])
  virtual bool Vf150() = 0;                          // driver vf 0x150
  virtual bool RunButton() = 0;                      // TM_Bit802_6 0x1138aa0([driver+0x110])
  virtual float TrackerStep() = 0;                   // 0xf33050([cache+0x250]), then its +0x2fc
};

void RunStick(RunDriver& d, float dt, const RunSpeeds& sp, const RunStickIn& in, RunStickEnv& env);

// 0x1306c60: steering around the avoid points of [cache+0x2c0] (+0x178 entries, +0x184 count), the twist +0x27c.
struct AvoidPoint {
  uint8_t pad0[4];
  Vec3 pos;                // +0x04
  uint8_t pad10[0xc];
  float radius;            // +0x1c above 2 ignored; below 0.5 slows the hero
  uint8_t pad20[2];
  uint8_t bump;            // +0x22
  uint8_t pad23;
};
static_assert(offsetof(AvoidPoint, radius) == 0x1c && offsetof(AvoidPoint, bump) == 0x22 && sizeof(AvoidPoint) == 0x24);

struct RunAvoidTuning {    // globals 0x99e8178..0x99e818c
  float aheadMin;          // a point counts when the motion points at it closer than this cosine
  float nearDist;          // closer than this to the motion line it pushes sideways
  float speedScaleMax;     // the push scales with speed / dt clamped to [1, this]
  float pushMax;
  float pushBlend;         // per second
  float pushSlow;          // a push above this slows the hero and is cut to it
};

struct RunAvoidIn {
  const AvoidPoint* points;
  int32_t count;
  RunAvoidTuning tuning;
  float slow[2];           // globals 0x99fd418 / 0x99fd41c: speed cap near a point, x target x dt, walk / sprint
};

struct RunAvoidEnv {
  virtual void AvoidBump() = 0;  // [cache+0x2b0] set: 0x418b20(it, 0xe6, 0), sound 0xd96ee165 with *0x29ba730(driver)
};

void RunAvoid(RunDriver& d, float dt, Vec3* motion, float target, const float* actorXf, const RunAvoidIn& in,
              RunAvoidEnv& env);

// 0x1306610: the motion slides along a wall, from the mover's contact or a component's point.
struct RunWallEnv {
  virtual bool WallComponent(Vec3* point) = 0;      // FindComponent(actor, 0xc22b880), 0x351f0e0(it), 0x351f080(it, &point)
  virtual void WallContactEnded(uint8_t side) = 0;  // unless [driver+0x110]+0x7d0 bit 8: 0x10917e0([cache+0x2b8], side)
};

void RunWall(RunDriver& d, Vec3* motion, const mover::MoverStandard& m, const float* actorXf, double frameDt,
             RunWallEnv& env);

// The Action message phase A sends (StateDriver_SendMessageA 0x3678bf0), members by crc32 key.
struct RunAction {
  Vec3 motion;            // cb86ef8f Motion
  Vec3 facing;            // b37847ee Facing
  float stick;            // 71e819a6 (+0x170)
  int32_t f1e8;           // c9a08f92
  uint8_t animRateScale;  // c6d5613e (+0x1f4)
  int32_t direction;      // bcb74ebf Direction
  int32_t gait;           // 8011f4c8 SpeedIndex
  uint8_t snapFacing;     // 7a248ff0 SnapFacing: flags150 bit 3
  uint8_t f154;           // 5263ab89: flags150 bit 4
  uint8_t sprinting;      // f877c628 Sprinting
  uint8_t f34fBit2;       // 955047ae
  float twist;            // 31b78a49 Twist
  uint8_t cb342342;       // cb342342
};

// GetHeroTraversalConfig 0x107e070([cache+0x80]) +0x1cc0: the sprint momentum.
struct RunMomentumCfg {
  float grow;              // +0x1cc0 per second while the turn rate is under the range
  float shrink;            // +0x1cc4 per second at the top of the range
  float turnLo, turnHi;    // +0x1cc8 turn rate range (degrees per second)
};

struct RunFrameIn {
  const float* actorXf;    // [actor], null without one
  bool cache1c0;           // HeroPointerCache +0x1c0 non-null
  const uint8_t* graphRoot;  // [cache+0x50] +0x5b0
  float graphSide;         // [cache+0x50] +0x54c
  float stickMin;          // global 0x99c1820
  float walkBand;          // global 0x99e8174
  double frameDt;          // global 0xc10e6e8
  RunAvoidIn avoid;
  const uint8_t* tm800;    // [cache+0xb8] +0x800, null without [cache+0xb8] or [cache+0x2c8]
};

struct RunFrameEnv : RunFacingEnv, RunMotionEnv, RunStickEnv, RunAvoidEnv, RunWallEnv, RunInputEnv, RunPhaseEventsEnv,
                     RunPhaseEnv {
  virtual void PhaseEvents(RunDriver& d) { RunPhaseEvents(d, *this); }  // vf40; JumpLand overrides it
  virtual void SprintEffects(RunDriver& d, const RunFrameIn& in);  // vf51; Run 0x13063d0, JumpLand 0x12e6a70
  virtual void ComponentTick(float dt) = 0;           // 0x29ba030(driver, 0xb2488c0, 0, dt)
  virtual void LiftFeet(const Vec3& lift) = 0;        // HeroMoverManager_LiftFeet([cache+0xf0], &lift, 0, 2, 1, 0)
  virtual bool IsMaryJane() = 0;                      // [cache+0x78] +0x98 == 0x1069310(it, crc32 "MaryJane")
  virtual bool GotoActive() = 0;                      // 0x10981d0([cache+0x2c8]): +0x2d4 != 0
  virtual bool StickGate(const Vec3& dir) = 0;        // 0x144ec00([driver+0x10], &dir)
  // 0x1097fe0 + 0x28a8970: the goto entity, false without one; *xf its [entity] (null without a transform).
  virtual bool GotoEntity(const float** xf) = 0;
  virtual float GotoAngleMin() = 0;                   // 0x1097fd0([cache+0x2c8])
  virtual float GotoAngleMax() = 0;                   // 0x1097fc0([cache+0x2c8])
  virtual bool SprintFxBlocked() = 0;                 // 0x109c240([cache+0x2c8], 1)
  virtual Vec3 Drift() = 0;                           // 0xf1d0f0(0x29bd7b0(driver +0x140), &out, 6)
  // 0xf31e30([driver+0x10], &motion, &facing, 0, &target, &offset, 1, 0.7, 0)
  virtual bool ObstaclePush(Vec3* motion, Vec3* facing, Vec3* target, Vec3* offset) = 0;
  virtual void SendAction(const RunAction& a) = 0;
  virtual const RunMomentumCfg& MomentumCfg() = 0;
  virtual void ForcedGaitEnded() = 0;                 // [cache+0xa8] vf+0x58(0x2000000)
  virtual void TimersEnded() = 0;                     // 0x11a12d0(driver), 0x11a12a0(driver)
  virtual void SetSprinting(uint8_t on) = 0;          // 0x1060780([cache+0x108], on)
  virtual bool HasEffect() = 0;                       // [cache+0x1a0] non-null
  virtual bool EffectWanted() = 0;                    // [driver+0x110] vf+0x6a8
  virtual void Effect(bool on) = 0;                   // 0x10f8140 / 0x10f7600([cache+0x1a0], 1)
};

// HeroStateRun processor 0xb248790 (vtable 0x544a238, 0x188); [n] is the value vf10 0x12ff520 sets.
struct RunProc {
  uint8_t base[0x100];        // StateProcessor: +0x10 actor handle, +0xf0 HeroPointerCache
  int32_t clip;               // +0x100 Action c9a08f92 [0]
  int32_t prevClip;           // +0x104 +0x100 as vf23 last saw it [0]
  uint32_t idleAnim;          // +0x108 OnEnter data +0x2f; vf21 falls back to the avoid list's anim
  uint8_t animRateScale;      // +0x10c Action c6d5613e [0]
  uint8_t prevAnimRateScale;  // +0x10d [0]
  uint8_t pad10e[2];
  int32_t direction;          // +0x110 Action bcb74ebf [-1]
  Vec3 motion;                // +0x114 Action Motion [0]
  float pitchRange;           // +0x120 [pi/2] the look pitch maps from +-this to graph 0x9de5bef1
  float yawRange;             // +0x124 [pi] the look yaw to 0xb9381d66
  float headPitchMax;         // +0x128 [global 0x99c191c, 30 deg]
  float headYawMax;           // +0x12c [global 0x99c1918, 65 deg]
  float leanAngle;            // +0x130 [0] degrees, springs to the facing's angle off the actor's forward (vf20)
  float leanAngleVel;         // +0x134 [0]
  float speed;                // +0x138 [speed table +0x34] the Action's +0x13c, else the mover's (vf23)
  float f13c;                 // +0x13c Action 5becae87 [-101, also without the member]
  float gaitSwitchAt;         // +0x140 [0] clock before which graph 0xe2e03384 keeps its value
  float minRate;              // +0x144 [0.5] the playback rate's floor
  float rideLean;             // +0x148 [0] the lean on a ride (actor component 0xc2356e0)
  float leanWeight;           // +0x14c [0] graph 0xcb342342, springs to 1 while leaning
  float leanWeightVel;        // +0x150 [0]
  float leanHold;             // +0x154 [0] seconds the weight keeps springing to 1 after the lean ends
  uint8_t pad158[4];
  float requestBlend;        // +0x15c [1] vf31's blend for the clip request
  float twist;                // +0x160 Action 31b78a49 [0.5]
  int32_t animGait;           // +0x164 [0] graph 0x6341694 as vf23 last saw it
  int8_t animGaitSet;         // +0x168 OnEnter data +0x45 [-1] enum index vf23 sets 0x6341694 to
  uint8_t pad169[3];
  int32_t gait;               // +0x16c Action 8011f4c8 [-1]
  int32_t variant;            // +0x170 [-1] the clip variant of shared config +0xd98
  int32_t forcedVariant;      // +0x174 [-1]
  uint8_t f178;               // +0x178 [0]
  uint8_t requested;          // +0x179 [0] vf23 has requested the clip
  uint8_t f17a;               // +0x17a [1]
  uint8_t slopeInit;          // +0x17b [0] vf26 has run with time in state > 0
  uint8_t footFxAllowed;      // +0x17c [1] the foot effect runs with this above walk
  uint8_t footFx;             // +0x17d the foot effect is on [0]
  uint8_t sprinting;          // +0x17e Action f877c628 [0]
  uint8_t f17f;               // +0x17f Action 955047ae [0]
  uint8_t prevSprinting;      // +0x180 [0]
  uint8_t f181;               // +0x181 Action cb342342 [0]
  uint8_t pad182[6];
};
static_assert(offsetof(RunProc, clip) == 0x100 && offsetof(RunProc, motion) == 0x114 &&
              offsetof(RunProc, f13c) == 0x13c && offsetof(RunProc, requestBlend) == 0x15c &&
              offsetof(RunProc, animGaitSet) == 0x168 && offsetof(RunProc, variant) == 0x170 && offsetof(RunProc, gait) == 0x16c &&
              offsetof(RunProc, footFxAllowed) == 0x17c && offsetof(RunProc, f181) == 0x181 &&
              sizeof(RunProc) == 0x188);

// Callees of the processor; [cache] is its +0xf0.

// One clip variant of shared hero config +0xd98 (vf32 0x1301c40), 16 bytes (0x1eff7d0).
struct RunVariant {
  uint8_t pad0[8];
  float weight;    // +0x8 pick weight
  uint8_t repeat;  // +0xc may be picked twice in a row
  uint8_t pad0d[3];
};
static_assert(sizeof(RunVariant) == 16 && offsetof(RunVariant, weight) == 8 && offsetof(RunVariant, repeat) == 0xc);

// The layer's anim graph instance as the processor reads it.
struct RunLayerInst {
  uint32_t clip;
  uint32_t flags;      // +0x4 bit 2 looping
  uint8_t pad8[0x3f4 - 8];
  float phase;         // +0x3f4
  uint8_t pad3f8[8];
  float duration;      // +0x400
};
static_assert(offsetof(RunLayerInst, phase) == 0x3f4 && offsetof(RunLayerInst, duration) == 0x400);

struct RunProcGraphEnv;
uint32_t RunProcIdleAnim(const RunProc& p, uint32_t avoidFlags);
bool RunProcStopRate(RunProc& p, float* rate, RunProcGraphEnv& env);  // vf25 0x1300fb0

// Callees of vf23; graph = [cache+0x50], inst = an anim graph instance (0x28b6720's result).
struct RunProcGraphEnv {
  virtual uint32_t IdleAnim(const RunProc& p) { return RunProcIdleAnim(p, AvoidFlags()); }  // vf21, JumpLand overrides
  virtual bool StopRate(RunProc& p, float* rate) { return RunProcStopRate(p, rate, *this); }  // vf25
  virtual bool HasGraph() = 0;                       // graph non-null
  virtual uint32_t GraphU(uint32_t hash) = 0;        // 0x28cc260(graph, hash)
  virtual void GraphTag(uint32_t hash, uint32_t v) = 0;  // 0x28ce990(graph, hash, v)
  virtual void GraphInt(uint32_t hash, int32_t v) = 0;   // 0x28ceaf0(graph, hash, v)
  virtual void GraphFloat(uint32_t hash, float v) = 0;   // 0x28cebc0(graph, hash, v)
  virtual uint32_t EnumHash(int32_t i) = 0;          // [[0x9e9ba70]+0x20][i]
  // Actor component 0xc2356e0 (a ride), false without it: its +0x118 interface's vf70 speed and vf68 velocity, its
  // +0x58 / +0x60 direction (x, z).
  virtual bool Ride(float* speed, Vec3* velocity, float* dirX, float* dirZ) = 0;
  virtual float RideBank() = 0;                      // the interface's vf78
  // [cache+0x80] steering config: 0x107ccc0 sprint, 0x107cfe0 walk, else 0x107c820.
  virtual const RunSteerCfg& SteerCfg(int32_t gait) = 0;
  virtual Mat4 ActorXform() = 0;                     // 0x3967b0([proc+0x10])
  virtual RunLayerInst* LayerInstance() = 0;         // 0x28b6720(0xba9da60, Handle_Get(graph+0x70, 0))
  virtual float Dt() = 0;                            // State_Dt 0x29ba820(proc)
  virtual float GraphVarF(uint32_t hash) = 0;        // 0x28d2a10(graph+0x70, &v, hash, 1) with v = 0 before: v
  virtual float SlopeRate() = 0;                     // GetSharedHeroConfig 0x107df40([cache+0x80]) +0xd90
  virtual float LayerDuration() = 0;                 // 0x28cc330(graph, 0)
  virtual float LayerTime() = 0;                     // 0x28cc750(graph, 0)
  virtual bool LayerLooping() = 0;                    // 0x28cb8c0(graph, 0): the layer's current instance +0x4 bit 2
  virtual float LayerPhase() = 0;                    // 0x28cc7a0(graph, 0)
  virtual float LayerRootSpeed() = 0;                // 0x28cc530(graph)
  virtual float TimeInState() = 0;                   // 0x3673d70(proc)
  virtual uint32_t VariantCount() = 0;               // vf32 +0x10
  virtual const RunVariant& Variant(uint32_t i) = 0;  // 0x1eff7d0(vf32, i)
  virtual uint32_t Random() = 0;                     // Xorshift128 0x307ec20
  virtual uint32_t AvoidFlags() = 0;                 // [cache+0x2c0] +0x174
  virtual bool WeaponActive() = 0;                   // 0x115c6e0([cache+0xd0])
  // Actor component 0xbae4b00's entity (0x28a8970(comp+0x50)), its component 0xba9e3a0: a second graph, or null.
  virtual void* LinkedGraph() = 0;
  virtual void* Instance(void* graph, uint32_t cls) = 0;  // 0x28cc1a0(graph, cls); graph null = [cache+0x50]
  // vf31 0x1301bf0(proc, clip, 0, blend, 0): 0x28b6720(0xba9da60, AnimGraph_Request 0x28c7080(graph, clip, 0, blend, 0)).
  virtual void* Request(uint32_t clip, float blend) = 0;
  virtual void PinTag(void* inst, uint32_t hash) = 0;    // 0x28daca0(inst, hash, 1)
  virtual void PinValue(void* inst, uint32_t hash) = 0;  // 0x28db0d0(inst, hash, 1)
  virtual bool Looping(void* inst) = 0;              // inst +0x4 bit 2
  virtual void SetClock(void* inst, uint16_t loops, float phase) = 0;  // +0x3fc, +0x3f4, +0x3f0, +0x8 |= 1
  virtual void Release(void* inst) = 0;              // 0x28cadb0(graph, inst+0x42c, 1.0, 0)
  virtual void ClipFx(uint32_t clip) = 0;            // actor component 0xb1f1820, when present: 0xf16470(it, clip)
  virtual float ActorScale() = 0;                    // [[proc+0x10]] +0x78, 1.0 without the entity
  virtual bool HasStopTarget() = 0;                  // actor component 0xb1f8210
  virtual float StopDistance() = 0;                  // 0xf8fe00(that component)
  virtual void SetRate(float rate, int layer) = 0;   // 0x28ce590(graph, rate, layer)
};

// Processor vf23 0x1300360(proc, force): the graph's gait variables, the speed (+0x138) from the mover or the
// Action, the clip variant (+0x170) picked by weight, the clip request when it changed and the playback rate.
// clock: global double 0xc10e6e0.
void RunProcGraphVars(RunProc& p, bool force, const mover::MoverStandard& m, double clock, RunProcGraphEnv& env);

struct RunProcEnv : RunProcGraphEnv {
  // 0x3093b20 + 0x35051c0 on the message being handled: false without the member or when the read fails.
  virtual bool MessageField(uint32_t key, void* dst, uint32_t size) = 0;
  virtual void MoverMove(const Vec3& disp, const Vec3& facing, bool turn) = 0;  // MoverStandard_Move 0x35145b0(.., 1)
  virtual bool LocalActor() = 0;                     // 0x28a5b60([proc+0x10])
  // 0x1459690([proc+0x10], yaw, pitch, yawMax, pitchMax, &yawOut, &pitchOut), both outputs 0 before.
  virtual void HeadLook(float yaw, float pitch, float yawMax, float pitchMax, float* yawOut, float* pitchOut) = 0;
  virtual bool HasFootFx() = 0;                      // [cache+0x318] non-null
  virtual void FootFxParam(uint32_t param, uint32_t value) = 0;  // 0x325e780(fx, param, 1, 0, 0, 0.45, 0.45, value)
  virtual void FootFxParamOff(uint32_t param) = 0;   // 0x325e720(fx, param, 0)
  virtual void FootFxBegin() = 0;                    // fx +0x78 = 0.5, 0x32607e0(fx, 6)
  virtual void FootFxEnd() = 0;                      // 0x32607f0(fx)
  virtual bool FootFxKeep() = 0;                     // global byte 0xb1f1a20: the start skips 0x32607f0
  // 0x2a3eea0(0xbb51c20, event, actor id 0x29ba730(proc), 0, 0, 0, 0, 0, 1, a, b, 0, 0)
  virtual void Sound(uint32_t event, float a, float b) = 0;
  virtual void InitProcessor() = 0;                  // HeroState_InitProcessor 0x119deb0
  virtual void SetProcFlags(uint32_t flags) = 0;     // HeroState_SetProcFlags 0x119e120
  virtual const RunSpeedTable& BaseSpeedTable() = 0;  // 0x107ca30([cache+0x80])
  virtual void AbilityUnlock() = 0;                  // when present: HeroAbilityLock [cache+0x60] vf+0x58(1, 3)
  virtual void CameraHint(uint32_t hint) = 0;        // when present: [cache+0x98] +0x6c = hint
  virtual void StateTag(int32_t tag) = 0;            // when present: [cache+0x2d8] +0x240 = tag
  // 0x29b9ef0(proc, {RunProcEvent 0x1301e60, key [0xba80300], flags 0x10101})
  virtual void Subscribe() = 0;
  virtual void BaseOnEnter() = 0;                    // State_OnEnter 0x3673ab0, 0x3673f60(proc, data, 0xb248790)
  virtual void WeaponModes() = 0;                    // 0x115ca20([cache+0xd0], 3), 0x115cb90(it, 2)
  virtual void HeroGraphRequest(uint32_t hash) = 0;  // 0xfbb0a0([cache+0x1f0], hash)
  virtual void BaseOnExit() = 0;                     // StateProcessorBase vf13 0x3674a80
  virtual void FootFxStop() = 0;                     // 0x325e710(fx), 0x325e700(fx)
  virtual void ReleaseClass(uint32_t cls) = 0;       // 0x28cae60(graph, cls)
  virtual void RestartLayer(uint32_t layer) = 0;     // 0x28cb150(graph, layer)
};

// The Run state's OnEnter data block, read by the processor's and the driver's vf11.
struct RunEnterData {
  uint32_t startClip;  // +0x23
  uint32_t clip2a8;    // +0x27
  uint32_t turnClip;   // +0x2b
  uint32_t idleAnim;   // +0x2f
  float forcedTime;    // +0x33
  int8_t forcedGait;   // +0x37
  float forcedSprint;  // +0x3b
  float timer;         // +0x3f
  int8_t gaitIndex;    // +0x45 the processor's animGaitSet, the driver's f190
  uint16_t flags;      // +0x46 bit 7: the processor's clip counts as requested
  Vec3 dir;            // 0x35365e0(0x1301e00(block), 0x34d2c40(+0x11) ? *0x34d2e50(+0x11) : +0x19): the forced direction
};

// Processor vf15 0x12ff8e0: a driver message. The Action (with Motion) sets the processor's copies, the mover's
// facing rates (vf22 0x13002b0), moves the mover and updates the graph (vf23); every message then sets the look
// graph variables (vf28 0x1301570), the foot effect (vf24 0x1300e70) and the sprint sounds. m: [cache+0xf8],
// clock: global double 0xc10e6e0.
void RunProcMessage(RunProc& p, mover::MoverStandard& m, double clock, RunProcEnv& env);
// Processor vf21 0x1300280: the idle anim, +0x108 or by the avoid list's +0x174 bit 1.
uint32_t RunProcIdleAnim(const RunProc& p, uint32_t avoidFlags);
// Processor vf10 0x12ff520: the start values ([n] in RunProc), the ability unlock, camera hint 0x50f95785, state tag -1
// and the anim event subscription.
void RunProcInit(RunProc& p, RunProcEnv& env);
// Processor vf11 0x12ff7a0: the OnEnter data, the facing rates (vf22), weapon modes, hero graph 0x28320e0e, the graph
// variables (vf23, forced unless the clip counts as requested) and the foot effect (vf24).
void RunProcEnter(RunProc& p, mover::MoverStandard& m, double clock, const RunEnterData& in, RunProcEnv& env);
// Processor vf13 0x12ff6f0: the foot effect off, Move_Twist released, graph 0x5357f7e0 = 0xe933da1c, the sprint end
// sound.
void RunProcExit(const RunProc& p, RunProcEnv& env);
// The anim event handler 0x1301e60 vf10 subscribes: restarts the graph layer the event names (event +0x138).
void RunProcEvent(uint32_t layer, RunProcEnv& env);

// RunLocal phase A 0x1308910(driver, dt): one Run frame up to the Action message, the momentum and the timers.
void RunFrame(RunDriver& d, float dt, mover::MoverStandard& m, const RunFrameIn& in, RunFrameEnv& env);
// Callees of the driver's lifecycle (vf10 0x13022e0, vf11 0x13027c0, vf13 0x1302bf0); [cache] is its +0x128.
struct RunLifeEnv : RunFrameEnv {
  virtual void InitDriver() = 0;                      // HeroStateLocal_InitDriver 0x119f2a0
  virtual const void* MessageType(const char* name) = 0;  // 0x3505f00
  virtual uint32_t ClockHandle() = 0;                 // *0x29ba730(driver)
  virtual void SetRunActive(uint32_t on) = 0;         // [cache+0xd8] +0x870; OnExit skips a null one
  virtual uint32_t DriftHandle() = 0;                 // 0x28a42c0([driver+0x10], 0xb1f2010, 0) +0x1c
  virtual float ForcedObj78() = 0;                    // [cache+0xa8] +0x78
  virtual void GraphJumpFlag(bool on) = 0;            // [cache+0x50] +0x48 bit 1; OnExit skips a null graph
  virtual bool MoverPinned() = 0;                     // [cache+0xf0] HeroMoverManager +0xf3d
  virtual void SubscribeUpdate() = 0;                 // 0x29b9ef0(driver, handler 0x1307b90, key [0xba46060], 0x10101)
  virtual void BaseEnter() = 0;                       // StateDriverBase vf11 0x3678b70
  virtual void ForcedGaitStarted() = 0;               // [cache+0xa8] vf+0x50(0x2000000)
  virtual void TimersStarted() = 0;                   // 0x119f570(driver), 0x119f540(driver)
  virtual void TimerTag() = 0;                        // 0xf1ec90([cache+0x2d8]) when non-null
  virtual void AimEnter(bool sprint) = 0;             // aim [cache+0x118]: +0x194 = 20, +0x1b4 bit 7 = !sprint
  // 0x29b9ef0 handlers 0x13065e8 / 0x13065f4 / 0x1306600 on keys [0xc2750c8] / [0xc267758] / [0xc267760].
  virtual void SubscribeEnter() = 0;
  virtual void BaseExit() = 0;                        // HeroStateBaseLocal::OnExit 0x119f330
  virtual void ReleaseDrift() = 0;                    // 0x29bd730(driver +0x140)
  virtual void AimExit() = 0;                         // aim when non-null: +0x1b4 bit 7 clear, +0x194 = 0
  // HTT [cache+0x250] when non-null: SetReleaseBlend(0.5, 0.6), SetJumpBlend(0, 0.4), SetF3d0(0.5), SetF3d8(0.5).
  virtual void SprintToJump() = 0;
  virtual void SprintEnded() = 0;                     // 0xf33050(HTT, 0) when non-null
  virtual void MoverManagerExit() = 0;                // 0x350c8e0([cache+0xf0], 0) when non-null
  virtual void ExitEffect() = 0;                      // 0x10f7600(actor component 0xb223640, 1) when there is one
};

// The sprint momentum a Run hands to the next Run's activation (globals 0xb248891 / 0xb248898).
struct RunRestart {
  bool pending;
  Vec3 momentum;
};
// The state OnExit goes to: none, HeroStateJumpLocal 0xb247140, IsA RunLocal 0xb2488c0, or another.
enum class RunNext : uint8_t { kNone, kJump, kRun, kOther };

void RunActivate(RunDriver& d, RunRestart& restart, mover::MoverStandard& m, RunLifeEnv& env);
void RunEnter(RunDriver& d, RunProc& p, mover::MoverStandard& m, const RunEnterData& data, const RunFrameIn& in,
              RunLifeEnv& env);
void RunExit(const RunDriver& d, RunNext next, RunRestart& restart, RunLifeEnv& env);
// Driver vf25 0x1304100: RunInput (vf20), RunStick, RunSpeed and RunPhaseStep (vf 0x110) with dt 0.
void RunRefresh(RunDriver& d, mover::MoverStandard& m, const RunFrameIn& in, RunFrameEnv& env);
// Driver vf26 0x1304160: the processor takes the driver's clip, direction, gait, sprint and direction (0x13021a0 on
// a local Action message; its AnimRateScale member is written but not read).
void RunSyncProc(const RunDriver& d, RunProc& p);

// RunLocal vf22 0x13030c0(driver, &out, &dir, -, -, speed, target, dt): this frame's motion (Action member Motion).
Vec3 RunMotion(RunDriver& d, const Vec3& dir, float speed, float target, float dt, const mover::MoverStandard& m,
               const RunMotionIn& in, RunMotionEnv& env);

}  // namespace msm2::state
