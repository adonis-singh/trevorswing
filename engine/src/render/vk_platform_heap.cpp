#include "tse/platform_heap.h"
#include "tse/platform_memory.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace tse {
namespace {
#if !defined(_WIN32)
thread_local uint32_t heapError=0;
#else
struct LastError {
    uint32_t value=GetLastError();
    void restore()const{SetLastError(value);}
    void observe(){value=GetLastError();}
    ~LastError(){restore();}
};
#endif
void policy(bool supported){if(!supported)throw std::logic_error("private heap policy provider required");}
constexpr uint64_t alignment=16;
}
struct PlatformHeap::Impl {
#if defined(_WIN32)
    std::map<void*,bool> heaps;
#else
    struct Region {
        void* base;
        uint64_t bytes;
        std::map<uint64_t,uint64_t> available;
    };
    struct Allocation {
        uint64_t requested,extent,offset;Region* region;
        std::map<uint64_t,uint64_t>::node_type freeSpan;
    };
    struct Heap {
        std::vector<std::unique_ptr<Region>> regions;
        std::unordered_map<const void*,Allocation> allocations;
    };
    PlatformMemory memory;
    std::map<void*,std::unique_ptr<Heap>> heaps;
    bool grow(Heap& heap,uint64_t bytes) {
        const auto backing=memory.reserve(std::max(bytes,memory.pageSize()));
        if(!backing.address)return false;
        if(memory.commit(backing.address,backing.bytes)){memory.release(backing.address);return false;}
        try {
            auto region=std::make_unique<Region>();region->base=backing.address;region->bytes=backing.bytes;
            region->available.emplace(0,backing.bytes);heap.regions.push_back(std::move(region));
        }catch(...){memory.release(backing.address);throw;}
        return true;
    }
    void release(Heap& heap) {
        for(const auto& region:heap.regions){
            const auto error=memory.release(region->base);
            if(error)throw std::system_error(error,"private heap release");
        }
    }
#endif
    std::mutex mutex;
    auto& owned(void* handle) {
        auto it=heaps.find(handle);
        if(it==heaps.end())throw std::logic_error("live owned private heap required");
        return it->second;
    }
};
PlatformHeap::PlatformHeap():impl_(std::make_unique<Impl>()){}
PlatformHeap::~PlatformHeap() {
#if defined(_WIN32)
    for(const auto& [handle,unused]:impl_->heaps){(void)unused;HeapDestroy(handle);}
#endif
    // PlatformMemory releases every remaining owned region on other hosts.
}
uint32_t PlatformHeap::error() const {
#if defined(_WIN32)
    return GetLastError();
#else
    return heapError;
#endif
}
void PlatformHeap::setError(uint32_t value) {
#if defined(_WIN32)
    SetLastError(value);
#else
    heapError=value;
#endif
}
void* PlatformHeap::create(uint32_t flags,uint64_t initial,uint64_t maximum) {
    policy(!flags&&!maximum);
#if defined(_WIN32)
    LastError retained;
#endif
    std::lock_guard lock(impl_->mutex);
#if defined(_WIN32)
    retained.restore();auto handle=HeapCreate(flags,size_t(initial),size_t(maximum));retained.observe();
    if(!handle)return nullptr;
    try{impl_->heaps.emplace(handle,true);}catch(...){HeapDestroy(handle);retained.value=8;return nullptr;}
    return handle;
#else
    try {
        auto heap=std::make_unique<Impl::Heap>();
        if(!impl_->grow(*heap,initial)){setError(8);return nullptr;}
        auto* handle=heap.get();
        try{auto [it,inserted]=impl_->heaps.try_emplace(handle);(void)inserted;it->second=std::move(heap);}
        catch(...){if(heap)impl_->release(*heap);throw;}
        return handle;
    }catch(const std::bad_alloc&){setError(8);return nullptr;}
#endif
}
bool PlatformHeap::destroy(void* handle) {
#if defined(_WIN32)
    LastError retained;
#endif
    std::lock_guard lock(impl_->mutex);
    // Installed HeapDestroy(NULL) succeeds, unlike freeing a foreign handle.
    if(!handle)return true;
    auto& heap=impl_->owned(handle);
#if defined(_WIN32)
    (void)heap;retained.restore();const auto result=HeapDestroy(handle);retained.observe();if(!result)return false;
#else
    impl_->release(*heap);
#endif
    impl_->heaps.erase(handle);return true;
}
void* PlatformHeap::allocate(void* handle,uint32_t flags,uint64_t bytes) {
    policy(!(flags&~8u));
#if defined(_WIN32)
    LastError retained;
#endif
    std::lock_guard lock(impl_->mutex);auto& heap=impl_->owned(handle);
#if defined(_WIN32)
    (void)heap;retained.restore();auto p=HeapAlloc(handle,flags,size_t(bytes));retained.observe();return p;
#else
    if(bytes>uint64_t(std::numeric_limits<ptrdiff_t>::max())-alignment){setError(8);return nullptr;}
    const auto extent=(std::max(bytes,alignment)+alignment-1)&~(alignment-1);
    try {
        for(;;){
            for(const auto& region:heap->regions){
                for(auto it=region->available.begin();it!=region->available.end();++it){
                    if(it->second<extent)continue;
                    const auto offset=it->first,remaining=it->second-extent;
                    auto* p=static_cast<uint8_t*>(region->base)+offset;
                    // Prepare both bookkeeping entries before changing the live free span.
                    auto [allocation,inserted]=heap->allocations.emplace(p,Impl::Allocation{bytes,extent,offset,region.get(),{}});
                    (void)inserted;
                    try{if(remaining)region->available.emplace(offset+extent,remaining);}
                    catch(...){heap->allocations.erase(p);throw;}
                    allocation->second.freeSpan=region->available.extract(it);
                    allocation->second.freeSpan.mapped()=extent;
                    if(flags&8)std::memset(p,0,size_t(bytes));
                    return p;
                }
            }
            if(!impl_->grow(*heap,extent)){setError(8);return nullptr;}
        }
    }catch(const std::bad_alloc&){setError(8);return nullptr;}
#endif
}
bool PlatformHeap::free(void* handle,uint32_t flags,void* p) {
    policy(!flags);
    // RtlFreeHeap(NULL allocation) returns before inspecting the heap handle.
    if(!p)return true;
#if defined(_WIN32)
    LastError retained;
#endif
    std::lock_guard lock(impl_->mutex);auto& heap=impl_->owned(handle);
#if defined(_WIN32)
    (void)heap;retained.restore();const auto result=HeapFree(handle,flags,p);retained.observe();return result!=0;
#else
    const auto it=heap->allocations.find(p);
    if(it==heap->allocations.end())throw std::logic_error("live allocation from private heap required");
    auto& a=it->second;auto& available=a.region->available;
    auto inserted=available.insert(std::move(a.freeSpan)).position;
    if(inserted!=available.begin()) {
        auto previous=std::prev(inserted);
        if(previous->first+previous->second==inserted->first){previous->second+=inserted->second;available.erase(inserted);inserted=previous;}
    }
    auto next=std::next(inserted);
    if(next!=available.end()&&inserted->first+inserted->second==next->first){inserted->second+=next->second;available.erase(next);}
    heap->allocations.erase(it);return true;
#endif
}
uint64_t PlatformHeap::size(void* handle,uint32_t flags,const void* p) {
    policy(!flags);
#if defined(_WIN32)
    LastError retained;
#endif
    std::lock_guard lock(impl_->mutex);auto& heap=impl_->owned(handle);
#if defined(_WIN32)
    (void)heap;retained.restore();const auto result=HeapSize(handle,flags,p);retained.observe();return uint64_t(result);
#else
    const auto it=heap->allocations.find(p);
    if(it==heap->allocations.end())throw std::logic_error("live allocation from private heap required");
    return it->second.requested;
#endif
}
} // namespace tse
