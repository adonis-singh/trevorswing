// Every installed suit/variant's authored RTPCs bound with native39529c0 defaults (oracle checked separately).
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "msm2/skin_audio.h"
#include "msm2/suits.h"

int main() {
  using namespace msm2;
  assets::Archives archives(std::string(std::getenv("HOME")) + "/Games/MSM2");
  const auto suits = LoadSuitCatalogue(archives);
  size_t looks = 0, parts = 0, rtpcs = 0, bad = 0;
  for (const auto& suit : suits) {
    std::vector<const SuitVariant*> variants{nullptr};
    for (const auto& v : suit.variants) variants.push_back(&v);
    for (const auto* variant : variants) {
      const auto look = ResolveSuit(archives, suit, variant);
      ++looks;
      for (const auto& part : look.parts) {
        ++parts;
        const auto values = audio::ReadSkinAudioParameters(part.audio.rtpcs);
        bad += values.size() != part.audio.rtpcs.size();
        for (size_t i = 0; i < values.size(); ++i) {
          ++rtpcs;
          const auto& authored = part.audio.rtpcs[i];
          bad += authored.names != std::vector<std::string>{"ParamName"};
          bad += values[i].name != authored.at("ParamName").text.c_str();
          bad += std::bit_cast<uint32_t>(values[i].onAdd) != 0x3f800000u;
          bad += std::bit_cast<uint32_t>(values[i].onRemove) != 0u;
        }
      }
    }
  }
  // Counts independently audited by assets/dump_configs.py and suit-audio/reference.py.
  bad += looks != 264 || parts != 794 || rtpcs != 4;
  assets::ConfigNode authored;
  authored.kind = assets::ConfigNode::Kind::Object;
  authored.names = {"OnAddValue", "OnRemoveValue"};
  authored.items.resize(2);
  for (auto& item : authored.items) item.kind = assets::ConfigNode::Kind::Number;
  authored.items[0].number = -3.5; authored.items[1].number = 2.25;
  const auto explicitValues = audio::ReadSkinAudioParameters(std::span(&authored, 1));
  bad += explicitValues[0].name != nullptr || explicitValues[0].onAdd != -3.5f || explicitValues[0].onRemove != 2.25f;
  std::printf("skin-audio assets: %zu looks/%zu parts/%zu RTPCs/%zu failures\n", looks, parts, rtpcs, bad);
  return bad ? 1 : 0;
}
