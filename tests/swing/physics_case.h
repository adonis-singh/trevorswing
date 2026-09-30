// One recorded call of HeroStateSwingLocal::Physics (0x1334640): its pre state, the results of the world
// queries it made (in call order), and its outputs. Spec: harness/hook/specs/testset/swing-physics.spec.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "recording.h"

namespace ts {

struct FloorPointResult {
  bool hit;
  std::array<float, 3> pos;
};

struct PhysicsCase {
  uint64_t frame = 0, seq = 0;
  float dt = 0;
  uint64_t drv_addr = 0;                         // game address of the driver
  std::vector<uint8_t> drv, actor, actorxf, cache, trk, swcfg0, swcfg1, mover;
  double now = 0;
  uint8_t swflag = 0;
  uint64_t plat = 0;                             // platform manager pointer (cache+0x2f8) in the game
  std::array<uint8_t, 16> camhint_pre{};
  // World queries in call order.
  std::vector<FloorPointResult> floorpoint;
  std::vector<std::array<float, 3>> groundheight_pos;
  std::vector<float> groundheight;
  std::vector<std::array<float, 3>> platvel, platdisp;
  std::vector<float> cam;
  // Outputs.
  std::vector<uint8_t> drv_post;
  std::array<float, 3> disp{};
  std::array<uint8_t, 16> camhint_post{};
  uint32_t trk76c_post = 0;
};

// All Physics calls of a recording that have complete pre and post records.
std::vector<PhysicsCase> physics_cases(const Recording& rec);

}  // namespace ts
