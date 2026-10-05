// Installed heap callback identities routed to the checked backend; no executable mapping.
#pragma once
#include "msm2_memory.h"
#include "msm2/installed_image.h"
#include <functional>
#include <memory>

namespace tse {
// Borrowed native pool binding; its storage remains owned by the startup producer.
struct Msm2HeapPoolServices {
    virtual ~Msm2HeapPoolServices()=default;
    virtual void InitializePool(void*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t)=0;
    virtual void* PoolAllocate(void*,uint64_t)=0;
    virtual bool PoolFree(void*,void*)=0;
    virtual uint64_t PoolSize(void*,void*)=0;
};
//3131440..31540 delegate opaque private heaps to the actual platform provider.
struct Msm2PrivateHeapServices {
    virtual ~Msm2PrivateHeapServices()=default;
    virtual void* CreatePrivateHeap(uint32_t flags,uint64_t initialBytes,uint64_t maximumBytes)=0;
    virtual bool DestroyPrivateHeap(void* handle)=0;
    virtual void* AllocatePrivateHeap(void* handle,uint32_t flags,uint64_t bytes)=0;
    virtual bool FreePrivateHeap(void* handle,uint32_t flags,void* allocation)=0;
    virtual uint64_t PrivateHeapSize(void* handle,uint32_t flags,void* allocation)=0;
};
// Actual platform, pool and diagnostics remain owned by the runtime using the heap.
struct Msm2HeapServices {
    virtual ~Msm2HeapServices()=default;
    virtual void CriticalSection(void*,uint32_t,const char*,bool)=0;
    virtual void DeleteCriticalSection(void*)=0;
    virtual uint32_t ThreadId()=0;
    virtual void Lock(void*)=0;
    virtual void Unlock(void*)=0;
    virtual void* AllocateBookkeeping(void*,uint64_t,uint32_t,const char*)=0;
    virtual void InitializePool(void*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t)=0;
    virtual void* PoolAllocate(void*,uint64_t)=0;
    virtual bool PoolFree(void*,void*)=0;
    virtual uint64_t PoolSize(void*,void*)=0;
    virtual uint32_t Random()=0;
    virtual void Pattern(void*,uint64_t)=0;
    virtual void Failure(msm2::settings::Heap&,uint32_t)=0;
};
class Msm2Heap final : public msm2::settings::ConfiguredHeapEnv,public msm2::settings::HeapReallocationEnv {
public:
    // limitedMode/failed: the module statics a019448 (backend mode limit) and c1b1290 (allocation failure byte).
    // Borrowed statics, backing and services outlive every initialized heap.
    Msm2Heap(msm2::assets::InstalledImage&,uint32_t& limitedMode,uint8_t& failed,Msm2Memory&,Msm2HeapServices&);
    ~Msm2Heap();
    Msm2Heap(const Msm2Heap&)=delete;
    Msm2Heap& operator=(const Msm2Heap&)=delete;
    msm2::settings::HeapState heapState() const;
    msm2::settings::HeapAllocationState allocationState();
    uint32_t& limitedMode();  // a019448
    void setBudgetProvider(std::function<uint64_t(const char*)>);
    void bindPools(Msm2HeapPoolServices&); // One live startup owner, released after its heaps/pools.
    void unbindPools(Msm2HeapPoolServices&);
    void bindPrivateHeaps(Msm2PrivateHeapServices&); //Borrowed owner outlives every mode4 heap.
    void unbindPrivateHeaps(Msm2PrivateHeapServices&);
    void construct(msm2::settings::Heap&);  // Complete312bc80/30830c0; no allocation or provider call.
    void destroy(msm2::settings::Heap&);  //312c1b0/312c230; deferred frees, child, section, backend, clear.
    void destroyBackend(msm2::settings::Heap&);  // Backend vf1 only; caller retains outer heap lifecycle.
    uint64_t Reserve(void*,void*) override;
    void CriticalSection(void*,uint32_t,const char*,bool) override;
    uint32_t ThreadId() override;
    bool Initialize(void*,msm2::settings::Heap&,void*,uint64_t,uint32_t,uint64_t,uint64_t) override;
    bool InitializeBookkeeping(void*,msm2::settings::Heap&,void*,uint64_t,void*,uint64_t,uint64_t) override;
    void Snapshot(void*,msm2::settings::Heap&,std::span<uint8_t,72>) override;
    uint64_t Budget(const char*) override;
    void* AllocateBookkeeping(void*,uint64_t,uint32_t,const char*) override;
    void InitializePool(void*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t) override;
    void Lock(void*) override;
    void Unlock(void*) override;
    void* BackendAllocate(void*,msm2::settings::Heap&,uint64_t,const char*,uint64_t) override;
    void* BackendReallocate(void*,msm2::settings::Heap&,void*,uint64_t,const char*,uint64_t) override;
    void BackendFree(void*,msm2::settings::Heap&,void*) override;
    uint64_t BackendSize(void*,msm2::settings::Heap&,void*) override;
    bool BackendContains(void*,msm2::settings::Heap&,void*) override;
    void* PoolAllocate(void*,uint64_t) override;
    bool PoolFree(void*,void*) override;
    uint64_t PoolSize(void*,void*) override;
    uint32_t Random() override;
    void Pattern(void*,uint64_t) override;
    void Failure(msm2::settings::Heap&,uint32_t) override;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
