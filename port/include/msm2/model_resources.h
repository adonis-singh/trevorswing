// ModelManager startup at2653f0/2b20140; actual GPU/default-model services remain caller-owned.
#pragma once
#include "msm2/actor.h"
#include <span>

namespace msm2::actor {
struct ModelGpuSettings {
    const uint8_t& enabled;       //c144400, read after both record allocations
    const int32_t& prefix;        //c144420, native signed capacity
    const int32_t& budget;        //c144bc8, native signed subset budget
};
struct ModelAssetManagerServices : AssetStorageServices {
    virtual bool InitializeGpuRegistry(void* registry,int32_t stride,int32_t count,
                                      const char* purpose,void* initial,void* resource)=0;  //2c8a6e0
    virtual bool BuildDefaultModels()=0;  //2b04250; its result is ignored by2b20140
};
struct ModelGpuRegistryServices {
    virtual ~ModelGpuRegistryServices()=default;
    virtual bool CreateResource(void* graphics,const char* purpose,void* reuse,
                                std::span<const uint8_t,0x38> description,void* const* initial,
                                const void* clear,void* output)=0;  //2cdb260
    virtual const char* ProfileName()=0;     //3134290, actual TLS+c8
    virtual const char* ProfilePurpose()=0;  //31342b0, actual TLS+c0
    virtual void SetProfile(const char* name,const char* purpose)=0;  //31342d0
    virtual bool CreateShaderView(void* graphics,void* resource,const void* description,void* output)=0;  //2c6b3e0
    virtual bool CreateUnorderedView(void* graphics,void* resource,const void* description,void* output)=0;  //2c6b5d0
    virtual void Release(void* callback,void* resource)=0;  //actual resource vf2(+10)
    virtual void ClearUnorderedView(void* graphics,void* view,std::span<const uint32_t,4> values)=0;  //2c6af70
};
bool InitializeModelGpuRegistry(void* registry,int32_t stride,int32_t count,const char* purpose,
                                void* initial,void* resource,void* actualGraphics,ModelGpuRegistryServices&);  //2c8a6e0
struct ModelDefaultState {
    void* rayPlane;void* plane;void* sphere;void* torus;void* cube;void* decal;  //bd55640..bd55f00,each1c0B
    void* missing;void* error;  //bd560c0/bd56280, separate actual fallback records
    void* unitHeader;void* zeroHeader;  //bd55620/bd55600,32B each
    void* missingMaterial;void* errorMaterial;  //bd51480/bd51580, actual resource identities
};
struct ModelDefaultServices : AssetNameServices {
    //Native raw AL is accumulated; do not coerce a nonzero byte before the parent compares7.
    virtual uint8_t BuildPlane(void* record,float size,const char* purpose)=0;  //2b02280
    virtual uint8_t BuildSphere()=0;  //2b026d0
    virtual uint8_t BuildTorus()=0;   //2b032e0
    virtual uint8_t BuildCube()=0;    //2b002a0, writes actual cube in ModelDefaultState
    virtual uint8_t BuildDecal()=0;   //2b01460
    virtual void* AllocateAssetData(uint64_t bytes,const char* purpose,uint32_t flags)=0;  //2af3750
};
bool BuildDefaultModels(const ModelDefaultState&,ModelDefaultServices&);  //2b04250; geometry/real GPU children required
int32_t ConstructModelAssetManager(void* manager,const ActorAssetManagerStatic&,
                                  std::span<const uint8_t,16> bitmapConstants,
                                  ActorAssetManagerStaticServices&);  //2653f0;5336fb0 supplies raw constants
void InitializeModelRecord(void* record,const void* actualDefaultRecord);  //2b044b0;livebd55d40,0x1c0 bytes
bool InitializeModelAssetManager(void* manager,int32_t capacity,const ModelGpuSettings&,
                                 const void* actualDefaultRecord,ModelAssetManagerServices&);  //2b20140
}  // namespace msm2::actor
