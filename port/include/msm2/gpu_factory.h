// Complete2cdb260 ModelManager resource-creation parent; graphics/native leaves remain explicit.
#pragma once
#include <cstdint>
#include <span>
namespace msm2::gpu {
struct ResourceFactoryServices {
    virtual ~ResourceFactoryServices()=default;
    virtual const void* ReuseDescription(void* output,void* resource)=0;  //2c54190, returned56B pointer
    virtual uint32_t FormatGroup(uint32_t format)=0;  //2c57850
    virtual void AddReference(void* resource)=0;  //actual reuse vf1
    virtual const char* ProfileName()=0;  //3134290
    virtual const char* ProfilePurpose()=0;  //31342b0
    virtual void SetProfile(const char* name,const char* purpose)=0;  //31342d0
    virtual const void* TextureDescription(uint32_t dimension,void* output,const void* description)=0;  //2c53950/2c53aa0/2c53c00
    virtual int32_t CreateTexture(uint32_t dimension,void* device,std::span<const uint8_t> description,
                                  const void* initial,void** output,void* reuse)=0;  //2cd4a10/aa0/b30
    virtual int32_t CreateBuffer(void* device,std::span<const uint8_t,24> description,
                                 const void* initial,void** output,void* reuse)=0;  //2cd17e0
    virtual void InvalidDimension()=0;  //307e3b0(8121f40), may return
    virtual const char* ResourceTypeName(int32_t dimension)=0;  //live9f5af08 array
    virtual void LogCreate(void* graphics,const char* operation,const char* type,int32_t result,void* resource)=0;  //2c6bed0
    virtual void LogFailure(int32_t result)=0;  //3175fd0/vf9("D3D", "%s failed...", "hr", result, result)
    virtual void NotifyDeviceFailure(int32_t result)=0;  //3175f20/vf49
};
bool CreateResource(void* graphics,const char* purpose,void* reuse,const void* description,
                    const void* initial,const void* clear,void** output,ResourceFactoryServices&);  //2cdb260
}  //namespace msm2::gpu
