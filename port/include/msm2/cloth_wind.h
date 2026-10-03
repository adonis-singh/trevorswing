// The hero's wind on its cloth: Insomniac's HeroWindManager component (0x78 bytes, vtable 0x5431490), which each
// frame writes wind slot 0 of the hero's cloth (0x2be0690: every IgWindAction of the record) from the hero's motion
// through the air. IgWindAction's apply (vtable 0x5d4e318 slot 3, 0x2bd75e0) pushes each cloth particle along an
// enabled directional source by |normal . dir| * strength * speed * dir.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::cloth {

// One of the 8 wind sources of an IgWindAction (action +0x18 + 0x34 * slot), as 0x2be0690 copies it.
struct WindSource {
  Vec3 pos;        // +0x00
  Vec3 dir;        // +0x0c: unit
  float speed;     // +0x18
  float strength;  // +0x1c
  float radius;    // +0x20: the point kinds (1, 2) only
  float falloff;   // +0x24: the point kinds only
  uint32_t a, b;   // +0x28, +0x2c
  uint8_t kind;    // +0x30: 0 directional, 1 and 2 point
  uint8_t enabled; // +0x31
  uint8_t pad[2];
};
static_assert(sizeof(WindSource) == 0x34);

// HeroWindManager +0x50 .. +0x74. Its four messages set and clear the flag bits: start (|= 1, wakes the update),
// stop (&= ~1), normal on (|= 2), normal off (&= ~2); the message ids are hashed at load (.data 0xba85f40 .. 58).
struct HeroWind {
  Vec3 dir;           // +0x50: the wind direction, turned toward the motion's
  Vec3 rest;          // +0x5c: -Z row of the actor at init
  float angVel;       // +0x68: RotToward's angular velocity
  float targetSpeed;  // +0x6c
  float speed;        // +0x70
  uint8_t flags;      // +0x74: 1 wind from the mover's velocity, 2 direction from its surface normal, 4 snap
};

// 0x1162380 (the component's init): from the actor's unscaled world matrix (0x3967b0).
void HeroWindInit(HeroWind& w, const Mat4& world);
enum class WindEvent { Start, Stop, NormalOn, NormalOff };
//1162690/26a0/26b0/26c0: returns true only for Start's update-wake call29ba9f0(c,10).
bool HeroWindMessage(HeroWind& w, WindEvent event);

// What 0x11626d0 reads besides the component: the actor's unscaled world matrix (0x3967b0); the hero's mover
// (HeroPointerCache +0xf8), its GetVelocity 0x350f0e0(mover, out, 0) and its surface normal vf17 0x350f180; the
// strength, 10 or the suit's (cache +0xc8 component's +0x2128 handle, 0x14b4380: with +0x24dd bit 5 its +0x22d4).
struct HeroWindInput {
  Mat4 world;
  bool mover;
  Vec3 velocity, normal;
  float strength;
};

// 0x11626d0 (called by 0x11625c0 with dt times the component's time scale +0x18): steps w and returns the source it
// writes to slot 0 (radius and falloff are left as they were on the original's stack; the directional kind does not
// read them). *sleep: the update turns itself off (0x29ba130(component, 0x10)) and sets the snap flag.
WindSource HeroWindUpdate(HeroWind& w, const HeroWindInput& in, float dt, bool* sleep);

}  // namespace msm2::cloth
