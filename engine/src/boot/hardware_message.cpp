#include "hardware_message.h"
#include <cstring>
#include <stdexcept>
namespace tse::boot {
namespace {
template<class T>T read(uint64_t address,uint32_t offset){T value;std::memcpy(&value,reinterpret_cast<const void*>(address+offset),sizeof value);return value;}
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

namespace tse::boot {
void updateHardwareKeyState(std::span<uint8_t,256> state,uint32_t message,uint64_t wparam,uint32_t asynchronous){
    const uint8_t downMask=asynchronous?0xc0:0x80;
    auto down=[&](unsigned key,uint8_t mask){
        if(!(state[key]&0x80))state[key]^=1;
        state[key]|=mask;
    };
    auto up=[&](unsigned key){state[key]&=0x7f;};
    switch(message){
    case 0x201:down(1,downMask);return;
    case 0x202:up(1);return;
    case 0x204:down(2,downMask);return;
    case 0x205:up(2);return;
    case 0x207:down(4,downMask);return;
    case 0x208:up(4);return;
    case 0x20b:case 0x20c:{
        const auto button=wparam>>16;
        if(button!=1&&button!=2)return;
        const unsigned key=button==1?5:6;
        if(message==0x20b)down(key,downMask);else up(key);
        return;
    }
    case 0x100:case 0x104:down(uint8_t(wparam),downMask);break;
    case 0x101:case 0x105:up(uint8_t(wparam));break;
    default:return;
    }
    const auto key=uint8_t(wparam);
    if(key<0xa0||key>0xa5)return;
    const unsigned left=key&~1u,generic=0x10+(key-0xa0)/2;
    if((state[left]|state[left+1])&0x80)down(generic,0x80);else up(generic);
}
}

namespace tse::boot {
uint64_t findHardwareMouseMessage(uint64_t input,uint64_t incoming){
    const auto sentinel=input+0x58;
    auto candidate=read<uint64_t>(input,0x60);
    while(candidate!=sentinel&&candidate){
        const auto message=read<uint32_t>(candidate,0x18);
        if((message&0x80000000)||message==0xff){candidate=read<uint64_t>(candidate,8);continue;}
        if(read<uint64_t>(candidate,0x50))return 0;
        const auto window=read<uint32_t>(candidate,0x14),wantedWindow=read<uint32_t>(incoming,0x14);
        if(window&&window!=wantedWindow&&wantedWindow)return 0;
        if(message!=read<uint32_t>(incoming,0x18)||read<uint32_t>(candidate,0x10)!=read<uint32_t>(incoming,0x10))return 0;
        return candidate;
    }
    return 0;
}
uint32_t mergeHardwareMessage(uint64_t input,uint32_t message,uint64_t incoming){
    const auto sentinel=input+0x58;
    auto candidate=read<uint64_t>(input,0x60);
    while(candidate!=sentinel){
        if(read<uint32_t>(candidate,0x18)==message)break;
        candidate=read<uint64_t>(candidate,8);
    }
    if(candidate==sentinel||read<uint64_t>(candidate,0x50))return 0;
    if(read<uint32_t>(incoming,0x14)!=read<uint32_t>(candidate,0x14)||
       read<uint32_t>(incoming,0x10)!=read<uint32_t>(candidate,0x10))return 0;
    write(candidate,0x20,read<uint64_t>(incoming,0x20));write(candidate,0x28,read<uint64_t>(incoming,0x28));
    write(candidate,0x30,read<uint32_t>(incoming,0x30));write(candidate,0x34,read<uint32_t>(incoming,0x34));
    const auto time=read<uint32_t>(incoming,0x38);
    const auto next=read<uint64_t>(candidate,0),previous=read<uint64_t>(candidate,8);
    write(candidate,0x38,time);write(next,8,previous);write(previous,0,read<uint64_t>(candidate,0));
    write(candidate,0,sentinel);
    const auto tail=read<uint64_t>(input,0x60);
    write(candidate,8,tail);write(tail,0,candidate);write(input,0x60,candidate);
    return 1;
}
}
