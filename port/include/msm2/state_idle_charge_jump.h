// HeroStateIdleChargeJump overrides on Idle; layouts and RVAs from the exe's 0x545f0a0/0x545f1c8 vtables.
#pragma once
#include "msm2/state_idle.h"

namespace msm2::state {

struct IdleChargeJumpProc {
  IdleProc idle;
  uint32_t checkedAnim;  // +0x170 last charged loop/intro checked in the graph
  uint8_t present;       // +0x174 GraphHas result, kept as a byte
  uint8_t pad175[3];
};
static_assert(sizeof(IdleChargeJumpProc) == 0x178 && offsetof(IdleChargeJumpProc, checkedAnim) == 0x170);

struct IdleChargeJumpEnv {
  virtual void IdleReset() = 0;                               // processor 0x1360230
  virtual void SetGraphVar(uint32_t hash, uint32_t value) = 0;  // 0x28ce990
  virtual void IdleOnEnter(const IdleData& data) = 0;           // processor 0x1360320
  virtual bool HasCombat() = 0;                               // [cache+0xd0] != null
  virtual void CombatFlag() = 0;                              // combat +0x744 |= 0x4000
  virtual uint8_t GraphHas(uint32_t anim) = 0;                 // 0x28cd810, raw byte
  virtual uint32_t IdleAnim(int32_t mode) = 0;                 // 0x1360fb0
  virtual void PhaseBegin(float dt) = 0;                      // 0x29ba030(proc, 0xb2503d0, 0, dt)
  virtual void Update(float dt) = 0;                          // processor vf20
  virtual void CombatMode() = 0;                              // processor vf31
  virtual uint32_t CombatHandle() = 0;                        // 0x3747230: packed handle from +8/+0xc, 0 if null
  virtual void Times(float* from, float* to) = 0;             // processor vf29(null, null, from, to)
  virtual uint32_t Random() = 0;                              // Xorshift128 0x307ec20
  virtual void LegIk() = 0;                                   // processor vf21
  // TM +0x68(1,0,0,1,anim,null,1.0,0,1,0,0,0.0,0): same request as IdleDriverEnv::TmIdle.
  virtual bool IdleExit(uint32_t anim) = 0;
};

void IdleChargeJumpReset(IdleChargeJumpProc& p, IdleChargeJumpEnv& env);                        // 0x1362bd0
void IdleChargeJumpOnEnter(IdleChargeJumpProc& p, const IdleData& data, IdleChargeJumpEnv& env);  // 0x1362c10
uint32_t IdleChargeJumpAnim(IdleChargeJumpProc& p, int32_t mode, IdleChargeJumpEnv& env);         // 0x1362c80
void IdleChargeJumpPhaseA(IdleChargeJumpProc& p, float dt, IdleChargeJumpEnv& env);               // 0x1362960
bool IdleChargeJumpStance(const IdleDriver& d, IdleChargeJumpEnv& env);                         // 0x1362f40

}  // namespace msm2::state
