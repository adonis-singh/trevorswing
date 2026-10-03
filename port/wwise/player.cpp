#include "msm2/wwise_player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <numbers>
#include <set>
#include <tuple>

#include "msm2/wwise_curve.h"
#include "msm2/wwise_random.h"

namespace msm2::wwise {

namespace {

// init's audio device "System" (plugin 0x00AE0007), the speakers; the others are Wwise Motion 1156359885 (the
// controller's haptics, where every Seismix sound goes), Controller Speaker 1334442663 and No Output 2317455096.
constexpr uint32_t kSystemDevice = 3859886410;

[[noreturn]] void Fail(const char* what, uint64_t id) {
  std::fprintf(stderr, "msm2 wwise player: %s %llu\n", what, static_cast<unsigned long long>(id));
  std::abort();
}

float F(uint32_t raw) {
  float f;
  std::memcpy(&f, &raw, 4);
  return f;
}

// A float property plus the mean of its randomizer range.
float PropF(const Props& p, Prop id) {
  float v = 0;
  for (const auto& [k, raw] : p.values)
    if (k == uint8_t(id)) v = F(raw);
  for (const auto& r : p.ranges)
    if (r.id == uint8_t(id)) v += (F(r.min) + F(r.max)) / 2;
  return v;
}

// An integer property plus the mean of its randomizer range; `none` when neither is set.
int32_t PropI(const Props& p, Prop id, int32_t none) {
  bool set = false;
  int32_t v = 0;
  for (const auto& [k, raw] : p.values)
    if (k == uint8_t(id)) set = true, v = int32_t(raw);
  for (const auto& r : p.ranges)
    if (r.id == uint8_t(id)) set = true, v += (int32_t(r.min) + int32_t(r.max)) / 2;
  return set ? v : none;
}

const uint32_t* Value(const Props& p, Prop id) {
  for (const auto& [k, raw] : p.values)
    if (k == uint8_t(id)) return &raw;
  return nullptr;
}

const Props::Range* RangeOf(const Props& p, Prop id) {
  for (const auto& r : p.ranges)
    if (r.id == uint8_t(id)) return &r;
  return nullptr;
}

// The sum of `params` in the current state of each of `groups`.
float StateSum(const Hierarchy& h, const std::vector<StateGroup>& groups,
               const std::unordered_map<uint32_t, uint32_t>& states, std::initializer_list<Param> params) {
  float sum = 0;
  for (const StateGroup& g : groups) {
    const auto cur = states.find(g.group);
    if (cur == states.end()) continue;
    for (const auto& [state, object] : g.states) {
      if (state != cur->second) continue;
      for (const auto& [param, value] : h.StateAt(object).props)
        if (std::find(params.begin(), params.end(), Param(param)) != params.end()) sum += value;
    }
  }
  return sum;
}

// The children a random/sequence container plays now, `delay` s after the post; nullptr means every playlist child.
using Pick = std::function<void(const Node&, float delay, std::vector<uint32_t>&)>;

struct Walk {
  const Hierarchy& h;
  const Gamesyncs& gs;
  const Pick* pick;
  std::vector<Voice>& out;

  // Volume + MakeUpGain and Pitch over the node and its parents, their own and their current states'.
  void Inherited(const Node& sound, float& volume, float& pitch) const {
    volume = pitch = 0;
    for (const Node* n = &sound; n; n = h.FindNode(n->base.parent)) {
      volume += PropF(n->base.props, Prop::Volume) + PropF(n->base.props, Prop::MakeUpGain) +
                StateSum(h, n->base.stateGroups, gs.states, {Param::Volume, Param::MakeUpGain});
      pitch += PropF(n->base.props, Prop::Pitch) + StateSum(h, n->base.stateGroups, gs.states, {Param::Pitch});
    }
  }

  void Play(uint32_t id, float delay, uint32_t containerLoop) {
    const Node* n = h.FindNode(id);
    // Wwise plays nothing for a node whose bank is not loaded.
    if (!n) return;
    delay += PropF(n->base.props, Prop::InitialDelay);
    switch (n->type) {
      case Hirc::Sound: {
        Voice v{n, 0, 0, delay, uint32_t(PropI(n->base.props, Prop::Loop, 1)), containerLoop};
        Inherited(*n, v.volume, v.pitch);
        out.push_back(v);
        return;
      }
      case Hirc::RanSeq: {
        // The loop count applies to continuous containers only (bit 3), a step container plays one child per post.
        const bool loops = n->ranSeq.bits & 8 && n->ranSeq.loop != 1;
        std::vector<uint32_t> children;
        if (pick) {
          (*pick)(*n, delay, children);
        } else {
          for (const auto& [child, weight] : n->ranSeq.playlist) children.push_back(child);
        }
        for (const uint32_t child : children) Play(child, delay, loops ? n->ranSeq.loop : containerLoop);
        return;
      }
      case Hirc::Layer:
        for (const uint32_t child : n->children) Play(child, delay, containerLoop);
        return;
      case Hirc::Switch: {
        const auto& set = n->sw.groupType ? gs.states : gs.switches;
        const auto it = set.find(n->sw.group);
        const uint32_t value = it == set.end() ? n->sw.defaultSwitch : it->second;
        for (const auto& p : n->sw.packages)
          if (p.switchId == value)
            for (const uint32_t child : p.nodes) Play(child, delay, containerLoop);
        return;
      }
      default:
        Fail("play target of another type", id);
    }
  }

  void Post(uint32_t event, float delay) {
    for (const uint32_t id : h.EventAt(event).actions) {
      const Action& a = h.ActionAt(id);
      const float d = delay + float(PropI(a.props, Prop::DelayTime, 0)) / 1000;
      if (a.type == 0x0403) Play(a.target, d, 1);
      if (a.type == 0x2103) Post(a.target, d);
    }
  }
};

}  // namespace

void Hierarchy::Add(const Bank& bank) {
  for (const auto& [id, n] : bank.nodes) nodes_[id] = &n;
  for (const auto& [id, e] : bank.events) events_[id] = &e;
  for (const auto& [id, a] : bank.actions) actions_[id] = &a;
  for (const auto& [id, s] : bank.states) states_[id] = &s;
  for (const auto& [id, b] : bank.buses) buses_[id] = &b;
  for (const auto& [id, g] : bank.gameParameters) gameParameters_[id] = &g;
}

const Bus& Hierarchy::BusAt(uint32_t id) const {
  const auto it = buses_.find(id);
  if (it == buses_.end()) Fail("bus not loaded", id);
  return *it->second;
}

const GameParameter& Hierarchy::GameParameterAt(uint32_t id) const {
  const auto it = gameParameters_.find(id);
  if (it == gameParameters_.end()) Fail("game parameter not loaded", id);
  return *it->second;
}

const Node* Hierarchy::FindNode(uint32_t id) const {
  const auto it = nodes_.find(id);
  return it == nodes_.end() ? nullptr : it->second;
}

const Event& Hierarchy::EventAt(uint32_t id) const {
  const auto it = events_.find(id);
  if (it == events_.end()) Fail("event not loaded", id);
  return *it->second;
}

const Action& Hierarchy::ActionAt(uint32_t id) const {
  const auto it = actions_.find(id);
  if (it == actions_.end()) Fail("action not loaded", id);
  return *it->second;
}

const State& Hierarchy::StateAt(uint32_t id) const {
  const auto it = states_.find(id);
  if (it == states_.end()) Fail("state not loaded", id);
  return *it->second;
}

std::vector<Voice> EventVoices(const Hierarchy& h, uint32_t event, const Gamesyncs& gs) {
  std::vector<Voice> out;
  Walk{h, gs, nullptr, out}.Post(event, 0);
  return out;
}

Media::Media(const assets::Archives& archives, const Codebooks& books) : archives_(archives), books_(books) {}

void Media::Add(const Bank& bank) {
  for (const auto& [id, bytes] : bank.media) inBank_[id] = bytes;
}

const Pcm& Media::Get(const Source& s) {
  if (const auto it = decoded_.find(s.media); it != decoded_.end()) return it->second;
  if (s.stream == 0) {
    const auto it = inBank_.find(s.media);
    if (it == inBank_.end()) Fail("media not in a loaded bank", s.media);
    return decoded_.emplace(s.media, DecodeWem(it->second, books_)).first->second;
  }
  const std::vector<uint8_t> asset = archives_.Extract(0xE000000000000000ull | s.media);
  const auto riff = std::search(asset.begin(), asset.end(), std::begin("RIFF"), std::end("RIFF") - 1);
  if (riff == asset.end()) Fail("streamed media without RIFF", s.media);
  return decoded_.emplace(s.media, DecodeWem({&*riff, size_t(asset.end() - riff)}, books_)).first->second;
}

struct Player::Impl {
  struct Pending {
    uint64_t at, obj;
    const Action* action;
  };
  struct Playing {
    uint64_t obj, start;  // start: output frame
    const Node* sound;
    const Pcm* pcm;
    double pos, rate;     // rate: the source's rate over the output's
    float volume, pitch;  // dB, cents, before the set/reset modifiers
    uint32_t loops;       // plays left, 0 forever
    uint64_t fadeIn;      // output frames of the play action's linear fade-in
    uint64_t chain;       // the continuous container chain that started it (0 none) and its child number
    uint32_t child;
    uint64_t fadeOutAt, fadeOut;  // a crossfade's linear fade-out: start frame, frames (0 none)
    const Bus* hdr;               // this frame's HDR bus (none before the voice starts), its compressed level (dB)
    float hdrTop, hdrGain;        // and the HDR gain (linear)
    uint32_t envelopeCursor = 0;  // source +0x50 / +0x88, cached akd segment
  };
  // An HDR bus (CAkHdrBus, 0x1e0 bytes: set up by 0x4dd3000, updated by 0x4dd3f90): the frame's loudest voice
  // level (+0x1c8), the window top after release (+0x1cc) and plus the bus's level (+0x1d0), in dB.
  struct Hdr {
    float peak = -4096, top = -4096, window = -4096;
    float threshold, ratioCoef, releaseCoef;
  };
  // A continuous container playing on an object: its own CAkRandomInfo and loop state (the continuous pick
  // 0x4de3730), the transition mode and time (0x4de5470, 0x4de54b0), and its current child's start and end frames.
  struct Chain {
    uint64_t id, obj;
    const Node* cntr;
    RandomInfo info;
    LoopState loop;
    float transitionMs;
    uint32_t child;
    uint64_t start, end;
  };
  // A set/reset volume or pitch action's value on a node, for one object (0: all), ramping linearly from `from`.
  struct Modifier {
    float from, to;
    uint64_t start, frames;
    float At(uint64_t now) const {
      return now >= start + frames ? to : from + (to - from) * float(now - start) / float(frames);
    }
  };

  Impl(const Hierarchy& h, Media& media, uint64_t seed) : h(h), media(media), rng{seed} {}

  const Hierarchy& h;
  Media& media;
  AkRandom rng;
  std::unordered_map<uint64_t, std::unordered_map<uint32_t, uint32_t>> switches;
  std::unordered_map<uint32_t, uint32_t> states;
  std::unordered_map<uint32_t, RanSeqCntr> cntrs;
  std::map<std::pair<uint64_t, uint32_t>, RandomInfo> randoms;     // object (0 for a global container), container
  std::map<std::pair<uint64_t, uint32_t>, SequenceInfo> sequences;
  std::vector<Pending> pending;
  std::vector<Playing> playing;
  std::map<std::tuple<uint64_t, uint32_t, Prop>, Modifier> modifiers;  // object, node, Volume or Pitch
  std::vector<Chain> chains;
  uint64_t chainIds = 0;
  std::unordered_map<uint64_t, std::unordered_map<uint32_t, float>> rtpcs;  // object (0 global) -> game parameter
  std::map<const RtpcCurve*, CurveTable> tables;
  std::map<const Bus*, Hdr> hdrs;
  std::map<std::string, uint32_t> skipped;
  std::set<std::pair<const void*, std::string>> noted;

  // Counts `kind` in skipped once per curve or game parameter.
  void Note(const void* what, const std::string& kind) {
    if (noted.insert({what, kind}).second) ++skipped[kind];
  }

  // A game parameter's value for `obj`: the object's, else the global one, else its default.
  float GameParameterValue(uint64_t obj, uint32_t id) {
    for (const uint64_t o : {obj, uint64_t(0)})
      if (const auto values = rtpcs.find(o); values != rtpcs.end())
        if (const auto v = values->second.find(id); v != values->second.end()) return v->second;
    const GameParameter& g = h.GameParameterAt(id);
    if (g.builtIn) Note(&g, "built-in game parameter " + std::to_string(g.builtIn) + ", default used");
    return g.value;
  }

  // The sum of the RTPC curves on `params` (additive) at `obj`'s game parameter values. The exe keeps each curve's
  // last segment to start its search from (0x4cf34f0); the segment found does not depend on it.
  float RtpcSum(uint64_t obj, const std::vector<RtpcCurve>& curves, std::initializer_list<Param> params) {
    float sum = 0;
    for (const RtpcCurve& r : curves) {
      if (std::find(params.begin(), params.end(), Param(r.param)) == params.end()) continue;
      if (r.type != 0) {
        Note(&r, "RTPC curve of type " + std::to_string(r.type) + " (not a game parameter)");
        continue;
      }
      if (r.accum != 2) Fail("RTPC accumulation not ported", r.accum);
      uint32_t segment = 0;
      sum += tables.try_emplace(&r, r.curve).first->second.Eval(GameParameterValue(obj, r.rtpc), segment);
    }
    return sum;
  }

  // Notes the RTPC curves on the sound's nodes and buses that the mix does not apply.
  void NoteUnappliedRtpcs(const Node& sound) {
    const auto note = [&](const std::vector<RtpcCurve>& curves, std::initializer_list<Param> applied) {
      for (const RtpcCurve& r : curves)
        if (std::find(applied.begin(), applied.end(), Param(r.param)) == applied.end())
          Note(&r, "RTPC curve on parameter " + std::to_string(r.param));
    };
    for (const Node* n = &sound; n; n = h.FindNode(n->base.parent))
      note(n->base.rtpcs, {Param::Volume, Param::Pitch, Param::MakeUpGain, Param::OutputBusVolume});
    for (const Bus* b = &OutputBus(sound);; b = &h.BusAt(b->parent)) {
      note(b->rtpcs, {Param::Volume, Param::Pitch, Param::BusVolume, Param::MakeUpGain, Param::HdrBusThreshold,
                      Param::HdrBusReleaseTime, Param::HdrBusRatio});
      if (!b->parent) return;
    }
  }

  // The step pick of 0x4de3300 with the container's state for `obj` (or its global one); a continuous container
  // starts a chain instead.
  void Choose(uint64_t obj, const Node& n, uint64_t at, std::vector<uint32_t>& out) {
    if (n.ranSeq.playlist.empty()) return;
    const RanSeqCntr& c = cntrs.try_emplace(n.id, n).first->second;
    if (c.continuous) {
      StartChain(obj, n, c, at);
      return;
    }
    const std::pair<uint64_t, uint32_t> key{c.global ? 0 : obj, n.id};
    RandomInfo* r = c.sequence ? nullptr : &randoms.try_emplace(key, c).first->second;
    SequenceInfo* s = c.sequence ? &sequences[key] : nullptr;
    out.push_back(c.playlist[SelectStep(c, r, s, rng)].first);
  }

  // The container's transition time in ms (0x4de54b0): base + the float randomizer over [min, max].
  float TransitionMs(const Node& n) {
    return RandomF(rng, n.ranSeq.transitionMin, n.ranSeq.transitionMax) + n.ranSeq.transition;
  }

  // The first child of a continuous container (0x4d9e7cd: the pick, then the transition time). The loop state is
  // the continuation item's at +0x10 (count, 1 looping, 2 forever).
  void StartChain(uint64_t obj, const Node& n, const RanSeqCntr& c, uint64_t at) {
    if (c.sequence) Fail("continuous sequence container not ported", n.id);
    if (n.ranSeq.loopMin || n.ranSeq.loopMax) Fail("loop count randomizer not ported", n.id);
    for (const RtpcCurve& r : n.base.rtpcs)
      if (r.param == 0xf) Fail("continuous container with an RTPC on its transition not ported", n.id);
    const uint16_t loops = n.ranSeq.loop;
    Chain ch{++chainIds, obj, &n, RandomInfo(c), {loops, uint8_t((loops != 1 ? 1 : 0) | (loops == 0 ? 2 : 0))}, 0, 0,
             at, at};
    bool ok = true;
    const uint16_t i = SelectRandomly(c, ch.info, rng, &ch.loop, ok);
    ch.transitionMs = TransitionMs(n);
    if (!ok) return;
    if (PlayChild(ch, c.playlist[i].first, at)) chains.push_back(std::move(ch));
  }

  // Plays a chain's child from output frame `at` and sets the chain's current start and end; false when nothing
  // rendered (a source plugin child), which ends the chain.
  bool PlayChild(Chain& ch, uint32_t child, uint64_t at) {
    const size_t first = playing.size();
    Play(ch.obj, child, at);
    ++ch.child;
    ch.start = at;
    ch.end = at;
    for (size_t k = first; k < playing.size(); ++k) {
      Playing& v = playing[k];
      v.chain = ch.id;
      v.child = ch.child;
      const double frames = double(v.pcm->samples.size() / v.pcm->channels);
      const double step = v.rate * std::exp2(v.pitch / 1200);
      ch.end = std::max(ch.end, v.loops == 1 ? v.start + uint64_t(std::ceil(frames / step)) : UINT64_MAX);
    }
    if (playing.size() == first) ++skipped["continuous container ended by a child that rendered nothing"];
    return playing.size() > first;
  }

  // When a chain's next child starts, by transition mode: 0 disabled and 4 sample accurate at the end, 1 and 2
  // crossfades the transition time before it, 3 delay that long after it, 5 trigger rate that long after the
  // current child's start. The timing is Wwise's documented behaviour; CAkContinuousPBI's is not traced.
  uint64_t NextStart(const Chain& ch) const {
    const uint64_t t = uint64_t(std::lround(std::max(ch.transitionMs, 0.f) * (kRate / 1000.0)));
    switch (ch.cntr->ranSeq.transitionMode) {
      case 0:
      case 4:
        return ch.end;
      case 1:
      case 2:
        return ch.end == UINT64_MAX ? UINT64_MAX : std::max(ch.start, ch.end > t ? ch.end - t : 0);
      case 3:
        return ch.end == UINT64_MAX ? UINT64_MAX : ch.end + t;
      case 5:
        return ch.start + std::max<uint64_t>(t, 1);
      default:
        Fail("transition mode", ch.cntr->ranSeq.transitionMode);
    }
  }

  // CAkContinuousPBI's next child (0x4e403c0: the pick, then the transition time for modes 1-3); false when the
  // container is done.
  bool Advance(Chain& ch, uint64_t at) {
    const RanSeqCntr& c = cntrs.at(ch.cntr->id);
    bool ok = true;
    const uint16_t i = SelectRandomly(c, ch.info, rng, &ch.loop, ok);
    if (!ok) return false;
    const uint8_t mode = ch.cntr->ranSeq.transitionMode;
    const uint32_t previous = ch.child;
    if (mode >= 1 && mode <= 3) ch.transitionMs = TransitionMs(*ch.cntr);
    const uint64_t fade = mode == 1 || mode == 2 ? ch.end - at : 0;
    if (mode == 2) ++skipped["power crossfade played as linear"];
    if (!PlayChild(ch, c.playlist[i].first, at)) return false;
    for (Playing& v : playing) {
      if (v.chain != ch.id || !fade) continue;
      if (v.child == previous) v.fadeOutAt = at, v.fadeOut = fade;
      if (v.child == ch.child) v.fadeIn = fade;
    }
    return true;
  }

  // Starts each chain's children that fall before output frame `end`.
  void RunChains(uint64_t end) {
    for (size_t k = 0; k < chains.size();) {
      Chain& ch = chains[k];
      bool alive = true;
      for (uint64_t at = NextStart(ch); alive && at < end; at = NextStart(ch)) alive = Advance(ch, at);
      if (alive) {
        ++k;
      } else {
        chains.erase(chains.begin() + std::ptrdiff_t(k));
      }
    }
  }

  void Play(uint64_t obj, uint32_t target, uint64_t at) {
    Gamesyncs gs{switches[obj], states};
    const Pick pick = [&](const Node& n, float delay, std::vector<uint32_t>& out) {
      Choose(obj, n, at + uint64_t(std::lround(delay * kRate)), out);
    };
    std::vector<Voice> voices;
    Walk{h, gs, &pick, voices}.Play(target, 0, 1);
    const uint64_t now = at;
    for (const Voice& v : voices) {
      if (const uint32_t device = Device(*v.sound); device != kSystemDevice) {
        char what[48];
        std::snprintf(what, sizeof what, "output to device %u, not the speakers", device);
        ++skipped[what];
        continue;
      }
      if ((v.sound->source.plugin & 0xf) != 1) {
        char what[32];
        std::snprintf(what, sizeof what, "source plugin %08x", v.sound->source.plugin);
        ++skipped[what];
        continue;
      }
      const Pcm& pcm = media.Get(v.sound->source);
      if (pcm.channels > 2) {
        ++skipped["media with " + std::to_string(pcm.channels) + " channels (downmix)"];
        continue;
      }
      NoteUnappliedRtpcs(*v.sound);
      playing.push_back({obj, now + uint64_t(std::lround(v.delay * kRate)), v.sound, &pcm, 0, double(pcm.rate) / kRate,
                         v.volume, v.pitch, v.loop, 0, 0, 0, 0, 0});
    }
  }

  // Whether `target` is the sound or one of its parents.
  bool Under(const Node* sound, uint32_t target) const {
    for (const Node* n = sound; n; n = h.FindNode(n->base.parent))
      if (n->id == target) return true;
    return false;
  }

  // An action's time property in ms with its randomizer range (0x4dfcdb0 delay, 0x4dfce70 transition time).
  int32_t Ms(const Action& a, Prop id) {
    const uint32_t* v = Value(a.props, id);
    int32_t ms = v ? int32_t(*v) : 0;
    if (const Props::Range* r = RangeOf(a.props, id)) ms += RandomI(rng, int32_t(r->min), int32_t(r->max));
    return ms;
  }

  // CAkActionPlay's execute (0x4e456d0): the probability draw, then the transition time, then the play.
  void RunPlay(const Pending& p, uint64_t now) {
    const Action& a = *p.action;
    if (const uint32_t* percent = Value(a.props, Prop::Probability); percent && !Chance(rng, F(*percent))) return;
    int32_t fadeMs = Ms(a, Prop::TransitionTime);
    if (fadeMs > 0 && a.fade != 4) {
      ++skipped["transition curve " + std::to_string(a.fade) + ", applied at once"];
      fadeMs = 0;
    }
    const size_t first = playing.size();
    Play(p.obj, a.target, now);
    for (size_t i = first; i < playing.size(); ++i) playing[i].fadeIn = uint64_t(std::lround(fadeMs * (kRate / 1000.0)));
  }

  // Seek: the position base + the float randomizer over [min, max], a fraction of each sound's length when
  // relative (`specific`), else ms.
  void RunSeek(const Pending& p) {
    const Action& a = *p.action;
    const float at = a.base + RandomF(rng, a.min, a.max);
    if (a.specific && (at < 0 || at > 1)) Fail("relative seek outside the sound", a.id);
    for (Playing& v : playing) {
      if ((a.type == 0x1e03 && v.obj != p.obj) || !Under(v.sound, a.target)) continue;
      const double frames = double(v.pcm->samples.size() / v.pcm->channels);
      v.pos = a.specific ? double(at) * frames : double(at) * v.pcm->rate / 1000;
      if (v.pos >= frames) Fail("seek past the sound", a.id);
    }
  }

  // Set/reset pitch (0x08xx/0x09xx) and volume (0x0Axx/0x0Bxx) on the target node, for the action's object (xx 03)
  // or all objects (xx 02): a set's value is base + the float randomizer over [min, max], absolute (value meaning 1)
  // or added to the current one (2); a reset goes back to 0; either ramps over the transition time.
  void RunModifier(const Pending& p, uint64_t now, Prop prop, bool reset) {
    const Action& a = *p.action;
    if (a.targetBits & 1) {
      ++skipped["set/reset on a bus"];
      return;
    }
    Modifier& m = modifiers.try_emplace({(a.type & 0xff) == 3 ? p.obj : 0, a.target, prop}, Modifier{0, 0, 0, 0})
                      .first->second;
    float to = 0;
    if (!reset) {
      const float v = a.base + RandomF(rng, a.min, a.max);
      if (a.valueMeaning != 1 && a.valueMeaning != 2) Fail("set value meaning not ported", a.valueMeaning);
      to = a.valueMeaning == 1 ? v : m.to + v;
    }
    int32_t ms = Ms(a, Prop::TransitionTime);
    if (ms > 0 && a.fade != 4) {
      ++skipped["transition curve " + std::to_string(a.fade) + ", applied at once"];
      ms = 0;
    }
    m = {m.At(now), to, now, uint64_t(std::lround(ms * (kRate / 1000.0)))};
  }

  // OutputBusVolume over the sound and its parents, then Volume + BusVolume up the bus chain from the nearest
  // node's output bus to the top, each with its current states.
  // The output bus: the nearest node's (sound first) nonzero one.
  const Bus& OutputBus(const Node& sound) const {
    for (const Node* n = &sound; n; n = h.FindNode(n->base.parent))
      if (n->base.bus) return h.BusAt(n->base.bus);
    Fail("sound without an output bus", sound.id);
  }

  // The audio device at the top of the sound's bus chain.
  uint32_t Device(const Node& sound) const {
    const Bus* b = &OutputBus(sound);
    while (b->parent) b = &h.BusAt(b->parent);
    return b->device;
  }

  // A bus's volumes, makeup gain, states and RTPC curves and those of its parents up to the device, in dB.
  float BusChainVolume(const Bus& from, uint64_t obj) {
    float db = 0;
    for (const Bus* b = &from;; b = &h.BusAt(b->parent)) {
      db += PropF(b->props, Prop::Volume) + PropF(b->props, Prop::BusVolume) + PropF(b->props, Prop::MakeUpGain) +
            StateSum(h, b->stateGroups, states, {Param::Volume, Param::BusVolume, Param::MakeUpGain}) +
            RtpcSum(obj, b->rtpcs, {Param::Volume, Param::BusVolume, Param::MakeUpGain});
      if (!b->parent) return db;
    }
  }

  // The voice's volume in dB beyond its own: OutputBusVolume and the RTPC curves over its nodes, then its output
  // bus chain.
  float ChainVolume(const Playing& v) {
    float db = 0;
    for (const Node* n = v.sound; n; n = h.FindNode(n->base.parent))
      db += PropF(n->base.props, Prop::OutputBusVolume) +
            StateSum(h, n->base.stateGroups, states, {Param::OutputBusVolume}) +
            RtpcSum(v.obj, n->base.rtpcs, {Param::Volume, Param::MakeUpGain, Param::OutputBusVolume});
    return db + BusChainVolume(OutputBus(*v.sound), v.obj);
  }

  // An HDR parameter of a bus (0x4dd6330 threshold and ratio, 0x4dd6230 release): its RTPC curve's value when it
  // has one, else the prop, else the exe's default (the AkPropID defaults at 0xaaae5c0).
  float HdrParam(const Bus& b, Prop prop, Param param, float byDefault) {
    for (const RtpcCurve& r : b.rtpcs) {
      if (Param(r.param) != param) continue;
      if (r.type != 0 || r.accum != 1) Fail("HDR RTPC curve other than an exclusive game parameter", b.id);
      uint32_t segment = 0;
      return tables.try_emplace(&r, r.curve).first->second.Eval(GameParameterValue(0, r.rtpc), segment);
    }
    const uint32_t* v = Value(b.props, prop);
    return v ? F(*v) : byDefault;
  }

  // The threshold, 1 - 1 / ratio and per-frame release coefficient exp(-frame / (rate * release)). The exe reads
  // them at the bus's creation (0x4dd3000) and again in its update when they changed; this reads them each frame.
  void ReadHdr(const Bus& b, Hdr& w) {
    if (!(b.hdrBits & 2)) Fail("HDR bus with linear release not ported", b.id);
    w.threshold = HdrParam(b, Prop::HdrBusThreshold, Param::HdrBusThreshold, 96);
    w.ratioCoef = 1.f - 1.f / HdrParam(b, Prop::HdrBusRatio, Param::HdrBusRatio, 16);
    const float release = HdrParam(b, Prop::HdrBusReleaseTime, Param::HdrBusReleaseTime, 1);
    w.releaseCoef = release > 0 ? std::exp(-float(kFrame) / (float(kRate) * release)) : 0;
  }

  // The HDR bus a sound reaches: the nearest bus with bIsHdrBus from its output bus up, or none.
  const Bus* HdrBus(const Node& sound) const {
    for (const Bus* b = &OutputBus(sound);; b = &h.BusAt(b->parent)) {
      if (b->hdrBits & 1) return b;
      if (!b->parent) return nullptr;
    }
  }

  // The node whose settings of an advanced-settings group a sound uses: the nearest (sound first) with the group's
  // override flag (1 HDR envelope, 2 analysis), else the top one.
  const Node& Overriding(const Node& sound, uint8_t overrideFlag) const {
    const Node* n = &sound;
    while (!(n->base.hdrBits & overrideFlag))
      if (const Node* p = h.FindNode(n->base.parent)) n = p;
      else break;
    return *n;
  }

  // The HDR steps of the exe's volume pass 0x4dd3630, once per audio frame: each started voice's level raises its
  // HDR bus's peak when its active range is above 0 (0x4e3bc30), and records its own level compressed by the
  // threshold and ratio; each bus's window top follows its peak with an instant attack and the release
  // (0x4dd3f90); then each voice is attenuated by the bus's level minus the larger of the window and its own
  // compressed level (0x4e3c3e0). Levels are dB sums here, where the exe takes 20 log10 of linear gains.
  void RunHdr(uint64_t now, uint64_t end) {
    std::map<const Bus*, float> levels;
    const auto level = [&](const Bus& b) { return levels.try_emplace(&b, BusChainVolume(b, 0)).first->second; };
    for (Playing& v : playing) {
      v.hdr = v.start < end ? HdrBus(*v.sound) : nullptr;
      if (!v.hdr) continue;
      auto [at, added] = hdrs.try_emplace(v.hdr);
      Hdr& w = at->second;
      if (added) ReadHdr(*v.hdr, w);
      const float l = v.volume + Modified(v, Prop::Volume, now) + ChainVolume(v), o = level(*v.hdr);
      const Node& envelope = Overriding(*v.sound, 1);
      const float e = envelope.base.hdrBits & 8 ? v.pcm->analysis.Envelope(uint32_t(v.pos), v.envelopeCursor) : 0.f;
      if (Overriding(*v.sound, 2).base.hdrBits & 4) Note(v.sound, "loudness normalization");
      const uint32_t* range = Value(envelope.base.props, Prop::HdrActiveRange);
      if (-e < (range ? F(*range) : 12.f)) w.peak = std::max(w.peak, l + e);
      v.hdrTop = w.threshold + o;
      if (const float over = l - v.hdrTop; over > 0) v.hdrTop = over * w.ratioCoef + v.hdrTop;
    }
    for (auto& [b, w] : hdrs) {
      const float o = level(*b);
      ReadHdr(*b, w);
      float target = w.threshold;
      if (const float over = w.peak - o - w.threshold; over > 0) target = over * w.ratioCoef + w.threshold;
      if (target >= w.top) w.top = target;
      else w.top = (1.f - w.releaseCoef) * target + w.top * w.releaseCoef;
      w.window = w.top + o;
      w.peak = -4096;
    }
    for (Playing& v : playing)
      v.hdrGain = v.hdr ? Pow10((level(*v.hdr) - std::max(hdrs.at(v.hdr).window, v.hdrTop)) * 0.05f) : 1.f;
  }

  // The voice's pitch in cents beyond its own: the RTPC curves over its nodes, then each bus's pitch, states and RTPC
  // curves.
  float ChainPitch(const Playing& v) {
    float cents = 0;
    for (const Node* n = v.sound; n; n = h.FindNode(n->base.parent)) cents += RtpcSum(v.obj, n->base.rtpcs, {Param::Pitch});
    for (const Bus* b = &OutputBus(*v.sound);; b = &h.BusAt(b->parent)) {
      cents += PropF(b->props, Prop::Pitch) + StateSum(h, b->stateGroups, states, {Param::Pitch}) +
               RtpcSum(v.obj, b->rtpcs, {Param::Pitch});
      if (!b->parent) return cents;
    }
  }

  // The modifiers' sum for a voice at `now`.
  float Modified(const Playing& v, Prop prop, uint64_t now) const {
    float sum = 0;
    for (const auto& [key, m] : modifiers) {
      const auto& [obj, node, which] = key;
      if (which == prop && (obj == 0 || obj == v.obj) && Under(v.sound, node)) sum += m.At(now);
    }
    return sum;
  }

  void Run(const Pending& p, uint64_t now) {
    const Action& a = *p.action;
    switch (a.type) {
      case 0x0802:
      case 0x0803:
      case 0x0902:
      case 0x0903:
        RunModifier(p, now, Prop::Pitch, a.type >> 8 == 0x09);
        return;
      case 0x0a02:
      case 0x0a03:
      case 0x0b02:
      case 0x0b03:
        RunModifier(p, now, Prop::Volume, a.type >> 8 == 0x0b);
        return;
      case 0x1302:
      case 0x1303:
      case 0x1402:
      case 0x1403:
        ++skipped["game parameter action"];
        return;
      case 0x0403:
        RunPlay(p, now);
        return;
      case 0x1e02:
      case 0x1e03:
        RunSeek(p);
        return;
      case 0x2103:
        Post(p.obj, a.target, now);
        return;
      case 0x0102:
      case 0x0103:
        std::erase_if(playing, [&](const Playing& v) { return (a.type == 0x0102 || v.obj == p.obj) && Under(v.sound, a.target); });
        std::erase_if(chains, [&](const Chain& c) { return (a.type == 0x0102 || c.obj == p.obj) && Under(c.cntr, a.target); });
        return;
      case 0x1204:
        states[a.group] = a.state;
        return;
      case 0x1901:
        switches[p.obj][a.group] = a.state;
        return;
      default:
        Fail("action type not ported", a.type);
    }
  }

  void Post(uint64_t obj, uint32_t event, uint64_t now) {
    for (const uint32_t id : h.EventAt(event).actions) {
      const Action& a = h.ActionAt(id);
      pending.push_back({now + uint64_t(std::lround(Ms(a, Prop::DelayTime) * (kRate / 1000.0))), obj, &a});
    }
  }
};

Player::Player(const Hierarchy& h, Media& media, uint64_t seed) : impl_(std::make_unique<Impl>(h, media, seed)) {}

Player::~Player() = default;

void Player::SetSwitch(uint64_t obj, uint32_t group, uint32_t value) { impl_->switches[obj][group] = value; }

void Player::SetState(uint32_t group, uint32_t value) { impl_->states[group] = value; }

void Player::SetRtpc(uint64_t obj, uint32_t rtpc, float value) {
  const GameParameter& g = impl_->h.GameParameterAt(rtpc);
  if (g.rampType) impl_->Note(&g, "game parameter ramping, applied at once");
  impl_->rtpcs[obj][rtpc] = value;
}

void Player::PostEvent(uint64_t obj, uint32_t event) { impl_->Post(obj, event, now_); }

const std::map<std::string, uint32_t>& Player::skipped() const { return impl_->skipped; }

void Player::RenderFrame(std::span<float, 2 * kFrame> out) {
  Impl& m = *impl_;
  const uint64_t end = now_ + kFrame;
  for (size_t i = 0; i < m.pending.size();) {
    if (m.pending[i].at < end) {
      const Impl::Pending p = m.pending[i];
      m.pending.erase(m.pending.begin() + std::ptrdiff_t(i));
      m.Run(p, now_);
      i = 0;
    } else {
      ++i;
    }
  }
  m.RunChains(end);
  m.RunHdr(now_, end);
  for (auto& v : m.playing) {
    const size_t frames = v.pcm->samples.size() / v.pcm->channels;
    const float base =
        std::pow(10.f, (v.volume + m.Modified(v, Prop::Volume, now_) + m.ChainVolume(v)) / 20) * v.hdrGain;
    const double step = v.rate * std::exp2((v.pitch + m.Modified(v, Prop::Pitch, now_) + m.ChainPitch(v)) / 1200);
    for (uint64_t f = std::max(v.start, now_); f < end && v.pcm; ++f) {
      const size_t i = size_t(v.pos);
      const double t = v.pos - double(i);
      const auto at = [&](size_t k, uint32_t ch) {
        if (k >= frames) k = v.loops == 1 ? frames - 1 : k - frames;
        return v.pcm->samples[k * v.pcm->channels + ch];
      };
      float l, r;
      if (v.pcm->channels == 1) {
        l = r = float(at(i, 0) * (1 - t) + at(i + 1, 0) * t) / std::numbers::sqrt2_v<float>;
      } else {
        l = float(at(i, 0) * (1 - t) + at(i + 1, 0) * t);
        r = float(at(i, 1) * (1 - t) + at(i + 1, 1) * t);
      }
      float gain = f - v.start < v.fadeIn ? base * float(f - v.start) / float(v.fadeIn) : base;
      if (v.fadeOut && f >= v.fadeOutAt) {
        if (f - v.fadeOutAt >= v.fadeOut) {
          v.pcm = nullptr;
          break;
        }
        gain *= 1 - float(f - v.fadeOutAt) / float(v.fadeOut);
      }
      out[2 * (f - now_)] += l * gain;
      out[2 * (f - now_) + 1] += r * gain;
      v.pos += step;
      if (v.pos >= double(frames)) {
        v.pos -= double(frames);
        if (v.loops != 0 && --v.loops == 0) v.pcm = nullptr;
      }
    }
  }
  std::erase_if(m.playing, [](const Impl::Playing& v) { return !v.pcm; });
  now_ = end;
}

}  // namespace msm2::wwise
