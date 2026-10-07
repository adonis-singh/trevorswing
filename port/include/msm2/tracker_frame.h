// HeroTraversalTracker second frame update 0xf348e0(trk, dt), run after the hero state's motion and the HTM batch
// update. In order: effects 0xf36860 (speed lines, hand contrails, screen effect; host), the +0x3e8 fall mode
// timer, UpdateAudio 0xf33910 (its tracker fields and its sound events and values, FrameHost::AudioEvent /
// AudioUpdate; the host keeps the switch caches +0x404, +0x410, +0x411), timers 0xf35280, wall run time 0xf376e0, +0x1bc, +0x771 bit 0, charge jump 0xf34cb0 (host),
// +0x308, the wings mesh delay +0x30c (0xf33370), the +0x328 lock 0x2a and the camera-space stick +0x3a0.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/tracker.h"
#include "msm2/tracker_timers.h"

namespace msm2::tracker {

constexpr uint32_t kClassHeroStateAirDrag = 0xb2305a0;
constexpr uint32_t kClassHeroStateAirTrick2 = 0xb242f10;

class FrameHost {
 public:
  virtual ~FrameHost() = default;
  virtual void Effects(float dt) = 0;     // 0xf36860(trk, dt, 0)
  virtual void Charge(float dt) = 0;      // 0xf34cb0(trk, dt)
  virtual void WingsMesh(bool show) = 0;  // 0xf33370: the wings mesh parts of the hero's models
  // HeroStateBase component (0xb22dfc0) of the actor: the current state's ClassInfo (vf 0x48), 0 without it.
  virtual uint32_t StateClass() = 0;
  virtual bool StateFlag(uint32_t mask) = 0;  // 0x119e2a0(state, mask): its procFlags +0xf8; only with the state
  // HeroStateFallLocal component (0xb244fa0): false without it, else +0x3a0 and +0x3a8.
  virtual bool FallLocal(float* diveTime, bool* dive) = 0;
  virtual bool TmStateIsBeamEnter() = 0;       // 0x11377b0(HTM) IsA HeroStateBeamEnter 0xb237440, false without
  virtual bool JumpLocalDive() = 0;            // HeroStateJumpLocal component (0xb247140) vf19 0x12e9910
  virtual bool SwingStateIsWallRunIdle() = 0;  // [.data 0xb223c48] IsA HeroStateWallRunIdle 0xb25df00
  virtual Vec3 CameraZ() = 0;                  // [cache+0x108] vf 0x80 matrix, row 2
  // UpdateAudio's sends 0x2a3eea0(0xbb51c20, hash, the tracker's actor): HeroAudioFlowBreakEvent 0x945a6d89 (value:
  // PreviousFlow +0x138, the flow +0x408 before the break), HeroTraversingStart / StopEvent 0xd032e07 / 0xd9a1849,
  // HeroTraversingNonJumpStart / StopEvent 0xac90a9e2 / 0x4f8e83e8 (value 0).
  virtual void AudioEvent(uint32_t hash, float value) = 0;
  // Its values after the flow update (0xf33fbc..): the flow +0x408 (MomentumConfig AudioData RTCPNameFlow, global,
  // and the SwitchGroupName switch by its SwitchGroupItemList), the momentum +0x338 (RTCPNameMomentum, on the hero's
  // sound source) and the exertion (switch Exert_Swinging: 1 Normal, 2 Exerting, 3 Wingsuit).
  virtual void AudioUpdate(float flow, float momentum, uint32_t exertion) = 0;
};

struct FrameIn {
  float dt;
  bool cacheA0;              // [cache+0xa0] != null (timers)
  const uint8_t* tm;         // HTM: +0x760 stick, +0x7a8 velocity, +0x7d0 macro bits, +0x7d4, +0x802
  float mover6dc;            // MoverStandard +0x6dc
  const uint8_t* swingCfg;   // HeroSwingConfig 0x107dd00: +0xfa8 audio exertion block, +0x1008, +0x100c
  bool webSwingMode3;        // [cache+0x148] && its +0x48 == 3
  bool cache128;             // [cache+0x128] && its +0x68 != 0
};

void Frame(uint8_t* trk, FrameHost& h, TrackerHost& th, TimersHost& lock, const FrameIn& in);
// 0xf33320(trk, show, delay): the wings mesh is to follow `show` after `delay` s (+0x76e bit 1, +0x30c, counted down
// by Frame); a delay of 0 (or NaN) shows or hides it at once (0xf33370) and +0x30c = -1.
void WingsMeshRequest(uint8_t* trk, FrameHost& h, bool show, float delay);
void SetTimer308(uint8_t* trk, float t);  // 0xf33560(trk, t): +0x308 = t

}  // namespace msm2::tracker
