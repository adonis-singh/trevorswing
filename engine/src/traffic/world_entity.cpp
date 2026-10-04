// Native world entity callbacks/regions/init and live population budgets; lift_world.sh/lift_pools.sh.
#include "tse/world_process.h"
#include "tse/traffic.h"
#include "tse/native_teb.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {
#include "lifted/world_entity.inc"
#include "lifted/world_init.inc"
#include "lifted/world_list.inc"
#include "lifted/world_helpers.inc"
#include "lifted/population_tuning.inc"
#include "lifted/population_cycle_phase.inc"
#include "lifted/population_zone_phase.inc"
}

void WorldEntityCallback(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0xc7f350:fc7f560::lift_c7f350(cpu);return;
    case 0xc7f370:fc7f560::lift_c7f370(cpu);return;
    case 0xc7f5d0:fc7f560::lift_c7f5d0(cpu);return;
    case 0xc7f7e0:fc7f560::lift_c7f7e0(cpu);return;
    case 0xc7f560:fc7f560::lift_c7f560(cpu);return;
    case 0xc7f580:fc7f560::lift_c7f580(cpu);return;
    case 0xc7f5a0:fc7f560::lift_c7f5a0(cpu);return;
    case 0xc7f6b0:fc7f560::lift_c7f6b0(cpu);return;
    case 0xc7f780:fc7f560::lift_c7f780(cpu);return;
    case 0xc7f7a0:fc7f560::lift_c7f7a0(cpu);return;
    case 0xc7f940:fc7f560::lift_c7f940(cpu);return;
    case 0xc7f950:fc7f560::lift_c7f950(cpu);return;
    default:liftBadTarget(0xfed690,liftCode(target));
    }
}


void PopulationCyclePhase(LiftCpu& cpu) {f5906b63::lift_5906b63(cpu);}
void PopulationZonePhase(LiftCpu& cpu) {f1a6db12::lift_1a6db12(cpu);}
void PopulationZoneBounds(LiftCpu& cpu) {fd8cd20::lift_d90c50(cpu);}
void PopulationTuning(LiftCpu& cpu) {fd8cd20::lift_d8cd20(cpu);}
void PopulationEntryFlags(LiftCpu& cpu) {fd8cd20::lift_1332470(cpu);}
void InitializeWorld(LiftCpu& cpu) {fc4f210::lift_c4f210(cpu);}
void InitializePopulationResource(LiftCpu& cpu) {fd8cd20::lift_d8cb20(cpu);}
void ResetPopulationModelFlags(LiftCpu& cpu) {fd8cd20::lift_d90100(cpu);}
void ParsePopulationResource(LiftCpu& cpu) {fd8cd20::lift_9398e0(cpu);}
void CreatePopulationParserContext(LiftCpu& cpu) {fd8cd20::lift_939940(cpu);}
void ApplyPopulationModelResource(LiftCpu& cpu) {fd8cd20::lift_d8c030(cpu);}
void CachePopulationModelResource(LiftCpu& cpu) {fd8cd20::lift_d902b0(cpu);}
void PopulationSchedule(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0xd8b2e0:fd8cd20::lift_d8b2e0(cpu);return;
    case 0xd8aaa0:fd8cd20::lift_d8aaa0(cpu);return;
    case 0xd8aea0:fd8cd20::lift_d8aea0(cpu);return;
    case 0xd8bc30:fd8cd20::lift_d8bc30(cpu);return;
    case 0xdad750:fd8cd20::lift_dad750(cpu);return;
    case 0xdad890:fd8cd20::lift_dad890(cpu);return;
    case 0xdadc20:fd8cd20::lift_dadc20(cpu);return;
    case 0xd90520:fd8cd20::lift_d90520(cpu);return;
    case 0xd905e0:fd8cd20::lift_d905e0(cpu);return;
    default:liftBadTarget(0xd8b2e0,liftCode(target));
    }
}
void PopulationResourceList(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0xdadfa0:fd8cd20::lift_dadfa0(cpu);return;
    case 0xdae240:fd8cd20::lift_dae240(cpu);return;
    case 0xd8a890:fd8cd20::lift_d8a890(cpu);return;
    default:liftBadTarget(0xd8c030,liftCode(target));
    }
}
void WorldList(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0x9412e0:f9412e0::lift_9412e0(cpu);return;
    case 0x940940:f9412e0::lift_940940(cpu);return;
    case 0x1597e0:f9412e0::lift_1597e0(cpu);return;
    case 0x93e670:f9412e0::lift_93e670(cpu);return;
    case 0x159880:f9412e0::lift_159880(cpu);return;
    case 0x15a180:f9412e0::lift_15a180(cpu);return;
    case 0x159a90:f9412e0::lift_159a90(cpu);return;
    case 0x15d270:f9412e0::lift_15d270(cpu);return;
    case 0xdae3e0:f9412e0::lift_dae3e0(cpu);return;
    case 0xdae510:f9412e0::lift_dae510(cpu);return;
    default:liftBadTarget(0xc4f210,liftCode(target));
    }
}
void WorldEntityHelper(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0x787030:f787030::lift_787030(cpu);return;
    case 0xc1f7a0:f787030::lift_c1f7a0(cpu);return;
    case 0x15c6d30:f787030::lift_15c6d30(cpu);return;
    case 0xe153e0:f787030::lift_e153e0(cpu);return;
    case 0xc6fd40:f787030::lift_c6fd40(cpu);return;
    case 0xc67000:f787030::lift_c67000(cpu);return;
    case 0x93b6e0:f787030::lift_93b6e0(cpu);return;
    case 0xc10830:f787030::lift_c10830(cpu);return;
    case 0x1109390:f787030::lift_1109390(cpu);return;
    case 0x20e7a30:f787030::lift_20e7a30(cpu);return;
    case 0xa84250:f787030::lift_a84250(cpu);return;
    case 0xa9c120:f787030::lift_a9c120(cpu);return;
    case 0xa87520:f787030::lift_a87520(cpu);return;
    case 0xa839b0:f787030::lift_a839b0(cpu);return;
    case 0xa83ae0:f787030::lift_a83ae0(cpu);return;
    case 0xa83720:f787030::lift_a83720(cpu);return;
    case 0xa83d40:f787030::lift_a83d40(cpu);return;
    case 0x1fabd50:f787030::lift_1fabd50(cpu);return;
    case 0x1fac130:f787030::lift_1fac130(cpu);return;
    case 0x1f9ce90:f787030::lift_1f9ce90(cpu);return;
    case 0x1fabc80:f787030::lift_1fabc80(cpu);return;
    case 0xa9c140:f787030::lift_a9c140(cpu);return;
    case 0xa9be90:f787030::lift_a9be90(cpu);return;
    case 0x1fab540:f787030::lift_1fab540(cpu);return;
    case 0xa9a910:f787030::lift_a9a910(cpu);return;
    case 0xa76ed0:f787030::lift_a76ed0(cpu);return;
    case 0x20e7970:f787030::lift_20e7970(cpu);return;
    case 0x4831d0:case 0xf33740:case 0x1b849c0:EntityModelInfo(cpu,target);return;
    case 0x791610:EntityRegionIndex(cpu);return;
    case 0xc1ea30:WorldComponentQuery(cpu);return;
    case 0x975500:WorldComponentResource(cpu);return;
    default:liftBadTarget(0xc7f370,liftCode(target));
    }
}

} // namespace tse::traffic
