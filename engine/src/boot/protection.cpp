#include "protection.h"
#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/gta_image.h"
#include "tse/simd.h"
#include <cstring>
#include <bit>
#include <stdexcept>

namespace tse::boot {
void ZoneProtectionFlags::compare32(uint32_t left,uint32_t right) {
    const uint32_t result=left-right;
    constexpr uint64_t arithmetic=0x8d5;
    bits_=(bits_&~arithmetic)|uint64_t(left<right)|
        (uint64_t((std::popcount(uint8_t(result))&1)==0)<<2)|
        ((left^right^result)&0x10)|
        (uint64_t(result==0)<<6)|(uint64_t(result>>31)<<7)|
        (uint64_t(((left^right)&(left^result))>>31)<<11);
}
void ZoneProtectionFlags::push(uint64_t& rsp) const {
    const uint64_t pushed=bits_&~uint64_t(0x30000); // PUSHFQ clears RF/VM in its stack image.
    rsp-=8;std::memcpy(reinterpret_cast<void*>(rsp),&pushed,8);
}
namespace {
#include "../core/lifted/runtime.h"
thread_local ProtectionServices* services=nullptr;
thread_local ZoneProtectionFlags* zoneFlags=nullptr;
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
void zoneCompare(LiftCpu& cpu,bool& cf,bool& zf,bool& sf,bool& of,bool& pf) {
    zoneFlags->compare32(uint32_t(cpu.g[0]),uint32_t(cpu.g[2]));
    const auto bits=zoneFlags->value();cf=bits&1;zf=bits&0x40;sf=bits&0x80;
    of=bits&0x800;pf=bits&4;
}
void zonePushFlags(LiftCpu& cpu) {zoneFlags->push(cpu.g[4]);}
// Original IAT calls use boot's existing full-CPU import service. The generated
// CALL retains its native return-slot write; the service sees the real callee RSP.
void zoneImport(LiftCpu& cpu,uint64_t slot,uint64_t entryRsp) {
    CallbackRegisters state;
    std::memcpy(state.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(state.gpr.data(),cpu.g,sizeof cpu.g);
    runImportCallback(entryRsp,slot,state);
    if(state.gpr[4]!=entryRsp)
        throw std::logic_error("boot: zone import changed its entry stack");
    state.gpr[4]=cpu.g[4];
    std::memcpy(cpu.x,state.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,state.gpr.data(),sizeof cpu.g);
}
// The late call uses GetProcAddress's real metadata identity, not an IAT slot.
void zoneExport(LiftCpu& cpu,uint64_t target,uint64_t entryRsp) {
    CallbackRegisters state;
    std::memcpy(state.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(state.gpr.data(),cpu.g,sizeof cpu.g);
    runExportCallback(entryRsp,target,state);
    if(state.gpr[4]!=entryRsp)
        throw std::logic_error("boot: zone export changed its entry stack");
    state.gpr[4]=cpu.g[4];
    std::memcpy(cpu.x,state.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,state.gpr.data(),sizeof cpu.g);
}
template<class T>T protectionRead(uint64_t address) {
    // GS:60 is the required process provider, outside the default TLS-only TEB.
    if constexpr(sizeof(T)==8)if(address==reinterpret_cast<uint64_t>(::tse::nativeTeb())+0x60) {
        if(!services->processEnvironmentBlock)
            throw std::logic_error("boot: protection PEB provider is not bound");
        const uint64_t pointer=services->processEnvironmentBlock();
        T value;std::memcpy(&value,&pointer,sizeof value);return value;
    }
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
    if(!provider.systemTimeLow||!provider.timestampCounter||!provider.continuation||!provider.processEnvironmentBlock||!provider.processorFlags)
        throw std::logic_error("boot: zone protection clocks/PEB/flags/controller are not bound");
    ZoneProtectionFlags flags(provider.processorFlags());
    struct Restore {ProtectionServices* prior;ZoneProtectionFlags* priorFlags;
        ~Restore(){services=prior;zoneFlags=priorFlags;}} restore{services,zoneFlags};
    zoneFlags=&flags;
    services=&provider;
    LiftCpu cpu;std::memcpy(cpu.x,registers.xmm.data(),sizeof cpu.x);
    std::memcpy(cpu.g,registers.gpr.data(),sizeof cpu.g);
    fd8c8c0::lift_d90a30(cpu);
    std::memcpy(registers.xmm.data(),cpu.x,sizeof cpu.x);
    std::memcpy(registers.gpr.data(),cpu.g,sizeof cpu.g);
}
} // namespace tse::boot
