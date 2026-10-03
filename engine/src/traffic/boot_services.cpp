#include "tse/traffic_boot.h"
#include "boot.h"
#include "../core/lifted/runtime.h"

namespace tse::traffic {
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
} // namespace tse::traffic
