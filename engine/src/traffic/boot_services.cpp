#include "tse/traffic_boot.h"
#include "boot.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
namespace {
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

BootPopulationJobs::BootPopulationJobs(TrafficServices& services) : services_(services) {
    for (uint32_t rva:{0xf02a30,0x94ec30}) {
        const auto routine=G(rva);
        boot::setExternalCallback(routine,[routine](boot::CallbackRegisters& registers) {
            auto cpu=nativeCpu(registers);
            PopulationJob(cpu,routine);
            storeCpu(registers,cpu);
        });
    }
}
BootPopulationJobs::~BootPopulationJobs() {
    for (uint32_t rva:{0xf02a30,0x94ec30}) boot::setExternalCallback(G(rva),{});
}
} // namespace tse::traffic
