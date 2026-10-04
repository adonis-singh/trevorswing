#include "hardware_message.h"
#include <cstring>
#include <stdexcept>
namespace tse::boot {
namespace {
template<class T>void write(uint64_t address,uint32_t offset,T value){std::memcpy(reinterpret_cast<void*>(address+offset),&value,sizeof value);}
}
uint64_t allocateHardwareMessage(uint64_t extraInfo,uint64_t flags,uint32_t time,uint32_t extraSize,HardwareMessageHeap& heap){
    if(!heap.allocate)throw std::logic_error("hardware message allocator required");
    const auto message=heap.allocate(88);
    if(!message)return 0;
    const uint64_t bytes=uint64_t(extraSize)+48;
    const auto payload=heap.allocate(bytes);
    if(!payload){
        if(!heap.release)throw std::logic_error("hardware message rollback required");
        heap.release(message);return 0;
    }
    std::memset(reinterpret_cast<void*>(message),0,88);
    write(message,0x10,uint32_t(7));write(message,0x38,time);write(message,0x40,payload);
    const uint32_t size=extraSize+48;write(message,0x48,size);
    std::memset(reinterpret_cast<void*>(payload),0,bytes);
    write(payload,0,extraInfo);write(payload,8,size);write(payload,0x18,flags);
    return message;
}
}
