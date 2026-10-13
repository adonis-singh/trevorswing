// The web status of an enemy: StatusEffectTrackerBase / StatusEffectTrackerWebbed (vtable 0x535beb8): the tracker component that accumulates the status amount of the
// damage events a web shot queues, decays it, and applies the StatusEffectWebbed at its limit. Recon: docs/re/web-shooter.md "Round five"; notes in docs/log/claude-webshooter.md.
// RVAs are image-relative. Config values: msm2/status_config.h (read from the install).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/shot_damage.h"

namespace msm2::status {

// The tracker component: its bytes as MSM2 lays them out (0x500 recorded; the Webbed one is 0x450 long). Base fields below +0xa8, the Prius config copy at +0x348 and the Webbed state above +0x3f0.
struct Tracker {
  alignas(16) uint8_t b[0x500];
  template <class T> T& at(size_t off) { return *reinterpret_cast<T*>(b + off); }
  template <class T> const T& at(size_t off) const { return *reinterpret_cast<const T*>(b + off); }
  enum : size_t {
    kActor = 0x10,              // the tracker's actor ([actor] = its physics object, +8 / +0xc its handle)
    kTimeScale = 0x18,          // f32 the batch update scales dt by
    kFlags = 0x25,              // u8 bit 0 running, bit 1 paused (the batch update's gate)
    kEffect = 0x48,             // u32 handle of the status effect this tracker applied (0: none), +0x4c the source id that applied it
    kSource = 0x4c,
    kAmount = 0x54,             // f32 the build-up, 0 .. kLimit
    kLimit = 0x58,              // f32 the threshold (recomputed at every add)
    kIdle = 0x5c,               // f32 seconds since the last add (the decay clock)
    kDecayDelay = 0x60,         // f32 decay starts at this idle time (negative: never)
    kDecayRate = 0x64,          // f32 amount per second
    kIncomingModifier = 0x68,   // f32 factor on the amount an event brings (vf +0xa0)
    kDuration = 0x6c,           // f32 the effect's base duration (vf +0x70)
    kBlockoutJitter = 0x7c,     // f32 +- jitter of the blockout
    kBlockoutStart = 0x80,      // f32 game time the blockout began, +0x84 its length (adds are refused until their sum is in the past)
    kBlockoutLength = 0x84,
    kEventDuration = 0x88,      // f32 / f32 / f32: the last event's status duration, amount, action count
    kEventAmount = 0x8c,
    kEventActionCount = 0x90,
    kEventDamageHash = 0x94,    // u32 / u32 / u16 / u8 copied from the event (vf19)
    kEventRequestFlags = 0x98,
    kEventWeapon = 0x9c,
    kEventMacro = 0x9e,
    kDisabledUntil = 0xa0,      // f64 vf +0xb0 "blocked": game time below it
    kType = 0xa8,               // u32 the DamageStatus type this tracker takes (0x15 web impact)
    kEventCopy = 0xb0,          // the event record vf19 copies (0x34263f0)
    // Webbed (StatusEffectTrackerWebbedPrius is embedded at +0x348: field + 0x348)
    kThreshold = 0x350, kPriusDecayRate = 0x354, kPriusDecayDelay = 0x358, kPriusIncoming = 0x35c, kPriusDurationMod = 0x360,
    kShellInitial = 0x370, kShellFull = 0x388, kShellFullOnly = 0x3a0,
    kBlockoutDuration = 0x3ac, kResistanceGain = 0x3b0, kResistanceMax = 0x3b4, kResistanceResetTime = 0x3b8, kRefreshMinTime = 0x3bc, kRefreshMode = 0x3c0,
    kFront = 0x40c,             // f32 amount that came from in front of the actor's facing, +0x410 from behind (each <= limit)
    kBack = 0x410,
    kAttacker = 0x41c,          // u32 handle of the actor of the last event's source
    kLastWebbed = 0x428,        // f64 game time the effect last ended
    kReWebbedFlag = 0x439,      // u8 set by ShotWebShooter vf48 when the web amount passes 0.65 of the limit
    kOverflow = 0x440,          // f32 amount that went past the limit while full, <= limit
    kResistance = 0x444,        // f32 0 .. 1: the share of an add that is refused (gained by repeated webbing, reset after kResistanceResetTime)
  };
};
static_assert(sizeof(Tracker) == 0x500);

constexpr uint32_t kEventBuildup = 0xf8b77e6a;  // StatusEffectBuildupEvent: +0x138 the tracker's type, +0x13c the percent, +0x140 the amount (base class only)
constexpr uint32_t kClsBot = 0xad6ec60, kClsHeroCharacter = 0xb1e7120;

// What the tracker's code asks of MSM2 (every call logged in the oracle).
struct TrackerEnv {
  virtual ~TrackerEnv() = default;
  virtual double GameTime() = 0;                                              // global 0xc10e6e0 (f64)
  virtual void SetFlag(Tracker& t, uint32_t flag) = 0;                        // 0x29ba9f0(tracker, flag): wake the component
  virtual void ClearFlag(Tracker& t, uint32_t flag) = 0;                      // 0x29ba130
  virtual uint8_t* PostEvent(uint32_t hash, uint32_t sender) = 0;             // 0x2a3eea0(bus 0xbb51c20, hash, sender, ...): the event (dirty masks at +8 / +0x18)
  virtual const uint8_t* LookupComponent(const uint32_t* handle) = 0;         // 0x29bd7b0: a component by handle (the effect, the source)
  virtual const uint8_t* ResolveActor32(const uint32_t* handle) = 0;          // 0x28a8970
  virtual void* FindComponentTable(const uint8_t* actorPlus80, uint32_t cls) = 0;  // 0x29bd860, the actor's u16 +0x88 above 0
  virtual void* FindComponentList(const uint8_t* actorPlus58, uint32_t cls) = 0;   // 0x29bea20
  virtual void* FindComponentLoose(const uint8_t* actorPlus58, uint32_t cls) = 0;  // 0x29becd0(actor + 0x58, class 0xbae4830)
  virtual const uint8_t* ParentActor(const uint8_t* actor) = 0;               // 0x2dbbde0: the actor it is attached to
  virtual const uint8_t* RootOfActor(const uint8_t* actor) = 0;               // 0x2dbbe00
  virtual const Vec3* ActorPosition(const void* object) = 0;                  // 0x29ba760
  // the tracker's virtuals
  virtual bool IsBlocked(Tracker& t) = 0;                                     // vf +0xb0 (0x16ae620: now < +0xa0)
  virtual uint32_t RemapType(uint32_t type) = 0;                              // 0x34267d0: the status type remap hook (the argument itself when none)
  virtual const uint8_t* StatusEntryAt(const shot::DamageEvent& e, uint32_t index) = 0;  // 0x39eefb0(event, index): a 0x38-byte entry (+0x28 type, +0x2c amount, +0x30 duration, +0x34 action count)
  virtual void CopyEvent(Tracker& t, const shot::DamageEvent& e) = 0;        // 0x34263f0(tracker + 0xb0, event, 0): the event record
  virtual void AddStatus(Tracker& t, float amount, uint32_t source) = 0;     // vf +0x58 (vf11): the class's own
  virtual const uint8_t* CreateEffect(Tracker& t, uint32_t source) = 0;       // vf +0x80: starts the StatusEffect, returns it (its handle at +0x1c)
  virtual void RefreshEffect(Tracker& t) = 0;                                 // vf +0x88
  virtual void EffectEnded(Tracker& t) = 0;                                   // vf +0x90 (Webbed 0x16e6a80)
  virtual float DurationFactor(Tracker& t) = 0;                               // vf +0x78 (Webbed 0x16e5790)
  virtual void NotFull(Tracker& t) = 0;                                       // vf +0xb8 (0x16e63a0)
  // the Webbed tracker's own helpers
  virtual float ResolveThreshold(float threshold, const uint8_t* actor) = 0;  // 0xbeac40(config table 0x99bd190, out, threshold, 8, actor, ...): the limit (out + 8)
  virtual const void* ShellName(const void* assetRef) = 0;                    // 0x3098730
  virtual const uint8_t* BotShellConfig(void* bot) = 0;                       // 0x3f0cc0
  virtual void CreateShell(Tracker& t, const char* tag, uint64_t key, const void* name) = 0;  // 0x16e7120(tracker, tag, key, name)
  virtual void ShellDone(Tracker& t) = 0;                                     // 0x16e8160
  virtual void ShellUpdate(Tracker& t) = 0;                                   // 0x16e8010
  virtual void ShellFull(Tracker& t) = 0;                                     // 0x16e7830
  virtual void ShellReset(Tracker& t) = 0;                                    // 0x16e79e0 (after a new effect, and when the effect ends)
  virtual void SetEffectDuration(const uint8_t* effect, float duration) = 0;  // 0x16c6f90(effect, duration)
  virtual uint8_t* PostReWebbed(Tracker& t) = 0;                              // 0x16e6f30(tracker, 0, 0): the "TargetReWebbedEvent" post
  virtual uint32_t Random24() = 0;                                            // Xorshift128 0x307ec20 >> 8
};

// StatusEffectTrackerBase vf10 0x16ae070: the damage event handler. Sums the event's status entries of this tracker's type and calls the class's AddStatus with the amount and the source id.
void HandleDamageEvent(Tracker& t, const shot::DamageEvent& e, TrackerEnv& env);
// StatusEffectTrackerBase vf19 0x16ae560: the event's identity into the tracker (called by vf10 before the add).
void CopyEventIdentity(Tracker& t, const shot::DamageEvent& e, TrackerEnv& env);
// StatusEffectTrackerBase vf11 0x16ae270 (the trackers that do not override it: the +0xa8 = 0x2b one in the take).
void AddStatusBase(Tracker& t, float amount, uint32_t source, TrackerEnv& env);
// StatusEffectTrackerWebbed vf11 0x16e5d60.
void AddStatusWebbed(Tracker& t, float amount, uint32_t source, TrackerEnv& env);
// The per-tracker body of the batch update 0x16ae690 (the running trackers, dt scaled by +0x18): the idle clock and the decay, and the end of the effect.
void UpdateTracker(Tracker& t, float dt, TrackerEnv& env);
// 0x16ae690(trackers, count, dt): UpdateTracker for each tracker whose flags byte (+0x25) has bit 0 set and bit 1 clear.
void UpdateBatch(Tracker* const* trackers, uint32_t count, float dt, TrackerEnv& env);
// StatusEffectTrackerBase vf18 0x16ae4e0: the blockout after the effect ended.
void StartBlockout(Tracker& t, TrackerEnv& env);
// StatusEffectTrackerWebbed vf18 0x16e6a80: the effect ended.
void WebbedEffectEnded(Tracker& t, TrackerEnv& env);

}  // namespace msm2::status
