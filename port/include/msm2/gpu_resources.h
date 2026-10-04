// Buffer descriptors consumed by ModelManager's CreateResource2cdb260.
#pragma once
#include <cstdint>
#include <span>

namespace msm2::gpu {
// Raw output extents are24/56/20 bytes. Unwritten output and padding are retained.
uint32_t BufferBindFlags(const void* resourceDescription);  //2c52950
void* BufferDescription(void* output,const void* resourceDescription);  //2c52af0
void* BufferResourceDescription(void* output,const void* bufferDescription);  //2cb0410
void* HeapProperties(void* output,const uint32_t* actualHeapType);  //2cb01c0
uint32_t BufferHeapType(uint32_t actualUsage);  //2cb09c0
struct BufferRealizationServices {
    virtual ~BufferRealizationServices()=default;
    virtual void* GpuDevice()=0;  //3175fe0, actual owned device context
    virtual void* AllocateGpu(void* device,std::span<const uint8_t,20> heap,uint32_t flags,
                              std::span<const uint8_t,56> description,uint32_t state,
                              const void* clear,int32_t kind,uint32_t userFlags)=0;  //31d26a0
    virtual int32_t Map(void* resource,uint32_t subresource,const void* range,void** output)=0;  //resource vf8
    virtual int32_t QueryResidencyDevice(void* graphics,void** output)=0;  //graphics+188 QueryInterface81216a0
    virtual int32_t ResidencyPriority(void* device,void* pageable,uint32_t priority)=0;  //device vf46
    virtual void LogResidencyFailure(int32_t result)=0;  //3175fd0 -> logger vf9
    virtual void NotifyDeviceFailure(int32_t result)=0;  //3175f20 -> vf49
    virtual void ReleaseResidencyDevice(void* device)=0;  //device vf2
    virtual void RegisterGpu(void* device,void* allocation,void* owner)=0;  //31e12d0
    virtual void UpdateGpu(void* device,void* allocation)=0;  //31dcb50
    virtual void CopyInitialResource(void* graphics,void* object,void* upload)=0;  //graphics+288 ->2cd9800
};
void RealizeBufferObject(void* resourceInterface,BufferRealizationServices&);  //2cd0b70
struct BufferReferenceServices {
    virtual ~BufferReferenceServices()=default;
    virtual void Destroy(void* object,uint32_t flags)=0;  //actual object vf11
};
uint32_t ReleaseBufferObject(void* object,BufferReferenceServices&);  //28f5380
struct BufferObjectTypes {
    void* deviceChild;void* resource;void* buffer;void* resourceInterface;void* bufferInterface;
};  //Installed vtable metadata, not executable function pointers.
struct BufferObjectServices {
    virtual ~BufferObjectServices()=default;
    virtual void* AllocateObject(uint64_t bytes)=0;  //30f7460
    virtual void* GpuDevice()=0;  //3175fe0, actual owned device context
    virtual void* AllocateGpu(void* device,std::span<const uint8_t,20> heap,uint32_t flags,
                              std::span<const uint8_t,56> description,uint32_t state,
                              const void* clear,int32_t kind,uint32_t userFlags)=0;  //31d26a0
    virtual int32_t Map(void* resource,uint32_t subresource,const void* range,void** output)=0;  //resource vf8
    virtual void Unmap(void* resource,uint32_t subresource,const void* range)=0;  //resource vf9
    virtual void Copy(void* destination,const void* source,uint64_t bytes)=0;  //506fbf9
    virtual uint32_t CompletionCounter(void* actualCounter)=0;  //31dab50
    virtual void* ReuseInfo(uint32_t kind,void* actualResource,void* destination)=0;  //2cb0940
    virtual void* ReuseGpu(void* device,void* info,std::span<const uint8_t,56> description,
                           uint32_t flags,const void* clear,uint32_t state,uint32_t userFlags)=0;  //31d0ef0
    virtual void RegisterGpu(void* device,void* allocation,void* owner)=0;  //31e12d0
    virtual void* LazyManager(void* actualGraphics)=0;  //actual graphics+9c8 owner, no fabricated header
    virtual void RegisterLazy(void* manager,void* interface)=0;  //2cda1e0
};
int32_t CreateBufferObject(void* actualGraphics,const void* description,const void* initialData,
                           void** output,void* reuse,const BufferObjectTypes&,BufferObjectServices&);  //2cd17e0
} //namespace msm2::gpu
