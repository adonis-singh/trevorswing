// Swing facing direction 0x1334140. Notes: docs/re/swing-physics.md.
#pragma once
#include "msm2/swing.h"

namespace msm2 {

// HeroCharacter (HeroPointerCache+0x50) as seen by the facing code.
struct SwingFacingWorld {
  // 0x28c8f30(hchar, out, &{dir, 100000, 0, 1e30, word 0x100, byte 1}) -> al: facing request; may rewrite *out.
  virtual uint8_t FaceRequest(Vec3* out, const Vec3& dir) = 0;
  // HeroCharacter+0x53c: character rotation.
  virtual Quat CharacterRotation() = 0;
};

// 0x1334140 Facing(this, out, dt, &flag): facing direction for the HeroStateSwingAction message; *flag is the
// facing request result (mode 1) or 1 (mode 2). Updates facing_off/facing_vel in modes 0 and 4.
Vec3 Swing_Facing(SwingDriver& d, SwingFacingWorld& w, float dt, uint8_t* flag);

}  // namespace msm2
