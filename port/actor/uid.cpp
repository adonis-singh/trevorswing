#include "msm2/actor.h"
#include <bit>
#include <cstring>

namespace msm2::actor {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
}
uint64_t UidStorageBytes(int32_t capacity,uint64_t entryBytes) {
    const int32_t wrapped=std::bit_cast<int32_t>(uint32_t(capacity)*4);
    const int64_t product=int64_t(wrapped)*0x55555556;
    const uint32_t high=uint32_t(std::bit_cast<uint64_t>(product)>>32);
    const int64_t count=int64_t(std::bit_cast<int32_t>(high+(high>>31)+1))&~int64_t{1};
    const int32_t slots=count>8?std::bit_cast<int32_t>(uint32_t(count)):8;
    return uint64_t(int64_t(slots))*(entryBytes+8);
}
bool InitializeUidMap(void* map,void* memory,uint64_t bytes,uint64_t entryBytes,UidMapServices& services) {
    const uint64_t stride=entryBytes+8;
    if(!stride)services.DivisionFault();
    const int32_t count=std::bit_cast<int32_t>(uint32_t(bytes/stride)&0xfffffffe);
    auto* header=static_cast<uint8_t*>(map);
    if(count<8) {
        Write<uint64_t>(header,0);Write<uint64_t>(header+8,0);Write<uint64_t>(header+0x10,0);
        Write<uint64_t>(header+0x30,0);Write<uint32_t>(header+0x20,0);
        return false;
    }
    Write(header,memory);Write<uint32_t>(header+0x20,uint32_t(entryBytes));
    const uint64_t keys=uint64_t(int64_t(count))*8;
    Write(header+8,reinterpret_cast<void*>(uintptr_t(memory)+keys));
    std::memset(memory,0,size_t(keys));
    std::memset(Read<void*>(header+8),0,size_t(uint64_t(int64_t(count))*entryBytes));
    Write<uint32_t>(header+0x10,0);Write<uint64_t>(header+0x30,0);Write<uint64_t>(header+0x18,0);
    Write(header+0x14,count);
    return true;
}
void SetUidUnused(void* map,uint64_t value) {Write(static_cast<uint8_t*>(map)+0x18,value);}
void ClearUidMap(void* map) {
    auto* header=static_cast<uint8_t*>(map);
    if(!Read<uint32_t>(header+0x10))return;
    if(void* keys=Read<void*>(header))
        std::memset(keys,0,size_t(uint64_t(int64_t(Read<int32_t>(header+0x14)))<<3));
    if(void* rows=Read<void*>(header+8))
        std::memset(rows,0,size_t(Read<uint32_t>(header+0x20)*Read<uint32_t>(header+0x14)));
    Write<uint32_t>(header+0x10,0);
}
int32_t UidSlot(const void* map,uint64_t key,UidMapServices& services) {
    const auto* header=static_cast<const uint8_t*>(map);
    const uint32_t capacity=Read<uint32_t>(header+0x14);
    const auto* keys=Read<const uint8_t*>(header);
    const uint64_t product=key*0x9e3779b1;
    const uint32_t hash=uint32_t(product)^uint32_t(product>>32);
    if(!capacity)services.DivisionFault();
    uint32_t index=hash%capacity;
    for(;;) {
        const uint64_t found=Read<uint64_t>(keys+int64_t(std::bit_cast<int32_t>(index))*8);
        if(found==key)return std::bit_cast<int32_t>(index);
        if(!found)return -1;
        const uint32_t next=index+1;
        index=std::bit_cast<int32_t>(next)<std::bit_cast<int32_t>(capacity)?next:next-capacity;
    }
}
void* FindUidMap(const void* map,uint64_t key,UidMapServices& services) {
    const auto* header=static_cast<const uint8_t*>(map);
    if(!key || !Read<void*>(header))return nullptr;
    const int32_t slot=UidSlot(map,key,services);
    if(slot<0)return nullptr;
    const uint32_t offset=uint32_t(slot)*Read<uint32_t>(header+0x20);
    return reinterpret_cast<void*>(uintptr_t(Read<void*>(header+8))+offset);
}
}  //namespace msm2::actor
