// The HitPause component (ClassInfo 0xc219b00, 0x70 bytes) and its system (0xc219be8): docs/re/hit-pause.md.
// Apply 0x342a450, Reapply 0x342a3a0, Cancel 0x342a0e0, IsPaused 0x342a180, End 0x342a070, Tick 0x342a220, the system's dt 0x342a8a0.
// The AnimImpactEventManager's duration rule 0xaf64e0 (the hero's own pause, the pending list) and the target's share 0xaf6010.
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
  virtual void Shake(const float off[3]) = 0;  // [29bd7b0(+0x5c)] +0xb8..+0xc0 = off
  virtual void ResetShake() = 0;        // 0x33b27c0(postOffsets, 1)
  virtual void Destroy() = 0;           // 0x29ba570(comp, 0)
};

// 0x342a450 / 0x342a3a0 on the actor's component (created when absent). false: nothing applied (no actor, dur <= 0, disabled).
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

}  // namespace msm2::hitpause
