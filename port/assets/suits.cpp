#include "msm2/suits.h"

#include <stdexcept>

namespace msm2 {

namespace {

Hero HeroOf(const assets::ConfigNode& item) {
  const std::string& c = item.at("ValidCharacters").items.at(0).text;
  if (c == "kSpiderManPeter") return Hero::Peter;
  if (c == "kSpiderManMiles") return Hero::Miles;
  throw std::runtime_error("suit for an unknown hero: " + c);
}

void Override(std::vector<MaterialOverride>& out, const assets::ConfigNode& variant) {
  for (const assets::ConfigNode& o : variant.at("MaterialOverrides").items) {
    MaterialOverride m{o.at("MaterialMappingName").text, o.at("Material").at("AssetPath").text};
    bool replaced = false;
    for (MaterialOverride& e : out)
      if (e.slot == m.slot) e = m, replaced = true;
    if (!replaced) out.push_back(std::move(m));
  }
}

}  // namespace

SuitLook ResolveSuit(const assets::Archives& a, const Suit& s, const SuitVariant* variant) {
  SuitLook look;
  const assets::Config loadout = assets::LoadConfig(a, s.loadout);
  for (const assets::ConfigNode& list : loadout.content.at("Loadout").at("ItemLoadoutLists").items)
    for (const assets::ConfigNode& entry : list.at("Items").items) {
      const assets::Config item = assets::LoadConfig(a, entry.at("Item").text);
      const assets::ConfigNode& c = item.content;
      if (item.type == "VanityVariantItemConfig") {
        Override(look.materials, c);
        continue;
      }
      if (item.type != "VanityItemConfig") throw std::runtime_error("suit loadout item of type " + item.type);
      const std::vector<assets::ConfigNode>& models = c.at("ModelList").items;
      if (models.size() != 1) throw std::runtime_error("suit part with " + std::to_string(models.size()) + " models");
      look.parts.push_back({c.at("PartType").text, models[0].at("Model").at("AssetPath").text});
      if (const assets::ConfigNode* f = c.find("ForceBlackWebs")) look.forceBlackWebs |= f->number != 0;
      if (const assets::ConfigNode* f = c.find("ForceTentacleTraversal")) look.forceTentacleTraversal |= f->number != 0;
      if (const assets::ConfigNode* f = c.find("WingsuitLook")) look.wingsuitLook = f->text;
    }
  if (variant) Override(look.materials, assets::LoadConfig(a, variant->item).content);
  return look;
}

std::vector<Suit> LoadSuitCatalogue(const assets::Archives& a) {
  const assets::Config prog = assets::LoadConfig(a, "configs/system/system_progression.config");
  std::vector<Suit> out;
  for (const assets::ConfigNode& e : prog.content.at("SuitList").at("Suits").items) {
    Suit s;
    s.name = e.at("Name").text;
    s.displayName = e.at("DisplayName").text;
    s.icon = e.at("Icon").at("AssetPath").text;
    s.item = e.at("Item").text;
    const assets::Config item = assets::LoadConfig(a, s.item);
    s.hero = HeroOf(item.content);
    s.loadout = item.content.at("DefaultLoadoutConfig").at("AssetPath").text;
    if (const assets::ConfigNode* g = e.find("VariantGroup"))
      for (const assets::ConfigNode& v : g->at("Variants").items)
        s.variants.push_back({v.at("Name").text, v.at("Item").text, v.at("Icon").at("AssetPath").text});
    out.push_back(std::move(s));
  }
  return out;
}

}  // namespace msm2
