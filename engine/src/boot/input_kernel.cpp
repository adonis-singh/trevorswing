#include "input_kernel.h"
#include <algorithm>
#include <bit>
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
InputKernelStorage::InputKernelStorage(){
    const auto head=reinterpret_cast<uint64_t>(threads_.data());threads_={head,head};
    const auto processHead=reinterpret_cast<uint64_t>(processes_.data());processes_={processHead,processHead};
}
InputKernelState InputKernelStorage::state(uint64_t& current,uint32_t& error,int64_t& time){
    return {current,error,threads_,time,{freeCount_,lastFree_,nextFree_,capacity_,used_,entries_}};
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
uint64_t addInputProcessThread(uint64_t process,uint64_t thread,
                               InputProcessThreadState& state,InputProcessThreadServices& services){
    write(thread,0x68,process+0x68);
    const auto tail=read<uint64_t>(process,0x70);
    write(thread,0x70,tail);write(tail,0,thread+0x68);write(process,0x70,thread+0x68);
    const auto count=read<uint32_t>(process,0xc4);write(process,0xc4,count+1u);
    if(!count){
        const auto processTail=state.processes[1];
        const auto head=reinterpret_cast<uint64_t>(state.processes.data());
        ++state.runningProcesses;
        write(process,0x50,std::array<uint64_t,2>{head,processTail});
        write(processTail,0,process+0x50);state.processes[1]=process+0x50;
        if(!(read<uint8_t>(process,0xf0)&1u)){
            const auto users=state.userProcesses;++state.userProcesses;
            if(!users){
                const auto timeout=state.shutdownTimeout;
                if(timeout){call(services.removeTimeout,timeout);state.shutdownTimeout=0;}
            }
        }
    }
    return call(services.grabObject,thread);
}
uint64_t createInputProcess(int32_t fd,uint64_t parent,uint32_t flags,uint64_t startupInfo,
                            uint64_t descriptor,uint64_t handles,uint32_t handleCount,uint64_t token,
                            InputKernelState& state,const InputProcessState& processState,
                            InputThreadServices& common,InputProcessServices& services){
    const auto process=call(services.allocateProcess);
    auto finishFailure=[&]{
        if(!processState.runningProcesses&&processState.masterSocketTimeout!=INT64_MAX)
            call(services.closeMasterSocket,uint32_t(0));
        return uint64_t(0);
    };
    if(!process){call(common.close,fd);return finishFailure();}
    pair(process,0x78,0);pair(process,0x88,0);write(process,0x48,uint64_t(0));write(process,0x60,uint32_t(0));
    write(process,0xa8,uint64_t(0));write(process,0xb0,uint64_t(0x2625a));
    // Installed immutable941e8/94630 words, not runtime machine/token defaults.
    write(process,0xe0,std::array<uint32_t,4>{2,8,0,0});write(process,0xb8,processState.nativeMachine);
    write(process,0xbc,uint64_t(0x103ffffffff));pair(process,0xf8,0);pair(process,0x158,0);pair(process,0x1b0,0);
    write(process,0xf0,uint8_t((read<uint8_t>(process,0xf0)&0xf8u)|2u));
    for(unsigned off:{0xc4,0xf4,0x150,0x198,0x1a8,0x240})write(process,off,uint32_t(0));
    for(unsigned off:{0x148,0x188,0x190,0x168,0x170,0x1a0,0xd0})write(process,off,uint64_t(0));
    for(unsigned off=0x1e0;off<0x240;off+=8)write(process,off,uint64_t(0));
    for(unsigned off:{0x1c0,0x1d0,0x68,0x118,0x138,0x128,0x178})pair(process,off,process+off);
    auto releaseFailure=[&]{call(common.releaseObject,process);return finishFailure();};
    auto closeFailure=[&]{call(common.close,fd);return releaseFailure();};
    if(descriptor&&!call(services.setSecurity,process,descriptor,uint32_t(0xf)))return closeFailure();
    const auto id=allocateInputProcessId(process,state,common);
    write(process,0x98,std::array<uint32_t,2>{id,id});if(!id)return closeFailure();
    const auto nativeFd=call(services.createProcessFd,fd,process,uint32_t(0));write(process,0x90,nativeFd);
    if(!nativeFd)return releaseFailure();
    const auto sync=call(common.createSync,uint32_t(1),uint32_t(0));write(process,0x48,sync);if(!sync)return releaseFailure();
    if(parent){
        const auto parentId=read<uint32_t>(parent,0x98);
        uint64_t table;
        if(flags&4u){
            const auto standard=read<std::array<uint8_t,12>>(startupInfo,0xc);
            write(process,0x60,parentId);
            table=call(services.copyHandleTable,process,parent,handles,handleCount,standard);
        }else{
            write(process,0x60,parentId);table=call(services.allocateHandleTable,process,int32_t(0));
        }
        write(process,0x88,table);
        if(!token)token=read<uint64_t>(parent,0x170);
        const auto duplicate=call(services.duplicateToken,token,uint32_t(1),uint32_t(0),uint64_t(0),uint64_t(0),uint64_t(0),uint64_t(0),uint64_t(0));
        write(process,0x170,duplicate);write(process,0xd8,read<uint64_t>(parent,0xd8));
    }else{
        const auto table=call(services.allocateHandleTable,process,int32_t(0));write(process,0x88,table);
        const auto admin=call(services.createAdminToken,uint32_t(1),UINT32_MAX,uint32_t(3),uint32_t(1));
        write(process,0xd8,~uint64_t(0));write(process,0x170,admin);
    }
    if(!read<uint64_t>(process,0x88))return releaseFailure();
    const auto processToken=read<uint64_t>(process,0x170);if(!processToken)return releaseFailure();
    const auto session=call(services.tokenSession,processToken);
    const auto processFd=read<uint64_t>(process,0x90);write(process,0xa0,session);
    call(common.setFdEvents,processFd,uint32_t(1));
    if(parent){
        auto job=read<uint64_t>(parent,0x100);
        while(job){
            const auto jobFlags=read<uint32_t>(job,0x68);
            if(!(jobFlags&0x1000u)&&(!(flags&1u)||!(jobFlags&0x800u))){
                call(services.addJobProcess,job,process);
                const auto status=state.currentThread?read<uint32_t>(state.currentThread,0x170):state.error;
                if(status)throw std::logic_error("input kernel native job-attachment assertion");
                break;
            }
            job=read<uint64_t>(job,0x80);
        }
    }
    return process;
}
uint64_t createInputSync(uint32_t type,uint32_t signaled,const InputKernelObjectOps& ops,InputKernelObjectServices& services){
    if(call(services.inProcessDeviceFd)>=0)return call(services.inProcessSync,type,signaled);
    const auto object=call(services.allocateObject,ops.eventSync);
    if(object)write(object,0x48,uint8_t((read<uint8_t>(object,0x48)&0xfcu)|(type&1u)|((signaled&1u)<<1)));
    return object;
}
uint64_t allocateInputHandleTable(uint64_t process,int32_t initialSize,const InputKernelObjectOps& ops,InputKernelObjectServices& services){
    const auto count=std::max(int32_t(32),initialSize);
    const auto table=call(services.allocateObject,ops.handleTable);if(!table)return 0;
    write(table,0x48,process);write(table,0x50,uint32_t(count));write(table,0x54,uint64_t(UINT32_MAX));
    const auto entries=call(services.allocateMemory,uint64_t(int64_t(count))<<4);write(table,0x60,entries);
    if(!entries){call(services.releaseObject,table);return 0;}
    return table;
}
uint64_t allocateInputFd(const InputKernelObjectOps& ops,InputFdState& state,InputKernelObjectServices& services){
    const auto fd=call(services.allocateObject,ops.fd);if(!fd)return 0;
    write(fd,0x58,uint64_t(0));
    for(unsigned off:{0x48,0x70,0x90,0xb0})pair(fd,off,0);
    write(fd,0xa0,uint64_t(0));write(fd,0xa8,uint32_t(0));write(fd,0xc0,uint64_t(0xffffffff00000000));
    write(fd,0xd0,UINT32_MAX);write(fd,0x108,uint64_t(0));write(fd,0x118,uint32_t(0));
    write(fd,0xcc,uint8_t((read<uint8_t>(fd,0xcc)&0xfcu)|2u));
    for(unsigned off:{0xd8,0xe8,0xf8,0x60,0x80})pair(fd,off,fd+off);
    const auto sync=createInputSync(1,1,ops,services);write(fd,0x50,sync);
    auto failure=[&]{call(services.releaseObject,fd);return uint64_t(0);};
    if(!sync)return failure();
    uint32_t index;
    if(state.freeList){
        // Native SAR64, truncate32, then signed index into both 8-byte arrays.
        index=uint32_t(std::bit_cast<int64_t>(state.freeList-state.pollUsers)>>3);
        const auto slot=state.pollUsers+uint64_t(int64_t(std::bit_cast<int32_t>(index)))*8;
        state.freeList=read<uint64_t>(slot);
    }else{
        index=state.used;
        if(index==state.capacity){
            const auto oldCapacity=state.capacity;
            uint32_t next=16;
            if(index){
                const auto half=std::bit_cast<int32_t>(index+(index>>31))>>1;
                next=index+uint32_t(half);
            }
            const auto bytes=uint64_t(int64_t(std::bit_cast<int32_t>(next)))<<3;
            const auto users=call(services.reallocate,state.pollUsers,bytes);
            if(!users){write(fd,0xd0,UINT32_MAX);return failure();}
            const auto descriptors=call(services.reallocate,state.pollDescriptors,bytes);
            if(!descriptors){
                if(oldCapacity)state.pollUsers=users;else call(services.freeMemory,users);
                write(fd,0xd0,UINT32_MAX);return failure();
            }
            state.pollUsers=users;state.pollDescriptors=descriptors;
            if(!oldCapacity)state.pollFd=call(services.createPoll,int32_t(128));
            state.capacity=next;
        }
        state.used=index+1u;
    }
    ++state.active;
    const auto offset=uint64_t(int64_t(std::bit_cast<int32_t>(index)))*8;
    write(state.pollDescriptors+offset,0,uint64_t(UINT32_MAX));write(state.pollUsers+offset,0,fd);
    write(fd,0xd0,index);
    if(index==UINT32_MAX)return failure();
    return fd;
}
uint64_t createInputAnonymousFd(uint64_t fdOps,int32_t rawFd,uint64_t user,uint32_t options,
                               const InputKernelObjectOps& ops,InputFdState& state,InputKernelObjectServices& services){
    const auto fd=allocateInputFd(ops,state,services);
    if(!fd){call(services.close,rawFd);return 0;}
    if(read<uint64_t>(fd,0x48))throw std::logic_error("input kernel native FD-user assertion");
    write(fd,0x48,fdOps);write(fd,0x78,user);write(fd,0xc4,rawFd);write(fd,0xa4,options);
    return fd;
}
void setInputFdEvents(uint64_t fd,uint32_t events,InputFdState& state,InputFdEventServices& services){
    const auto index=read<uint32_t>(fd,0xd0);
    const auto offset=uint64_t(int64_t(std::bit_cast<int32_t>(index)))*8;
    if(read<uint64_t>(state.pollUsers+offset)!=fd)throw std::logic_error("input kernel native poll-user assertion");
    auto descriptor=state.pollDescriptors+offset;
    const auto pollFd=state.pollFd;
    if(pollFd!=-1){
        const auto oldFd=read<uint32_t>(descriptor);
        uint32_t operation=0;
        if(events==UINT32_MAX){if(oldFd!=UINT32_MAX)operation=2;}
        else if(oldFd==UINT32_MAX)operation=1;
        else if(int32_t(read<int16_t>(descriptor,4))!=std::bit_cast<int32_t>(events))operation=3;
        if(operation){
            if(call(services.control,pollFd,operation,read<int32_t>(fd,0xc4),std::array<uint32_t,3>{events,index,0})==-1){
                if(call(services.errorNumber)==12){call(services.close,pollFd);state.pollFd=-1;}
                else call(services.reportError,std::string_view("epoll_ctl"));
            }
            descriptor=state.pollDescriptors+offset;
        }
    }
    if(events==UINT32_MAX)write(descriptor,0,uint64_t(0x8ffffffff));
    else{write(descriptor,4,uint16_t(events));write(descriptor,0,read<uint32_t>(fd,0xc4));}
}
void freeInputAsyncQueue(uint64_t head,InputFdLifetimeServices& services){
    const auto first=read<uint64_t>(head),following=read<uint64_t>(first);
    if(first==head)return;
    auto async=first-0x50,next=following-0x50;
    for(;;){
        if(!read<uint64_t>(async,0xd8))
            write(async,0xd8,call(services.completion,read<uint64_t>(async,0x78),async+0xe0));
        write(async,0x78,uint64_t(0));call(services.terminateAsync,async,uint32_t(0x8000000a));
        write(async,0x70,uint64_t(0));call(services.releaseObject,async);
        async=next;const auto following=read<uint64_t>(next,0x50)-0x50;
        if(head==next+0x50)return;next=following;
    }
}
void destroyInputFd(uint64_t fd,InputFdState& state,InputFdLifetimeServices& services){
    for(unsigned off:{0xd8,0xe8,0xf8})freeInputAsyncQueue(fd+off,services);
    if(const auto mapping=read<uint64_t>(fd,0x90))call(services.freeMapAddress,mapping,read<uint64_t>(fd,0x98));
    if(const auto completion=read<uint64_t>(fd,0x108))call(services.releaseObject,completion);
    const auto locks=fd+0x80;auto entry=read<uint64_t>(locks);
    if(entry&&entry!=locks){
        uint64_t first=UINT64_MAX,last=0;
        do{
            if(!entry)break;
            first=std::min(first,read<uint64_t>(entry,0x28));
            last=std::max(last,read<uint64_t>(entry,0x30)-1u);
            call(services.removeLock,entry-0x58,int32_t(0));entry=read<uint64_t>(locks);
        }while(entry!=locks);
        if(first<last)call(services.removeUnixLocks,fd,first,last+1u);
    }
    auto next=read<uint64_t>(fd,0x60),previous=read<uint64_t>(fd,0x68);
    write(next,8,previous);write(previous,0,read<uint64_t>(fd,0x60));
    const auto index=read<int32_t>(fd,0xd0);
    if(index!=-1){
        if(index<0)throw std::logic_error("input FD native poll-index assertion37f");
        const auto offset=uint64_t(int64_t(index))<<3,user=state.pollUsers+offset;
        if(read<uint64_t>(user)!=fd)throw std::logic_error("input FD native poll-user assertion380");
        const auto descriptor=state.pollDescriptors+offset;
        const auto poll=state.pollFd;
        if(poll!=-1&&read<uint32_t>(descriptor)!=UINT32_MAX)
            call(services.removePoll,poll,read<int32_t>(fd,0xc4));
        --state.active;write(descriptor,0,uint64_t(UINT32_MAX));
        const auto free=state.freeList;state.freeList=user;write(user,0,free);
    }
    call(services.freeMemory,read<uint64_t>(fd,0xb8));
    const auto inode=read<uint64_t>(fd,0x58);
    if(inode){
        const auto record=read<uint64_t>(fd,0x70),openHead=inode+0x78,closedHead=inode+0x88;
        auto appendClosed=[&]{
            const auto next=read<uint64_t>(closedHead);write(record,0,std::array<uint64_t,2>{next,closedHead});
            write(read<uint64_t>(closedHead),8,record);write(closedHead,0,record);
        };
        if(read<uint64_t>(openHead)!=openHead)appendClosed();
        else{
            const auto flags=read<uint32_t>(record,0x14);
            bool retain=false,unlink=false;
            if((~flags&3u)==0)unlink=true;
            else if(flags&1u){
                const auto name=read<uint64_t>(record,0x18);auto entry=read<uint64_t>(closedHead);
                while(entry!=closedHead){
                    if(std::strcmp(reinterpret_cast<const char*>(read<uint64_t>(entry,0x18)),
                                   reinterpret_cast<const char*>(name))==0)break;
                    entry=read<uint64_t>(entry);
                }
                retain=entry==closedHead;
            }
            if(const auto raw=read<int32_t>(record,0x10);raw!=-1)call(services.close,raw);
            if(retain){write(record,0x10,int32_t(-1));appendClosed();}
            else{
                if(unlink)call(services.unlinkClosedFd,inode,record);
                call(services.freeMemory,read<uint64_t>(record,0x18));call(services.freeMemory,record);
            }
        }
        call(services.releaseObject,read<uint64_t>(fd,0x58));
    }else{
        if(const auto raw=read<int32_t>(fd,0xc4);raw!=-1)call(services.close,raw);
        call(services.freeMemory,read<uint64_t>(fd,0xb0));
    }
    if(const auto sync=read<uint64_t>(fd,0x50))call(services.releaseObject,sync);
}
int32_t inputFsyncSupported(InputSyncServices& services){
    call(services.probeFutexWait);
    if(call(services.environment,std::string_view("WINEFSYNC"))&&
       uint32_t(call(services.parseSigned,call(services.environment,std::string_view("WINEFSYNC")),int32_t(10)))){
        const auto error=call(services.errorNumber);return error!=1&&error!=38;
    }
    return 0;
}
int32_t inputSyncDevice(InputSyncState& state,InputSyncServices& services){
    if(state.deviceFd!=-2)return state.deviceFd;
    if(call(services.environment,std::string_view("PROTON_NO_NTSYNC"))&&
       uint32_t(call(services.parseSigned,call(services.environment,std::string_view("PROTON_NO_NTSYNC")),int32_t(10))))
        state.deviceFd=-1;
    else{
        state.deviceFd=call(services.openDevice,std::string_view("/dev/ntsync"),uint32_t(0x80000));
        if(state.deviceFd>=0){state.fsync=0;call(services.diagnostic,std::string_view("ntsync: up and running.\n"));return state.deviceFd;}
    }
    if(state.fsync==-1)state.fsync=inputFsyncSupported(services);
    if(state.fsync){state.deviceFd=0x7eadfeef;return state.deviceFd;}
    call(services.diagnostic,std::string_view("wineserver: using server-side synchronization.\n"));
    return state.deviceFd;
}
uint64_t createInputInProcessSync(uint32_t type,uint32_t signaled,const InputKernelObjectOps& ops,
                                InputSyncState& state,InputKernelObjectServices& objects,InputSyncServices& services){
    const auto object=call(objects.allocateObject,ops.inProcessSync);if(!object)return 0;
    if(state.fsync==-1)state.fsync=inputFsyncSupported(services);
    int32_t fd;
    if(state.fsync){
        write(object,0x48,uint32_t(type<1?5:6));
        fd=call(services.allocateFsync,signaled,uint32_t(0xdeadbeef));
    }else{
        write(object,0x48,uint32_t(1));
        const auto device=inputSyncDevice(state,services);
        fd=call(services.ioctlEvent,device,uint32_t(0x40084e87),std::array<uint32_t,2>{type,signaled});
    }
    write(object,0x4c,fd);pair(object,0x50,object+0x50);
    if(fd==-1){
        state.error=0xc000011f;if(state.currentThread)write(state.currentThread,0x170,state.error);
        call(objects.releaseObject,object);return 0;
    }
    return object;
}
void destroyInputInProcessSync(uint64_t object,const InputKernelObjectOps& ops,InputSyncState& state,
                               InputKernelObjectServices& objects,InputSyncServices& services){
    if(read<uint64_t>(object,8)!=ops.inProcessSync)throw std::logic_error("input kernel native in-process sync type assertion");
    const auto next=read<uint64_t>(object,0x50),previous=read<uint64_t>(object,0x58);
    write(next,8,previous);write(previous,0,read<uint64_t>(object,0x50));
    if(state.fsync==-1)state.fsync=inputFsyncSupported(services);
    const auto index=read<uint32_t>(object,0x4c);
    if(state.fsync)call(services.freeFsync,index);else call(objects.close,std::bit_cast<int32_t>(index));
}
}
