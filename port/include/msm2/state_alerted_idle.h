// HeroStateAlertedIdle (ClassInfo 0xb24f340, 0x178 bytes; its driver HeroStateAlertedIdleLocal is HeroStateIdleLocal): the Idle TransitionIdle asks for
// while Hero::Attitude's mode ([cache+0x2a8] +0x50) is 1 or 2. Its four overrides on HeroStateIdle; the other slots are Idle's.
#pragma once
#include "msm2/state_idle.h"

namespace msm2::state {

struct AlertedIdleProc {
  IdleProc idle;
  uint32_t checkedAnim;  // +0x170 the class last asked of the graph
  uint8_t present;       // +0x174 the graph's answer, kept as a byte
  uint8_t pad175[3];
};
static_assert(sizeof(AlertedIdleProc) == 0x178 && offsetof(AlertedIdleProc, checkedAnim) == 0x170);

struct AlertedIdleEnv {
  virtual ~AlertedIdleEnv() = default;
  virtual void IdleReset() = 0;                                   // processor 0x1360230
  virtual void SetGraphVar(uint32_t hash, uint32_t value) = 0;    // 0x28ce990
  virtual void IdleOnEnter(const IdleData& data) = 0;             // processor 0x1360320
  virtual bool HasCombat() = 0;                                   // [cache+0xd0] != null
  virtual void CombatFlag() = 0;                                  // its +0x744 |= 0x4000
  virtual uint8_t GraphHas(uint32_t anim) = 0;                    // 0x28cd810, raw byte
  virtual uint32_t IdleAnim(int32_t mode) = 0;                    // 0x1360fb0
  virtual void IdleTimes(float* a, float* b, float* c, float* d) = 0;  // 0x13618f0
};

// vf10 0x1358ab0: Idle's reset, then the fidgets on (+0x160 1, +0x161 0, +0x162 0) and the graph check forgotten.
void AlertedIdleReset(IdleProc& idle, uint32_t* checkedAnim, uint8_t* present, AlertedIdleEnv& env);
// vf11 0x1358af0: the graph's awareness (0x5398d53b) to kAwarenessAlert (0xb5f3b93b) before Idle's enter.
void AlertedIdleOnEnter(const IdleProc& idle, const IdleData& data, AlertedIdleEnv& env);
// vf25 0x1358b60: Idle's class for modes 1 to 3; else the idle class 0xecb475a5 when the graph has it (asked once), else Idle's.
uint32_t AlertedIdleAnim(uint32_t* checkedAnim, uint8_t* present, int32_t mode, AlertedIdleEnv& env);
// vf29 0x1358be0: Idle's times with the first at least 5 s and the second at least 8 s (.rdata 0x52f9be8, 0x53059b8).
void AlertedIdleTimes(float* a, float* b, float* c, float* d, AlertedIdleEnv& env);

}  // namespace msm2::state
