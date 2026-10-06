// CombatTracker (ClassInfo 0xae801b0, 0xb8 bytes, [cache+0x148]): the hero's combat state +0x48 (1 out of combat, 2 in
// combat, 3 a started combat) that the WAM user, HeroEmoteManager's passive lock and HTM vf12 read. Its batch 0xa589b0
// runs 0xa596f0 per tracker with the batch dt times the component's +0x18. The state moves through 0xa59330 (3),
// 0xa59450 (2) and 0xa59530 (1); +0x80 holds which of them ran (8 / 4 / 2 skip a repeat), +0x84 counts down +0x88
// seconds with no attacker before +0x80 clears and the tracker may leave combat.
#pragma once
#include <cstddef>
#include <cstdint>

namespace msm2::combat {

struct CombatTracker {
  uint8_t pad0[0x48];
  int8_t state;        // +0x48 StateValue (0x3676910 sets it)
  uint8_t pad49[0x58 - 0x49];
  uint32_t attackers;  // +0x58 the component whose +0xfff4 counts the actors fighting the hero
  uint32_t near;       // +0x5c the component asked vf+0x60(+0x98) in state 1
  uint8_t pad60[0x68 - 0x60];
  double f68;          // +0x68 the game time of the last 0xa59330 / 0xa59450
  double f70;
  double f78;          // +0x78 the game time state 3 was left
  int32_t f80;         // +0x80 bit 1 0xa59450 / 0xa59330 ran, 2 0xa59330 (6), 3 skips 0xa59330
  float f84;           // +0x84 the countdown (-1 off)
  float f88;           // +0x88 its length (CombatTrackerPrius)
  uint32_t f8c;        // +0x8c bit 0 an attacker, 1 forced combat, 2 combat entered
  int32_t f90;         // +0x90 HeroEnterCombatVolumeEvent count less HeroLeaveCombatVolumeEvent's
  int32_t f94;         // +0x94 the attackers' count
  uint32_t f98;        // +0x98
  float f9c, fa0, fa4;  // +0x9c the near countdown, its lengths
  uint8_t fa8;         // +0xa8 bit 1 nobody near
  uint8_t pada9[0xb0 - 0xa9];
  uint8_t fb0;         // +0xb0
  uint8_t padb1[0xb8 - 0xb1];
};
static_assert(offsetof(CombatTracker, state) == 0x48 && offsetof(CombatTracker, attackers) == 0x58 &&
              offsetof(CombatTracker, f68) == 0x68 && offsetof(CombatTracker, f80) == 0x80 &&
              offsetof(CombatTracker, f8c) == 0x8c && offsetof(CombatTracker, f98) == 0x98 &&
              offsetof(CombatTracker, fa8) == 0xa8 && offsetof(CombatTracker, fb0) == 0xb0 &&
              sizeof(CombatTracker) == 0xb8);

struct CombatTrackerEnv {
  virtual int32_t Mode() = 0;                     // .data 0xc1e5a60 (1 forces combat with an attacker, 3 holds it)
  virtual bool Attackers(int32_t* count) = 0;     // 0x29bd7b0(&+0x58): its +0xfff4; false without the component
  virtual bool Near(uint32_t f98, bool* r) = 0;   // 0x29bd7b0(&+0x5c) vf+0x60(f98); false without the component
  virtual void Enter3() = 0;                      // 0xa59330
  virtual void Enter2() = 0;                      // 0xa59450
  virtual void Enter1() = 0;                      // 0xa59530
};
// 0xa596f0(tracker, dt).
void CombatTrackerUpdate(CombatTracker& t, float dt, CombatTrackerEnv& e);

}  // namespace msm2::combat
