#include "tse/traffic_boot.h"
#include "boot.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {
constexpr std::array<uint32_t,11> populationCallbacks{0xf02a30,0x94ec30,0xd69050,0xd4e8d0,0xd6a5a0,
    0x13b9040,0xf781a0,0xf66600,0xf781e0,0xd93a80,0xf64d50};
LiftCpu nativeCpu(const boot::CallbackRegisters& registers) {
    LiftCpu cpu;
    static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
    std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    return cpu;
}
void storeCpu(boot::CallbackRegisters& registers,const LiftCpu& cpu) {
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
}
}
void BootTrafficServices::call(LiftCpu& cpu,uint64_t target,bool import) {
    boot::CallbackRegisters registers;
    static_assert(sizeof cpu.x==sizeof registers.xmm && sizeof cpu.g==sizeof registers.gpr);
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
    if(import)boot::runImportCallback(cpu.g[4],liftCode(target),registers);
    else boot::runCallback(cpu.g[4],target,registers);
    std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
}

BootPopulationBindings::BootPopulationBindings(TrafficServices& services) : services_(services) {
    for (uint32_t rva:populationCallbacks) {
        const auto routine=G(rva);
        boot::setExternalCallback(routine,[routine](boot::CallbackRegisters& registers) {
            auto cpu=nativeCpu(registers);
            if(liftCode(routine)==0xd69050 || liftCode(routine)==0xd4e8d0)PedIntelligenceInit(cpu,routine);
            else if(liftCode(routine)==0xd6a5a0 || liftCode(routine)==0x13b9040)PopulationConfigInit(cpu,routine);
            else if(liftCode(routine)==0xf781a0 || liftCode(routine)==0xf66600 || liftCode(routine)==0xf781e0)VehicleIntelligenceInit(cpu,routine);
            else if(liftCode(routine)==0xd93a80 || liftCode(routine)==0xf64d50)PopulationLodResize(cpu,routine);
            else PopulationJob(cpu,routine);
            storeCpu(registers,cpu);
        });
    }
}
BootPopulationBindings::~BootPopulationBindings() {
    for (uint32_t rva:populationCallbacks) boot::setExternalCallback(G(rva),{});
}
} // namespace tse::traffic
