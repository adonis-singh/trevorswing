// Playing MSM2's hero sounds from their soundbanks: an event's actions, and the sound hierarchy from each Play target
// down to sounds (switch containers by the current switch or state, random and sequence containers, layers) with the
// property sums Wwise applies. Semantics as wwiser renders them (generator/render); see docs/re/wwise.md.
#pragma once
#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "msm2/wwise_bank.h"

namespace msm2::wwise {

// AkPropID, Wwise 2022.1 (wwiser AkPropID_128).
enum class Prop : uint8_t {
  Volume = 0x00,
  Pitch = 0x02,
  MakeUpGain = 0x06,
  DelayTime = 0x0f,  // actions, ms
  Loop = 0x3a,       // 0 forever, else the play count
  InitialDelay = 0x3b,  // s
};

// AkRTPC_ParameterID, Wwise 2022.1 (wwiser AkRTPC_ParameterID_135): the parameters of states and RTPC curves.
enum class Param : uint16_t {
  Volume = 0x0,
  Pitch = 0x2,
  MakeUpGain = 0x7,
};

// The loaded banks' objects by id; the banks stay owned by the caller.
class Hierarchy {
 public:
  void Add(const Bank& bank);
  const Node* FindNode(uint32_t id) const;
  const Event& EventAt(uint32_t id) const;    // fatal when not loaded
  const Action& ActionAt(uint32_t id) const;  // fatal when not loaded
  const State& StateAt(uint32_t id) const;    // fatal when not loaded

 private:
  std::unordered_map<uint32_t, const Node*> nodes_;
  std::unordered_map<uint32_t, const Event*> events_;
  std::unordered_map<uint32_t, const Action*> actions_;
  std::unordered_map<uint32_t, const State*> states_;
};

struct Gamesyncs {
  std::unordered_map<uint32_t, uint32_t> switches, states;  // group -> value
};

// A sound a Play action reaches: its source plugin and media; the volume (dB) and pitch (cents), Volume + MakeUpGain
// and Pitch summed over the sound and all its parents, with the props of each one's current states; the delay (s),
// the action's DelayTime plus the InitialDelay of
// each node played from the target down; the sound's loop count (1 once, 0 forever) and that of the nearest random or
// sequence container above it that loops. Randomized properties are at the mean of their range.
struct Voice {
  uint32_t sound, plugin, media;
  float volume, pitch, delay;
  uint32_t loop, containerLoop;
};

// Every sound event `id` can play under `gs`, through its Play and PlayEvent actions: all children of random and
// sequence containers, all layers, the package of each switch container's value (its default switch when the group
// is not set). Targets not loaded play nothing.
std::vector<Voice> EventVoices(const Hierarchy& h, uint32_t event, const Gamesyncs& gs);

}  // namespace msm2::wwise
