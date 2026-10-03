// msm2::LoadSuitCatalogue against the install in ~/Games/MSM2: counts and the first entry as decoded by
// assets/dump_configs.py (data/msm2/configs, docs/re/suits.md); every suit's loadout and every variant load as their
// config types; every suit's DisplayName has an English text; a SuitChoice survives a save and load.
#include <cstdio>
#include <cstdlib>

#include "msm2/localization.h"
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

  int looks = 0, blackWebs = 0;
  uint64_t audioHash = 0xcbf29ce484222325ull;
  auto audioWord = [&](const std::string& text) {
    for (unsigned char b : text) audioHash = (audioHash ^ b) * 0x100000001b3ull;
    audioHash *= 0x100000001b3ull;
  };
  size_t parts = 0, switches = 0, conduits = 0, rtpcs = 0;
  for (const Suit& x : suits) {
    std::vector<const SuitVariant*> picks{nullptr};
    for (const SuitVariant& v : x.variants) picks.push_back(&v);
    for (const SuitVariant* v : picks) {
      const SuitLook l = ResolveSuit(a, x, v);
      ++looks;
      audioWord(x.name); audioWord(v ? v->name : "-");
      Check(l.parts.size() >= 2 && l.parts[0].type == "kTypeBodyActor" && l.parts[0].model.ends_with(".actor"), "body part first");
      for (const SuitPart& p : l.parts) {
        Check(p.model.ends_with(p.type == "kTypeBodyActor" || p.type == "kTypeHeadActor" ? ".actor" : ".model"), "part model kind");
        Check(p.skinFlags == 0, "installed suit part native flags (independent config audit269 parts)");
        ++parts; audioWord(p.item);
        for (const auto& s : p.audio.switches) {
          ++switches; audioWord("switch"); audioWord(s.group); audioWord(s.value);
        }
        for (const auto& c : p.audio.conduits) { ++conduits; audioWord("conduit"); audioWord(c); }
        for (const auto& r : p.audio.rtpcs) {
          ++rtpcs; audioWord("rtpc"); audioWord(r.at("ParamName").text);
          Check(r.names == std::vector<std::string>{"ParamName"}, "authored RTPC has only its name, no invented value");
        }
      }
      if (v) Check(!l.materials.empty(), "variant overrides");
      blackWebs += !v && l.forceBlackWebs;
    }
  }
  std::printf("resolved %d looks, %d suits with black webs\n", looks, blackWebs);
  Check(looks == 90 + 174, "look count");
  // Independent assets/dump_configs.py output, parsed by suit-audio/reference.py across all264 looks.
  Check(parts == 794 && switches == 244 && conduits == 260 && rtpcs == 4, "authored suit audio counts");
  Check(audioHash == 0x0c38b6b7ba109b44ull, "ordered suit audio source digest");
  std::printf("suit audio %zu parts, %zu switches, %zu conduits, %zu RTPCs, hash %016llx\n",
              parts, switches, conduits, rtpcs, (unsigned long long)audioHash);

  const SuitLook adv = ResolveSuit(a, s, &s.variants[0]);
  Check(adv.parts.size() == 3 && adv.parts[0].model == "actors/HRM_BDY_firstHero/Hero_SpiderMan.actor" &&
            adv.parts[1].type == "kTypeHeadActor" && adv.parts[1].model == "actors/HMA_HED_base/HMA_HED_base.actor" &&
            adv.parts[2].type == "kTypeBareTorsoAndArms" &&
            adv.parts[2].model == "characters/hero/hero_spiderman_advanced/hero_spiderman_advanced.model",
        "advanced suit parts");
  Check(adv.materials.size() == 5 && adv.materials[0].slot == "hero_spiderman_advanced_blue_A" &&
            adv.materials[0].material == "characters/hero/hero_spiderman_advanced/materials/var1/hero_spiderman_advanced_bluea_var1.material",
        "advanced suit var1 overrides");
  const assets::Model torso = assets::LoadModel(a, adv.parts[2].model);
  Check(!torso.meshes.empty(), "advanced suit torso model loads");
  for (const Suit& x : suits)
    if (x.name == "SUIT_BLACK") {
      const SuitLook b = ResolveSuit(a, x, nullptr);
      Check(b.forceBlackWebs && b.forceTentacleTraversal && b.wingsuitLook == "spiderman_blacksuit", "black suit flags");
    }

  const Localization loc(a);
  for (const Suit& x : suits) Check(!loc.Text(x.displayName).empty(), "suit name text");
  std::printf("first suit shown as \"%s\"\n", loc.Text(s.displayName).c_str());
  Check(loc.Text(s.displayName) == "ADVANCED SUIT 2.0", "first suit name");

  const std::string path = "msm2_suits_test.choice";
  std::remove(path.c_str());
  SuitChoice c = LoadSuitChoice(path, suits);
  Check(c.hero == Hero::Peter && c.suit[0] == &suits[0] && c.suit[1]->hero == Hero::Miles && !c.variant[0] && !c.variant[1],
        "default choice");
  c.hero = Hero::Miles;
  c.variant[0] = &suits[0].variants[1];
  for (const Suit& x : suits)
    if (x.hero == Hero::Miles && !x.variants.empty()) c.suit[1] = &x, c.variant[1] = &x.variants.back();
  SaveSuitChoice(path, c);
  const SuitChoice back = LoadSuitChoice(path, suits);
  Check(back.hero == Hero::Miles && back.suit[0] == c.suit[0] && back.variant[0] == c.variant[0] && back.suit[1] == c.suit[1] &&
            back.variant[1] == c.variant[1],
        "choice round trip");
  std::remove(path.c_str());

  std::printf(failures ? "msm2_suits_test FAILED\n" : "msm2_suits_test PASS\n");
  return failures ? 1 : 0;
}
