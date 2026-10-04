#include "msm2/asset_queue.h"
#include <cstring>

namespace msm2::actor {
namespace {
template<class T>T Read(const void* p,size_t offset=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T>void Write(void* p,size_t offset,T v){std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(uint64_t p){return reinterpret_cast<uint8_t*>(uintptr_t(p));}
}
void GatherAssetLoads(void* manager,uint16_t* count,void* assetIds,void* requests,
                      uint16_t* consumerCount,void* consumerIndices,void* consumers,
                      const AssetQueueState& state,AssetQueueServices& services){
    if(!Read<uint16_t>(manager,0xc0))return;
    uint16_t outputCount=Read<uint16_t>(count),produced=0,specialCount=Read<uint16_t>(consumerCount);
    bool all=true;
    int32_t position=0;uint64_t queueOffset=0;
    do {
        const uint16_t index=Read<uint16_t>(At(Read<uint64_t>(manager,0xb8)+queueOffset));
        const uint64_t consumer=Read<uint64_t>(At(Read<uint64_t>(manager,0xa0)+uint64_t(index)*8));
        auto* record=At(Read<uint64_t>(manager,0x40)+uint64_t(index)*Read<uint64_t>(manager,0x48));
        if(Read<uint8_t>(record)>1){
            bool admitted=true;
            if(!state.enabled){
                const uint64_t id=Read<uint64_t>(record,8);
                uint64_t eventOutput;
                const uint64_t eventId=Read<uint64_t>(services.EventBankIdentity(&eventOutput));
                if(id!=eventId){
                    const uint64_t nextId=Read<uint64_t>(record,8);
                    uint64_t localizationOutput;
                    const uint64_t localizationId=Read<uint64_t>(services.LocalizationIdentity(&localizationOutput));
                    if(nextId!=localizationId){all=false;admitted=false;}
                }
            }
            if(admitted){
                const uint64_t outputOffset=uint64_t(outputCount)*8;
                Write(assetIds,outputOffset,Read<uint64_t>(record,8));
                Write(At(Read<uint64_t>(manager,0x98)+uint64_t(index)*4),0,state.sequence);
                if(consumer>>63){
                    const uint16_t slot=specialCount;specialCount=uint16_t(specialCount+1);
                    Write(consumerIndices,uint64_t(slot)*2,outputCount);
                    Write(consumers,uint64_t(slot)*8,consumer);
                }
                const uint8_t kind=Read<uint8_t>(manager,0x7a);
                outputCount=uint16_t(outputCount+1);
                Write(requests,outputOffset,kind);
                produced=uint16_t(produced+1);
                Write(requests,outputOffset+4,uint32_t(index));
                Write<uint8_t>(requests,outputOffset+2,0);
                const uint64_t id=Read<uint64_t>(record,8);
                uint64_t eventOutput;
                const uint64_t eventId=Read<uint64_t>(services.EventBankIdentity(&eventOutput));
                if(id==eventId)Write(manager,0xc0,uint16_t(Read<uint16_t>(manager,0xc0)-1));
            }
        }
        ++position;queueOffset+=2;
    }while(position<int32_t(Read<uint16_t>(manager,0xc0)));
    Write(manager,0xa8,uint16_t(Read<uint16_t>(manager,0xa8)+produced));
    if(all)Write<uint16_t>(manager,0xc0,0);
    Write(count,0,outputCount);Write(consumerCount,0,specialCount);
}
void UpdateAssetManagers(std::span<void* const,25> registered,const AssetQueueState& state,
                         AssetUpdateServices& services){
    uint32_t pending=0;
    for(auto* manager:registered)if(manager)pending+=Read<uint16_t>(manager,0xc0);
    msm2::scratch::Scope scope;
    services.BeginScratch(scope);
    void* ids=services.AllocateScratch(uint64_t(pending)*8,0,0);
    void* indices=services.AllocateScratch(uint64_t(pending)*2,0,0);
    void* consumers=services.AllocateScratch(uint64_t(pending)*8,0,0);
    void* requests=services.AllocateScratch(uint64_t(pending)*8,0,0);
    uint16_t count=0,consumerCount=0;
    for(auto* manager:registered)if(manager)
        GatherAssetLoads(manager,&count,ids,requests,&consumerCount,indices,consumers,state,services);
    alignas(8) uint8_t request[0x38];
    Write<uint64_t>(request,0x20,0);
    Write<uint16_t>(request,0x2c,0);
    Write<uint8_t>(request,0x34,0);
    Write(request,0,ids);Write(request,8,requests);
    Write(request,0x10,indices);Write(request,0x18,consumers);
    Write(request,0x28,count);Write(request,0x2a,consumerCount);
    Write<uint32_t>(request,0x30,0);
    services.SubmitLoads(request);
    services.EndScratch(scope);
}
}
