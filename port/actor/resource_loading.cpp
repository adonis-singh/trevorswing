#include "msm2/actor.h"
#include <array>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(uint64_t p) {return reinterpret_cast<uint8_t*>(uintptr_t(p));}
void Swap32(void* p) {  //3079950, complete in-place BSWAP leaf
    const uint32_t v=Read<uint32_t>(p);
    Write(p,0,(v>>24)|((v>>8)&0xff00u)|((v<<8)&0xff0000u)|(v<<24));
}
void Swap16(void* p) {  //3079930, complete in-place ROR16 leaf
    const uint16_t v=Read<uint16_t>(p);Write(p,0,uint16_t((v>>8)|(v<<8)));
}
uint16_t QueueIndex(const void* manager,const void* record,UidMapServices& services) {
    const uint64_t delta=uintptr_t(record)-Read<uint64_t>(manager,0x40);
    if(std::bit_cast<int64_t>(delta)<0)return 0xffff;
    const int32_t count=std::bit_cast<int32_t>(Read<uint32_t>(manager,0x70)+1);
    const uint64_t stride=Read<uint64_t>(manager,0x48),extent=uint64_t(int64_t(count))*stride;
    if(std::bit_cast<int64_t>(delta)>=std::bit_cast<int64_t>(extent))return 0xffff;
    if(!stride)services.DivisionFault();return uint16_t(delta/stride);
}
void* Virtual(const void* manager,size_t slot) {return Read<void*>(Read<void*>(manager),slot);}
}
bool PrepareAssetData(void* buffer) {
    auto* data=static_cast<uint8_t*>(buffer);const uint32_t magic=Read<uint32_t>(data);
    if(magic!=0x44415431 && magic!=0x31544144)return false;
    if(magic==0x31544144) {
        Swap32(data);Swap32(data+4);Swap32(data+8);Swap16(data+0xc);Swap16(data+0xe);
        auto* entry=data+0x10;
        for(int32_t i=0;i<Read<uint16_t>(data,0xc);++i,entry+=12) {
            Swap32(entry+4);Swap32(entry+8);Swap32(entry);
        }
        for(int32_t i=0;i<Read<uint16_t>(data,0xe);++i,entry+=8) {Swap32(entry);Swap32(entry+4);}
    }
    auto* entry=data+0x10+uint64_t(Read<uint16_t>(data,0xc))*12;
    for(int32_t i=0;i<Read<uint16_t>(data,0xe);++i) {
        const uint32_t destination=Read<uint32_t>(entry),source=Read<uint32_t>(entry,4);entry+=8;
        Write(At(uintptr_t(data)+destination),0,uintptr_t(data)+source);
    }
    return true;
}
uint8_t LoadAssetRecord(void* manager,void* record,const void* loadContext,AssetLoadServices& services) {
    void* data=Read<void*>(Read<void*>(loadContext,0x28));
    if(!PrepareAssetData(data))return 5;
    const uint8_t result=services.PlaceLoaded(Virtual(manager,0xb0),manager,record,data);
    if(result)Write(record,0x18,(uint64_t(uintptr_t(data))<<16)|Read<uint16_t>(record,0x18));
    services.ActivateLoaded(Virtual(manager,0xb8),manager,record,result);
    return result?4:5;
}
void QueueAssetRecord(void* manager,void* record,UidMapServices& services) {
    const uint8_t state=Read<uint8_t>(record);const int32_t capacity=Read<int32_t>(manager,0x68);
    if(state==2 || (Read<uint8_t>(record,3)&2)) {
        const uint16_t count=Read<uint16_t>(manager,0xc0);
        if(int32_t(count)<capacity) {
            const uint16_t index=QueueIndex(manager,record,services);
            Write(At(Read<uint64_t>(manager,0xb8)+uint64_t(count)*2),0,index);
            Write(manager,0xc0,uint16_t(Read<uint16_t>(manager,0xc0)+1));return;
        }
    }
    if(state==1) {
        const uint16_t count=Read<uint16_t>(manager,0xd0);
        if(int32_t(count)<capacity) {
            const uint16_t index=QueueIndex(manager,record,services);
            Write(At(Read<uint64_t>(manager,0xc8)+uint64_t(count)*2),0,index);
            Write(manager,0xd0,uint16_t(Read<uint16_t>(manager,0xd0)+1));
        }
    }
}
void* ParentAssetRecord(const void* record) {
    if(Read<int32_t>(record,0x2c)>=0)return nullptr;
    void* parent=Read<void*>(record,0x20);
    if(!Read<void*>(parent,0x10))return nullptr;
    return Read<uint64_t>(parent,8)==Read<uint64_t>(record,0x28)?parent:nullptr;
}
const char* AssetOriginDescription(const void* record) {
    return Read<int32_t>(record,0x2c)<0?nullptr:Read<const char*>(record,0x20);
}
void FailAssetRecord(void* manager,void* record,uint32_t index,uint32_t reason,
                     const AssetFailureState& state,const AssetFailureConstants& constants,AssetFailureServices& services) {
    const char* name=Read<const char*>(record,0x10);if(!name)name=constants.unknownName;
    services.BeginFailure(Virtual(manager,0x88),manager,record,index);
    const bool force=state.forceDiagnostic!=0;
    std::array<uint8_t,0x30> saved;std::memcpy(saved.data(),record,saved.size());
    const uint8_t warning=state.warnMissing;const uint64_t assetId=Read<uint64_t>(saved.data(),8);
    if(force || reason==1) {
        if(warning)services.LogFailure(constants.loadFormat,name,assetId);
        services.LoadFailure(Virtual(manager,0xe0),manager,record);
    } else if(reason==2 || reason==3) {
        services.ReportFailure(manager,record,reason==2?1:0,
            reason==2?constants.missingFormat:constants.buildFormat,name,assetId);
        if(reason==3)services.BuildFailure(Virtual(manager,0xe8),manager,record);
        else services.LoadFailure(Virtual(manager,0xe0),manager,record);
    }
    if(warning) {
        if(ParentAssetRecord(record)) {
            const uint64_t parentId=Read<uint64_t>(ParentAssetRecord(record),8);
            const char* parentName=Read<const char*>(ParentAssetRecord(record),0x10);
            services.LogFailure(constants.parentFormat,parentName,parentId);
        } else if(AssetOriginDescription(record))services.LogOrigin(constants.originFormat,AssetOriginDescription(record));
    }
    std::memcpy(record,saved.data(),saved.size());
}
}  // namespace msm2::actor
