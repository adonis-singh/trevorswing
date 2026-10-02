// Hero::HeroTraversalCameraShaker (class 0xb1f6f00, component 0x88): each frame picks a traversal mode (fall
// dive, swing, wingsuit glide, slingshot plant, fast) and drives one looping camera shake (HeroCameraConfig
// +0x174) through its Amplitude and TimeRate, and the "Swing_Rumble" pad rumble. RE notes:
// docs/re/camera-shake.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/camera_shake.h"
#include "msm2/math.h"

namespace msm2::camerashake {

// Timed enum (0x3676910 sets it, 0x3676890 reads the time in the value). The shaker's Flags clock bits are 0
// (constructor 0xf81020), so its clock is the game clock 0x14c10e6e0.
struct TimedMode {
  int8_t Value;  // 0 none, 1 dive, 2 swing, 3 wingsuit glide, 4 slingshot plant, 5 fast; -1 before OnStart
  int8_t Prev;
  uint8_t Flags;  // bit 0 set once
  uint8_t Pad3;
  float Since;  // clock at the last set
};

// The component from +0x50.
struct Shaker {
  TimedMode Mode;  // 0x50
  uint8_t Pad58[4];
  uint32_t Handle;    // 0x5c shake instance (0: none)
  Vec3 Velocity;      // 0x60 hero velocity (pointer cache +0xf8 vf 0x80)
  float Speed;        // 0x6c pointer cache +0xf0 vf 0xd0(3, 1, 0)
  float Amount;       // 0x70 the mode's strength (0 in the dive and fast modes)
  float GlideAmount;  // 0x74 smoothed glide strength
  float RumbleSent;   // 0x78
  bool Dive;          // 0x7c set by 0xf81160 (fall dive start), cleared by 0xf81150 (fall OnExit)
  bool Swing;         // 0x7d state IsA HeroStateSwing 0xb24b740
  bool Glide;         // 0x7e HeroCharacter +0x7d0 bit 28
  bool Slingshot;     // 0x7f state IsA HeroStateSlingshotPlant 0xb2492b0
  bool Traversal;     // 0x80 tracker +0x76f bit 5 (set by the tracker frame after a swing, ground jump or glide)
  bool RumbleOn;      // 0x81
  bool RumbleDirty;   // 0x82
  bool Suppressed;    // 0x83 HeroCharacter +0x801 bit 1 (0x11387c0)
  bool HeroCamera;    // 0x84 0x105e290: the viewport's camera is one of HeroCameraManager's
  uint8_t Pad85[3];
};
static_assert(sizeof(Shaker) == 0x38 && offsetof(Shaker, Handle) == 0xc && offsetof(Shaker, Dive) == 0x2c &&
              offsetof(Shaker, HeroCamera) == 0x34);

// HeroCameraConfig (0x107dcb0) +0x198..+0x1ac: the dive's ramp over its time in the mode.
struct DiveShake {
  float RampStart, RampEnd;            // 0x198, 0x19c seconds
  float AmplitudeFrom, AmplitudeTo;    // 0x1a0, 0x1a4
  float TimeRateFrom, TimeRateTo;      // 0x1a8, 0x1ac
};

// What one update reads besides the component.
struct ShakerIn {
  float Now;  // game clock (f64 0x14c10e6e0 rounded to float)
  float Dt;   // batch dt * component +0x18
  bool Swing, Glide, Slingshot, Traversal, Suppressed, HeroCamera;
  Vec3 Velocity;
  float Speed;
  // Camera2 manager 0x149efee10 viewport 0: blend progress 0x2985020 and remaining time 0x2984fe0, read when
  // the hero camera is lost (Suppressed or !HeroCamera) outside mode 0.
  float BlendProgress, BlendRemaining;
  DiveShake Dive;
  // The actor's components (absent: that mode writes nothing / reads 0).
  bool HasSwing;       // HeroStateSwingLocal 0xb24b850
  Vec3 SwingVelocity;  // +0x598
  float SwingAngle;    // second output of 0x1339460 (degrees)
  bool HasGlide;       // HeroStateWingsuitGlideLocal 0xb2600d0
  Vec3 GlideVelocity;  // +0x530
  Vec3 GlideForward;   // +0x548
  float GlideF5f0;     // +0x5f0
  bool HasSlingshot;   // 0xb2493b0
  float SlingshotF164; // +0x164
  bool HasRumble;      // 0xc0db720
};

// The camera manager calls of an update, in order.
struct ShakerWorld {
  virtual ~ShakerWorld() = default;
  virtual Instance* Resolve(uint32_t handle) = 0;  // 0x2986730 (0 when stale)
  // HeroCameraManager vf 0xc0: the looping traversal shake (HeroCameraConfig +0x174, stopPrev 0), or the one-shot
  // "Dive To Swing" (+0x18c, stopPrev 1). Returns the handle.
  virtual uint32_t Spawn(bool diveToSwing) = 0;
  virtual void Release(uint32_t handle, float fadeout) = 0;  // 0x1062330
  virtual void StopFlagged() = 0;                            // 0x2987760: stops the manager's instances with Flags bit 0
};

struct ShakerOut {
  bool RumbleMessage;  // message 0x532948e2 sent with RumbleOn
  bool RumbleSet;      // 0x2d38870 "Swing_Rumble" set to RumbleSent
};

// 0xf80e00 (OnStart): mode 0, rumble dirty, the rest cleared.
void Start(Shaker& s, float now);
// 0xf80e50 (OnStop): releases the shake at once, stops the flagged shakes, mode 0.
void Stop(Shaker& s, float now, ShakerWorld& w);
// 0xf812e0: the mode select 0xf817c0, the mode's shake update, then the rumble events 0xf815f0.
ShakerOut Update(Shaker& s, const ShakerIn& in, ShakerWorld& w);

}  // namespace msm2::camerashake
