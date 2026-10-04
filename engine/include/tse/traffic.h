// GTA's vehicle AI, translated from GTA5_Enhanced by engine/tools/lift.py (engine/src/traffic/lifted.cpp). Docs:
// docs/re-gta/traffic.md. The program sets rand's seed (crtRandSeed, core/lifted/crt.h) and the TEB (gTeb,
// core/lifted/teb.h) and defines the runtime's G, liftCode, liftUnreached and liftBadTarget (core/lifted/runtime.h).
#pragma once
#include <cstdint>

struct LiftCpu;

namespace tse::traffic {

// Native pool/reference/locking/job services called by the translated traffic trees. The register file is
// shared with the caller, and g[4] points at the actual callee return slot. Preserve native stack writes and
// volatile outputs. An import target is its image IAT-slot address; a direct target is its code address.
// Every service is required. Runtime code contains no arena, no-op references or inline job substitute.
struct TrafficServices {
    virtual ~TrafficServices() = default;
    virtual void call(LiftCpu& cpu, uint64_t target, bool import) = 0;
};
class TrafficServiceScope {
public:
    // One guest process at a time. Keep this binding alive until all queued native jobs have returned;
    // boot's host worker threads share it. Nested test/service scopes restore the prior binding.
    explicit TrafficServiceScope(TrafficServices& services);
    ~TrafficServiceScope();
    TrafficServiceScope(const TrafficServiceScope&) = delete;
    TrafficServiceScope& operator=(const TrafficServiceScope&) = delete;
private:
    TrafficServices* prior_;
};
// Recipe boundary shared by vehicle task translations. Temporarily sets GPR4 to the supplied callee slot;
// keeps every other output register/stack write and restores the caller-visible RSP after return.
void CallTrafficService(LiftCpu& cpu, uint64_t target, uint64_t entryRsp, bool import=false);

// Worker entries f02a30/94ec30 on the same CPU/stack as the native job worker. Scheduling belongs to the
// actual job service; this executes only the selected population job and never enqueues or resets state.
void PopulationJob(LiftCpu& cpu, uint64_t routine);

// Existing task bases162b9d0/cd3dc0/1642ab0/15d5590, reused by vehicle teardown. Caller supplies the
// actual native register file and entry RSP; reference/resource services remain mandatory.
void TaskReleaseCall(LiftCpu& cpu, uint64_t routine);

// Canonical16d5790 seated task-state callback: RCX task, signed EDX state, R8D stage, RAX result.
// Uses live native task/vehicle fields; new allocator/constructor/query/link calls require bound services.
void VehicleTaskState(LiftCpu& cpu);
// Native16d8e20 seated AA state callback; all nineteen numeric states/stages retain required callee boundaries.
void SeatedTaskState(LiftCpu& cpu);
// Canonical AA callees16d9b20/16db300/16db600, animation helpers16e3610/16e36a0,
// role selection16e7d50, graph initialization16e3310, vehicle gate16e40e0,group lookup15d1e30,cinematic getter/query15f0a0/164e20, seat-role gate16e64a0 and MoVE packet writers162d430/162d380;
// Native seat/vehicle queries e8de40/e89bb0/16d3980/16d3750/de87f0/df5670 and speed helpere2c940;
// Native player/profile queriesbaa430/1b806f0/6d80e0/4f0c30/5b7a60; fixture aliases1b60c10/1bb0 retain guarded bodies.
// Actual model/profile/player/table inputs and property701cb0 services are required.
// Preserve complete caller CPU, stack and TLS. Animation/player/resource/command services are required.
void SeatedTaskCall(LiftCpu& cpu, uint64_t routine);
// Native16d9240 startup on an actual AA task/ped/vehicle; may allocate/initialize its auxiliary+250.
// Canonical constructor/seat lookup are reused; allocation, task state and world/animation services required.
void SeatedTaskStartup(LiftCpu& cpu);
// Nativecd45e0 installs RDX child into RCX parent+28, releasing a nonnull old child's vf+30
// through mandatory native services, then using the actual reference registry. Caller owns all task/heap state.
void InstallTaskChild(LiftCpu& cpu);

// Existing1e700f0 pops a slot from a constructed native pool. Size/free-count guards retain
// their original failure edges; pool head/count and complete register outputs are caller-owned.
void PopulationSlotAllocate(LiftCpu& cpu);

// Existingff1b00 queries a fragment child (RCX fragment,RDX signed child index), returning AL.
// Null owner and all three native tables are retained; full CPU outputs/live descriptors are caller-owned.
void FragmentChildEnabled(LiftCpu& cpu);

// Existing d69050 factory constructor and d4e8d0 pool initialization. Uses live game config/count,
// actual TEB and native allocator/pool/TLS services; publishes encoded pool434a940/key434a948/valid434a938.
void PedIntelligenceInit(LiftCpu& cpu, uint64_t routine);

// f781a0 factory andf66600/f781e0 intelligence/optional-entry pools. Required native config, allocator,
// pool and TLS services publish encoded pools4437460/444a2b0 with shared live seed28d2dd4.
void VehicleIntelligenceInit(LiftCpu& cpu, uint64_t routine);

// d93a80/f64d50 resize the ped/vehicle AI-LOD registries (24/16-byte entries), preserving native
// count/capacity and every copied byte. The caller owns the live registry; allocation/free are required.
void PopulationLodResize(LiftCpu& cpu, uint64_t routine);

// d6a5a0 population config limits and13b9040 integer interpolation from live settings+0xa8.
// Preserves native rounding, uint32 products and live config rereads; actual settings/TLS are required.
void PopulationConfigInit(LiftCpu& cpu, uint64_t routine);

// All run on the caller's stack: rsp is the entry stack pointer (the return address slot), as for the vehicle
// translations (tse/vehicle.h); GTA's code stores stack addresses into heap objects (regd add 0x33f90).
// 0xdd2140: per-frame vehicle AI update (vehicle, rdx of the ProcessControl call: low byte 1 for a full update,
// dt), translated along the traced paths (engine/tools/traffic/lift_ai.sh). Full updates run the intelligence
// (vf 0x38 0xf68200, cars; 0xf75b50 types 8/9): scanners and the task tree, whose deferred work goes to the four
// AI queues.
void VehicleAIStep(uint64_t rsp, uint64_t vehicle, uint64_t rdx, float dt);
// Same existing dd2140 tree on the caller's complete register file, for native ProcessControl/frame calls.
void VehicleAIStep(LiftCpu& cpu);
// 0xf7a350: drains the AI queues serially, once per frame after every vehicle's step (world control pass).
void DeferredDrain(uint64_t rsp);
// 0xf79a50: the driving controls step of one queued CTaskVehicleGoToPointAutomobile (task, queue item {task,
// vehicle, dt}), which the drain runs for queue 0x4440828: writes the vehicle's steer, throttle, brake, handbrake.
void VehicleControls(uint64_t rsp, uint64_t task, uint64_t item);
// 0xf03890: vehicle population process, once per frame. Native141f70 enqueues jobf02a30 through the required
// job service; the game waits for it later in f03510. Only test fixtures execute the job inline.
void VehiclePopulation(uint64_t rsp);
// 0xd6a9d0: ped population process, once per frame.
void PedPopulation(uint64_t rsp);
// 0x1b64bf0: ped AI update(ped, dl full update, xmm2 dt), from CPed vf +0x1e8 0x1b654f0 and 0x1b80e70: the
// intelligence (ped +0x10a0) update 0xd65400, and on full updates the task tree 0xcd46e0.
void PedAIStep(uint64_t rsp, uint64_t ped, uint64_t rdx, float dt);
// 0xed0680: the vehicle factory's create(factory, model id, r8d, r9d, [rsp+0x28] matrix) -> the vehicle, which the
// vehicle population calls for each car it adds; the stack arguments at the entry rsp.
uint64_t VehicleCreate(uint64_t rsp, uint64_t factory, uint64_t model, uint64_t r8, uint64_t r9);

}  // namespace tse::traffic
