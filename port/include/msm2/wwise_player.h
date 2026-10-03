// Playing MSM2's hero sounds from their soundbanks: an event's actions, and the sound hierarchy from each Play target
// down to sounds (switch containers by the current switch or state, random and sequence containers, layers) with the
// property sums Wwise applies (EventVoices: as wwiser renders them, generator/render), and the runtime Player; see
// docs/re/wwise.md.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "msm2/assets.h"
#include "msm2/wwise.h"
#include "msm2/wwise_bank.h"

namespace msm2::wwise {

// AkPropID, Wwise 2022.1 (wwiser AkPropID_128).
enum class Prop : uint8_t {
  Volume = 0x00,
  Pitch = 0x02,
  BusVolume = 0x05,
  MakeUpGain = 0x06,
  DelayTime = 0x0f,        // actions, ms
  TransitionTime = 0x10,   // actions, ms
  Probability = 0x11,      // play actions, %
  OutputBusVolume = 0x18,  // nodes, dB
  HdrBusThreshold = 0x1b,  // buses, dB
  HdrBusRatio = 0x1c,
  HdrBusReleaseTime = 0x1d,  // s
  HdrActiveRange = 0x21,     // nodes, dB
  Loop = 0x3a,               // 0 forever, else the play count
  InitialDelay = 0x3b,     // s
};

// AkRTPC_ParameterID, Wwise 2022.1 (wwiser AkRTPC_ParameterID_135): the parameters of states and RTPC curves.
enum class Param : uint16_t {
  Volume = 0x0,
  Pitch = 0x2,
  BusVolume = 0x5,
  MakeUpGain = 0x7,
  HdrBusThreshold = 0x22,
  HdrBusReleaseTime = 0x23,
  HdrBusRatio = 0x24,
  OutputBusVolume = 0x2b,
};

// The loaded banks' objects by id; the banks stay owned by the caller.
class Hierarchy {
 public:
  void Add(const Bank& bank);
  const Node* FindNode(uint32_t id) const;
  const Event& EventAt(uint32_t id) const;    // fatal when not loaded
  const Action& ActionAt(uint32_t id) const;  // fatal when not loaded
  const State& StateAt(uint32_t id) const;    // fatal when not loaded
  const Bus& BusAt(uint32_t id) const;        // fatal when not loaded
  const GameParameter& GameParameterAt(uint32_t id) const;  // fatal when not in a loaded bank (init)

 private:
  std::unordered_map<uint32_t, const Node*> nodes_;
  std::unordered_map<uint32_t, const Event*> events_;
  std::unordered_map<uint32_t, const Action*> actions_;
  std::unordered_map<uint32_t, const State*> states_;
  std::unordered_map<uint32_t, const Bus*> buses_;
  std::unordered_map<uint32_t, const GameParameter*> gameParameters_;
};

struct Gamesyncs {
  std::unordered_map<uint32_t, uint32_t> switches, states;  // group -> value
};

// A sound a Play action reaches: its source; the volume (dB) and pitch (cents), Volume + MakeUpGain and Pitch summed
// over the sound and all its parents, with the props of each one's current states; the delay (s), the action's
// DelayTime plus the InitialDelay of each node played from the target down; the sound's loop count (1 once, 0
// forever) and that of the nearest continuous container above it that loops. Randomized properties are at the mean
// of their range.
struct Voice {
  const Node* sound;
  float volume, pitch, delay;
  uint32_t loop, containerLoop;
};

// Every sound event `id` can play under `gs`, through its Play and PlayEvent actions: all children of random and
// sequence containers, all layers, the package of each switch container's value (its default switch when the group
// is not set). Targets not loaded play nothing.
std::vector<Voice> EventVoices(const Hierarchy& h, uint32_t event, const Gamesyncs& gs);

// Decoded media by id: the bank's copy (stream type 0) or the streamed asset 0xE000000000000000 | id (1 streamed,
// 2 prefetched, the bank holding only the start), each decoded once.
class Media {
 public:
  Media(const assets::Archives& archives, const Codebooks& books);
  void Add(const Bank& bank);
  const Pcm& Get(const Source& s);

 private:
  const assets::Archives& archives_;
  const Codebooks& books_;
  std::unordered_map<uint32_t, std::span<const uint8_t>> inBank_;
  std::unordered_map<uint32_t, Pcm> decoded_;
};

// MSM2's sound engine for the hero's calls: game objects with their switches, the global states, PostEvent's
// actions run after their DelayTime at the start of a 1024-frame audio frame (AkInitSettings' default), with the
// exe's random draws (msm2/wwise_random.h) for containers, action delays, play probability and seek positions, and
// a stereo 48 kHz mix of the playing sounds.
class Player {
 public:
  static constexpr uint32_t kRate = 48000, kFrame = 1024;

  Player(const Hierarchy& h, Media& media, uint64_t seed);
  ~Player();
  void SetSwitch(uint64_t obj, uint32_t group, uint32_t value);
  void SetState(uint32_t group, uint32_t value);
  // A game parameter's value on `obj` (0: global); a voice reads its object's value, else the global one, else the
  // default from init.
  void SetRtpc(uint64_t obj, uint32_t rtpc, float value);
  void PostEvent(uint64_t obj, uint32_t event);
  // Mixes the next audio frame (kFrame stereo frames, interleaved) into `out`: each sound resampled linearly by its
  // pitch, a mono one on both channels at -3 dB, after the frame's HDR window.
  void RenderFrame(std::span<float, 2 * kFrame> out);
  uint64_t frames() const { return now_; }
  // What was not ported and did nothing, with counts: sounds whose bus chain ends on a device other than the speakers
  // (the controller's haptics: every Seismix sound), sounds from a source plugin (SoundSeed Woosh 0x00780002, Sine
  // 0x00640002) or with more than 2 channels (no downmix), continuous containers ended by a child that rendered nothing,
  // power crossfades (played linear), game parameter actions, set/reset actions on a bus, transitions on a curve other
  // than linear (applied at once); per curve or game parameter once: RTPC curves on parameters other than volume,
  // makeup gain, pitch, output bus volume (nodes) and bus volume (buses), RTPC curves not on a game parameter, game
  // parameter ramping (applied at once) and built-in game parameters (their default used); per sound once: the HDR
  // envelope (the voice's level used) and loudness normalization.
  const std::map<std::string, uint32_t>& skipped() const;

 private:
  struct Impl;
  uint64_t now_ = 0;
  std::unique_ptr<Impl> impl_;
};

}  // namespace msm2::wwise
