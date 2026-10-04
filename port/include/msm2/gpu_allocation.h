// GPU allocation/cache parent31d26a0; native pool/owner layouts remain caller-owned persistent state.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::graphics {
struct GpuAllocationServices {
    virtual ~GpuAllocationServices()=default;
    [[noreturn]] virtual void DivisionFault()=0;
    //Device vf25(+c8), including the actual returned pointer to {bytes,alignment}.
    virtual const void* AllocationInfo(void* callback,void* device,std::span<uint64_t,2> output,
                                       uint32_t nodeMask,uint32_t count,const void* description)=0;
    virtual uint8_t CanAllocate(void* callback,void* allocator,uint64_t blockBytes,uint64_t quantum,
                                uint64_t requiredBytes,uint64_t alignment)=0;  //allocator vf2(+10), rawAL
    virtual int32_t TryLock(void* pool)=0;  //TryEnterCriticalSection(pool)
    virtual void Lock(void* pool)=0;
    virtual void Unlock(void* pool)=0;
    virtual void* AllocateFromPool(void* pool,const void* description,uint32_t initialState,
                                  const void* clear,int32_t poolClass,uint32_t options)=0;  //31cf450
    virtual void* CreatePlaced(void* owner,void* heapProperties,uint32_t heapFlags,void* description,
                              uint32_t initialState,const void* clear,int32_t poolClass,uint32_t options)=0;  //31d1c90
    virtual void* CreateCommitted(void* owner,void* heapProperties,uint32_t heapFlags,void* description,
                                 uint32_t initialState,const void* clear,int32_t poolClass,uint32_t options)=0;  //31d17a0
};
int32_t SelectPoolClass(const void* heapProperties,const void* description,int32_t explicitClass);  //31d34e0
//Owner needs the original fields through1698, counts+e00 and eight-pointer rows+e60 per class.
//Heap properties may be NULL only on native paths that do not dereference them; descriptor is56B.
void* AllocateGpuResource(void* owner,const void* heapProperties,uint32_t heapFlags,const void* description,
                          uint32_t initialState,const void* clear,int32_t explicitClass,uint32_t options,
                          GpuAllocationServices&);  //31d26a0
}  //namespace msm2::graphics
