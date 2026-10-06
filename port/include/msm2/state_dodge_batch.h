// The ClassInfo batches of HeroStateAirDodgeLocal (ClassInfo 0xb242af0: +0x00 0x12bfe10, +0x10 0x12c0000, +0x18 Update)
// and HeroStateJumpDodgeLocal (0xb2467b0: +0x00 0x12e3890 on 0x12e3ab0, +0x10 0x12e3970 on 0x12e3d70, +0x18 Update)
// around HeroStateJumpLocal_Motion 0x12f0380: the per-frame driver bookkeeping and the dodge-to-wall probe arming of the
// traversal targeting (+0x14ec0..+0x14ee4 and +0x1503e = 1; msm2/dodge_to_wall.h). Each batch body runs for an
// instance whose component +0x25 has bit 0 and not bit 1, with dt = batch dt x +0x18. The +0x10 batches first run the
// parent ClassInfo's slot 2 (0x29ba030 on HeroStateJumpLocal 0xb247140, which has none).
#pragma once
#include <cstdint>

#include "msm2/dodge_to_wall.h"
#include "msm2/state_air_dodge.h"
#include "msm2/state_jump_dodge.h"

namespace msm2::state {

// The dodge clip's progress the +0x10 batches lerp the extra range by: end is the driver's +0x270 when above 0, else
// the hero graph layer 0's duration (0x28cc330); time its time (0x28cc750). |end| above 1e-4: time / end in [0, 1];
// else 1 past 0, 0.5 at 0, 0 before (or NaN).
float DodgeWallProgress(float end, float time);
// 0x12c0000's probe config: no direction (the hero velocity), MaxRange, the extra range lerped from Initial to Final
// by the progress, no angle limit (-1), MaxAngleDeviation, MinSpeed, LookAheadTime, flags 0.
DodgeWallConfig AirDodgeWallProbe(float progress, const DodgeToWallRange& r);
// 0x12e3d70's: as AirDodgeWallProbe with JumpDodgeToWallData, the direction FromYawNegPitch(Atan2(hvel.x, hvel.z),
// min(max(-Atan2(vy, |hvel.xz|), -15 deg), 5 deg), |hvel.xz|) of the driver's +0x1b0 and +0x25c.
DodgeWallConfig JumpDodgeWallProbe(float progress, const Vec3& hvel, float vy, const DodgeToWallRange& r);

struct AirDodgeBatchCalls {
  virtual void Cache178Exit() = 0;       // 0x10b6c30([cache+0x178])
  virtual float TargetDelay() = 0;       // 0x107ddc0([cache+0x80]) +0x810
  virtual float TimeInState() = 0;       // 0x3673d70(drv)
  virtual void Cache178Start() = 0;      // 0x10b9400([cache+0x178], 4, -1.0)
  virtual void Motion() = 0;             // HeroStateJumpLocal_Motion 0x12f0380(drv, dt)
};
// 0x12bfe10's instance body: +0x198 cleared while +0x363; the early-exit flag's [cache+0x178] hold (with a target),
// Motion, then kAirDodgeAlign cleared (the alignment runs on the first motion only).
void AirDodgeBatchA(AirMotionDriver& d, AirDodgeTail& t, AirDodgeBatchCalls& c);

struct JumpDodgeBatchCalls {
  virtual void Motion() = 0;                       // HeroStateJumpLocal_Motion 0x12f0380(drv, dt)
  virtual uint64_t Cache178Lock() = 0;             // 0x10b7370([cache+0x178])
  virtual float ActorValue(uint32_t hash) = 0;     // 0x3256ed0(actor, hash, 0)
  virtual float Lock7e0(uint64_t lock) = 0;        // 0x10b7370's result +0x7e0
  virtual void Cache178Set(float t) = 0;           // 0x10b9400([cache+0x178], 3, t)
  virtual float AnimTime() = 0;                    // 0x28cc750([cache+0x50], 0)
  virtual uint64_t Entity(uint32_t handle) = 0;    // 0x28a8970(&handle), 0 when gone
  virtual void TargetFlag(uint64_t entity, bool on) = 0;  // its WAMTarget (0xb2173d0) +0x108 bit 8, when it has one
  virtual void Cache1a8Clear() = 0;                // 0xf26ea0([cache+0x1a8], 0x20000)
  virtual float TimeInState() = 0;                 // 0x3673d70(drv)
  virtual void Consume(uint32_t button) = 0;       // HeroButtonCache_Consume 0x1056b90([cache+0x68], b, 0, 0, 0)
  virtual void TmMinTime(float t) = 0;             // 0x113a470([drv+0x110], t)
};
// 0x12e3ab0: +0x198 cleared while +0x363, Motion; with a target the [cache+0x178] lock (once, +0x3de); +0x36a
// cleared from the clip time +0x268; +0x3b4 cleared; past animEnd the target's WAMTarget flag follows whether the time
// to the apex -vy / gravity is within +0x3c8..+0x3cc (+0x3dd); the dodge and jump presses of the request consumed in
// the first 0.25 s; TM +0x9c from min(0.4 (.data 0x99e7ab4), time in state).
void JumpDodgeBatchA(AirMotionDriver& d, uint8_t f360, uint8_t& f36a, float f268, JumpDodgeTail& t,
                     JumpDodgeBatchCalls& c);

}  // namespace msm2::state
