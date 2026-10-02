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

}  // namespace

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
