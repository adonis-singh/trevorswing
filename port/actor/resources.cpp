#include "msm2/actor.h"
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
//2961000 repeated range/index calculation: signed bounds, full-width division, final index narrowed to32 bits.
int32_t RecordIndex(const uint8_t* manager,const void* record,UidMapServices& services) {
    const uint64_t delta=uintptr_t(record)-uintptr_t(Read<void*>(manager+0x40));
    if(std::bit_cast<int64_t>(delta)<0)return -1;
    const int32_t count=std::bit_cast<int32_t>(Read<uint32_t>(manager+0x70)+1);
    const uint64_t stride=Read<uint64_t>(manager+0x48),extent=uint64_t(int64_t(count))*stride;
    if(std::bit_cast<int64_t>(delta)>=std::bit_cast<int64_t>(extent))return -1;
    if(!stride)services.DivisionFault();
    return std::bit_cast<int32_t>(uint32_t(delta/stride));
}
void AcquireReference(uint8_t* record) {
    std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(record+4)).fetch_add(1);
    record[3]&=0xfa;  //this path increments even if activation changed the validity byte
}
}
void* LookupAssetRecord(const void* manager,uint64_t assetId,UidMapServices& services) {
    if(!assetId)return nullptr;
    const auto* owner=static_cast<const uint8_t*>(manager);
    void* found=FindUidMap(owner+8,assetId,services);
    if(!found)return nullptr;
    const uint64_t offset=uint64_t(Read<uint32_t>(found))*Read<uint64_t>(owner+0x48);
    return reinterpret_cast<void*>(uintptr_t(Read<void*>(owner+0x40))+offset);
}
bool ReleaseAsset(void* manager,void* record,const uint32_t& debugReferenceCounts,AssetServices& services) {
    const uint32_t debug=debugReferenceCounts;
    const auto* owner=static_cast<const uint8_t*>(manager);
    const uintptr_t base=uintptr_t(Read<void*>(owner+0x40)),address=uintptr_t(record);
    if(!base || !record)return false;
    const uint64_t bytes=uint64_t(int64_t(Read<int32_t>(owner+0x68)))*Read<uint64_t>(owner+0x48);
    if(address<base || address>=base+bytes)return true;
    auto* resource=static_cast<uint8_t*>(record);
    if(!resource[0])return false;
    std::atomic_ref<uint32_t> references(*reinterpret_cast<uint32_t*>(resource+4));
    const uint32_t previous=references.fetch_sub(1);
    if(std::bit_cast<int32_t>(previous)<=0) {
        references.fetch_add(1);
        if(!debug)return false;
    }
    if(previous==1) {
        services.LastOwner(manager,record);
        services.FinishRelease(manager,record);
    }
    return true;
}
void* AcquireAssetRecord(void* manager,uint64_t assetId,void* consumer,const char* description,
                         void* parent,void* origin,int32_t policy,AssetAcquireState& state,AssetAcquireServices& services) {
    if(void* filter=state.filter;filter && services.Filter(filter,assetId))return nullptr;
    auto* owner=static_cast<uint8_t*>(manager);
    auto* record=static_cast<uint8_t*>(LookupAssetRecord(manager,assetId,services));
    uint32_t priority=UINT32_MAX;
    if(parent) {
        const auto* parentBytes=static_cast<const uint8_t*>(parent);
        const auto* parentOwner=static_cast<const uint8_t*>(services.Manager(parentBytes[2]&0x7f));
        const int32_t index=RecordIndex(parentOwner,parent,services);
        priority=Read<uint32_t>(Read<const uint8_t*>(parentOwner+0x88)+int64_t(index)*4);
    }
    if(record) {
        const int32_t index=RecordIndex(owner,record,services);
        if(uint8_t(record[0]-2)<=1) {
            auto* first=Read<uint8_t*>(owner+0x88)+int64_t(index)*4;
            const auto* limits=Read<const uint8_t*>(owner+0x90)+int64_t(index)*4;
            const uint32_t current=Read<uint32_t>(first),limit=Read<uint32_t>(limits);
            if(current<priority)priority=current;
            if(limit<priority)priority=limit;
            Write(first,priority);Write<uint16_t>(owner+0x78,Read<uint16_t>(owner+0x78)|0x20);
        }
        if(Read<int32_t>(record+4)<=0)services.Activate(manager,record,1);
        if(!Read<void*>(record+0x20) && Read<int32_t>(record+0x2c)>=0) {
            if(parent) {
                Write(record+0x20,parent);Write(record+0x28,Read<uint64_t>(static_cast<const uint8_t*>(parent)+8));
                AcquireReference(record);return record;
            }
            Write(record+0x20,origin);Write<uint64_t>(record+0x28,0);
        }
        AcquireReference(record);return record;
    }
    record=static_cast<uint8_t*>(services.Create(manager,assetId,description,parent,origin,policy));
    if(!record)return nullptr;
    const int32_t index=RecordIndex(owner,record,services);
    Write(Read<uint8_t*>(owner+0xa0)+int64_t(index)*8,consumer);
    if(record[0]==2) {
        if(priority==UINT32_MAX)priority=++state.sequence;
        Write(Read<uint8_t*>(owner+0x88)+int64_t(index)*4,priority);
        Write<uint16_t>(owner+0x78,Read<uint16_t>(owner+0x78)|0x20);
    }
    if(description && description[0]=='*')return record;
    if(services.Deferred(assetId,0))services.Failed(manager,record);
    else {
        if(state.warnMissing)services.Missing(assetId,description?description:"(null)",parent?
            Read<const char*>(static_cast<const uint8_t*>(parent)+0x10):"(nowhere)");
        services.BeginLoad(manager,record,uint32_t(index),1);
    }
    return record;
}
}  //namespace msm2::actor
