#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>

#include "msm2/ranged_target_config.h"

namespace msm2::rt {
namespace {
using Node = assets::ConfigNode;
using namespace cfg;

uint32_t FlagBits(const Node& n, int enumIndex) {
  if (n.kind == Node::Kind::Number) return uint32_t(n.number);
  const EnumValue* table = enumIndex == 0 ? kActionNames : kBiasTypeNames;
  const size_t count = enumIndex == 0 ? std::size(kActionNames) : std::size(kBiasTypeNames);
  uint32_t bits = 0;
  const auto add = [&](const Node& item) {
    const auto it = std::find_if(table, table + count, [&](const EnumValue& e) { return item.text == e.name; });
    if (it == table + count) throw std::runtime_error("ranged target config: unknown flag " + item.text);
    bits |= it->value;
  };
  if (n.kind == Node::Kind::Array)
    for (const Node& item : n.items) add(item);
  else
    add(n);
  return bits;
}

struct Loader {
  SelectionConfig& out;
  void Fill(int type, uint8_t* base, const Node& node) {
    const StructDesc& s = kSelectionStructs[type];
    for (int i = s.first; i < s.last; ++i) {
      const FieldDesc& f = kSelectionFields[i];
      const Node* n = node.find(f.name);
      if (!n) continue;
      uint8_t* at = base + f.offset;
      switch (f.kind) {
        case kFloat: {
          const float v = float(n->number);
          std::memcpy(at, &v, 4);
          break;
        }
        case kBool: *at = n->number != 0; break;
        case kU32: {
          const uint32_t v = uint32_t(n->number);
          std::memcpy(at, &v, 4);
          break;
        }
        case kFlags: {
          const uint32_t v = FlagBits(*n, f.enumIndex);
          std::memcpy(at, &v, 4);
          break;
        }
        case kSkip: break;
        case kStruct: {
          const StructDesc& sub = kSelectionStructs[f.sub];
          if (f.count == 1) {
            Fill(f.sub, at, *n);
          } else if (f.count > 1) {
            for (size_t k = 0; k < n->items.size() && k < f.count; ++k) Fill(f.sub, at + k * sub.size, n->items[k]);
          } else {
            out.arrays.emplace_back(n->items.size() * sub.size);
            std::vector<uint8_t>& data = out.arrays.back();
            for (size_t k = 0; k < n->items.size(); ++k) {
              const std::vector<uint8_t> init = StructDefaults(f.sub);
              std::memcpy(data.data() + k * sub.size, init.data(), sub.size);
              Fill(f.sub, data.data() + k * sub.size, n->items[k]);
            }
            const uint64_t p = uint64_t(data.data());
            const uint32_t c = uint32_t(n->items.size());
            std::memcpy(at, &p, 8);
            std::memcpy(at + 8, &c, 4);
          }
        }
      }
    }
  }
};
}  // namespace

std::vector<uint8_t> StructDefaults(int type) {
  std::vector<uint8_t> image(kSelectionStructs[type].size, 0);
  for (const DefaultWord& w : kSelectionDefaults)
    if (w.type == type && w.offset + w.width <= image.size()) std::memcpy(image.data() + w.offset, &w.value, w.width);
  return image;
}

SelectionConfig LoadSelection(const assets::ConfigNode& userConfig) {
  SelectionConfig c;
  c.bytes = StructDefaults(0);
  const Node* selection = userConfig.find("TargetSelection");
  if (!selection) throw std::runtime_error("ranged target config: no TargetSelection");
  Loader{c}.Fill(0, c.bytes.data(), *selection);
  return c;
}

SelectionConfig LoadSelection(const assets::Archives& archives) {
  const auto config = assets::LoadConfig(archives, "configs/hero/hero_rangedtargetuserconfig.config");
  if (config.type != "HeroRangedTargetUserConfig") throw std::runtime_error("ranged target config: unexpected asset type");
  return LoadSelection(config.content);
}
}  // namespace msm2::rt
