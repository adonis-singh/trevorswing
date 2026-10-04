// AssetManagerBase2961410 gathers real pending records into FileSystem2a42210's request arrays.
#pragma once
#include <cstdint>

namespace msm2::actor {
struct AssetQueueState {
    const uint8_t& enabled; //baa0ee4, actual startup admission flag
    const uint32_t& sequence; //baa0ed0, reread after each emitted AssetId store
};
struct AssetQueueServices {
    virtual ~AssetQueueServices()=default;
    //Return the actual output object pointer; the parent reads its first u64.
    virtual void* EventBankIdentity(void* output)=0; //2d54730
    virtual void* LocalizationIdentity(void* output)=0; //2adc1e0
};
void GatherAssetLoads(void* manager,uint16_t* count,void* assetIds,void* requests,
                      uint16_t* consumerCount,void* consumerIndices,void* consumers,
                      const AssetQueueState&,AssetQueueServices&); //2961410; arrays/extent owned by caller
}
