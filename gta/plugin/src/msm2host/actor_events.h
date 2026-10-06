// The MSM2 actor events the hosted states send (0x2a3eea0(0xbb51c20, event class hash, actor, ...): MSM2's event
// system, which GTA lacks). The ported states' event calls queue them here with their payload (the event object the
// sender fills from +0x138, reflected fields in data/re/reflect.tsv); the host hands them to its listeners after the
// step (the rumble's Conduit responses, rumble.h).
#pragma once
#include <array>
#include <cstdint>
#include <deque>

namespace msm2host {

constexpr size_t kActorEventSize = 0x200;
struct ActorEvent {
    uint32_t hash;
    std::array<uint8_t, kActorEventSize> payload;
};

// Queues the event; returns its zeroed payload for the sender to fill (valid until takeActorEvents).
uint8_t* sendActorEvent(uint32_t hash);
std::deque<ActorEvent> takeActorEvents();  // in send order; empties the queue

}  // namespace msm2host
