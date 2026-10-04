#include "msm2/gpu_allocation.h"
#include <array>
#include <bit>
#include <cstring>

namespace msm2::graphics {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {
    T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;
}
template<class T> void Write(void* p,size_t offset,T value) {
    std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);
}
uint64_t Divide(uint64_t numerator,uint64_t denominator,GpuAllocationServices& services) {
    if(!denominator)services.DivisionFault();return numerator/denominator;
}
}
int32_t SelectPoolClass(const void* heap,const void* description,int32_t explicitClass) {
    if(explicitClass!=-1)return explicitClass;
    const uint32_t dimension=Read<uint32_t>(description);
    if(dimension<1||dimension>4)return -1;
    const uint32_t flags=Read<uint32_t>(description,0x30);
    if(dimension==1) {
        if(flags&4)return 2;
        if(flags&0x100)return 5;
        if(!heap)return 6;
        const uint32_t type=Read<uint32_t>(heap);
        return type==3?4:(type==2?1:6);
    }
    const int32_t first=7+int32_t(dimension-2)*4;
    if(flags&4)return first+3;
    if(flags&1)return first+1;
    return (flags&2)?first+2:first;
}
void* AllocateGpuResource(void* owner,const void* heap,uint32_t initialState,const void* description,
                          uint32_t heapFlags,const void* clear,int32_t explicitClass,uint32_t options,
                          GpuAllocationServices& services) {
    auto* state=static_cast<uint8_t*>(owner);
    const int32_t poolClass=SelectPoolClass(heap,description,explicitClass);
    std::array<uint8_t,0x38> localDescription;
    std::memcpy(localDescription.data(),description,0x30);
    Write<uint64_t>(localDescription.data(),8,0);  //native clears clone.Alignment before info/cache selection
    Write(localDescription.data(),0x30,Read<uint64_t>(description,0x30));
    std::array<uint8_t,20> localHeap{};
    Write<uint64_t>(localHeap.data(),0,1);
    if(heap)std::memcpy(localHeap.data(),heap,localHeap.size());
    uint64_t bytes,alignment;
    if(Read<int32_t>(description)>1) {
        void* device=Read<void*>(state,0xd8);
        const auto* table=Read<const uint8_t*>(device);
        std::array<uint64_t,2> output;
        const void* info=services.AllocationInfo(Read<void*>(table,0xc8),device,output,0,1,description);
        alignment=Read<uint64_t>(info,8);bytes=Read<uint64_t>(info);
    } else {bytes=Read<uint64_t>(description,0x10);alignment=0x10000;}
    const uint32_t flags=Read<uint32_t>(description,0x30);
    const uint32_t lowFlags=flags&7;
    const uint8_t unordered=uint8_t((flags>>2)&1);
    const uint64_t roundedNumerator=bytes-1+alignment;
    const uint64_t rounded=Divide(roundedNumerator,alignment,services)*alignment;
    const int64_t index=poolClass;  //native MOVSXD, including explicit negative class
    uint32_t current=0;
    while(current<Read<uint32_t>(state,0xe00+index*4)) {
        auto* pool=Read<uint8_t*>(state,0xe60+index*64+uint64_t(current)*8);
        bool matches=false;
        if(pool) {
            const uint32_t type=Read<uint32_t>(pool,0x38);
            if(type==1||type==0) {
                matches=Read<int32_t>(pool,0xbc)==poolClass;
                if(type==1&&clear)matches=false;
                if(matches) {
                    matches=Read<uint64_t>(pool,0x58)==Read<uint64_t>(heap)&&
                            Read<uint64_t>(pool,0x60)==Read<uint64_t>(heap,8)&&
                            Read<uint32_t>(pool,0x68)==Read<uint32_t>(heap,16);
                }
                if(matches&&type==1) {
                    matches=Read<uint32_t>(pool,0x78)==initialState&&Read<uint32_t>(pool,0xb8)==heapFlags;
                    for(size_t offset:{size_t(0),size_t(0x20),size_t(0x24),size_t(0x28),size_t(0x2c),size_t(0x30)}) {
                        if(matches)matches=Read<uint32_t>(pool,0x80+offset)==Read<uint32_t>(description,offset);
                    }
                }
                if(matches) {
                    //A rejected previous allocator may have changed live fields, not the held size/alignment.
                    const uint64_t required=Divide(roundedNumerator,alignment,services)*alignment;
                    matches=required<=Read<uint64_t>(pool,0x40);
                    if(matches&&(Read<uint8_t>(pool,0xc0)&8))matches=Read<uint64_t>(pool,0x48)==Read<uint64_t>(description,8);
                }
                if(matches) {
                    const uint64_t block=Read<uint64_t>(pool,type==1?0x90:0x50);
                    const uint64_t requestedAlignment=Read<uint64_t>(description,8);
                    void* allocator=Read<void*>(pool,0xc8);
                    const auto* table=Read<const uint8_t*>(allocator);
                    if(services.CanAllocate(Read<void*>(table,0x10),allocator,block,Read<uint64_t>(pool,0x48),bytes,
                                            requestedAlignment?requestedAlignment:8)) {
                        if(options&1) {if(services.TryLock(pool)==0)return nullptr;}
                        else services.Lock(pool);
                        void* allocation=services.AllocateFromPool(pool,description,heapFlags,clear,poolClass,options);
                        services.Unlock(pool);
                        if(!allocation)return nullptr;
                        Write<uint16_t>(allocation,0x6a,uint16_t(Read<uint16_t>(allocation,0x6a)|uint16_t(uint32_t(0x100)<<(initialState&31))));
                        return allocation;
                    }
                }
            }
        }
        ++current;
    }
    const uint64_t used=Read<uint64_t>(state,0x15c8)+Read<uint64_t>(state,0x15c0)+Read<uint64_t>(state,0x15b8);
    const uint64_t remaining=Read<uint64_t>(state,0x1690)-Read<uint64_t>(state,0x1678)-used+Read<uint64_t>(state,0x798);
    if(!lowFlags&&Read<uint32_t>(localHeap.data())==1&&!unordered&&state[0x28]&&state[0x29]&&
       Read<uint64_t>(state,0x790)<Read<uint64_t>(state,0x38)+remaining) {
        Write<uint32_t>(localHeap.data(),0,4);
        Write<uint32_t>(localHeap.data(),4,1);Write<uint32_t>(localHeap.data(),8,1);
    }
    (void)rounded;
    void* allocation=services.CreatePlaced(owner,localHeap.data(),initialState,localDescription.data(),heapFlags,clear,poolClass,options);
    if(!allocation)allocation=services.CreateCommitted(owner,localHeap.data(),initialState,localDescription.data(),heapFlags,clear,poolClass,options);
    return allocation;
}
}  //namespace msm2::graphics
