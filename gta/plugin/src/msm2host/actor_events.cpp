#include "actor_events.h"

#include <utility>

namespace msm2host {

namespace {
std::vector<uint32_t> g_events;
}

void sendActorEvent(uint32_t hash) { g_events.push_back(hash); }

std::vector<uint32_t> takeActorEvents() { return std::exchange(g_events, {}); }

}  // namespace msm2host
