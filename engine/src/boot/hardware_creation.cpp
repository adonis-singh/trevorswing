// Installed GE-Proton11-3 wineserver create_thread_input44600/create_msg_queue44840.
#include "hardware_message.h"
#include <cstring>
#include <stdexcept>
namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>auto call(F& f,A&&... a){
    if(!f)throw std::logic_error("hardware record creation service required");return f(std::forward<A>(a)...);
}
void pair(uint64_t p,unsigned off,uint64_t value){
    const std::array<uint64_t,2> words{value,value};std::memcpy(reinterpret_cast<void*>(p+off),words.data(),16);
}
uint64_t begin(uint64_t p){const auto seq=read<uint64_t>(p-16);
    if(seq&1)throw std::logic_error("hardware creation shared writer active");write(p-16,0,seq+1);return seq;
}
void end(uint64_t p,uint64_t seq){if(read<uint64_t>(p-16)!=seq+1)throw std::logic_error("hardware creation shared writer changed");write(p-16,0,seq+2);}
}
uint64_t createHardwareThreadInput(uint64_t thread,HardwareQueueCreationServices& services){
    const auto input=call(services.allocateObject,HardwareObjectKind::ThreadInput);
    if(!input)return 0;
    write(input,0x68,uint64_t(0));write(input,0x188,uint64_t(0));write(input,0x170,uint32_t(-1));pair(input,0x58,input+0x58);
    const auto desktop=call(services.threadDesktop,thread,uint32_t(0));write(input,0x48,desktop);
    if(!desktop){call(services.releaseObject,input);return 0;}
    const auto state=read<uint64_t>(desktop,0x150);
    // Original16B load/store chunks preserve live overlapping-copy ordering.
    for(unsigned off=0;off<256;off+=16){std::array<uint8_t,16> block;
        std::memcpy(block.data(),reinterpret_cast<void*>(state+0x20+off),16);
        std::memcpy(reinterpret_cast<void*>(input+0x70+off),block.data(),16);
    }
    const auto shared=call(services.allocateShared,uint32_t(0x140));write(input,0x188,shared);
    if(!shared){call(services.releaseObject,input);return 0;}
    const auto seq=begin(shared);
    for(unsigned off:{0,4,8,0xc,0x10,0x14,0x1c,0x20,0x24,0x28,0x18})write(shared,off,uint32_t(0));
    write(input,0x150,uint64_t(1));write(shared,0x2c,uint32_t(0));write(shared,0x30,uint32_t(0));
    std::memset(reinterpret_cast<void*>(shared+0x34),0,256);
    write(shared,0x134,uint32_t(0));write(shared,0x138,uint64_t(1));end(shared,seq);
    return input;
}
uint64_t createHardwareQueue(uint64_t thread,uint64_t input,int64_t& time,HardwareQueueCreationServices& services){
    uint64_t ownedInput=0;
    if(!input){ownedInput=createHardwareThreadInput(thread,services);input=ownedInput;if(!input)return 0;}
    const auto queue=call(services.allocateObject,HardwareObjectKind::MessageQueue);
    if(!queue){if(ownedInput)call(services.releaseObject,ownedInput);return 0;}
    write(queue,0x58,uint64_t(0));write(queue,0x60,uint32_t(0));write(queue,0x68,uint32_t(0));
    write(queue,0xb0,uint64_t(0));write(queue,0xd8,uint64_t(0x7fff));write(queue,0xe0,uint64_t(0));pair(queue,0x48,0);
    const auto grabbed=call(services.grabObject,input);
    write(queue,0xf0,uint64_t(0));write(queue,0xe8,grabbed);write(queue,0xf8,uint32_t(0));
    for(unsigned off:{0x90,0xa0,0xb8,0xc8,0x70,0x80})pair(queue,off,queue+off);
    const auto sync=call(services.createSync,uint32_t(1),uint32_t(0));write(queue,0x50,sync);
    if(!sync){call(services.releaseObject,queue);return 0;}
    const auto shared=call(services.allocateShared,uint32_t(0x60));write(queue,0x100,shared);
    if(!shared){call(services.releaseObject,queue);return 0;}
    const auto seq=begin(shared);
    write(shared,0x5c,uint32_t(0));write(shared,0,uint64_t(time));
    for(unsigned off:{8,0xc,0x10,0x14,0x18})write(shared,off,uint32_t(0));
    for(unsigned off:{0x1c,0x2c,0x3c,0x4c})pair(shared,off,0);
    end(shared,seq);
    write(thread,0xc0,queue);
    if(const auto desktop=call(services.threadDesktop,thread,uint32_t(0))){
        call(services.addDesktopHooks,desktop,thread,uint32_t(1));call(services.releaseObject,desktop);
    }
    if(ownedInput)call(services.releaseObject,ownedInput);
    return queue;
}
}
