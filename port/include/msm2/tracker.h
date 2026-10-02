// HeroTraversalTracker ([cache+0x250]): fall mode 0xf329f0 / 0xf2fcd0, release blend 0xf33110, momentum
// reward 0xf37ca0 / boost 0xf37bf0, aero reward 0xf2d830, FallMomentum 0xf2d8d0, the swing carry 0xf30120 / 0xf32690
// and the stick assist setters 0xf33090 / 0xf330b0. The fall speed update 0xf34660 is in tracker_fall.h.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"

namespace msm2::tracker {

// Overlay of the tracker's 0x780 bytes (as TraversalTracker in swing_layout.h, which holds the swing parameters).
struct Tracker {
  uint8_t pad_0[0x50];
  uint32_t target;          // +0x50 target entity id: 0xf32bb0 sets it, 0xf2edb0 clears it, 0xf2fde0 resolves it
  ledge::Entry standLedge;  // +0x54 the hero's standing ledge, written only by SetLedge (the LedgePath states, StartFlying)
  double standTime;         // +0x98 game time (0xc10e6e0) of the last SetLedge
  uint8_t pad_a0[0x90];
  int32_t fallMode;      // +0x130 written only by SetFallMode (ctor 0xf2c980: -1), read by JumpState 0xf2fcd0
  int32_t fallArg;       // +0x134
  uint8_t fallFlip;      // +0x138
  uint8_t flip139;       // +0x139 inverts the next flip, cleared by SetFallMode
  uint8_t flip13a;       // +0x13a
  uint8_t pad_13b;
  int32_t pendingMode;   // +0x13c HeroSetFallModeEvent held for 0xf32640 (-1 none)
  int32_t pendingArg;    // +0x140
  uint8_t pendingFlip;   // +0x144
  uint8_t pending;       // +0x145 2 when an event is held
  uint8_t pad_146[0x1b6];
  float charge;          // +0x2fc the charged jump's build-up 0..1 (0xf34cb0)
  uint8_t pad_300[0x10];
  float assistDelay;     // +0x310 while above 1e-4 the frame update (0xf2f120) keeps assistTime
  float assistTime;      // +0x314 stick assist 0xf310d0(trk, 0) on while above 1e-4
  float assistTime2;     // +0x318 the same for 0xf310d0(trk, 1)
  uint8_t pad_31c[0x18];
  float fallMomentum;    // +0x334
  float momentum;        // +0x338
  float momentumMin;     // +0x33c
  float momentumWait;    // +0x340 the reward's FallMomentum runs while < 1e-4
  uint8_t pad_344[0x1c];
  float boostWait;       // +0x360 MomentumBoost's FallMomentum runs while < 1e-4
  uint8_t pad_364[0x34];
  float aero;            // +0x398 aero meter
  float aeroDelay;       // +0x39c
  uint8_t pad_3a0[0x1c];
  float blend3bc;        // +0x3bc
  uint8_t pad_3c0[8];
  float blendMin;        // +0x3c8
  float blendMax;        // +0x3cc
  uint8_t pad_3d0[0x18];
  float fall3e8;         // +0x3e8
  uint8_t pad_3ec[0x380];
  uint8_t flags76c;      // +0x76c bit 0x40: fall mode locked (only mode 3 passes); bit 0x80: keep the flip
  uint8_t pad_76d;
  uint8_t flags76e;      // +0x76e bit 0x40: release event sent
  uint8_t pad_76f;
  uint8_t flags770;      // +0x770 bit 0
  uint8_t pad_771[0xf];
};
static_assert(sizeof(Tracker) == 0x780 && offsetof(Tracker, target) == 0x50 &&
              offsetof(Tracker, standLedge) == 0x54 && offsetof(Tracker, standTime) == 0x98 &&
              offsetof(Tracker, fallMode) == 0x130 && offsetof(Tracker, charge) == 0x2fc &&
              offsetof(Tracker, assistDelay) == 0x310 && offsetof(Tracker, assistTime2) == 0x318 &&
              offsetof(Tracker, fallMomentum) == 0x334 && offsetof(Tracker, momentum) == 0x338 &&
              offsetof(Tracker, boostWait) == 0x360 && offsetof(Tracker, aero) == 0x398 &&
              offsetof(Tracker, blend3bc) == 0x3bc && offsetof(Tracker, blendMin) == 0x3c8 &&
              offsetof(Tracker, fall3e8) == 0x3e8 && offsetof(Tracker, flags76c) == 0x76c &&
              offsetof(Tracker, flags770) == 0x770 && offsetof(Tracker, pendingMode) == 0x13c &&
              offsetof(Tracker, pending) == 0x145);

// HeroSetFallModeEvent (vtable 0x23df0c0) fields read by its tracker handler.
struct SetFallModeEvent {
  bool suppressed;       // 0x32582c0(ev): the event's entity (+0x38 set, handle +0x3c) is missing or disabled
  int32_t mode;          // +0x138
  int32_t arg;           // +0x13c
  uint8_t flip;          // +0x140
  uint8_t deferred;      // +0x141 hold it for 0xf32640 instead of applying it
};

// HeroSwingConfig (0x107dd00) +0xc00..+0xcc3.
struct MomentumConfig {
  // FallMomentum's cap: with limit < capHigh + 1e-4, capLow..capHigh by the +8 bonus sum (0xf2fe00), else
  // capLowLong..capHighLong by the +0xc sum (0xf30000).
  float capLow;          // +0xc00
  float capLowLong;      // +0xc04
  float capHigh;         // +0xc08
  float capHighLong;     // +0xc0c
  uint8_t pad_c10[0x80];
  float rewardRate;      // +0xc90 FallMomentum rate from the reward
  float rewardLimit;     // +0xc94
  float rewardWait;      // +0xc98 +0x340 after a reward
  float rewardMin;       // +0xc9c
  float speedMin;        // +0xca0 horizontal entry speed (at least 0.5) for the turn penalties
  float turnSmall;       // +0xca4 degrees
  float turnSmallScale;  // +0xca8
  float turnSmallMax;    // +0xcac
  float turnSmallMin;    // +0xcb0
  float turnLarge;       // +0xcb4 degrees
  float turnLargeScale;  // +0xcb8
  float turnLargeMax;    // +0xcbc
  float turnLargeMin;    // +0xcc0
};
static_assert(sizeof(MomentumConfig) == 0xc4);

class TrackerHost {
 public:
  virtual ~TrackerHost() = default;
  // On a fall mode change, on [[trk+0x48]+0x50]: 0x28daca0(entity, 0xcf48f8a7, 1) when the entity exists, then
  // 0x28ce990(anim, 0xcf48f8a7, hash).
  virtual void FallModeTag(uint32_t hash) = 0;
  // [[trk+0x48]+0x60] vf10(0x1f, 2, 0.0f).
  virtual void ReleaseEvent() = 0;
  // Sum of the float at +off (8 or 0xc) over the hero's components of class .data 0xb6b7910.
  virtual float BonusSum(uint32_t off) = 0;
};

// 0xf2edb0(trk).
inline void ResetTarget(Tracker& t) { t.target = 0; }
// 0xf32d30(trk, &ref).
inline void SetLedge(Tracker& t, const ledge::Entry& ref, double now) {
  t.standLedge = ref;
  t.standTime = now;
}
inline int32_t JumpState(const Tracker& t) { return t.fallMode; }
// 0xf2fcb0 and 0xf2fcc0 read only the low byte.
inline uint8_t FallArg(const Tracker& t) { return static_cast<uint8_t>(t.fallArg); }
inline uint8_t FallFlip(const Tracker& t) { return t.fallFlip; }
// 0xf329f0(trk, mode, arg, flip).
void SetFallMode(Tracker& t, TrackerHost& h, int32_t mode, int32_t arg, bool flip);
// 0xf30d10(trk, ev), the tracker's HeroSetFallModeEvent handler (subscribed in the constructor 0xf2c980).
void OnSetFallModeEvent(Tracker& t, TrackerHost& h, const SetFallModeEvent& ev);
// 0xf32640(trk): applies a held event (swing processor 0x132d160 / 0x132daf0).
void ApplyPendingFallMode(Tracker& t, TrackerHost& h);
// 0xf33110(trk, a, b).
void SetReleaseBlend(Tracker& t, TrackerHost& h, float a, float b);
// 0xf2d8d0(trk, rate, limit, min).
void FallMomentum(Tracker& t, TrackerHost& h, const MomentumConfig& c, float rate, float limit, float min);
// 0xf37ca0(trk, &vin, &vel): turn penalties from the entry/exit headings, else FallMomentum when +0x340 < 1e-4.
void MomentumReward(Tracker& t, TrackerHost& h, const MomentumConfig& c, const Vec3& vin, const Vec3& vel);
// 0xf37bf0(trk, boost, cap, decay, retrigger): FallMomentum(boost, cap, decay) while +0x360 < 1e-4 or with a
// negative boost, then +0x360 = retrigger.
void MomentumBoost(Tracker& t, TrackerHost& h, const MomentumConfig& c, float boost, float cap, float decay,
                   float retrigger);
// 0xf2ed10(trk, scale, max, min, update): momentum -= min(max(momentum - 1, 0), momentum * scale), then
// momentum = min(momentum, max), momentumMin = min(momentumMin, min); with update the caller runs 0xf359b0(trk, 0)
// (tracker_update.h MomentumUpdate).
void MomentumPenalty(Tracker& t, float scale, float max, float min);
// 0xf30120(trk, &momentum, &fall, &rate, full): the momentum and fall momentum a state carries over, and the rate
// that scales them: capHighLong when full, else the +0xc bonus cap (0xf30000).
struct Carry {
  float momentum, fallMomentum, rate;
};
Carry SwingCarry(const Tracker& t, TrackerHost& h, const MomentumConfig& c, bool full);
// 0xf32690(trk): unless momentum >= fallMomentum, momentum = max(min(fallMomentum, +0xc cap), momentum) and
// momentumMin = max(momentumMin, fallMomentum > +8 cap ? minHigh : minLow). minLow, minHigh: HeroSwingConfig +0xf88,
// +0xf8c.
void MomentumFromFall(Tracker& t, TrackerHost& h, const MomentumConfig& c, float minLow, float minHigh);
// 0xf33090(trk, delay, time): assistDelay = delay, assistTime = assistTime2 = max(delay, time).
void SetStickAssist(Tracker& t, float delay, float time);
// 0xf310d0(trk, second): flags770 & 0x18, or (second ? assistTime2 : assistTime) above 1e-4 or NaN.
bool StickAssistOn(const Tracker& t, bool second);
// 0xf330b0(trk): SetStickAssist(max(0.5 time, 0.1), time) with time = HeroSwingConfig +0x1098 (nothing happens without
// the config).
void DefaultStickAssist(Tracker& t, float time);
// 0xf2d830(trk, add, max, delay): the aero meter +0x398 grows by at most add toward min(meterMax, max), +0x39c keeps
// the longest delay. meterMax: HeroSwingConfig (0x107dd00) +0x1028.
void AeroReward(Tracker& t, float meterMax, float add, float max, float delay);

}  // namespace msm2::tracker
