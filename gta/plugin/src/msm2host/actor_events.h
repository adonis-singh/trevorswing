// The MSM2 actor events the hosted states send (0x2a3eea0(0xbb51c20, event class hash, actor, ...): MSM2's event
// system, which GTA lacks). The ported states' event calls queue them here; the host hands them to its listeners after
// the step (the rumble's Conduit responses, rumble.h).
#pragma once
#include <cstdint>
#include <vector>

namespace msm2host {

void sendActorEvent(uint32_t hash);
std::vector<uint32_t> takeActorEvents();  // in send order; empties the queue

}  // namespace msm2host
