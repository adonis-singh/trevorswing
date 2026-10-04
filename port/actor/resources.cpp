#include "msm2/actor.h"
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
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
}  //namespace msm2::actor
