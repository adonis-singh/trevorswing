#include "input_server.h"
#include <bit>
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned offset=0){
    T value;std::memcpy(&value,reinterpret_cast<const void*>(p+offset),sizeof value);return value;
}
template<class T>void write(uint64_t p,unsigned offset,T value){
    std::memcpy(reinterpret_cast<void*>(p+offset),&value,sizeof value);
}
uint64_t entry(const InputUserHandleState& state,uint64_t index){
    if(index>=state.sharedEntries.size()||index>=state.objects.size())
        throw std::logic_error("input server user-handle storage required");
    return reinterpret_cast<uint64_t>(state.sharedEntries[index].data());
}
bool inTable(const InputUserHandleState& state,uint32_t index){
    return std::bit_cast<int32_t>(index)<state.count;
}
uint32_t indexOf(uint32_t handle){return (uint32_t(uint16_t(handle))-0x20u)>>1;}
bool generationMatches(uint64_t record,uint32_t handle){
    const auto generation=uint16_t(handle>>16);
    // Native generation0/ffff accept a truncated or special handle.
    return uint16_t(generation-1u)>0xfffdu||generation==read<uint16_t>(record,0x1a);
}
}
uint32_t allocateInputUserHandle(uint64_t object,uint64_t shared,uint32_t type,
                                InputUserHandleState& state,InputUserHandleServices& services){
    std::array<uint64_t,2> locator{};
    if(shared){
        if(!services.sharedLocator)throw std::logic_error("input server shared locator required");
        locator=services.sharedLocator(shared);
    }
    const bool fresh=state.freeList==~uint64_t(0);
    const auto index=fresh?uint64_t(int64_t(state.count)):state.freeList;
    const auto record=entry(state,index);
    if(!state.currentThread)throw std::logic_error("input server current thread required");
    uint32_t generation=0x10000;
    if(fresh){state.count=std::bit_cast<int32_t>(uint32_t(state.count)+1u);}
    else{
        const auto prior=read<uint16_t>(record,0x1a);
        state.freeList=read<uint64_t>(record);
        generation=prior>0xfffd?0x10000:(uint32_t(prior)+1u)<<16;
    }
    write(record,0,locator[1]);
    write(record,8,read<uint32_t>(state.currentThread,0x90));
    write(record,0xc,read<uint32_t>(read<uint64_t>(state.currentThread,0x88),0x98));
    write(record,0x10,locator[0]);
    const auto typeAndGeneration=uint32_t(uint16_t(type))|generation;
    write(record,0x18,uint64_t(int64_t(std::bit_cast<int32_t>(typeAndGeneration))));
    state.objects[index]=object;
    return uint32_t((uint32_t(read<uint16_t>(record,0x1a))<<16)+uint32_t(index*2)+0x20u);
}
uint64_t inputUserObject(uint32_t handle,uint32_t type,const InputUserHandleState& state){
    const auto index=indexOf(handle);
    if(!inTable(state,index))return 0;
    const auto record=entry(state,index);
    if(!read<uint16_t>(record,0x18)||!generationMatches(record,handle)||
       read<uint16_t>(record,0x18)!=uint16_t(type))return 0;
    return state.objects[index];
}
uint32_t fullInputUserHandle(uint32_t handle,const InputUserHandleState& state){
    if(handle>>16)return handle;
    const auto index=(handle-0x20u)>>1;
    if(!inTable(state,index))return handle;
    const auto record=entry(state,index);
    if(!read<uint16_t>(record,0x18))return handle;
    return uint32_t((uint32_t(read<uint16_t>(record,0x1a))<<16)+uint32_t(index*2)+0x20u);
}
uint64_t freeInputUserHandle(uint32_t handle,InputUserHandleState& state){
    const auto index=indexOf(handle);
    if(inTable(state,index)){
        const auto record=entry(state,index);
        if(read<uint16_t>(record,0x18)&&generationMatches(record,handle)){
            const auto object=state.objects[index];state.objects[index]=0;
            const auto generation=uint32_t(read<uint16_t>(record,0x1a))<<16;
            write(record,0x18,uint64_t(int64_t(std::bit_cast<int32_t>(generation))));
            write(record,0,state.freeList);state.freeList=index;return object;
        }
    }
    state.error=0xc0000008;
    if(state.currentThread)write(state.currentThread,0x170,uint32_t(0xc0000008));
    return 0;
}
struct InputServerHandles::Storage {
    int32_t count=0;
    uint64_t freeList=~uint64_t(0);
    std::array<InputUserHandleEntry,capacity> entries{};
    std::array<uint64_t,capacity> objects{};
};
InputServerHandles::InputServerHandles():storage_(std::make_unique<Storage>()){}
InputServerHandles::~InputServerHandles()=default;
InputUserHandleState InputServerHandles::state(uint64_t currentThread,uint32_t& error){
    return {storage_->count,storage_->freeList,storage_->entries,storage_->objects,currentThread,error};
}
}
