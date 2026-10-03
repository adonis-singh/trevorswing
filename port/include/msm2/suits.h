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

// icon: the menu picture's .texture asset.
struct SuitVariant {
  std::string name, item, icon;
};

struct Suit {
  Hero hero;
  std::string name, displayName, icon;  // displayName: localization key, icon: .texture
  std::string item;                     // configs/inventory/inv_reward_loadout_*.config
  std::string loadout;                  // its DefaultLoadoutConfig
  std::vector<SuitVariant> variants;
};

std::vector<Suit> LoadSuitCatalogue(const assets::Archives& a);

// A suit as worn: the loadout's VanityItemConfig parts (PartType and its ModelList model: body and head are .actor,
// torso/arms and legs .model), material overrides by slot (the loadout's own VanityVariantItemConfig first, then the
// chosen variant's), and the parts' traversal flags.
struct SuitAudioSwitch {
  std::string group, value;
};
struct SuitAudio {
  std::vector<SuitAudioSwitch> switches;
  std::vector<std::string> conduits;
  std::vector<assets::ConfigNode> rtpcs;  // authored RTPCList entries, including absent/defaulted fields
};
struct SuitPart {
  std::string type, model;
  uint16_t skinFlags = 0;  // 3650ba0: SkinItemConfig+90..95 -> native part+754
  std::string item;  // source VanityItemConfig; audio lists retain this item's authored order
  SuitAudio audio;
};
struct MaterialOverride {
  std::string slot, material;
};
struct SuitLook {
  std::vector<SuitPart> parts;
  std::vector<MaterialOverride> materials;
  bool forceBlackWebs = false, forceTentacleTraversal = false;
  std::string wingsuitLook;
};

SuitLook ResolveSuit(const assets::Archives& a, const Suit& s, const SuitVariant* variant);

// The player's pick, kept between runs: the active hero and each hero's suit and variant (null: the suit's own
// colours), pointing into the catalogue. The file has a line "hero <Peter|Miles>" and per hero "<hero> <suit> <variant|->";
// with no file each hero wears his first suit.
struct SuitChoice {
  Hero hero = Hero::Peter;
  const Suit* suit[2] = {};
  const SuitVariant* variant[2] = {};
};

SuitChoice LoadSuitChoice(const std::string& path, const std::vector<Suit>& catalogue);
void SaveSuitChoice(const std::string& path, const SuitChoice& c);

}  // namespace msm2
