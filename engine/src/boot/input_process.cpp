#include "input_process.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input process provider required");return f(std::forward<A>(a)...);
}
void check(bool value,const char* message){if(!value)throw std::logic_error(message);}
void unlink(uint64_t link){
    const auto next=read<uint64_t>(link),previous=read<uint64_t>(link,8);
    write(next,8,previous);write(previous,0,read<uint64_t>(link));
}
}
uint64_t inputProcessKernelObjectList(uint64_t process){return process+0x1d0;}
void closeInputProcessHandles(uint64_t process,InputObjectServices& objects){
    const auto table=read<uint64_t>(process,0x88);write(process,0x88,uint64_t(0));
    if(table)releaseInputObject(table,objects);
}
void freeInputProcessId(uint32_t id,InputProcessIds& ids){
    const auto index=id>>2;
    const auto entry=ids.entries+uint64_t(uint32_t(index-8u))*16u;
    write(entry,0,uint64_t(0));write(entry,8,uint32_t(0));
    const auto previous=ids.lastFree;
    ++ids.freeCount;ids.lastFree=index;
    if(previous)write(ids.entries+uint64_t(uint32_t(previous-8u))*16u,8,index);
    else ids.nextFree=index;
}
void destroyInputProcess(uint64_t p,uint64_t ops,InputProcessIds& ids,int32_t& fsync,InputProcessLifetimeServices& services){
    check(read<uint64_t>(p,8)==ops,"input process type mismatch");
    check(read<uint64_t>(p,0x68)==p+0x68,"input process live threads");
    check(read<uint64_t>(p,0x118)==p+0x118,"input process live locks");
    check(read<uint64_t>(p,0xa8)==0,"input process startup info remains");
    closeInputProcessHandles(p,services.objects);
    if(read<uint32_t>(p,0x150)==0)write(p,0x150,uint32_t(2));
    if(const auto sync=read<uint64_t>(p,0x158)){
        call(services.signalSync,read<uint64_t>(sync,0x48));
        releaseInputObject(read<uint64_t>(p,0x158),services.objects);write(p,0x158,uint64_t(0));
    }
    if(read<uint64_t>(p,0x100)){
        unlink(p+0x108);releaseInputObject(read<uint64_t>(p,0x100),services.objects);
    }
    for(const unsigned off:{0x148u,0x90u,0x160u})if(const auto object=read<uint64_t>(p,off))releaseInputObject(object,services.objects);
    if(const auto id=read<uint32_t>(p,0x98))freeInputProcessId(id,ids);
    if(const auto object=read<uint64_t>(p,0x170))releaseInputObject(object,services.objects);
    if(const auto object=read<uint64_t>(p,0x48))releaseInputObject(object,services.objects);
    if(fsync==-1)fsync=call(services.fsyncSupported);
    if(fsync)call(services.cleanupFsync,read<uint32_t>(p,0x98));
    unlink(p+0x1c0);
    call(services.objects.free,read<uint64_t>(p,0x1a0));
    call(services.objects.free,read<uint64_t>(p,0x190));
    call(services.objects.free,read<uint64_t>(p,0xf8));
}
void destroyInputHandleTable(uint64_t table,uint64_t ops,InputHandleTableLifetimeServices& services){
    check(read<uint64_t>(table,8)==ops,"input handle table type mismatch");
    auto entry=read<uint64_t>(table,0x60);
    if(read<int32_t>(table,0x54)>=0){
        uint32_t index=0;
        do{
            const auto object=read<uint64_t>(entry);write(entry,0,uint64_t(0));
            if(object){
                if(const auto process=read<uint64_t>(table,0x48))
                    call(services.closeHandle,read<uint64_t>(read<uint64_t>(object,8),0x98),object,process,index*4u+4u);
                check(read<uint32_t>(object,4)!=0,"input handle table object has no handles");
                const auto type=read<uint64_t>(read<uint64_t>(object,8),8);
                write(type,0x2c,read<uint32_t>(type,0x2c)-1u);
                write(object,4,read<uint32_t>(object,4)-1u);
                releaseInputObject(object,services.objects);
            }
            ++index;entry+=16;
        }while(read<int32_t>(table,0x54)>=static_cast<int32_t>(index));
        entry=read<uint64_t>(table,0x60);
    }
    call(services.objects.free,entry);
}
}
