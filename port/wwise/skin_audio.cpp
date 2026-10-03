#include "msm2/skin_audio.h"
#include "msm2/sound_source.h"
#include "msm2/assets.h"
#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace msm2::audio {
namespace {
void CopyName(std::array<char, 64>& out, const char* name) {
  // 30822a0 truncates to capacity-1 and writes only copied bytes plus terminator.
  const size_t count = name ? std::min(std::strlen(name), out.size() - 1) : 0;
  if (count) std::memcpy(out.data(), name, count);
  out[count] = 0;
}
}
std::vector<SkinParameterConfig> ReadSkinAudioParameters(std::span<const assets::ConfigNode> authored) {
  std::vector<SkinParameterConfig> out;
  out.reserve(authored.size());
  for (const auto& entry : authored) {
    SkinParameterConfig value;
    if (const auto* name = entry.find("ParamName")) {
      if (name->kind != assets::ConfigNode::Kind::String) throw std::runtime_error("skin RTPC name is not a string");
      value.name = name->text.c_str();
    }
    for (const auto& field : {std::pair{"OnAddValue", &value.onAdd}, std::pair{"OnRemoveValue", &value.onRemove}})
      if (const auto* number = entry.find(field.first)) {
        if (number->kind != assets::ConfigNode::Kind::Number) throw std::runtime_error("skin RTPC value is not a number");
        *field.second = number->f32();
      }
    out.push_back(value);
  }
  return out;
}
void ApplySkinAudio(SkinAudioState& state, const SkinAudioConfig* config, SkinAudioEnv& env) {
  if (!config) return;
  const uint32_t index = env.PartIndex(config->partType);
  if (index >= state.parts.size()) return;
  auto& part = state.parts[index];
  for (size_t i = 0; i < std::min(config->switches.size(), size_t(2)); ++i) {
    const auto& input = config->switches[i];
    auto& entry = part.switches[i];
    entry.group = NameHash(input.group);
    entry.value = NameHash(input.value);
    entry.groupName[0] = entry.valueName[0] = 0;
    if (!entry.group) continue;
    bool apply = true;
    for (uint32_t other : state.activeParts) {
      if (!apply) break;
      if (other == index || other >= state.parts.size()) continue;
      for (const auto& sw : state.parts[other].switches)
        if (sw.group == entry.group && index < other) { apply = false; break; }
    }
    if (!apply) continue;
    CopyName(entry.groupName, input.group);
    CopyName(entry.valueName, input.value);
    env.Switch(entry.group, entry.value, entry.groupName.data(), entry.valueName.data());
  }
  for (const auto& input : config->parameters)
    env.Parameter(NameHash(input.name), input.onAdd, input.name);
}
void RemoveSkinAudio(SkinAudioState& state, const SkinAudioConfig* config, SkinAudioEnv& env) {
  if (!config) return;
  const uint32_t index = env.PartIndex(config->partType);
  if (index >= state.parts.size()) return;
  const auto& part = state.parts[index];
  for (const auto& entry : part.switches) {
    if (!entry.group) continue;
    bool restored = false;
    if (!state.skipSwitchRestoration)
      for (uint32_t other : state.activeParts) {
        if (other == index || other >= state.parts.size()) continue;
        for (const auto& sw : state.parts[other].switches)
          if (sw.group == entry.group) {
            env.Switch(entry.group, sw.value, entry.groupName.data(), sw.valueName.data());
            restored = true;
            break;
          }
      }
    if (!restored) env.RemoveSwitch(entry.group, entry.groupName.data());
  }
  for (const auto& input : config->parameters)
    env.Parameter(NameHash(input.name), input.onRemove, input.name);
}
}  // namespace msm2::audio
