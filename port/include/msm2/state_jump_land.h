// HeroStateJumpLandLocal: the running landing, Run with overrides (docs/re/abilities/landing.md).
// Driver 0xb246c10 (0x378), vtable 0x544a738.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_run.h"

namespace msm2::state {

struct JumpLandDriver {
  RunDriver run;
  uint32_t type;      // +0x358 jump type (data +0x58)
  uint32_t eventAnim; // +0x35c anim of the clip's 0x2d62526c event (+0x144)
  float vy;           // +0x360 vertical speed at the landing (data +0x50)
  float clipEnd;      // +0x364 the clip's 0x3bff28c9 range (its length when negative); 1e30 until read
  float f368;         // +0x368 with Run +0x1a9, past max(this, +0x204) the clip may be left
  float fallFrom;     // +0x36c the clip's 0x4b4fc056 range (0.12 when negative): Fall is taken from this time
  uint8_t eventJump;  // +0x370 the 0x2d62526c event came
  uint8_t events;     // +0x371 the clip's events are read
  uint8_t f372;
  uint8_t f373;       // +0x373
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
  uint8_t on;         // +0 1
  uint8_t pad1[3];
  uint32_t anim;      // +4
  uint16_t f8;
  uint8_t pada[2];
  uint8_t fc[4];
  uint8_t lock;       // +0x10 [cache+0x128] +0x68 != 0
  uint8_t f11[3];
  uint16_t f14;
};
static_assert(offsetof(StrafeStandData, lock) == 0x10 && offsetof(StrafeStandData, f14) == 0x14);

struct JumpLandCheckEnv {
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

  // HeroTransitionManager ([driver+0x110], vtable 0x542ebe0), each true when it took the hero.
  virtual bool Tm1c0() = 0;                    // 0x110aa60
  virtual bool TmF8() = 0;                     // 0x11064e0 Parry (0)
  virtual bool Tm1f8() = 0;                    // 0x110af30
  virtual bool Tm170() = 0;                    // 0x1108b50 (0.2)
  virtual bool TmC8() = 0;                     // 0x11048d0 Roll (0.2, 0, 0)
  virtual bool Tm330() = 0;                    // 0x1114d00 (0)
  virtual bool Tm6f8() = 0;                    // 0x112eb90 Death (0x85a6f299, 0)
  virtual bool Tm700() = 0;                    // 0x112ede0 Swim (0, 0, 0)
  virtual bool TmB0(const Vec3& vel) = 0;      // 0x1103dc0 Fall (&vel, 0, 0)
  virtual bool Tm78() = 0;                     // 0x11035c0 Run
  virtual bool Tm260() = 0;                    // 0x110c8a0 (0, 1)
  virtual bool Tm270() = 0;                    // 0x110dd50 WebYank
  virtual bool Tm3e0() = 0;                    // 0x111b670 WebZip (2, 0, 0)
  virtual bool Tm490() = 0;                    // 0x11210b0 Drag (1, 0, 0, 1, 0, 0)
  virtual bool Tm688() = 0;                    // 0x112d0b0 (0, 0, 0)
  virtual bool Tm7c0() = 0;                    // 0x1132840 SlopeSlide
  virtual bool Tm640() = 0;                    // 0x112b6c0
  virtual bool Tm6b8() = 0;                    // 0x112d910 BeamMove / PerchEnter (1)
  virtual bool Tm6f0(const StrafeStandData& s) = 0;  // 0x112e950 StrafeStand
  virtual bool Tm6e8() = 0;                    // 0x112e790 Strafe (1, 0, 0, 0, 0)
  virtual bool Tm250() = 0;                    // 0x110c770 WebYankCollectible
  // 0x1103080 Idle (a, 0, 0, b, anim, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Tm68(bool a, bool b, uint32_t anim) = 0;
  // 0x1103340 Run (mode, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Tm70(uint32_t mode) = 0;
};

bool JumpLandCheckTransitions(JumpLandDriver& d, JumpLandCheckEnv& env);  // vf12 0x12e61d0
bool JumpLandIdle(const JumpLandDriver& d, bool a, uint32_t anim, JumpLandCheckEnv& env);  // vf52 0x12e69f0

}  // namespace msm2::state
