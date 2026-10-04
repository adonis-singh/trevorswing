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
int32_t ConstructModelAssetManager(void* manager,const ActorAssetManagerStatic&,
                                  std::span<const uint8_t,16> bitmapConstants,
                                  ActorAssetManagerStaticServices&);  //2653f0;5336fb0 supplies raw constants
void InitializeModelRecord(void* record,const void* actualDefaultRecord);  //2b044b0;livebd55d40,0x1c0 bytes
bool InitializeModelAssetManager(void* manager,int32_t capacity,const ModelGpuSettings&,
                                 const void* actualDefaultRecord,ModelAssetManagerServices&);  //2b20140
}  // namespace msm2::actor
