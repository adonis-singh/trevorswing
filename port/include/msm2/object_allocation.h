//30f7460/30f74e0 and30f7a90: CRT object prefix and live SystemMemory accounting.
#pragma once
#include <cstdint>

namespace msm2::settings {
struct alignas(8) ObjectStatistics {uint8_t b[0x240];}; //c1b0e40, current+18/peak+120/total+228/thread+230/size+238
struct ObjectAllocationState {
    const void* configuration; //actual SystemMemorySettings c1c4858, relative array+0/count+8/enabled+28
    ObjectStatistics& statistics;
    const char* slopName;
    const char* unbudgetedName;
    const char* negativeFormat;
};
struct ObjectStatisticsServices {
    virtual ~ObjectStatisticsServices()=default;
    virtual void BudgetExceeded(void* callback,uint32_t index,const char* name,uint64_t peak,uint64_t budget)=0; //stats+8
    virtual void NegativeBalance(const char* format,const char* name)=0; //307e3b0
};
struct ObjectAllocationServices : ObjectStatisticsServices {
    virtual void* Malloc(uint64_t bytes)=0; //IAT529b758; null retains the native write fault
    virtual void Free(void*)=0; //IAT529b750, including null and non-prefix pointers
    virtual uint8_t TrackingSuppressed()=0; //actual module TLS+b8, read after Malloc/self-prefix write
};
struct ObjectStatisticsStartup : ObjectStatisticsServices {
    virtual const void* ModuleImage()=0; //GetModuleHandleA(NULL), readable PE headers
    virtual int32_t LowerCase(int32_t byte)=0; //3082490 consumes signed bytes through actual UCRT locale
    virtual void TrackingStart()=0; //3073ab0; native return-only implementation
    virtual void StartupCallback(void* callback)=0; //stats+10, only when nonnull
    const char* exeName;
    const char* threadsName;
    const char* initAllocatorName;
    const char* threadScratchName;
};
void RecordObjectAllocation(const char* name,uint64_t bytes,const ObjectAllocationState&,ObjectStatisticsServices&);
void* AllocateTrackedObject(uint64_t bytes,const ObjectAllocationState&,ObjectAllocationServices&);
void FreeTrackedObject(void* allocation,const ObjectAllocationState&,ObjectAllocationServices&);
void InitializeObjectStatistics(void* callback,const ObjectAllocationState&,ObjectStatisticsStartup&); //30f7670, all sections retained
} //namespace msm2::settings
