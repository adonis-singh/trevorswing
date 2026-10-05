// FileSystem2a42210: borrowed live request/state; submission does not complete an Actor load.
#pragma once
#include "msm2/archive_lookup.h"
#include "msm2/scratch.h"

namespace msm2::assets {
struct AssetLoadRequestState {
    const uint8_t& workerBucket;           //9f0d860; only bucket0 storage is initialized by this parent.
    const ArchiveLanguageState& languages;
    const uint64_t& localizationIdentity; //bb8ef60, distinct from ArchiveLanguageState::localizedAsset.
    uint32_t& sequence;                   //bb8ef5c, incremented before priority/timing reads.
    void* commitBuffer;                   //bb8ee98, native bucket stride0x68.
    void* const* workers;                 //bb8ef50, live vf19 worker pointers.
};
struct AssetLoadRequestServices {
    virtual ~AssetLoadRequestServices()=default;
    virtual void BeginScratch(scratch::Scope&)=0;  //2af35f0, actual current allocator.
    virtual void EndScratch(scratch::Scope&)=0;    //2af3660; normal exits only.
    virtual void* AllocateTransient(uint64_t bytes,uint64_t alignment,uint64_t flags)=0; //2af4500.
    virtual void* Reserve(void* buffer,uint32_t bytes,uint32_t flags,uint8_t wait)=0;    //3134810.
    virtual void Copy(void* destination,const void* source,uint64_t bytes)=0;            //506fbf9.
    virtual void QueryPerformanceCounter(int64_t& output)=0; //raw return ignored; output required.
    virtual double PerformanceFrequency()=0;                //315b160, actual cached provider.
    virtual void Commit(void* buffer,uint32_t bytes)=0;      //3134510.
    virtual void NotifyWorker(const void* vtable,void* worker)=0; //the live worker's vf19 (+98); its vtable is an identity.
};
//56B request: pointers0/8/10/18/20, counts28/2a/2c, priority30, flags34.
uint8_t RequestAssetLoads(const void* request56,const AssetLoadRequestState&,AssetLoadRequestServices&);
}
