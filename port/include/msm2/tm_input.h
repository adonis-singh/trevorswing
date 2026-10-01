// HeroTransitionManager input update 0x113d250 (runs every frame before the states): stick fields, the
// ability lock mask, held-button bits +0x802/+0x803 and their timers, the sprint toggle, the stick history ring
// and the air trick input (+0xaf8..+0xb02). Notes: docs/re/abilities/web-wings.md (HTM input update).
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"

namespace msm2::state {

// What 0x113d250 reads outside the TM. cache = HeroPointerCache [tm+0x658], input = [tm+0x60].
class TmInputEnv {
 public:
  virtual ~TmInputEnv() = default;
  virtual float StickMagnitude() = 0;  // InputQueryByHash 0x144da50([tm+0x10], ?, 0x4453c00, 0x73420c96, 0, 0)
  virtual Vec3 Up() = 0;               // [cache+0xf8] +0x2f8
  // 0x144e060(&out, [tm+0x10], mag, ang, 1, 0.02, 0.12, &up, 0x4453c00, 0x73420c96, 0, 1, 0); mag and ang
  // null for the second (world up) call.
  virtual Vec3 StickWorldDir(const Vec3& up, float* mag, float* ang) = 0;
  virtual bool InputEnabled() = 0;  // 0x34c9f30(.data 0xb26b150)
  // 0xf31190([cache+0x250], &pos, dir, mag, 0, 0.7, &up, f7e0)
  virtual void Track(const Vec3& pos, Vec3* dir, float* mag, const Vec3& up, float* f7e0) = 0;
  virtual uint32_t MacroFlags() = 0;          // HeroMacroState [cache+0xa8] +0x4c
  virtual bool MacroF82() = 0;                // HeroMacroState +0x82 != 0
  virtual void LockMask(uint32_t out[4]) = 0;  // 0x33cf900([cache+0x60], out, 4)
  virtual float CameraStick() = 0;            // HeroCameraManager [cache+0x108] vf 0xb0 (0x1059910)(0)
  virtual bool Down(uint32_t hash, bool b) = 0;  // Input_ActionDown 0x1056910(input, hash, b)
  virtual uint8_t GameSetting(uint32_t id) = 0;  // 0x3603cd0(.data 0xb6c9270, &id)
  // HeroButtonCache_Pressed 0x1056720(input, hash, window, a4, 0)
  virtual bool Pressed(uint32_t hash, float window, bool a4) = 0;
  virtual void Consume(uint32_t hash) = 0;  // 0x1056b90(input, hash, 0, 0, 0)
  virtual bool LocalF134Clear() = 0;        // HeroLocal [cache+0xa0] present and +0x134 == 0
  virtual bool Gate() = 0;                  // 0x1139300(tm, 0)
  virtual bool WingsuitInputTest() = 0;     // 0x1138ee0(tm, 0)
  virtual bool AbilityBusy(uint32_t k) = 0;  // 0x1048c50([cache+0x128], k, 0x1e, 0x25)
  // HeroAbilityLock [cache+0x60] vf10 0x33cf040(index, set, time): a timed ability lock.
  virtual void AddLock(uint32_t index, uint32_t set, float time) = 0;
  virtual int32_t MoverMode() = 0;          // 0x10bac40([cache+0xf0])
  virtual void F27cc0() = 0;                // 0xf27cc0([cache+0x1a8])
  virtual bool CacheF1c0() = 0;             // [cache+0x1c0] != 0
  virtual void Block(uint32_t hash, bool on) = 0;  // 0x1057040(input, hash, on): action blocked while on
  virtual bool InAirTrick() = 0;            // 0x36743d0([tm+0x50], 0) == ClassInfo 0xb242f10
  virtual bool RollHoldAlways() = 0;        // .data 0x99e7a04
};

// 0x113d250. clk: frame clock 0xc10e6e0 (now, input dt +0x20); time: 0xc10e6f8 (stick history stamps).
void TmUpdateInput(TransitionManager& tm, const FrameClock& clk, double time, TmInputEnv& env);

}  // namespace msm2::state
