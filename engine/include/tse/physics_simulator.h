// GTA Enhanced simulator, collider integration and NPC ragdoll; docs/re-gta/ragdoll.md.
#pragma once
#include <cstdint>
#include "tse/gta_timer.h"

struct LiftCpu;

namespace tse::physics {

// Reuses the existing solver tree on the full caller CPU, native return-slot stack and
// borrowed actual TEB. Supported guest VAs:1080ae0 step,1ec8f30 level flush,
// 1b44430 NPC ragdoll switch,1077ec0 collider job,10768f0 integration,10767e0
// post-integration. No model, heap, TLS, job flags or active-body state is seeded.
// Required TrafficServiceScope owns locks/jobs/waits and must outlive all native jobs.
// It also supplies canonical vehicle model query13662f0 on the complete caller CPU/stack/TLS.
// Step1080ae0 requires the caller's TimerHost; counter-free collider/flush/switch
// entries accept nullptr. Any counter read without a host fails; no clock is substituted.
// Nested calls restore the previous timer/TEB.
// 1b44430 requires a real GTA CPed and its authored body; Peter/Miles body choice is open.
// Also routes the existing CPed vf78 1b849c0 reader (actual ped+1430 ragdoll instance).
// Reuses this tree's canonical body; no instance allocation or player body choice.
void runSimulatorPhysics(LiftCpu& cpu, uint64_t target, uint64_t actualTeb, timer::TimerHost* timer);

// Defined-argument boundaries used by NativeUpdateServices. The enclosing native runtime
// supplies its actual TEB and required services; the caller owns the native stack and state.
void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, timer::TimerHost& timer);
void flushLevel(uint64_t rsp, uint64_t level);

} // namespace tse::physics
