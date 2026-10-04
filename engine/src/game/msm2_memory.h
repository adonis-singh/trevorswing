// Runtime 3134* imports and permanent-heap services over owned physical backing.
#pragma once
#include "msm2/settings.h"
#include "tse/platform_memory.h"

namespace tse {
struct Msm2MemoryDiagnostics {
    virtual ~Msm2MemoryDiagnostics()=default;
    [[noreturn]] virtual void DivisionFault()=0;
    virtual void AllocationFailure(void* callback,msm2::settings::LinearHeap&,const char* name,uint64_t bytes)=0;
    virtual void LogExhausted(const char* name)=0;
    virtual void ReserveFailure(uint32_t bytes,const char* name,uint32_t error)=0;
    virtual void DecommitFailure(void* address,uint32_t bytes,uint32_t error)=0;
    virtual void ReleaseFailure(void* address,uint32_t error)=0;
    virtual void ArenaDiagnostic(const char* format,uint64_t first,uint64_t second)=0;
};
class Msm2Memory final : public msm2::settings::HeapPageEnv,public msm2::settings::LinearHeapBackingEnv,
                        public msm2::settings::HeapBackingEnv {
public:
    // Native page quantum comes from initialized source state. Physical backing
    // must support it; incompatible host pages fail explicitly at construction.
    Msm2Memory(uint64_t nativePageBytes,uint64_t nativeLargePageBytes,Msm2MemoryDiagnostics&);
    uint64_t hostPageSize() const;
    // Per-thread actual platform error, retained across successful calls. The
    // category remains available alongside the numeric native diagnostic field.
    static std::error_code hostError();
    void* AllocateVirtual(void*,uint64_t,uint32_t allocationType,uint32_t protection) override;
    int32_t FreeVirtual(void*,uint64_t,uint32_t freeType) override;
    uint32_t LastError() override;
    void ReserveFailure(uint32_t,const char*,uint32_t) override;
    void DecommitFailure(void*,uint32_t,uint32_t) override;
    void ReleaseFailure(void*,uint32_t) override;
    [[noreturn]] void DivisionFault() override;
    void AllocationFailure(void*,msm2::settings::LinearHeap&,const char*,uint64_t) override;
    void LogExhausted(const char*) override;
    void* Reserve(uint64_t page,uint64_t pages,uint32_t flags,const char* name) override;
    bool Commit(void*,uint64_t page,uint64_t pages,uint32_t flags,const char* name) override;
    bool Decommit(void*,uint64_t page,uint64_t pages,const char* name) override;
    void Release(void*,uint64_t page,const char* name) override;
    void Diagnostic(const char* format,uint64_t first,uint64_t second) override;
    bool Backing(msm2::settings::Heap&,uint32_t flags,void*& memory,uint64_t& bytes,
                 uint64_t requested,const char* name) override;
    void FreeBacking(uint32_t flags,void* memory) override;
private:
    PlatformMemory memory_;
    uint64_t nativePage_,nativeLargePage_;
    Msm2MemoryDiagnostics& diagnostics_;
};
} // namespace tse
