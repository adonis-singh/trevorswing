// Native31d2320/31cd810/31dcbe0 graphics allocation owner and31dba20 budget history.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::graphics {
struct GpuOwnerServices {
    virtual ~GpuOwnerServices()=default;
    virtual void* AllocateObject(uint64_t bytes)=0;  //30f7460, actual tracked object allocation
    virtual int64_t PerformanceFrequency()=0;  //50613b6
    virtual int64_t PerformanceCounter()=0;  //50613b0
    [[noreturn]] virtual void DivisionFault()=0;
    virtual int32_t QueryInterface(void* object,uint32_t iidRva,void** output)=0;
    virtual int32_t Architecture(void* device,uint32_t feature,std::span<uint8_t,16> output)=0;  //device vf13
    virtual void Warning(const char* domain,const char* message)=0;  //3175fd0 logger vf9
    virtual void InitializeCriticalSection(void* section)=0;  //529a480
    [[noreturn]] virtual void InvalidParameter()=0;  //529b9b0
    virtual int32_t MemoryBudget(void* adapter,uint32_t node,uint32_t segment,
                                 std::span<uint8_t,32> output)=0;  //adapter vf14
    virtual int32_t CreateFence(void* device,uint64_t value,uint32_t flags,
                                uint32_t iidRva,void** output)=0;  //device vf36
};
//Output extent is1ab8B; constructor leaves native padding and OS lock storage untouched.
void* ConstructGpuOwner(void* owner,GpuOwnerServices&);  //31cd810
void* CreateGpuOwner(GpuOwnerServices&);  //31d2320, zero allocation before construction
int32_t InitializeGpuOwner(void* owner,void* device,void* adapter,GpuOwnerServices&);  //31dcbe0
//Budget history extent67cB, including live adapter output copies and actual counter timestamp.
void InitializeGpuBudget(void* history,void* adapter,uint32_t segment,uint32_t node,
                         GpuOwnerServices&);  //31dba20, NULL adapter preserves every byte
uint64_t GpuCounterNanoseconds(GpuOwnerServices&);  //2a4ee20 and31dbce1 conversion
}  //namespace msm2::graphics
