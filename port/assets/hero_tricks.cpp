#include "msm2/hero_tricks.h"

#include <stdexcept>
#include <string>

namespace msm2::abilities {
namespace {
// 0x307b620, called with seed0xedb88320: case-sensitive CRC32, no final xor; empty names return0.
uint32_t Name(const assets::ConfigNode* node) {
  if (!node) return 0;
  if (node->kind != assets::ConfigNode::Kind::String)
    throw std::runtime_error("HeroTrickConfig clip name is not a string");
  if (node->text.empty()) return 0;
  uint32_t hash = 0xedb88320;
  for (unsigned char c : node->text) {
    hash ^= c;
    for (unsigned bit = 0; bit != 8; ++bit) hash = (hash >> 1) ^ ((hash & 1) ? 0xedb88320 : 0);
  }
  return hash;
}

void Mode(TrickModeData& out, const assets::ConfigNode* node) {
  if (!node) return;  // Peter omits ReverseFallChain; DDL clip-name defaults are empty.
  out.intoPose = Name(node->find("TransitionIntoPose"));
  out.pose = Name(node->find("PoseName"));
  const auto* chain = node->find("ChainTricks");
  if (!chain) return;
  auto trick = [&](TrickModeData::Trick& t, const char* name) {
    t.name = Name(chain->find(name));
    t.loop = Name(chain->find(std::string(name) + "Loop"));
  };
  trick(out.up, "UpName");
  trick(out.down, "DownName");
  trick(out.left, "LeftName");
  trick(out.right, "RightName");
}
}  // namespace

HeroTrickConfig LoadHeroTrickConfig(const assets::Archives& archives, std::string_view hero) {
  if (hero != "peter" && hero != "miles") throw std::runtime_error("HeroTrickConfig: unknown hero");
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_trickconfig_" + std::string(hero) + ".config");
  if (config.type != "HeroTrickConfig") throw std::runtime_error("HeroTrickConfig: unexpected asset type");
  HeroTrickConfig out{};  // Only the numeric name hashes are read by the traversal port; DDL object headers aren't.
  Mode(out.up, config.content.find("UpChain"));
  Mode(out.down, config.content.find("DownChain"));
  Mode(out.left, config.content.find("LeftChain"));
  Mode(out.right, config.content.find("RightChain"));
  Mode(out.reverseFall, config.content.find("ReverseFallChain"));
  Mode(out.fastFall, config.content.find("FastFallChain"));
  return out;
}
}  // namespace msm2::abilities
