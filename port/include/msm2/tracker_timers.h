// HeroTraversalTracker timers 0xf35280(trk, dt), run by the tracker frame update 0xf348e0 with dt times the
// component's time scale. The twelve floats +0x340..+0x36f count down to 0. The release blend +0x3bc counts up to
// +0x3cc (or +0x3c8 once +0x770 bit 0 is set); the timers +0x3d0, +0x3d4, +0x3d8, +0x3dc and +0x3e0 (with +0x3e4)
// count down. When one expires it is set to -1 and the HeroAbilityLock entry its setter took (set 2, counted) is
// released: +0x3cc index 0x1f (flag +0x76e bit 6, HTT_SetReleaseBlend 0xf33110), +0x3d0 0x1c (+0x76e bit 7,
// 0xf332d0), +0x3d4 0xe (+0x76f bit 2), +0x3d8 0x2b (+0x76f bit 3, 0xf32890), +0x3dc 0x3e (+0x76f bit 1),
// +0x3e0 0x16 (+0x76f bit 0, 0xf33280).
#pragma once
#include <cstdint>

#include "msm2/ability_lock.h"

namespace msm2::tracker {

class TimersHost {
 public:
  virtual ~TimersHost() = default;
  virtual bool Bit802_5() = 0;                  // TM_Bit802_5 0x1138d20 on [cache+0xb8]
  virtual void LockAdd(uint32_t index) = 0;      // [cache+0x60] vf10(index, 2, 0)
  virtual void LockRelease(uint32_t index) = 0;  // [cache+0x60] vf11(index, 2)
};

// 0xf35280(trk, dt) on the 0x780-byte tracker; nothing happens when [cache+0xa0] is null (cacheA0 false).
void Timers(uint8_t* trk, TimersHost& h, bool cacheA0, float dt);

// HTT_SetF3d0 0xf332d0(trk, x): +0x3d0 = max(x, 0) and lock 0x1c taken once (+0x76e bit 7).
void SetF3d0(uint8_t* trk, TimersHost& h, float x);
// 0xf32840(trk, x): +0x3d4 = max(x, 0) and lock 0xe taken once (+0x76f bit 2).
void SetF3d4(uint8_t* trk, TimersHost& h, float x);
// HTT_SetF3d8 0xf32890(trk, x): +0x3d8 = max(x, 0) and lock 0x2b taken once (+0x76f bit 3).
void SetF3d8(uint8_t* trk, TimersHost& h, float x);
// 0xf33500(trk, x): +0x3dc = max(x, 1e-4); with x > 1e-4 lock 0x3e taken once (+0x76f bit 1).
void SetF3dc(uint8_t* trk, TimersHost& h, float x);
// HTT_SetJumpBlend 0xf33280(trk, a, b): +0x3e0 = a, +0x3e4 = b; with a > 0 lock 0x16 taken once (+0x76f bit 0).
void SetJumpBlend(uint8_t* trk, TimersHost& h, float a, float b);
// 0xf32d20(trk, x): +0x3f0 = x.
void SetF3f0(uint8_t* trk, float x);

// EnableSwingEvent's EnableType (message +0x138, clip event field 0xb8f74eb3; table .data 0x9d74b28).
enum class EnableType : int32_t { kAll = 0, kRePressOnly = 1 };

// The tracker's EnableSwingEvent handler 0xf30aa0 (subscribed by its constructor 0xf2c980). kRePressOnly sets each of
// +0x3c8, +0x3d0, +0x3d4, +0x3d8 that is not negative to 0.001, so they expire on the next Timers. Anything else
// ends the release blend (+0x3bc = 100), sets +0x3c8..+0x3d8, +0x3e0, +0x3e4 to -1 and releases the locks of
// +0x76e bits 6, 7 and +0x76f bits 0, 2, 3, then clears those bits (+0x3dc and its lock 0x3e stay).
void OnEnableSwingEvent(uint8_t* trk, TimersHost& h, int32_t enableType);

// 0xf308e0(trk): the time left on the tracker's lock 0x1c (+0x3d0) when only the tracker holds it, -1 when nobody
// does, 1e30 when another holder does.
float ZipLockTime(const uint8_t* trk, const abilitylock::Lock& lock);

}  // namespace msm2::tracker
