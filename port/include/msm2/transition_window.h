// The hero's anim transition window: per transition kind, the clip time from which a state's clip may be left, read
// from the clip's events, and the TM chain 0x11a0420 that tries the allowed exits (docs/re/abilities/landing.md).
// JumpLandIdleLocal keeps one at +0x180.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"

namespace msm2::state {

struct TransitionWindow {
  // +0x00: per kind, from the first AllowHeroTransitionEvent with that bit of AllowedTransitions (0x6b90827d) set.
  // Kind i opens the flag bits {0x220c, 0xb2, 0x1, 0x40, 0x100, 0x800, 0x1000}[i] (kind 6 from start[1] in modeB).
  float start[7];
  float end;       // +0x1c AllowEarlyTransitionEvent 0x3bff28c9's start, else the clip length; the kinds' default
  float lockFrom;  // +0x20 LockTransitionsEvent 0x74afcc3f: no exit from here
  float lockTo;    // +0x24 UnlockTransitionsEvent 0xcfa2c928
  float combo;     // +0x28 AllowComboTransitionEvent 0x7eff416, else start[1]
  uint32_t mask;   // +0x2c the union of the events' AllowedTransitions
};
static_assert(sizeof(TransitionWindow) == 0x30 && offsetof(TransitionWindow, lockFrom) == 0x20);

// 0x1456b20(w, v): start, end and combo = v, mask 0; the lock range is kept.
void TransitionWindowInit(TransitionWindow& w, float v);

// 0x1456a40(w, v, gate): start[0] = v unless gate > start[0]; outside mode B start[6] likewise.
void TransitionWindowDefensive(TransitionWindow& w, float v, float gate, bool modeB);
// 0x1456ab0(w, v, gate): start[1], start[4] and start[5] = v unless gate is above each; in mode B start[6] likewise.
void TransitionWindowOffensive(TransitionWindow& w, float v, float gate, bool modeB);

// What 0x14563e0 reads of the clip (EntityConfig_Begin 0x3256e60 over the instance, 0 to 1e30): EntityConfig_Float
// of the four range keys (the first event's start, -1 without) and the AllowHeroTransitionEvents in its order.
struct TransitionWindowClip {
  float end, lock, unlock, combo;
  float length;  // instance +0x400
  struct Event {
    uint32_t mask;  // AllowedTransitions
    float time;     // config entry +8
  };
  std::vector<Event> events;
};
// 0x1456490 (from 0x14563e0): the window of the clip; without a clip start, end and combo are 1e30 and mask 0.
// Returns whether the clip supplies an early end or any hero-transition event. With no events its old mask stays.
// modeB: 0x108ac00, [0xb220430] == 3.
bool TransitionWindowFill(TransitionWindow& w, const TransitionWindowClip* clip, bool modeB);

// 0x14568e0(w, t, all): the flag bits of the kinds open at clip time t; none inside the lock range, every kind with
// `all`. AnimTransition's slots by bit: 0x1 AimPreFire / Perch / AimIdle / Strafe / Run, 0x2 +0x170, 0x4 Roll,
// 0x8 Idle / GroundJump, 0x10 WebYank / WebZip, 0x20 +0x688, 0x40 Fall / Perch, 0x80 +0x260 / +0x4b0, 0x200 Roll
// 0xb00 and the melee, 0x400 the combat query, 0x800 +0x1f8, 0x1000 Parry, 0x2000 +0x1c0.
uint32_t TransitionWindowFlags(const TransitionWindow& w, float t, bool all, bool modeB);

// 0x14563b0: the request 0x11a0420 reads; +0x10..0x13 and +0x25 bits 1..7 are left unwritten.
struct AnimTransitionRequest {
  uint32_t anim = 0;     // +0x00 the AimMode slots' anim (+0x2a0 / +0x298)
  uint32_t f04 = 0x3e;   // +0x04
  float window = -1.0f;  // +0x08 the roll / ground jump window when > 0 (else [0x99e7aac])
  float time = -1.0f;    // +0x0c the clip time when >= 0 (else TimeInPhase 0x3673d20(drv, 0))
  uint32_t pad10 = 0;
  uint32_t jumpFlags = 0;  // +0x14 or-ed into the ground jump's flags
  Vec3 vel{};              // +0x18 the fall velocity with flags bit 4
  // +0x24: bit 0 no strafe / idle tail when the layer ended, 1 the layer's end does not open every kind, 2 Run mode
  // 1 (a4 set) instead of 2, 3 always the strafe / idle tail, 4 vel is the fall's, 6 the fall forced, 7 Parry's arg.
  uint8_t flags = 0;
  uint8_t f25 = 0;  // bit 0 cleared
};
static_assert(offsetof(AnimTransitionRequest, jumpFlags) == 0x14 && offsetof(AnimTransitionRequest, vel) == 0x18 &&
              offsetof(AnimTransitionRequest, flags) == 0x24);

// 0x11a0420's callees; the TM is [drv+0x110], [cache] [drv+0x128].
struct AnimTransitionEnv {
  virtual float TimeInPhase() = 0;     // 0x3673d20(drv, 0)
  virtual bool LayerEnded() = 0;       // 0x3673dc0(drv, 0): the graph's layer 0 not running (+0xa0 / +0xa8 bit 0)
  virtual bool ModeB() = 0;            // 0x108ac00: [0xb220430] == 3
  virtual Vec3 MoverVelocity() = 0;    // [cache+0xf8] vf+0x80(&v, 1)
  // [cache+0x208] and 0xfc9d20(it): the combat target query 0xfc7740(it, &buf, 0, 0, 0, 0, 0) runs (*hit), its buf
  // +4 start time and 0xfbe2c0(&buf) +0xac kind.
  virtual bool Combat208(bool* hit, float* start, int32_t* kind) = 0;
  virtual bool IsMelee() = 0;          // 0x124bba0(drv vf+0x48()): ClassInfo_IsA MeleeBaseLocal / MeleeAirLocal
  virtual uint8_t JumpType() = 0;      // drv vf+0x80
  virtual uint32_t JumpFlags() = 0;    // drv vf+0x88
  virtual bool Alerted() = 0;          // [cache+0x128] +0x68 != 0, false without
  // [[tm+0x48]+0x50] 0x29e1050 lookup of {0, 0, action}, 0x29de910 on it: the input action (kSprint, kJump) is on.
  virtual bool ActionHeld(uint32_t action) = 0;
  virtual void TmStamp() = 0;          // 0x113df70: tm +0xb60 = [0xc10e708]

  virtual bool Death() = 0;                                   // +0x6f8(0x85a6f299, 0)
  virtual bool Swim() = 0;                                    // +0x700(0, 0, 0)
  virtual bool Fall(const Vec3& vel, bool force) = 0;         // +0xb0(&vel, force, 0)
  virtual bool Parry(bool a) = 0;                             // +0xf8(a)
  virtual bool Tm1c0() = 0;                                   // +0x1c0()
  virtual bool Tm688() = 0;                                   // +0x688(0, 0, 0)
  virtual bool Roll(float window, uint32_t flags) = 0;        // +0xc8(window, 0, flags)
  virtual bool Melee() = 0;                                   // +0x168(&buf): the combat query's buffer
  virtual bool Tm1f8() = 0;                                   // +0x1f8()
  virtual bool Tm170(float t) = 0;                            // +0x170(t)
  virtual bool Tm260() = 0;                                   // +0x260(0, 1)
  virtual bool Tm4b0() = 0;                                   // +0x4b0() BotStruggleIntro
  // +0x68 TransitionIdle(1, 0, a4, 0, -1, null, 1.0, 0, 0, 0, 0, 0.0, 0)
  virtual bool Idle(bool a4) = 0;
  virtual bool GroundJump(uint8_t type, uint32_t flags, float window) = 0;  // +0x2a8(type, flags, 0, 0, window)
  virtual bool WebYank() = 0;                                 // +0x270()
  virtual bool WebZip() = 0;                                  // +0x3e0(0x22, 0, 0)
  virtual bool AimPreFire(uint32_t anim) = 0;                 // +0x2a0(anim)
  virtual bool Perch() = 0;                                   // +0x6d0(0)
  virtual bool AimIdle(uint32_t anim) = 0;                    // +0x298(anim, 0)
  virtual bool Strafe() = 0;                                  // +0x6e8(2, 0, 0, 0, 0)
  // +0x70 TransitionRun(mode, 0, a4, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
  virtual bool Run(int32_t mode, bool a4) = 0;
  // +0x6f0 with 0x1134ec0's data (0x16 bytes zero) and +0x10 = alerted, after drv vf+0x90 (empty in the Idle
  // drivers, not modelled).
  virtual bool StrafeStand(bool alerted) = 0;
};

// 0x11a0420(drv, &w, allow, q): the first exit of the kinds `allow` (TM flag bits as TransitionWindowFlags) and the
// window open. defaultWindow: [0x99e7aac] (0.2 in the image). tm7c4: TM +0x7c4 (0x1138660(tm, 1): bit 14 clear).
bool AnimTransition(const TransitionWindow& w, uint32_t allow, const AnimTransitionRequest* q, float defaultWindow,
                    uint32_t tm7c4, AnimTransitionEnv& env);

}  // namespace msm2::state
