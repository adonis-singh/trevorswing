// Complete29606f0/2960330/295f260: actual completion state and mandatory virtual/profile/job boundaries.
#include "msm2/actor.h"
#include <array>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
uint8_t* At(uint64_t p) {return reinterpret_cast<uint8_t*>(uintptr_t(p));}
void* Virtual(const void* manager,size_t slot) {return Read<void*>(Read<void*>(manager),slot);}
uint16_t Index(const void* manager,const void* record,UidMapServices& services) {
    const uint64_t delta=uintptr_t(record)-Read<uint64_t>(manager,0x40);
    if(std::bit_cast<int64_t>(delta)<0)return 0xffff;
    const uint64_t stride=Read<uint64_t>(manager,0x48);
    const uint64_t extent=uint64_t(int64_t(std::bit_cast<int32_t>(Read<uint32_t>(manager,0x70)+1)))*stride;
    if(std::bit_cast<int64_t>(delta)>=std::bit_cast<int64_t>(extent))return 0xffff;
    if(!stride)services.DivisionFault();return uint16_t(delta/stride);
}
const char* Name(const void* record) {
    const uint64_t name=Read<uint64_t>(record,0x10);
    return name?reinterpret_cast<const char*>(uintptr_t(name+((Read<uint32_t>(record,0x18)>>6)&0x3ff))):nullptr;
}
struct Profile {const char* name;const char* purpose;};
Profile BeginProfile(const char* name,const char* purpose,AssetCompletionServices& services) {
    const char* priorName=services.ProfileName();const char* priorPurpose=services.ProfilePurpose();
    services.SetProfile(name,purpose);return{priorName,priorPurpose};
}
void EndProfile(Profile p,AssetCompletionServices& services) {services.SetProfile(p.name,p.purpose);}
}
void* CopyAssetLoadJob(void* destination,const void* source) {
    //295f260 reads each field before its store, including four separate 16+8-byte copies; overlap is observable.
    for(unsigned offset:{0u,8u})Write(destination,offset,Read<uint64_t>(source,offset));
    Write(destination,0x10,Read<uint32_t>(source,0x10));Write(destination,0x14,Read<uint64_t>(source,0x14));
    Write(destination,0x1c,Read<uint32_t>(source,0x1c));
    for(unsigned offset:{0x20u,0x21u,0x22u})Write(destination,offset,Read<uint8_t>(source,offset));
    Write(destination,0x24,Read<uint32_t>(source,0x24));Write(destination,0x28,Read<uint64_t>(source,0x28));
    for(unsigned offset:{0x30u,0x48u,0x60u,0x78u}) {
        Write(destination,offset,Read<std::array<uint8_t,16>>(source,offset));
        Write(destination,offset+16,Read<uint64_t>(source,offset+16));
    }
    for(unsigned offset:{0x90u,0x98u,0xa0u,0xa8u})Write(destination,offset,Read<uint64_t>(source,offset));
    return destination;
}
void CompleteAssetRecord(void* manager,void* record,uint32_t index,uint8_t notify,AssetCompletionServices& services) {
    Write(record,1,uint8_t(Read<uint8_t>(record,1)+1));Write<uint8_t>(record,0,4);
    const uint16_t recordIndex=Index(manager,record,services);
    const uint16_t count=Read<uint16_t>(manager,0xf0);
    if(int32_t(count)<Read<int32_t>(manager,0x68)) {
        Write(At(Read<uint64_t>(manager,0xe8)+uint64_t(count)*2),0,recordIndex);
        Write(manager,0xf0,uint16_t(Read<uint16_t>(manager,0xf0)+1));
    }
    if(notify)services.LoadedNotify(Read<void*>(manager,0xb0),record);
    Write(At(Read<uint64_t>(manager,0x88)+uint64_t(index)*4),0,uint32_t(0xffffffff));
    Write(manager,0x78,uint16_t(Read<uint16_t>(manager,0x78)|0x20));
}
uint8_t HandleAssetLoad(void* manager,void* job,uint8_t forceReload,uint8_t reloadingEnabled,
                       const AssetCompletionState& state,const AssetCompletionConstants& constants,AssetCompletionServices& services) {
    auto* record=At(Read<uint64_t>(manager,0x40)+uint64_t(int64_t(Read<int32_t>(job,0x1c)))*Read<uint64_t>(manager,0x48));
    const Profile outer=BeginProfile(Name(record),constants.handleLoad,services);
    auto finish=[&](uint8_t consumed) {EndProfile(outer,services);return consumed;};
    const bool changed=Read<uint64_t>(record,8)!=Read<uint64_t>(job,0x14);
    if(Read<uint8_t>(job,0x22)&1) {
        services.SpecialLoad(Virtual(manager,changed?0x40:0x98),manager,job);return finish(1);
    }
    if(reloadingEnabled&&Read<uint8_t>(record)==4&&!forceReload)return finish(0);
    const uint16_t active=Read<uint16_t>(manager,0xa8);
    Write(manager,0xa8,uint16_t((active>1?active:1)-1));
    if(changed) {
        const Profile inner=BeginProfile(Name(record),constants.changedAsset,services);
        services.ReleaseLoadJob(Virtual(manager,0x28),manager,job);EndProfile(inner,services);return finish(1);
    }
    if(!reloadingEnabled&&Read<uint8_t>(record)==4) {
        const Profile inner=BeginProfile(Name(record),constants.alreadyLoaded,services);
        services.ReleaseLoadJob(Virtual(manager,0x28),manager,job);
        Write(record,3,uint8_t(Read<uint8_t>(record,3)&0xfd));
        Write(At(Read<uint64_t>(manager,0x88)+uint64_t(Read<uint32_t>(job,0x1c))*4),0,uint32_t(0xffffffff));
        Write(manager,0x78,uint16_t(Read<uint16_t>(manager,0x78)|0x20));
        EndProfile(inner,services);return finish(1);
    }
    const uint8_t notify=Read<void*>(manager,0xb0)&&(Read<uint8_t>(record,3)&2)?1:0;
    if(Read<uint8_t>(record)==4) {
        const Profile inner=BeginProfile(Name(record),constants.loadedRecord,services);
        std::array<uint8_t,48> saved;std::memcpy(saved.data(),record,saved.size());
        Write(record,3,uint8_t(Read<uint8_t>(record,3)&0xf7));
        services.RemoveForReload(Virtual(manager,0xc0),manager,record,1);
        if(services.RetainReloadRecord(Virtual(manager,0x100),manager))std::memcpy(record,saved.data(),saved.size());
        services.ReleaseLoadBacking(Virtual(manager,0x30),manager,Read<uint64_t>(record,0x18)>>16);
        Write(record,0x18,Read<uint64_t>(record,0x18)&0xffff);Write<uint8_t>(record,0,0);
        Write<uint8_t>(record,3,0);Write<uint8_t>(record,3,2);EndProfile(inner,services);
    }
    if(!Read<uint32_t>(job,0x10)&&!state.forceLoadFailure) {
        const Profile inner=BeginProfile(Name(record),constants.successfulLoad,services);
        const uint8_t savedFlags=Read<uint8_t>(job,0x21);
        const uint8_t result=services.PlaceLoadJob(Virtual(manager,0xa8),manager,record,job);
        Write(record,0x18,(Read<uint64_t>(record,0x18)&~uint64_t(0x3f))|(savedFlags&0x3f));
        if(result==4)CompleteAssetRecord(manager,record,Read<uint32_t>(job,0x1c),notify,services);
        else {
            bool queued=false;
            if(result==3) {
                Write<uint8_t>(record,0,3);const uint16_t index=Index(manager,record,services);
                const uint16_t count=Read<uint16_t>(manager,0x100);
                if(int32_t(count)<Read<int32_t>(manager,0x68)) {
                    auto* output=At(Read<uint64_t>(manager,0xf8)+uint64_t(count)*0xe8);
                    Write(manager,0x100,uint16_t(count+1));Write(output,0xe2,index);Write(output,0xe4,notify);
                    Write(output,0xe0,Read<uint8_t>(job,0x24));CopyAssetLoadJob(output,job);
                    uint8_t i=0;
                    if(Read<uint8_t>(output,0xe0))do {
                        auto* input=At(Read<uint64_t>(job,0x28)+uint64_t(i)*24);
                        Write(output,0xb0+uint64_t(i)*24,Read<std::array<uint8_t,16>>(input));
                        Write(output,0xc0+uint64_t(i)*24,Read<uint64_t>(input,16));++i;
                    }while(i<Read<uint8_t>(output,0xe0));
                    Write(output,0x28,uintptr_t(output)+0xb0);queued=true;
                }
            }
            if(!queued) {
                services.BeginFailure(Virtual(manager,0x88),manager,record,Read<uint32_t>(job,0x1c));
                services.ReleaseLoadJob(Virtual(manager,0x28),manager,job);
            }
        }
        EndProfile(inner,services);
    } else {
        const Profile inner=BeginProfile(Name(record),constants.unsuccessfulLoad,services);
        FailAssetRecord(manager,record,Read<uint32_t>(job,0x1c),Read<uint32_t>(job,0x10),state.failure,constants.failure,services);
        services.ReleaseLoadJob(Virtual(manager,0x28),manager,job);EndProfile(inner,services);
    }
    Write(record,3,uint8_t(Read<uint8_t>(record,3)&0xfd));return finish(1);
}
} //namespace msm2::actor
