#include "msm2/asset_load_request.h"
#include "tse/simd.h"
#include <array>
#include <cstring>
#include <stdexcept>

namespace msm2::assets {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {
    T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;
}
template<class T> void Write(void* p,size_t offset,T value) {
    std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);
}
void RequireBucket(uint8_t bucket) {
    if(bucket)throw std::runtime_error("2a42210 nonzero worker bucket uses uninitialized native stack storage");
}
}
uint8_t RequestAssetLoads(const void* request,const AssetLoadRequestState& state,
                          AssetLoadRequestServices& services) {
    scratch::Scope scope;services.BeginScratch(scope);
    std::array<uint8_t,8> summary{};
    uint32_t groups=0,matched=0;
    for(uint32_t item=0;item<Read<uint16_t>(request,0x28);++item) {
        const uint64_t id=Read<uint64_t>(Read<const void*>(request),uint64_t(item)*8);
        const uint8_t bucket=state.workerBucket;
        const int32_t secondary=state.languages.secondary,primary=state.languages.primary;
        const uint8_t language=uint8_t(id==state.localizationIdentity?primary:secondary);
        RequireBucket(bucket);
        const uint16_t count=Read<uint16_t>(summary.data(),4);
        if(!count) {
            ++groups;summary[0]=language;summary[1]=uint8_t(primary);
            Write<uint16_t>(summary.data(),2,2);
        }
        Write<uint16_t>(summary.data(),4,uint16_t(count+1));
        if(matched<Read<uint16_t>(request,0x2a)&&
           Read<uint16_t>(Read<const void*>(request,0x10),uint64_t(matched)*2)==item) {
            Write<uint16_t>(summary.data(),6,uint16_t(Read<uint16_t>(summary.data(),6)+1));++matched;
        }
    }
    void* ids=nullptr;void* requests=nullptr;void* metadata=nullptr;
    void* indices=nullptr;void* consumers=nullptr;
    const uint16_t count=Read<uint16_t>(summary.data(),4);
    if(count) {
        const uint64_t bytes=uint64_t(count)*8;
        ids=services.AllocateTransient(bytes,0,0);requests=services.AllocateTransient(bytes,0,0);
        const uint16_t consumerCount=Read<uint16_t>(summary.data(),6);
        if(consumerCount) {
            const uint64_t savedCount=consumerCount;
            indices=services.AllocateTransient(savedCount*2,0,0);
            consumers=services.AllocateTransient(savedCount*8,0,0);
        }
    }
    uint16_t itemCursor=0,consumerCursor=0;matched=0;
    for(uint32_t item=0;item<Read<uint16_t>(request,0x28);++item) {
        const uint64_t id=Read<uint64_t>(Read<const void*>(request),uint64_t(item)*8);
        RequireBucket(state.workerBucket);
        Write(ids,uint64_t(itemCursor)*8,id);
        Write(requests,uint64_t(itemCursor)*8,Read<uint64_t>(Read<const void*>(request,8),uint64_t(item)*8));
        if(matched<Read<uint16_t>(request,0x2a)&&
           Read<uint16_t>(Read<const void*>(request,0x10),uint64_t(matched)*2)==item) {
            Write(indices,uint64_t(consumerCursor)*2,itemCursor);
            Write(consumers,uint64_t(consumerCursor)*8,Read<uint64_t>(Read<const void*>(request,0x18),uint64_t(matched)*8));
            ++consumerCursor;++matched;
        }
        ++itemCursor;
    }
    if(count) {
        //2a42499 reads summary+3 (high byte of type2), not the primary-language byte+1.
        const uint8_t optional=summary[3]&1;
        const uint32_t consumerCount=Read<uint16_t>(summary.data(),6);
        const uint32_t baseBytes=uint32_t(count)*16+consumerCount*10;
        const uint32_t payloadBytes=baseBytes+12*(optional?uint32_t(count):0)+8;
        const uint32_t extraBytes=groups>1?0:uint32_t(Read<uint16_t>(request,0x2c))*8;
        const uint32_t totalBytes=payloadBytes+extraBytes+0x18;
        auto* output=static_cast<uint8_t*>(services.Reserve(state.commitBuffer,totalBytes,0,1));
        services.Copy(output+0x18,Read<const void*>(request,0x20),extraBytes);
        Write<uint32_t>(output,0,1);
        const uint32_t sequence=state.sequence+1;state.sequence=sequence;
        Write<uint32_t>(output,4,Read<uint32_t>(request,0x30)==1?sequence:0x7fffffff);
        int64_t counter;services.QueryPerformanceCounter(counter);
        const double converted=tse::simd::cvtsd_f64(tse::simd::cvtsi64_sd(tse::simd::setzero_pd(),counter));
        const double frequency=services.PerformanceFrequency();
        Write(output,8,tse::simd::div_sd(converted,frequency));
        Write(output,0x10,payloadBytes);
        Write<uint16_t>(output,0x14,groups>1?0:Read<uint16_t>(request,0x2c));
        Write<uint16_t>(output,0x16,Read<uint8_t>(request,0x34));
        if(payloadBytes<8) {services.EndScratch(scope);return 0;}
        Write(output,uint64_t(extraBytes)+0x18,Read<uint64_t>(summary.data()));
        auto* destination=output+uint64_t(extraBytes)+0x20;
        const uint32_t packedCount=Read<uint16_t>(summary.data(),4);
        const uint32_t optionalCount=optional?packedCount:0;
        if(uint64_t(payloadBytes)-8<uint32_t(baseBytes+12*optionalCount)) {
            services.EndScratch(scope);return 0;
        }
        const uint64_t itemBytes=uint64_t(packedCount)*8;
        services.Copy(destination,ids,itemBytes);destination+=itemBytes;
        services.Copy(destination,requests,itemBytes);destination+=itemBytes;
        const uint32_t metadataBytes=optionalCount*12;
        services.Copy(destination,metadata,metadataBytes);destination+=metadataBytes;
        services.Copy(destination,indices,uint64_t(uint16_t(consumerCount))*2);
        destination+=uint64_t(consumerCount)*2;
        services.Copy(destination,consumers,uint64_t(uint16_t(consumerCount))*8);
        services.Commit(state.commitBuffer,totalBytes);
        void* worker=state.workers[0];const void* table=Read<const void*>(worker);
        services.NotifyWorker(Read<void*>(table,0x98),worker);
    }
    services.EndScratch(scope);return 1;
}
}
