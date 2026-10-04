// GTA traffic AI translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift_ai.sh). The translations run on GTA-layout objects (CVehicle, its intelligence and task
// tree, CPathFind) at their GTA addresses, read globals in the mapped image (G) and dispatch virtual calls on the GTA
// function in the slot (liftCode); G, liftCode, liftUnreached and liftBadTarget come from the program
// (core/lifted/runtime.h), rand and the math imports from the shared lifted CRT (core/lifted/crt.h), so the
// translations that call these share one rand seed and one TEB (core/lifted/teb.h).

#include <cmath>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "tse/simd.h"
#include "tse/traffic.h"
#include "tse/world_process.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::traffic {

namespace {
std::atomic<TrafficServices*> trafficServices{nullptr};
}

// The lifter supplies CALL's pushed slot or JMP's existing slot; do not infer it from memory or a trace.
void CallTrafficService(LiftCpu& cpu, uint64_t target, uint64_t entryRsp, bool import) {
    auto* services=trafficServices.load(std::memory_order_acquire);
    if (!services) {
        std::fprintf(stderr,"traffic: native service not bound for %s %#llx\n",import?"import":"call",
                     (unsigned long long)target);
        std::abort();
    }
    const auto callerRsp=cpu.g[4];
    cpu.g[4]=entryRsp;
    services->call(cpu,target,import);
    if (cpu.g[4]!=entryRsp) {
        std::fprintf(stderr,"traffic: native service changed its entry stack pointer\n");
        std::abort();
    }
    cpu.g[4]=callerRsp;
}

namespace {
#include "lifted/f02a30.inc"
#include "lifted/94ec30.inc"
#include "lifted/ped_intelligence_init.inc"
#include "lifted/population_config.inc"
#include "lifted/vehicle_intelligence_init.inc"
#include "lifted/population_lod.inc"

#include "lifted/dd2140.inc"
#include "lifted/f7a350.inc"
#include "lifted/f03890.inc"
#include "lifted/d6a9d0.inc"
#include "lifted/1b64bf0.inc"

}  // namespace

TrafficServiceScope::TrafficServiceScope(TrafficServices& services)
    : prior_(trafficServices.exchange(&services,std::memory_order_acq_rel)) {}
TrafficServiceScope::~TrafficServiceScope() {trafficServices.store(prior_,std::memory_order_release);}


void EntityRegionIndex(LiftCpu& cpu) {ff03890::f791610(cpu);}

void WorldComponentQuery(LiftCpu& cpu) {ff03890::fc1ea30(cpu);}

void WorldComponentResource(LiftCpu& cpu) {ff03890::f975500(cpu);}

void EntityModelInfo(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0x4831d0:ff03890::f4831d0(cpu);return;
    case 0xf33740:ff03890::ff33740(cpu);return;
    case 0x1b849c0:ff03890::f1b849c0(cpu);return;
    default:liftBadTarget(0x11093c1,liftCode(target));
    }
}

void PopulationJob(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xf02a30: ff02a30::lift_f02a30(cpu); return;
    case 0x94ec30: f94ec30::lift_94ec30(cpu); return;
    default: liftBadTarget(0x1427f0,liftCode(routine));
    }
}

void TaskReleaseCall(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0x162b9d0: ff7a350::f162b9d0(cpu); return;
    case 0xcd3dc0: ff7a350::fcd3dc0(cpu); return;
    case 0x1642ab0: ff7a350::f1642ab0(cpu); return;
    case 0x15d5590: ff7a350::f15d5590(cpu); return;
    default: liftBadTarget(0x165c0a0,liftCode(routine));
    }
}

void VehicleTaskState(LiftCpu& cpu) {fdd2140::lift_16d5790(cpu);}
void SeatedTaskState(LiftCpu& cpu) {fdd2140::lift_16d8e20(cpu);}
void SeatedTaskCall(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0x16d9b20: fdd2140::lift_16d9b20(cpu);return;
    case 0x16db300: fdd2140::lift_16db300(cpu);return;
    case 0x16db600: fdd2140::lift_16db600(cpu);return;
    case 0x16e3610: fdd2140::lift_16e3610(cpu);return;
    case 0x16e36a0: fdd2140::lift_16e36a0(cpu);return;
    case 0x16e7d50: fdd2140::lift_16e7d50(cpu);return;
    case 0x16e3310: fdd2140::lift_16e3310(cpu);return;
    case 0x16e40e0: fdd2140::lift_16e40e0(cpu);return;
    case 0x15d1e30: fdd2140::lift_15d1e30(cpu);return;
    case 0x15f0a0: fdd2140::lift_15f0a0(cpu);return;
    case 0x164e20: fdd2140::lift_164e20(cpu);return;
    case 0x16e64a0: fdd2140::lift_16e64a0(cpu);return;
    case 0xe8de40: fdd2140::lift_e8de40(cpu);return;
    case 0xe89bb0: fdd2140::lift_e89bb0(cpu);return;
    case 0x16d3980: fdd2140::lift_16d3980(cpu);return;
    case 0x16d3750: fdd2140::lift_16d3750(cpu);return;
    case 0xde87f0: fdd2140::lift_de87f0(cpu);return;
    case 0xdf5670: fdd2140::lift_df5670(cpu);return;
    case 0xe2c940: fdd2140::lift_e2c940(cpu);return;
    case 0xbaa430: fdd2140::lift_baa430(cpu);return;
    case 0x1b806f0: fdd2140::f1b806f0(cpu);return;
    case 0x6d80e0: fdd2140::lift_6d80e0(cpu);return;
    case 0x4f0c30: fdd2140::lift_4f0c30(cpu);return;
    case 0x5b7a60: fdd2140::lift_5b7a60(cpu);return;
    case 0x1b60c10: fdd2140::lift_1b60c10(cpu);return;
    case 0x1bb0: fdd2140::lift_1bb0(cpu);return;
    case 0x162d430: fdd2140::lift_162d430(cpu);return;
    case 0x162d380: fdd2140::lift_162d380(cpu);return;
    default: liftBadTarget(0x16d8e20,liftCode(routine));
    }
}
void SeatedTaskStartup(LiftCpu& cpu) {fdd2140::lift_16d9240(cpu);}
void InstallTaskChild(LiftCpu& cpu) {fdd2140::lift_cd45e0(cpu);}

void PopulationSlotAllocate(LiftCpu& cpu) {ff7a350::f1e700f0(cpu);}

void FragmentChildEnabled(LiftCpu& cpu) {ff03890::fff1b00(cpu);}

void PedIntelligenceInit(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xd69050: fd69050::lift_d69050(cpu); return;
    case 0xd4e8d0: fd69050::lift_d4e8d0(cpu); return;
    default: liftBadTarget(0xd69070,liftCode(routine));
    }
}

void PopulationLodResize(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xd93a80: fd93a80::lift_d93a80(cpu); return;
    case 0xf64d50: fd93a80::lift_f64d50(cpu); return;
    default: liftBadTarget(0xd93a72,liftCode(routine));
    }
}

void VehicleIntelligenceInit(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xf781a0: ff781a0::lift_f781a0(cpu); return;
    case 0xf66600: ff781a0::lift_f66600(cpu); return;
    case 0xf781e0: ff781a0::lift_f781e0(cpu); return;
    default: liftBadTarget(0xf781b9,liftCode(routine));
    }
}

void PopulationConfigInit(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xd6a5a0: fd6a5a0::lift_d6a5a0(cpu); return;
    case 0x13b9040: fd6a5a0::lift_13b9040(cpu); return;
    default: liftBadTarget(0xd6a5bd,liftCode(routine));
    }
}

void VehicleAIStep(uint64_t rsp, uint64_t vehicle, uint64_t rdx, float dt) {
    fdd2140::liftedVehicleAI(rsp, reinterpret_cast<const void*>(vehicle), rdx, dt);
}
void VehicleAIStep(LiftCpu& cpu) { fdd2140::lift_dd2140(cpu); }

void DeferredDrain(uint64_t rsp) { ff7a350::liftedDeferredDrain(rsp); }
void VehicleControls(uint64_t rsp, uint64_t task, uint64_t item) {
  ff7a350::liftedVehicleControls(rsp, reinterpret_cast<const void*>(task), reinterpret_cast<const void*>(item));
}

void VehiclePopulation(uint64_t rsp) { ff03890::liftedVehiclePopulation(rsp); }

void PedPopulation(uint64_t rsp) { fd6a9d0::liftedPedPopulation(rsp); }
void PedAIStep(uint64_t rsp, uint64_t ped, uint64_t rdx, float dt) {
  f1b64bf0::liftedPedAI(rsp, reinterpret_cast<const void*>(ped), rdx, dt);
}
uint64_t VehicleCreate(uint64_t rsp, uint64_t factory, uint64_t model, uint64_t r8, uint64_t r9) {
  return ff03890::liftedVehicleCreate(rsp, reinterpret_cast<const void*>(factory), reinterpret_cast<const void*>(model),
                                      r8, r9);
}

}  // namespace tse::traffic
