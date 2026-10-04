// MSM2 private backend3131440..3131510 requires HeapCreate/Alloc/Free/Size/Destroy.
#pragma once
#include <cstdint>
#include <memory>

namespace tse {
class PlatformHeap {
public:
    PlatformHeap();
    ~PlatformHeap();
    PlatformHeap(const PlatformHeap&)=delete;
    PlatformHeap& operator=(const PlatformHeap&)=delete;
    // The reached growable, serialized heap: Create flags0/max0; Alloc flags0/8;
    // Free/Size flags0. Other policies require a checked provider, never a fallback.
    void* create(uint32_t flags,uint64_t initialBytes,uint64_t maximumBytes);
    bool destroy(void* heap);
    void* allocate(void* heap,uint32_t flags,uint64_t bytes);
    bool free(void* heap,uint32_t flags,void* allocation);
    uint64_t size(void* heap,uint32_t flags,const void* allocation);
    // Installed Wine errors: successful calls retain the requesting thread's
    // error; allocation failure8. No heap size is inferred from malloc metadata.
    uint32_t error() const;
    void setError(uint32_t error);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace tse
