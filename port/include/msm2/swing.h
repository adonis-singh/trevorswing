// Port of Hero::HeroStateSwingLocal motion (Spider-Man2.exe v1.131.0.0): UpdateMotion 0x133b2b0 and the
// physics it runs. Notes: docs/re/swing-physics.md. State layouts: msm2/swing_layout.h.
#pragma once
#include "msm2/math.h"
#include "msm2/swing_layout.h"

namespace msm2 {

// Queries and events the swing code sends to other game systems.
struct SwingWorld {
  // 0xf0baa0(&a, hit, 1, actor): floor point under a.
  virtual bool FloorPoint(const Vec3& a, Vec3* hit) = 0;
  // 0x145eda0(&p): ground height under p (-1e30 when there is none).
  virtual float GroundHeight(const Vec3& p) = 0;
  // 0x145d7f0(platforms, out, &p0, &v): velocity of the moving platform under p0.
  virtual Vec3 PlatformVelocity(const Vec3& p0, const Vec3& v) = 0;
  // 0x145e2e0(platforms, out, &p0, &disp): displacement relative to the moving platform under p0.
  virtual Vec3 PlatformDisplacement(const Vec3& p0, const Vec3& disp) = 0;
  // HeroCameraManager vf20 (+0xa0), read by Steering 0x1331c40.
  virtual float CameraTurn() = 0;
  // Message 0xb63ed3a3 posted by ContactDamp 0x13317e0 through 0x2a3eea0 (value passed twice as the two
  // float arguments; f138 written to the message at +0x138).
  virtual void Impact(float value, float f138) = 0;
};

struct SwingEnv {
  SwingWorld* world;
  TraversalTracker* trk;       // HeroPointerCache+0x250 (tuning is read through the driver's pointers)
  const HeroSwingConfig* cfg;  // 0x107dd00(player)
  const MoverStandard* mover;  // HeroPointerCache+0xf8
  SwingCameraHint* camhint;    // HeroCameraManager+0x14c
  SwingProcessor* proc;        // 0x119f3f0(driver)
  bool platforms;              // HeroPointerCache+0x2f8 != null
  double clock;                // actor clock 0x28a5340: (g_now - actor+0x98) * (double)actor+0x90 + actor+0xa0
};

// 0x3673d70 State_TimeInState: (float)(clock - driver+0xe0).
inline float TimeInState(const SwingDriver& d, const SwingEnv& e) { return (float)(e.clock - d.state_start); }

// 0x1334640 Physics(this, outDisp, dt): four sub-steps of the swing simulation; returns the displacement.
Vec3 Swing_Physics(SwingDriver& d, SwingEnv& e, float dt);

}  // namespace msm2
