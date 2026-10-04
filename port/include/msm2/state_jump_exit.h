// HeroStateJumpLocal landing eligibility vf26 0x12e9dc0 and Fall eligibility vf27 0x12e9f30.
// vf27 excludes dives 0xb/0xc and air trick0x38; AirCheckTransitions calls vf29 (Fall) when it is true.
// The clip is the hero graph's layer-0 current instance ([cache+0x50]).
#pragma once
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_fall_proc.h"

namespace msm2::state {

// HeroStateJump vf15 0x12dc5e0, HeroStateJumpAction branch only. The caller resolves the real message type;
// HeroStateJumpAimAction uses a separate vf32. Retain the entry mover before any field/service callbacks.
struct JumpActionEnv {
  virtual bool ReadField(uint32_t hash, void* out, uint32_t size) = 0;  // 0x3093b20 + 0x35051c0; missing leaves out
  virtual void FacingRates(float scale, const Vec3& facing) = 0;      // processor vf41 (+0x148)
  virtual float StateDt() = 0;                                      // 0x29ba820, actual scaled actor dt
  virtual void Move(const Vec3& disp, const Vec3& facing, uint8_t turn, bool flag) = 0;  // 0x35145b0(entry mover)
};
void JumpAction(FallProc& p, JumpActionEnv& env);

// JumpLocal vf26 0x12e9dc0: clip/landing-animation gates followed by MoverStandard +0x6dc >= 0.
// surfaceNormalY is mover +0x604; processorFlags is HeroStateJump +0x474.
bool JumpVf26(const JumpLocal& d, const AirEntity* clip, uint8_t processorFlags,
              float surfaceNormalY, float contactTime);

struct JumpExitEnv {
  virtual float TimeInState() = 0;              // State_TimeInState 0x3673d70
  virtual const FallProc& Processor() = 0;      // 0x119f3f0(drv)
  virtual float ClipTime() = 0;                 // 0x28cc750([cache+0x50], 0)
  virtual float ClipDuration() = 0;             // 0x28cc330([cache+0x50], 0)
  virtual float ProcessorRate() = 0;            // processor vf +0xc0 (HeroStateJump vf24 0x12dcd80)
  virtual bool ClipEndsWithin(float t) = 0;     // 0x28cb900([cache+0x50], t, 0)
  virtual const HeroObj50& Hero50() = 0;        // [cache+0x50]
  virtual float MoverVy() = 0;                  // [cache+0xf8] +0x6dc
};

bool JumpVf27(JumpLocal& d, JumpExitEnv& env);

// HeroStateJumpLocal vf29 0x12ea620: TransitionFall with a request from the driver; the clip entity's id goes to
// request +0x10, and also to +0x00 (the fall clip) while +0x36b is set. Driver vf30 0x1221530, called before the
// transition, is empty for every Jump-family driver.
struct JumpFallEnv {
  virtual Vec3 Velocity() = 0;                                   // driver vf50 0x12ed3b0 (mover velocity)
  virtual uint32_t ClipEntityId() = 0;                           // layer-0 entity +0x00, 0 without one
  virtual bool Fall(const Vec3& vel, const FallRequest& r) = 0;  // HTM +0xb0 TransitionFall(&vel, 1, &r)
};
bool JumpVf29(const JumpLocal& d, JumpFallEnv& env);

// HeroStateJump vf24 0x12dcd80, the processor's clip rate: 0.5 with the landing anim (+0x474 bit 6), else 0.8.
float JumpProcessorRate(const FallProc& p);

// The layer-0 clip queries on the hero graph: entity time +0x400 * +0x3f4, duration +0x400, and 0x28cb900: false
// for an entity with +4 bit 2, else rate +0x404 (1 without an entity) * t >= duration - time.
struct ClipClock {
  bool present;
  uint32_t flags;    // +0x04
  float phase;       // +0x3f4
  float duration;    // +0x400
  float rate;        // +0x404
};
float ClipTime(const ClipClock& c);
float ClipDuration(const ClipClock& c);
bool ClipEndsWithin(const ClipClock& c, float t);

// HeroStateJump vf30 0x12dd030 (batch A 0x12df410), the layer-0 clip rate of a Jump processor: rising, the clip
// time left to +0x3c0 over the time to the apex (vy / +0x3b8, at least +0x3bc - time in state when +0x3bc >= 0);
// falling with the landing anim (+0x474 bit 6), the clip left over the time to land; falling without it, the clip
// left to +0x3c0 over +0x3bc - time in state. Each clamped by the processor's rate virtuals, else 1. HeroStateFall
// replaces it with FallVf30.
struct JumpRateEnv {
  virtual const ClipClock& Clip() = 0;  // layer-0 current instance (Handle_Get [cache+0x50]+0x70, 0x28b6720)
  virtual float LayerTime() = 0;        // 0x28cc750([cache+0x50], 0)
  virtual float LayerDuration() = 0;    // 0x28cc330([cache+0x50], 0)
  virtual float LayerRate() = 0;        // 0x28cc700([cache+0x50], 0)
  virtual float TimeInState() = 0;      // State_TimeInState 0x3673d70
  virtual float TimeToLand() = 0;       // processor vf +0xe0 (HeroStateJump vf28 0x12dce10, JumpVf28)
  virtual float LandMinRate() = 0;      // vf +0xc0 (vf24 0x12dcd80, JumpProcessorRate)
  virtual float LandMaxRate() = 0;      // vf +0xc8 (vf25 0x12dcdc0: 5)
  virtual float MinRate() = 0;          // vf +0xb0 (vf22 0x12dcd60: 0.5)
  virtual float MaxRate() = 0;          // vf +0xb8 (vf23 0x12dcd70: 1.2)
  virtual void SetRate(float r) = 0;    // 0x28ce590([cache+0x50], r, 0), the tail call
};
void JumpVf30(const FallProc& p, JumpRateEnv& env);

// HeroStateJump vf41 0x12de4a0 (Jump, SwingJump, Dismount, OverLedge, AirTrick2, Fall), which the motion message
// handler vf15 0x12dc5e0 calls before MoverStandard_Move: the hero mover's facing spring (MoverStandard +0x5c8,
// Mover_SetF5c8 0x3514e50). (-1.2, -33, 5 pi / 2) after a swing jump (+0x43c 0x11, or 0xb with +0x440 0x11), else
// (-1.18, -18, 10 pi / 3).
Vec3 JumpFacingRates(const FallProc& p);
// HeroStateFall vf41 0x12d2510(p, facing, x), x the message's 0x71e819a6 (1 without it; HeroStateFall vf15 0x12d1840
// ends in vf15 0x12dc5e0): while diving (+0x4d6) k = max(x, 0.1), (-0.35 k, -40 k, 1.2217 k), else JumpFacingRates.
Vec3 FallFacingRates(const FallProc& p, float x);
// HeroStateMeleeAir vf41 0x1243c00: (-10, -50, 1440).
Vec3 MeleeAirFacingRates();

}  // namespace msm2::state
