// Actual InitAllocator/Dynamic and Small/Large AssetHeap startup required by Actor resources.
#pragma once
#include "msm2/settings.h"
#include <memory>

namespace msm2::pool {struct Header;}
namespace tse {
class Msm2SettingsHost;
class Msm2Permanent;
class Msm2ActorHeaps {
public:
    // Borrowed settings/dispatch/backing outlive this owner and all Actor storage.
    explicit Msm2ActorHeaps(Msm2SettingsHost&);
    ~Msm2ActorHeaps();
    Msm2ActorHeaps(const Msm2ActorHeaps&)=delete;
    Msm2ActorHeaps& operator=(const Msm2ActorHeaps&)=delete;
    bool initialize(); //2af3fa0 through DynamicHeap return; later startup stages remain caller-owned.
    bool initializeAssets(); //2af4356..441b; caller first completes its configured Scratch stage.
    void* allocate(uint64_t bytes,const char* purpose,uint32_t alignment); //2af3e10 signed alignment.
    void release(void* allocation);
    void* allocateAsset(uint64_t bytes,const char* purpose,uint64_t alignment); //2af3750; actual Small/Large preference and retry.
    void releaseAsset(void* allocation); //2af3820; actual Small backing range selects the heap.
    uint64_t assetAllocationSize(void* allocation); //2af3890.
    uintptr_t assetRangeBegin() const;
    uintptr_t assetRangeEnd() const;
    Msm2Permanent& permanent();
    msm2::settings::Heap& dynamic();
    msm2::settings::Heap& smallAssets();
    msm2::settings::Heap& largeAssets();
    msm2::pool::Header& pool();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} //namespace tse
