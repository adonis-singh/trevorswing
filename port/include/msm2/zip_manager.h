// Hero::HeroWebZipManager (component at [HeroPointerCache+0x260], vtable 0x5431428): re-zip counters and the zip
// lockout. RE notes: docs/re/webzip.md section 1.2.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::zip {

// Manager +0x48..+0x63 (ctor 0x1161d80: counters 0, timers -1, +0x60 = 1).
struct WebZipManager {
  uint32_t c48, c4c, c50;  // +0x48 re-zips (0x1162150), +0x4c, +0x50; count 0x1161fe0
  float lockout;           // +0x54 zip lockout; the web-zip transition needs it below 1e-4 (0x1161f70)
  float reset;             // +0x58 counter reset timer, -1 when off
  float reset_b;           // +0x5c second reset timer, -1 when off
  uint8_t b60;             // +0x60
  uint8_t pad61[3];
};
static_assert(offsetof(WebZipManager, lockout) == 0x54 - 0x48 && offsetof(WebZipManager, reset_b) == 0x5c - 0x48 &&
              sizeof(WebZipManager) == 0x1c);

// 0x1161e50, one manager of the update list: when flags (+0x25) has bit 0 and not bit 1, x = dt * scale (+0x18);
// the lockout counts down to 0, the timers count down while positive, and a timer reaching 0 resets the counters
// unless the other one is still running.
void ManagerUpdate(WebZipManager& m, uint8_t flags25, float scale, float dt);

// The new state's class for 0x1162000: its ClassInfo RVA and ClassInfo_IsA 0x29ba530.
struct StateClass {
  uint32_t rva;
  virtual bool IsA(uint32_t base_rva) = 0;
};
constexpr uint32_t kCiHeroStateSwing = 0xb24b740, kCiHeroStateJump = 0xb245e90, kCiHeroStateWebZip = 0xb2550a0;
// 0x1162000, called by HTM 0x11396f0 on every hero state change: with any counter set, entering HeroStateSwing
// arms the reset timer at 0.33 s; HeroStateJump (Fall, SwingJump), HeroStateWebZip and four combat/line states
// stop it; any other state arms it at 1e-4 (reset on the next update).
void ManagerStateChange(WebZipManager& m, StateClass& cls);

// 0x1162150(mgr, lockout, inc): +0x48 += inc, lockout. Returns the HeroAbilityLock duration the original then
// requests (vf+0x50(10, 2, max(lockout, 1)) on component 0xb1f0d10) when +0x48 > 4, else 0.
float ManagerSetLockout(WebZipManager& m, float lockout, bool inc);

// 0x1162120: +0x5c = 3 while +0x48 < 3, else 4.
void ManagerReZip4(WebZipManager& m);

// 0x11620e0, from the traversal dodge's OnEnter: +0x4c += 1; once the three counters sum to 2 or more, the lockout
// is at least 0.6 s (.rdata 0x530c28c).
void ManagerDodge(WebZipManager& m);

}  // namespace msm2::zip
