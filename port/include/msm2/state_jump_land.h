// HeroStateJumpLand: the running landing, Run with overrides (docs/re/abilities/landing.md).
// Processor 0xb246af0 (0x1a0), vtable 0x544a000; driver JumpLandLocal 0xb246c10 (0x378), vtable 0x544a738.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_landing.h"
#include "msm2/state_run.h"

namespace msm2::state {

struct JumpLandProc {
  uint8_t run[0x188];  // HeroStateRun processor
  uint32_t anim;       // +0x188 data +0x48; vf21's choice once read
  uint32_t type;       // +0x18c data +0x58
  float fall;          // +0x190 data +0x4c
  uint8_t strafe;      // +0x194 data +0x59: the default anim is 0x6c238546, not 0x98901568
  uint8_t mode2;       // +0x195 [cache+0x2a8] +0x50 == 2
  uint8_t mode1;       // +0x196 [cache+0x2a8] +0x50 == 1
  uint8_t animRead;    // +0x197 vf21 has looked the default anim up in the graph
  uint8_t soft;        // +0x198 within the run-landing limits: graph 0x7e41973b = 0xbe49abbe, else 0x3b482ae0
  uint8_t pad199[7];
};
static_assert(offsetof(JumpLandProc, anim) == 0x188 && offsetof(JumpLandProc, strafe) == 0x194 &&
              offsetof(JumpLandProc, soft) == 0x198 && sizeof(JumpLandProc) == 0x1a0);

// Callees of the processor overrides; [cache] is the processor's +0xf0.
struct JumpLandProcEnv {
  virtual void RunOnEnter(const JumpLandData& d) = 0;  // HeroStateRun 0x12ff7a0
  virtual void RunReset() = 0;                         // 0x12ff520
  virtual void RunOnExit() = 0;                        // 0x12ff6f0
  virtual uint32_t RunAnim() = 0;                      // vf21 0x1300280
  virtual bool RunVf25(float* out) = 0;                // 0x1300fb0
  virtual int32_t Mode2a8() = 0;                       // [cache+0x2a8] +0x50, 0 without
  // [cache+0xa8] flag component (OnEnter calls it unchecked, so it exists).
  virtual bool Flag(uint32_t bit) = 0;                 // vf12 (+0x60)
  virtual void SetFlag(uint32_t bit) = 0;              // vf10 (+0x50)
  virtual void ClearFlag(uint32_t bit) = 0;            // vf11 (+0x58)
  virtual bool Combat() = 0;                           // [cache+0xd8] and 0x115dd50 on it
  virtual void RunLandLimits(float* fall, float* speed) = 0;  // 0x144c000([cache+0x80], fall, speed)
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;  // 0x28ce990(graph, name, value)
  virtual bool GraphHas(uint32_t anim) = 0;            // 0x28cd810(graph, anim)
  virtual void Clear2d8() = 0;                         // [cache+0x2d8] +0x240 = 0, when it exists
};

void JumpLandProcOnEnter(JumpLandProc& p, const JumpLandData& d, JumpLandProcEnv& env);  // vf11 0x12e5cf0
void JumpLandProcReset(JumpLandProc& p, JumpLandProcEnv& env);                           // vf10 0x12e5cb0
void JumpLandProcOnExit(JumpLandProcEnv& env);                                           // vf13 0x12e5e80
uint32_t JumpLandProcAnim(JumpLandProc& p, JumpLandProcEnv& env);                        // vf21 0x12e5ef0
bool JumpLandProcVf25(float* out, JumpLandProcEnv& env);                                 // vf25 0x12e5ec0

struct JumpLandDriver {
  RunDriver run;
  uint32_t type;      // +0x358 jump type (data +0x58)
  uint32_t eventAnim; // +0x35c anim of the clip's 0x2d62526c event (+0x144)
  float vy;           // +0x360 vertical speed at the landing (data +0x50)
  float clipEnd;      // +0x364 the clip's 0x3bff28c9 range (its length when negative); 1e30 until read
  float f368;         // +0x368 the clip's AllowSpeedTransitionEvent 0xdaec0b0d range (0x12e6c60): with Run +0x1a9, past
                      //        max(this, +0x204) the clip may be left
  float fallFrom;     // +0x36c the clip's 0x4b4fc056 range (0.12 when negative): Fall is taken from this time
  uint8_t eventJump;  // +0x370 the 0x2d62526c event came
  uint8_t events;     // +0x371 the clip's events are read
  uint8_t clipRead;   // +0x372 0x12e6c60 has read the clip
  uint8_t f373;       // +0x373 the handspring jump was pressed (0x12e6ee0)
  uint8_t camLand;    // +0x374 the camera's land blend ran
  uint8_t sprint;     // +0x375 Run +0x241 at the landing
  uint8_t strafe;     // +0x376 data +0x59
  uint8_t noFall;     // +0x377 data +0x5a
};
static_assert(offsetof(JumpLandDriver, type) == 0x358 && offsetof(JumpLandDriver, clipEnd) == 0x364 &&
              offsetof(JumpLandDriver, fallFrom) == 0x36c && offsetof(JumpLandDriver, eventJump) == 0x370 &&
              offsetof(JumpLandDriver, camLand) == 0x374 && offsetof(JumpLandDriver, noFall) == 0x377 &&
              sizeof(JumpLandDriver) == 0x378);

// 0x1134ec0 data (0x16 bytes) for TM +0x6f0 (HeroStateStrafeStand); +2..3 and +0xa..0xb are left unwritten.
struct StrafeStandData {
  uint8_t on;         // +0
  uint8_t f01;        // +1
  uint8_t pad2[2];
  uint32_t anim;      // +4
  uint16_t f8;
  uint8_t pada[2];
  uint8_t fc[4];
  uint8_t lock;       // +0x10 [cache+0x128] +0x68 != 0
  uint8_t f11[3];
  uint16_t f14;
};
static_assert(offsetof(StrafeStandData, lock) == 0x10 && offsetof(StrafeStandData, f14) == 0x14);

// HeroTransitionManager ([driver+0x110], vtable 0x542ebe0) slots both landing states call, each true when it took
// the hero.
struct LandTmEnv {
  virtual bool Tm6f8() = 0;                    // 0x112eb90 Death (0x85a6f299, 0)
  virtual bool Tm700() = 0;                    // 0x112ede0 Swim (0, 0, 0)
  virtual bool TmB0(const Vec3& vel) = 0;      // 0x1103dc0 Fall (&vel, 0, 0)
  virtual bool Tm7c0() = 0;                    // 0x1132840 SlopeSlide
  // 0x1103080 Idle (a, 0, 0, b, anim, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Tm68(uint8_t a, uint8_t b, uint32_t anim) = 0;
  // 0x1103340 Run (mode, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Tm70(uint32_t mode) = 0;
};

struct JumpLandCheckEnv : LandTmEnv {
  virtual uint32_t ProcAnim() = 0;  // vf21 0x12e5ef0 of the actor's HeroStateJumpLand component (0x29bd860 / 0x29bea20)
  // The anim's clip (0x28ce180 handle, 0x28b6720 instance, released by 0x28cc150): its ranges 0x3bff28c9 and
  // 0x4b4fc056 (EntityConfig_Range 0x3257000) and its length +0x400; false without the clip.
  virtual bool ClipRanges(uint32_t anim, float* end, float* fallFrom, float* length) = 0;
  virtual uint32_t CurrentAnim() = 0;  // graph +0x70 handle's instance, its first word; 0 without
  virtual float GraphTime() = 0;       // 0x28cc750(graph, 0)
  virtual bool GraphA0() = 0;          // graph +0xa0 bit 0
  virtual bool GraphA8() = 0;          // graph +0xa8 bit 0
  virtual bool GraphEvent() = 0;       // 0x28cb8c0(graph, 0)
  virtual bool Ready() = 0;            // 0x115e000([cache+0xd8])
  virtual float TimeInState() = 0;     // 0x3673d70
  virtual Vec3 MoverVelocity() = 0;    // mover vf16 (+0x80)(&v, 0)
  virtual bool Lock128() = 0;          // [cache+0x128] +0x68 != 0
  virtual bool DriverVf37() = 0;       // driver +0x128
  virtual bool Jump() = 0;             // driver vf45 +0x168 0x12e6910

  virtual bool Tm1c0() = 0;                    // 0x110aa60
  virtual bool TmF8() = 0;                     // 0x11064e0 Parry (0)
  virtual bool Tm1f8() = 0;                    // 0x110af30
  virtual bool Tm170() = 0;                    // 0x1108b50 (0.2)
  virtual bool TmC8() = 0;                     // 0x11048d0 Roll (0.2, 0, 0)
  virtual bool Tm330() = 0;                    // 0x1114d00 (0)
  virtual bool Tm78() = 0;                     // 0x11035c0 Run
  virtual bool Tm260() = 0;                    // 0x110c8a0 (0, 1)
  virtual bool Tm270() = 0;                    // 0x110dd50 WebYank
  virtual bool Tm3e0() = 0;                    // 0x111b670 WebZip (2, 0, 0)
  virtual bool Tm490() = 0;                    // 0x11210b0 Drag (1, 0, 0, 1, 0, 0)
  virtual bool Tm688() = 0;                    // 0x112d0b0 (0, 0, 0)
  virtual bool Tm640() = 0;                    // 0x112b6c0
  virtual bool Tm6b8() = 0;                    // 0x112d910 BeamMove / PerchEnter (1)
  virtual bool Tm6f0(const StrafeStandData& s) = 0;  // 0x112e950 StrafeStand
  virtual bool Tm6e8() = 0;                    // 0x112e790 Strafe (1, 0, 0, 0, 0)
  virtual bool Tm250() = 0;                    // 0x110c770 WebYankCollectible
  // Driver vf52 (+0x1a0), called through the vtable: JumpLand's 0x12e69f0 (JumpLandIdle below); HeroStateMeleeLandLocal
  // overrides it (0x1250120, state_melee_land.h).
  virtual bool Vf52(const JumpLandDriver& d, bool a, uint32_t anim);
};

struct JumpLandEnterEnv {
  virtual void RunOnEnter(const JumpLandData& d) = 0;  // HeroStateRunLocal 0x13027c0
  virtual void RunReset() = 0;                         // HeroStateRunLocal vf10 0x13022e0
  virtual int32_t CameraMode() = 0;                    // [cache+0x108] +0x788, 0 without the camera
  virtual void CameraLandBlend() = 0;                  // 0xf7dec0(camera +0x3a8, 1.0)
  // 0x29b9ef0 subscriptions of the event handler 0x12e6e70 (JumpLandEvent) to the keys at .data 0xba80238 and
  // 0xba80248, flags 0x10101.
  virtual void SubscribeEvents() = 0;
};

void JumpLandDriverReset(JumpLandDriver& d, JumpLandEnterEnv& env);  // vf10 0x12e6010
void JumpLandDriverOnEnter(JumpLandDriver& d, const JumpLandData& data, JumpLandEnterEnv& env);  // vf11 0x12e6080
inline void JumpLandVf51(JumpLandDriver& d) { d.run.f34f |= 4; }      // vf51 0x12e6a70
// 0x12e6e70: an event of `type` with its +0x144 and +0x138.
void JumpLandEvent(JumpLandDriver& d, uint32_t type, uint32_t e144, uint8_t e138);
bool JumpLandCheckTransitions(JumpLandDriver& d, JumpLandCheckEnv& env);  // vf12 0x12e61d0

struct JumpLandJumpEnv {
  virtual void TmSetA58(uint8_t events) = 0;  // 0x113a4d0: TM +0xa58 = events
  virtual bool Indoors() = 0;                 // 0x11389b0(tm)
  // TM +0x2a8 TransitionGroundJump 0x110f620(type, flags, no direction, &data, 0.2)
  virtual bool Tm2a8(uint8_t type, uint32_t flags, const SwingJumpData& data) = 0;
  virtual void TrackerJumped() = 0;           // 0xf32200([cache+0x250])
  virtual bool RunJump() = 0;                 // HeroStateRunLocal vf45 0x1305920
};

// vf45 0x12e6910: while the clip's events are read, the jump is the 0x2d62526c event's anim (type 0x33).
bool JumpLandJump(const JumpLandDriver& d, JumpLandJumpEnv& env);

// What the motion's prologue reads.
struct JumpLandMotionEnv {
  // [cache+0x50]'s layer-0 instance (Handle_Get +0x70, 0x28b6720): false without one; *time = +0x400 * +0x3f4.
  virtual bool Clip(float* time) = 0;
  virtual float ClipRange(uint32_t key) = 0;  // EntityConfig_Range 0x3257000(actor, instance, key): -1 without
  virtual Vec3 ActorForward() = 0;            // [actor] row 2 (0xa019980 when null)
  // 0x29b9ef0(drv, {0x12e6e50 JumpLandStopTurnEvent, .data 0xba80760 (AllowStopTurnEvent)}).
  virtual void SubscribeStopTurn() = 0;
  virtual bool QuickRecovery() = 0;           // the actor's QuickRecoveryPerk 0xb6b4db0 component (0x29bd860 / 0x29bea20)
  virtual bool LockedSix() = 0;               // [cache+0x60] non-null and its vf14 (+0x70)(6)
  virtual bool JumpPressed(float window) = 0;  // 0x11389d0(tm, 1, window)
};
// The JumpLand motion batch 0x12e6a80 / 0x12e6ee0 before Run's motion 0x1308910: once per entry 0x12e6c60 (the clip's
// AllowStopTurn range into +0x34c bits 4 / 5, its HandspringExitOn range into +0x371 with the QuickRecoveryPerk, its
// AllowSpeedTransition range into +0x368), then +0x373.
void JumpLandMotionPrologue(JumpLandDriver& d, JumpLandMotionEnv& env);
// 0x12e6e50, the AllowStopTurnEvent handler.
inline void JumpLandStopTurnEvent(JumpLandDriver& d) { d.run.f34c = uint8_t((d.run.f34c & 0xdf) | 0x10); }
bool JumpLandIdle(const JumpLandDriver& d, bool a, uint32_t anim, JumpLandCheckEnv& env);  // vf52 0x12e69f0

}  // namespace msm2::state
