// SkinManager audio application0x3654250. Part/model/cloth lifecycle remains with the skin runtime.
#pragma once
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace msm2::assets { struct ConfigNode; }

namespace msm2::audio {
struct SkinSwitch {
  std::array<char, 64> groupName{}, valueName{};
  uint32_t group = 0, value = 0;
};
static_assert(sizeof(SkinSwitch) == 0x88);
struct SkinAudioPart { std::array<SkinSwitch, 2> switches; }; // native part+0x630, stride0x758
struct SkinSwitchConfig { const char* group; const char* value; };
// SkinItemRTPCListElement39529c0/39550d0 defaults; native fields+18/+1c.
struct SkinParameterConfig { const char* name = nullptr; float onAdd = 1, onRemove = 0; };
// Names borrow the authored ConfigNode strings and remain valid while those nodes are retained.
std::vector<SkinParameterConfig> ReadSkinAudioParameters(std::span<const assets::ConfigNode>);
struct SkinAudioConfig {
  uint32_t partType; // native config+0x8c, not the index in a loadout list
  std::span<const SkinSwitchConfig> switches;
  std::span<const SkinParameterConfig> parameters;
};
struct SkinAudioState {
  std::span<SkinAudioPart> parts;          // native manager+0x50/count+0x4c
  std::span<const uint32_t> activeParts;   // native manager+0x68/count+0x70
  bool skipSwitchRestoration = false;     // native manager+0xa9
};
struct SkinAudioEnv {
  // Native3655120 follows the installed skin-controller configuration to resolve the slot.
  virtual uint32_t PartIndex(uint32_t partType) = 0;
  // These boundaries perform native actor SoundSource lookup and dispatch; absent sources do nothing.
  virtual void Switch(uint32_t group, uint32_t value, const char* groupName, const char* valueName) = 0; //3654530
  virtual void RemoveSwitch(uint32_t group, const char* groupName) = 0; //2d38b30,value0/name"0",RemoveSwitchGroup
  virtual void Parameter(uint32_t hash, float value, const char* name) = 0; //36541c0, time0/curve0
};
void ApplySkinAudio(SkinAudioState&, const SkinAudioConfig*, SkinAudioEnv&);
void RemoveSkinAudio(SkinAudioState&, const SkinAudioConfig*, SkinAudioEnv&); //3658310
}  // namespace msm2::audio
