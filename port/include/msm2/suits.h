// MSM2's suit menu as the player's install defines it: configs/system/system_progression.config SuitList.Suits
// (docs/re/suits.md). Each entry's Item is a VanityLoadoutItemConfig whose ValidCharacters names the hero and whose
// DefaultLoadoutConfig lists the body, head and suit parts; its VariantGroup's Variants are the colour variants
// (VanityVariantItemConfig: material overrides by slot name).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "msm2/assets.h"

namespace msm2 {

enum class Hero : uint8_t { Peter, Miles };

struct SuitVariant {
  std::string name, item, icon;
};

struct Suit {
  Hero hero;
  std::string name, displayName, icon;  // displayName: localization key
  std::string item;                     // configs/inventory/inv_reward_loadout_*.config
  std::string loadout;                  // its DefaultLoadoutConfig
  std::vector<SuitVariant> variants;
};

std::vector<Suit> LoadSuitCatalogue(const assets::Archives& a);

}  // namespace msm2
