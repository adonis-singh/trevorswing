// HeroSpiderSenseManager (ClassInfo 0xb223530, 0x3b0 bytes; docs/re/spider-sense.md): the hero's spider sense halo.
// The HeroDodgeManager's sense pass counts the attacks the sense is on for (+0x38c, 0x10f50a0 / 0x10f4b90); the
// manager's update 0x10f5a60 starts the warning (SpiderSenseWarningStartEvent, the halo) while any counts and stops it
// (message 0x199f7629) at least 0.25 s after the start. The attack windows' perfect window (+0x390, 0x10f5110 /
// 0x10f4c10) sets the halo FX's 0x9402b89e parameter to 1 (red) and sends SpiderSenseWarningImminentDanger{Start,Stop}.
// Fields: +0x10 actor, +0x378 HeroPointerCache, +0x380 a hero component handle, +0x384 the halo FX handle (set by the
// FX's spawn message, 0x10f4fc0), +0x388 0, +0x38c attack count, +0x390 imminent count, +0x398 start time (actor
// clock), +0x3a0 warning on, +0x3a1 enabled (1), +0x3a2 stop is a dodge, +0x3a4 frame, +0x3a8 / +0x3ac the attack
// windows' time to the next perfect window and in-window flag (0x10f53e0).
#pragma once
#include <cstdint>
#include "msm2/math.h"

namespace msm2::state {

struct SpiderSense {
  alignas(16) uint8_t b[0x3b0];
};

struct SpiderSenseEnv {
  virtual ~SpiderSenseEnv() = default;
  virtual uint32_t HeroId() = 0;                       // 0x29ba730
  // 0x2a3eea0(0xbb51c20, hash, target, &payload, 1, 0, 0, 0, 0, 0, 0, 0, 0); returns the message bytes.
  virtual uint8_t* Post(uint32_t hash, uint32_t target, uint32_t payload) = 0;
  virtual uint64_t FindEffect(uint32_t handle) = 0;    // 0x2cf6280(&handle)
  virtual void EffectParam(uint64_t effect, uint32_t hash, float value) = 0;  // 0x2ddb9f0(effect, hash, &v, 4)
  enum class Event { WarningStart, ImminentStart, ImminentStop };
  // The DDL event's construction (0x222db90 / 0x222dad0 / 0x222db00 and the event's vf10): its bytes.
  virtual uint8_t* NewEvent(Event e) = 0;
  virtual void Send(uint8_t* event, uint32_t target) = 0;  // 0x29ba8d0
  virtual void FreeEvent(uint8_t* event, Event e) = 0;     // vf12 and the base destructor
  virtual double Clock() = 0;                          // 0x29ba810
  virtual bool AlertSetting() = 0;                     // 0x382370: game setting 0x9b != 0xff
  virtual uint64_t FindHandleObject(uint32_t handle) = 0;  // 0x29bd7b0
  virtual void ObjectCount(uint64_t object, int delta) = 0;  // object +0x235 += delta
  virtual bool CameraPosition(Vec3* out) = 0;          // cache +0x108 (false: none), its vf14(&out)
  // The head joint 0xd3491188 world position when the actor's anim (+0) exists, has +0x5f clear and the joint
  // (0x2b16f60 / Anim_JointMatrix 0x2b15fe0 and Mat4_Mul 0x31151c0); else Driver_ActorPosition 0x29ba760.
  virtual Vec3 HeadPosition() = 0;
  virtual bool AudioFocusOn() = 0;                     // global 0xb223522
  virtual void SetAudioFocusOn(bool on) = 0;
  virtual bool AudioFocusEnabled() = 0;                // vf6 (+0x30)
  virtual void AudioFocus() = 0;                       // 0x10f5d80(manager, 0)
  virtual bool Suppressed() = 0;  // !0x34711b0(hero id) || [cache +0x60] vf14(0x3a)
  virtual int32_t DebugDraw() = 0;                     // global 0xb22042c
  virtual void PostAudio(uint32_t hash, uint32_t target, uint32_t payload) = 0;  // 0x2a3eea0 without fields
};

void SpiderSenseAdd(SpiderSense& s, uint32_t handle, SpiderSenseEnv& env);      // 0x10f50a0
void SpiderSenseRelease(SpiderSense& s, uint32_t handle, SpiderSenseEnv& env);  // 0x10f4b90
void SpiderSenseImminentOn(SpiderSense& s, SpiderSenseEnv& env);                // 0x10f5110
void SpiderSenseImminentOff(SpiderSense& s, SpiderSenseEnv& env);               // 0x10f4c10
void SpiderSenseStart(SpiderSense& s, SpiderSenseEnv& env);                     // 0x10f54a0
void SpiderSenseStop(SpiderSense& s, SpiderSenseEnv& env);                      // 0x10f5700
void SpiderSenseUpdate(SpiderSense& s, SpiderSenseEnv& env);                    // 0x10f5a60 (batch 0x10f4820)

}  // namespace msm2::state
