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
  // Updraft volumes (authored MSM2 content; Los Santos has none): 0x29bd7b0 resolves the handle at +0x5d0,
  // 0x1024da0 finds a volume around the position +0x7b4 (radius 1 + [updraft cfg 0x107e2a0]+0x54).
  virtual bool UpdraftHandleLive(uint32_t handle) = 0;
  virtual bool UpdraftVolumeAt(const Vec3& pos) = 0;
  virtual void ClearTrackerUpdraftBit() = 0;  // [[[this+0x128]+0x250]+0x771] &= ~8 when the tracker exists
  // Row 2 of HeroCameraManager_GetCurrentMatrix 0x1059030 on [this+0x118].
  virtual Vec3 CameraForward() = 0;
};

// 0x143f7d0 after the config reload: aero drag scale +0x5c8 from the aero value
// [[[this+0x128]+0x250]+0x398] and the dive boost perk.
void WingsAeroDragScale(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float aero, WingsEnv& env);
// Sub-steps, h = dt/4.
void WingsDiveBoost(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h, WingsEnv& env);  // 0x143a690
void WingsDeployDrag(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float h);                 // 0x1439110
void WingsAero(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, const HeroWingsuitConfig& H, float h,
               WingsEnv& env);  // 0x14395e0
// 0x143b1f0 without an updraft volume. Inside a volume (or leaving one, updraft state +0x5d8 != 0) it traps:
// the volume push is not ported.
void WingsUpdraft(WingsuitGlideLocal& d, WingsEnv& env);
// 0x1441c70: turn rate +0x560 from stick x (+0x7dc), yaw limits, barrel roll scale and, after 0.33 s without
// stick (+0x7f0), alignment with the camera (or, in an updraft, with the sub-step start velocity); rotates
// the velocity about +Y.
void WingsSteer(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h, WingsEnv& env);
// 0x143a9e0: pitch input +0x574 from stick y (+0x7e0), dive rate +0x56c / rise rate +0x570, rotation of the
// velocity about its side axis within the pitch limits, speed kept from the energy balance with gravity +0x578.
void WingsPitch(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float h);

// 0x143a340: after a mover contact (normal n), the velocity part along n shrinks by |v_n|*H+0xa0*dt and the
// rest by |v_n|*H+0xa4*dt (neither below 0).
void WingsImpact(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, float dt, bool contact, const Vec3& n);
void WingsStrafe(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt);        // 0x1442920
void WingsDiveMomentum(WingsuitGlideLocal& d, const WingsuitSetupConfig& s, float dt);  // 0x143f9c0

// What the frame update reaches outside the driver, and the steps that are not ported yet.
struct WingsFrameEnv : WingsEnv {
  // Camera leveling (0x105fce0, 0x1061950) and deploy shake 0x143dec0(this, 1), once 0.2 s after entry.
  virtual void DeployLeveling() = 0;
  virtual void CameraEffectTimerDone(float dt) = 0;  // 0x143f3b0 when +0x81c runs out
  virtual bool HighAltitude() = 0;                   // 0x34c9f50(0x34c8e20())
  virtual void TransitionTimerDone() = 0;            // 0x113a530([this+0x110]) when +0x780 runs out
  virtual uint32_t CreateGlideShake() = 0;  // HeroCameraManager vf 0xc0 'UpdateGlideShake' while +0x818 == 0
  virtual void GlideShake(uint32_t handle, float intensity) = 0;  // 0x2986730(handle) +0x270/+0x274
  // 0x2d38870 on the audio component 0xc0db720 (when the actor has one): 0x652cd104, 0xd28c9b42.
  virtual void AudioParams(float a, float b) = 0;
  // HeroCameraManager +0x14c = v, +0x158 = 1, then 0xf74520(+0xc98, &this+0x808).
  virtual void CameraHeading(const Vec3& v) = 0;
  // Mover [[this+0x128]+0xf8]: +0x1a8 contact flag, +0x16c contact normal (read by the impact step).
  virtual bool MoverContact(Vec3* normal) = 0;
  enum class Step {
    Collider,     // 0x146d3b0(this+0x140, dt)
    Input,        // 0x1440cd0
    UpdraftPush,  // 0x1442b80
    ViewBasis,    // 0x1442590
    Look,         // 0x14387d0
    Pose,         // 0x143ed00
    Anim,         // 0x143e620
    Wind,         // 0x143c3a0
    Slipstream,   // 0x14414f0
    SwingExit,    // 0x1441160
    Post1440a10,  // 0x1440a10
    Intensity     // 0x1440430
  };
  virtual void Run(Step step, WingsuitGlideLocal& d, float dt) = 0;
};

// 0x143fbe0 WingsuitGlideLocal::Update after the config reload (the caller passes H and S); aero as in
// WingsAeroDragScale.
void WingsUpdate(WingsuitGlideLocal& d, const HeroWingsuitConfig& H, const WingsuitSetupConfig& s, float aero,
                 float dt, WingsFrameEnv& env);

}  // namespace msm2::abilities
