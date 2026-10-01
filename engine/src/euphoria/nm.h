// GTA V's Euphoria (NaturalMotion) agent runtime, translated by engine/tools/lift.py (docs/re-gta/euphoria.md).
#pragma once
#include <cstdint>

namespace tse::euphoria {

// The TEB the translations read through gs (the __chkstk stack limit); the host sets it.
extern const uint8_t* gTeb;

// 0x2116e00(engine [0x4f45dd8], dt): the pre-step (dt at +0x304, max(dt, 1/60) at +0x308, 0x2130ba0, 0x2126550).
void nmPreStep(uint64_t engine, float dt);
// 0x2116fd0(engine, dt): the step of the active characters (behaviour scheduler 0x217f440, character step
// 0x21275c0, articulated body write 0x212b980).
void nmStep(uint64_t engine, float dt);
// 0x2112c50(ragdoll inst [ped+0x1430], message name, parameters): GTA's message to the inst's agent, through the
// dispatcher 0x2169fc0 to the handler of the message's reflection entry.
void nmPost(uint64_t inst, uint64_t name, uint64_t params);
// 0x2112cc0(ragdoll inst, skeleton): each part's animated matrix into the agent's current incoming transforms (from
// CPed ProcessPhysics).
void nmIncoming(uint64_t inst, uint64_t skeleton);

}  // namespace tse::euphoria
