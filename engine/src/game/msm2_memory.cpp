#include "msm2_memory.h"
#include <limits>
#include <stdexcept>

namespace tse {
namespace {
thread_local std::error_code memoryError;
std::error_code Invalid() {return std::make_error_code(std::errc::invalid_argument);}
bool Access(uint32_t protection,MemoryAccess& access) {
    switch(protection) {
    case 2:access=MemoryAccess::ReadOnly;return true;
    case 4:access=MemoryAccess::ReadWrite;return true;
    case 0x404:access=MemoryAccess::WriteCombine;return true;
    default:return false;
    }
}
}
Msm2Memory::Msm2Memory(uint64_t nativePageBytes,uint64_t nativeLargePageBytes,Msm2MemoryDiagnostics& diagnostics)
    :nativePage_(nativePageBytes),nativeLargePage_(nativeLargePageBytes),diagnostics_(diagnostics) {
    for(const auto page:{nativePage_,nativeLargePage_}) {
        if(!page||(page&(page-1)))throw std::invalid_argument("MSM2 memory requires its actual page quanta");
        if(page%memory_.pageSize())throw std::system_error(std::make_error_code(std::errc::operation_not_supported),"MSM2 page quantum on this host");
    }
}
uint64_t Msm2Memory::hostPageSize() const {return memory_.pageSize();}
std::error_code Msm2Memory::hostError() {return memoryError;}
void* Msm2Memory::AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) {
    MemoryAccess access;
    if(!Access(protection,access)) {memoryError=Invalid();return nullptr;}
    if(type==0x2000) {
        if(address)throw std::logic_error("MSM2 reserve wrapper requires an unspecified address");
        const auto result=memory_.reserve(bytes,access);
        if(result.error)memoryError=result.error;
        return result.address;
    }
    if(type!=0x1000)throw std::logic_error("unported MSM2 virtual allocation type");
    if(address) {
        if(const auto error=memory_.commit(address,bytes,access)) {memoryError=error;return nullptr;}
        return reinterpret_cast<void*>(uintptr_t(address)&~uintptr_t(nativePage_-1));
    }
    // VirtualAlloc(MEM_COMMIT,NULL) obtains a fresh reservation. The native
    // commit wrapper still compares its returned address with the NULL input.
    const auto result=memory_.reserve(bytes,access);
    if(result.error) {memoryError=result.error;return nullptr;}
    if(const auto error=memory_.commit(result.address,bytes,access)) {
        if(const auto rollback=memory_.release(result.address))throw std::system_error(rollback,"MSM2 failed commit reservation release");
        memoryError=error;return nullptr;
    }
    return result.address;
}
int32_t Msm2Memory::FreeVirtual(void* address,uint64_t bytes,uint32_t type) {
    std::error_code error;
    if(type==0x4000) {
        if(!bytes) {
            const auto extent=memory_.reservationBytes(address);
            error=extent?memory_.decommit(address,*extent):Invalid();
        } else {
            const auto offset=uintptr_t(address)&uintptr_t(nativePage_-1);
            if(bytes>std::numeric_limits<uint64_t>::max()-offset)error=Invalid();
            else error=memory_.decommit(reinterpret_cast<void*>(uintptr_t(address)-offset),bytes+offset);
        }
    } else if(type==0x8000) {
        if(!address||bytes)error=Invalid();else error=memory_.release(address);
    } else throw std::logic_error("unported MSM2 virtual free type");
    if(error) {memoryError=error;return 0;}
    return 1;
}
uint32_t Msm2Memory::LastError() {return uint32_t(memoryError.value());}
void Msm2Memory::ReserveFailure(uint32_t bytes,const char* name,uint32_t error) {diagnostics_.ReserveFailure(bytes,name,error);}
void Msm2Memory::DecommitFailure(void* address,uint32_t bytes,uint32_t error) {diagnostics_.DecommitFailure(address,bytes,error);}
void Msm2Memory::ReleaseFailure(void* address,uint32_t error) {diagnostics_.ReleaseFailure(address,error);}
void Msm2Memory::DivisionFault() {diagnostics_.DivisionFault();throw std::logic_error("MSM2 division-fault provider returned");}
void Msm2Memory::AllocationFailure(void* callback,msm2::settings::LinearHeap& heap,const char* name,uint64_t bytes) {diagnostics_.AllocationFailure(callback,heap,name,bytes);}
void Msm2Memory::LogExhausted(const char* name) {diagnostics_.LogExhausted(name);}
void* Msm2Memory::Reserve(uint64_t page,uint64_t pages,uint32_t flags,const char* name) {return msm2::settings::ReserveMemoryPages(page,pages,flags,name,*this);}
bool Msm2Memory::Commit(void* address,uint64_t page,uint64_t pages,uint32_t flags,const char*) {return msm2::settings::CommitMemoryPages(address,page,pages,flags,*this);}
bool Msm2Memory::Decommit(void* address,uint64_t page,uint64_t pages,const char*) {return msm2::settings::DecommitMemoryPages(address,page,pages,*this);}
void Msm2Memory::Release(void* address,uint64_t,const char*) {msm2::settings::ReleaseMemoryPages(address,*this);}
void Msm2Memory::Diagnostic(const char* format,uint64_t first,uint64_t second) {diagnostics_.ArenaDiagnostic(format,first,second);}
bool Msm2Memory::Backing(msm2::settings::Heap&,uint32_t flags,void*& memory,uint64_t& bytes,uint64_t requested,const char* name) {
    const msm2::settings::LinearHeapState state{nativePage_,nativeLargePage_,nullptr};
    return msm2::settings::AllocateHeapBacking(flags,memory,bytes,requested,name,state,*this);
}
void Msm2Memory::FreeBacking(uint32_t flags,void* memory) {
    const msm2::settings::LinearHeapState state{nativePage_,nativeLargePage_,nullptr};
    msm2::settings::FreeHeapBacking(flags,memory,state,*this);
}
} // namespace tse
