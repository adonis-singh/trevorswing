// The hero character's move abilities and the HeroAbilityLock set-0 locks they leave (MSM2 v1.131.0.0).
// HeroCharacterManager's character apply 0x106a110 (at hero spawn; ToggleHeroMovesAction vf10 0x117d9b0's reset pin
// 0x518ca14f repeats it) turns HeroCharacterData +0x170 (CharacterOptions.Abilities.MoveAbilities) into a lock mask
// (0x1068b10) and applies it to [cache+0x60] (0x106b710). Notes: docs/re/ability-lock.md.
#pragma once
#include <cstdint>
#include <string_view>

#include "msm2/ability_lock.h"
#include "msm2/assets.h"

namespace msm2::abilitylock {

// HeroMoveAbilities (0x60 bytes, reflection 0x9ac0700) bytes +0x20..+0x5f: flag[o - 0x20] is the bool at +o
// (Run +0x20 .. UseFaceGadget +0x59; +0x5a.. are padding).
struct MoveAbilities {
  uint8_t flag[0x40];
};

// 0x1068b10(abilities, out): out (4 words) cleared, then each set move's lock indices.
void MovesMask(const MoveAbilities& m, uint32_t out[4]);
// 0x106b710(actor, mask) on the hero's lock, up to its locks (0x106b7b5..0x106b837): of the 59 lockable indices
// (.rdata 0x54299f0, built once into .data 0xb21ffb0), each one in mask is released in set 0 (0x33d0330 -> vf11) and
// each other one takes a set-0 counted lock (0x33d0010 -> vf10, time 0), both in index order.
void ApplyMoves(Lock& l, const uint32_t mask[4]);
// MoveAbilities of the hero's HeroCharacterData in configs/hero/hero_characterlistconfig.config: "peter" is the entry
// named "Spider-Man" (the entry 0x106a110 reads in dev/claude_locks_load), "miles" the one named "MilesMoralesHero".
// Fields the config omits are false, as the game loads them.
MoveAbilities LoadCharacterMoves(const assets::Archives& archives, std::string_view hero);

}  // namespace msm2::abilitylock
