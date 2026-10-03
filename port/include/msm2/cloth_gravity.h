// HeroClothGravityManager106c260: TM mode, actor axes and controller flags determine
// gravity sent to the body and both instances of each SkinManager part.
#pragma once
#include <optional>

#include "msm2/math.h"

namespace msm2::cloth {

struct HeroGravity {
  uint8_t flags = 0;  // component+50:bit0 actor axes,bit1 TM world-gravity mode
};
struct HeroGravityInput {
  bool actorPresent = true;
  Mat4 actor{};  // native model instance scaled matrix; no transform approximation
  float scaleY = 1, scaleZ = 1;  // instance+74/+78
  bool tmPresent = false;
  uint8_t tmFlags801 = 0;  //11387c0 reads bit1
  bool controllerPresent = false;
  uint32_t controllerFlags = 0;  // controller vf12 answers40000/10000
};
struct Gravity {
  Vec3 source;
  uint32_t joint;  //0 for world; b11bab9 for the native root-space default
  bool jointSpace;
};
void HeroGravityInit(HeroGravity& state);  //106bdf0 preserves upper flag bits
void HeroGravityAxes(HeroGravity& state, bool enabled);  //106c150/106c140 messages
// No command when TM world mode remains set: native update leaves existing gravity intact.
std::optional<Gravity> HeroGravityUpdate(HeroGravity& state, const HeroGravityInput& input);
Gravity HeroGravityModelsPlaced();  //106c160 resets body/part simulations to world{+0,-9.8,+0}

}  // namespace msm2::cloth
