// The HitPause component (ClassInfo 0xc219b00, 0x70 bytes) and its system (0xc219be8): docs/re/hit-pause.md.
// Apply 0x342a450, Reapply 0x342a3a0, Cancel 0x342a0e0, IsPaused 0x342a180, End 0x342a070, Tick 0x342a220, the system's dt 0x342a8a0.
// The AnimImpactEventManager's duration rule and gates 0xaf64e0 (the hero's own pause, the pending list) and the target's share 0xaf6010 / 0xaf5e60.
#pragma once
#include <cstdint>

namespace msm2::hitpause {

constexpr float kIdleTotal = __builtin_bit_cast(float, 0x38d1b717u);  // +0x64 when idle (0.0001)

struct Component {
  float vec[3] = {};      // +0x4c shake direction
  float remaining = 0;    // +0x60
  float total = kIdleTotal;  // +0x64
  uint8_t state = 0;      // +0x68: 0 idle, 1 apply deferred, 2 end deferred
  uint8_t freeze = 0;     // +0x69
  bool alive = false;     // the component exists on the actor
};

// The engine side of one actor (each call is one callee of the functions; RVA in the comment).
struct Env {
  virtual ~Env() = default;
  virtual bool Disabled() = 0;          // byte 0xc279cf1 (DisableHitPause)
  virtual bool ApplyNow() = 0;          // byte 0xa17e880
  virtual void ActorActivate() = 0;     // 0x28a4e20 (sets the actor's flag 0x2000)
  virtual void ActorDeactivate() = 0;   // 0x28a4d40 (clears it)
  virtual bool ActorActive() = 0;       // flag 0x2000
  virtual void FlagAnimController() = 0;  // [29bd7b0(+0x58)] +0x48 |= 4
  virtual bool Shake(const float off[3]) = 0;  // [29bd7b0(+0x5c)] +0xb8..+0xc0 = off; false when the actor has no PostOffsets (nothing is written)
  virtual void ResetShake() = 0;        // 0x33b27c0(postOffsets, 1) when the actor has PostOffsets
  virtual void Destroy() = 0;           // 0x29ba570(comp, 0)
  virtual void PostUpdate() = 0;        // 0x342a000: HitPauseUpdateEvent (0x538e3489) to the actor, two zero floats
};

// 0x342a3a0 (Reapply) and the body of 0x342a450 after its find-or-add: nothing when DisableHitPause is set, else the vector, the max rule on the
// remaining and total time, the freeze byte, the immediate or deferred start, and the HitPauseUpdateEvent.
void Set(Component& c, float dur, const float vec[3], bool freeze, Env& e);
// 0x342a450 on the actor's component (created when absent). false: nothing applied (no actor, dur <= 0 or NaN).
bool Apply(Component& c, float dur, const float vec[3], bool freeze, Env& e);
// 0x342a070.
void End(Component& c, Env& e);
// 0x342a220 with the system's dt.
void Tick(Component& c, float dt, Env& e);
inline bool IsPaused(const Component& c) { return c.alive && 0.0f < c.remaining; }  // 0x342a180
// 0x342a8a0: the real frame time: the sim dt (f64 0xc10e6e8) over the global scale (f64 0xc10e6a0); 0 when the scale is 0 or the system is off.
float SystemDt(double simDt, double scale, bool systemOn);

// 0xaf64e0's duration: the impact payload's +0x38 when it exists and is >= 0, else the manager's +0x1174; <= 0 means no pause.
float ImpactDuration(const float* payloadDuration, float managerDuration);
// 0xaf64e0's target gates: WAMDamageProperties +0x58 SkipHitPauseOnNonBots / +0x59 SkipHitPauseOnNonTargets.
bool TargetAllowed(bool skipNonBots, bool skipNonTargets, bool targetIsBot, bool targetIsMoveTarget);

// The manager's list of hit targets that still wait for their share (mgr +0x118c count, +0x1190 handles, +0x11b0 frame stamps), 8 at most.
struct Pending {
  uint32_t count = 0;
  uint32_t handle[8] = {};
  uint32_t stamp[8] = {};
};

// What 0xaf64e0(mgr, impact i, target) reads: the impact record's payload (null: none), the manager's duration, and the target.
struct ImpactInput {
  const float* payload = nullptr;  // 0x16eded0(record i) +0x38 (HitPauseDuration)
  float managerDuration = 0;       // mgr +0x1174
  bool hasTarget = false;
  bool hasDamageProps = false;     // 0xfbe2c0(mgr +0x1160) found the move (its WAMDamageProperties at +0x138 or [def +0x90] + 0x268)
  bool skipNonBots = false, skipNonTargets = false;  // WAMDamageProperties +0x58, +0x59
  bool targetIsBot = false;        // the target owns BotComponent 0xad6ec60
  bool targetInTargets = false;    // the target's handle is in mgr +0x1154 (count +0x115c)
  bool targetNoPending = false;    // the target owns BreakableComponent 0xc1fdb30 or DestructibleComponent 0xbae9a10: it is not put on the list
  uint32_t targetHandle = 0;
  uint32_t stamp = 0;              // dword 0xc10e6f4 (the frame counter)
};
// 0xaf64e0: the hero's own pause (Apply on mgr +0x10's actor, vector 0, freeze 0) and the target's place on the pending list. true when the pause was applied.
bool ImpactPause(const ImpactInput& in, Pending& pending, Component& hero, Env& heroEnv);
// 0xaf6010 (and its message twin 0xaf5e60): a target's reaction asks for its share. The hero's remaining pause (heroRemaining; 0 without the component), replaced by
// the target's HeroTargetHitPauseModifier value when one matches the move (`modifier`, null when the target has none or none matches; only read when the target's
// actor exists); a target on the list gets Apply(remaining, 0, 0) and leaves the list (the last entry takes its place). `target`: its component, null when the
// handle resolves to no actor. true when the entry was taken.
bool TargetShare(Pending& pending, uint32_t handle, float heroRemaining, const float* modifier, Component* target, Env& targetEnv);

}  // namespace msm2::hitpause
