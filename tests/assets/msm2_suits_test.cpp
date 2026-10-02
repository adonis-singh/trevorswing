// msm2::LoadSuitCatalogue against the install in ~/Games/MSM2: counts and the first entry as decoded by
// assets/dump_configs.py (data/msm2/configs, docs/re/suits.md); every suit's loadout and every variant load as their
// config types.
#include <cstdio>
#include <cstdlib>

#include "msm2/suits.h"

namespace {

int failures = 0;

void Check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}

}  // namespace

int main() {
  using namespace msm2;
  assets::Archives a(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const std::vector<Suit> suits = LoadSuitCatalogue(a);

  int peter = 0, miles = 0, peterVariants = 0, milesVariants = 0;
  for (const Suit& s : suits) {
    (s.hero == Hero::Peter ? peter : miles)++;
    (s.hero == Hero::Peter ? peterVariants : milesVariants) += int(s.variants.size());
    Check(assets::LoadConfig(a, s.loadout).type == "ItemLoadoutConfig", "loadout type");
    for (const SuitVariant& v : s.variants)
      Check(assets::LoadConfig(a, v.item).type == "VanityVariantItemConfig", "variant type");
  }
  std::printf("suits %zu (Peter %d, Miles %d), variants Peter %d, Miles %d\n", suits.size(), peter, miles, peterVariants,
              milesVariants);
  Check(suits.size() == 90 && peter == 45 && miles == 45, "suit counts");
  Check(peterVariants == 72 && milesVariants == 102, "variant counts");

  const Suit& s = suits.at(0);
  Check(s.name == "i30_Advanced_Suit" && s.displayName == "SUIT_ADVANCED_2_TITLE" && s.hero == Hero::Peter, "first suit");
  Check(s.item == "configs/inventory/inv_reward_loadout_i30_advanced_suit.config", "first suit item");
  Check(s.loadout == "configs/MasterItemLoadoutList/ItemLoadout_i30_Advanced_Suit.config", "first suit loadout");
  Check(s.variants.size() == 3 && s.variants[0].name == "i30_Advanced_Suit_Var1" && s.variants[1].name == "i30_Advanced_Suit_Var3",
        "first suit variants");

  std::printf(failures ? "msm2_suits_test FAILED\n" : "msm2_suits_test PASS\n");
  return failures ? 1 : 0;
}
