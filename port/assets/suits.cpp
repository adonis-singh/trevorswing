#include "msm2/suits.h"

#include <algorithm>
#include <fstream>
#include <stdexcept>

namespace msm2 {

namespace {

Hero HeroOf(const assets::ConfigNode& item) {
  const std::string& c = item.at("ValidCharacters").items.at(0).text;
  if (c == "kSpiderManPeter") return Hero::Peter;
  if (c == "kSpiderManMiles") return Hero::Miles;
  throw std::runtime_error("suit for an unknown hero: " + c);
}

const char* HeroName(Hero h) { return h == Hero::Peter ? "Peter" : "Miles"; }

Hero HeroNamed(const std::string& name) {
  if (name == "Peter") return Hero::Peter;
  if (name == "Miles") return Hero::Miles;
  throw std::runtime_error("no hero " + name);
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

// The configs name the icon's .texture or its source .png, whose built asset is the same path with .texture.
std::string IconTexture(const assets::ConfigNode& icon) {
  std::string p = icon.at("AssetPath").text;
  if (p.ends_with(".texture")) return p;
  if (!p.ends_with(".png")) throw std::runtime_error("suit icon neither .png nor .texture: " + p);
  return p.replace(p.size() - 4, 4, ".texture");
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
      SuitPart part{c.at("PartType").text, models[0].at("Model").at("AssetPath").text};
      part.item = entry.at("Item").text;
      if (const auto* list = c.find("SwitchGroupList"))
        for (const auto& e : list->items) {
          const auto& group = e.at("SwitchGroup");
          part.audio.switches.push_back({group.at("SwitchGroupName").text, group.at("SwitchGroupValue").text});
        }
      if (const auto* list = c.find("ConduitOverrideList"))
        for (const auto& e : list->items)
          part.audio.conduits.push_back(e.at("ConduitOverride").at("Conduit").at("AssetPath").text);
      if (const auto* list = c.find("RTPCList")) part.audio.rtpcs = list->items;
      // SkinItemConfig3952180/3954be0 defaults these bools to0;3650ba0 sets the native part bits.
      const char* names[] = {"SkinToHead", "Flip", "Mirror", "ApplyOverridesToHead", "ApplyOverridesToBody", "UpdateChildJoints"};
      const uint16_t bits[] = {1, 2, 4, 8, 16, 0x4000};
      for (size_t i = 0; i < std::size(names); ++i)
        if (const assets::ConfigNode* f = c.find(names[i]); f && f->number != 0) part.skinFlags |= bits[i];
      look.parts.push_back(std::move(part));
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
    s.icon = IconTexture(e.at("Icon"));
    s.item = e.at("Item").text;
    const assets::Config item = assets::LoadConfig(a, s.item);
    s.hero = HeroOf(item.content);
    s.loadout = item.content.at("DefaultLoadoutConfig").at("AssetPath").text;
    if (const assets::ConfigNode* g = e.find("VariantGroup"))
      for (const assets::ConfigNode& v : g->at("Variants").items)
        s.variants.push_back({v.at("Name").text, v.at("Item").text, IconTexture(v.at("Icon"))});
    out.push_back(std::move(s));
  }
  return out;
}

SuitChoice LoadSuitChoice(const std::string& path, const std::vector<Suit>& catalogue) {
  SuitChoice c;
  for (const Suit& s : catalogue)
    if (!c.suit[int(s.hero)]) c.suit[int(s.hero)] = &s;
  std::ifstream f(path);
  if (!f) return c;
  std::string word, suit, variant;
  while (f >> word) {
    if (word == "hero") {
      f >> word;
      c.hero = HeroNamed(word);
      continue;
    }
    const Hero h = HeroNamed(word);
    f >> suit >> variant;
    const auto s = std::find_if(catalogue.begin(), catalogue.end(), [&](const Suit& x) { return x.name == suit && x.hero == h; });
    if (s == catalogue.end()) throw std::runtime_error(path + ": no suit " + suit + " for " + word);
    c.suit[int(h)] = &*s;
    c.variant[int(h)] = nullptr;
    if (variant == "-") continue;
    const auto v = std::find_if(s->variants.begin(), s->variants.end(), [&](const SuitVariant& x) { return x.name == variant; });
    if (v == s->variants.end()) throw std::runtime_error(path + ": no variant " + variant + " of " + suit);
    c.variant[int(h)] = &*v;
  }
  if (!f.eof()) throw std::runtime_error(path + ": unreadable");
  return c;
}

void SaveSuitChoice(const std::string& path, const SuitChoice& c) {
  std::ofstream f(path);
  f << "hero " << HeroName(c.hero) << '\n';
  for (int h = 0; h < 2; ++h)
    f << HeroName(Hero(h)) << ' ' << c.suit[h]->name << ' ' << (c.variant[h] ? c.variant[h]->name : "-") << '\n';
  if (!f) throw std::runtime_error("cannot write " + path);
}

}  // namespace msm2
