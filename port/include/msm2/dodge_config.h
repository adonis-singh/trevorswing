// HeroDodgeJump/Base/Air DDL defaults (1f1ec80/1f1ee30/1f1e1d0) and manager entry selector10862e0.
#pragma once
#include <array>
#include <string_view>

#include "msm2/assets.h"
#include "msm2/state_transition_jump.h"

namespace msm2::state {
// String allocation is a boundary; motion code consumes the length/hash at+8/+12.
struct DodgeConfigEnv {
  virtual ~DodgeConfigEnv() = default;
  virtual void* DefaultAllocator() = 0;  // 30a47d0
  virtual void ClearName(uint8_t* record, void* allocator) = 0;  // 30c9170
  virtual void SetName(uint8_t* record, std::string_view name, uint32_t hash, void* allocator) = 0;  // 30c9440
};
bool DodgeBaseDefaults(DodgeEntry& entry, DodgeConfigEnv& env);
bool DodgeJumpDefaults(DodgeJumpEntry& entry, DodgeConfigEnv& env);
bool DodgeAirDefaults(DodgeAirEntry& entry, DodgeConfigEnv& env);
uint32_t DodgeEntryOffset(int32_t type);  // offset within native HeroDodgeConfig; unknown types use578

struct DodgeConfig {
  // Native578..c78: default, perch, wall, over, target, neutral target, air target, neutral air target.
  std::array<DodgeJumpEntry, 8> jump;
  // Natived80/e58/f30: from air, counter strafe, counter away.
  std::array<DodgeAirEntry, 3> air;
  const DodgeEntry& entry(int32_t type) const;
  static uint32_t entryClass(int32_t type);
};
// Reads only the Jump/Air entries used by TransitionJump; other HeroDodgeConfig systems remain separate.
DodgeConfig LoadDodgeConfig(const assets::Archives& archives);
}  // namespace msm2::state
