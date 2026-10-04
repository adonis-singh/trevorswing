// AssetManagerBase2961410 gathers real pending records into FileSystem2a42210's request arrays.
#pragma once
#include <cstdint>
#include <span>
#include "msm2/scratch.h"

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
struct AssetSubmissionServices {
    virtual ~AssetSubmissionServices()=default;
    virtual void SubmitLoads(const void* request)=0; //2a42210; native return is ignored
};
struct AssetUpdateServices : AssetQueueServices,AssetSubmissionServices {
    virtual void BeginScratch(msm2::scratch::Scope&)=0; //2af35f0
    virtual void* AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags)=0; //2af4500
    virtual void EndScratch(msm2::scratch::Scope&)=0; //2af3660
};
//295e1e0: registered25 managers are reread after scratch/provider callbacks.
//The0x38-byte request borrows its four arrays only until SubmitLoads returns.
void UpdateAssetManagers(std::span<void* const,25> registered,const AssetQueueState&,AssetUpdateServices&);
}
