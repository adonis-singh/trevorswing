#include "protection.h"
#include "../core/lifted/crt.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
#include "../core/lifted/runtime.h"
thread_local ProtectionServices* services=nullptr;
uint64_t G(uint64_t rva) {return gtaAddr(rva);}
uint64_t liftCode(uint64_t pointer) {return pointer-kGtaImageBase;}
[[noreturn]] void liftBadTarget(uint64_t site,uint64_t target) {
    throw std::logic_error("boot: protection target "+std::to_string(target)+" at "+std::to_string(site)+" is required");
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    throw std::logic_error("boot: protection instruction "+std::to_string(rva)+" is not covered");
}
uint64_t liftRdtsc() {
    const auto slot=rd<uint32_t>(G(0x54fac));
    if(slot!=0x310f9090&&slot!=0x9090310f)
        throw std::logic_error("boot: protection RDTSC slot is not decrypted");
    return services->timestampCounter();
}
// Zoneguard self-decodes two distinct four-byte RDTSC slots before jumping there.
void zoneRdtsc(LiftCpu& cpu,uint64_t rva) {
    if(rd<uint16_t>(G(rva))!=0x310f)
        throw std::logic_error("boot: zone protection RDTSC slot is not decrypted");
    const auto stamp=services->timestampCounter();
    cpu.g[0]=uint32_t(stamp);cpu.g[2]=stamp>>32;
}
template<class T>T protectionRead(uint64_t address) {
    if(address>=0x7ffe0000&&address<0x7ffe1000) {
        if constexpr(sizeof(T)==4)if(address==0x7ffe0014)return T(services->systemTimeLow());
        throw std::logic_error("boot: unmeasured shared-page protection read");
    }
    return rd<T>(address);
}
bool cycleContinuation(LiftCpu& cpu,uint64_t target) {
    if(target!=0x5906b63&&target!=0x1a6db12)return false;
    CallbackRegisters state;
    std::memcpy(state.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(state.gpr.data(),cpu.g,sizeof cpu.g);
    const auto stack=cpu.g[4];
    services->continuation(uint32_t(target),state);
    if(target==0x5906b63&&state.gpr[4]!=stack)throw std::logic_error("boot: protection continuation changed its entry stack");
    std::memcpy(cpu.x,state.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,state.gpr.data(),sizeof cpu.g);
    return true;
}
#define rd protectionRead
#include "protection.inc"
#undef rd
}
void populationCycleEntry(CallbackRegisters& registers,ProtectionServices& provider) {
    if(!provider.systemTimeLow||!provider.timestampCounter||!provider.continuation)
        throw std::logic_error("boot: protection clocks/controller are not bound");
    struct Restore {ProtectionServices* prior;~Restore(){services=prior;}} restore{services};
    services=&provider;
    LiftCpu cpu;std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    fd8c8c0::lift_d8c8c0(cpu);
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
}
// Originald90a30 saves its own0x48 outer frame before13eb36 chooses1a6db12.
void populationZoneEntry(CallbackRegisters& registers,ProtectionServices& provider) {
    if(!provider.systemTimeLow||!provider.timestampCounter||!provider.continuation||!provider.processEnvironmentBlock)
        throw std::logic_error("boot: zone protection clocks/PEB/controller are not bound");
    struct Restore {ProtectionServices* prior;~Restore(){services=prior;}} restore{services};
    services=&provider;
    LiftCpu cpu;std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    fd8c8c0::lift_d90a30(cpu);
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
}
} // namespace tse::boot
