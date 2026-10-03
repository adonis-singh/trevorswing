// GTA V's Euphoria (NaturalMotion) agent runtime, translated by engine/tools/lift.py (docs/re-gta/euphoria.md).
// Each call runs at entry rsp `rsp` (the return address slot) on a stack the caller owns: stack bytes the original
// reads without writing them are the caller's.
#pragma once
#include <cstdint>

struct LiftCpu;

namespace tse::euphoria {

// 0x2116e00(engine [0x4f45dd8], dt): the pre-step (dt at +0x304, max(dt, 1/60) at +0x308, 0x2130ba0, 0x2126550).
void nmPreStep(uint64_t rsp, uint64_t engine, float dt);
// 0x2116fd0(engine, dt): the step of the active characters (behaviour scheduler 0x217f440, character step
// 0x21275c0, articulated body write 0x212b980).
void nmStep(uint64_t rsp, uint64_t engine, float dt);
// 0x2112c50(ragdoll inst [ped+0x1430], message name, parameters): GTA's message to the inst's agent, through the
// dispatcher 0x2169fc0 to the handler of the message's reflection entry.
void nmPost(uint64_t rsp, uint64_t inst, uint64_t name, uint64_t params);
// 0x2114060 fragInstNM vf32(ragdoll inst, a, b, c): the base activation 0xffdd20(inst, a, b, c), then a free agent id
// (inst +0xd0), the character and its behaviours (0x217dd40) and its incoming transforms seeded from the skeleton
// (0x2112cc0). Returns the base activation's result.
uint64_t nmActivate(uint64_t rsp, uint64_t inst, uint64_t a, uint64_t b, uint64_t c);

// Full native pre/step/message/activation entries plus frame aliases2116df0/2116fc0.
// Aliases read actual engine global4f45dd8 and tail the required pre/step service on the
// same stack. The caller supplies the serialized guest thread/TLS and keeps services alive.
void runPhysics(LiftCpu& cpu, uint64_t target);

// Existing RAGE worker wrapper141e20 and its three recorded NM task callbacks.
// The actual queue service owns scheduling/node lifetime. These execute on its supplied CPU/stack,
// preserving native register, task and completion writes; unknown/unrecorded paths fail explicitly.
void runTask(LiftCpu& cpu);
void runWorker(LiftCpu& cpu, uint64_t target);

}  // namespace tse::euphoria
