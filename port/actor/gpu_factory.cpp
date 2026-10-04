#include "msm2/gpu_factory.h"
#include "msm2/gpu_resources.h"
#include <array>
#include <cstring>
namespace msm2::gpu {
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
}
bool CreateResource(void* graphics,const char* purpose,void* reuse,const void* description,
                    const void* initial,const void*,void** output,ResourceFactoryServices& services){
    const auto* input=static_cast<const uint8_t*>(description);
    if(reuse){
        std::array<uint8_t,56> local,storage;
        std::memcpy(local.data(),services.ReuseDescription(storage.data(),reuse),56);
        const bool same=Read<uint64_t>(local.data()+0x10)==Read<uint64_t>(input+0x10)&&Read<uint32_t>(local.data()+0x18)==Read<uint32_t>(input+0x18);
        const uint32_t requestedGroup=services.FormatGroup(Read<uint32_t>(input+0x24));
        const uint32_t existingGroup=services.FormatGroup(Read<uint32_t>(local.data()+0x24));
        if(same&&requestedGroup==existingGroup){services.AddReference(reuse);*output=reuse;return true;}
    }
    //Device identity is captured before any profile callback; descriptor remains live.
    void* const device=Read<void*>(graphics);
    const char* const priorName=services.ProfileName();const char* const priorPurpose=services.ProfilePurpose();
    services.SetProfile(purpose,"");
    const uint32_t dimension=Read<uint32_t>(input);
    int32_t result;
    if(dimension==1){
        std::array<uint8_t,24> converted;BufferDescription(converted.data(),description);
        result=services.CreateBuffer(device,converted,initial,output,reuse);
    }else if(dimension>=2&&dimension<=4){
        std::array<uint8_t,44> storage,converted;
        const uint32_t bytes=dimension==2?32:dimension==3?44:36;
        std::memcpy(converted.data(),services.TextureDescription(dimension,storage.data(),description),bytes);
        result=services.CreateTexture(dimension,device,std::span<const uint8_t>(converted.data(),bytes),initial,output,reuse);
    }else{
        if(!dimension)services.InvalidDimension();
        *output=nullptr;result=int32_t(0x80070057u);
    }
    services.LogCreate(graphics,"CreatePlacedResource",services.ResourceTypeName(Read<int32_t>(input)),result,*output);
    if(result<0){services.LogFailure(result);services.NotifyDeviceFailure(result);}
    const bool success=result==0;services.SetProfile(priorName,priorPurpose);return success;
}
}  //namespace msm2::gpu
