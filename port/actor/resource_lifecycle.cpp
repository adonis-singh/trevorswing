// Complete29619e0/295fc40/295fea0/3095dd0; native UID/bitmap/name and mandatory virtual/profile providers.
#include "msm2/actor.h"
#include "msm2/bitmap.h"
#include <array>
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
uint8_t* Offset(void* p,uint64_t offset) {return reinterpret_cast<uint8_t*>(uintptr_t(p)+offset);}
int32_t Signed(uint32_t value) {return std::bit_cast<int32_t>(value);}
int32_t Remainder(int32_t value,int32_t divisor,UidMapServices& services) {
    if(!divisor||(value==INT32_MIN&&divisor==-1))services.DivisionFault();
    return value%divisor;
}
uint64_t Divide(uint64_t value,uint64_t divisor,UidMapServices& services) {
    if(!divisor)services.DivisionFault();
    return value/divisor;
}
}
bool EraseUidMap(void* map,uint64_t key,UidMapServices& services) {
    auto* header=static_cast<uint8_t*>(map);
    if(!key)return false;
    auto* keys=Read<uint8_t*>(header);
    if(!keys)return false;
    const int32_t slot=UidSlot(map,key,services);
    if(slot==-1)return false;
    Write<uint64_t>(Offset(keys,uint64_t(int64_t(slot))*8),0);
    uint32_t width=Read<uint32_t>(header+0x20);
    std::memset(Offset(Read<void*>(header+8),width*uint32_t(slot)),0,width);
    uint32_t capacity=Read<uint32_t>(header+0x14);
    Write<uint32_t>(header+0x10,Read<uint32_t>(header+0x10)-1);
    int32_t index=Remainder(Signed(uint32_t(slot)+1),Signed(capacity),services);
    for(;;) {
        auto* at=Offset(Read<void*>(header),uint64_t(int64_t(index))*8);
        const uint64_t entry=Read<uint64_t>(at);
        if(!entry)return true;
        const uint64_t product=entry*0x9e3779b1;
        const uint32_t hash=uint32_t(product)^uint32_t(product>>32);
        if(!capacity)services.DivisionFault();
        if(hash%capacity!=uint32_t(index)) {
            auto* row=Offset(Read<void*>(header+8),uint32_t(index)*Read<uint32_t>(header+0x20));
            Write<uint64_t>(at,0);
            const int32_t destination=UidInsertSlot(map,entry,services);
            Write(Offset(Read<void*>(header),uint64_t(int64_t(destination))*8),entry);
            width=Read<uint32_t>(header+0x20);
            std::memcpy(Offset(Read<void*>(header+8),uint32_t(destination)*width),row,width);
        }
        capacity=Read<uint32_t>(header+0x14);
        const uint32_t next=uint32_t(index)+1;
        index=Signed(next)<Signed(capacity)?Signed(next):Signed(next-capacity);
    }
}
void* DetachOwnedAssetName(void* record) {
    auto* out=static_cast<uint8_t*>(record);
    if(!(out[3]&8))return nullptr;
    out[3]&=0xf7;return Read<void*>(out+0x10);
}
void FreeAssetBase(void* manager,void* record,uint64_t allocation,AssetRecordLifecycleServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);auto* out=static_cast<uint8_t*>(record);
    const auto* name=Read<const char*>(out+0x10);
    if(name)name=reinterpret_cast<const char*>(uintptr_t(name)+((Read<uint32_t>(out+0x18)>>6)&0x3ff));
    const char* previousName=services.ProfileName();
    const char* previousPurpose=services.ProfilePurpose();
    services.SetProfile(name,"AssetManagerBase::FreeAssetBase");
    if(out[0]==2) {
        uint64_t index=0xffff;
        const uint64_t delta=uintptr_t(out)-uintptr_t(Read<void*>(owner+0x40));
        if(std::bit_cast<int64_t>(delta)>=0) {
            const uint64_t stride=Read<uint64_t>(owner+0x48);
            const uint64_t extent=uint64_t(int64_t(Signed(Read<uint32_t>(owner+0x70)+1)))*stride;
            if(std::bit_cast<int64_t>(delta)<std::bit_cast<int64_t>(extent))index=Divide(delta,stride,services);
        }
        const uint16_t count=Read<uint16_t>(owner+0xc0);
        bool found=false;
        auto* entries=Read<uint8_t*>(owner+0xb8);
        for(uint16_t i=0;i<count;++i) {
            if(Read<uint16_t>(entries+uint32_t(i)*2)!=uint16_t(index))continue;
            out[0]=6;
            auto* at=Read<uint8_t*>(owner+0xb8)+uint32_t(i)*2;
            const uint32_t trailing=uint32_t(uint64_t(Read<uint16_t>(owner+0xc0))-i-1);
            std::memmove(at,at+2,uint64_t(trailing)*2);
            Write<uint16_t>(owner+0xc0,uint16_t(Read<uint16_t>(owner+0xc0)-1));
            found=true;break;
        }
        if(!found) {
            const uint16_t active=Read<uint16_t>(owner+0xa8);
            if(active)Write<uint16_t>(owner+0xa8,uint16_t(active-1));
        }
    }
    const auto* vtable=Read<const uint8_t*>(owner);
    services.FreeBaseVirtual(Read<void*>(vtable+0x30),owner,allocation);
    Write<uint16_t>(out,0);Write<uint32_t>(out+4,0);Write<uint64_t>(out+8,0);
    Write<uint64_t>(out+0x18,Read<uint64_t>(out+0x18)&0xffc0);
    const uint64_t delta=uintptr_t(out)-uintptr_t(Read<void*>(owner+0x40));
    const uint32_t index=uint32_t(Divide(delta,Read<uint64_t>(owner+0x48),services));
    bitmap::Clear(owner+0x50,Signed(index));
    const uint64_t signedIndex=uint64_t(int64_t(Signed(index)));
    auto* first=Offset(Read<void*>(owner+0x88),signedIndex*4);
    if(Read<int32_t>(first)!=-1) {Write<int32_t>(first,-1);Write<uint16_t>(owner+0x78,Read<uint16_t>(owner+0x78)|0x20);}
    Write<uint64_t>(Offset(Read<void*>(owner+0xa0),signedIndex*8),0);
    Write<int32_t>(Offset(Read<void*>(owner+0x98),signedIndex*4),-1);
    services.SetProfile(previousName,previousPurpose);
}
void CancelAssetRecord(void* manager,void* record,AssetRecordLifecycleServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);auto* out=static_cast<uint8_t*>(record);
    const uint8_t state=out[0];
    if(!state)return;
    Write<uint32_t>(out+4,0);
    if(state==4) {out[3]|=4;services.FinishRelease(owner,out);return;}
    EraseUidMap(owner+8,Read<uint64_t>(out+8),services);
    std::array<uint8_t,32> saved;std::memcpy(saved.data(),out,saved.size());
    void* name=DetachOwnedAssetName(out);
    const auto* vtable=Read<const uint8_t*>(owner);
    services.CancelVirtual(Read<void*>(vtable+0xc8),owner,out);
    FreeAssetBase(owner,out,Read<uint64_t>(saved.data()+0x18)>>16,services);
    services.DeleteName(name);out[2]=saved[2];
}
void RemoveAssetRecord(void* manager,void* record,AssetRecordLifecycleServices& services) {
    auto* owner=static_cast<uint8_t*>(manager);auto* out=static_cast<uint8_t*>(record);
    EraseUidMap(owner+8,Read<uint64_t>(out+8),services);
    if(!out[0]||!(out[3]&4))return;
    std::array<uint8_t,32> saved;std::memcpy(saved.data(),out,saved.size());
    void* name=DetachOwnedAssetName(out);
    const auto* vtable=Read<const uint8_t*>(owner);
    services.RemoveVirtual(Read<void*>(vtable+0xc0),owner,out,0);
    FreeAssetBase(owner,out,Read<uint64_t>(saved.data()+0x18)>>16,services);
    services.DeleteName(name);out[2]=saved[2];
}
} //namespace msm2::actor
