// 2af3fa0 first InitAllocator call and 2af4460 permanent allocations over real OS backing.
#pragma once
#include "msm2_memory.h"

namespace tse {
class Msm2Permanent {
public:
    // Header, live page globals, names and backing outlive this binding and its allocations.
    // The caller constructs the actual header; retained bytes are never reset here.
    Msm2Permanent(msm2::settings::LinearHeap& header,const msm2::settings::LinearHeapState& pages,Msm2Memory&);
    ~Msm2Permanent();
    Msm2Permanent(const Msm2Permanent&)=delete;
    Msm2Permanent& operator=(const Msm2Permanent&)=delete;
    bool Initialize(const char* installedInitAllocatorName);
    void* Allocate(uint64_t bytes,uint64_t alignment,const char* label);
    void Destroy();  // After all Actor/managers borrowing its storage have been destroyed.
    const msm2::settings::LinearHeap& header() const {return header_;}
private:
    msm2::settings::LinearHeap& header_;
    const msm2::settings::LinearHeapState pages_;
    Msm2Memory& memory_;
    bool initialized_=false;
};
} // namespace tse
