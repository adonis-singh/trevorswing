#include "actor_events.h"

#include <utility>

namespace msm2host {

namespace {
std::deque<ActorEvent> g_events;  // a deque keeps each payload in place while later events are queued
}

uint8_t* sendActorEvent(uint32_t hash) { return g_events.emplace_back(ActorEvent{hash, {}}).payload.data(); }

std::deque<ActorEvent> takeActorEvents() { return std::exchange(g_events, {}); }

}  // namespace msm2host
