#include "input_kernel.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input kernel service required");return f(std::forward<A>(a)...);
}
void pair(uint64_t p,unsigned off,uint64_t value){write(p,off,std::array<uint64_t,2>{value,value});}
void error(InputKernelState& state,uint32_t value){state.error=value;if(state.currentThread)write(state.currentThread,0x170,value);}
}
uint32_t allocateInputProcessId(uint64_t object,InputKernelState& state,InputThreadServices& services){
    auto& ids=state.ids;
    const auto used=ids.used,capacity=ids.capacity;
    uint64_t slot;
    uint32_t index;
    if(used<capacity){
        ids.used=used+1u;index=used+8u;slot=ids.entries+uint64_t(used)*16;
    }else if(ids.nextFree&&ids.freeCount>255){
        index=ids.nextFree;slot=ids.entries+uint64_t(index-8u)*16;
        ids.nextFree=read<uint32_t>(slot,8);
        if(!ids.nextFree)ids.lastFree=0;
        --ids.freeCount;
    }else{
        auto next=capacity+(capacity>>1);
        if(!next)next=512;
        const auto entries=call(services.reallocateIds,ids.entries,uint64_t(next)*16);
        if(!entries){error(state,0xc0000017);return 0;}
        ids.entries=entries;ids.capacity=next;ids.used=used+1u;
        index=used+8u;slot=entries+uint64_t(used)*16;
    }
    write(slot,0,object);return index*4u;
}
uint64_t createInputThread(int32_t fd,uint64_t process,uint64_t descriptor,
                           InputKernelState& state,InputThreadServices& services){
    if(!process)throw std::logic_error("input kernel actual process required");
    if(fd==-1){
        std::array<int32_t,2> fds;
        if(call(services.pipe,fds)==-1){call(services.fileError);return 0;}
        if(call(services.sendClientFd,process,fds[1],uint32_t(0x3a3))==-1){
            call(services.close,fds[0]);call(services.close,fds[1]);return 0;
        }
        call(services.close,fds[1]);fd=fds[0];
    }
    if(read<uint8_t>(process,0xf0)&4u){call(services.close,fd);error(state,0xc000010a);return 0;}
    const auto thread=call(services.allocateThread);
    if(!thread){call(services.close,fd);return 0;}
    write(thread,0xb8,uint32_t(0));
    for(unsigned off:{0x48,0x210,0xc0,0x1d8,0x228})pair(thread,off,0);
    write(thread,0x170,uint32_t(0));
    for(unsigned off:{0x1b8,0x1c8,0x1e8,0x1f0,0x200,0x238,0x268,0x248})write(thread,off,uint64_t(0));
    for(unsigned off:{0x1c0,0x1d4,0x250,0x280})write(thread,off,uint32_t(0));
    write(thread,0x1f8,~uint64_t(0));
    const auto time=state.currentTime;pair(thread,0x288,0);write(thread,0x258,time);
    write(thread,0x260,uint64_t(0));
    for(unsigned off:{0x98,0xa8,0xe0,0xd0,0x270})pair(thread,off,thread+off);
    for(unsigned off=0xf0;off<0x170;off+=16)write(thread,off,std::array<uint64_t,2>{~uint64_t(0),~uint64_t(0)});
    const auto grabbed=call(services.grabObject,process);
    const bool first=!state.currentThread;
    write(thread,0x240,uint32_t(0));write(thread,0x88,grabbed);
    write(thread,0x220,read<uint64_t>(process,0xd8));write(thread,0x230,read<uint32_t>(process,0xe8));
    if(first)state.currentThread=thread;
    const auto tail=state.threadList[1];
    const auto head=reinterpret_cast<uint64_t>(state.threadList.data());
    write(thread,0x58,std::array<uint64_t,2>{head,tail});write(tail,0,thread+0x58);state.threadList[1]=thread+0x58;
    auto closeAndRelease=[&]{call(services.close,fd);call(services.releaseObject,thread);return uint64_t(0);};
    if(descriptor&&!call(services.setSecurity,thread,descriptor,uint32_t(0xf),read<uint64_t>(process,0x170)))return closeAndRelease();
    const auto id=allocateInputProcessId(thread,state,services);write(thread,0x90,id);
    if(!id)return closeAndRelease();
    const auto nativeFd=call(services.createThreadFd,fd,thread,uint32_t(0));write(thread,0x1d8,nativeFd);
    if(!nativeFd){call(services.releaseObject,thread);return 0;}
    const auto sync=call(services.createSync,uint32_t(1),uint32_t(0));write(thread,0x48,sync);
    if(!sync){call(services.releaseObject,thread);return 0;}
    if(call(services.inProcessDeviceFd)>=0){
        const auto inProcess=call(services.createInProcessSync,uint32_t(1),uint32_t(0));write(thread,0x50,inProcess);
        if(!inProcess){call(services.releaseObject,thread);return 0;}
    }
    if(const auto handle=read<uint32_t>(process,0x16c)){
        const auto desktop=call(services.desktopObject,process,handle,uint32_t(0));
        if(desktop){call(services.defaultDesktop,thread,desktop,read<uint32_t>(process,0x16c));call(services.releaseObject,desktop);}
        else error(state,0);
    }
    call(services.setFdEvents,read<uint64_t>(thread,0x1d8),uint32_t(1));
    call(services.addProcessThread,read<uint64_t>(thread,0x88),thread);return thread;
}
}
