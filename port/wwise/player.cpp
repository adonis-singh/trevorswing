#include "msm2/wwise_player.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace msm2::wwise {

namespace {

[[noreturn]] void Fail(const char* what, uint32_t id) {
  std::fprintf(stderr, "msm2 wwise player: %s %u\n", what, id);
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

struct Walk {
  const Hierarchy& h;
  const Gamesyncs& gs;
  std::vector<Voice>& out;

  // Volume + MakeUpGain and Pitch over the node and its parents, their own and their current states'.
  void Inherited(const Node& sound, float& volume, float& pitch) const {
    volume = pitch = 0;
    for (const Node* n = &sound; n; n = h.FindNode(n->base.parent)) {
      volume += PropF(n->base.props, Prop::Volume) + PropF(n->base.props, Prop::MakeUpGain);
      pitch += PropF(n->base.props, Prop::Pitch);
      for (const StateGroup& g : n->base.stateGroups) {
        const auto cur = gs.states.find(g.group);
        if (cur == gs.states.end()) continue;
        for (const auto& [state, object] : g.states) {
          if (state != cur->second) continue;
          for (const auto& [param, value] : h.StateAt(object).props) {
            if (param == uint16_t(Param::Volume) || param == uint16_t(Param::MakeUpGain)) volume += value;
            if (param == uint16_t(Param::Pitch)) pitch += value;
          }
        }
      }
    }
  }

  void Play(uint32_t id, float delay, uint32_t containerLoop) {
    const Node* n = h.FindNode(id);
    // Wwise plays nothing for a node whose bank is not loaded.
    if (!n) return;
    delay += PropF(n->base.props, Prop::InitialDelay);
    switch (n->type) {
      case Hirc::Sound: {
        Voice v{n->id, n->source.plugin, n->source.media, 0, 0, delay,
                uint32_t(PropI(n->base.props, Prop::Loop, 1)), containerLoop};
        Inherited(*n, v.volume, v.pitch);
        out.push_back(v);
        return;
      }
      case Hirc::RanSeq: {
        // The loop count applies to continuous containers only (bit 3), a step container plays one child per post.
        const bool loops = n->ranSeq.bits & 8 && n->ranSeq.loop != 1;
        for (const auto& [child, weight] : n->ranSeq.playlist)
          Play(child, delay, loops ? n->ranSeq.loop : containerLoop);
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
  Walk{h, gs, out}.Post(event, 0);
  return out;
}

}  // namespace msm2::wwise
