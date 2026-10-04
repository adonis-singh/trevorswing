#include "tse/vehicle_boot.h"
#include "../boot/boot.h"
#include "../core/lifted/runtime.h"
#include <array>
#include <cstring>
#include <utility>

extern "C" {
void lift_165d590(LiftCpu&);
void lift_166e2f0(LiftCpu&);
void lift_1670b10(LiftCpu&);
void lift_1670bd0(LiftCpu&);
void lift_168e950(LiftCpu&);
void lift_16952f0(LiftCpu&);
void lift_1695d20(LiftCpu&);
void lift_164fa10(LiftCpu&);
void lift_165c0a0(LiftCpu&);
void lift_16f7b50(LiftCpu&);
void lift_1647000(LiftCpu&);
void lift_16d6950(LiftCpu&);
void lift_16d4100(LiftCpu&);
void lift_16f2a10(LiftCpu&);
void lift_16d6ea0(LiftCpu&);
void lift_16d4200(LiftCpu&);
void lift_133ced0(LiftCpu&);
void lift_16d7130(LiftCpu&);
void lift_16e0140(LiftCpu&);
void lift_16d5c20(LiftCpu&);
void lift_16df820(LiftCpu&);
void lift_16d5bf0(LiftCpu&);
void lift_16d43c0(LiftCpu&);
void lift_16df240(LiftCpu&);
void lift_16d5ba0(LiftCpu&);
void lift_6d58b0(LiftCpu&);
void lift_6d6340(LiftCpu&);
void lift_1337d50(LiftCpu&);
void lift_134b400(LiftCpu&);
void lift_db8a00(LiftCpu&);
void lift_dbbf90(LiftCpu&);
void lift_ddd700(LiftCpu&);
void lift_ddd050(LiftCpu&);
void lift_ea58a0(LiftCpu&);
void lift_e0ad80(LiftCpu&);
void lift_df1920(LiftCpu&);
void lift_f27cf0(LiftCpu&);
void lift_13662f0(LiftCpu&);
}
namespace tse::veh {
namespace {
constexpr std::array<uint32_t,68> roots{0x165d590,0x166e2f0,0x1670b10,0x1670bd0,0x168e950,0x16952f0,0x1695d20,0x164fa10,0x165c0a0,0x16f7b50,0x1647000,0x16d6950,0x16d4100,0x16f2a10,0x16d6ea0,0x16d4200,0x16d5790,0xcd45e0,0x16d8e20,0x16d9240,0x133ced0,0x16d9b20,0x16db300,0x16db600,0x16e3610,0x16e36a0,0x16e7d50,0x16e3310,0x16e40e0,0x15d1e30,0x15f0a0,0x164e20,0x16e64a0,0xe8de40,0xe89bb0,0x16d3980,0x16d3750,0xde87f0,0x162d430,0x162d380,0x16d7130,0x16e0140,0x16d5c20,0x16df820,0x16d5bf0,0x16d43c0,0x16df240,0x16d5ba0,0x6d58b0,0x6d6340,0x1337d50,0x134b400,0xdb8a00,0xdbbf90,0xddd700,0xddd050,0xea58a0,0xe0ad80,0xdf1920,0xf27cf0,0x13662f0,0xdf5670,0xe2c940,0xbaa430,0x1b806f0,0x6d80e0,0x4f0c30,0x5b7a60};
}
bool hasVehicleTask(uint64_t routine) {
    if(liftCode(routine)==0xcd50c0)return true; // Canonical boot task-list lookup; no callback override is installed.
    for(auto rva:roots)if(liftCode(routine)==rva)return true;
    return false;
}
void runVehicleTask(LiftCpu& cpu,uint64_t routine) {
    switch(liftCode(routine)) {
    case 0xcd50c0: {
        // Existing native boot body owns this16-instruction task-list query; preserve every register lane.
        boot::CallbackRegisters regs;
        std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
        boot::runCallback(cpu.g[4],routine,regs);
        std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);return;
    }
    case 0x165d590: lift_165d590(cpu);return;
    case 0x166e2f0: lift_166e2f0(cpu);return;
    case 0x1670b10: lift_1670b10(cpu);return;
    case 0x1670bd0: lift_1670bd0(cpu);return;
    case 0x168e950: lift_168e950(cpu);return;
    case 0x16952f0: lift_16952f0(cpu);return;
    case 0x1695d20: lift_1695d20(cpu);return;
    case 0x164fa10: lift_164fa10(cpu);return;
    case 0x165c0a0: lift_165c0a0(cpu);return;
    case 0x16f7b50: lift_16f7b50(cpu);return;
    case 0x1647000: lift_1647000(cpu);return;
    case 0x16d6950: lift_16d6950(cpu);return;
    case 0x16d4100: lift_16d4100(cpu);return;
    case 0x16f2a10: lift_16f2a10(cpu);return;
    case 0x16d6ea0: lift_16d6ea0(cpu);return;
    case 0x16d4200: lift_16d4200(cpu);return;
    case 0x16d5790: tse::traffic::VehicleTaskState(cpu);return;
    case 0xcd45e0: tse::traffic::InstallTaskChild(cpu);return;
    case 0x16d8e20: tse::traffic::SeatedTaskState(cpu);return;
    case 0x16d9240: tse::traffic::SeatedTaskStartup(cpu);return;
    case 0x133ced0: lift_133ced0(cpu);return;
    case 0x16d9b20:case 0x16db300:case 0x16db600:case 0x16e3610:case 0x16e36a0:case 0x16e7d50:case 0x16e3310:case 0x16e40e0:case 0x15d1e30:case 0x15f0a0:case 0x164e20:case 0x16e64a0:case 0xe8de40:case 0xe89bb0:case 0x16d3980:case 0x16d3750:case 0xde87f0:case 0x162d430:case 0x162d380:
        tse::traffic::SeatedTaskCall(cpu,routine);return;
    case 0x16d7130: lift_16d7130(cpu);return;
    case 0x16e0140: lift_16e0140(cpu);return;
    case 0x16d5c20: lift_16d5c20(cpu);return;
    case 0x16df820: lift_16df820(cpu);return;
    case 0x16d5bf0: lift_16d5bf0(cpu);return;
    case 0x16d43c0: lift_16d43c0(cpu);return;
    case 0x16df240: lift_16df240(cpu);return;
    case 0x16d5ba0: lift_16d5ba0(cpu);return;
    case 0x6d58b0: lift_6d58b0(cpu);return;
    case 0x6d6340: lift_6d6340(cpu);return;
    case 0x1337d50: lift_1337d50(cpu);return;
    case 0x134b400: lift_134b400(cpu);return;
    case 0xdb8a00: lift_db8a00(cpu);return;
    case 0xdbbf90: lift_dbbf90(cpu);return;
    case 0xddd700: lift_ddd700(cpu);return;
    case 0xddd050: lift_ddd050(cpu);return;
    case 0xea58a0: lift_ea58a0(cpu);return;
    case 0xe0ad80: lift_e0ad80(cpu);return;
    case 0xdf1920: lift_df1920(cpu);return;
    case 0xf27cf0: lift_f27cf0(cpu);return;
    case 0x13662f0: lift_13662f0(cpu);return;
    case 0xdf5670:case 0xe2c940:case 0xbaa430:case 0x1b806f0:case 0x6d80e0:case 0x4f0c30:case 0x5b7a60: tse::traffic::SeatedTaskCall(cpu,routine);return;
    default:liftBadTarget(0,routine);
    }
}
BootVehicleBindings::BootVehicleBindings(traffic::TrafficServices& services) : services_(services) {
    for(auto rva:roots) {
        const auto routine=G(rva);
        boot::ExternalCallback callback=[routine](boot::CallbackRegisters& registers) {
            LiftCpu cpu;
            static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
            std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
            std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
            runVehicleTask(cpu,routine);
            std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
            std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
        };
        if(rva==0x162d430 || rva==0x162d380)boot::setCallbackOverride(routine,std::move(callback));
        else boot::setExternalCallback(routine,std::move(callback));
    }
}
BootVehicleBindings::~BootVehicleBindings() {
    for(auto rva:roots) {
        if(rva==0x162d430 || rva==0x162d380)boot::setCallbackOverride(G(rva),{});
        else boot::setExternalCallback(G(rva),{});
    }
}
} // namespace tse::veh
