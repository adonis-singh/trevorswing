// Web wings: HeroStateWingsuitGlideLocal per-frame flight (update 0x143fbe0 and its steps). Layouts of MSM2
// v1.131.0.0. docs/re/abilities/web-wings.md. The driver and both configs are kept as raw bytes addressed by
// their offsets in the original (field names in web-wings.md), because the flight code touches several
// hundred scattered fields.
#pragma once
#include <cstdint>
#include <cstring>

#include "msm2/math.h"

namespace msm2::abilities {

// Image offsets of the perk ClassInfos the flight code looks up on the actor.
constexpr uint32_t kPerkWingsDiveBoost = 0xb6b9ef0;
constexpr uint32_t kPerkWingsDrag = 0xb6b9ff0;
constexpr uint32_t kPerkWingsLift = 0xb6ba1f0;
constexpr uint32_t kPerkWingsSteer = 0xb6ba2f0;

template <uint32_t N>
struct Bytes {
  alignas(8) uint8_t b[N];
  template <class T>
  T get(uint32_t o) const {
    T v;
    std::memcpy(&v, b + o, sizeof v);
    return v;
  }
  template <class T>
  void set(uint32_t o, const T& v) {
    std::memcpy(b + o, &v, sizeof v);
  }
  float f(uint32_t o) const { return get<float>(o); }
  sf s(uint32_t o) const { return sf(get<float>(o)); }
  Vec3 v(uint32_t o) const { return get<Vec3>(o); }
  uint8_t u8(uint32_t o) const { return b[o]; }
  void setf(uint32_t o, float x) { set(o, x); }
  void setf(uint32_t o, sf x) { set(o, x.v); }
  void setv(uint32_t o, const Vec3& x) { set(o, x); }
};

using WingsuitGlideLocal = Bytes<0x838>;  // driver; H = [+0x508], S = [+0x510]
static_assert(sizeof(WingsuitGlideLocal) == 0x838);
using HeroWingsuitConfig = Bytes<0x160>;  // H
using WingsuitSetupConfig = Bytes<0x2a0>;  // S
using WingsPerkData = Bytes<0x40>;         // 0x15a13e0(perk component): ramp +0x8/+0xc/+0x10/+0x14, values +0x18..

struct WingsEnv {
  // Actor_FindComponent on the perk's ClassInfo (image offset) is non-null.
  virtual bool HasPerk(uint32_t perk) = 0;
  // 0x15a13e0 / 0x15a23e0 on that component (only called when HasPerk).
  virtual const WingsPerkData& PerkData(uint32_t perk) = 0;
  virtual float TimeInState() = 0;  // 0x3673d70(driver), constant within a frame
};

// 0x143f7d0 after the config reload: aero drag scale +0x5c8 from the aero value
// [[[this+0x128]+0x250]+0x398] and the dive boost perk.
void WingsAeroDragScale(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float aero, WingsEnv& env);
// Sub-steps, h = dt/4.
void WingsDiveBoost(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h, WingsEnv& env);  // 0x143a690
void WingsDeployDrag(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float h);                 // 0x1439110
void WingsAero(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, const HeroWingsuitConfig& H, float h,
               WingsEnv& env);  // 0x14395e0

}  // namespace msm2::abilities
